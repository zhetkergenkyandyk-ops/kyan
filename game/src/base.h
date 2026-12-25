// «Дрейф»: общее — случайные числа, шум, цвета.
#pragma once
#include "core/math.h"
#include <cstdint>
#include <string>
#include <vector>

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) { next(); }
  uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t)(s >> 16); }
  float f() { return (next() >> 8) / 16777216.f; }
  float range(float a, float b) { return a + (b - a) * f(); }
  int irange(int a, int b) { return a + (int)(next() % (uint32_t)(b - a + 1)); }
  bool chance(float p) { return f() < p; }
  vec3 onSphere() { float z = range(-1, 1), a = range(0, TAU), r = std::sqrt(std::max(0.f, 1 - z * z)); return {r * std::cos(a), z, r * std::sin(a)}; }
};

inline uint32_t hashU(uint32_t x) { x ^= x >> 16; x *= 0x7feb352d; x ^= x >> 15; x *= 0x846ca68b; x ^= x >> 16; return x; }
inline float hash2(int x, int y, uint32_t seed) { return (hashU((uint32_t)x * 374761393u ^ hashU((uint32_t)y * 668265263u ^ seed)) >> 8) / 16777216.f; }
inline float vnoise2(float x, float y, uint32_t seed) {
  float fx = std::floor(x), fy = std::floor(y); int ix = (int)fx, iy = (int)fy; float u = x - fx, v = y - fy;
  u = u * u * u * (u * (u * 6 - 15) + 10); v = v * v * v * (v * (v * 6 - 15) + 10);
  return lerpf(lerpf(hash2(ix, iy, seed), hash2(ix + 1, iy, seed), u), lerpf(hash2(ix, iy + 1, seed), hash2(ix + 1, iy + 1, seed), u), v);
}
// фрактальный шум −1..1
inline float fbm2(float x, float y, int oct, uint32_t seed) {
  float a = .5f, sum = 0, n = 0;
  for (int o = 0; o < oct; o++) { sum += a * (vnoise2(x, y, seed + o * 131u) * 2 - 1); n += a; a *= .5f; float nx = x * 1.6f - y * 1.2f, ny = x * 1.2f + y * 1.6f; x = nx + 13.7f; y = ny + 7.1f; }
  return sum / n;
}
// гребни 0..1
inline float ridge2(float x, float y, int oct, uint32_t seed) {
  float a = .5f, sum = 0, n = 0, w = 1;
  for (int o = 0; o < oct; o++) { float v = 1 - std::fabs(vnoise2(x, y, seed + o * 977u) * 2 - 1); v *= v * w; w = clampf(v * 2, 0, 1); sum += a * v; n += a; a *= .5f; float nx = x * 1.7f - y * 1.1f, ny = x * 1.1f + y * 1.7f; x = nx + 3.3f; y = ny + 9.9f; }
  return sum / n;
}

inline vec3 hsv(float h, float s, float v) {
  h = h - std::floor(h); float i = std::floor(h * 6), f = h * 6 - i, p = v * (1 - s), q = v * (1 - f * s), t = v * (1 - (1 - f) * s);
  switch ((int)i % 6) { case 0: return {v, t, p}; case 1: return {q, v, p}; case 2: return {p, v, t}; case 3: return {p, q, v}; case 4: return {t, p, v}; default: return {v, p, q}; }
}
inline vec3 srgbToLin(vec3 c) { auto f = [](float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); }; return {f(c.x), f(c.y), f(c.z)}; }
