#include "world.h"
#include "particles.h"
#include "fluid.h"
#include "humanoid.h"
#include "auto_char.h"
#include "vegetation.h"
#include "terrain.h"
#include "../core/util.h"
#include "../gfx/res.h"
#include "../render/model.h"
#include "../core/bvh.h"
#include "../core/jobs.h"
#include <map>
#include <cstdio>
#include <mutex>
#include <thread>
#include <atomic>
#include <algorithm>
#include <stb_image.h>

namespace world {
struct TexEntry { int w = 0, h = 0; uint32_t idx = 0; int64_t mt = 0; bool srgb = false; };
static std::map<std::string, TexEntry> s_tex;
static std::map<std::string, std::pair<std::shared_ptr<Model>, int64_t>> s_models;
static double s_lastCheck = 0, s_now = 0;
static uint64_t s_gen = 1;   // растёт, когда что-то выгружено (текстуры, модели, сетки): кэши объектов тогда пересобираются
static Node* s_root = nullptr;   // корень сцены, которую сейчас собирают (трава и деревья ищут под собой ландшафт)

// ---- горячая перезагрузка текстур и моделей ----
// Изменился файл на диске — запись кэша выбрасывается и загрузится заново. Проверка — в фоновом потоке раз в секунду:
// в основном потоке сотни запросов к диску (на Windows — десятки микросекунд каждый) давали бы «иглу» во времени кадра каждую секунду.
// Состояние — в куче и не освобождается: фоновый поток живёт до конца программы
namespace {
struct Watch { std::string key, path; int64_t mt; bool model; };
struct WatchState { std::mutex m; std::vector<Watch> list; std::vector<std::pair<std::string, bool>> changed; };
WatchState* watchState() {
  static WatchState* ws = [] {
    auto* p = new WatchState();
    std::thread([p] {
      for (;;) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        std::vector<Watch> snap; { std::lock_guard<std::mutex> g(p->m); snap = p->list; }
        std::vector<std::pair<std::string, bool>> ch;
        for (auto& w : snap) if (fs::mtime(w.path) != w.mt) ch.push_back({w.key, w.model});
        if (ch.empty()) continue;
        std::lock_guard<std::mutex> g(p->m);
        for (auto& c : ch) { p->changed.push_back(c);
          p->list.erase(std::remove_if(p->list.begin(), p->list.end(), [&](const Watch& w) { return w.key == c.first && w.model == c.second; }), p->list.end()); }
      }
    }).detach();
    return p;
  }();
  return ws;
}
void watchFile(const std::string& key, const std::string& path, int64_t mt, bool model) {
  WatchState* w = watchState(); std::lock_guard<std::mutex> g(w->m); w->list.push_back({key, path, mt, model});
}
}

uint32_t texture(const std::string& res, bool srgb) {
  if (res.empty()) return 0;
  std::string key = res + (srgb ? "#s" : "#l");
  auto it = s_tex.find(key); if (it != s_tex.end()) return it->second.idx;
  std::string a = project::abs(res); TexEntry e; e.srgb = srgb; e.mt = fs::mtime(a); watchFile(key, a, e.mt, false);
  std::vector<uint8_t> b;
  if (fs::readBytes(a, b)) { int w, h, c; uint8_t* px = stbi_load_from_memory(b.data(), (int)b.size(), &w, &h, &c, 4);
    if (px) { e.idx = texFromRGBA(px, w, h, srgb); e.w = w; e.h = h; stbi_image_free(px); } else logw("не удалось прочитать картинку %s", res.c_str()); }
  else logw("нет файла %s", res.c_str());
  s_tex[key] = e; return e.idx;
}
void textureSize(const std::string& res, int& w, int& h) { w = h = 0; for (const char* k : {"#l", "#s"}) { auto it = s_tex.find(res + k); if (it != s_tex.end() && it->second.w) { w = it->second.w; h = it->second.h; return; } } }
static std::shared_ptr<Model> modelOf(const std::string& res) {
  auto it = s_models.find(res); if (it != s_models.end()) return it->second.first;
  std::string a = project::abs(res); auto m = loadModel(a, true);
  int64_t mt = fs::mtime(a); s_models[res] = {m, mt}; watchFile(res, a, mt, true); return m;
}
void tick() {
  terrain::tick();
  static std::string projDir = project::dir;
  if (projDir != project::dir) {   // другой проект: те же res:// — уже другие файлы
    projDir = project::dir; for (auto& t : s_tex) if (t.second.idx) gpu::freeTex(t.second.idx);
    s_tex.clear(); s_models.clear(); autochar::clear(); s_gen++; WatchState* w = watchState(); std::lock_guard<std::mutex> g(w->m); w->list.clear(); w->changed.clear();
  }
  double t = nowSec(); if (t - s_lastCheck < 1.0) return; s_lastCheck = t;
  std::vector<std::pair<std::string, bool>> ch; { WatchState* w = watchState(); std::lock_guard<std::mutex> g(w->m); ch.swap(w->changed); }
  for (auto& c : ch) {
    if (c.second) s_models.erase(c.first);
    else { auto it = s_tex.find(c.first); if (it != s_tex.end()) { if (it->second.idx) gpu::freeTex(it->second.idx); s_tex.erase(it); } }
    s_gen++;
  }
  if (meshes::collect() > 0) s_gen++;
}

