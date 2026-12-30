#include "mesh.h"
#include "renderer.h"
#include "../core/util.h"
#include <map>
#include <algorithm>
#include <memory>
#include <chrono>
#include <cstring>
#include <thread>
#include "../core/jobs.h"
#include <unordered_map>

namespace meshes {
static uint64_t s_frame = 1;
uint64_t frameNo() { return s_frame; }
void nextFrame() { s_frame++; }

static void vtx(MeshData& m, vec3 p, vec3 n, vec2 uv) {
  Vertex v; v.px = p.x; v.py = p.y; v.pz = p.z; v.nx = n.x; v.ny = n.y; v.nz = n.z; v.u = uv.x; v.v = uv.y; m.v.push_back(v); m.box.add(p);
}
// сетка (cols+1)×(rows+1) вершин: f(u, v) → позиция, нормаль
static void grid(MeshData& m, int cols, int rows, const std::function<void(float, float, vec3&, vec3&)>& f, bool flip = false, vec2 uvS = {1, 1}) {
  uint32_t base = (uint32_t)m.v.size();
  for (int r = 0; r <= rows; r++) for (int c = 0; c <= cols; c++) {
    float u = (float)c / cols, v = (float)r / rows; vec3 p, n; f(u, v, p, n); vtx(m, p, n, {u * uvS.x, v * uvS.y});
  }
  for (int r = 0; r < rows; r++) for (int c = 0; c < cols; c++) {
    uint32_t a = base + r * (cols + 1) + c, b = a + 1, d = a + (cols + 1), e = d + 1;
    if (!flip) { m.i.insert(m.i.end(), {a, d, b, b, d, e}); } else { m.i.insert(m.i.end(), {a, b, d, b, e, d}); }
  }
}
MeshData box(vec3 s, int sx, int sy, int sz) {
  MeshData m; vec3 h = s * 0.5f;
  struct F { vec3 n, u, v; float w, hgt; int cu, cv; };
  // для каждой грани: нормаль, оси u (вправо) и v (вниз)
  F faces[6] = {{{1, 0, 0}, {0, 0, -1}, {0, -1, 0}, s.z, s.y, sz, sy}, {{-1, 0, 0}, {0, 0, 1}, {0, -1, 0}, s.z, s.y, sz, sy},
                {{0, 1, 0}, {1, 0, 0}, {0, 0, 1}, s.x, s.z, sx, sz}, {{0, -1, 0}, {1, 0, 0}, {0, 0, -1}, s.x, s.z, sx, sz},
                {{0, 0, 1}, {1, 0, 0}, {0, -1, 0}, s.x, s.y, sx, sy}, {{0, 0, -1}, {-1, 0, 0}, {0, -1, 0}, s.x, s.y, sx, sy}};
  for (auto& f : faces) {
    vec3 c = f.n * (std::fabs(f.n.x) * h.x + std::fabs(f.n.y) * h.y + std::fabs(f.n.z) * h.z);
    grid(m, f.cu + 1, f.cv + 1, [&](float u, float v, vec3& p, vec3& n) { p = c + f.u * ((u - .5f) * f.w) + f.v * ((v - .5f) * f.hgt); n = f.n; });
  }
  return m;
}
MeshData sphere(float r, float hgt, int radial, int rings, bool hemi) {
  MeshData m; radial = std::max(radial, 3); rings = std::max(rings, 2);
  float sy = hgt / (2 * r);
  grid(m, radial, rings, [&](float u, float v, vec3& p, vec3& n) {
    float th = u * TAU, ph = (hemi ? v * 0.5f : v) * PI;
    n = {-std::sin(ph) * std::sin(th), std::cos(ph), -std::sin(ph) * std::cos(th)};
    p = {n.x * r, n.y * r * sy, n.z * r}; if (std::fabs(sy - 1) > 1e-4f) n = normalize({n.x, n.y / sy, n.z});
  });
  if (hemi) { uint32_t c0 = (uint32_t)m.v.size(); vtx(m, {0, 0, 0}, {0, -1, 0}, {.5f, .5f});
    for (int i = 0; i <= radial; i++) { float th = (float)i / radial * TAU; vtx(m, {-std::sin(th) * r, 0, -std::cos(th) * r}, {0, -1, 0}, {.5f - std::sin(th) * .5f, .5f - std::cos(th) * .5f}); }
    for (int i = 0; i < radial; i++) m.i.insert(m.i.end(), {c0, c0 + 2 + i, c0 + 1 + i}); }
  return m;
}
MeshData capsule(float r, float hgt, int radial, int rings) {
  MeshData m; radial = std::max(radial, 3); rings = std::max(rings, 1); float half = std::max(hgt * .5f - r, 0.f);
  int capR = std::max(rings * 2, 4);
  // верхняя полусфера, цилиндр, нижняя полусфера — одна сетка по «широте» t
  int rowsTotal = capR * 2 + rings;
  grid(m, radial, rowsTotal, [&](float u, float v, vec3& p, vec3& n) {
    float th = u * TAU; float row = v * rowsTotal; float ph, y;
    if (row <= capR) { ph = row / capR * PI * .5f; n = {-std::sin(ph) * std::sin(th), std::cos(ph), -std::sin(ph) * std::cos(th)}; p = n * r; p.y += half; }
    else if (row >= capR + rings) { ph = PI * .5f + (row - capR - rings) / capR * PI * .5f; n = {-std::sin(ph) * std::sin(th), std::cos(ph), -std::sin(ph) * std::cos(th)}; p = n * r; p.y -= half; }
    else { y = half - (row - capR) / rings * 2 * half; n = {-std::sin(th), 0, -std::cos(th)}; p = n * r; p.y = y; }
  });
  return m;
}
MeshData cylinder(float top, float bot, float hgt, int radial, int rings, bool capT, bool capB) {
  MeshData m; radial = std::max(radial, 3); rings = std::max(rings, 0) + 1; float h = hgt * .5f;
  float slope = (bot - top) / std::max(hgt, 1e-4f);
  grid(m, radial, rings, [&](float u, float v, vec3& p, vec3& n) {
    float th = u * TAU; float r = top + (bot - top) * v; float y = h - v * hgt;
    p = {-std::sin(th) * r, y, -std::cos(th) * r}; n = normalize(vec3(-std::sin(th), slope, -std::cos(th)));
  });
  auto cap = [&](float y, float r, float ny) {
    if (r <= 0) return; uint32_t c0 = (uint32_t)m.v.size(); vtx(m, {0, y, 0}, {0, ny, 0}, {.5f, .5f});
    for (int i = 0; i <= radial; i++) { float th = (float)i / radial * TAU; vtx(m, {-std::sin(th) * r, y, -std::cos(th) * r}, {0, ny, 0}, {.5f - std::sin(th) * .5f, .5f - std::cos(th) * .5f * ny}); }
    for (int i = 0; i < radial; i++) { if (ny > 0) m.i.insert(m.i.end(), {c0, c0 + 1 + i, c0 + 2 + i}); else m.i.insert(m.i.end(), {c0, c0 + 2 + i, c0 + 1 + i}); }
  };
  if (capT) cap(h, top, 1); if (capB) cap(-h, bot, -1);
  return m;
}
MeshData plane(vec2 s, int sw, int sd) {
  MeshData m;
  grid(m, sw + 1, sd + 1, [&](float u, float v, vec3& p, vec3& n) { p = {(u - .5f) * s.x, 0, (v - .5f) * s.y}; n = {0, 1, 0}; });
  return m;
}
MeshData quad(vec2 s) {
  MeshData m;
  grid(m, 1, 1, [&](float u, float v, vec3& p, vec3& n) { p = {(u - .5f) * s.x, (.5f - v) * s.y, 0}; n = {0, 0, 1}; });
  return m;
}
MeshData prism(float ltr, vec3 s) {
  MeshData m; vec3 h = s * .5f; float tx = (ltr - .5f) * s.x;
  vec3 A{-h.x, -h.y, 0}, B{h.x, -h.y, 0}, C{tx, h.y, 0}; vec3 dz{0, 0, h.z};
  auto tri = [&](vec3 a, vec3 b, vec3 c) { vec3 n = normalize(cross(b - a, c - a)); uint32_t i0 = (uint32_t)m.v.size(); vtx(m, a, n, {0, 1}); vtx(m, b, n, {1, 1}); vtx(m, c, n, {.5f, 0}); m.i.insert(m.i.end(), {i0, i0 + 1, i0 + 2}); };
  auto quadF = [&](vec3 a, vec3 b, vec3 c, vec3 d) { vec3 n = normalize(cross(b - a, d - a)); uint32_t i0 = (uint32_t)m.v.size(); vtx(m, a, n, {0, 1}); vtx(m, b, n, {1, 1}); vtx(m, c, n, {1, 0}); vtx(m, d, n, {0, 0}); m.i.insert(m.i.end(), {i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3}); };
  tri(A + dz, B + dz, C + dz); tri(B - dz, A - dz, C - dz);
  quadF(A - dz, B - dz, B + dz, A + dz);           // низ
  quadF(B + dz, B - dz, C - dz, C + dz);           // правый скат
  quadF(A - dz, A + dz, C + dz, C - dz);           // левый скат
  return m;
}
MeshData torus(float inner, float outer, int rings, int seg) {
  MeshData m; rings = std::max(rings, 3); seg = std::max(seg, 3); float R = (inner + outer) * .5f, r = (outer - inner) * .5f;
  grid(m, rings, seg, [&](float u, float v, vec3& p, vec3& n) {
    float a = u * TAU, b = v * TAU; vec3 c{-std::sin(a) * R, 0, -std::cos(a) * R}; vec3 d{-std::sin(a), 0, -std::cos(a)};
    n = d * std::cos(b) + vec3(0, std::sin(b), 0); p = c + n * r;
  }, true);
  return m;
}

// плоский четырёхугольник a-b-c-d (против часовой, если смотреть с лицевой стороны); uv — по реальным размерам (м)
static void quadF(MeshData& m, vec3 a, vec3 b, vec3 c, vec3 d) {
  vec3 n = normalize(cross(b - a, d - a)); uint32_t i0 = (uint32_t)m.v.size();
  float w = length(b - a), h = length(d - a);
  vtx(m, a, n, {0, h}); vtx(m, b, n, {w, h}); vtx(m, c, n, {w, 0}); vtx(m, d, n, {0, 0}); m.i.insert(m.i.end(), {i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3});
}
MeshData stairs(vec3 s, int steps) {
  MeshData m; steps = std::max(steps, 1); vec3 h = s * .5f; float sh = s.y / steps, sd = s.z / steps;
  for (int k = 0; k < steps; k++) {
    float y0 = -h.y + k * sh, y1 = y0 + sh, z0 = h.z - k * sd, z1 = z0 - sd;   // ступень k: передняя кромка z0, задняя z1
    quadF(m, {-h.x, y0, z0}, {h.x, y0, z0}, {h.x, y1, z0}, {-h.x, y1, z0});       // подступенок (смотрит +Z)
    quadF(m, {-h.x, y1, z0}, {h.x, y1, z0}, {h.x, y1, z1}, {-h.x, y1, z1});       // проступь (вверх)
    // боковины: столбец от низа до верха ступени
    quadF(m, {h.x, -h.y, z0}, {h.x, -h.y, z1}, {h.x, y1, z1}, {h.x, y1, z0});
    quadF(m, {-h.x, -h.y, z1}, {-h.x, -h.y, z0}, {-h.x, y1, z0}, {-h.x, y1, z1});
  }
  quadF(m, {h.x, -h.y, -h.z}, {-h.x, -h.y, -h.z}, {-h.x, h.y, -h.z}, {h.x, h.y, -h.z});   // задняя стенка
  quadF(m, {-h.x, -h.y, -h.z}, {h.x, -h.y, -h.z}, {h.x, -h.y, h.z}, {-h.x, -h.y, h.z});   // дно
  return m;
}
MeshData tube(float ri, float ro, float hgt, int radial) {
  if (ri > ro) std::swap(ri, ro);
  MeshData m = cylinder(ro, ro, hgt, radial, 0, false, false);
  MeshData in = cylinder(ri, ri, hgt, radial, 0, false, false);
  uint32_t b = (uint32_t)m.v.size();
  for (auto v : in.v) { v.nx = -v.nx; v.ny = -v.ny; v.nz = -v.nz; m.v.push_back(v); }
  for (size_t k = 0; k + 2 < in.i.size(); k += 3) m.i.insert(m.i.end(), {b + in.i[k], b + in.i[k + 2], b + in.i[k + 1]});
  radial = std::max(radial, 3); float h = hgt * .5f;
  for (int side = 0; side < 2; side++) {   // кольца сверху и снизу
    float y = side ? -h : h, ny = side ? -1.f : 1.f; uint32_t c0 = (uint32_t)m.v.size();
    for (int i = 0; i <= radial; i++) { float th = (float)i / radial * TAU, sx = -std::sin(th), sz = -std::cos(th);
      vtx(m, {sx * ro, y, sz * ro}, {0, ny, 0}, {.5f + sx * .5f, .5f + sz * .5f}); vtx(m, {sx * ri, y, sz * ri}, {0, ny, 0}, {.5f + sx * .5f * ri / ro, .5f + sz * .5f * ri / ro}); }
    for (int i = 0; i < radial; i++) { uint32_t a = c0 + i * 2, bo = a + 2, ai = a + 1, bi = a + 3;
      if (!side) m.i.insert(m.i.end(), {a, bo, ai, ai, bo, bi}); else m.i.insert(m.i.end(), {a, ai, bo, ai, bi, bo}); }
  }
  return m;
}
MeshData arch(vec3 s, float t, int radial) {
  MeshData m; vec3 h = s * .5f; t = std::min(std::max(t, .01f), std::min(h.x, s.y) * .95f);
  float ri = h.x - t, cy = std::max(s.y - t - ri, 0.f) - h.y;   // радиус проёма и высота центра полукруга (низ арки — y = −h.y)
  int N = std::max(radial / 2, 6);
  // контур проёма (внутренний) и соответствующие точки внешнего прямоугольника: от левого низа вверх, по дуге, вниз справа
  std::vector<vec3> in, out;
  in.push_back({-ri, -h.y, 0}); out.push_back({-h.x, -h.y, 0});
  std::vector<float> angs; for (int i = 0; i <= N; i++) angs.push_back(PI - PI * i / N);
  angs.push_back(std::atan2(h.y - cy, -h.x)); angs.push_back(std::atan2(h.y - cy, h.x));   // углы прямоугольника — точно в вершины контура
  std::sort(angs.begin(), angs.end(), [](float a, float b) { return a > b; });
  for (float a : angs) { vec3 p{std::cos(a) * ri, cy + std::sin(a) * ri, 0}; in.push_back(p);
    // луч из центра дуги до внешнего прямоугольника
    vec3 d{std::cos(a), std::sin(a), 0}; float k = 1e9f;
    if (std::fabs(d.x) > 1e-5f) k = std::min(k, h.x / std::fabs(d.x)); if (d.y > 1e-5f) k = std::min(k, (h.y - cy) / d.y);
    out.push_back({d.x * k, cy + d.y * k, 0}); }
  in.push_back({ri, -h.y, 0}); out.push_back({h.x, -h.y, 0});
  size_t n = in.size(); vec3 fz{0, 0, h.z};
  for (size_t i = 0; i + 1 < n; i++) {
    quadF(m, out[i] + fz, in[i] + fz, in[i + 1] + fz, out[i + 1] + fz);              // перед
    quadF(m, in[i] - fz, out[i] - fz, out[i + 1] - fz, in[i + 1] - fz);              // зад
    quadF(m, in[i] + fz, in[i] - fz, in[i + 1] - fz, in[i + 1] + fz);                // внутренняя поверхность проёма
  }
  // внешние стороны: левая, верх, правая; низ опор
  vec3 A{-h.x, -h.y, 0}, B{-h.x, h.y, 0}, C{h.x, h.y, 0}, D{h.x, -h.y, 0};
  quadF(m, A - fz, A + fz, B + fz, B - fz); quadF(m, B - fz, B + fz, C + fz, C - fz); quadF(m, C - fz, C + fz, D + fz, D - fz);
  quadF(m, vec3(-h.x, -h.y, 0) + fz, vec3(-h.x, -h.y, 0) - fz, vec3(-ri, -h.y, 0) - fz, vec3(-ri, -h.y, 0) + fz);
  quadF(m, vec3(ri, -h.y, 0) + fz, vec3(ri, -h.y, 0) - fz, vec3(h.x, -h.y, 0) - fz, vec3(h.x, -h.y, 0) + fz);
  return m;
}

// ---- скала: икосаэдр, каждая грань — треугольная сетка N×N (общие рёбра и углы — одни вершины), шум и сколы плоскостями ----
static float hash3(int x, int y, int z, uint32_t s) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2246822519u + s * 3266489917u;
  h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return (float)(h & 0xffffffu) / 16777215.f;
}
static float vnoise(vec3 p, uint32_t s) {   // гладкий шум значений 0..1
  float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z); int ix = (int)fx, iy = (int)fy, iz = (int)fz;
  auto q = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
  float ux = q(p.x - fx), uy = q(p.y - fy), uz = q(p.z - fz), r[2];
  for (int k = 0; k < 2; k++) {
    float a = lerpf(hash3(ix, iy, iz + k, s), hash3(ix + 1, iy, iz + k, s), ux), b = lerpf(hash3(ix, iy + 1, iz + k, s), hash3(ix + 1, iy + 1, iz + k, s), ux);
    r[k] = lerpf(a, b, uy);
  }
  return lerpf(r[0], r[1], uz);
}
static float fbm(vec3 p, int oct, uint32_t s) { float a = .5f, sum = 0, nrm = 0; for (int o = 0; o < oct; o++) { sum += a * vnoise(p, s + o); nrm += a; p = p * 2.03f + vec3(17.1f, 9.3f, 3.7f); a *= .5f; } return sum / nrm; }
static float ridged(vec3 p, int oct, uint32_t s) {
  float a = .5f, sum = 0, nrm = 0, w = 1;
  for (int o = 0; o < oct; o++) { float n = 1 - std::fabs(vnoise(p, s + 101 + o) * 2 - 1); n *= n * w; w = clampf(n * 2, 0, 1); sum += a * n; nrm += a; p = p * 2.11f + vec3(5.3f, 1.7f, 11.9f); a *= .5f; }
  return sum / nrm;
}
MeshData rock(vec3 size, int detail, int seed, float rough) {
  detail = clampi(detail, 1, 9); const int N = 1 << detail; uint32_t sd = (uint32_t)seed * 7919u + 13u;
  const float t = (1 + std::sqrt(5.f)) * .5f;
  vec3 C[12] = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
  for (auto& c : C) c = normalize(c);
  int F[20][3] = {{0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
                  {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1}};
  for (auto& f : F) if (dot(cross(C[f[1]] - C[f[0]], C[f[2]] - C[f[0]]), C[f[0]] + C[f[1]] + C[f[2]]) < 0) std::swap(f[1], f[2]);   // наружу, против часовой
  // вершины: 12 углов, по N-1 на каждом из 30 рёбер, внутренние граней
  std::vector<vec3> P(C, C + 12); std::map<std::pair<int, int>, int> eb;
  for (auto& f : F) for (int k = 0; k < 3; k++) { int a = f[k], b = f[(k + 1) % 3]; auto key = std::make_pair(std::min(a, b), std::max(a, b));
    if (eb.count(key)) continue; eb[key] = (int)P.size();
    for (int i = 1; i < N; i++) { float u = (float)i / N; P.push_back(normalize(C[key.first] * (1 - u) + C[key.second] * u)); } }
  MeshData m; m.i.reserve((size_t)20 * N * N * 3);
  std::vector<uint32_t> G((size_t)(N + 1) * (N + 1));
  auto edgeV = [&](int a, int b, int k) -> uint32_t { if (k == 0) return (uint32_t)a; if (k == N) return (uint32_t)b;   // k — шаг от a к b
    int base = eb[{std::min(a, b), std::max(a, b)}]; return (uint32_t)(a < b ? base + k - 1 : base + (N - k) - 1); };
  for (auto& f : F) {
    int A = f[0], B = f[1], Cc = f[2];
    for (int j = 0; j <= N; j++) for (int i = 0; i + j <= N; i++) {
      uint32_t id;
      if (j == 0) id = edgeV(A, B, i); else if (i == 0) id = edgeV(A, Cc, j); else if (i + j == N) id = edgeV(B, Cc, j);
      else { id = (uint32_t)P.size(); P.push_back(normalize(C[A] + (C[B] - C[A]) * ((float)i / N) + (C[Cc] - C[A]) * ((float)j / N))); }
      G[(size_t)j * (N + 1) + i] = id;
    }
    auto g = [&](int i, int j) { return G[(size_t)j * (N + 1) + i]; };
    for (int j = 0; j < N; j++) for (int i = 0; i + j < N; i++) {
      m.i.insert(m.i.end(), {g(i, j), g(i + 1, j), g(i, j + 1)});
      if (i + j < N - 1) m.i.insert(m.i.end(), {g(i + 1, j), g(i + 1, j + 1), g(i, j + 1)});
    }
  }
  // форма: крупные бугры, гребни, мелкая шероховатость; сколы — плоскостями
  vec3 off{(float)(seed % 97) * 3.1f, (float)(seed % 89) * 1.7f, (float)(seed % 83) * 2.3f};
  vec3 pn[6]; float pd[6];
  for (int k = 0; k < 6; k++) { pn[k] = normalize(vec3(hash3(k, 1, seed, sd) * 2 - 1, hash3(k, 2, seed, sd) * 2 - 1.3f, hash3(k, 3, seed, sd) * 2 - 1)); pd[k] = .62f + .22f * hash3(k, 4, seed, sd); }
  std::vector<float> H(P.size());
  jobs::each(P.size(), 512, [&](size_t i) {   // по всем ядрам
      vec3 p = P[i], o = p + off;
      float h = (fbm(o * 1.3f, 4, sd) - .5f) * .55f + (ridged(o * 3.1f, 5, sd) - .35f) * .22f * rough + (fbm(o * 11.f, 4, sd + 50) - .5f) * .05f * rough;
      vec3 q = p * (1 + h);
      for (int k = 0; k < 6; k++) { float s = dot(q, pn[k]) - pd[k]; if (s > 0) q = q - pn[k] * (s * .88f); }
      if (q.y < -.55f) q.y = -.55f + (q.y + .55f) * .25f;   // низ приплюснут: камень лежит, а не стоит на острие
      P[i] = q; H[i] = h; });
  m.v.resize(P.size()); std::vector<vec3> nrm(P.size(), vec3(0, 0, 0));
  for (size_t k = 0; k + 2 < m.i.size(); k += 3) { uint32_t a = m.i[k], b = m.i[k + 1], c = m.i[k + 2]; vec3 n = cross(P[b] - P[a], P[c] - P[a]); nrm[a] += n; nrm[b] += n; nrm[c] += n; }
  float hmin = 1e9f, hmax = -1e9f; for (float h : H) { hmin = std::min(hmin, h); hmax = std::max(hmax, h); }
  vec3 hs = size * .5f;
  for (size_t i = 0; i < P.size(); i++) {
    Vertex& v = m.v[i]; vec3 p{P[i].x * hs.x, P[i].y * hs.y, P[i].z * hs.z}; vec3 n = normalize(vec3(nrm[i].x / hs.x, nrm[i].y / hs.y, nrm[i].z / hs.z));
    v.px = p.x; v.py = p.y; v.pz = p.z; v.nx = n.x; v.ny = n.y; v.nz = n.z; v.u = p.x + p.z * .5f; v.v = p.y + p.z * .5f;
    float cr = clampf((H[i] - hmin) / std::max(hmax - hmin, 1e-6f), 0, 1);   // впадины темнее
    uint8_t g = (uint8_t)(255.f * (.55f + .45f * cr)); v.col[0] = v.col[1] = v.col[2] = g; v.col[3] = 255; m.box.add(p);
  }
  return m;
}

static std::map<std::string, std::unique_ptr<GpuMesh>> s_cache;
static bool s_clusters = true;
bool clustersEnabled() { return s_clusters; }
void setClustersEnabled(bool on) { s_clusters = on; }
// одинаковые во всём вершины → одна (для связности кластеров: иначе каждая копия выглядела бы краем)
static std::vector<uint32_t> canonical(const std::vector<Vertex>& V) {
  std::vector<uint32_t> rep(V.size()); std::unordered_map<uint64_t, uint32_t> m; m.reserve(V.size() * 2);
  for (size_t i = 0; i < V.size(); i++) {
    uint64_t h = 1469598103934665603ull; const uint8_t* b = (const uint8_t*)&V[i]; for (size_t k = 0; k < sizeof(Vertex); k++) { h ^= b[k]; h *= 1099511628211ull; }
    for (;;) { auto it = m.find(h); if (it == m.end()) { m.emplace(h, (uint32_t)i); rep[i] = (uint32_t)i; break; }
      if (std::memcmp(&V[it->second], &V[i], sizeof(Vertex)) == 0) { rep[i] = it->second; break; } h++; }
  }
  return rep;
}
std::shared_ptr<clu::Mesh> buildClusters(const std::vector<Vertex>& V, const std::vector<uint32_t>& I) {
  if (I.size() / 3 < (size_t)clu::MINTRI) return nullptr;
  auto t0 = std::chrono::steady_clock::now();
  std::vector<uint32_t> rep = canonical(V), ci(I.size()); for (size_t k = 0; k < I.size(); k++) ci[k] = I[k] < V.size() ? rep[I[k]] : I[k];
  auto cm = std::make_shared<clu::Mesh>();
  if (!clu::build(&V[0].px, sizeof(Vertex), V.size(), ci.data(), ci.size(), *cm)) return nullptr;
  double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  logf("кластеры: %zu треугольников → %zu кластеров, уровней %d, срезов %zu (%.0f мс)", I.size() / 3, cm->cl.size(), cm->levels, cm->cuts.size(), ms);
  return cm;
}
GpuMesh* upload(const MeshData& d, bool clusters) {
  auto* g = new GpuMesh();
  if (d.v.empty() || d.i.empty()) return g;
  if (clusters && s_clusters) g->clu = buildClusters(d.v, d.i);
  const std::vector<uint32_t>& I = g->clu ? g->clu->idx : d.i;
  size_t vb = d.v.size() * sizeof(Vertex), ib = I.size() * 4; g->iOff = (vb + 255) / 256 * 256;
  VkBufferUsageFlags u = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
  if (gpu::rtSupported) u |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;   // из сетки строится BLAS для лучей
  if (gpu::dev) { g->buf = gpu::buffer(g->iOff + ib, u, false, true); gpu::upload(g->buf, 0, d.v.data(), vb); gpu::upload(g->buf, g->iOff, I.data(), ib); }   // без видеокарты (проверки физики) сетка живёт только в памяти
  g->count = g->clu ? g->clu->baseCount : (uint32_t)d.i.size(); g->box = d.box; g->idx = d.i; g->pos.reserve(d.v.size());
  for (auto& v : d.v) g->pos.push_back({v.px, v.py, v.pz});
  return g;
}
void release(GpuMesh* m) { if (!m) return; rnd::rtForget(m->buf.buf); gpu::destroy(m->buf); delete m; }
GpuMesh* get(const std::string& key, const std::function<MeshData()>& gen, bool clusters) {
  bool c = clusters && s_clusters; const std::string& k = c ? key + "|clu" : key;
  auto it = s_cache.find(k);
  if (it != s_cache.end()) { it->second->lastUse = s_frame; return it->second.get(); }
  GpuMesh* g = upload(gen(), c); g->lastUse = s_frame; s_cache[k].reset(g); return g;
}
int collect() {
  int n = 0;
  for (auto it = s_cache.begin(); it != s_cache.end();) {
    if (s_frame - it->second->lastUse > 600) { rnd::rtForget(it->second->buf.buf); gpu::destroy(it->second->buf); it = s_cache.erase(it); n++; } else ++it;
  }
  return n;
}
}
