// Quanta: ландшафт (Terrain3D) — см. terrain.h.
// Высоты и веса слоёв живут на процессоре (Data, общие у узлов с одним data_id), сетки кусков — на видеокарте (Gpu).
// Кусок строится заново, только когда его правили (chunkVer) или сменилась нужная детализация; за кадр — не больше бюджета вершин.
#include "terrain.h"
#include "world.h"
#include "../core/util.h"
#include "../gfx/res.h"
#include "../render/mesh.h"
#include <sdefl.h>
#include <stb_image.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <set>
#include <thread>
#include <unordered_map>

namespace terrain {
// ---------------- общее ----------------
static uint64_t frameNo() { return meshes::frameNo(); }
template <class F> static void parallelRows(int rows, F&& f) {   // строки — по потокам (каждая строка считается независимо: результат тот же)
  unsigned hw = std::thread::hardware_concurrency(); int nt = (int)std::max(1u, std::min(16u, hw ? hw : 1u));
  if (rows < 64 || nt == 1) { for (int r = 0; r < rows; r++) f(r); return; }
  std::atomic<int> next{0}; auto work = [&]() { for (int r; (r = next.fetch_add(1)) < rows;) f(r); };
  std::vector<std::thread> th; for (int k = 1; k < nt; k++) th.emplace_back(work);
  work(); for (auto& t : th) t.join();
}
static float srgb2lin(float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); }
static uint8_t lin2srgb8(float x) { x = saturate(x); float s = x <= .0031308f ? x * 12.92f : 1.055f * std::pow(x, 1 / 2.4f) - .055f; return (uint8_t)(s * 255.f + .5f); }
static uint64_t fnv(const void* p, size_t n, uint64_t h = 1469598103934665603ull) { const uint8_t* b = (const uint8_t*)p; for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; } return h; }
bool isTerrain(const Node* n) { return n && n->type == "Terrain3D"; }

// ---------------- шум (только сложение, умножение и floor: одинаково на любой машине) ----------------
static inline uint32_t hash2(int x, int y, uint32_t s) {
  uint32_t h = (uint32_t)x * 0x8da6b343u ^ (uint32_t)y * 0xd8163841u ^ (s + 0x9E3779B9u) * 0xcb1ab31fu;
  h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return h;
}
static inline float grad2(uint32_t h, float x, float y) {
  switch (h & 7) { case 0: return x + y; case 1: return x - y; case 2: return y - x; case 3: return -x - y;
    case 4: return x * 1.41421f; case 5: return -x * 1.41421f; case 6: return y * 1.41421f; default: return -y * 1.41421f; }
}
// градиентный шум, примерно −1..1; px, py — период решётки (0 — без повтора)
static float gnoise(float x, float y, uint32_t s, int px = 0, int py = 0) {
  float fx0 = std::floor(x), fy0 = std::floor(y); int xi = (int)fx0, yi = (int)fy0; float fx = x - fx0, fy = y - fy0;
  int x1 = xi + 1, y1 = yi + 1;
  if (px > 0) { xi = ((xi % px) + px) % px; x1 = ((x1 % px) + px) % px; }
  if (py > 0) { yi = ((yi % py) + py) % py; y1 = ((y1 % py) + py) % py; }
  float u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
  float a = grad2(hash2(xi, yi, s), fx, fy), b = grad2(hash2(x1, yi, s), fx - 1, fy), c = grad2(hash2(xi, y1, s), fx, fy - 1), d = grad2(hash2(x1, y1, s), fx - 1, fy - 1);
  return (a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v) * .75f;
}
// повторяющийся (для текстур): u, v — 0..1, P — клеток на сторону у первой октавы
static float pfbm(float u, float v, int P, int oct, float gain, uint32_t s) {
  float sum = 0, amp = 1, norm = 0; int p = P;
  for (int i = 0; i < oct; i++) { sum += gnoise(u * p, v * p, s + i * 101u, p, p) * amp; norm += amp; amp *= gain; p *= 2; }
  return sum / norm;
}
// без повтора (рельеф): каждая октава повёрнута — меньше «сетки»
static float fbmR(float x, float y, int oct, float gain, uint32_t s) {
  float sum = 0, amp = 1, norm = 0;
  for (int i = 0; i < oct; i++) { sum += gnoise(x, y, s + i * 101u) * amp; norm += amp; amp *= gain;
    float nx = (x * .8f - y * .6f) * 2.f + 17.3f, ny = (x * .6f + y * .8f) * 2.f - 9.1f; x = nx; y = ny; }
  return sum / norm;
}
static float ridged(float x, float y, int oct, float gain, uint32_t s) {   // гребни гор: 0..1, мелкие гребни — сильнее на крупных
  float sum = 0, amp = 1, norm = 0, w = 1;
  for (int i = 0; i < oct; i++) { float r = 1 - std::fabs(gnoise(x, y, s + i * 131u)); r *= r; r *= w; w = clampf(r * 1.6f, 0, 1);
    sum += r * amp; norm += amp; amp *= gain; float nx = (x * .8f - y * .6f) * 2.f + 5.7f, ny = (x * .6f + y * .8f) * 2.f + 13.1f; x = nx; y = ny; }
  return sum / norm;
}

