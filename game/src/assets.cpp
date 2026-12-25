#include "assets.h"
#include "core/util.h"
#include "gfx/res.h"
#include <stb_image.h>
#include <cstdio>
#include <cstring>
#include <map>
#include <sstream>

namespace assets {
std::string root;
static std::map<std::string, TexSet> s_sets;
static std::map<std::string, uint32_t> s_tex;
static std::map<std::string, std::unique_ptr<Model>> s_models;
struct MatDef { int mask = 0; std::string col, nrm, orm; vec4 color{1, 1, 1, 1}; };
static std::map<std::string, MatDef> s_mats;

bool init(const std::string& exeDir) {
  for (const std::string& c : {fs::join(exeDir, "assets"), std::string("game/assets"), fs::join(exeDir, "../game/assets")})
    if (fs::exists(fs::join(c, "models/materials.txt"))) { root = c; break; }
  if (root.empty()) return false;
  std::string text; fs::readText(fs::join(root, "models/materials.txt"), text);
  std::istringstream in(text); std::string line;
  while (std::getline(in, line)) {
    std::istringstream ls(line); std::string key, f; MatDef m;
    if (!std::getline(ls, key, '\t')) continue;
    std::getline(ls, f, '\t'); m.mask = atoi(f.c_str());
    std::getline(ls, m.col, '\t'); std::getline(ls, m.nrm, '\t'); std::getline(ls, m.orm, '\t');
    for (int i = 0; i < 4; i++) { std::getline(ls, f, '\t'); m.color[i] = f.empty() ? 1.f : (float)atof(f.c_str()); }
    s_mats[key] = m;
  }
  return true;
}

// мипы вручную: у листвы с отсечением по альфе доля видимых точек не должна падать с расстоянием
static uint32_t loadTex(const std::string& path, bool srgb, bool coverage) {
  if (!coverage) return texFromFile(path, srgb);
  int w, h, c; std::vector<uint8_t> file; if (!fs::readBytes(path, file)) return 0;
  stbi_uc* px = stbi_load_from_memory(file.data(), (int)file.size(), &w, &h, &c, 4);
  if (!px) return 0;
  std::vector<std::vector<uint8_t>> levels; levels.emplace_back(px, px + (size_t)w * h * 4); stbi_image_free(px);
  auto cover = [](const std::vector<uint8_t>& d, float k) { size_t n = 0; for (size_t i = 3; i < d.size(); i += 4) if (d[i] * k >= 127.5f) n++; return (float)n / (float)(d.size() / 4); };
  float want = cover(levels[0], 1);
  int cw = w, ch = h;
  while (cw > 1 || ch > 1) {
    int nw = std::max(cw / 2, 1), nh = std::max(ch / 2, 1); const auto& s = levels.back(); std::vector<uint8_t> d((size_t)nw * nh * 4);
    for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) {
      int sum[4] = {0, 0, 0, 0}, wsum = 0, rgb[3] = {0, 0, 0};
      for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) {
        const uint8_t* p = &s[((size_t)std::min(y * 2 + j, ch - 1) * cw + std::min(x * 2 + i, cw - 1)) * 4];
        for (int k = 0; k < 4; k++) sum[k] += p[k];
        for (int k = 0; k < 3; k++) rgb[k] += p[k] * p[3]; wsum += p[3];
      }
      for (int k = 0; k < 3; k++) d[((size_t)y * nw + x) * 4 + k] = (uint8_t)(wsum ? rgb[k] / wsum : sum[k] / 4);
      d[((size_t)y * nw + x) * 4 + 3] = (uint8_t)(sum[3] / 4);
    }
    float lo = .5f, hi = 6;
    for (int it = 0; it < 12; it++) { float m = (lo + hi) * .5f; if (cover(d, m) < want) lo = m; else hi = m; }
    std::vector<uint8_t> scaled = d; for (size_t i = 3; i < scaled.size(); i += 4) scaled[i] = (uint8_t)std::min(255.f, d[i] * lo);
    levels.push_back(std::move(scaled)); cw = nw; ch = nh;
  }
  return texFromMips(levels, w, h, srgb);
}

