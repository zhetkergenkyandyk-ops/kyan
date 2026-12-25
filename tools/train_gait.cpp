// Обучение нейросети походки: эволюционный поиск (CEM) в той же физике, что крутится в игре (game/src/gait.h).
//   g++ -O3 -ffast-math -std=c++17 -pthread tools/train_gait.cpp -o train_gait
//   ./train_gait game/src/gait_weights.inc [поколений]
// Звери для обучения случайные: 2, 4 или 6 ног, разные пропорции; им меняют скорость, крутят на поворотах,
// толкают и пускают по неровной земле. Награда — держать нужную скорость, не раскачиваться и не падать.
#include "../game/src/gait.h"
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace {
struct Rng {
  uint64_t s; explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 1) {}
  uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t)(s >> 16); }
  float f() { return (next() >> 8) / 16777216.f; }
  float range(float a, float b) { return a + (b - a) * f(); }
  float normal() { float u = std::max(1e-7f, f()), v = f(); return std::sqrt(-2 * std::log(u)) * std::cos(6.2831853f * v); }
};
struct Stats { double reward = 0, speedErr = 0, bob = 0, tilt = 0; int steps = 0, falls = 0, episodes = 0; };

float ground(float x, uint32_t seed, float amp) {   // неровная земля: сумма синусов со случайными фазами
  float p1 = (seed % 628) * .01f, p2 = ((seed >> 10) % 628) * .01f;
  return amp * (.6f * std::sin(x * 1.3f + p1) + .4f * std::sin(x * 3.1f + p2));
}

float episode(const float* w, uint64_t seed, Stats* st) {
  Rng r(seed);
  gait::Body b; int kind = (int)(r.f() * 5); b.legs = kind == 0 ? 2 : kind <= 2 ? 4 : kind == 3 ? 6 : 4;
  b.a = b.legs == 2 ? r.range(.15f, .5f) : b.legs == 4 ? r.range(.3f, 1.0f) : r.range(.45f, 1.1f);
  b.w = r.range(.18f, .5f);
  gait::State s; gait::reset(b, s); s.phase = r.f();
  gait::Cmd c; uint32_t gs = r.next(); float amp = r.f() < .4f ? 0 : r.range(.02f, .1f);
  const int T = 1300; float X = 0, total = 0, prevAct[gait::NOUT] = {};
  int nextCmd = 0, nextPush = 250 + (int)(r.f() * 250);
  for (int t = 0; t < T; t++) {
    if (t == nextCmd) {   // новая команда: стоять, идти, бежать, повернуть
      nextCmd += 250 + (int)(r.f() * 300);
      float k = r.f(); c.v = k < .15f ? 0 : k < .65f ? r.range(.15f, .8f) : r.range(.8f, 2.0f);
      c.turn = r.f() < .5f ? 0 : r.range(-.25f, .25f);
    }
    if (t == nextPush) { nextPush += 300 + (int)(r.f() * 300); s.vz += r.range(-.15f, .15f); s.dpitch += r.range(-.4f, .4f); s.droll += r.range(-.6f, .6f); }
    for (int i = 0; i < b.legs; i++) c.gz[i] = ground(X + s.fx[i], gs, amp) - ground(X, gs, amp);
    float before = s.z;
    (void)before;
    gait::step(b, s, c, w);
    X += s.v * gait::STEP;
    float meanGz = 0; for (int i = 0; i < b.legs; i++) meanGz += c.gz[i] / b.legs;
    float slope = b.pairs() > 1 ? ((c.gz[b.legs - 1] + c.gz[b.legs - 2]) - (c.gz[0] + c.gz[1])) * .5f / (2 * b.a + 1e-3f) : 0;
    float ev = s.v - c.v, ez = s.z - gait::REST_Z - meanGz, ep = s.pitch - slope, er = s.roll + std::atan(c.turn);
    float effort = 0, jerk = 0;
    for (int i = 0; i < gait::NOUT; i++) { effort += s.act[i] * s.act[i]; jerk += (s.act[i] - prevAct[i]) * (s.act[i] - prevAct[i]); prevAct[i] = s.act[i]; }
    float rew = 2.0f - std::min(1.4f, 7 * ev * ev) - std::min(.8f, 40 * ez * ez) - std::min(.6f, 8 * ep * ep) - std::min(.6f, 8 * er * er)
              - .25f * std::min(1.f, s.vz * s.vz * 30) - .12f * std::min(1.f, s.dpitch * s.dpitch + s.droll * s.droll) - .012f * effort - .2f * std::min(1.f, jerk);
    float over = 0; for (int i = 0; i < b.legs; i++) over = std::max(over, std::fabs(s.fx[i] - b.hipX(i)) - .45f);
    if (over > 0) rew -= std::min(1.2f, 25 * over * over);   // нога настоящей модели не дотянется дальше
    total += rew;
    if (st) { st->speedErr += std::fabs(ev); st->bob += ez * ez; st->tilt += ep * ep + er * er; st->steps++; }
    if (s.z - meanGz < .5f || std::fabs(s.pitch) > .7f || std::fabs(s.roll) > .7f || !std::isfinite(s.z)) { if (st) st->falls++; break; }   // упал
  }
  if (st) { st->reward += total; st->episodes++; }
  return total / T;
}