// ---------------- генератор ----------------
Gen genOf(const Node* n) {
  Gen g; g.type = clampi(n->i("generator"), 0, 5); g.n = (128 << clampi(n->i("resolution"), 0, 4)) + 1; g.seed = n->i("seed");
  g.height = n->f("height"); g.size = std::max(n->f("size"), 1.f); g.rough = saturate(n->f("roughness")); g.erosion = saturate(n->f("erosion"));
  return g;
}
// гидравлическая эрозия каплями (как у Х. Бейера): капля катится вниз, размывает склон кистью радиуса 3 и откладывает осадок в низинах.
// Высоты — в «клетках» эталонной карты 257×257, иначе на мелкой сетке склоны пологие и вода почти ничего не уносит.
static void erode(std::vector<float>& H, int N, float amount, uint32_t seed) {
  int drops = (int)std::min(600000.f, amount * (float)N * N * .6f); if (drops <= 0 || N < 8) return;
  const float inertia = .05f, capF = 4, minCap = .01f, erodeS = .3f, depS = .3f, evap = .015f, grav = 4; const int life = 30, R = 3;
  float k = (N - 1) / 256.f; for (auto& v : H) v *= k;
  struct Tap { int dx, dy; float w; }; std::vector<Tap> taps;
  for (int dy = -R; dy <= R; dy++) for (int dx = -R; dx <= R; dx++) { float d = std::sqrt((float)(dx * dx + dy * dy)); if (d < R) taps.push_back({dx, dy, 1 - d / R}); }
  uint32_t rs = seed * 747796405u + 2891336453u; if (!rs) rs = 1;
  auto rnd = [&]() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (float)(rs >> 8) / 16777216.f; };
  auto sample = [&](float px, float py, float& gx, float& gy) {
    int x = (int)px, y = (int)py; float u = px - x, v = py - y; size_t i = (size_t)y * N + x;
    float a = H[i], b = H[i + 1], c = H[i + N], d = H[i + N + 1];
    gx = (b - a) * (1 - v) + (d - c) * v; gy = (c - a) * (1 - u) + (d - b) * u;
    return a * (1 - u) * (1 - v) + b * u * (1 - v) + c * (1 - u) * v + d * u * v;
  };
  const float lim = N - 1.001f;
  for (int q = 0; q < drops; q++) {
    float px = rnd() * lim, py = rnd() * lim, dx = 0, dy = 0, sp = 1, water = 1, sed = 0;
    for (int it = 0; it < life; it++) {
      int cx = (int)px, cy = (int)py; float u = px - cx, v = py - cy;
      float gx, gy, h0 = sample(px, py, gx, gy);
      dx = dx * inertia - gx * (1 - inertia); dy = dy * inertia - gy * (1 - inertia);
      float l = std::sqrt(dx * dx + dy * dy); if (l < 1e-9f) break;
      dx /= l; dy /= l; px += dx; py += dy;
      if (px < 0 || py < 0 || px >= lim || py >= lim) break;
      float g2x, g2y, dh = sample(px, py, g2x, g2y) - h0;
      float cap = std::max(-dh * sp * water * capF, minCap);
      size_t i = (size_t)cy * N + cx;
      if (sed > cap || dh > 0) {
        float dep = dh > 0 ? std::min(dh, sed) : (sed - cap) * depS; sed -= dep;
        H[i] += dep * (1 - u) * (1 - v); H[i + 1] += dep * u * (1 - v); H[i + N] += dep * (1 - u) * v; H[i + N + 1] += dep * u * v;
      } else {
        float er = std::min((cap - sed) * erodeS, -dh), ws = 0;
        for (auto& t : taps) { int x = cx + t.dx, y = cy + t.dy; if (x >= 0 && y >= 0 && x < N && y < N) ws += t.w; }
        if (ws > 0) for (auto& t : taps) { int x = cx + t.dx, y = cy + t.dy; if (x < 0 || y < 0 || x >= N || y >= N) continue;
          float e = er * t.w / ws; H[(size_t)y * N + x] -= e; sed += e; }
      }
      sp = std::sqrt(std::max(0.f, sp * sp - dh * grav));   // вниз (dh < 0) — быстрее
      water *= 1 - evap;
    }
  }
  for (auto& v : H) v /= k;
}
// нормированные высоты: суша 0..1, у острова и долины ниже 0 — дно моря и озера (уровень воды — 0)
static void heightsNorm(const Gen& g, std::vector<float>& H) {
  int n = g.n; H.assign((size_t)n * n, 0.f);
  if (g.type == 5) return;   // ровный
  uint32_t s = (uint32_t)g.seed * 2654435761u + 977u;
  int oct = clampi((int)std::lround(std::log2((float)(n - 1))) - 1, 6, 10);
  float gain = .38f + .26f * g.rough, inv = 1.f / (n - 1);
  std::vector<float> D((size_t)n * n);
  parallelRows(n, [&](int z) {
    for (int x = 0; x < n; x++) {
      float u = x * inv, v = z * inv;
      // искривление координат: хребты и долины не по линейке
      float wu = u + .06f * fbmR(u * 3 + 11.1f, v * 3 + 2.7f, 4, .5f, s + 7), wv = v + .06f * fbmR(u * 3 - 4.2f, v * 3 + 8.8f, 4, .5f, s + 9);
      float cx = wu - .5f, cz = wv - .5f; float r = 0;
      switch (g.type) {
        case 0: r = fbmR(wu * 2.6f, wv * 2.6f, oct, gain, s); break;
        case 1: r = ridged(wu * 2.2f, wv * 2.2f, oct, gain + .08f, s) * .85f + fbmR(wu * 1.3f, wv * 1.3f, 4, .5f, s + 3) * .3f; break;
        case 2: r = fbmR(wu * 3.f, wv * 3.f, oct, gain, s); break;
        case 3: r = ridged(wu * 2.4f, wv * 2.4f, oct, gain + .05f, s); break;
        default: r = fbmR(wu * 2.2f, wv * 2.2f, oct, gain, s); break;
      }
      H[(size_t)z * n + x] = r; D[(size_t)z * n + x] = std::sqrt(cx * cx + cz * cz);
    }
  });
  float mn = 1e30f, mx = -1e30f; for (float v : H) { mn = std::min(mn, v); mx = std::max(mx, v); }
  float k = mx > mn ? 1.f / (mx - mn) : 0.f;
  parallelRows(n, [&](int z) {
    for (int x = 0; x < n; x++) { size_t i = (size_t)z * n + x; float t = (H[i] - mn) * k, d = D[i], h;
      switch (g.type) {
        case 0: h = std::pow(t, 1.25f); break;                                                   // холмы
        case 1: h = std::pow(t, 1.7f); break;                                                    // горы: острые вершины, пологие долины
        case 2: { float m = 1 - sstep(.26f, .47f, d); h = m * (.1f + .9f * std::pow(t, 1.3f)) - (1 - m) * .2f; break; }   // остров в море
        case 3: { float mm = sstep(.12f, .44f, d); h = .08f + .05f * t + .87f * std::pow(t, 1.5f) * mm;                 // горы вокруг долины
          h = lerpf(h, -.12f, 1 - sstep(.07f, .17f, d)); break; }                                                        // озеро посередине
        default: { float b = std::pow(t, 1.1f), q = b * 5, fl = std::floor(q); h = lerpf(b, (fl + sstep(.4f, .6f, q - fl)) / 5, .8f); break; }   // плато: уступы
      }
      H[i] = h; }
  });
}
static void generateNorm(const Gen& g, std::vector<float>& H) {
  heightsNorm(g, H); if (g.type == 5 || g.erosion <= 0) return;
  int n = g.n; uint32_t es = (uint32_t)g.seed * 69069u + 1234567u;
  if (n <= 513) { erode(H, n, g.erosion, es); return; }
  // большая сетка: эрозия на 513×513 (те же долины при любой детализации), поправка — на полную сетку
  int st = (n - 1) / 512, m = 513; std::vector<float> L((size_t)m * m);
  for (int z = 0; z < m; z++) for (int x = 0; x < m; x++) L[(size_t)z * m + x] = H[(size_t)z * st * n + (size_t)x * st];
  std::vector<float> L0 = L; erode(L, m, g.erosion, es);
  for (size_t i = 0; i < L.size(); i++) L[i] -= L0[i];
  parallelRows(n, [&](int z) { float fz = (float)z / st; int z0 = std::min((int)fz, m - 2); float v = fz - z0;
    for (int x = 0; x < n; x++) { float fx = (float)x / st; int x0 = std::min((int)fx, m - 2); float u = fx - x0; size_t i = (size_t)z0 * m + x0;
      H[(size_t)z * n + x] += L[i] * (1 - u) * (1 - v) + L[i + 1] * u * (1 - v) + L[i + m] * (1 - u) * v + L[i + m + 1] * u * v; } });
}
static uint32_t packW(float a, float b, float c, float d) {   // веса → 4 байта с суммой 255
  float s = a + b + c + d; if (s <= 1e-6f) return 255u;
  float w[4] = {a / s, b / s, c / s, d / s}; int q[4], tot = 0, big = 0;
  for (int i = 0; i < 4; i++) { q[i] = (int)(w[i] * 255.f + .5f); tot += q[i]; if (w[i] > w[big]) big = i; }
  q[big] = clampi(q[big] + 255 - tot, 0, 255);
  return (uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24;
}
// раскраска по высоте и склонам: скалы на крутом, снег на вершинах гор, песок у воды, остальное — трава
static void autoSplat(Data& d) {
  int n = d.n; d.splat.assign((size_t)n * n, 255u); if (n < 2) return;
  float cell = d.cell(), range = std::max(d.maxH - d.minH, 1e-3f); int type = d.gen.type; uint32_t s = (uint32_t)d.gen.seed * 31u + 5u;
  bool water = type == 2 || type == 3, snowy = type == 1;
  parallelRows(n, [&](int z) {
    for (int x = 0; x < n; x++) {
      float y = d.h[(size_t)z * n + x];
      float gx = (d.at(x + 1, z) - d.at(x - 1, z)) / (cell * (x > 0 && x < n - 1 ? 2 : 1)), gz = (d.at(x, z + 1) - d.at(x, z - 1)) / (cell * (z > 0 && z < n - 1 ? 2 : 1));
      float ny = 1 / std::sqrt(1 + gx * gx + gz * gz);
      float wx = x * cell, wz = z * cell, n1 = gnoise(wx * .11f, wz * .11f, s), n2 = gnoise(wx * .031f, wz * .031f, s + 1);
      float rock = sstep(.84f, .72f, ny + n1 * .035f), t = (y - d.minH) / range;
      float snow = snowy ? sstep(.6f, .74f, t + n2 * .06f) * sstep(.5f, .7f, ny) : 0.f;
      float sand = water ? sstep(1.6f, .6f, y + n1 * .4f) : 0.f;
      float rest = 1 - rock, ws = snow * rest; rest -= ws; float wa = sand * rest; rest -= wa;
      d.splat[(size_t)z * n + x] = packW(rest, rock, wa, ws);
    }
  });
}
static void generate(Data& d, const Gen& g) {
  double t0 = nowSec();
  std::vector<float> H; generateNorm(g, H);
  d.n = g.n; d.size = g.size; d.h.resize(H.size()); for (size_t i = 0; i < H.size(); i++) d.h[i] = H[i] * g.height;
  d.gen = g; d.rev = 0; d.bounds(); autoSplat(d); d.allStale(); d.ver++; d.gver++;
  double dt = nowSec() - t0; if (dt > .25) logf("Ландшафт: рельеф %d×%d построен за %.2f с", g.n, g.n, dt);
}
// нетронутый рельеф, сменились только высота или сторона: высоты — пропорционально, слои — заново
static void rescale(Data& d, const Gen& g) {
  float k = g.height / d.gen.height; for (auto& v : d.h) v *= k;
  d.size = g.size; d.gen = g; d.bounds(); autoSplat(d); d.allStale(); d.ver++; d.gver++;
}

// ---------------- Data ----------------
float Data::height(float x, float z) const {
  if (n < 2) return 0;
  float c = cell(), hs = size * .5f; float fx = clampf((x + hs) / c, 0, (float)(n - 1)), fz = clampf((z + hs) / c, 0, (float)(n - 1));
  int ix = std::min((int)fx, n - 2), iz = std::min((int)fz, n - 2); float u = fx - ix, v = fz - iz;
  size_t i = (size_t)iz * n + ix; float a = h[i], b = h[i + 1], dd = h[i + n], e = h[i + n + 1];
  return u + v <= 1 ? a + (b - a) * u + (dd - a) * v : e + (dd - e) * (1 - u) + (b - e) * (1 - v);   // те же два треугольника, что у сетки
}
vec3 Data::normal(float x, float z) const {
  if (n < 2) return {0, 1, 0};
  float c = cell(), hs = size * .5f; float fx = clampf((x + hs) / c, 0, (float)(n - 1)), fz = clampf((z + hs) / c, 0, (float)(n - 1));
  int ix = std::min((int)fx, n - 2), iz = std::min((int)fz, n - 2); float u = fx - ix, v = fz - iz;
  auto vn = [&](int X, int Z) { return vec3(at(X - 1, Z) - at(X + 1, Z), 2 * c, at(X, Z - 1) - at(X, Z + 1)); };
  return normalize(vn(ix, iz) * ((1 - u) * (1 - v)) + vn(ix + 1, iz) * (u * (1 - v)) + vn(ix, iz + 1) * ((1 - u) * v) + vn(ix + 1, iz + 1) * (u * v));
}
vec4 Data::weights(float x, float z) const {
  if (n < 2 || splat.size() != h.size()) return {1, 0, 0, 0};
  float c = cell(), hs = size * .5f; float fx = clampf((x + hs) / c, 0, (float)(n - 1)), fz = clampf((z + hs) / c, 0, (float)(n - 1));
  int ix = std::min((int)fx, n - 2), iz = std::min((int)fz, n - 2); float u = fx - ix, v = fz - iz;
  vec4 r; size_t i = (size_t)iz * n + ix; const uint32_t w4[4] = {splat[i], splat[i + 1], splat[i + n], splat[i + n + 1]}; const float k4[4] = {(1 - u) * (1 - v), u * (1 - v), (1 - u) * v, u * v};
  for (int q = 0; q < 4; q++) for (int l = 0; l < 4; l++) r[l] += (float)((w4[q] >> (8 * l)) & 255u) / 255.f * k4[q];
  return r;
}
void Data::bounds() {
  int C = chunks(); chunkVer.resize((size_t)C * C, 1); chunkLo.assign((size_t)C * C, 0); chunkHi.assign((size_t)C * C, 0);
  minH = 1e30f; maxH = -1e30f;
  for (int cz = 0; cz < C; cz++) for (int cx = 0; cx < C; cx++) { float lo = 1e30f, hi = -1e30f;
    for (int z = cz * CHUNK; z <= cz * CHUNK + CHUNK; z++) { const float* r = &h[(size_t)z * n + cx * CHUNK]; for (int x = 0; x <= CHUNK; x++) { lo = std::min(lo, r[x]); hi = std::max(hi, r[x]); } }
    chunkLo[(size_t)cz * C + cx] = lo; chunkHi[(size_t)cz * C + cx] = hi; minH = std::min(minH, lo); maxH = std::max(maxH, hi); }
  if (minH > maxH) minH = maxH = 0;
}
void Data::allStale() { for (auto& v : chunkVer) v++; }
void Data::touch(int x0, int z0, int x1, int z1) {
  ver++; int C = chunks(); if (C <= 0) return;
  const int m = 1 << (NLOD - 1);   // нормали дальних уровней берут соседей через 8 клеток
  int cx0 = clampi((x0 - m) / CHUNK, 0, C - 1), cx1 = clampi((x1 + m) / CHUNK, 0, C - 1), cz0 = clampi((z0 - m) / CHUNK, 0, C - 1), cz1 = clampi((z1 + m) / CHUNK, 0, C - 1);
  for (int cz = cz0; cz <= cz1; cz++) for (int cx = cx0; cx <= cx1; cx++) { size_t ci = (size_t)cz * C + cx; chunkVer[ci]++;
    float lo = 1e30f, hi = -1e30f;
    for (int z = cz * CHUNK; z <= cz * CHUNK + CHUNK; z++) { const float* r = &h[(size_t)z * n + cx * CHUNK]; for (int x = 0; x <= CHUNK; x++) { lo = std::min(lo, r[x]); hi = std::max(hi, r[x]); } }
    chunkLo[ci] = lo; chunkHi[ci] = hi; minH = std::min(minH, lo); maxH = std::max(maxH, hi); }
}
static bool triRay(vec3 o, vec3 d, vec3 a, vec3 b, vec3 c, float& t) {   // обе стороны
  vec3 e1 = b - a, e2 = c - a, p = cross(d, e2); float det = dot(e1, p); if (std::fabs(det) < 1e-14f) return false;
  float inv = 1 / det; vec3 s = o - a; float u = dot(s, p) * inv; if (u < -1e-6f || u > 1 + 1e-6f) return false;
  vec3 q = cross(s, e1); float v = dot(d, q) * inv; if (v < -1e-6f || u + v > 1 + 1e-6f) return false;
  t = dot(e2, q) * inv; return true;
}
// клетки сетки вдоль луча (2D DDA, Amanatides–Woo): visit(x, z, tвход, tвыход) → true — стоп
template <class F> static void dda(float ox, float oz, float dx, float dz, float t0, float t1, float cs, int maxC, F&& visit) {
  float x = ox + dx * t0, z = oz + dz * t0;
  int cx = clampi((int)std::floor(x / cs), 0, maxC - 1), cz = clampi((int)std::floor(z / cs), 0, maxC - 1);
  int sx = dx > 0 ? 1 : -1, sz = dz > 0 ? 1 : -1; bool mx = std::fabs(dx) > 1e-12f, mz = std::fabs(dz) > 1e-12f;
  float tdx = mx ? cs / std::fabs(dx) : 1e30f, tdz = mz ? cs / std::fabs(dz) : 1e30f;
  float tmx = mx ? t0 + ((dx > 0 ? (cx + 1) * cs : cx * cs) - x) / dx : 1e30f, tmz = mz ? t0 + ((dz > 0 ? (cz + 1) * cs : cz * cs) - z) / dz : 1e30f;
  float tin = t0;
  for (int guard = 0; guard < 4 * maxC + 8; guard++) {
    float tout = std::min(std::min(tmx, tmz), t1);
    if (visit(cx, cz, tin, tout)) return;
    if (tout >= t1) return;
    if (tmx < tmz) { cx += sx; tin = tmx; tmx += tdx; } else { cz += sz; tin = tmz; tmz += tdz; }
    if (cx < 0 || cz < 0 || cx >= maxC || cz >= maxC) return;
  }
}
bool Data::ray(vec3 o, vec3 d, float maxT, float& tOut, vec3* nrm) const {
  int C = chunks(); if (n < 2 || C <= 0 || (int)chunkLo.size() != C * C) return false;
  float hs = size * .5f, c = cell();
  float t0 = 0, t1 = maxT; vec3 lo{-hs, minH - .01f, -hs}, hi{hs, maxH + .01f, hs};   // отрезок луча внутри коробки ландшафта
  for (int a = 0; a < 3; a++) { if (std::fabs(d[a]) < 1e-12f) { if (o[a] < lo[a] || o[a] > hi[a]) return false; continue; }
    float ia = 1 / d[a], ta = (lo[a] - o[a]) * ia, tb = (hi[a] - o[a]) * ia; if (ta > tb) std::swap(ta, tb); t0 = std::max(t0, ta); t1 = std::min(t1, tb); if (t0 > t1) return false; }
  float ox = o.x + hs, oz = o.z + hs, best = t1; bool hit = false;
  // сначала куски (их наименьшая и наибольшая высота отсекают пустое), внутри куска — клетки
  dda(ox, oz, d.x, d.z, t0, t1, c * CHUNK, C, [&](int kx, int kz, float tin, float tout) -> bool {
    float ya = o.y + d.y * tin, yb = o.y + d.y * tout; size_t ci = (size_t)kz * C + kx;
    if (std::max(ya, yb) < chunkLo[ci] - .01f || std::min(ya, yb) > chunkHi[ci] + .01f) return false;
    bool stop = false;
    dda(ox, oz, d.x, d.z, tin, tout, c, n - 1, [&](int cx, int cz, float, float) -> bool {
      size_t i = (size_t)cz * n + cx; float x0 = cx * c - hs, z0 = cz * c - hs;
      vec3 A{x0, h[i], z0}, B{x0 + c, h[i + 1], z0}, D{x0, h[i + n], z0 + c}, E{x0 + c, h[i + n + 1], z0 + c};
      float t, tb2 = 1e30f; bool any = false;
      if (triRay(o, d, A, D, B, t) && t >= t0 - 1e-5f) { tb2 = t; any = true; }
      if (triRay(o, d, B, D, E, t) && t >= t0 - 1e-5f && t < tb2) { tb2 = t; any = true; }
      if (any && tb2 <= best) { best = std::max(tb2, 0.f); hit = true; stop = true; return true; }
      return false;
    });
    return stop;
  });
  if (!hit) return false;
  tOut = best; if (nrm) { vec3 p = o + d * best; *nrm = normal(p.x, p.z); }
  return true;
}

// ---------------- реестр данных ----------------
// намеренно не освобождается при выходе: сетки на видеокарте нельзя удалять после закрытия Vulkan
static std::unordered_map<std::string, std::shared_ptr<Data>>& reg() { static auto* m = new std::unordered_map<std::string, std::shared_ptr<Data>>(); return *m; }
static uint32_t s_rev = 1;                    // ревизии правок: растут, не повторяются (с учётом загруженных из файлов)
static uint32_t nextRev() { return ++s_rev; }
static std::string newDataId() {
  static uint64_t ctr = 0; uint64_t h = fnv(&ctr, sizeof ctr, (uint64_t)(nowSec() * 1e6) * 0x9E3779B97F4A7C15ull); ctr++;
  float r = frand(); h = fnv(&r, sizeof r, h);
  char b[24]; snprintf(b, sizeof b, "%016llx", (unsigned long long)h); return b;
}
static std::string keyOf(Node* n) {
  std::string id = n->s("data_id");
  if (id.empty()) { id = newDataId(); n->p["data_id"] = Var::Str(id); }   // узел из старой сцены: номер данных — сейчас (свойство скрытое)
  return "g:" + id;
}

// ---------------- файл .terrain ----------------
// «QTRN», версия, n, сторона, ревизия, параметры генератора, основание высот; затем сжатое (deflate):
// высоты — целые (1/1024 м) с предсказанием по соседям (слева + сверху − по диагонали), байты разложены по плоскостям; веса слоёв — по плоскостям, разность с соседом слева.
static void w32(std::vector<uint8_t>& o, uint32_t v) { for (int i = 0; i < 4; i++) o.push_back((uint8_t)(v >> (8 * i))); }
static void wf(std::vector<uint8_t>& o, float f) { uint32_t v; std::memcpy(&v, &f, 4); w32(o, v); }
static uint32_t r32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static float rf(const uint8_t* p) { uint32_t v = r32(p); float f; std::memcpy(&f, &v, 4); return f; }
static bool save(const Data& d, const std::string& path) {
  size_t N = (size_t)d.n * d.n; if (N < 4 || d.h.size() != N || d.splat.size() != N) return false;
  std::vector<uint8_t> raw(N * 8); float base = d.minH; std::vector<int32_t> q(N);
  for (size_t i = 0; i < N; i++) q[i] = (int32_t)std::lround((d.h[i] - base) * 1024.f);
  for (int z = 0; z < d.n; z++) for (int x = 0; x < d.n; x++) { size_t i = (size_t)z * d.n + x;
    int32_t l = x ? q[i - 1] : (z ? q[i - d.n] : 0), u = z ? q[i - d.n] : l, ul = x && z ? q[i - d.n - 1] : u;
    int32_t dl = q[i] - (l + u - ul); uint32_t zz = ((uint32_t)dl << 1) ^ (uint32_t)(dl >> 31);
    raw[i] = (uint8_t)zz; raw[N + i] = (uint8_t)(zz >> 8); raw[2 * N + i] = (uint8_t)(zz >> 16); raw[3 * N + i] = (uint8_t)(zz >> 24); }
  for (int l = 0; l < 4; l++) for (int z = 0; z < d.n; z++) { uint8_t prev = 0; for (int x = 0; x < d.n; x++) { size_t i = (size_t)z * d.n + x; uint8_t b = (uint8_t)(d.splat[i] >> (8 * l)); raw[(4 + l) * N + i] = (uint8_t)(b - prev); prev = b; } }
  std::unique_ptr<sdefl> s(new sdefl());   // ~1 МБ состояния — не на стеке
  std::vector<uint8_t> comp((size_t)sdefl_bound((int)raw.size()));
  int zl = sdeflate(s.get(), comp.data(), raw.data(), (int)raw.size(), SDEFL_LVL_DEF); if (zl <= 0) return false;
  std::vector<uint8_t> o; o.insert(o.end(), {'Q', 'T', 'R', 'N'}); w32(o, 1); w32(o, (uint32_t)d.n); wf(o, d.size); w32(o, d.rev);
  w32(o, (uint32_t)d.gen.type); w32(o, (uint32_t)d.gen.n); w32(o, (uint32_t)d.gen.seed); wf(o, d.gen.height); wf(o, d.gen.size); wf(o, d.gen.rough); wf(o, d.gen.erosion);
  wf(o, base); w32(o, (uint32_t)raw.size()); w32(o, (uint32_t)zl); o.insert(o.end(), comp.begin(), comp.begin() + zl);
  std::string tmp = path + ".tmp";
  if (fs::writeBytes(tmp, o.data(), o.size()) && (fs::remove(path) || !fs::exists(path)) && fs::rename(tmp, path)) return true;
  fs::remove(tmp); return fs::writeBytes(path, o.data(), o.size());
}
static bool load(Data& d, const std::string& path) {
  std::vector<uint8_t> b; if (!fs::readBytes(path, b) || b.size() < 64 || std::memcmp(b.data(), "QTRN", 4) != 0 || r32(&b[4]) != 1) return false;
  const uint8_t* p = b.data() + 8; uint32_t n = r32(p); float size = rf(p + 4); uint32_t rev = r32(p + 8);
  Gen g; g.type = (int)r32(p + 12); g.n = (int)r32(p + 16); g.seed = (int)r32(p + 20); g.height = rf(p + 24); g.size = rf(p + 28); g.rough = rf(p + 32); g.erosion = rf(p + 36);
  float base = rf(p + 40); uint32_t rawN = r32(p + 44), zl = r32(p + 48); p += 52;
  size_t N = (size_t)n * n; if (n < 2 || n > 8193 || (n - 1) % CHUNK || rawN != N * 8 || (size_t)(p - b.data()) + zl > b.size()) return false;
  int outLen = 0; char* raw = stbi_zlib_decode_malloc_guesssize_headerflag((const char*)p, (int)zl, (int)rawN, &outLen, 0);
  if (!raw || (size_t)outLen != rawN) { if (raw) free(raw); return false; }
  const uint8_t* r = (const uint8_t*)raw; std::vector<int32_t> q(N);
  d.n = (int)n; d.size = size; d.h.resize(N); d.splat.assign(N, 0);
  for (int z = 0; z < d.n; z++) for (int x = 0; x < d.n; x++) { size_t i = (size_t)z * d.n + x;
    uint32_t zz = (uint32_t)r[i] | (uint32_t)r[N + i] << 8 | (uint32_t)r[2 * N + i] << 16 | (uint32_t)r[3 * N + i] << 24; int32_t dl = (int32_t)(zz >> 1) ^ -(int32_t)(zz & 1);
    int32_t l = x ? q[i - 1] : (z ? q[i - d.n] : 0), u = z ? q[i - d.n] : l, ul = x && z ? q[i - d.n - 1] : u;
    q[i] = dl + (l + u - ul); d.h[i] = base + q[i] / 1024.f; }
  for (int l = 0; l < 4; l++) for (int z = 0; z < d.n; z++) { uint8_t prev = 0; for (int x = 0; x < d.n; x++) { size_t i = (size_t)z * d.n + x; uint8_t v = (uint8_t)(r[(4 + l) * N + i] + prev); prev = v; d.splat[i] |= (uint32_t)v << (8 * l); } }
  free(raw);
  d.rev = rev; d.gen = g; s_rev = std::max(s_rev, rev + 1); d.bounds(); d.allStale(); d.ver++; d.gver++;
  return true;
}

std::shared_ptr<Data> findData(const Node* nc) {
  if (!isTerrain(nc)) return nullptr; std::string id = nc->s("data_id"); if (id.empty()) return nullptr;
  auto it = reg().find("g:" + id); return it == reg().end() ? nullptr : it->second;
}
std::shared_ptr<Data> dataOf(const Node* nc) {
  Node* n = const_cast<Node*>(nc); std::string key = keyOf(n);
  auto& R = reg(); auto it = R.find(key);
  if (it != R.end()) { it->second->lastUse = frameNo(); return it->second; }
  auto d = std::make_shared<Data>(); d->key = key; d->owner = n->serial; bool ok = false;
  std::string f = n->s("data_file");
  if (!f.empty()) { std::string a = project::abs(f);
    if (load(*d, a)) { d->file = a; ok = true; d->size = std::max(n->f("size"), 1.f); d->allStale(); }
    else if (fs::exists(a)) logw("Ландшафт «%s»: файл %s не читается — рельеф построен заново по параметрам", n->name.c_str(), f.c_str());
    else logw("Ландшафт «%s»: нет файла %s — рельеф построен заново по параметрам", n->name.c_str(), f.c_str()); }
  if (!ok) generate(*d, genOf(n));
  d->lastUse = frameNo(); R[key] = d;
  return d;
}
bool edited(const Node* n) { auto d = findData(n); return d ? d->rev != 0 : n->i("data_rev") != 0; }
AABB localBox(const Node* n) {
  AABB b; auto d = dataOf(n); float hs = d->size * .5f;
  b.add({-hs, d->minH, -hs}); b.add({hs, std::max(d->maxH, d->minH + .01f), hs}); return b;
}
// параметры на узле поменялись: сторона — сразу (и у правленого рельефа); нетронутый рельеф ведущий узел перестраивает по генератору
static void refresh(Node* n, Data& d) {
  Gen g = genOf(n);
  if (d.owner == n->serial) {   // в инспекторе выбран другой файл рельефа — загрузить его (история правок прежнего рельефа к нему не относится)
    const std::string& f = n->s("data_file");
    if (!f.empty()) { std::string a = fs::normalize(project::abs(f));
      if (a != fs::normalize(d.file) && fs::exists(a)) { Data t; if (load(t, a)) {
          d.n = t.n; d.h.swap(t.h); d.splat.swap(t.splat); d.gen = t.gen; d.rev = t.rev; d.bounds(); d.allStale(); d.ver++; d.gver++;
          d.hist.clear(); d.histBytes = 0; d.dirty = false; n->p["data_rev"] = Var::Int((int64_t)t.rev); }
        d.file = a; } }
  }
  if (d.owner == n->serial && d.rev == 0 && n->i("data_rev") == 0 && g != d.gen) {
    if (g.sameShape(d.gen) && d.gen.height != 0 && (int)d.h.size() == g.n * g.n) rescale(d, g); else generate(d, g);
    d.dirty = !d.file.empty();
  }
  if (g.size != d.size) { d.size = g.size; d.allStale(); d.ver++; d.gver++; }
}

// ---------------- текстуры слоёв (рисуются здесь же, повторяются без швов) ----------------
struct Layers { uint32_t alb[NLAYER] = {}, nrm[NLAYER] = {}; vec3 avg[NLAYER]; bool made = false; };
static void layerTexel(int k, float u, float v, uint32_t s, float& h, vec3& c) {
  switch (k) {
  case 0: {   // трава: пятна светлой и тёмной, травинки (вытянутый шум), проплешины земли
    float p = pfbm(u, v, 4, 4, .5f, s) * .5f + .5f, f = pfbm(u, v, 48, 3, .55f, s + 3) * .5f + .5f;
    float bl = gnoise(u * 256, v * 64, s + 9, 256, 64) * .5f + .5f;
    float dirt = sstep(.6f, .72f, pfbm(u, v, 6, 4, .55f, s + 21) * .5f + .5f);
    vec3 g = lerp(vec3(.045f, .085f, .018f), vec3(.13f, .2f, .04f), p) * (.75f + .5f * f) * (.85f + .3f * bl);
    vec3 dc = vec3(.11f, .075f, .045f) * (.8f + .4f * f);
    c = lerp(g, dc, dirt * .85f); h = saturate(lerpf(.35f + .45f * bl + .2f * f, .2f + .2f * f, dirt)); break; }
  case 1: {   // скалы: слоистая порода с трещинами
    float n1 = pfbm(u, v, 4, 5, .55f, s) * .5f + .5f, nn = pfbm(u, v, 6, 4, .5f, s + 5), fine = pfbm(u, v, 64, 3, .5f, s + 8) * .5f + .5f;
    float crack = 1 - sstep(0.f, .07f, std::fabs(nn));
    float strata = std::sin((v * 7 + n1 * .6f) * TAU) * .5f + .5f;   // 7 — целое: повторяется
    vec3 base = lerp(vec3(.11f, .1f, .09f), vec3(.25f, .23f, .2f), n1 * .7f + strata * .3f) * (.85f + .3f * fine);
    c = base * (1 - .65f * crack); h = saturate(.25f + .45f * n1 + .15f * strata + .15f * fine - .4f * crack); break; }
  case 2: {   // песок: мелкие зёрна и рябь от ветра
    float gr = pfbm(u, v, 128, 2, .5f, s) * .5f + .5f, w = pfbm(u, v, 3, 3, .5f, s + 4);
    float rip = std::sin((u * 9 + v * 4 + w * .8f) * TAU) * .5f + .5f;   // 9 и 4 — целые
    c = vec3(.48f, .38f, .24f) * (.9f + .14f * gr) * (.94f + .08f * rip); h = saturate(.3f + .45f * rip + .25f * gr); break; }
  default: {  // снег: мягкие наносы, голубоватые впадины
    float n1 = pfbm(u, v, 3, 4, .5f, s) * .5f + .5f, f = pfbm(u, v, 32, 3, .5f, s + 2) * .5f + .5f;
    c = lerp(vec3(.62f, .68f, .78f), vec3(.86f, .87f, .9f), sstep(.3f, .7f, n1)) * (.96f + .06f * f); h = saturate(.2f + .6f * n1 + .2f * f); break; }
  }
}
static Layers& layers() {
  static Layers* L = new Layers();
  if (L->made) return *L; L->made = true;
  const int T = 512; const float str[NLAYER] = {3.5f, 6.f, 3.f, 2.f};
  for (int k = 0; k < NLAYER; k++) {
    std::vector<float> H((size_t)T * T); std::vector<vec3> Cc((size_t)T * T); uint32_t s = 1000u + k * 77u;
    parallelRows(T, [&](int y) { for (int x = 0; x < T; x++) layerTexel(k, (float)x / T, (float)y / T, s, H[(size_t)y * T + x], Cc[(size_t)y * T + x]); });
    std::vector<uint8_t> A((size_t)T * T * 4), Nm((size_t)T * T * 4); double sr = 0, sg = 0, sb = 0;
    for (int y = 0; y < T; y++) for (int x = 0; x < T; x++) { size_t i = (size_t)y * T + x; vec3 c = Cc[i];
      A[i * 4] = lin2srgb8(c.x); A[i * 4 + 1] = lin2srgb8(c.y); A[i * 4 + 2] = lin2srgb8(c.z); A[i * 4 + 3] = (uint8_t)(saturate(H[i]) * 255.f + .5f);
      sr += c.x; sg += c.y; sb += c.z;
      float hl = H[(size_t)y * T + (x + T - 1) % T], hr = H[(size_t)y * T + (x + 1) % T], hd = H[(size_t)((y + T - 1) % T) * T + x], hu = H[(size_t)((y + 1) % T) * T + x];
      vec3 nn = normalize(vec3((hl - hr) * str[k], (hd - hu) * str[k], 1));
      Nm[i * 4] = (uint8_t)((nn.x * .5f + .5f) * 255.f + .5f); Nm[i * 4 + 1] = (uint8_t)((nn.y * .5f + .5f) * 255.f + .5f); Nm[i * 4 + 2] = (uint8_t)((nn.z * .5f + .5f) * 255.f + .5f); Nm[i * 4 + 3] = 255; }
    L->alb[k] = texFromRGBA(A.data(), T, T, true); L->nrm[k] = texFromRGBA(Nm.data(), T, T, false);
    float inv = 1.f / (T * T); L->avg[k] = {(float)(sr * inv), (float)(sg * inv), (float)(sb * inv)};
  }
  return *L;
}
// средний цвет своей текстуры слоя (линейный): для лучей и кнопок покраски; читается один раз (до смены файла)
static vec3 fileAvg(const std::string& res) {
  static auto* cache = new std::unordered_map<std::string, std::pair<int64_t, vec3>>();
  std::string a = project::abs(res); int64_t mt = fs::mtime(a); auto it = cache->find(res);
  if (it != cache->end() && it->second.first == mt) return it->second.second;
  vec3 avg{.5f, .5f, .5f}; std::vector<uint8_t> b;
  if (fs::readBytes(a, b)) { int w, h, c; uint8_t* px = stbi_load_from_memory(b.data(), (int)b.size(), &w, &h, &c, 4);
    if (px) { double s[3] = {0, 0, 0}; size_t cnt = 0; int st = std::max(1, std::min(w, h) / 128);
      for (int y = 0; y < h; y += st) for (int x = 0; x < w; x += st) { const uint8_t* p = px + ((size_t)y * w + x) * 4; for (int q = 0; q < 3; q++) s[q] += srgb2lin(p[q] / 255.f); cnt++; }
      if (cnt) avg = {(float)(s[0] / cnt), (float)(s[1] / cnt), (float)(s[2] / cnt)}; stbi_image_free(px); } }
  (*cache)[res] = {mt, avg}; return avg;
}
static const char* kLayerName[NLAYER] = {"Трава", "Скалы", "Песок", "Снег"};
static std::string lp(int k, const char* what) { return "layer" + std::to_string(k + 1) + "_" + what; }
static vec3 layerLinear(const Node* n, int k) {   // средний цвет слоя с оттенком (линейный)
  const std::string& f = n->s(lp(k, "texture")); vec3 base = f.empty() ? layers().avg[k] : fileAvg(f);
  vec4 t = n->c(lp(k, "tint")); return base * vec3(srgb2lin(t.x), srgb2lin(t.y), srgb2lin(t.z));
}
std::string layerTitle(const Node* n, int k) {
  const std::string& f = n->s(lp(k, "texture")); if (!f.empty()) return fs::stem(f);
  return kLayerName[clampi(k, 0, NLAYER - 1)];
}
vec3 layerColor(const Node* n, int k) { vec3 c = layerLinear(n, k); auto s = [](float x) { return lin2srgb8(x) / 255.f; }; return {s(c.x), s(c.y), s(c.z)}; }
rnd::Material material(const Node* n) {
  Layers& L = layers(); rnd::Material m; m.kind = 2; m.flags = 8;
  uint32_t alb[NLAYER], nrm[NLAYER]; float tile[NLAYER], rough[NLAYER]; vec4 tint[NLAYER];
  for (int k = 0; k < NLAYER; k++) {
    const std::string& ft = n->s(lp(k, "texture")); const std::string& fn = n->s(lp(k, "normal"));
    alb[k] = ft.empty() ? L.alb[k] : world::texture(ft, true); if (!alb[k]) alb[k] = L.alb[k];
    nrm[k] = !fn.empty() ? world::texture(fn, false) : ft.empty() ? L.nrm[k] : 0u;   // своя текстура без карты нормалей — гладкий слой
    tile[k] = std::max(n->f(lp(k, "tile")), .05f); rough[k] = clampf(n->f(lp(k, "roughness")), .03f, 1.f); tint[k] = n->c(lp(k, "tint"));
  }
  // индексы текстур < 65536: по два в одном 32-битном поле
  m.tAlb = alb[0] | alb[1] << 16; m.tNrm = alb[2] | alb[3] << 16; m.tORM = nrm[0] | nrm[1] << 16; m.tEm = nrm[2] | nrm[3] << 16;
  m.uv = {1 / tile[0], 1 / tile[1], 1 / tile[2], 1 / tile[3]};
  m.rough = rough[0]; m.metal = rough[1]; m.alphaCut = rough[2]; m.aoK = rough[3];
  m.albedo = {(float)clampi(n->i("slope_layer"), 0, NLAYER), std::cos(n->f("slope_angle")), .06f, n->f("normal_strength")};
  auto pk = [](vec4 c) { return (float)((int)(saturate(c.x) * 255 + .5f) + 256 * (int)(saturate(c.y) * 255 + .5f) + 65536 * (int)(saturate(c.z) * 255 + .5f)); };
  m.emission = {pk(tint[0]), pk(tint[1]), pk(tint[2])}; m.normalScale = pk(tint[3]);
  return m;
}

// ---------------- сетки кусков ----------------
struct ChunkMesh { GpuMesh* g = nullptr; uint32_t cver = 0, gen = 0; uint64_t used = 0; };
struct Gpu {
  int C = 0, n = 0; uint32_t gen = 1; uint64_t sig = 0; std::vector<ChunkMesh> m;
  ~Gpu() { for (auto& c : m) if (c.g) meshes::release(c.g); }
};
struct LayerInfo { vec3 col[NLAYER]; int slope = 0; float cosA = .79f, bw = .06f; };
static GpuMesh* uploadMesh(const std::vector<Vertex>& V, const std::vector<uint32_t>& I, const AABB& box) {
  auto* g = new GpuMesh(); size_t vb = V.size() * sizeof(Vertex), ib = I.size() * 4; g->iOff = (vb + 255) / 256 * 256;
  VkBufferUsageFlags u = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  if (gpu::rtSupported) u |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;   // из куска строится BLAS для лучей
  g->buf = gpu::buffer(g->iOff + ib, u, false, false);   // из общего блока памяти: кусков тысячи, отдельное выделение на каждый упёрлось бы в предел драйвера
  if (!g->buf.buf) { delete g; return nullptr; }
  gpu::upload(g->buf, 0, V.data(), vb); gpu::upload(g->buf, g->iOff, I.data(), ib);
  g->count = (uint32_t)I.size(); g->box = box; g->lastUse = frameNo();
  return g;
}
// кусок (cx, cz) с шагом 2^lod: (64/шаг + 1)² вершин и «юбка» вниз по краям (закрывает щели между уровнями).
// Цвет вершины — веса слоёв; байты костей (j) — цвет для лучей (sRGB), сетка ландшафта без скелета.
static GpuMesh* buildChunk(const Data& d, const LayerInfo& li, int cx, int cz, int lod) {
  int s = 1 << lod, k = CHUNK / s + 1, n = d.n, C = d.chunks(); float c = d.cell(), hs = d.size * .5f;
  int x0 = cx * CHUNK, z0 = cz * CHUNK; size_t ci = (size_t)cz * C + cx;
  float lo = d.chunkLo[ci], hi = d.chunkHi[ci], skirt = std::max(1.f, (hi - lo) * .25f + c * s * 2);
  static std::vector<Vertex> V; static std::vector<uint32_t> I; V.clear(); I.clear(); V.reserve((size_t)k * k + 4 * k); I.reserve((size_t)(k - 1) * (k - 1) * 6 + 48 * k);
  AABB box;
  for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) {
    int gx = x0 + i * s, gz = z0 + j * s; size_t vi = (size_t)gz * n + gx; Vertex v; float y = d.h[vi];
    v.px = gx * c - hs; v.py = y; v.pz = gz * c - hs; v.u = v.px; v.v = v.pz;
    int xl = std::max(gx - s, 0), xr = std::min(gx + s, n - 1), zd = std::max(gz - s, 0), zu = std::min(gz + s, n - 1);
    vec3 N = normalize(vec3((d.at(xl, gz) - d.at(xr, gz)) / ((xr - xl) * c), 1.f, (d.at(gx, zd) - d.at(gx, zu)) / ((zu - zd) * c)));
    v.nx = N.x; v.ny = N.y; v.nz = N.z;
    uint32_t w = d.splat[vi]; vec3 rc{0, 0, 0};
    for (int l = 0; l < NLAYER; l++) { v.col[l] = (uint8_t)(w >> (8 * l)); rc += li.col[l] * (v.col[l] / 255.f); }
    if (li.slope > 0) rc = lerp(rc, li.col[li.slope - 1], sstep(li.cosA + li.bw, li.cosA - li.bw, N.y));   // склоны — как в шейдере
    v.j[0] = lin2srgb8(rc.x); v.j[1] = lin2srgb8(rc.y); v.j[2] = lin2srgb8(rc.z); v.j[3] = 0;
    V.push_back(v); box.add({v.px, v.py, v.pz});
  }
  for (int j = 0; j + 1 < k; j++) for (int i = 0; i + 1 < k; i++) { uint32_t a = j * k + i, b = a + 1, dd = a + k, e = dd + 1; I.insert(I.end(), {a, dd, b, b, dd, e}); }
  auto edge = [&](int stride, int start) {   // край: вершины start + t·stride; юбка видна с обеих сторон
    uint32_t base = (uint32_t)V.size();
    for (int t = 0; t < k; t++) { Vertex v = V[(size_t)start + (size_t)t * stride]; v.py -= skirt; V.push_back(v); }
    for (int t = 0; t + 1 < k; t++) { uint32_t a = start + t * stride, b = start + (t + 1) * stride, p = base + t, q = base + t + 1;
      I.insert(I.end(), {a, p, b, b, p, q, a, b, p, b, q, p}); }
  };
  edge(1, 0); edge(1, (k - 1) * k); edge(k, 0); edge(k, k - 1);
  box.add({box.lo.x, lo - skirt, box.lo.z});
  return uploadMesh(V, I, box);
}
static AABB xformBox(const AABB& b, const mat4& M) {
  AABB r; if (!b.valid()) return r;
  for (int i = 0; i < 8; i++) r.add(xformPoint(M, {i & 1 ? b.hi.x : b.lo.x, i & 2 ? b.hi.y : b.lo.y, i & 4 ? b.hi.z : b.lo.z}));
  return r;
}
static float boxDist(const AABB& b, vec3 p) {
  float dx = std::max(std::max(b.lo.x - p.x, 0.f), p.x - b.hi.x), dy = std::max(std::max(b.lo.y - p.y, 0.f), p.y - b.hi.y), dz = std::max(std::max(b.lo.z - p.z, 0.f), p.z - b.hi.z);
  return std::sqrt(dx * dx + dy * dy + dz * dz);
}
void draws(Node* n, const mat4& G, const mat4& prevG, vec3 view, const rnd::Material& mat, bool castShadow, std::vector<rnd::Draw>& out, std::vector<Node*>& outNodes) {
  auto dp = dataOf(n); Data& d = *dp; refresh(n, d);
  int C = d.chunks(); if (C <= 0 || (int)d.chunkLo.size() != C * C) return;
  uint64_t fno = frameNo(); d.lastUse = fno;
  if (!d.gpu || d.gpu->C != C || d.gpu->n != d.n) { d.gpu = std::make_shared<Gpu>(); d.gpu->C = C; d.gpu->n = d.n; d.gpu->m.resize((size_t)C * C * NLOD); }
  Gpu& gp = *d.gpu;
  // цвета слоёв для лучей (в вершинах): сменились оттенки или склон — куски строятся заново
  LayerInfo li; for (int k = 0; k < NLAYER; k++) li.col[k] = layerLinear(n, k);
  li.slope = (int)(mat.albedo.x + .5f); li.cosA = mat.albedo.y; li.bw = mat.albedo.z;
  uint64_t sig = fnv(&li, sizeof li); if (sig != gp.sig) { gp.sig = sig; gp.gen++; }
  float lodD = std::max(n->f("lod_distance"), 5.f), c = d.cell(), hs = d.size * .5f, cs = c * CHUNK;
  struct Want { float dist; int ci, lod; };
  static std::vector<Want> want; want.clear();
  static std::vector<int> wantLod; wantLod.assign((size_t)C * C, 0);
  static std::vector<AABB> wbox; wbox.resize((size_t)C * C);
  for (int cz = 0; cz < C; cz++) for (int cx = 0; cx < C; cx++) {
    size_t ci = (size_t)cz * C + cx; AABB lb; lb.add({cx * cs - hs, d.chunkLo[ci], cz * cs - hs}); lb.add({(cx + 1) * cs - hs, d.chunkHi[ci], (cz + 1) * cs - hs});
    AABB wb = xformBox(lb, G); wbox[ci] = wb; float dist = boxDist(wb, view);
    int lod = dist < lodD ? 0 : dist < lodD * 2.2f ? 1 : dist < lodD * 5.f ? 2 : 3; wantLod[ci] = lod;
    ChunkMesh& cm = gp.m[ci * NLOD + lod];
    if (!cm.g || cm.cver != d.chunkVer[ci] || cm.gen != gp.gen) want.push_back({dist, (int)ci, lod});
  }
  // постройка: ближние первыми, за кадр — не больше бюджета вершин; кусок совсем без сетки получает грубейшую сразу
  std::sort(want.begin(), want.end(), [](const Want& a, const Want& b) { return a.dist < b.dist; });
  int budget = 110000;
  auto build = [&](int ci, int lod) {
    ChunkMesh& cm = gp.m[(size_t)ci * NLOD + lod]; GpuMesh* g = buildChunk(d, li, ci % C, ci / C, lod); if (!g) return;
    if (cm.g) meshes::release(cm.g); cm.g = g; cm.cver = d.chunkVer[ci]; cm.gen = gp.gen; cm.used = fno;
  };
  for (auto& w : want) {
    int k = CHUNK / (1 << w.lod) + 1, cost = k * k + 4 * k;
    if (budget >= cost) { build(w.ci, w.lod); budget -= cost; continue; }
    bool any = false; for (int l = 0; l < NLOD; l++) if (gp.m[(size_t)w.ci * NLOD + l].g) { any = true; break; }
    if (!any) build(w.ci, NLOD - 1);
  }
  // рисунки: нужный уровень, а пока его нет — ближайший готовый (свежий лучше устаревшего)
  for (int ci = 0; ci < C * C; ci++) {
    int lw = wantLod[ci]; ChunkMesh* best = nullptr; int bestScore = 1 << 30;
    for (int l = 0; l < NLOD; l++) { ChunkMesh& cm = gp.m[(size_t)ci * NLOD + l]; if (!cm.g || !cm.g->count) continue;
      bool fresh = cm.cver == d.chunkVer[ci] && cm.gen == gp.gen; int score = std::abs(l - lw) * 2 + (fresh ? 0 : 16);
      if (score < bestScore) { bestScore = score; best = &cm; } }
    if (!best) continue;
    best->used = fno; best->g->lastUse = fno; GpuMesh* g = best->g;
    rnd::Draw dr; dr.buf = g->buf.buf; dr.vOff = 0; dr.iOff = g->iOff; dr.count = g->count; dr.M = G; dr.prevM = prevG; dr.mat = mat;
    dr.castShadow = castShadow; dr.closed = false; dr.box = xformBox(g->box, G);
    out.push_back(dr); outNodes.push_back(n);
  }
  // уборка: уровни, которые давно не рисовались
  for (auto& cm : gp.m) if (cm.g && cm.used + 300 < fno) { meshes::release(cm.g); cm.g = nullptr; }
}
bool raycast(const Node* n, const mat4& G, vec3 ro, vec3 rd, float maxT, float& t, vec3* nrm) {
  auto d = dataOf(n); mat4 IG = inverse(G); vec3 lo = xformPoint(IG, ro), ld = xformDir(IG, rd); vec3 ln;
  if (!d->ray(lo, ld, maxT, t, nrm ? &ln : nullptr)) return false;
  if (nrm) *nrm = normalize(xformDir(transpose(IG), ln));
  return true;
}