uint32_t texture(const std::string& file, bool srgb, bool keepCoverage) {
  auto it = s_tex.find(file); if (it != s_tex.end()) return it->second;
  std::string path = fs::join(fs::join(root, "tex"), file);
  uint32_t t = fs::exists(path) ? loadTex(path, srgb, keepCoverage) : 0;
  return s_tex[file] = t;
}

const TexSet& tex(const std::string& name) {
  auto it = s_sets.find(name); if (it != s_sets.end()) return it->second;
  TexSet t; t.col = texture(name + "_col.jpg", true); t.nrm = texture(name + "_nrm.jpg", false); t.orm = texture(name + "_orm.jpg", false); t.em = texture(name + "_em.jpg", true);
  return s_sets[name] = t;
}

rnd::Material pbr(const std::string& set, vec3 tint, float rough, float metal, vec2 uv) {
  const TexSet& t = tex(set); rnd::Material m;
  m.tAlb = t.col; m.tNrm = t.nrm; m.tORM = t.orm; m.tEm = t.em; m.albedo = vec4(tint, 1); m.rough = rough; m.metal = metal; m.uv = {uv.x, uv.y, 0, 0}; m.flags = 8;
  return m;
}
rnd::Material flat(vec3 color, float rough, float metal, vec3 emission) {
  rnd::Material m; m.albedo = vec4(color, 1); m.rough = rough; m.metal = metal; m.emission = emission; m.flags = 8; return m;
}

float Model::height() const { float h = 0; for (auto& v : vars) h = std::max(h, v.box.hi.y); return h; }

const Model* model(const std::string& name) {
  auto it = s_models.find(name); if (it != s_models.end()) return it->second.get();
  std::vector<uint8_t> d;
  if (!fs::readBytes(fs::join(fs::join(root, "models"), name + ".dm"), d) || d.size() < 8 || memcmp(d.data(), "DM01", 4) != 0) { loge("нет модели %s", name.c_str()); s_models[name] = nullptr; return nullptr; }
  size_t p = 4; bool bad = false;
  auto get = [&](void* out, size_t n) { if (p + n > d.size()) { bad = true; memset(out, 0, n); return; } memcpy(out, d.data() + p, n); p += n; };
  auto u32 = [&]() { uint32_t v; get(&v, 4); return v; };
  auto m = std::make_unique<Model>();
  uint32_t nv = u32();
  for (uint32_t i = 0; i < nv && !bad; i++) {
    Variant var; float box[6]; get(box, sizeof box); var.box.lo = {box[0], box[1], box[2]}; var.box.hi = {box[3], box[4], box[5]};
    uint32_t np = u32();
    for (uint32_t k = 0; k < np && !bad; k++) {
      char kb[49] = {0}; get(kb, 48); uint32_t flags = u32(), count = u32();
      if (count > 2000000) { bad = true; break; }
      MeshData md; md.v.resize(count); get(md.v.data(), (size_t)count * sizeof(Vertex));
      for (auto& v : md.v) md.box.add({v.px, v.py, v.pz});
      Part part;
      for (int l = 0; l < 3 && !bad; l++) {
        uint32_t ni = u32(); if (ni > 6000000) { bad = true; break; }
        md.i.resize(ni); get(md.i.data(), (size_t)ni * 4);
        for (uint32_t x : md.i) if (x >= count) bad = true;
        if (!bad) part.lod[l] = upload(md);
      }
      MatDef def = s_mats[kb];
      rnd::Material mat; mat.flags = 8; mat.albedo = def.color;
      if (def.col != "-") mat.tAlb = texture(def.col, true, (flags & 1) != 0);
      if (def.nrm != "-") mat.tNrm = texture(def.nrm, false);
      if (def.orm != "-") mat.tORM = texture(def.orm, false);
      mat.rough = 1; mat.metal = def.orm != "-" ? 1.f : 0.f;
      if (flags & 1) { mat.flags |= 1 | 64; mat.alphaCut = .45f; }
      if (flags & 2) mat.doubleSided = true;
      if (flags & 8) { mat.flags |= 32; mat.wind = .14f; }   // качается на ветру (вес — в альфе вершин)
      if (flags & 4) { part.blend = true; mat.flags |= 16; mat.albedo.w = .25f; mat.rough = .05f; }
      part.mat = mat; var.parts.push_back(std::move(part));
    }
    m->vars.push_back(std::move(var));
  }
  if (bad) { loge("модель %s повреждена", name.c_str()); s_models[name] = nullptr; return nullptr; }
  return (s_models[name] = std::move(m)).get();
}
}