static vec3 lin3(vec4 c) { return {c.x, c.y, c.z}; }
// lod: 0 — как задано, 1 — вдвое меньше сегментов, 2 — вчетверо (для дальних объектов); nullptr — у сетки нет такого уровня
static GpuMesh* meshLod(const Node* n, int lod);
// кластерная сетка: срезы иерархии — вместо упрощённых вариантов (тени, запасной путь)
static void cluDraw(rnd::Draw& d, const clu::Mesh* cm) {
  if (!cm) return; d.clu = cm; d.nLod = 0;
  for (size_t k = 1; k < cm->cuts.size() && d.nLod < 3; k++) d.lod[d.nLod++] = {d.buf, d.vOff, d.iOff + (VkDeviceSize)cm->cuts[k].first * 4, cm->cuts[k].count};
}
GpuMesh* meshOf(const Node* n) { return meshLod(n, 0); }
static GpuMesh* meshLod(const Node* n, int lod) {
  if (!n->is("MeshInstance3D") && !n->is("CollisionShape3D")) return nullptr;
  char k[256];
  if (n->is("CollisionShape3D")) {
    int s = n->i("shape"); if (s == 4) return nullptr; vec3 sz = n->v3("size"); float r = n->f("radius"), h = n->f("height");
    if (lod) return nullptr;
    snprintf(k, sizeof k, "shape%d|%g,%g,%g|%g|%g", s, sz.x, sz.y, sz.z, r, h);
    return meshes::get(k, [&]() { return s == 0 ? meshes::box(sz) : s == 1 ? meshes::sphere(r, r * 2, 24, 12) : s == 2 ? meshes::capsule(r, h, 24, 6) : meshes::cylinder(r, r, h, 24, 1); });
  }
  int m = n->i("mesh"); vec3 sz = n->v3("size"); vec4 ps = n->get("plane_size").v; float r = n->f("radius"), h = n->f("height");
  int rs = n->i("radial_segments"), rg = n->i("rings"), sd = n->i("subdivide");
  if (lod) {
    if (m != 2 && m != 3 && m != 4 && m != 7) return nullptr;
    int rs2 = std::max(rs >> lod, 8), rg2 = std::max(rg >> lod, m == 4 ? 1 : 4);
    int rs1 = std::max(rs >> (lod - 1), 8), rg1 = std::max(rg >> (lod - 1), m == 4 ? 1 : 4);
    if (lod > 1 ? (rs2 == rs1 && rg2 == rg1) : (rs2 >= rs && rg2 >= rg)) return nullptr;   // упрощать уже некуда
    rs = rs2; rg = rg2;
  }
  switch (m) {
    case 1: snprintf(k, sizeof k, "box|%g,%g,%g|%d", sz.x, sz.y, sz.z, sd); return meshes::get(k, [&]() { return meshes::box(sz, sd, sd, sd); }, lod == 0);
    case 2: snprintf(k, sizeof k, "sph|%g|%g|%d|%d", r, h, rs, rg); return meshes::get(k, [&]() { return meshes::sphere(r, h, rs, rg); }, lod == 0);
    case 3: snprintf(k, sizeof k, "cap|%g|%g|%d|%d", r, h, rs, rg); return meshes::get(k, [&]() { return meshes::capsule(r, std::max(h, r * 2), rs, std::max(rg / 4, 2)); }, lod == 0);
    case 4: { float tr = n->f("top_radius"), br = n->f("bottom_radius"); snprintf(k, sizeof k, "cyl|%g|%g|%g|%d|%d", tr, br, h, rs, rg);
      return meshes::get(k, [&]() { return meshes::cylinder(tr, br, h, rs, std::max(rg / 8, 1)); }, lod == 0); }
    case 5: snprintf(k, sizeof k, "pln|%g,%g|%d", ps.x, ps.y, sd); return meshes::get(k, [&]() { return meshes::plane({ps.x, ps.y}, sd, sd); }, lod == 0);
    case 6: { float l = n->f("left_to_right"); snprintf(k, sizeof k, "prs|%g|%g,%g,%g", l, sz.x, sz.y, sz.z); return meshes::get(k, [&]() { return meshes::prism(l, sz); }, lod == 0); }
    case 7: { float a = n->f("inner_radius"), b = n->f("outer_radius"); snprintf(k, sizeof k, "tor|%g|%g|%d|%d", a, b, rs, rg); return meshes::get(k, [&]() { return meshes::torus(a, b, rs, std::max(rg, 3)); }, lod == 0); }
    case 8: snprintf(k, sizeof k, "quad|%g,%g", ps.x, ps.y); return meshes::get(k, [&]() { return meshes::quad({ps.x, ps.y}); }, lod == 0);
    case 11: { int st = n->i("steps"); snprintf(k, sizeof k, "str|%g,%g,%g|%d", sz.x, sz.y, sz.z, st); return meshes::get(k, [&]() { return meshes::stairs(sz, st); }, lod == 0); }
    case 12: { float a = n->f("inner_radius"), b = n->f("outer_radius"); snprintf(k, sizeof k, "tub|%g|%g|%g|%d", a, b, h, rs); return meshes::get(k, [&]() { return meshes::tube(a, b, h, rs); }, lod == 0); }
    case 13: { float th = n->f("thickness"); snprintf(k, sizeof k, "arc|%g,%g,%g|%g|%d", sz.x, sz.y, sz.z, th, rs); return meshes::get(k, [&]() { return meshes::arch(sz, th, rs); }, lod == 0); }
    case 14: snprintf(k, sizeof k, "hem|%g|%d|%d", r, rs, rg); return meshes::get(k, [&]() { return meshes::sphere(r, r * 2, rs, std::max(rg / 2, 2), true); }, lod == 0);
    case 10: { int dt = n->i("rock_detail"), rs0 = n->i("rock_seed"); float rr = n->f("rock_roughness");   // скала: всегда кластерами
      snprintf(k, sizeof k, "rock|%g,%g,%g|%d|%d|%g", sz.x, sz.y, sz.z, dt, rs0, rr); return meshes::get(k, [&]() { return meshes::rock(sz, dt, rs0, rr); }, true); }
  }
  return nullptr;
}
void triangles(const Node* n, std::vector<vec3>& out) {
  if (n->type != "MeshInstance3D") return;
  if (n->i("mesh") == 9) { if (auto m = modelOf(n->s("mesh_file"))) for (size_t ni = 0; ni < m->nodes.size(); ni++) { if (m->nodes[ni].mesh < 0) continue;
      for (int pi : m->meshPrims[m->nodes[ni].mesh]) { const Prim& P = m->prims[pi]; for (uint32_t i : P.cpuIdx) if (i < P.cpuPos.size()) out.push_back(xformPoint(m->restGlobal[ni], P.cpuPos[i])); } }
    return; }
  if (GpuMesh* g = meshOf(n)) for (uint32_t i : g->idx) out.push_back(g->pos[i]);
}
// ---- растительность: раскладка плиток травы и деревьев леса (одна и та же для рисования, выбора мышью и рамки) ----
static uint32_t hash3(uint32_t a, uint32_t b, uint32_t c) { uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x165667B1u) * 0xC2B2AE3Du; h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; return h ^ (h >> 15); }
static void grassLayout(const Node* n, std::vector<mat4>& inst, std::vector<uint16_t>& var) {
  inst.clear(); var.clear(); vec4 sz = n->get("size").v; bool circle = n->i("shape") == 1; const float T = veg::TILE;
  int nx = std::max(1, (int)std::ceil(std::max(sz.x, .1f) / T - 1e-3f)), nz = std::max(1, (int)std::ceil(std::max(sz.y, .1f) / T - 1e-3f));
  if ((int64_t)nx * nz > 250000) { float k = std::sqrt(250000.f / ((float)nx * nz)); nx = std::max(1, (int)(nx * k)); nz = std::max(1, (int)(nz * k)); }   // не больше 250 тыс. плиток (1000×1000 м)
  float ox = -nx * T * .5f + T * .5f, oz = -nz * T * .5f + T * .5f; uint32_t seed = (uint32_t)n->i("seed");
  for (int z = 0; z < nz; z++) for (int x = 0; x < nx; x++) {
    float cx = ox + x * T, cz = oz + z * T;
    if (circle) { float ex = cx / (nx * T * .5f), ez = cz / (nz * T * .5f); if (ex * ex + ez * ez > 1) continue; }
    uint32_t h = hash3((uint32_t)x, (uint32_t)z, seed);   // поворот на 90°·k и вариант плитки — повтор не бросается в глаза
    inst.push_back(translate({cx, 0, cz}) * rotY((float)(h & 3) * PI * .5f)); var.push_back((uint16_t)((h >> 2) & 3));
  }
}
static void forestLayout(const Node* n, std::vector<mat4>& inst, std::vector<uint16_t>& var) {
  inst.clear(); var.clear(); int cnt = std::min(std::max(n->i("count"), 1), 5000);
  if (cnt == 1) { inst.push_back(mat4()); var.push_back(0); return; }
  float R = std::max(n->f("area_radius"), .5f), sr = std::min(std::max(n->f("size_random"), 0.f), .9f); uint32_t seed = (uint32_t)n->i("seed") * 2654435761u + 99u;
  int nv = std::min(cnt, 4);
  // сетка со сдвигами: деревья равномерно, но без рядов; лишние отбрасываются случайно
  float c = R * std::sqrt(PI / cnt) * .97f; int g = (int)std::ceil(R / c);
  struct Pt { float x, z; uint32_t h; }; std::vector<Pt> pts;
  for (int z = -g; z <= g; z++) for (int x = -g; x <= g; x++) { uint32_t h = hash3((uint32_t)(x + 50000), (uint32_t)(z + 50000), seed);
    float jx = ((h & 1023) / 1023.f - .5f) * .8f, jz = (((h >> 10) & 1023) / 1023.f - .5f) * .8f; float px = (x + jx) * c, pz = (z + jz) * c;
    if (px * px + pz * pz <= R * R) pts.push_back({px, pz, hash3(h, 7u, seed)}); }
  std::sort(pts.begin(), pts.end(), [](const Pt& a, const Pt& b) { return a.h < b.h; });
  for (int i = 0; (int)pts.size() < cnt; i++) { uint32_t h = hash3((uint32_t)i, 31u, seed); float a = (h & 65535) / 65535.f * TAU, r = R * std::sqrt(((h >> 16) & 65535) / 65535.f); pts.push_back({std::cos(a) * r, std::sin(a) * r, h}); }
  for (int i = 0; i < cnt; i++) { uint32_t h = hash3(pts[i].h, 13u, seed); float yaw = (h & 4095) / 4095.f * TAU, sc = 1 + sr * (((h >> 12) & 4095) / 2047.5f - 1);
    inst.push_back(translate({pts[i].x, 0, pts[i].z}) * rotY(yaw) * scale({sc, sc, sc})); var.push_back((uint16_t)((h >> 24) % nv)); }
}
// повтор и разброс: места копий детей (в координатах узла)
void copyLayout(const Node* n, const Node* root, std::vector<mat4>& out) {
  out.clear();
  if (n->type == "Array3D") {
    int cx = clampi(n->i("count_x"), 1, 10000), cy = clampi(n->i("count_y"), 1, 10000), cz = clampi(n->i("count_z"), 1, 10000);
    while ((int64_t)cx * cy * cz > 100000) { if (cx >= cy && cx >= cz) cx = std::max(1, cx / 2); else if (cy >= cz) cy = std::max(1, cy / 2); else cz = std::max(1, cz / 2); }   // не больше 100 тыс. копий
    vec3 sp = n->v3("spacing"); vec3 o = n->b("centered") ? vec3((cx - 1) * sp.x, (cy - 1) * sp.y, (cz - 1) * sp.z) * -.5f : vec3(0, 0, 0);
    for (int z = 0; z < cz; z++) for (int y = 0; y < cy; y++) for (int x = 0; x < cx; x++) out.push_back(translate(o + vec3(x * sp.x, y * sp.y, z * sp.z)));
    return;
  }
  if (n->type != "Scatter3D") return;
  int cnt = clampi(n->i("count"), 1, 100000), shape = n->i("shape"); vec3 sz = n->v3("size"); uint32_t seed = (uint32_t)n->i("seed") * 2654435761u + 17u;
  float s0 = std::max(n->f("scale_min"), .001f), s1 = std::max(n->f("scale_max"), s0); bool rot = n->b("random_rotation");
  bool snap = root && n->b("snap_to_ground") && terrain::anyIn(root); mat4 G = snap ? n->global() : mat4(); float upy = std::fabs(G.col(1).y) > 1e-4f ? G.col(1).y : 1e-4f;
  for (int i = 0; i < cnt; i++) {
    auto r = [&](uint32_t k) { return (hash3((uint32_t)i, k, seed) & 0xffffff) / 16777215.f; };
    vec3 p;
    if (shape == 1) p = {(r(1) - .5f) * sz.x, 0, (r(2) - .5f) * sz.z};
    else if (shape == 2) { float u = r(1) * 2 - 1, a = r(2) * TAU, rr = std::cbrt(r(3)) * sz.x * .5f, q = std::sqrt(std::max(0.f, 1 - u * u)); p = vec3(q * std::cos(a), u, q * std::sin(a)) * rr; }
    else { float a = r(1) * TAU, rr = std::sqrt(r(2)) * sz.x * .5f; p = {std::cos(a) * rr, 0, std::sin(a) * rr}; }
    if (snap) { vec3 wp = xformPoint(G, p); float h; if (terrain::groundAt(root, wp, h)) p.y += (h - wp.y) / upy; }
    float sc = s0 + (s1 - s0) * r(4);
    out.push_back(translate(p) * rotY(rot ? r(5) * TAU : 0.f) * scale({sc, sc, sc}));
  }
}
void pathPoints(const Node* path, std::vector<vec3>& out) {
  out.clear(); std::vector<vec3> k;
  for (auto& c : path->children) if (!c->freed && c->type == "Marker3D") k.push_back(c->v3("position"));
  if (k.size() < 2) { out = k; return; }
  bool closed = path->b("closed"), smooth = path->b("smooth"); size_t n = k.size();
  if (!smooth) { out = k; if (closed) out.push_back(k[0]); return; }
  auto P = [&](long i) { if (closed) { long m = (long)n; return k[(size_t)(((i % m) + m) % m)]; } return k[(size_t)std::min(std::max(i, 0L), (long)n - 1)]; };
  size_t segs = closed ? n : n - 1; const int SUB = 12;
  for (size_t s = 0; s < segs; s++) {   // Катмулл — Ром: кривая проходит через все метки
    vec3 p0 = P((long)s - 1), p1 = P((long)s), p2 = P((long)s + 1), p3 = P((long)s + 2);
    for (int j = 0; j < SUB; j++) { float t = (float)j / SUB, t2 = t * t, t3 = t2 * t;
      out.push_back((p1 * 2.f + (p2 - p0) * t + (p0 * 2.f - p1 * 5.f + p2 * 4.f - p3) * t2 + (p1 * 3.f - p0 - p2 * 3.f + p3) * t3) * .5f); }
  }
  out.push_back(closed ? k[0] : k[n - 1]);
}
static vec3 lin3c(vec4 c) { auto f = [](float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); }; return {f(c.x), f(c.y), f(c.z)}; }
static veg::TreeParams treeParams(const Node* n, int variant) {
  veg::TreeParams p; p.type = std::min(std::max(n->i("tree_type"), 0), 2); p.seed = n->i("seed") * 4 + variant + 1;
  p.height = std::max(n->f("height"), .5f); p.trunk = std::max(n->f("trunk_radius"), .01f); p.crown = n->f("crown_size"); p.leafDensity = n->f("leaf_density"); p.leafSize = n->f("leaf_size");
  bool autumn = n->i("season") == 1 && p.type != veg::CONIFER;
  if (p.type == veg::CONIFER) { p.bark = {.3f, .19f, .13f}; p.leaf = {.035f, .1f, .045f}; p.leaf2 = {.06f, .15f, .06f}; }
  else if (p.type == veg::BIRCH) { p.bark = {.92f, .9f, .86f}; p.leaf = autumn ? vec3(.62f, .42f, .03f) : vec3(.2f, .4f, .06f); p.leaf2 = autumn ? vec3(.8f, .62f, .1f) : vec3(.34f, .5f, .09f); }
  else { p.bark = {.3f, .25f, .2f}; p.leaf = autumn ? vec3(.5f, .12f, .02f) : vec3(.12f, .27f, .04f); p.leaf2 = autumn ? vec3(.75f, .42f, .03f) : vec3(.24f, .36f, .06f); }
  vec3 lt = lin3c(n->c("leaf_tint")), bt = lin3c(n->c("bark_tint")); p.leaf = p.leaf * lt; p.leaf2 = p.leaf2 * lt; p.bark = p.bark * bt;
  return p;
}