// ---------------- ландшафты сцены: трава, деревья, физика ----------------
struct GroundT { const Node* n; mat4 G, IG; std::shared_ptr<Data> d; };
struct SceneG { std::vector<GroundT> t; uint64_t used = 0, sig = 0; };
static std::unordered_map<const Node*, SceneG>& scenes() { static auto* m = new std::unordered_map<const Node*, SceneG>(); return *m; }
static uint32_t s_ground = 1;
static void collectT(Node* n, std::vector<Node*>& out, bool visibleOnly) {
  if (n->freed) return;
  if (visibleOnly && n->spatial() && !n->b("visible")) return;
  if (n->type == "Terrain3D") out.push_back(n);
  for (auto& c : n->children) collectT(c.get(), out, visibleOnly);
}
static void groundList(Node* root, std::vector<GroundT>& L, uint64_t* sig) {
  std::vector<Node*> T; collectT(root, T, true); uint64_t h = 1469598103934665603ull;
  for (Node* n : T) { GroundT g; g.n = n; g.G = n->global(); g.IG = inverse(g.G); g.d = dataOf(n); L.push_back(g);
    h = fnv(g.G.m, sizeof g.G.m, h); h = fnv(&g.d->gver, 4, h); h = fnv(&g.d->size, 4, h); const void* dp = g.d.get(); h = fnv(&dp, sizeof dp, h); }
  if (sig) *sig = h;
}
// в сцене нет ландшафтов — узнаём один раз на состав дерева, а не обходом каждый кадр
static bool noneIn(const Node* root) { static const Node* r = nullptr; static uint64_t v = 0; static bool none = false; const uint64_t s = Node::sver;
  if (r != root || v != s) { std::vector<Node*> T; collectT(const_cast<Node*>(root), T, false); none = T.empty(); r = root; v = s; } return none; }
