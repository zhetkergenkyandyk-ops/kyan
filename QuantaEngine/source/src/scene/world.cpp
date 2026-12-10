#include "world.h"
#include "particles.h"
#include "../core/util.h"
#include "../gfx/res.h"
#include "../render/model.h"
#include <map>
#include <cstdio>
#include <stb_image.h>

namespace world {
struct TexEntry { int w = 0, h = 0; uint32_t idx = 0; int64_t mt = 0; bool srgb = false; };
static std::map<std::string, TexEntry> s_tex;
static std::map<std::string, std::pair<std::shared_ptr<Model>, int64_t>> s_models;
static double s_lastCheck = 0;

uint32_t texture(const std::string& res, bool srgb) {
  if (res.empty()) return 0;
  std::string key = res + (srgb ? "#s" : "#l");
  auto it = s_tex.find(key); if (it != s_tex.end()) return it->second.idx;
  std::string a = project::abs(res); TexEntry e; e.srgb = srgb; e.mt = fs::mtime(a);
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
  s_models[res] = {m, fs::mtime(a)}; return m;
}
void tick() {
  double t = nowSec(); if (t - s_lastCheck < 1.0) return; s_lastCheck = t;
  for (auto it = s_tex.begin(); it != s_tex.end();) {
    std::string res = it->first.substr(0, it->first.size() - 2); int64_t mt = fs::mtime(project::abs(res));
    if (mt != it->second.mt) { if (it->second.idx) gpu::freeTex(it->second.idx); it = s_tex.erase(it); } else ++it;
  }
  for (auto it = s_models.begin(); it != s_models.end();) { int64_t mt = fs::mtime(project::abs(it->first)); if (mt != it->second.second) it = s_models.erase(it); else ++it; }
  meshes::collect();
}

static vec3 lin3(vec4 c) { return {c.x, c.y, c.z}; }
GpuMesh* meshOf(const Node* n) {
  if (!n->is("MeshInstance3D") && !n->is("CollisionShape3D")) return nullptr;
  char k[256];
  if (n->is("CollisionShape3D")) {
    int s = n->i("shape"); if (s == 4) return nullptr; vec3 sz = n->v3("size"); float r = n->f("radius"), h = n->f("height");
    snprintf(k, sizeof k, "shape%d|%g,%g,%g|%g|%g", s, sz.x, sz.y, sz.z, r, h);
    return meshes::get(k, [&]() { return s == 0 ? meshes::box(sz) : s == 1 ? meshes::sphere(r, r * 2, 24, 12) : s == 2 ? meshes::capsule(r, h, 24, 6) : meshes::cylinder(r, r, h, 24, 1); });
  }
  int m = n->i("mesh"); vec3 sz = n->v3("size"); vec4 ps = n->get("plane_size").v; float r = n->f("radius"), h = n->f("height");
  int rs = n->i("radial_segments"), rg = n->i("rings"), sd = n->i("subdivide");
  switch (m) {
    case 1: snprintf(k, sizeof k, "box|%g,%g,%g|%d", sz.x, sz.y, sz.z, sd); return meshes::get(k, [&]() { return meshes::box(sz, sd, sd, sd); });
    case 2: snprintf(k, sizeof k, "sph|%g|%g|%d|%d", r, h, rs, rg); return meshes::get(k, [&]() { return meshes::sphere(r, h, rs, rg); });
    case 3: snprintf(k, sizeof k, "cap|%g|%g|%d|%d", r, h, rs, rg); return meshes::get(k, [&]() { return meshes::capsule(r, std::max(h, r * 2), rs, std::max(rg / 4, 2)); });
    case 4: { float tr = n->f("top_radius"), br = n->f("bottom_radius"); snprintf(k, sizeof k, "cyl|%g|%g|%g|%d|%d", tr, br, h, rs, rg);
      return meshes::get(k, [&]() { return meshes::cylinder(tr, br, h, rs, std::max(rg / 8, 1)); }); }
    case 5: snprintf(k, sizeof k, "pln|%g,%g|%d", ps.x, ps.y, sd); return meshes::get(k, [&]() { return meshes::plane({ps.x, ps.y}, sd, sd); });
    case 6: { float l = n->f("left_to_right"); snprintf(k, sizeof k, "prs|%g|%g,%g,%g", l, sz.x, sz.y, sz.z); return meshes::get(k, [&]() { return meshes::prism(l, sz); }); }
    case 7: { float a = n->f("inner_radius"), b = n->f("outer_radius"); snprintf(k, sizeof k, "tor|%g|%g|%d|%d", a, b, rs, rg); return meshes::get(k, [&]() { return meshes::torus(a, b, rs, std::max(rg, 3)); }); }
    case 8: snprintf(k, sizeof k, "quad|%g,%g", ps.x, ps.y); return meshes::get(k, [&]() { return meshes::quad({ps.x, ps.y}); });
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
AABB localBox(const Node* n) {
  AABB b;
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

static rnd::Material matOf(const Node* n) {
  rnd::Material m; vec4 a = n->c("albedo_color"); m.albedo = {std::pow(a.x, 2.2f), std::pow(a.y, 2.2f), std::pow(a.z, 2.2f), a.w};
  auto srgb2lin = [](float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); };
  m.albedo = {srgb2lin(a.x), srgb2lin(a.y), srgb2lin(a.z), a.w};
  m.tAlb = texture(n->s("albedo_texture"), true); m.tNrm = texture(n->s("normal_texture"), false); m.tORM = texture(n->s("orm_texture"), false);
  m.rough = n->f("roughness"); m.metal = n->f("metallic"); m.normalScale = n->f("normal_scale"); m.aoK = m.tORM ? 1.f : 0.f;
  vec4 e = n->c("emission"); m.emission = vec3(srgb2lin(e.x), srgb2lin(e.y), srgb2lin(e.z)) * n->f("emission_energy");
  vec3 us = n->v3("uv1_scale"), uo = n->v3("uv1_offset"); m.uv = {us.x, us.y, uo.x, uo.y};
  m.flags = (n->i("transparency") == 1 ? 1 : 0) | (n->i("shading_mode") == 0 ? 2 : 0) | (n->b("uv1_triplanar") ? 4 : 0) | (n->b("vertex_color_use_as_albedo") ? 8 : 0);
  m.alphaCut = n->f("alpha_scissor_threshold"); m.doubleSided = n->i("cull_mode") == 1;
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
  e.glow = w->b("glow_enabled"); e.glowIntensity = w->f("glow_intensity"); e.glowThreshold = w->f("glow_hdr_threshold");
  e.fog = w->b("fog_enabled"); e.fogColor = lin3(w->c("fog_light_color")); e.fogDensity = w->f("fog_density"); e.fogSunScatter = w->f("fog_sun_scatter");
  e.fogHeight = w->f("fog_height"); e.fogHeightDensity = w->f("fog_height_density");
  e.adjust = w->b("adjustment_enabled"); e.bright = w->f("adjustment_brightness"); e.contrast = w->f("adjustment_contrast"); e.satur = w->f("adjustment_saturation");
  e.vignette = w->f("vignette");
  return e;
}

static void walk(Node* n, const mat4& parentG, bool parentSpatial, Frame& F) {
  if (n->freed) return;
  bool sp = n->spatial(); mat4 G = sp ? (parentSpatial ? parentG * n->local() : n->local()) : parentG;
  if (sp && !n->b("visible")) return;
  if (n->is("Control") && !n->b("visible")) return;
  if (n->type == "MeshInstance3D") {
    mat4 prev = n->hasPrev ? n->prevGlobal : G;
    int m = n->i("mesh");
    if (m == 9) {
      if (auto md = modelOf(n->s("mesh_file"))) {
        bool own = !n->s("albedo_texture").empty() || n->c("albedo_color").x != 1 || n->c("albedo_color").y != 1 || n->c("albedo_color").z != 1;
        rnd::Material mo = matOf(n);
        for (size_t ni = 0; ni < md->nodes.size(); ni++) { const auto& nd = md->nodes[ni]; if (nd.mesh < 0) continue;
          for (int pi : md->meshPrims[nd.mesh]) { const Prim& P = md->prims[pi]; rnd::Draw d; d.buf = P.buf; d.vOff = P.vOff; d.iOff = P.iOff; d.count = (uint32_t)P.count;
            d.M = G * md->restGlobal[ni]; d.prevM = prev * md->restGlobal[ni];
            if (own || P.mat < 0 || P.mat >= (int)md->mats.size()) d.mat = mo;
            else { const Material& mm = md->mats[P.mat]; rnd::Material r; r.albedo = mm.baseColor; r.tAlb = mm.albedo; r.tNrm = mm.normal; r.tORM = mm.mr;
              r.rough = mm.rough; r.metal = mm.metal; r.normalScale = mm.normalScale; r.aoK = 0; r.emission = mm.emissiveF; r.tEm = mm.emissive;
              r.flags = mm.mask ? 1 : 0; r.alphaCut = mm.alphaCut; r.doubleSided = mm.doubleSided; d.mat = r; }
            d.castShadow = n->b("cast_shadow"); d.box = xformBox(P.box, d.M); F.draws.push_back(d); F.drawNodes.push_back(n); }
        }
      }
    } else if (GpuMesh* g = meshOf(n)) {
      rnd::Draw d; d.buf = g->buf.buf; d.vOff = 0; d.iOff = g->iOff; d.count = g->count; d.M = G; d.prevM = prev; d.mat = matOf(n);
      d.castShadow = n->b("cast_shadow"); d.box = xformBox(g->box, G); F.draws.push_back(d); F.drawNodes.push_back(n);
    }
    n->prevGlobal = G; n->hasPrev = true;
  } else if (n->type == "CPUParticles3D") {
    particles::draws(n, G, F);
  } else if (n->type == "DirectionalLight3D") {
    if (!F.hasSun) { F.hasSun = true; rnd::Sun& s = F.sun; s.on = true; s.dir = normalize(G.col(2)); s.color = lin3(n->c("light_color")); s.energy = n->f("light_energy");
      s.shadows = n->b("shadow_enabled"); s.angular = n->f("light_angular_distance"); s.maxDist = n->f("directional_shadow_max_distance"); s.bias = n->f("shadow_bias"); s.pcss = n->b("shadow_soft"); }
  } else if (n->type == "OmniLight3D" || n->type == "SpotLight3D") {
    rnd::Light L; bool spot = n->type == "SpotLight3D"; L.type = spot ? 1 : 0; L.pos = G.pos(); L.dir = normalize(-G.col(2)); L.color = lin3(n->c("light_color"));
    L.energy = n->f("light_energy"); L.range = n->f(spot ? "spot_range" : "omni_range"); L.atten = n->f(spot ? "spot_attenuation" : "omni_attenuation");
    L.angle = n->f("spot_angle"); L.angleAtt = n->f("spot_angle_attenuation"); F.lights.push_back(L);
  } else if (n->type == "WorldEnvironment") {
    if (!F.hasEnv) { F.hasEnv = true; F.env = envFrom(n); }
  } else if (n->type == "Camera3D") {
    if (!F.firstCamera) F.firstCamera = n;
    if (!F.camera && n->b("current")) F.camera = n;
  }
  for (size_t i = 0; i < n->children.size(); i++) walk(n->children[i].get(), G, sp || parentSpatial, F);
}
void collect(Node* root, Frame& F, const Preview* pv) {
  F = Frame(); if (!root) return;
  walk(root, mat4(), false, F);
  if (!F.camera) F.camera = F.firstCamera;
  if (pv) {
    if (!F.hasSun && pv->sun) { F.sun.on = true; float alt = pv->sunAlt * PI / 180, az = pv->sunAz * PI / 180;   // солнце предпросмотра
      F.sun.dir = normalize(vec3(std::cos(alt) * std::sin(az), std::sin(alt), std::cos(alt) * std::cos(az))); F.sun.energy = pv->sunEnergy; F.sun.color = pv->sunColor; F.sun.shadows = pv->sunShadows; F.sun.maxDist = pv->shadowDist; }
    if (!F.hasEnv && pv->env) { F.env = rnd::Env(); F.env.bg = pv->sky; F.env.tonemap = pv->tonemap; F.env.exposure = pv->exposure; F.env.glow = pv->glow; F.env.ssao = pv->ssao; F.env.ssr = pv->ssr; F.env.white = pv->white;
      F.env.fog = pv->fog; F.env.fogDensity = pv->fogDensity; F.env.autoExposure = pv->autoExposure;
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
bool raycast(Node* root, vec3 ro, vec3 rd, Node** hit, float* tOut, bool editor, const std::function<bool(const Node*)>& skip) {
  float best = 1e30f; Node* bn = nullptr;
  root->walk([&](Node* n) {
    if (n->freed) return;
    if (skip) for (const Node* q = n; q; q = q->parent) if (skip(q)) return;
    bool vis = true; for (Node* q = n; q; q = q->parent) if (q->spatial() && !q->b("visible")) { vis = false; break; }
    if (!vis) return;
    mat4 G = n->global(); mat4 IG = inverse(G); vec3 lo = xformPoint(IG, ro), ld = xformDir(IG, rd);
    auto test = [&](const std::vector<vec3>& pos, const std::vector<uint32_t>& idx, const mat4& M) {
      mat4 IM = inverse(M); vec3 o = xformPoint(IM, lo), d = xformDir(IM, ld);
      for (size_t i = 0; i + 2 < idx.size(); i += 3) { float t; if (rayTri(o, d, pos[idx[i]], pos[idx[i + 1]], pos[idx[i + 2]], t)) {
        vec3 wp = xformPoint(G * M, o + d * t); float wt = dot(wp - ro, rd); if (wt > 0 && wt < best) { best = wt; bn = n; } } }
    };
    if (n->type == "MeshInstance3D") {
      if (n->i("mesh") == 9) { if (auto m = modelOf(n->s("mesh_file"))) for (size_t ni = 0; ni < m->nodes.size(); ni++) { if (m->nodes[ni].mesh < 0) continue;
          for (int pi : m->meshPrims[m->nodes[ni].mesh]) test(m->prims[pi].cpuPos, m->prims[pi].cpuIdx, m->restGlobal[ni]); } }
      else if (GpuMesh* g = meshOf(n)) { float t; if (rayBox(lo, ld, g->box, t)) test(g->pos, g->idx, mat4()); }
    } else if (editor && (n->is("Light3D") || n->is("Camera3D") || n->is("Marker3D"))) {
      // значки и формы: сфера вокруг начала координат узла
      float r = n->is("CollisionShape3D") ? 0 : .35f; if (r <= 0) return;
      vec3 c = G.pos(); vec3 oc = ro - c; float b = dot(oc, rd), cc = dot(oc, oc) - r * r, h = b * b - cc; if (h < 0) return;
      float t = -b - std::sqrt(h); if (t > 0 && t < best) { best = t; bn = n; }
    } else if (editor && n->type == "CollisionShape3D") {
      // форма без сетки: по её границам (чуть дальше настоящей сетки, чтобы та выигрывала)
      AABB b = localBox(n); float t; if (b.valid() && rayBox(lo, ld, b, t)) { vec3 wp = xformPoint(G, lo + ld * t); float wt = dot(wp - ro, rd) + .02f; if (wt > 0 && wt < best) { best = wt; bn = n; } }
    }
  });
  if (hit) *hit = bn; if (tOut) *tOut = best; return bn != nullptr;
}
}