static AABB xformBox(const AABB& b, const mat4& M);
static const AABB* spriteBox(const Node* n);
static const AABB* vegSnapBox(const Node* n);   // ниже (после RC): коробка травы и деревьев, посаженных на ландшафт, или nullptr
AABB localBox(const Node* n) {
  AABB b;
  if (n->type == "Terrain3D") return terrain::localBox(n);
  if (n->type == "Grass3D" || n->type == "Tree3D") if (const AABB* sb = vegSnapBox(n)) return *sb;   // посажены на ландшафт
  if (n->type == "AutoCharacter3D") {   // по тому, что нарисовано в прошлом кадре; до первого кадра — рост человека
    if (const AABB* wb = autochar::bounds(n)) return xformBox(*wb, inverse(n->global()));
    b.add({-.5f, 0, -.3f}); b.add({.5f, 1.75f, .3f}); return b; }
  if (n->type == "Humanoid3D") { float s = std::max(n->f("height"), .1f) / 1.8f; b.add(vec3(-.45f, 0, -.3f) * s); b.add(vec3(.45f, 1.85f, .3f) * s); return b; }
  if (n->type == "Grass3D") { vec4 sz = n->get("size").v; float h = n->f("blade_height") * 1.4f; b.add({-sz.x * .5f, 0, -sz.y * .5f}); b.add({sz.x * .5f, h, sz.y * .5f}); return b; }
  if (n->type == "Tree3D") { bool forest = n->i("count") > 1; float sm = 1 + (forest ? n->f("size_random") : 0.f), H = n->f("height") * sm, cr = n->f("height") * .45f * n->f("crown_size") * sm, R = forest ? n->f("area_radius") : 0.f;
    b.add({-(R + cr), 0, -(R + cr)}); b.add({R + cr, H, R + cr}); return b; }
  if (n->type == "Label3D") { float h = std::max(n->f("font_size"), .01f), w = h * .6f * std::max<size_t>(n->s("text").size() / 2, 1); b.add({-w * .5f, -h * .5f, -.01f}); b.add({w * .5f, h * .5f, .01f}); return b; }
  if (n->type == "Sprite3D") { if (const AABB* sb = spriteBox(n)) return *sb; float w = n->f("pixel_size") * .5f; b.add({-w, -w, 0}); b.add({w, w, 0}); return b; }
  if (n->type == "VisibleOnScreenNotifier3D") { vec3 h = n->v3("size") * .5f; b.add(-h); b.add(h); return b; }
  if ((n->type == "Array3D" || n->type == "Scatter3D") && !n->b("expanded")) {   // все копии детей
    std::vector<mat4> inst; copyLayout(n, s_root, inst);
    for (auto& ch : n->children) { if (!ch->spatial()) continue; AABB cb; ch->walk([&](Node* q) { if (q->type == "CollisionShape3D") return; AABB w = xformBox(localBox(q), q == ch.get() ? q->local() : inverse(n->global()) * q->global()); if (w.valid()) { cb.add(w.lo); cb.add(w.hi); } });
      if (!cb.valid()) continue; for (auto& M : inst) { AABB w = xformBox(cb, M); b.add(w.lo); b.add(w.hi); } }
    return b; }
  if (GpuMesh* g = meshOf(n)) return g->box;
  if (n->is("MeshInstance3D") && n->i("mesh") == 9) { if (auto m = modelOf(n->s("mesh_file"))) return m->box; }
  return b;
}
static AABB xformBox(const AABB& b, const mat4& M) {
  AABB r; if (!b.valid()) return r;
  for (int i = 0; i < 8; i++) r.add(xformPoint(M, {i & 1 ? b.hi.x : b.lo.x, i & 2 ? b.hi.y : b.lo.y, i & 4 ? b.hi.z : b.lo.z}));
  return r;
}
AABB worldBox(const Node* n) { return xformBox(localBox(n), n->global()); }