void beginScene(Node* root) {
  if (root && noneIn(root)) return;
  if (!root) return; SceneG& S = scenes()[root]; S.used = frameNo(); S.t.clear(); uint64_t sig = 0;
  groundList(root, S.t, &sig);
  if (sig != S.sig) { S.sig = sig; s_ground++; }
}
bool anyIn(const Node* root) {
  auto it = scenes().find(root); if (it != scenes().end() && it->second.used == frameNo()) return !it->second.t.empty();
  if (!root || noneIn(root)) return false; std::vector<Node*> T; collectT(const_cast<Node*>(root), T, true); return !T.empty();
}
uint32_t groundGen() { return s_ground; }
bool groundAt(const Node* root, vec3 wp, float& h, vec3* nrm, float* grass) {
  if (!root) return false;
  auto it = scenes().find(root); std::vector<GroundT> tmp; const std::vector<GroundT>* L;
  if (it != scenes().end() && it->second.used == frameNo()) L = &it->second.t; else { groundList(const_cast<Node*>(root), tmp, nullptr); L = &tmp; }
  bool any = false;
  for (auto& g : *L) { vec3 lp = xformPoint(g.IG, wp); if (!g.d->inside(lp.x, lp.z)) continue;
    vec3 w = xformPoint(g.G, {lp.x, g.d->height(lp.x, lp.z), lp.z}); if (any && w.y <= h) continue; h = w.y; any = true;
    if (nrm) *nrm = normalize(xformDir(transpose(g.IG), g.d->normal(lp.x, lp.z)));
    if (grass) *grass = g.d->weights(lp.x, lp.z).x; }
  return any;
}

