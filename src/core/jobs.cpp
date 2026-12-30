// Пул потоков. Вызов parallelFor ставит пачку кусков в очередь, будит рабочих и сам берёт куски из той же пачки;
// куски раздаются атомарным счётчиком (без замка на кусок). Вызывающий возвращается, когда все куски сделаны и ни один
// рабочий больше не держит пачку (она живёт на стеке вызывающего). Вложенный вызов из куска считается на месте —
// пул не ждёт сам себя. QUANTA_THREADS=N — сколько потоков считают вместе (1 — без пула, для сравнения и отладки).
#include "jobs.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace jobs {
namespace {
struct Batch {
  const std::function<void(size_t, size_t)>* fn = nullptr; size_t n = 0, grain = 1, chunks = 0;
  std::atomic<size_t> next{0}, done{0};
  int users = 0;            // рабочие, которые держат указатель на пачку (под замком)
  std::exception_ptr err;   // первое исключение из кусков (под замком) — бросается у вызывающего
};
std::mutex m; std::condition_variable cvWork, cvDone;
std::deque<Batch*> q; std::vector<std::thread> workers; bool quit = false, started = false;
std::atomic<int> s_total{0};
thread_local int t_depth = 0;   // > 0 — поток выполняет кусок пула

int total() {
  int t = s_total.load(std::memory_order_relaxed); if (t > 0) return t;
  unsigned hw = std::thread::hardware_concurrency(); t = (int)std::max(1u, hw ? hw : 1u);
  if (const char* e = std::getenv("QUANTA_THREADS")) { int v = std::atoi(e); if (v >= 1) t = std::min(v, 256); }
  s_total.store(t, std::memory_order_relaxed); return t;
}
bool runChunk(Batch* b) {   // взять и сделать один кусок; false — кусков больше нет
  size_t c = b->next.fetch_add(1, std::memory_order_relaxed);
  if (c >= b->chunks) return false;
  size_t a = c * b->grain, e = std::min(b->n, a + b->grain);
  t_depth++;
  try { (*b->fn)(a, e); } catch (...) { std::lock_guard<std::mutex> l(m); if (!b->err) b->err = std::current_exception(); }
  t_depth--;
  if (b->done.fetch_add(1, std::memory_order_acq_rel) + 1 == b->chunks) { std::lock_guard<std::mutex> l(m); cvDone.notify_all(); }
  return true;
}
void worker() {
  std::unique_lock<std::mutex> l(m);
  for (;;) {
    cvWork.wait(l, [] { return quit || !q.empty(); });
    if (quit) return;
    Batch* b = q.front();
    if (b->next.load(std::memory_order_relaxed) >= b->chunks) { q.pop_front(); continue; }   // всё роздано — убрать из очереди
    b->users++; l.unlock();
    while (runChunk(b)) {}
    l.lock(); if (--b->users == 0) cvDone.notify_all();
  }
}
void start() {   // под замком m
  if (started) return; started = true; quit = false;
  for (int i = 1; i < total(); i++) workers.emplace_back(worker);
}
struct Stopper { ~Stopper() { shutdown(); } } s_stopper;   // после main: рабочие останавливаются до разрушения замков (они объявлены раньше)
}   // namespace

void setThreads(int n) { const int was = total(); s_total.store(0); const int all = total(), want = n > 0 ? std::min(n, all) : all; if (want != was) shutdown(); s_total.store(want); }
int threads() { return total(); }

void parallelFor(size_t n, size_t grain, const std::function<void(size_t, size_t)>& fn) {
  if (!n) return; grain = std::max<size_t>(grain, 1);
  size_t chunks = (n + grain - 1) / grain;
  if (chunks <= 1 || t_depth > 0 || total() <= 1) { fn(0, n); return; }
  Batch b; b.fn = &fn; b.n = n; b.grain = grain; b.chunks = chunks;
  size_t wake; bool all;
  { std::lock_guard<std::mutex> l(m); start(); q.push_back(&b); wake = std::min(chunks - 1, workers.size()); all = wake >= workers.size(); }
  if (all) cvWork.notify_all(); else for (size_t i = 0; i < wake; i++) cvWork.notify_one();
  while (runChunk(&b)) {}
  std::unique_lock<std::mutex> l(m);
  for (auto it = q.begin(); it != q.end(); ++it) if (*it == &b) { q.erase(it); break; }
  cvDone.wait(l, [&] { return b.done.load(std::memory_order_acquire) == b.chunks && b.users == 0; });
  if (b.err) { std::exception_ptr e = b.err; l.unlock(); std::rethrow_exception(e); }
}

void lanes(size_t n, const std::function<void(size_t)>& fn) {
  parallelFor(n, 1, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) fn(i); });
}

void chain(const Stage* s, size_t count, const std::function<void(const Stage&, size_t, size_t)>& fn, int maxThreads) {
  int T = t_depth > 0 ? 1 : std::min(total(), maxThreads);
  if (T <= 1) { for (size_t i = 0; i < count; i++) if (s[i].n) fn(s[i], 0, s[i].n); return; }
  struct alignas(64) C { std::atomic<size_t> next{0}, done{0}; }; std::unique_ptr<C[]> c(new C[count]);
  lanes(T, [&](size_t) {
    for (size_t i = 0; i < count; i++) { const Stage& S = s[i]; size_t chunks = (S.n + S.grain - 1) / S.grain;
      for (size_t k; (k = c[i].next.fetch_add(1, std::memory_order_relaxed)) < chunks;) { fn(S, k * S.grain, std::min(S.n, (k + 1) * S.grain)); c[i].done.fetch_add(1, std::memory_order_release); }
      for (int spin = 0; c[i].done.load(std::memory_order_acquire) < chunks; spin++) if (spin > 4000) std::this_thread::yield(); } });
}

void shutdown() {
  { std::lock_guard<std::mutex> l(m); if (!started) return; quit = true; }
  cvWork.notify_all();
  for (auto& t : workers) t.join();
  std::lock_guard<std::mutex> l(m); workers.clear(); started = false; quit = false;
}
}   // namespace jobs