static rnd::Material matOf(const Node* n);
// кэш рендера объекта: материал, сетка (с упрощёнными вариантами), параметры света и окружения, локальная матрица.
// Пересобирается, только когда меняются свойства (Node::ver) или матрица (Node::tver) — раньше всё читалось заново каждый кадр.
struct RC {
  uint32_t ver = 0, tver = 0; uint64_t gen = 0, drawId = 0; bool still = false;
  struct { const void* f = nullptr; uint64_t tick = 0, gen = 0; size_t slot = 0, count = 0; mat4 G; } skip;   // ветка целиком стояла в прошлом кадре: её рисунки — с места slot, count штук
  // drawId — номер рисунка сетки: новый, когда узел сдвинулся или изменился
  enum Kind { OTHER, MESH, MODEL, PARTICLES, GPARTICLES, FLUID, SUN, LAMP, ENV, CAMERA, HUMANOID, GRASS, TREE, TERRAIN, SPRITE, COPIES, AUTOCHAR } kind = OTHER;
  int billboard = 0; bool expanded = false;
  // растительность: сетки (трава — 4 варианта плитки; деревья — вариант × уровень × [древесина, листва]) и места экземпляров в координатах узла
  std::vector<GpuMesh*> vm; std::vector<mat4> vInst; std::vector<uint16_t> vVar; rnd::Material mat2; float thinFar = 0, vegH = 0;
  // на ландшафте: исходная раскладка (y = 0) и подпись земли, под которую посажены vInst; snapBox — границы посаженного
  std::vector<mat4> vBase; std::vector<uint16_t> vVarBase; uint64_t gSig = 0; AABB snapBox;
  // анимация (переживает пересборку кэша: свойства анимированного персонажа меняются каждый кадр)
  struct Anim { double last = -1; float t = 0, phase = 0, yaw = 0; vec3 lastPos, vel; bool init = false; int clip = -1;
    std::vector<mat4> prevBones, globals, prevGlobals; mat4 prevM; } anim;
  std::string animName; bool animPlay = true, animLoop = true, faceMotion = true; float animSpeed = 1, height = 1.8f; int animMode = 0;
  bool spatial = false, visible = true; mat4 local;
  GpuMesh* mesh = nullptr; GpuMesh* lods[2] = {}; int nLod = 0; rnd::Material mat; bool castShadow = true, closed = false;
  std::shared_ptr<Model> model; bool own = false, solid = false;
  rnd::Light light; rnd::Sun sun; rnd::Env env; bool current = false;
};
static const AABB* vegSnapBox(const Node* n) { if (!n->rcache) return nullptr; const RC* rc = (const RC*)n->rcache.get(); return rc->snapBox.valid() ? &rc->snapBox : nullptr; }
static const AABB* spriteBox(const Node* n) { if (!n->rcache) return nullptr; const RC* rc = (const RC*)n->rcache.get(); return rc->kind == RC::SPRITE && rc->mesh ? &rc->mesh->box : nullptr; }
static RC& rcOf(Node* n) {
  RC* rc = (RC*)n->rcache.get();
  if (!rc) { auto sp = std::make_shared<RC>(); rc = sp.get(); n->rcache = sp; }
  if (rc->ver != n->ver || rc->gen != s_gen) {
    RC& r = *rc; RC::Anim keep = std::move(r.anim); r = RC(); r.anim = std::move(keep); r.ver = n->ver; r.gen = s_gen; r.tver = n->tver - 1;
    r.spatial = n->spatial(); r.visible = !(r.spatial || n->is("Control")) || n->b("visible");
    const std::string& t = n->type;
    if (t == "MeshInstance3D") {
      r.castShadow = n->b("cast_shadow"); r.mat = matOf(n);
      int m = n->i("mesh");
      if (m == 9) { r.kind = RC::MODEL; r.model = modelOf(n->s("mesh_file"));
        r.animName = n->s("animation"); r.animPlay = n->b("animation_autoplay"); r.animLoop = n->b("animation_loop"); r.animSpeed = n->f("animation_speed");
        vec4 ac = n->c("albedo_color"); r.own = !n->s("albedo_texture").empty() || ac.x != 1 || ac.y != 1 || ac.z != 1;
        // без прозрачности: по флажку, а со своей текстурой — всегда (пока прозрачность не включена явно)
        r.solid = n->b("solid") || (!n->s("albedo_texture").empty() && n->i("transparency") == 0); }
      else { r.kind = RC::MESH; r.mesh = meshLod(n, 0); r.closed = m != 5 && m != 8;
        if (r.mesh && !r.mesh->clu) for (int l = 1; l <= 2; l++) { GpuMesh* g = meshLod(n, l); if (!g) break; r.lods[r.nLod++] = g; } }   // у кластерных — срезы иерархии
    } else if (t == "AutoCharacter3D") { r.kind = RC::AUTOCHAR; r.mat.tAlb = texture(n->s("albedo_texture"), true);
    } else if (t == "Humanoid3D") {
      r.kind = RC::HUMANOID; r.castShadow = n->b("cast_shadow"); r.animMode = n->i("animation"); r.animSpeed = n->f("animation_speed"); r.faceMotion = n->b("face_motion");
      r.height = std::max(n->f("height"), .1f);
      humanoid::Style st; auto L = [](vec4 c) { auto f = [](float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); }; return vec3(f(c.x), f(c.y), f(c.z)); };
      st.shirt = L(n->c("shirt_color")); st.pants = L(n->c("pants_color")); st.skin = L(n->c("skin_color")); st.shoes = L(n->c("shoes_color")); st.hair = L(n->c("hair_color"));
      char k[240]; snprintf(k, sizeof k, "human|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f", st.shirt.x, st.shirt.y, st.shirt.z, st.pants.x, st.pants.y, st.pants.z,
        st.skin.x, st.skin.y, st.skin.z, st.shoes.x, st.shoes.y, st.shoes.z, st.hair.x, st.hair.y, st.hair.z);
      r.mesh = meshes::get(k, [&]() { return humanoid::mesh(st); });
      r.mat = rnd::Material(); r.mat.flags = 8; r.mat.rough = .62f;   // цвет — из вершин (одежда, кожа)
    } else if (t == "Grass3D") {
      r.kind = RC::GRASS; r.castShadow = n->b("cast_shadow");
      veg::GrassParams gp; gp.density = std::min(std::max(n->f("density"), 1.f), 400.f); gp.height = std::max(n->f("blade_height"), .02f); gp.heightRand = n->f("height_random");
      gp.width = n->f("blade_width"); gp.base = lin3c(n->c("color_base")); gp.tip = lin3c(n->c("color_tip")); gp.dry = lin3c(n->c("dry_color")); gp.dryAmount = n->f("dry_amount");
      gp.colorRand = n->f("color_random"); gp.flowers = n->f("flowers"); gp.flower = lin3c(n->c("flower_color")); gp.seed = n->i("seed");
      char k[320]; snprintf(k, sizeof k, "grass|%.2f|%.3f|%.2f|%.4f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.2f|%.2f|%.3f|%.3f,%.3f,%.3f|%d", gp.density, gp.height, gp.heightRand, gp.width,
        gp.base.x, gp.base.y, gp.base.z, gp.tip.x, gp.tip.y, gp.tip.z, gp.dry.x, gp.dry.y, gp.dry.z, gp.dryAmount, gp.colorRand, gp.flowers, gp.flower.x, gp.flower.y, gp.flower.z, gp.seed);
      for (int v = 0; v < 4; v++) r.vm.push_back(meshes::get(std::string(k) + "|" + std::to_string(v), [&]() { return veg::grassTile(gp, v); }));
      r.mat = rnd::Material(); r.mat.flags = 8 | 32 | 64; r.mat.rough = .78f; r.mat.doubleSided = true; r.mat.wind = .45f * gp.height * std::max(n->f("wind_strength"), 0.f);
      r.thinFar = std::max(n->f("lod_distance"), 1.f); r.vegH = gp.height; grassLayout(n, r.vInst, r.vVar); r.vBase = r.vInst; r.vVarBase = r.vVar;
    } else if (t == "Tree3D") {
      r.kind = RC::TREE; r.castShadow = n->b("cast_shadow"); int nv = std::min(std::max(n->i("count"), 1), 4);
      for (int v = 0; v < nv; v++) { veg::TreeParams tp = treeParams(n, v);
        for (int lod = 0; lod < 3; lod++) {
          char k[320]; snprintf(k, sizeof k, "tree|%d|%d|%.3f|%.3f|%.3f|%.3f|%.3f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%.3f,%.3f,%.3f|%d", tp.type, tp.seed, tp.height, tp.trunk, tp.crown, tp.leafDensity, tp.leafSize,
            tp.bark.x, tp.bark.y, tp.bark.z, tp.leaf.x, tp.leaf.y, tp.leaf.z, tp.leaf2.x, tp.leaf2.y, tp.leaf2.z, lod);
          MeshData w, l; bool made = false; auto make = [&]() { if (!made) { veg::tree(tp, lod, w, l); made = true; } };
          r.vm.push_back(meshes::get(std::string(k) + "|w", [&]() { make(); return w; }));
          r.vm.push_back(meshes::get(std::string(k) + "|l", [&]() { make(); return l; }));
        } }
      int type = std::min(std::max(n->i("tree_type"), 0), 2); float H = std::max(n->f("height"), .5f), ws = std::max(n->f("wind_strength"), 0.f);
      r.mat = rnd::Material(); r.mat.tAlb = veg::barkTexture(type); r.mat.tNrm = veg::barkNormal(type); r.mat.normalScale = 1; r.mat.flags = 8 | 32; r.mat.rough = .92f; r.mat.wind = .045f * H * ws;
      r.mat2 = rnd::Material(); r.mat2.tAlb = veg::leafTexture(type); r.mat2.flags = 1 | 8 | 32 | 64; r.mat2.alphaCut = .5f; r.mat2.rough = .68f; r.mat2.doubleSided = true; r.mat2.wind = r.mat.wind;
      r.vegH = H; forestLayout(n, r.vInst, r.vVar); r.vBase = r.vInst; r.vVarBase = r.vVar;
    } else if (t == "Terrain3D") { r.kind = RC::TERRAIN; r.castShadow = n->b("cast_shadow"); r.mat = terrain::material(n); }
    else if (t == "Sprite3D") {
      r.kind = RC::SPRITE; r.castShadow = n->b("cast_shadow"); r.billboard = n->i("billboard"); std::string tp = n->s("texture");
      auto srgb2lin = [](float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); };
      rnd::Material& m = r.mat; vec4 mc = n->c("modulate"); m.albedo = {srgb2lin(mc.x), srgb2lin(mc.y), srgb2lin(mc.z), mc.w};
      m.tAlb = texture(tp, true); m.rough = .9f; m.flags = 1 | (n->b("shaded") ? 0 : 2); m.alphaCut = n->f("alpha_cut"); m.doubleSided = n->b("double_sided");
      if (n->b("flip_h")) m.uv = {-1, 1, 1, 0};
      int tw = 0, th = 0; textureSize(tp, tw, th); float w = std::max(n->f("pixel_size"), .001f), hh = tw > 0 && th > 0 ? w * th / tw : w;
      char k[96]; snprintf(k, sizeof k, "quad|%g,%g", w, hh); r.mesh = meshes::get(k, [&]() { return meshes::quad({w, hh}); });
    }
    else if (t == "Array3D" || t == "Scatter3D") { r.kind = RC::COPIES; r.expanded = n->b("expanded"); if (!r.expanded) copyLayout(n, nullptr, r.vBase); r.vInst = r.vBase; }
    else if (t == "CPUParticles3D") r.kind = RC::PARTICLES;
    else if (t == "GPUParticles3D") r.kind = RC::GPARTICLES;
    else if (t == "Fluid3D") r.kind = RC::FLUID;
    else if (t == "DirectionalLight3D") { r.kind = RC::SUN; rnd::Sun& s = r.sun; s.on = true; s.color = lin3(n->c("light_color")); s.energy = n->f("light_energy");
      s.shadows = n->b("shadow_enabled"); s.angular = n->f("light_angular_distance"); s.maxDist = n->f("directional_shadow_max_distance"); s.bias = n->f("shadow_bias"); s.pcss = n->b("shadow_soft"); s.vsm = n->b("shadow_virtual"); }
    else if (t == "OmniLight3D" || t == "SpotLight3D" || t == "RectLight3D") { r.kind = RC::LAMP; rnd::Light& L = r.light; bool spot = t == "SpotLight3D", rect = t == "RectLight3D";
      L.type = rect ? 2 : spot ? 1 : 0; L.color = lin3(n->c("light_color")); L.energy = n->f("light_energy");
      L.range = n->f(rect ? "area_range" : spot ? "spot_range" : "omni_range"); L.atten = rect ? 1.f : n->f(spot ? "spot_attenuation" : "omni_attenuation");
      L.godotFalloff = !rect && n->i("light_falloff") == 1; L.size = rect ? 0.f : n->f("light_size");
      L.width = rect ? n->f("area_width") : 0.f; L.height = rect ? n->f("area_height") : 0.f; L.twoSided = rect && n->b("area_two_sided");
      L.angle = n->f("spot_angle"); L.angleAtt = n->f("spot_angle_attenuation"); L.shadow = n->b("shadow_enabled"); L.shadowBias = n->f("shadow_bias"); L.id = n->id; }
    else if (t == "WorldEnvironment") { r.kind = RC::ENV; r.env = envFrom(n); }
    else if (t == "Camera3D") { r.kind = RC::CAMERA; r.current = n->b("current"); }
  }
  if (rc->tver != n->tver) { rc->local = rc->spatial ? n->local() : mat4(); rc->tver = n->tver; }
  uint64_t fno = meshes::frameNo(); if (rc->mesh) { rc->mesh->lastUse = fno; for (int l = 0; l < rc->nLod; l++) rc->lods[l]->lastUse = fno; }
  for (GpuMesh* g : rc->vm) if (g) g->lastUse = fno;
  return *rc;
}
static rnd::Material matOf(const Node* n) {
  rnd::Material m; vec4 a = n->c("albedo_color"); m.albedo = {std::pow(a.x, 2.2f), std::pow(a.y, 2.2f), std::pow(a.z, 2.2f), a.w};
  auto srgb2lin = [](float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); };
  m.albedo = {srgb2lin(a.x), srgb2lin(a.y), srgb2lin(a.z), a.w};
  m.tAlb = texture(n->s("albedo_texture"), true); m.tNrm = texture(n->s("normal_texture"), false); m.tORM = texture(n->s("orm_texture"), false);
  m.rough = n->f("roughness"); m.metal = n->f("metallic"); m.normalScale = n->f("normal_scale"); m.aoK = m.tORM ? 1.f : 0.f;
  vec4 e = n->c("emission"); m.emission = vec3(srgb2lin(e.x), srgb2lin(e.y), srgb2lin(e.z)) * n->f("emission_energy");
  vec3 us = n->v3("uv1_scale"), uo = n->v3("uv1_offset"); m.uv = {us.x, us.y, uo.x, uo.y};
  int tr = n->i("transparency");
  m.flags = (tr == 1 ? 1 : 0) | (tr == 2 ? 16 : 0) | (n->i("shading_mode") == 0 ? 2 : 0) | (n->b("uv1_triplanar") ? 4 : 0) | (n->b("vertex_color_use_as_albedo") ? 8 : 0);
  m.alphaCut = n->f("alpha_scissor_threshold"); m.doubleSided = n->i("cull_mode") == 1;
  if (tr == 2) { m.refract = n->f("refraction"); m.kind = n->b("water") ? 1 : 0; }
  return m;
}
rnd::Env envFrom(const Node* w) {
  rnd::Env e;
  if (!w) return e;
  int bm = w->i("background_mode");
  e.bg = bm == 2 ? (w->i("sky_type") == 1 ? 0 : 1) : 2;
  e.clear = bm == 1 ? lin3(w->c("background_color")) : vec3(.3f, .3f, .3f); e.skyEnergy = w->f("background_energy");
  e.skyTop = lin3(w->c("sky_top_color")); e.skyHor = lin3(w->c("sky_horizon_color")); e.skyCurve = w->f("sky_curve");
  e.groundBot = lin3(w->c("ground_bottom_color")); e.groundHor = lin3(w->c("ground_horizon_color"));
  e.mie = w->f("turbidity"); e.physGround = lin3(w->c("physical_ground_color"));
  int as = w->i("ambient_light_source"); e.ambSource = as == 0 ? 0 : as == 1 ? 2 : 1; e.ambColor = lin3(w->c("ambient_light_color"));
  e.ambEnergy = w->f("ambient_light_energy"); e.reflEnergy = w->f("reflected_light_energy");
  e.tonemap = w->i("tonemap_mode"); e.exposure = w->f("tonemap_exposure"); e.white = w->f("tonemap_white"); e.autoExposure = w->b("auto_exposure");
  e.ssr = w->b("ssr_enabled"); e.ssrSteps = w->i("ssr_max_steps"); e.ssrThickness = w->f("ssr_depth_tolerance"); e.ssrFade = w->f("ssr_fade");
  e.ssao = w->b("ssao_enabled"); e.ssaoRadius = w->f("ssao_radius"); e.ssaoIntensity = w->f("ssao_intensity"); e.ssaoPower = w->f("ssao_power");
  e.glow = w->b("glow_enabled"); e.glowIntensity = w->f("glow_intensity"); e.glowThreshold = w->f("glow_hdr_threshold"); e.glowMode = w->i("glow_mode");
  e.fog = w->b("fog_enabled"); e.fogColor = lin3(w->c("fog_light_color")); e.fogDensity = w->f("fog_density"); e.fogSunScatter = w->f("fog_sun_scatter");
  e.fogHeight = w->f("fog_height"); e.fogHeightDensity = w->f("fog_height_density");
  e.adjust = w->b("adjustment_enabled"); e.bright = w->f("adjustment_brightness"); e.contrast = w->f("adjustment_contrast"); e.satur = w->f("adjustment_saturation");
  e.vignette = w->f("vignette");
  e.volumetric = w->b("volumetric_fog_enabled"); e.volDensity = w->f("volumetric_fog_density"); e.volAnisotropy = w->f("volumetric_fog_anisotropy");
  e.volLength = w->f("volumetric_fog_length"); e.volIntensity = w->f("volumetric_fog_intensity");
  e.contactShadows = w->b("contact_shadows"); e.chromatic = w->f("chromatic_aberration"); e.grain = w->f("film_grain"); e.sharpen = w->f("sharpen");
  e.motionBlur = w->f("motion_blur"); e.dof = w->b("dof_enabled"); e.dofFocus = w->f("dof_focus_distance"); e.dofAperture = w->f("dof_blur_amount");
  e.ssil = w->b("ssil_enabled"); e.ssilIntensity = w->f("ssil_intensity"); e.giMethod = w->i("gi_method"); e.giDistance = w->f("gi_distance"); e.rt = w->i("ray_tracing"); e.rtDist = w->f("rt_distance"); e.windDir = w->f("wind_direction"); e.windStrength = w->f("wind_strength"); e.windSpeed = w->f("wind_speed");
  e.clouds = w->b("clouds_enabled"); e.cloudCover = w->f("clouds_coverage"); e.cloudDensity = w->f("clouds_density"); e.cloudHeight = w->f("clouds_height");
  e.cloudThick = w->f("clouds_thickness"); e.cloudWind = w->f("clouds_wind_speed"); e.cloudWindDir = w->f("clouds_wind_direction"); e.cloudShadows = w->b("clouds_shadows");
  return e;
}