std::unique_ptr<GpuMesh> upload(const MeshData& d) { return std::unique_ptr<GpuMesh>(meshes::upload(d, false)); }

// ---------------- сетки ----------------
namespace mg {
void append(MeshData& dst, const MeshData& src, const mat4& M, vec3 color) {
  uint32_t base = (uint32_t)dst.v.size();
  mat4 N = transpose(inverse(M));
  float det = dot(M.col(0), cross(M.col(1), M.col(2)));
  for (const Vertex& s : src.v) {
    Vertex v = s;
    vec3 p = xformPoint(M, {s.px, s.py, s.pz}), n = normalize(xformDir(N, {s.nx, s.ny, s.nz}));
    v.px = p.x; v.py = p.y; v.pz = p.z; v.nx = n.x; v.ny = n.y; v.nz = n.z;
    v.col[0] = (uint8_t)(s.col[0] * saturate(color.x)); v.col[1] = (uint8_t)(s.col[1] * saturate(color.y)); v.col[2] = (uint8_t)(s.col[2] * saturate(color.z));
    dst.v.push_back(v); dst.box.add(p);
  }
  for (size_t k = 0; k + 2 < src.i.size(); k += 3) {
    dst.i.push_back(base + src.i[k]);
    dst.i.push_back(base + src.i[k + (det < 0 ? 2 : 1)]);
    dst.i.push_back(base + src.i[k + (det < 0 ? 1 : 2)]);
  }
}

static Vertex vert(vec3 p, vec3 n, float u, float v) { Vertex x; x.px = p.x; x.py = p.y; x.pz = p.z; x.nx = n.x; x.ny = n.y; x.nz = n.z; x.u = u; x.v = v; return x; }

MeshData roundBox(vec3 size, float r, int seg) {
  MeshData m; vec3 h = size * .5f; r = std::min(r, std::min(h.x, std::min(h.y, h.z)) * .98f);
  auto coords = [&](float e) { std::vector<float> c; for (int i = 0; i <= seg; i++) c.push_back(-e + r * i / seg); for (int i = 0; i <= seg; i++) c.push_back(e - r + r * i / seg); return c; };
  for (int axis = 0; axis < 3; axis++) for (int sgn = -1; sgn <= 1; sgn += 2) {
    int a = (axis + 1) % 3, b = (axis + 2) % 3;
    auto ca = coords(h[a]), cb = coords(h[b]);
    uint32_t base = (uint32_t)m.v.size(); int na = (int)ca.size(), nb = (int)cb.size();
    for (int j = 0; j < nb; j++) for (int i = 0; i < na; i++) {
      vec3 p; p[axis] = h[axis] * sgn; p[a] = ca[i]; p[b] = cb[j];
      vec3 in{clampf(p.x, -h.x + r, h.x - r), clampf(p.y, -h.y + r, h.y - r), clampf(p.z, -h.z + r, h.z - r)};
      vec3 face; face[axis] = (float)sgn;
      vec3 n = r > 1e-5f ? normalize(p - in) : face;
      vec3 q = r > 1e-5f ? in + n * r : p;
      // UV в метрах: у боковых граней v — вверх
      float u = axis == 0 ? q.z * -sgn : axis == 1 ? q.x : q.x * sgn, vv = axis == 1 ? q.z * sgn : -q.y;
      m.v.push_back(vert(q, n, u, vv)); m.box.add(q);
    }
    for (int j = 0; j + 1 < nb; j++) for (int i = 0; i + 1 < na; i++) {
      uint32_t i00 = base + j * na + i, i10 = i00 + 1, i01 = i00 + na, i11 = i01 + 1;
      if (sgn > 0) m.i.insert(m.i.end(), {i00, i10, i11, i00, i11, i01});
      else m.i.insert(m.i.end(), {i00, i11, i10, i00, i01, i11});
    }
  }
  return m;
}

MeshData tube(const std::vector<vec3>& path, const std::vector<float>& rad, int sides, bool caps) {
  MeshData m; size_t n = path.size(); if (n < 2) return m;
  vec3 ref{0, 0, 1}; float len = 0;
  std::vector<vec3> T(n);
  for (size_t i = 0; i < n; i++) T[i] = normalize(path[std::min(i + 1, n - 1)] - path[i ? i - 1 : 0]);
  if (std::fabs(dot(T[0], ref)) > .9f) ref = {1, 0, 0};
  vec3 U = normalize(cross(ref, T[0]));
  for (size_t i = 0; i < n; i++) {
    U = normalize(U - T[i] * dot(U, T[i])); vec3 V = cross(T[i], U);
    if (i) len += length(path[i] - path[i - 1]);
    for (int k = 0; k <= sides; k++) {
      float a = TAU * k / sides; vec3 d = U * std::cos(a) + V * std::sin(a);
      vec3 p = path[i] + d * rad[i]; m.v.push_back(vert(p, d, (float)k / sides * 2, len * 2)); m.box.add(p);
    }
  }
  uint32_t W = (uint32_t)sides + 1;
  for (uint32_t i = 0; i + 1 < n; i++) for (uint32_t k = 0; k < (uint32_t)sides; k++) {
    uint32_t a = i * W + k, b = a + 1, c = a + W, d = c + 1;
    m.i.insert(m.i.end(), {a, b, d, a, d, c});
  }
  if (caps) for (int end = 0; end < 2; end++) {
    size_t i = end ? n - 1 : 0; vec3 nn = end ? T[i] : -T[i];
    uint32_t c = (uint32_t)m.v.size(); m.v.push_back(vert(path[i] + nn * (rad[i] * .4f), nn, .5f, .5f));
    for (uint32_t k = 0; k < (uint32_t)sides; k++) {
      uint32_t a = (uint32_t)i * W + k;
      if (end) m.i.insert(m.i.end(), {a, a + 1, c}); else m.i.insert(m.i.end(), {a + 1, a, c});
    }
  }
  return m;
}

MeshData ellipsoid(vec3 r, int radial, int rings) {
  MeshData m;
  for (int j = 0; j <= rings; j++) {
    float th = PI * j / rings, y = -std::cos(th), s = std::sin(th);
    for (int i = 0; i <= radial; i++) {
      float a = TAU * i / radial; vec3 u{s * std::cos(a), y, -s * std::sin(a)};
      vec3 p = u * r; vec3 nn = normalize(vec3(u.x / std::max(r.x, 1e-4f), u.y / std::max(r.y, 1e-4f), u.z / std::max(r.z, 1e-4f)));
      m.v.push_back(vert(p, nn, (float)i / radial * 2, (float)j / rings)); m.box.add(p);
    }
  }
  uint32_t W = (uint32_t)radial + 1;
  for (uint32_t j = 0; j < (uint32_t)rings; j++) for (uint32_t i = 0; i < (uint32_t)radial; i++) {
    uint32_t a = j * W + i; m.i.insert(m.i.end(), {a, a + 1, a + W + 1, a, a + W + 1, a + W});
  }
  return m;
}

MeshData lathe(const std::vector<vec2>& pr, int radial) {
  MeshData m; int n = (int)pr.size();
  for (int j = 0; j < n; j++) {
    vec2 a = pr[std::max(j - 1, 0)], b = pr[std::min(j + 1, n - 1)];
    float dr = b.x - a.x, dy = b.y - a.y, l = std::max(std::sqrt(dr * dr + dy * dy), 1e-5f);
    for (int i = 0; i <= radial; i++) {
      float t = TAU * i / radial, c = std::cos(t), s = -std::sin(t);
      vec3 p{pr[j].x * c, pr[j].y, pr[j].x * s}; vec3 nn = normalize(vec3(c * dy / l, -dr / l, s * dy / l));
      m.v.push_back(vert(p, nn, (float)i / radial * 2, (float)j / n * 2)); m.box.add(p);
    }
  }
  uint32_t W = (uint32_t)radial + 1;
  for (uint32_t j = 0; j + 1 < (uint32_t)n; j++) for (uint32_t i = 0; i < (uint32_t)radial; i++) {
    uint32_t a = j * W + i; m.i.insert(m.i.end(), {a, a + 1, a + W + 1, a, a + W + 1, a + W});
  }
  return m;
}
void finish(MeshData& d) { d.box = AABB(); for (auto& v : d.v) d.box.add({v.px, v.py, v.pz}); }
void computeNormals(MeshData& d) {
  std::vector<vec3> n(d.v.size());
  for (size_t k = 0; k + 2 < d.i.size(); k += 3) {
    const Vertex &a = d.v[d.i[k]], &b = d.v[d.i[k + 1]], &c = d.v[d.i[k + 2]];
    vec3 f = cross(vec3(b.px - a.px, b.py - a.py, b.pz - a.pz), vec3(c.px - a.px, c.py - a.py, c.pz - a.pz));
    n[d.i[k]] += f; n[d.i[k + 1]] += f; n[d.i[k + 2]] += f;
  }
  for (size_t i = 0; i < d.v.size(); i++) { vec3 u = normalize(n[i]); d.v[i].nx = u.x; d.v[i].ny = u.y; d.v[i].nz = u.z; }
}
}