// ---------------- история правок ----------------
struct Step {
  uint32_t from = 0, to = 0; Gen genFrom, genTo;       // ревизии до и после; у ревизии 0 рельеф — результат генератора с этими параметрами
  bool full = false, hasH = true, hasS = true;          // full — вся карта (тогда конец с ревизией 0 не хранится: строится генератором)
  int n = 0, nFrom = 0, nTo = 0, x0 = 0, z0 = 0, x1 = -1, z1 = -1;   // прямоугольник вершин (включительно)
  std::vector<float> hB, hA; std::vector<uint32_t> sB, sA;
  size_t bytes() const { return (hB.size() + hA.size() + sB.size() + sA.size()) * 4 + 128; }
};
static const size_t HIST_BUDGET = 384ull << 20;
static void pushStep(Data& d, std::shared_ptr<Step> s) {
  d.histBytes += s->bytes(); d.hist.push_back(std::move(s));
  while (d.histBytes > HIST_BUDGET && d.hist.size() > 1) { d.histBytes -= d.hist.front()->bytes(); d.hist.erase(d.hist.begin()); }
}
static void apply(Data& d, const Step& s, bool fwd) {
  uint32_t src = fwd ? s.from : s.to, dst = fwd ? s.to : s.from; const Gen& gs = fwd ? s.genFrom : s.genTo; const Gen& gd = fwd ? s.genTo : s.genFrom;
  const auto& H = fwd ? s.hA : s.hB; const auto& S = fwd ? s.sA : s.sB;
  if (s.full) {
    if (dst == 0 && s.hasH && H.empty()) generate(d, gd);
    else { if (s.hasH) { d.n = fwd ? s.nTo : s.nFrom; d.h = H; } if (s.hasS) d.splat = S; d.gen = gd; d.bounds(); d.allStale(); }
  } else {
    if (src == 0 && (d.rev != 0 || d.gen != gs)) generate(d, gs);   // шаг от нетронутого рельефа: сначала он, с теми параметрами
    if (d.n != s.n) { logw("Ландшафт: шаг истории не подходит к сетке (%d и %d)", d.n, s.n); return; }
    int w = s.x1 - s.x0 + 1;
    for (int z = s.z0; z <= s.z1; z++) { size_t o = (size_t)(z - s.z0) * w, i = (size_t)z * d.n + s.x0;
      if (s.hasH) std::memcpy(&d.h[i], &H[o], (size_t)w * 4); if (s.hasS) std::memcpy(&d.splat[i], &S[o], (size_t)w * 4); }
    d.gen = gd; d.touch(s.x0, s.z0, s.x1, s.z1); d.bounds();
  }
  d.rev = dst; d.ver++; d.gver++; d.dirty = dst != 0 || !d.file.empty();   // нетронутый без файла — записывать нечего
}
void syncRev(Node* n) {
  auto dp = dataOf(n); Data& d = *dp; uint32_t target = (uint32_t)std::max(0, n->i("data_rev")); Gen g = genOf(n);
  if (target == 0) {   // нетронутый: просто результат генератора
    if (d.rev != 0 || d.gen != g) { if (d.rev == 0 && g.sameShape(d.gen) && d.gen.height != 0 && (int)d.h.size() == g.n * g.n) rescale(d, g); else generate(d, g); d.dirty = !d.file.empty(); }
    return;
  }
  if (d.rev == target) return;
  // путь по истории: ревизии — вершины, шаги — рёбра (в обе стороны)
  std::unordered_map<uint32_t, std::pair<int, bool>> via; std::vector<uint32_t> q{d.rev}; via[d.rev] = {-1, false};
  for (size_t qi = 0; qi < q.size() && !via.count(target); qi++) { uint32_t r = q[qi];
    for (int i = 0; i < (int)d.hist.size(); i++) { const Step& s = *d.hist[i];
      if (s.from == r && !via.count(s.to)) { via[s.to] = {i, true}; q.push_back(s.to); }
      if (s.to == r && !via.count(s.from)) { via[s.from] = {i, false}; q.push_back(s.from); } } }
  if (!via.count(target)) {
    if (!d.file.empty()) { Data t; if (load(t, d.file) && t.rev == target) { d.n = t.n; d.h.swap(t.h); d.splat.swap(t.splat); d.gen = t.gen; d.rev = t.rev; d.bounds(); d.allStale(); d.ver++; d.gver++; d.dirty = false; return; } }
    logw("Ландшафт «%s»: эта правка рельефа уже не в истории — оставлен текущий рельеф", n->name.c_str()); return;
  }
  std::vector<std::pair<int, bool>> path;
  for (uint32_t r = target; r != d.rev;) { auto p = via[r]; path.push_back(p); const Step& s = *d.hist[p.first]; r = p.second ? s.from : s.to; }
  std::reverse(path.begin(), path.end());
  for (auto& p : path) apply(d, *d.hist[p.first], p.second);
}
void sceneLoaded(Node* root) {
  if (!root) return; std::vector<Node*> L; collectT(root, L, false);
  for (Node* n : L) { auto d = dataOf(n); d->owner = n->serial; syncRev(n); }
}
void makeUnique(Node* n) {
  if (!isTerrain(n)) return;
  auto src = dataOf(n); auto d = std::make_shared<Data>(*src);
  d->gpu.reset(); d->hist.clear(); d->histBytes = 0; d->file.clear(); d->dirty = d->rev != 0; d->owner = n->serial; d->lastUse = frameNo();
  std::string id = newDataId(); d->key = "g:" + id; reg()[d->key] = d;
  n->p["data_id"] = Var::Str(id); n->p["data_file"] = Var::Str(""); n->touch();
}
bool regenerate(Node* n) {
  auto dp = dataOf(n); Data& d = *dp; Gen g = genOf(n); d.owner = n->serial;
  if (d.rev == 0 && d.gen == g) return false;
  auto s = std::make_shared<Step>(); s->full = true; s->from = d.rev; s->to = 0; s->genFrom = d.gen; s->genTo = g; s->nFrom = d.n; s->nTo = g.n;
  if (d.rev != 0) { s->hB = d.h; s->sB = d.splat; }
  generate(d, g); d.dirty = !d.file.empty(); pushStep(d, s);
  n->set("data_rev", Var::Int(0)); return true;
}
bool repaint(Node* n) {
  auto dp = dataOf(n); Data& d = *dp; d.owner = n->serial;
  auto s = std::make_shared<Step>(); s->full = true; s->hasH = false; s->from = d.rev; s->to = nextRev(); s->genFrom = s->genTo = d.gen; s->nFrom = s->nTo = d.n;
  s->sB = d.splat; Gen keep = d.gen; d.gen.size = d.size; autoSplat(d); d.gen = keep; s->sA = d.splat;
  if (s->sA == s->sB) return false;
  d.rev = s->to; d.ver++; d.gver++; d.dirty = true; d.allStale(); pushStep(d, s);
  n->set("data_rev", Var::Int((int64_t)d.rev)); return true;
}