template <class F> void parallel(int n, F fn) {
  std::atomic<int> next{0}; unsigned nt = std::max(1u, std::thread::hardware_concurrency());
  std::vector<std::thread> th; for (unsigned k = 0; k < nt; k++) th.emplace_back([&] { for (int i; (i = next++) < n;) fn(i); });
  for (auto& t : th) t.join();
}

void report(const char* name, const float* w) {
  Stats s; for (int i = 0; i < 1000; i++) episode(w, 900000000ull + i, &s);   // звери, которых при обучении не было
  printf("%-22s награда %.3f · ошибка скорости %.4f · качка по высоте %.4f · наклон %.4f · падений %d из %d\n",
         name, s.reward / s.episodes / 1300, s.speedErr / s.steps, std::sqrt(s.bob / s.steps), std::sqrt(s.tilt / s.steps), s.falls, s.episodes);
}
}  // namespace

int main(int argc, char** argv) {
  const char* out = argc > 1 ? argv[1] : "game/src/gait_weights.inc";
  int gens = argc > 2 ? atoi(argv[2]) : 400;
  const int POP = 192, ELITE = 24, EPS = 10, N = gait::NW;
  std::vector<float> mean(N, 0), sig(N, .22f);
  Rng r(12345);
  // начальная сеть: скрытые слои случайные, выход нулевой — то есть ровно обычная походка
  int outStart = N - (gait::NH2 * gait::NOUT + gait::NOUT);
  for (int i = 0; i < outStart; i++) mean[i] = r.normal() * .2f;
  for (int i = outStart; i < N; i++) sig[i] = .12f;
  std::vector<std::vector<float>> pop(POP, std::vector<float>(N));
  std::vector<float> fit(POP);
  for (int g = 0; g < gens; g++) {
    for (int k = 0; k < POP; k++) for (int i = 0; i < N; i++) pop[k][i] = (k == 0) ? mean[i] : mean[i] + sig[i] * r.normal();
    uint64_t base = 1 + (uint64_t)g * 1000;   // всем кандидатам поколения — одни и те же испытания
    parallel(POP, [&](int k) { float s = 0; for (int e = 0; e < EPS; e++) s += episode(pop[k].data(), base + e, nullptr); fit[k] = s / EPS; });
    std::vector<int> order(POP); for (int i = 0; i < POP; i++) order[i] = i;
    std::partial_sort(order.begin(), order.begin() + ELITE, order.end(), [&](int a, int b) { return fit[a] > fit[b]; });
    float noise = .03f * std::max(0.f, 1 - g / (gens * .8f)) + .004f;
    for (int i = 0; i < N; i++) {
      float m = 0, wsum = 0; for (int e = 0; e < ELITE; e++) { float we = std::log(ELITE + .5f) - std::log(e + 1.f); m += we * pop[order[e]][i]; wsum += we; }
      m /= wsum;
      float v = 0; for (int e = 0; e < ELITE; e++) { float d = pop[order[e]][i] - mean[i]; v += d * d; }
      mean[i] = m; sig[i] = std::sqrt(v / ELITE) * .95f + noise * .2f;
    }
    if (g % 25 == 0 || g == gens - 1) { printf("поколение %4d: лучший %.3f, средняя сеть %.3f\n", g, fit[order[0]], fit[0]); fflush(stdout); }
  }
  report("без нейросети:", nullptr);
  report("с нейросетью:", mean.data());
  FILE* f = fopen(out, "w"); if (!f) { perror(out); return 1; }
  fprintf(f, "// веса сети походки (%d чисел) — получены tools/train_gait.cpp, %d поколений; руками не править\n", N, gens);
  for (int i = 0; i < N; i++) fprintf(f, "%.6gf,%s", mean[i], i % 8 == 7 ? "\n" : " ");
  fprintf(f, "\n"); fclose(f);
  printf("записано: %s\n", out);
  return 0;
}
