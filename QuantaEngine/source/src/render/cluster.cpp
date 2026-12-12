// Кластерная геометрия: разбиение на кластеры, группы соседей, упрощение с закреплённой границей (квадрики),
// срезы для теней и выбор среза для экземпляра (обход иерархии сверху вниз)
#include "cluster.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <thread>
#include "../core/jobs.h"

namespace clu {
namespace {
struct Tri { uint32_t v[3]; };
struct Sph { vec3 c{0, 0, 0}; float r = 0; };
constexpr int GROUP = 8;   // кластеров в группе

inline uint32_t spread10(uint32_t x) {
  x &= 1023u; x = (x | (x << 16)) & 0xff0000ffu; x = (x | (x << 8)) & 0x0300f00fu; x = (x | (x << 4)) & 0x030c30c3u; x = (x | (x << 2)) & 0x09249249u; return x;
}
inline uint32_t morton(vec3 p, vec3 lo, float inv) {
  auto q = [&](float a, float l) { return (uint32_t)clampf((a - l) * inv, 0.f, 1023.f); };
  return spread10(q(p.x, lo.x)) | (spread10(q(p.y, lo.y)) << 1) | (spread10(q(p.z, lo.z)) << 2);
}
inline uint64_t ekey(uint32_t a, uint32_t b) { return a < b ? ((uint64_t)a << 32 | b) : ((uint64_t)b << 32 | a); }

// сфера по точкам (Риттер): две дальние точки, затем рост до охвата всех
Sph sphereOf(const vec3* P, const std::vector<Tri>& T) {
  Sph s; if (T.empty()) return s;
  vec3 a = P[T[0].v[0]], b = a; float bd = -1;
  for (auto& t : T) for (int k = 0; k < 3; k++) { vec3 d = P[t.v[k]] - a; float l = dot(d, d); if (l > bd) { bd = l; b = P[t.v[k]]; } }
  vec3 c2 = b; bd = -1;
  for (auto& t : T) for (int k = 0; k < 3; k++) { vec3 d = P[t.v[k]] - b; float l = dot(d, d); if (l > bd) { bd = l; c2 = P[t.v[k]]; } }
  s.c = (b + c2) * .5f; s.r = std::sqrt(std::max(bd, 0.f)) * .5f;
  for (auto& t : T) for (int k = 0; k < 3; k++) {
    vec3 d = P[t.v[k]] - s.c; float l2 = dot(d, d);
    if (l2 > s.r * s.r) { float l = std::sqrt(l2), nr = (s.r + l) * .5f; s.c = s.c + d * ((nr - s.r) / l); s.r = nr; }
  }
  s.r = s.r * 1.0001f + 1e-6f * (std::fabs(s.c.x) + std::fabs(s.c.y) + std::fabs(s.c.z)) + 1e-9f;   // запас на округление
  return s;
}
// сфера, охватывающая обе (с запасом)
Sph merge(const Sph& a, const Sph& b) {
  vec3 d = b.c - a.c; float l = length(d);
  if (l + b.r <= a.r) return a;
  if (l + a.r <= b.r) return b;
  Sph s; s.r = (l + a.r + b.r) * .5f; s.c = a.c + d * ((s.r - a.r) / std::max(l, 1e-20f)); s.r *= 1.00001f; return s;
}
// конус нормалей граней: ось — средняя нормаль, синус половины угла (2 — слишком широкий, не отсекать)
void coneOf(const vec3* P, const std::vector<Tri>& T, vec3& axis, float& sinA) {
  vec3 s{0, 0, 0}; axis = {0, 0, 1}; sinA = 2;
  for (auto& t : T) { vec3 n = cross(P[t.v[1]] - P[t.v[0]], P[t.v[2]] - P[t.v[0]]); float l = length(n); if (l > 0) s += n / l; }
  float sl = length(s); if (sl < 1e-6f) return;
  axis = s / sl; float mind = 1;
  for (auto& t : T) { vec3 n = cross(P[t.v[1]] - P[t.v[0]], P[t.v[2]] - P[t.v[0]]); float l = length(n); if (l > 0) mind = std::min(mind, dot(n / l, axis)); }
  if (mind > .1f) sinA = std::sqrt(std::max(0.f, 1 - mind * mind));
}

struct Quad { double a[10]; double w; };
inline void quadAdd(Quad& q, const Quad& o) { for (int i = 0; i < 10; i++) q.a[i] += o.a[i]; q.w += o.w; }
inline double quadEval(const Quad& q, const double* p) {
  const double *a = q.a, x = p[0], y = p[1], z = p[2];
  return a[0] * x * x + a[4] * y * y + a[7] * z * z + 2 * (a[1] * x * y + a[2] * x * z + a[5] * y * z) + 2 * (a[3] * x + a[6] * y + a[8] * z) + a[9];
}

// рабочие массивы одного потока
struct Scratch {
  std::vector<int> vloc;                  // глобальная вершина → местная (-1)
  std::vector<uint32_t> verts;            // местная → глобальная
  std::vector<int> beg, fill, adj, vstamp, tstamp, mark, mark2;
  std::vector<char> assigned, alive, lock, plock;
  std::vector<vec3> cen; std::vector<uint64_t> keys, ek; std::vector<uint32_t> cand;
  std::vector<Tri> lt; std::vector<double> dp; std::vector<Quad> q; std::vector<int> gcnt;
  struct Cand { double key, e; uint32_t a, b; };
  std::vector<Cand> cands; int stamp = 0;
};

// местные номера вершин для набора треугольников
void localize(const std::vector<Tri>& T, Scratch& S) {
  S.verts.clear();
  for (auto& t : T) for (int k = 0; k < 3; k++) { uint32_t g = t.v[k]; if (S.vloc[g] < 0) { S.vloc[g] = (int)S.verts.size(); S.verts.push_back(g); } }
}
void unlocalize(Scratch& S) { for (uint32_t g : S.verts) S.vloc[g] = -1; }
// смежность вершина → треугольники (CSR); tri(i) — местные вершины треугольника i, живой ли он — ok(i)
template<class TF, class OK> void buildAdj(size_t nt, size_t nl, Scratch& S, TF tri, OK ok) {
  S.beg.assign(nl + 1, 0);
  for (size_t i = 0; i < nt; i++) if (ok(i)) { const uint32_t* v = tri(i); for (int k = 0; k < 3; k++) S.beg[v[k] + 1]++; }
  for (size_t i = 0; i < nl; i++) S.beg[i + 1] += S.beg[i];
  S.fill.assign(S.beg.begin(), S.beg.end() - 1); S.adj.resize((size_t)S.beg[nl]);
  for (size_t i = 0; i < nt; i++) if (ok(i)) { const uint32_t* v = tri(i); for (int k = 0; k < 3; k++) S.adj[S.fill[v[k]]++] = (int)i; }
}

// разбиение на кластеры до MAXTRI треугольников: жадный рост от затравки (по кривой Мортона) —
// сначала треугольники без новых вершин, затем ближайшие к центру; связность — через общие вершины
void partition(const vec3* P, const std::vector<Tri>& T, Scratch& S, std::vector<std::vector<Tri>>& out) {
  out.clear(); size_t n = T.size(); if (!n) return;
  if (n <= (size_t)MAXTRI) { out.push_back(T); return; }
  localize(T, S); size_t nl = S.verts.size();
  std::vector<Tri>& L = S.lt; L.resize(n);
  for (size_t i = 0; i < n; i++) for (int k = 0; k < 3; k++) L[i].v[k] = (uint32_t)S.vloc[T[i].v[k]];
  buildAdj(n, nl, S, [&](size_t i) { return L[i].v; }, [](size_t) { return true; });
  S.cen.resize(n); AABB bb; double area = 0;
  for (size_t i = 0; i < n; i++) {
    vec3 a = P[T[i].v[0]], b = P[T[i].v[1]], c = P[T[i].v[2]]; S.cen[i] = (a + b + c) * (1.f / 3.f); bb.add(S.cen[i]);
    area += .5 * (double)length(cross(b - a, c - a));
  }
  vec3 ext = bb.hi - bb.lo; float inv = 1023.f / std::max(std::max(ext.x, ext.y), std::max(ext.z, 1e-20f));
  S.keys.resize(n); for (size_t i = 0; i < n; i++) S.keys[i] = ((uint64_t)morton(S.cen[i], bb.lo, inv) << 32) | (uint64_t)i;
  std::sort(S.keys.begin(), S.keys.end());
  float R = std::sqrt((float)(area / (double)n) * MAXTRI / PI) + 1e-12f;   // ожидаемый радиус кластера
  S.assigned.assign(n, 0); S.tstamp.assign(n, -1); S.vstamp.assign(nl, -1);
  std::vector<uint32_t> cur; cur.reserve(MAXTRI);
  size_t cursor = 0; int cid = 0;
  for (;;) {
    while (cursor < n && S.assigned[(uint32_t)S.keys[cursor]]) cursor++;
    if (cursor >= n) break;
    cur.clear(); S.cand.clear(); vec3 cs{0, 0, 0};
    auto add = [&](uint32_t t) {
      S.assigned[t] = 1; cur.push_back(t); cs += S.cen[t];
      for (int k = 0; k < 3; k++) { uint32_t l = L[t].v[k]; S.vstamp[l] = cid;
        for (int a = S.beg[l]; a < S.beg[l + 1]; a++) { uint32_t u = (uint32_t)S.adj[a]; if (!S.assigned[u] && S.tstamp[u] != cid) { S.tstamp[u] = cid; S.cand.push_back(u); } } }
    };
    add((uint32_t)S.keys[cursor]);
    while (cur.size() < (size_t)MAXTRI) {
      vec3 ctr = cs * (1.f / (float)cur.size()); int best = -1; float bs = 1e30f;
      for (size_t k = 0; k < S.cand.size();) {
        uint32_t t = S.cand[k]; if (S.assigned[t]) { S.cand[k] = S.cand.back(); S.cand.pop_back(); continue; }
        int sh = (S.vstamp[L[t].v[0]] == cid) + (S.vstamp[L[t].v[1]] == cid) + (S.vstamp[L[t].v[2]] == cid);
        float sc = (float)(3 - sh) + length(S.cen[t] - ctr) / R;
        if (sc < bs) { bs = sc; best = (int)t; }
        k++;
      }
      if (best < 0) {   // соседей нет: следующий свободный по кривой Мортона, если он недалеко
        size_t c2 = cursor; while (c2 < n && S.assigned[(uint32_t)S.keys[c2]]) c2++;
        if (c2 >= n || length(S.cen[(uint32_t)S.keys[c2]] - ctr) > 2.5f * R) break;
        best = (int)(uint32_t)S.keys[c2];
      }
      add((uint32_t)best);
    }
    out.emplace_back(); out.back().reserve(cur.size()); for (uint32_t t : cur) out.back().push_back(T[t]); cid++;
  }
  unlocalize(S);
}

// упрощение группы до target треугольников схлопыванием рёбер (вершина переходит в соседнюю, новых вершин нет).
// Закреплены: граница группы (вершина есть у треугольников вне группы), открытые края и швы (ребро у одного
// треугольника), неманифолдные рёбра. Ошибка — среднеквадратичное расстояние до плоскостей исходных граней.
void simplify(const vec3* P, const std::vector<Tri>& in, size_t target, const std::vector<int>& cutCount, Scratch& S, std::vector<Tri>& out, float& err) {
  out.clear(); err = 0; size_t nt = in.size(); if (!nt) return;
  localize(in, S); size_t nl = S.verts.size();
  std::vector<Tri>& L = S.lt; L.resize(nt);
  for (size_t i = 0; i < nt; i++) for (int k = 0; k < 3; k++) L[i].v[k] = (uint32_t)S.vloc[in[i].v[k]];
  double ctr[3] = {0, 0, 0};
  for (uint32_t g : S.verts) { ctr[0] += P[g].x; ctr[1] += P[g].y; ctr[2] += P[g].z; }
  for (double& x : ctr) x /= (double)nl;
  S.dp.resize(nl * 3);
  for (size_t l = 0; l < nl; l++) { const vec3& p = P[S.verts[l]]; S.dp[l * 3] = p.x - ctr[0]; S.dp[l * 3 + 1] = p.y - ctr[1]; S.dp[l * 3 + 2] = p.z - ctr[2]; }
  S.gcnt.assign(nl, 0); for (auto& t : L) for (int k = 0; k < 3; k++) S.gcnt[t.v[k]]++;
  S.lock.assign(nl, 0);
  for (size_t l = 0; l < nl; l++) if (cutCount[S.verts[l]] != S.gcnt[l]) S.lock[l] = 1;
  S.ek.clear(); for (auto& t : L) for (int k = 0; k < 3; k++) S.ek.push_back(ekey(t.v[k], t.v[(k + 1) % 3]));
  std::sort(S.ek.begin(), S.ek.end());
  for (size_t j = 0; j < S.ek.size();) { size_t k = j + 1; while (k < S.ek.size() && S.ek[k] == S.ek[j]) k++;
    if (k - j != 2) { S.lock[(uint32_t)(S.ek[j] >> 32)] = 1; S.lock[(uint32_t)S.ek[j]] = 1; } j = k; }
  // квадрики плоскостей граней (вес — площадь)
  S.q.assign(nl, Quad{});
  for (auto& t : L) {
    const double *p0 = &S.dp[t.v[0] * 3], *p1 = &S.dp[t.v[1] * 3], *p2 = &S.dp[t.v[2] * 3];
    double e1[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]}, e2[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
    double nx = e1[1] * e2[2] - e1[2] * e2[1], ny = e1[2] * e2[0] - e1[0] * e2[2], nz = e1[0] * e2[1] - e1[1] * e2[0];
    double ln = std::sqrt(nx * nx + ny * ny + nz * nz); if (ln < 1e-30) continue;
    nx /= ln; ny /= ln; nz /= ln; double d = -(nx * p0[0] + ny * p0[1] + nz * p0[2]), w = ln * .5;
    Quad pq{{nx * nx * w, nx * ny * w, nx * nz * w, nx * d * w, ny * ny * w, ny * nz * w, ny * d * w, nz * nz * w, nz * d * w, d * d * w}, w};
    for (int k = 0; k < 3; k++) quadAdd(S.q[t.v[k]], pq);
  }
  S.alive.assign(nt, 1); size_t na = nt; double maxE = 0;
  S.plock.resize(nl); S.mark.assign(nl, 0); S.mark2.assign(nl, 0); S.stamp = 0;
  auto has = [&](const Tri& t, uint32_t v) { return t.v[0] == v || t.v[1] == v || t.v[2] == v; };
  for (int pass = 0; pass < 16 && na > target; pass++) {
    buildAdj(nt, nl, S, [&](size_t i) { return L[i].v; }, [&](size_t i) { return S.alive[i] != 0; });
    S.ek.clear(); for (size_t i = 0; i < nt; i++) if (S.alive[i]) for (int k = 0; k < 3; k++) S.ek.push_back(ekey(L[i].v[k], L[i].v[(k + 1) % 3]));
    std::sort(S.ek.begin(), S.ek.end()); S.ek.erase(std::unique(S.ek.begin(), S.ek.end()), S.ek.end());
    S.cands.clear();
    for (uint64_t e : S.ek) {
      uint32_t u = (uint32_t)(e >> 32), v = (uint32_t)e;
      for (int dir = 0; dir < 2; dir++) {
        uint32_t a = dir ? v : u, b = dir ? u : v; if (S.lock[a]) continue;
        Quad qq = S.q[a]; quadAdd(qq, S.q[b]);
        double ev = std::max(0.0, quadEval(qq, &S.dp[b * 3]) / std::max(qq.w, 1e-30));
        const double *pa = &S.dp[a * 3], *pb = &S.dp[b * 3]; double l2 = (pa[0] - pb[0]) * (pa[0] - pb[0]) + (pa[1] - pb[1]) * (pa[1] - pb[1]) + (pa[2] - pb[2]) * (pa[2] - pb[2]);
        S.cands.push_back({ev + 1e-3 * l2, ev, a, b});   // короткие рёбра — раньше (ровные места остаются аккуратными)
      }
    }
    std::sort(S.cands.begin(), S.cands.end(), [](const Scratch::Cand& x, const Scratch::Cand& y) { return x.key < y.key; });
    std::fill(S.plock.begin(), S.plock.end(), 0);
    int done = 0;
    for (const auto& c : S.cands) {
      if (na <= target) break;
      uint32_t a = c.a, b = c.b; if (S.plock[a] || S.plock[b] || S.lock[a]) continue;
      // условие связи: общих соседей столько же, сколько треугольников на ребре (иначе получится складка)
      S.stamp++; int shared = 0, common = 0;
      for (int j = S.beg[a]; j < S.beg[a + 1]; j++) { const Tri& t = L[S.adj[j]]; if (!S.alive[S.adj[j]]) continue; if (has(t, b)) shared++; for (int k = 0; k < 3; k++) S.mark[t.v[k]] = S.stamp; }
      for (int j = S.beg[b]; j < S.beg[b + 1]; j++) { const Tri& t = L[S.adj[j]]; if (!S.alive[S.adj[j]]) continue;
        for (int k = 0; k < 3; k++) { uint32_t w = t.v[k]; if (w == a || w == b) continue; if (S.mark[w] == S.stamp && S.mark2[w] != S.stamp) { S.mark2[w] = S.stamp; common++; } } }
      if (common > shared) continue;
      // переворот граней: новая нормаль не должна отклоняться от старой больше чем на ~78°
      bool bad = false;
      for (int j = S.beg[a]; j < S.beg[a + 1] && !bad; j++) { int ti = S.adj[j]; if (!S.alive[ti]) continue; const Tri& t = L[ti]; if (has(t, b)) continue;
        const double* p[3]; const double* q2[3];
        for (int k = 0; k < 3; k++) { p[k] = &S.dp[t.v[k] * 3]; q2[k] = t.v[k] == a ? &S.dp[b * 3] : p[k]; }
        auto nrm = [](const double* const* v, double* n) { double e1[3] = {v[1][0] - v[0][0], v[1][1] - v[0][1], v[1][2] - v[0][2]}, e2[3] = {v[2][0] - v[0][0], v[2][1] - v[0][1], v[2][2] - v[0][2]};
          n[0] = e1[1] * e2[2] - e1[2] * e2[1]; n[1] = e1[2] * e2[0] - e1[0] * e2[2]; n[2] = e1[0] * e2[1] - e1[1] * e2[0]; };
        double n0[3], n1[3]; nrm(p, n0); nrm(q2, n1);
        double l0 = std::sqrt(n0[0] * n0[0] + n0[1] * n0[1] + n0[2] * n0[2]), l1 = std::sqrt(n1[0] * n1[0] + n1[1] * n1[1] + n1[2] * n1[2]);
        if (l1 <= 1e-30) { bad = true; break; }
        if (l0 > 1e-30 && n0[0] * n1[0] + n0[1] * n1[1] + n0[2] * n1[2] < .2 * l0 * l1) bad = true;
      }
      if (bad) continue;
      for (int j = S.beg[a]; j < S.beg[a + 1]; j++) { int ti = S.adj[j]; if (!S.alive[ti]) continue; Tri& t = L[ti];
        for (int k = 0; k < 3; k++) S.plock[t.v[k]] = 1;
        if (has(t, b)) { S.alive[ti] = 0; na--; } else for (int k = 0; k < 3; k++) if (t.v[k] == a) t.v[k] = b; }
      quadAdd(S.q[b], S.q[a]); S.lock[a] = 1; maxE = std::max(maxE, c.e); done++;
    }
    if (!done) break;
  }
  out.reserve(na);
  for (size_t i = 0; i < nt; i++) if (S.alive[i]) out.push_back({{S.verts[L[i].v[0]], S.verts[L[i].v[1]], S.verts[L[i].v[2]]}});
  err = (float)std::sqrt(maxE);
  unlocalize(S);
}

struct CT { std::vector<Tri> t; Sph s, lod; vec3 axis{0, 0, 1}; float cs = 2, err = 0; int src = -1, parent = -1; bool lead = false; };

// группы до GROUP соседних кластеров (соседи — общие рёбра границы); затравки — по кривой Мортона
void groupClusters(const std::vector<CT>& C, const std::vector<int>& ids, std::vector<std::vector<int>>& groups) {
  size_t n = ids.size(); groups.clear();
  if (n <= (size_t)GROUP) { groups.push_back(ids); return; }
  std::vector<std::pair<uint64_t, uint32_t>> be; std::vector<uint64_t> tmp;
  for (size_t i = 0; i < n; i++) {
    tmp.clear(); for (auto& t : C[ids[i]].t) for (int k = 0; k < 3; k++) tmp.push_back(ekey(t.v[k], t.v[(k + 1) % 3]));
    std::sort(tmp.begin(), tmp.end());
    for (size_t j = 0; j < tmp.size();) { size_t k = j + 1; while (k < tmp.size() && tmp[k] == tmp[j]) k++; if (k - j == 1) be.push_back({tmp[j], (uint32_t)i}); j = k; }
  }
  std::sort(be.begin(), be.end());
  std::vector<uint64_t> pairs;
  for (size_t j = 0; j < be.size();) { size_t k = j + 1; while (k < be.size() && be[k].first == be[j].first) k++;
    for (size_t x = j; x < k; x++) for (size_t y = x + 1; y < k; y++) if (be[x].second != be[y].second) pairs.push_back(ekey(be[x].second, be[y].second));
    j = k; }
  std::sort(pairs.begin(), pairs.end());
  std::vector<int> abeg(n + 1, 0); std::vector<std::pair<uint64_t, int>> runs;
  for (size_t j = 0; j < pairs.size();) { size_t k = j + 1; while (k < pairs.size() && pairs[k] == pairs[j]) k++; runs.push_back({pairs[j], (int)(k - j)}); j = k; }
  for (auto& r : runs) { abeg[(uint32_t)(r.first >> 32) + 1]++; abeg[(uint32_t)r.first + 1]++; }
  for (size_t i = 0; i < n; i++) abeg[i + 1] += abeg[i];
  std::vector<int> af(abeg.begin(), abeg.end() - 1); std::vector<std::pair<int, int>> al((size_t)abeg[n]);
  for (auto& r : runs) { int a = (int)(r.first >> 32), b = (int)(uint32_t)r.first; al[af[a]++] = {b, r.second}; al[af[b]++] = {a, r.second}; }
  AABB bb; for (int id : ids) bb.add(C[id].s.c);
  vec3 ext = bb.hi - bb.lo; float inv = 1023.f / std::max(std::max(ext.x, ext.y), std::max(ext.z, 1e-20f));
  std::vector<uint64_t> keys(n); for (size_t i = 0; i < n; i++) keys[i] = ((uint64_t)morton(C[ids[i]].s.c, bb.lo, inv) << 32) | (uint64_t)i;
  std::sort(keys.begin(), keys.end());
  std::vector<char> used(n, 0); std::vector<int> gof(n, -1); std::vector<std::pair<int, int>> acc; std::vector<std::vector<int>> gp;
  for (uint64_t key : keys) {
    int i = (int)(uint32_t)key; if (used[i]) continue;
    std::vector<int> g{i}; used[i] = 1;
    while (g.size() < (size_t)GROUP) {
      acc.clear();
      for (int m : g) for (int j = abeg[m]; j < abeg[m + 1]; j++) { int nb = al[j].first; if (used[nb]) continue;
        bool f = false; for (auto& a : acc) if (a.first == nb) { a.second += al[j].second; f = true; break; } if (!f) acc.push_back({nb, al[j].second}); }
      if (acc.empty()) break;
      auto best = std::max_element(acc.begin(), acc.end(), [](const std::pair<int, int>& x, const std::pair<int, int>& y) { return x.second < y.second || (x.second == y.second && x.first > y.first); });
      used[best->first] = 1; g.push_back(best->first);
    }
    for (int m : g) gof[m] = (int)gp.size();
    gp.push_back(std::move(g));
  }
  // одиночек — к соседней группе (одна граница целиком закреплена — сама не упростится)
  for (size_t gi = 0; gi < gp.size(); gi++) {
    if (gp[gi].size() != 1) continue;
    int m = gp[gi][0], to = -1, bw = 0;
    for (int j = abeg[m]; j < abeg[m + 1]; j++) { int og = gof[al[j].first]; if (og != (int)gi && og >= 0 && gp[og].size() < (size_t)GROUP + 4 && al[j].second > bw) { bw = al[j].second; to = og; } }
    if (to >= 0) { gp[to].push_back(m); gof[m] = to; gp[gi].clear(); }
  }
  for (auto& g : gp) if (!g.empty()) { groups.emplace_back(); for (int m : g) groups.back().push_back(ids[m]); }
}

// по «дорожкам» пула: у каждой своя память для рабочих данных, работа — из общего счётчика
template<class F> void parallelFor(size_t n, std::vector<Scratch>& SS, F&& f) {
  std::atomic<size_t> next{0}; size_t nt = std::min(SS.size(), n);
  auto work = [&](Scratch* S) { for (;;) { size_t i = next++; if (i >= n) break; f(i, *S); } };
  if (nt <= 1) { work(&SS[0]); return; }
  jobs::lanes(nt, [&](size_t k) { work(&SS[k]); });
}
}   // namespace

bool build(const float* pos, size_t stride, size_t nv, const uint32_t* idx, size_t ni, Mesh& out) {
  out = Mesh(); if (!pos || !idx || nv == 0 || ni < 3) return false;
  std::vector<vec3> P(nv); for (size_t i = 0; i < nv; i++) std::memcpy(&P[i], (const uint8_t*)pos + i * stride, sizeof(vec3));
  std::vector<Tri> tris; tris.reserve(ni / 3);
  for (size_t i = 0; i + 2 < ni; i += 3) { uint32_t a = idx[i], b = idx[i + 1], c = idx[i + 2];
    if (a >= nv || b >= nv || c >= nv || a == b || b == c || a == c) continue;
    tris.push_back({{a, b, c}}); }
  if (tris.size() < (size_t)MAXTRI * 4) return false;
  // дорожек — по ядрам (до 16), но рабочие данные всех дорожек — не больше ~512 МБ (у огромной сетки — меньше дорожек)
  size_t nth = std::min<size_t>(std::max(jobs::threads(), 1), 16), perLane = nv * sizeof(int) + (4u << 20);   // vloc на всю сетку + куски
  nth = std::max<size_t>(1, std::min(nth, (size_t)(512u << 20) / perLane));
  std::vector<Scratch> SS(nth); for (auto& s : SS) s.vloc.assign(nv, -1);
  // исходный уровень: треугольники по кривой Мортона, куски по 32 тыс. делятся на кластеры параллельно
  { AABB bb; for (auto& t : tris) bb.add((P[t.v[0]] + P[t.v[1]] + P[t.v[2]]) * (1.f / 3.f));
    vec3 ext = bb.hi - bb.lo; float inv = 1023.f / std::max(std::max(ext.x, ext.y), std::max(ext.z, 1e-20f));
    std::vector<uint64_t> keys(tris.size());
    for (size_t i = 0; i < tris.size(); i++) keys[i] = ((uint64_t)morton((P[tris[i].v[0]] + P[tris[i].v[1]] + P[tris[i].v[2]]) * (1.f / 3.f), bb.lo, inv) << 32) | (uint64_t)i;
    std::sort(keys.begin(), keys.end());
    std::vector<Tri> sorted(tris.size()); for (size_t i = 0; i < tris.size(); i++) sorted[i] = tris[(uint32_t)keys[i]];
    tris.swap(sorted); }
  std::vector<CT> C;
  {
    const size_t CH = 32768; size_t nc = (tris.size() + CH - 1) / CH;
    std::vector<std::vector<std::vector<Tri>>> parts(nc);
    parallelFor(nc, SS, [&](size_t c, Scratch& S) {
      std::vector<Tri> sub(tris.begin() + c * CH, tris.begin() + std::min(tris.size(), (c + 1) * CH)); partition(P.data(), sub, S, parts[c]); });
    for (auto& pc : parts) for (auto& p : pc) { CT ct; ct.t = std::move(p); C.push_back(std::move(ct)); }
    parallelFor(C.size(), SS, [&](size_t i, Scratch&) { CT& c = C[i]; c.s = sphereOf(P.data(), c.t); c.lod = c.s; coneOf(P.data(), c.t, c.axis, c.cs); });
  }
  // уровни: группа соседей → упрощение вдвое → новые кластеры; не упростившиеся переходят на следующий круг
  std::vector<int> cur(C.size()); for (size_t i = 0; i < C.size(); i++) cur[i] = (int)i;
  std::vector<int> cutCount(nv, 0); std::vector<Group> G; int levels = 0;
  for (int round = 0; round < 40 && cur.size() > 1; round++) {
    std::fill(cutCount.begin(), cutCount.end(), 0);
    for (int id : cur) for (auto& t : C[id].t) for (int k = 0; k < 3; k++) cutCount[t.v[k]]++;
    std::vector<std::vector<int>> groups; groupClusters(C, cur, groups);
    struct GO { bool ok = false; float err = 0; std::vector<std::vector<Tri>> parts; };
    std::vector<GO> go(groups.size());
    parallelFor(groups.size(), SS, [&](size_t g, Scratch& S) {
      std::vector<Tri> in; for (int id : groups[g]) in.insert(in.end(), C[id].t.begin(), C[id].t.end());
      std::vector<Tri> res; float e = 0; simplify(P.data(), in, in.size() / 2, cutCount, S, res, e);
      if (res.empty() || res.size() * 100 > in.size() * 85) return;   // почти не упростилась — оставить как есть
      go[g].ok = true; go[g].err = e; partition(P.data(), res, S, go[g].parts);
    });
    std::vector<int> next; bool progress = false;
    for (size_t g = 0; g < groups.size(); g++) {
      if (!go[g].ok) { next.insert(next.end(), groups[g].begin(), groups[g].end()); continue; }
      progress = true; int gid = (int)G.size();
      float cmax = 0; Sph s = C[groups[g][0]].lod;
      for (int id : groups[g]) { cmax = std::max(cmax, C[id].err); s = merge(s, C[id].lod); C[id].parent = gid; }
      Group gr; gr.c = s.c; gr.r = s.r; gr.err = cmax + go[g].err; gr.children = groups[g]; G.push_back(std::move(gr));
      for (size_t k = 0; k < go[g].parts.size(); k++) {
        CT ct; ct.t = std::move(go[g].parts[k]); ct.lod = s; ct.err = G[gid].err; ct.src = gid; ct.lead = k == 0;
        ct.s = sphereOf(P.data(), ct.t); coneOf(P.data(), ct.t, ct.axis, ct.cs);
        next.push_back((int)C.size()); C.push_back(std::move(ct));
      }
    }
    if (!progress) break;
    cur.swap(next); levels++;
  }
  // результат: индексы кластеров подряд (исходный уровень первым)
  size_t total = 0; for (auto& c : C) total += c.t.size() * 3;
  out.idx.reserve(total + total / 3); out.cl.resize(C.size());
  for (size_t i = 0; i < C.size(); i++) {
    const CT& c = C[i]; Cluster& o = out.cl[i];
    o.c = c.s.c; o.r = c.s.r; o.axis = c.axis; o.coneSin = c.cs; o.lc = c.lod.c; o.lr = c.lod.r; o.err = c.err; o.src = c.src; o.parent = c.parent; o.lead = c.lead;
    o.first = (uint32_t)out.idx.size(); for (auto& t : c.t) { out.idx.push_back(t.v[0]); out.idx.push_back(t.v[1]); out.idx.push_back(t.v[2]); }
    o.count = (uint32_t)(out.idx.size() - o.first);
    if (c.src < 0) out.baseCount = (uint32_t)out.idx.size();
  }
  out.gr = std::move(G); out.roots = cur; out.levels = levels;
  // срезы для теней: примерно в 4, 16 и 64 раза меньше треугольников
  out.cuts.push_back({0, out.baseCount, 0.f});
  std::vector<float> errs; for (auto& g : out.gr) errs.push_back(g.err);
  std::sort(errs.begin(), errs.end()); errs.erase(std::unique(errs.begin(), errs.end()), errs.end());
  auto inCut = [&](const Cluster& c, float E) { return c.err <= E && (c.parent < 0 || out.gr[c.parent].err > E); };
  auto cutSize = [&](float E) { size_t n = 0; for (auto& c : out.cl) if (inCut(c, E)) n += c.count; return n; };
  size_t prev = out.baseCount;
  for (int k = 1; k <= 3 && !errs.empty(); k++) {
    size_t want = (size_t)out.baseCount >> (2 * k), lo = 0, hi = errs.size() - 1;
    if (cutSize(errs[hi]) <= want) { while (lo < hi) { size_t mid = (lo + hi) / 2; if (cutSize(errs[mid]) <= want) hi = mid; else lo = mid + 1; } }
    else lo = hi;
    float E = errs[lo]; size_t cnt = cutSize(E);
    if (cnt * 10 >= prev * 9) break;   // не грубее прошлого — дальше некуда
    std::vector<uint32_t> part; part.reserve(cnt);
    for (auto& c : out.cl) if (inCut(c, E)) part.insert(part.end(), out.idx.begin() + c.first, out.idx.begin() + c.first + c.count);
    Cut ct; ct.first = (uint32_t)out.idx.size(); ct.count = (uint32_t)part.size(); ct.err = E;
    out.idx.insert(out.idx.end(), part.begin(), part.end()); out.cuts.push_back(ct); prev = cnt;
  }
  return true;
}

float maxScale(const mat4& M) {
  float a = M.m[0] * M.m[0] + M.m[1] * M.m[1] + M.m[2] * M.m[2], b = M.m[4] * M.m[4] + M.m[5] * M.m[5] + M.m[6] * M.m[6], c = M.m[8] * M.m[8] + M.m[9] * M.m[9] + M.m[10] * M.m[10];
  return std::sqrt(std::max(a, std::max(b, c)));
}
int cutFor(const Mesh& m, float scale, float tol) {
  int k = 0; for (int i = 1; i < (int)m.cuts.size(); i++) if (m.cuts[i].err * scale <= tol) k = i; return k;
}

// обход сверху вниз: кластер рисуется, если его ошибка на экране не больше tau (а у группы-родителя — больше,
// иначе до него не дошли бы); слишком грубый — спуск к деталям группы-источника (один раз, через первый её кластер)
void select(const Mesh& m, const mat4& M, const View& v, bool backface, std::vector<Hit>& out) {
  float sc = maxScale(M);
  vec3 c0{M.m[0], M.m[1], M.m[2]}, c1{M.m[4], M.m[5], M.m[6]}, c2{M.m[8], M.m[9], M.m[10]};
  float s0 = length(c0), s1 = length(c1), s2 = length(c2);
  bool uniform = std::fabs(s0 - s1) <= 1e-3f * sc && std::fabs(s0 - s2) <= 1e-3f * sc;
  backface = backface && uniform && dot(c0, cross(c1, c2)) > 0;   // зеркальные и неравномерно растянутые — без отсечения задних
  auto pe = [&](vec3 lc, float lr, float e) {
    if (e <= 0) return 0.f;
    if (v.ortho) return e * sc * v.pxScale;
    float d = std::max(length(xformPoint(M, lc) - v.cam) - lr * sc, v.znear);
    return e * sc / d * v.pxScale;
  };
  auto inFr = [&](vec3 c, float r) { for (int i = 0; i < v.nPlanes; i++) { const vec4& p = v.planes[i]; if (p.x * c.x + p.y * c.y + p.z * c.z + p.w < -r) return false; } return true; };
  static thread_local std::vector<int> st; st.assign(m.roots.begin(), m.roots.end());
  while (!st.empty()) {
    int ci = st.back(); st.pop_back(); const Cluster& C = m.cl[ci];
    float p = C.src < 0 ? 0.f : pe(C.lc, C.lr, C.err);
    if (p <= v.tau) {
      vec3 wc = xformPoint(M, C.c); float wr = C.r * sc;
      if (!inFr(wc, wr)) continue;
      if (backface && C.coneSin <= 1) {
        vec3 ax = normalize(xformDir(M, C.axis));
        if (v.ortho) { if (dot(ax, v.fwd) > C.coneSin) continue; }
        else { vec3 d = wc - v.cam; float D = length(d); if (D > wr && dot(ax, d) / D > C.coneSin + wr / D) continue; }
      }
      out.push_back({ci, wc, wr});
    } else if (C.lead) {
      const Group& G = m.gr[C.src];
      if (!inFr(xformPoint(M, G.c), G.r * sc)) continue;
      for (int k : G.children) st.push_back(k);
    }
  }
}
}