static mat4 s_firstCamG;   // матрица первой камеры обхода (если ни одна не текущая)
// трава и деревья на ландшафте: каждая плитка травы (каждое дерево) — на высоте рельефа под ней, плитка ещё и наклоняется по склону.
// На крутом и там, где слой 1 («трава») не лежит, — не растут. Пересчёт — только когда рельеф правили или двигали (terrain::groundGen)
// или сдвинули само поле.
static uint64_t matSig(const mat4& M) { uint64_t h = 1469598103934665603ull; const uint8_t* b = (const uint8_t*)M.m; for (size_t i = 0; i < sizeof M.m; i++) { h ^= b[i]; h *= 1099511628211ull; } return h; }
static void snapToGround(const Node* n, RC& rc, const mat4& G, bool grass) {
  rc.vInst.clear(); rc.vVar.clear(); rc.snapBox = AABB();
  vec3 up = G.col(1), ax = G.col(0), az = G.col(2); float upy = std::fabs(up.y) > 1e-4f ? up.y : 1e-4f;
  float cr = grass ? veg::TILE * .5f : n->f("height") * .45f * n->f("crown_size"), top = grass ? rc.vegH * 1.4f : rc.vegH;
  for (size_t i = 0; i < rc.vBase.size(); i++) {
    mat4 M = rc.vBase[i]; vec3 c = M.pos(), wp = xformPoint(G, c); float h, gw = 1; vec3 nw;
    if (terrain::groundAt(s_root, wp, h, &nw, &gw)) {
      if (nw.y < (grass ? .72f : .62f) || gw < (grass ? .45f : .3f)) continue;
      M.m[13] += (h - wp.y) / upy;
      if (grass) {   // сдвиг по склону: травинки остаются вертикальными, основание плитки ложится на землю
        float gx = -nw.x / std::max(nw.y, .2f), gz = -nw.z / std::max(nw.y, .2f);
        mat4 S; S.m[1] = (gx * ax.x + gz * ax.z) / upy; S.m[9] = (gx * az.x + gz * az.z) / upy;
        mat4 R0 = M; R0.m[12] = R0.m[13] = R0.m[14] = 0; M = translate(M.pos()) * S * R0;
      }
    }
    rc.vInst.push_back(M); rc.vVar.push_back(rc.vVarBase[i]);
    float sc = grass ? 1.f : length(M.col(0)); vec3 p = M.pos();
    rc.snapBox.add(p - vec3(cr * sc, grass ? cr * 1.2f : 0.f, cr * sc)); rc.snapBox.add(p + vec3(cr * sc, top * sc + (grass ? cr * 1.2f : 0.f), cr * sc));
  }
}
static void groundFollow(const Node* n, RC& rc, const mat4& G, bool grass) {
  if (rc.vBase.empty()) return;
  uint64_t sig = terrain::anyIn(s_root) ? matSig(G) ^ ((uint64_t)terrain::groundGen() << 1) ^ 1 : 0;
  if (sig == rc.gSig) return;
  rc.gSig = sig;
  if (sig) snapToGround(n, rc, G, grass); else { rc.vInst = rc.vBase; rc.vVar = rc.vVarBase; rc.snapBox = AABB(); }
}
struct TerrainDraw { Node* n; mat4 G, prev; RC* rc; };
static uint64_t s_drawId = 0;
static int s_repl = 0;   // > 0 — рисуются копии повтора/разброса: у копий нет своего прошлого положения (векторы движения — нулевые)
struct SpriteDraw { Node* n; mat4 G; RC* rc; };
static std::vector<SpriteDraw> s_sprites;   // картинки, повёрнутые к камере: рисуются после обхода, когда известна камера
static std::vector<TerrainDraw> s_terr;   // ландшафты кадра: рисуются после обхода, когда известна камера
static void walk(Node* n, const mat4& parentG, bool parentSpatial, Frame& F) {
  if (n->freed) return;
  RC& rc = rcOf(n);
  bool sp = rc.spatial; if (!rc.visible) return;
  const bool group = !n->children.empty() && !s_repl;
  if (group && rc.skip.f == &F && rc.skip.tick == F.prevTick && n->below < F.prevTick && rc.skip.gen == s_gen && rc.skip.slot == F.meshCur && rc.skip.slot + rc.skip.count <= F.meshN && !std::memcmp(rc.skip.G.m, parentG.m, sizeof parentG.m)) {
    rc.skip.tick = F.tick; F.meshCur += rc.skip.count; return; }   // в ветке ничего не менялось — её рисунки уже на местах
  const size_t busy0 = F.busy, cur0 = F.meshCur; if (rc.kind != RC::MESH && rc.kind != RC::OTHER) F.busy++;
  const mat4* L = &rc.local;   // сглаживание физики: между шагами физики узел рисуется в промежуточном положении (дети — вместе с ним)
  if (F.interp && sp) { auto it = F.interp->find(n); if (it != F.interp->end()) L = &it->second; }
  mat4 G = sp ? (parentSpatial ? parentG * *L : *L) : parentG;
  switch (rc.kind) {
    case RC::MESH: case RC::MODEL: {
      mat4 prev = n->hasPrev && !s_repl ? n->prevGlobal : G;
      if (rc.kind == RC::MODEL) {
        if (auto md = rc.model) {
          // анимация glTF: клип по имени (пусто — первый), время идёт само; кости — на видеокарте
          auto& A = rc.anim; const std::vector<mat4>* gl = &md->restGlobal; bool animated = false;
          float dt = A.last < 0 ? 0.f : (float)std::min(std::max(s_now - A.last, 0.0), .1); A.last = s_now;
          if (!md->anims.empty() && (rc.animPlay || !rc.animName.empty())) {
            int clip = rc.animName.empty() ? 0 : md->findAnim(rc.animName);
            if (clip >= 0) {
              if (clip != A.clip) { A.clip = clip; A.t = 0; A.prevGlobals.clear(); A.prevBones.clear(); }
              const Anim& an = md->anims[clip]; A.t += dt * rc.animSpeed; float tt = A.t;
              if (an.len > 0) { if (rc.animLoop) { tt = std::fmod(tt, an.len); if (tt < 0) tt += an.len; } else tt = std::min(std::max(tt, 0.f), an.len); }
              size_t nn = md->nodes.size(); std::vector<vec3> T(nn), S(nn); std::vector<quat> R(nn);
              for (size_t i = 0; i < nn; i++) { T[i] = md->nodes[i].t; R[i] = md->nodes[i].r; S[i] = md->nodes[i].s; }
              for (const Channel& ch : an.ch) { if (ch.node < 0 || ch.node >= (int)nn || ch.t.empty()) continue; float o[4]; sampleChannel(ch, tt, o);
                if (ch.path == 0) T[ch.node] = {o[0], o[1], o[2]}; else if (ch.path == 1) R[ch.node] = qnorm({o[0], o[1], o[2], o[3]}); else if (ch.path == 2) S[ch.node] = {o[0], o[1], o[2]}; }
              md->computeGlobals(T, R, S, A.globals); gl = &A.globals; animated = true;
            }
          }
          const std::vector<mat4>& pg = animated && A.prevGlobals.size() == gl->size() ? A.prevGlobals : *gl;
          std::vector<int> skinOff(md->skins.size(), -1); std::vector<mat4> curBones;
          for (size_t ni = 0; ni < md->nodes.size(); ni++) { const auto& nd = md->nodes[ni]; if (nd.mesh < 0) continue;
            int sk = nd.skin >= 0 && nd.skin < (int)md->skins.size() ? nd.skin : -1; AABB sbox;
            if (sk >= 0 && skinOff[sk] < 0) {   // кости скина: глобальная поза сустава × обратная поза привязки
              const Skin& K = md->skins[sk]; int nb = (int)K.joints.size(); skinOff[sk] = (int)F.bones.size();
              curBones.resize(nb); for (int j = 0; j < nb; j++) curBones[j] = (*gl)[K.joints[j]] * K.ibm[j];
              F.bones.insert(F.bones.end(), curBones.begin(), curBones.end());
              size_t pOff = 0; for (int q = 0; q < sk; q++) pOff += md->skins[q].joints.size();
              if (A.prevBones.size() >= pOff + nb) F.bones.insert(F.bones.end(), A.prevBones.begin() + pOff, A.prevBones.begin() + pOff + nb); else F.bones.insert(F.bones.end(), curBones.begin(), curBones.end());
            }
            if (sk >= 0) { for (int jn : md->skins[sk].joints) sbox.add(xformPoint(G, (*gl)[jn].pos()));
              if (sbox.valid()) { vec3 e = (sbox.hi - sbox.lo) * .3f + vec3(.15f, .15f, .15f); sbox.lo = sbox.lo - e; sbox.hi = sbox.hi + e; } }
            for (int pi : md->meshPrims[nd.mesh]) { const Prim& P = md->prims[pi]; rnd::Draw d; d.buf = P.buf; d.vOff = P.vOff; d.iOff = P.iOff; d.count = (uint32_t)P.count;
              if (sk >= 0) { d.M = G; d.prevM = prev; d.nBones = (int)md->skins[sk].joints.size(); F.boneFix.push_back({(uint32_t)F.draws.size(), (uint32_t)skinOff[sk]}); }
              else { d.M = G * (*gl)[ni]; d.prevM = prev * pg[ni]; }
              if (rc.own || P.mat < 0 || P.mat >= (int)md->mats.size()) d.mat = rc.mat;
              else { const Material& mm = md->mats[P.mat]; rnd::Material r; r.albedo = mm.baseColor; r.tAlb = mm.albedo; r.tNrm = mm.normal; r.tORM = mm.mr;
                r.rough = mm.rough; r.metal = mm.metal; r.normalScale = mm.normalScale; r.aoK = 0; r.emission = mm.emissiveF; r.tEm = mm.emissive;
                r.flags = mm.blend ? 16 : mm.mask ? 1 : 0; r.kind = mm.kind == 5 ? 1 : 0; r.refract = mm.kind == 5 ? .5f : 0.f; if (mm.kind == 5) r.flags = 16; r.alphaCut = mm.alphaCut; r.doubleSided = mm.doubleSided;
                if (rc.solid && !keepsCutout(mm)) { r.flags &= ~(1 | 16); r.albedo.w = 1; }
                d.mat = r; }
              if (rc.solid) {
                d.mat.doubleSided = true;   // невидимые задние стороны тоже рисуются
                const float* m = d.M.m;    // зеркальная часть: «перед» и «зад» треугольника меняются местами
                if (m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) + m[8] * (m[1] * m[6] - m[2] * m[5]) < 0) d.mat.flags |= 512;
                if (rc.own && !P.hasUV && d.mat.tAlb) {   // своя текстура на модель без развёртки — проекцией с трёх сторон
                  vec3 e = md->box.hi - md->box.lo; float k = 1.f / std::max({e.x, e.y, e.z, 1e-3f});
                  d.mat.flags |= 4; d.mat.uv = {d.mat.uv.x * k, -d.mat.uv.y * k, d.mat.uv.z, d.mat.uv.w}; d.mat.tNrm = 0; }
              }
              d.castShadow = rc.castShadow; d.box = sk >= 0 && sbox.valid() ? sbox : xformBox(P.box, d.M); if (sk < 0) cluDraw(d, P.clu.get());
              F.draws.push_back(d); F.drawNodes.push_back(n); }
          }
          if (animated) {   // запомнить позу для векторов движения следующего кадра
            A.prevGlobals = *gl; A.prevBones.clear();
            for (size_t q = 0; q < md->skins.size(); q++) { const Skin& K = md->skins[q]; for (size_t j = 0; j < K.joints.size(); j++) A.prevBones.push_back((*gl)[K.joints[j]] * K.ibm[j]); }
          }
        }
      } else if (GpuMesh* g = rc.mesh) {
        const bool still = !std::memcmp(prev.m, G.m, sizeof G.m); if (!still || !rc.still || !rc.drawId) rc.drawId = ++s_drawId; rc.still = still; if (!still) F.busy++;
        const size_t k = s_repl ? F.meshN : F.meshCur++; const bool slot = k < F.meshN;
        if (slot && F.slotId[k] == rc.drawId) { F.draws[k].outline = 0; break; }   // стоит на месте — рисунок с прошлого кадра
        if (!slot) { F.busy++; F.draws.emplace_back(); F.drawNodes.push_back(n); }
        rnd::Draw& d = slot ? F.draws[k] : F.draws.back(); if (slot) { d = rnd::Draw(); F.drawNodes[k] = n; F.slotId[k] = rc.drawId; }
        d.buf = g->buf.buf; d.vOff = 0; d.iOff = g->iOff; d.count = g->count; d.M = G; d.prevM = prev; d.mat = rc.mat;
        d.castShadow = rc.castShadow; d.closed = rc.closed; d.box = xformBox(g->box, G);
        for (int l = 0; l < rc.nLod; l++) { d.lod[l] = {rc.lods[l]->buf.buf, 0, rc.lods[l]->iOff, rc.lods[l]->count}; } d.nLod = rc.nLod;
        cluDraw(d, g->clu.get());
      }
      if (!s_repl) { n->prevGlobal = G; n->hasPrev = true; } break; }
    case RC::SPRITE: if (rc.mesh) {
      if (rc.billboard) { s_sprites.push_back({n, G, &rc}); break; }
      GpuMesh* g = rc.mesh; rnd::Draw d; d.buf = g->buf.buf; d.vOff = 0; d.iOff = g->iOff; d.count = g->count; d.M = G; d.prevM = n->hasPrev && !s_repl ? n->prevGlobal : G; d.mat = rc.mat;
      d.castShadow = rc.castShadow; d.box = xformBox(g->box, G); F.draws.push_back(d); F.drawNodes.push_back(n); if (!s_repl) { n->prevGlobal = G; n->hasPrev = true; } } break;
    case RC::COPIES: if (!rc.expanded && !rc.vBase.empty()) {
      if (terrain::anyIn(s_root) && n->type == "Scatter3D" && n->b("snap_to_ground")) {   // посадка на рельеф: пересчёт, когда сдвинули узел или правили землю
        uint64_t sig = matSig(G) ^ ((uint64_t)terrain::groundGen() << 1) ^ 1; if (sig != rc.gSig) { rc.gSig = sig; copyLayout(n, s_root, rc.vInst); } }
      s_repl++;
      for (const mat4& M : rc.vInst) { mat4 GM = G * M; for (size_t i = 0; i < n->children.size(); i++) walk(n->children[i].get(), GM, true, F); }
      s_repl--; return; } break;
    case RC::AUTOCHAR: if (n->lazy >= 0 || n->dozing) break;   // спит (ленивый мир): его точно не видно
      autochar::draw(n, G, F.gameTime >= 0 ? F.gameTime : s_now, F, rc.mat.tAlb); break;
    case RC::HUMANOID: if (GpuMesh* g = rc.mesh) {
      // персонаж-манекен: скорость — по смещению за кадр, поворот — по направлению движения, поза — процедурная
      auto& A = rc.anim; vec3 pos = G.pos(); vec3 fw = -vec3(G.col(2)); float nodeYaw = std::atan2(-fw.x, -fw.z);
      float dt = A.last < 0 ? 0.f : (float)std::min(std::max(s_now - A.last, 0.0), .1); A.last = s_now;
      if (!A.init) { A.init = true; A.lastPos = pos; A.vel = {0, 0, 0}; A.yaw = nodeYaw; }
      if (dt > 0) { vec3 vv = (pos - A.lastPos) / dt; float k = 1 - std::exp(-dt * 10.f); A.vel = A.vel + (vv - A.vel) * k; }
      A.lastPos = pos;
      float sc = length(vec3(G.col(0))) * rc.height / 1.8f; float spd = std::sqrt(A.vel.x * A.vel.x + A.vel.z * A.vel.z);
      if (!rc.faceMotion) A.yaw = nodeYaw;
      else if (spd > .25f) { float want = std::atan2(-A.vel.x, -A.vel.z), d = want - A.yaw; while (d > PI) d -= 2 * PI; while (d < -PI) d += 2 * PI; A.yaw += d * (1 - std::exp(-dt * 9.f)); }   // экспонента, а не min(1, dt·9): одинаково при любой частоте кадров
      A.t += dt * rc.animSpeed;
      mat4 bones[humanoid::NB]; humanoid::pose(rc.animMode, spd / std::max(sc, .05f), A.vel.y / std::max(sc, .05f), A.t, dt * rc.animSpeed, A.phase, bones);
      mat4 M = translate(pos) * rotY(A.yaw) * scale({sc, sc, sc});
      uint32_t off = (uint32_t)F.bones.size(); F.bones.insert(F.bones.end(), bones, bones + humanoid::NB);
      if (A.prevBones.size() == (size_t)humanoid::NB) F.bones.insert(F.bones.end(), A.prevBones.begin(), A.prevBones.end()); else F.bones.insert(F.bones.end(), bones, bones + humanoid::NB);
      A.prevBones.assign(bones, bones + humanoid::NB);
      rnd::Draw d; d.buf = g->buf.buf; d.vOff = 0; d.iOff = g->iOff; d.count = g->count; d.M = M; d.prevM = A.prevBones.empty() || !n->hasPrev ? M : A.prevM; d.mat = rc.mat;
      d.castShadow = rc.castShadow; d.closed = true; d.nBones = humanoid::NB;
      AABB lb = g->box; vec3 e{.45f, .15f, .45f}; lb.lo = lb.lo - e; lb.hi = lb.hi + e; d.box = xformBox(lb, M);   // руки и ноги выходят за позу покоя
      F.boneFix.push_back({(uint32_t)F.draws.size(), off}); F.draws.push_back(d); F.drawNodes.push_back(n);
      A.prevM = M; n->prevGlobal = G; n->hasPrev = true; } break;
    case RC::GRASS: {   // плитки поля: одна сетка на много мест (инстансинг), вдали — прореживание в рендере
      groundFollow(n, rc, G, true);
      mat4 prev = n->hasPrev ? n->prevGlobal : G; float e = rc.mat.wind * 1.3f + .05f;
      auto make = [&](size_t i, GpuMesh* g, rnd::Draw& d) {
        d.buf = g->buf.buf; d.vOff = 0; d.iOff = g->iOff; d.count = g->count; d.M = G * rc.vInst[i]; d.prevM = prev * rc.vInst[i]; d.mat = rc.mat;
        d.castShadow = rc.castShadow; AABB lb = g->box; lb.lo = lb.lo - vec3(e, 0, e); lb.hi = lb.hi + vec3(e, 0, e); d.box = xformBox(lb, d.M);
        d.thinFar = rc.thinFar; d.thinUnit = veg::BLADE_IDX; };
      bool allOk = rc.vm.size() >= 4; for (int v = 0; v < 4 && allOk; v++) allOk = rc.vm[v] && rc.vm[v]->count;
      if (allOk && rc.vInst.size() > 2048) {   // большое поле: рисунки — по всем ядрам (место каждого известно заранее)
        size_t base = F.draws.size(), cnt = rc.vInst.size(); F.draws.resize(base + cnt); F.drawNodes.resize(base + cnt, n);
        jobs::each(cnt, 512, [&](size_t i) { make(i, rc.vm[rc.vVar[i] & 3], F.draws[base + i]); });
      } else for (size_t i = 0; i < rc.vInst.size(); i++) { GpuMesh* g = rc.vm[rc.vVar[i] & 3]; if (!g || !g->count) continue;
        rnd::Draw d; make(i, g, d); F.draws.push_back(d); F.drawNodes.push_back(n); }
      n->prevGlobal = G; n->hasPrev = true; break; }
    case RC::TREE: {    // деревья: древесина и листва, у каждой — два упрощённых варианта для дали
      groundFollow(n, rc, G, false);
      mat4 prev = n->hasPrev ? n->prevGlobal : G; int nv = std::max((int)rc.vm.size() / 6, 1); float e = rc.mat.wind * 1.2f;
      auto make = [&](size_t i, int v, int part, GpuMesh* g, rnd::Draw& d) {
        mat4 M = G * rc.vInst[i]; d.buf = g->buf.buf; d.vOff = 0; d.iOff = g->iOff; d.count = g->count; d.M = M; d.prevM = prev * rc.vInst[i]; d.mat = part ? rc.mat2 : rc.mat;
        d.castShadow = rc.castShadow; d.closed = part == 0; AABB lb = g->box; lb.lo = lb.lo - vec3(e, 0, e); lb.hi = lb.hi + vec3(e, e * .3f, e); d.box = xformBox(lb, M);
        for (int l = 1; l <= 2; l++) { GpuMesh* gl = rc.vm[(size_t)(v * 3 + l) * 2 + part]; if (gl && gl->count) d.lod[d.nLod++] = {gl->buf.buf, 0, gl->iOff, gl->count}; } };
      bool allOk = rc.vm.size() >= (size_t)nv * 6; for (int v = 0; v < nv && allOk; v++) for (int part = 0; part < 2; part++) { GpuMesh* g = rc.vm[(size_t)(v * 3) * 2 + part]; allOk = allOk && g && g->count; }
      if (allOk && rc.vInst.size() > 1024) {   // большой лес: рисунки — по всем ядрам (у каждого дерева ровно два)
        size_t base = F.draws.size(), cnt = rc.vInst.size(); F.draws.resize(base + cnt * 2); F.drawNodes.resize(base + cnt * 2, n);
        jobs::each(cnt, 256, [&](size_t i) { int v = rc.vVar[i] % nv;
          for (int part = 0; part < 2; part++) make(i, v, part, rc.vm[(size_t)(v * 3) * 2 + part], F.draws[base + i * 2 + part]); });
      } else for (size_t i = 0; i < rc.vInst.size(); i++) { int v = rc.vVar[i] % nv;
        for (int part = 0; part < 2; part++) { GpuMesh* g = rc.vm[(size_t)(v * 3) * 2 + part]; if (!g || !g->count) continue;
          rnd::Draw d; make(i, v, part, g, d); F.draws.push_back(d); F.drawNodes.push_back(n); } }
      n->prevGlobal = G; n->hasPrev = true; break; }
    case RC::TERRAIN: { mat4 prev = n->hasPrev ? n->prevGlobal : G; s_terr.push_back({n, G, prev, &rc}); n->prevGlobal = G; n->hasPrev = true; break; }
    case RC::PARTICLES: particles::draws(n, G, F); break;
    case RC::GPARTICLES: particles::emitter(n, G, F); break;
    case RC::FLUID: fluid::draws(n, G, F); break;
    case RC::SUN: if (!F.hasSun) { F.hasSun = true; F.sun = rc.sun; F.sun.dir = normalize(G.col(2)); } break;
    case RC::LAMP: { rnd::Light L = rc.light; L.pos = G.pos(); L.dir = normalize(-G.col(2)); L.axisX = normalize(G.col(0)); L.axisY = normalize(G.col(1)); F.lights.push_back(L); break; }
    case RC::ENV: if (!F.hasEnv) { F.hasEnv = true; F.env = rc.env; } break;
    case RC::CAMERA: if (!F.firstCamera) { F.firstCamera = n; s_firstCamG = G; } if (!F.camera && rc.current) { F.camera = n; F.cameraG = G; } break;
    default: break;
  }
  for (size_t i = 0; i < n->children.size(); i++) walk(n->children[i].get(), G, sp || parentSpatial, F);
  if (group) { if (F.busy == busy0) { rc.skip.f = &F; rc.skip.tick = F.tick; rc.skip.gen = s_gen; rc.skip.slot = cur0; rc.skip.count = F.meshCur - cur0; rc.skip.G = parentG; } else rc.skip.f = nullptr; }
}
void collect(Node* root, Frame& F, const Preview* pv) {
  // память векторов сохраняется между кадрами
  s_now = nowSec();
  F.draws.resize(F.meshN); F.drawNodes.resize(F.meshN, nullptr); F.slotId.resize(F.meshN, 0); F.meshCur = 0; F.busy = 0; F.prevTick = F.tick; F.tick = __atomic_add_fetch(&Node::tick, 1, __ATOMIC_RELAXED); F.lights.clear(); F.emitters.clear(); F.bones.clear(); F.boneFix.clear(); F.sun = rnd::Sun(); F.env = rnd::Env(); F.hasSun = F.hasEnv = false; F.camera = F.firstCamera = nullptr;
  bool viewKnown = F.viewKnown; F.viewKnown = false;
  if (!root) { F.draws.clear(); F.drawNodes.clear(); F.slotId.clear(); F.meshN = 0; return; }
  s_root = root; s_terr.clear(); terrain::beginScene(root);
  s_sprites.clear(); s_repl = 0;
  walk(root, mat4(), false, F);
  if (F.meshCur < F.meshN) {   // сеток стало меньше — лишние места убрать
    const size_t cut = F.meshN - F.meshCur; F.draws.erase(F.draws.begin() + F.meshCur, F.draws.begin() + F.meshN); F.drawNodes.erase(F.drawNodes.begin() + F.meshCur, F.drawNodes.begin() + F.meshN); F.slotId.resize(F.meshCur);
    for (auto& bf : F.boneFix) bf.first -= (uint32_t)cut; }
  F.meshN = F.meshCur;   // прибавилось — новые лягут на свои места со следующего кадра
  if (!s_sprites.empty()) {   // картинки к камере: смотрят на того, кто смотрит (вьюпорт редактора или камера сцены)
    vec3 view = viewKnown ? F.viewPos : F.camera ? F.cameraG.pos() : F.firstCamera ? s_firstCamG.pos() : vec3(0, 2, 6);
    for (auto& sd : s_sprites) { GpuMesh* g = sd.rc->mesh; vec3 p = sd.G.pos(); vec3 sc{length(sd.G.col(0)), length(sd.G.col(1)), length(sd.G.col(2))};
      vec3 z = view - p; if (sd.rc->billboard == 2) z.y = 0; float zl = length(z); z = zl > 1e-5f ? z / zl : vec3(0, 0, 1);
      vec3 up{0, 1, 0}; vec3 x = cross(up, z); float xl = length(x); x = xl > 1e-5f ? x / xl : vec3(1, 0, 0); vec3 y = cross(z, x);
      mat4 M; for (int i = 0; i < 3; i++) { M.m[i] = x[i] * sc.x; M.m[4 + i] = y[i] * sc.y; M.m[8 + i] = z[i] * sc.z; } M.m[12] = p.x; M.m[13] = p.y; M.m[14] = p.z;
      rnd::Draw d; d.buf = g->buf.buf; d.vOff = 0; d.iOff = g->iOff; d.count = g->count; d.M = M; d.prevM = sd.n->hasPrev ? sd.n->prevGlobal : M; d.mat = sd.rc->mat;
      d.castShadow = sd.rc->castShadow; d.box = xformBox(g->box, M); F.draws.push_back(d); F.drawNodes.push_back(sd.n); sd.n->prevGlobal = M; sd.n->hasPrev = true; }
    s_sprites.clear();
  }
  for (auto& bf : F.boneFix) if (bf.first < F.draws.size()) F.draws[bf.first].bones = F.bones.data() + bf.second;   // вектор костей больше не растёт
  if (!F.camera && F.firstCamera) { F.camera = F.firstCamera; F.cameraG = s_firstCamG; }
  if (!s_terr.empty()) {   // ландшафт: детализация кусков — по расстоянию от того, кто смотрит (камера — такой, какой её нарисовали)
    vec3 view = viewKnown ? F.viewPos : F.camera ? F.cameraG.pos() : s_terr[0].G.pos() + vec3(0, 50, 0);
    for (auto& t : s_terr) terrain::draws(t.n, t.G, t.prev, view, t.rc->mat, t.rc->castShadow, F.draws, F.drawNodes);
    s_terr.clear();
  }
  if (pv) {
    if (!F.hasSun && pv->sun) { F.sun.on = true; float alt = pv->sunAlt * PI / 180, az = pv->sunAz * PI / 180;   // солнце предпросмотра
      F.sun.dir = normalize(vec3(std::cos(alt) * std::sin(az), std::sin(alt), std::cos(alt) * std::cos(az))); F.sun.energy = pv->sunEnergy; F.sun.color = pv->sunColor; F.sun.shadows = pv->sunShadows; F.sun.maxDist = pv->shadowDist; }
    if (!F.hasEnv && pv->env) { F.env = rnd::Env(); F.env.bg = pv->sky; F.env.tonemap = pv->tonemap; F.env.exposure = pv->exposure; F.env.glow = pv->glow; F.env.ssao = pv->ssao; F.env.ssr = pv->ssr; F.env.white = pv->white;
      F.env.fog = pv->fog; F.env.fogDensity = pv->fogDensity; F.env.autoExposure = pv->autoExposure; F.env.volumetric = pv->volumetric; F.env.clouds = pv->clouds; F.env.ssil = pv->ssil; F.env.rt = pv->rt;
      }
    else if (!F.hasEnv) { F.env = rnd::Env(); F.env.bg = 2; }
  } else if (!F.hasEnv) { F.env = rnd::Env(); F.env.bg = 2; }
}

