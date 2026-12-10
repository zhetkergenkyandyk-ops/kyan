#include "cloudnoise.h"
#include <cmath>
#include <thread>
#include <algorithm>
static inline uint32_t h3(int x, int y, int z, uint32_t s) { uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u ^ s * 2654435761u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return h; }
static inline float hf(uint32_t h) { return (h & 0xFFFFFF) / 16777216.f; }
static inline int wrap(int a, int n) { return ((a % n) + n) % n; }
// бесшовный Уорли: F клеток на сторону, 1 − расстояние до ближайшей точки
static float worley(float x, float y, float z, int F, uint32_t seed) {
  float px = x * F, py = y * F, pz = z * F; int cx = (int)std::floor(px), cy = (int)std::floor(py), cz = (int)std::floor(pz); float best = 9;
  for (int k = -1; k <= 1; k++) for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
    int qx = cx + i, qy = cy + j, qz = cz + k; uint32_t h = h3(wrap(qx, F), wrap(qy, F), wrap(qz, F), seed);
    float fx = qx + hf(h), fy = qy + hf(h * 747796405u + 1), fz = qz + hf(h * 2891336453u + 7);
    float d = (fx - px) * (fx - px) + (fy - py) * (fy - py) + (fz - pz) * (fz - pz); best = std::min(best, d);
  }
  return 1.f - std::min(1.f, std::sqrt(best));
}
// бесшовный градиентный шум (значения в узлах)
static float vnoise(float x, float y, float z, int F, uint32_t seed) {
  float px = x * F, py = y * F, pz = z * F; int ix = (int)std::floor(px), iy = (int)std::floor(py), iz = (int)std::floor(pz);
  float fx = px - ix, fy = py - iy, fz = pz - iz; auto s = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
  float ux = s(fx), uy = s(fy), uz = s(fz);
  auto v = [&](int a, int b, int c) { return hf(h3(wrap(ix + a, F), wrap(iy + b, F), wrap(iz + c, F), seed)); };
  auto L = [](float a, float b, float t) { return a + (b - a) * t; };
  return L(L(L(v(0, 0, 0), v(1, 0, 0), ux), L(v(0, 1, 0), v(1, 1, 0), ux), uy), L(L(v(0, 0, 1), v(1, 0, 1), ux), L(v(0, 1, 1), v(1, 1, 1), ux), uy), uz);
}
void genCloudNoise(int N, std::vector<uint8_t>& out) {
  out.assign((size_t)N * N * N * 4, 0);
  int nt = std::max(1u, std::min(16u, std::thread::hardware_concurrency())); std::vector<std::thread> th;
  for (int t = 0; t < nt; t++) th.emplace_back([&, t] {
    for (int z = t; z < N; z += nt) for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
      float u = (x + .5f) / N, v = (y + .5f) / N, w = (z + .5f) / N;
      float per = vnoise(u, v, w, 4, 1) * .5f + vnoise(u, v, w, 8, 2) * .25f + vnoise(u, v, w, 16, 3) * .125f + vnoise(u, v, w, 32, 4) * .0625f; per /= .9375f;
      float wf = worley(u, v, w, 4, 11) * .625f + worley(u, v, w, 8, 12) * .25f + worley(u, v, w, 16, 13) * .125f;
      // Перлин–Уорли: Перлин, «вдавленный» ячейками Уорли — клубящиеся шапки
      float pw = std::clamp((per - (wf - 1.f)) / (2.f - wf), 0.f, 1.f); pw = std::clamp((pw - .35f) / .65f, 0.f, 1.f);
      float g = worley(u, v, w, 4, 21) * .625f + worley(u, v, w, 8, 22) * .25f + worley(u, v, w, 16, 23) * .125f;
      float b = worley(u, v, w, 8, 31) * .625f + worley(u, v, w, 16, 32) * .25f + worley(u, v, w, 32, 33) * .125f;
      float a = worley(u, v, w, 16, 41) * .625f + worley(u, v, w, 32, 42) * .25f + worley(u, v, w, 64, 43) * .125f;
      uint8_t* o = &out[(((size_t)z * N + y) * N + x) * 4];
      o[0] = (uint8_t)(pw * 255 + .5f); o[1] = (uint8_t)(std::clamp(g, 0.f, 1.f) * 255 + .5f); o[2] = (uint8_t)(std::clamp(b, 0.f, 1.f) * 255 + .5f); o[3] = (uint8_t)(std::clamp(a, 0.f, 1.f) * 255 + .5f);
    } });
  for (auto& t : th) t.join();
}
