#include "mesh.h"
#include "../core/util.h"
#include <map>
#include <memory>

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

static std::map<std::string, std::unique_ptr<GpuMesh>> s_cache;
GpuMesh* upload(const MeshData& d) {
  auto* g = new GpuMesh();
  if (d.v.empty() || d.i.empty()) return g;
  size_t vb = d.v.size() * sizeof(Vertex), ib = d.i.size() * 4; g->iOff = (vb + 255) / 256 * 256;
  g->buf = gpu::buffer(g->iOff + ib, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, true);
  gpu::upload(g->buf, 0, d.v.data(), vb); gpu::upload(g->buf, g->iOff, d.i.data(), ib);
  g->count = (uint32_t)d.i.size(); g->box = d.box; g->idx = d.i; g->pos.reserve(d.v.size());
  for (auto& v : d.v) g->pos.push_back({v.px, v.py, v.pz});
  return g;
}
void release(GpuMesh* m) { if (!m) return; gpu::destroy(m->buf); delete m; }
GpuMesh* get(const std::string& key, const std::function<MeshData()>& gen) {
  auto it = s_cache.find(key);
  if (it != s_cache.end()) { it->second->lastUse = s_frame; return it->second.get(); }
  GpuMesh* g = upload(gen()); g->lastUse = s_frame; s_cache[key].reset(g); return g;
}
int collect() {
  int n = 0;
  for (auto it = s_cache.begin(); it != s_cache.end();) {
    if (s_frame - it->second->lastUse > 600) { gpu::destroy(it->second->buf); it = s_cache.erase(it); n++; } else ++it;
  }
  return n;
}
}