bool rayTri(vec3 ro, vec3 rd, vec3 a, vec3 b, vec3 c, float& t) {
  vec3 e1 = b - a, e2 = c - a, p = cross(rd, e2); float det = dot(e1, p); if (std::fabs(det) < 1e-9f) return false;
  float inv = 1 / det; vec3 s = ro - a; float u = dot(s, p) * inv; if (u < 0 || u > 1) return false;
  vec3 q = cross(s, e1); float v = dot(rd, q) * inv; if (v < 0 || u + v > 1) return false;
  t = dot(e2, q) * inv; return t > 0;
}
static bool rayBox(vec3 ro, vec3 rd, const AABB& b, float& t) {
  float t0 = 0, t1 = 1e30f;
  for (int i = 0; i < 3; i++) { float inv = 1 / (std::fabs(rd[i]) < 1e-12f ? 1e-12f : rd[i]); float a = (b.lo[i] - ro[i]) * inv, c = (b.hi[i] - ro[i]) * inv; if (a > c) std::swap(a, c);
    t0 = std::max(t0, a); t1 = std::min(t1, c); if (t0 > t1) return false; }
  t = t0; return true;
}
bool raycast(Node* root, vec3 ro, vec3 rd, Node** hit, float* tOut, bool editor, const std::function<bool(const Node*)>& skip, int mode) {
  float best = 1e30f; Node* bn = nullptr;
  root->walk([&](Node* n) {
    if (n->freed) return;
    if (mode == RAY_HELPERS && !(n->is("Light3D") || n->is("Camera3D") || n->is("Marker3D") || n->type == "CollisionShape3D")) return;
    if (skip) for (const Node* q = n; q; q = q->parent) if (skip(q)) return;
    bool vis = true; for (Node* q = n; q; q = q->parent) if (q->spatial() && !q->b("visible")) { vis = false; break; }
    if (!vis) return;
    mat4 G = n->global(); mat4 IG = inverse(G); vec3 lo = xformPoint(IG, ro), ld = xformDir(IG, rd);
    // треугольники — через BVH сетки (строится один раз): миллион треугольников скалы — микросекунды, а не перебор каждый кадр.
    // Преобразования аффинные, поэтому параметр луча в своих координатах — то же расстояние, что и в мире
    auto test = [&](std::shared_ptr<bvh::Tree>& tr, const std::vector<vec3>& pos, const std::vector<uint32_t>& idx, const mat4& M) {
      if (idx.size() < 3 || pos.empty()) return;
      if (!tr) { tr = std::make_shared<bvh::Tree>(); tr->build(pos.data(), idx.data(), (uint32_t)(idx.size() / 3)); }
      mat4 IM = inverse(M); vec3 o = xformPoint(IM, lo), d = xformDir(IM, ld); float t;
      if (tr->ray(o, d, best, t) && t > 0 && t < best) { best = t; bn = n; }
    };
    if (n->type == "MeshInstance3D") {
      if (n->i("mesh") == 9) { if (auto m = modelOf(n->s("mesh_file"))) { float tb; if (m->box.valid() && !rayBox(lo, ld, m->box, tb)) return;   // мимо рамки модели — треугольники не нужны
          for (size_t ni = 0; ni < m->nodes.size(); ni++) { if (m->nodes[ni].mesh < 0) continue;
            for (int pi : m->meshPrims[m->nodes[ni].mesh]) { Prim& pr = m->prims[pi]; float tp; if (pr.box.valid() && !rayBox(xformPoint(inverse(m->restGlobal[ni]), lo), xformDir(inverse(m->restGlobal[ni]), ld), pr.box, tp)) continue;
              test(pr.tree, pr.cpuPos, pr.cpuIdx, m->restGlobal[ni]); } } } }
      else if (GpuMesh* g = meshOf(n)) { float t; if (rayBox(lo, ld, g->box, t) && t < best) test(g->tree, g->pos, g->idx, mat4()); }
    } else if (n->type == "Humanoid3D" || n->type == "AutoCharacter3D" || (editor && n->type == "Grass3D")) {
      // человек — по рамке тела; трава — по рамке поля (чуть дальше настоящей поверхности, чтобы предметы на поле выигрывали)
      AABB b = localBox(n); if (n->type == "Humanoid3D") { b.lo.x *= .6f; b.hi.x *= .6f; }
      float t; if (b.valid() && rayBox(lo, ld, b, t)) { vec3 wp = xformPoint(G, lo + ld * t); float wt = dot(wp - ro, rd) + (n->type == "Grass3D" ? .05f : 0.f); if (wt > 0 && wt < best) { best = wt; bn = n; } }
    } else if (editor && n->type == "Tree3D") {
      // деревья: ствол и крона — две рамки на каждое дерево леса
      std::vector<mat4> inst; std::vector<uint16_t> var; float H = n->f("height"), tr = n->f("trunk_radius") * 1.6f, cr = H * .32f * n->f("crown_size");
      if (n->rcache && !((const RC*)n->rcache.get())->vBase.empty()) inst = ((const RC*)n->rcache.get())->vInst;   // как нарисовано (на ландшафте — посажены на рельеф)
      else forestLayout(n, inst, var);
      AABB trunk, crown; trunk.add({-tr, 0, -tr}); trunk.add({tr, H * .7f, tr}); crown.add({-cr, H * .38f, -cr}); crown.add({cr, H, cr});
      for (auto& M : inst) { mat4 IM = inverse(M); vec3 o = xformPoint(IM, lo), d = xformDir(IM, ld);
        for (const AABB* bx : {&trunk, &crown}) { float t; if (rayBox(o, d, *bx, t)) { vec3 wp = xformPoint(G * M, o + d * t); float wt = dot(wp - ro, rd); if (wt > 0 && wt < best) { best = wt; bn = n; } } } }
    } else if (editor && (n->is("Light3D") || n->is("Camera3D") || n->is("Marker3D"))) {
      // значки и формы: сфера вокруг начала координат узла
      float r = n->is("CollisionShape3D") ? 0 : .35f; if (r <= 0) return;
      vec3 c = G.pos(); vec3 oc = ro - c; float b = dot(oc, rd), cc = dot(oc, oc) - r * r, h = b * b - cc; if (h < 0) return;
      float t = -b - std::sqrt(h); if (t > 0 && t < best) { best = t; bn = n; }
    } else if (n->type == "Terrain3D") {
      float t; if (terrain::raycast(n, G, ro, rd, best, t) && t > 0 && t < best) { best = t; bn = n; }
    } else if (editor && n->type == "CollisionShape3D") {
      // форма без сетки: по её границам (чуть дальше настоящей сетки, чтобы та выигрывала)
      AABB b = localBox(n); float t; if (b.valid() && rayBox(lo, ld, b, t)) { vec3 wp = xformPoint(G, lo + ld * t); float wt = dot(wp - ro, rd) + .02f; if (wt > 0 && wt < best) { best = wt; bn = n; } }
    }
  });
  if (hit) *hit = bn; if (tOut) *tOut = best; return bn != nullptr;
}
}