// ---------------- кисти ----------------
struct Stroke { uint64_t serial = 0; std::shared_ptr<Data> d; std::vector<float> h0; std::vector<uint32_t> s0; int x0 = 1 << 30, z0 = 1 << 30, x1 = -1, z1 = -1; bool hCh = false, sCh = false; };
static Stroke s_st;
static const char* kTool[NTOOL] = {"Поднять", "Опустить", "Сгладить", "Выровнять", "Шум", "Покрасить"};
static const char* kTip[NTOOL] = {
  "Поднимает рельеф под кистью (Ctrl — опускает, Shift — сглаживает)",
  "Опускает рельеф под кистью (Ctrl — поднимает, Shift — сглаживает)",
  "Сглаживает неровности под кистью",
  "Выравнивает под высоту точки, с которой начат мазок",
  "Добавляет неровности (камни, бугры)",
  "Красит выбранным слоем (трава, скалы, песок, снег)"};
const char* toolName(int t) { return kTool[clampi(t, 0, NTOOL - 1)]; }
const char* toolTip(int t) { return kTip[clampi(t, 0, NTOOL - 1)]; }
void strokeBegin(Node* n) {
  s_st = Stroke(); s_st.serial = n->serial; s_st.d = dataOf(n); Data& d = *s_st.d; d.owner = n->serial; refresh(n, d);
  s_st.h0 = d.h; s_st.s0 = d.splat;
}
void strokeApply(Node* n, vec3 p, Brush& b, float dt) {
  if (!s_st.d || s_st.serial != n->serial) strokeBegin(n);
  Data& d = *s_st.d; if (d.n < 2) return;
  mat4 G = n->global(); float sc = std::max(length(G.col(0)), 1e-4f);
  float R = std::max(b.radius / sc, d.cell() * .75f), c = d.cell(), hs = d.size * .5f; dt = clampf(dt, 0.f, .1f);
  if (p.x + R < -hs || p.x - R > hs || p.z + R < -hs || p.z - R > hs) return;   // кисть целиком за краем
  int x0 = clampi((int)std::floor((p.x - R + hs) / c), 0, d.n - 1), x1 = clampi((int)std::ceil((p.x + R + hs) / c), 0, d.n - 1);
  int z0 = clampi((int)std::floor((p.z - R + hs) / c), 0, d.n - 1), z1 = clampi((int)std::ceil((p.z + R + hs) / c), 0, d.n - 1);
  if (x0 > x1 || z0 > z1) return;
  float inner = 1 - saturate(b.falloff);
  auto fall = [&](float r) { float t = r / R; if (t >= 1) return 0.f; if (t <= inner) return 1.f; float u = (t - inner) / std::max(1 - inner, 1e-4f); return 1 - u * u * (3 - 2 * u); };
  int tool = b.tool; float st = saturate(b.strength);
  if (tool == FLATTEN && !b.targetSet) { b.target = d.height(p.x, p.z); b.targetSet = true; }
  if (tool == PAINT) {
    int L = clampi(b.layer, 0, NLAYER - 1);
    for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) {
      float dx = x * c - hs - p.x, dz = z * c - hs - p.z, f = fall(std::sqrt(dx * dx + dz * dz)); if (f <= 0) continue;
      size_t i = (size_t)z * d.n + x; uint32_t w = d.splat[i]; float wl[4]; for (int l = 0; l < 4; l++) wl[l] = ((w >> (8 * l)) & 255u) / 255.f;
      float a = std::min(1.f, st * f * dt * 3.f), others = 1 - wl[L], tgt = std::min(1.f, wl[L] + a);
      if (others > 1e-5f) { float k = (1 - tgt) / others; for (int l = 0; l < 4; l++) if (l != L) wl[l] *= k; } wl[L] = tgt;
      d.splat[i] = packW(wl[0], wl[1], wl[2], wl[3]);
    }
    s_st.sCh = true;
  } else {
    float rate = st * std::max(R * sc * .5f, 1.f) * 2.f / sc;   // м/с в координатах узла
    std::vector<float> blur;
    int kr = 0, bw = 0;
    if (tool == SMOOTH) {   // размытое окно (с запасом kr) — из копии, чтобы порядок обхода не влиял
      kr = clampi((int)std::lround(R / c / 6), 1, 4); int bx0 = std::max(x0 - kr, 0), bx1 = std::min(x1 + kr, d.n - 1), bz0 = std::max(z0 - kr, 0), bz1 = std::min(z1 + kr, d.n - 1);
      bw = bx1 - bx0 + 1; int bh = bz1 - bz0 + 1; std::vector<float> tmp((size_t)bw * bh); blur.resize((size_t)bw * bh);
      for (int z = 0; z < bh; z++) for (int x = 0; x < bw; x++) { float s = 0; int cnt = 0; for (int q = -kr; q <= kr; q++) { int xx = x + q; if (xx < 0 || xx >= bw) continue; s += d.h[(size_t)(bz0 + z) * d.n + bx0 + xx]; cnt++; } tmp[(size_t)z * bw + x] = s / cnt; }
      for (int z = 0; z < bh; z++) for (int x = 0; x < bw; x++) { float s = 0; int cnt = 0; for (int q = -kr; q <= kr; q++) { int zz = z + q; if (zz < 0 || zz >= bh) continue; s += tmp[(size_t)zz * bw + x]; cnt++; } blur[(size_t)z * bw + x] = s / cnt; }
      for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) {
        float dx = x * c - hs - p.x, dz = z * c - hs - p.z, f = fall(std::sqrt(dx * dx + dz * dz)); if (f <= 0) continue;
        size_t i = (size_t)z * d.n + x; d.h[i] = lerpf(d.h[i], blur[(size_t)(z - bz0) * bw + (x - bx0)], saturate(st * f * dt * 12.f)); }
    } else {
      uint32_t ns = (uint32_t)d.gen.seed * 13u + 101u;
      for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) {
        float lx = x * c - hs, lz = z * c - hs, dx = lx - p.x, dz = lz - p.z, f = fall(std::sqrt(dx * dx + dz * dz)); if (f <= 0) continue;
        size_t i = (size_t)z * d.n + x; float& h = d.h[i];
        switch (tool) {
          case RAISE: h += rate * f * dt; break;
          case LOWER: h -= rate * f * dt; break;
          case FLATTEN: h = lerpf(h, b.target, saturate(st * f * dt * 10.f)); break;
          case NOISE: { float wx = lx * sc, wz = lz * sc; float nz = fbmR(wx / 7.f, wz / 7.f, 3, .5f, ns); h += nz * rate * f * dt * 1.5f; break; }
        }
      }
    }
    s_st.hCh = true;
  }
  s_st.x0 = std::min(s_st.x0, x0); s_st.z0 = std::min(s_st.z0, z0); s_st.x1 = std::max(s_st.x1, x1); s_st.z1 = std::max(s_st.z1, z1);
  d.touch(x0, z0, x1, z1);
}
bool strokeEnd(Node* n) {
  if (!s_st.d || s_st.serial != n->serial || s_st.x1 < s_st.x0) { s_st = Stroke(); return false; }
  Data& d = *s_st.d; auto s = std::make_shared<Step>();
  s->from = d.rev; s->to = nextRev(); s->genFrom = s->genTo = d.gen; s->n = d.n; s->x0 = s_st.x0; s->z0 = s_st.z0; s->x1 = s_st.x1; s->z1 = s_st.z1; s->hasH = s_st.hCh; s->hasS = s_st.sCh;
  int w = s->x1 - s->x0 + 1, hgt = s->z1 - s->z0 + 1;
  if (s->hasH) { s->hB.resize((size_t)w * hgt); s->hA.resize((size_t)w * hgt); }
  if (s->hasS) { s->sB.resize((size_t)w * hgt); s->sA.resize((size_t)w * hgt); }
  for (int z = 0; z < hgt; z++) { size_t i = (size_t)(s->z0 + z) * d.n + s->x0, o = (size_t)z * w;
    if (s->hasH) { std::memcpy(&s->hB[o], &s_st.h0[i], (size_t)w * 4); std::memcpy(&s->hA[o], &d.h[i], (size_t)w * 4); }
    if (s->hasS) { std::memcpy(&s->sB[o], &s_st.s0[i], (size_t)w * 4); std::memcpy(&s->sA[o], &d.splat[i], (size_t)w * 4); } }
  bool same = (!s->hasH || s->hA == s->hB) && (!s->hasS || s->sA == s->sB);
  s_st = Stroke();
  if (same) return false;
  d.rev = s->to; d.dirty = true; d.bounds(); d.ver++; d.gver++; pushStep(d, s);
  n->set("data_rev", Var::Int((int64_t)d.rev));
  return true;
}