// ---------------- кадр ----------------
static AABB xbox(const AABB& b, const mat4& M) {
  vec3 c = (b.lo + b.hi) * .5f, e = (b.hi - b.lo) * .5f, wc = xformPoint(M, c), we;
  for (int i = 0; i < 3; i++) we[i] = std::fabs(M(i, 0)) * e.x + std::fabs(M(i, 1)) * e.y + std::fabs(M(i, 2)) * e.z;
  AABB r; r.lo = wc - we; r.hi = wc + we; return r;
}
rnd::Draw& Frame::add(const GpuMesh* m, const mat4& M, const rnd::Material& mat, bool shadow) {
  draws.emplace_back(); rnd::Draw& d = draws.back();
  d.buf = m->buf.buf; d.iOff = m->iOff; d.count = m->count; d.M = M; d.prevM = M; d.mat = mat; d.castShadow = shadow; d.box = xbox(m->box, M);
  return d;
}
void Frame::addModel(const assets::Model* m, int variant, const mat4& M, vec3 tint, float lodScale, bool shadow, const rnd::Material* over, bool leafTint) {
  if (!m || m->vars.empty()) return;
  const assets::Variant& v = m->vars[(size_t)variant % m->vars.size()];
  float size = length(v.box.hi - v.box.lo) * .5f * length(M.col(0));
  float dist = length(M.pos() - cam.pos);
  for (const assets::Part& p : v.parts) {
    if (!p.lod[0] || !p.lod[0]->count) continue;
    float rel = dist / std::max(size * lodScale, .05f);
    int l = rel < 14 ? 0 : rel < 45 ? 1 : 2;
    while (l > 0 && (!p.lod[l] || !p.lod[l]->count)) l--;
    rnd::Material mat = over ? *over : p.mat;
    if (!leafTint || (mat.flags & 64)) { mat.albedo.x *= tint.x; mat.albedo.y *= tint.y; mat.albedo.z *= tint.z; }
    if (snow) mat.flags |= 512;
    add(p.lod[l].get(), M, mat, shadow && !p.blend && rel < 70);
  }
}
void Frame::light(vec3 pos, vec3 color, float energy, float range, bool shadow, uint64_t id) {
  rnd::Light L; L.pos = pos; L.color = color; L.energy = energy; L.range = range; L.shadow = shadow; L.id = id; L.size = .08f; lights.push_back(L);
}

Particles::Particles() { static uint64_t next = 1000; e.key = next++; e.seed = (uint32_t)e.key * 2654435761u; }
void Particles::tick(Frame& f, float dt, const mat4& M, bool emitting) {
  double t0 = time; time += dt; step++;
  double cyc = std::floor(t0 / e.lifetime);
  e.cycle = (int)cyc; e.t0 = (float)(t0 - cyc * e.lifetime); e.t1 = (float)(time - cyc * e.lifetime); e.dt = dt; e.time = (float)std::fmod(time, 3600.0); e.step = step; e.gen = 1;
  e.prevM = e.M; e.M = M; e.emitting = emitting;
  float r = 40; vec3 p = M.pos(); e.bounds.lo = p - vec3(r); e.bounds.hi = p + vec3(r);
  f.emitters.push_back(e);
}