// ---------------- сохранение со сценой, уборка ----------------
static std::string safeName(const std::string& s) {
  std::string r; for (char ch : s) r += (ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|' || (unsigned char)ch < 32) ? '_' : ch;
  return r.empty() ? std::string("terrain") : r;
}
int saveAll(Node* root, const std::string& sceneAbs) {
  if (!root) return 0; std::vector<Node*> L; collectT(root, L, false); int k = 0; std::set<std::string> used;
  for (Node* n : L) {
    auto d = findData(n); if (!d) continue;
    std::string f = n->s("data_file"), a = f.empty() ? std::string() : fs::normalize(project::abs(f));
    if (d->rev == 0 && f.empty()) continue;   // нетронутый рельеф строится по параметрам — файл не нужен
    if (!a.empty() && !used.count(a) && !d->dirty && fs::normalize(d->file) == a && fs::exists(a)) { used.insert(a); continue; }
    if (a.empty() || used.count(a)) {
      std::string base = fs::join(fs::parent(sceneAbs), fs::stem(sceneAbs) + "_" + safeName(n->name));
      a = fs::normalize(base + ".terrain"); for (int i = 2; used.count(a); i++) a = fs::normalize(base + "_" + std::to_string(i) + ".terrain");
    }
    if (!save(*d, a)) { loge("Ландшафт «%s»: не удалось записать %s", n->name.c_str(), a.c_str()); continue; }
    used.insert(a); d->file = a; d->dirty = false; k++;
    std::string r = project::res(a); if (n->s("data_file") != r) n->set("data_file", Var::Str(r));
  }
  return k;
}
void tick() {
  uint64_t f = frameNo();
  for (auto it = scenes().begin(); it != scenes().end();) { if (it->second.used + 10 < f) it = scenes().erase(it); else ++it; }
  static uint64_t last = 0; if (f < last + 60) return; last = f;
  // давно ненужные данные, записанные в файл или нетронутые, — из памяти (вернутся из файла или генератора)
  for (auto it = reg().begin(); it != reg().end();) { const auto& d = it->second;
    if (!d->dirty && d->lastUse + 3600 < f && d.use_count() == 1 && s_st.d != d) it = reg().erase(it); else ++it; }
}
}
