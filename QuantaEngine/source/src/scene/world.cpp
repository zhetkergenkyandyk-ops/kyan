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
static uint64_t s_gen = 1;   // растёт, когда что-то выгружено (текстуры, модели, сетки): кэши объектов тогда пересобираются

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
    if (mt != it->second.mt) { if (it->second.idx) gpu::freeTex(it->second.idx); it = s_tex.erase(it); s_gen++; } else ++it;
  }
  for (auto it = s_models.begin(); it != s_models.end();) { int64_t mt = fs::mtime(project::abs(it->first)); if (mt != it->second.second) { it = s_models.erase(it); s_gen++; } else ++it; }
  if (meshes::collect() > 0) s_gen++;
}

static vec3 lin3(vec4 c) { return {c.x, c.y, c.z}; }
// lod: 0 — как задано, 1 — вдвое меньше сегментов, 2 — вчетверо (для дальних объектов); nullptr — у сетки нет такого уровня
static GpuMesh* meshLod(const Node* n, int lod);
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

static rnd::Material matOf(const Node* n);
// кэш рендера объекта: материал, сетка (с упрощёнными вариантами), параметры света и окружения, локальная матрица.
// Пересобирается, только когда меняются свойства (Node::ver) или матрица (Node::tver) — раньше всё читалось заново каждый кадр.
struct RC {
  uint32_t ver = 0, tver = 0; uint64_t gen = 0;
  enum Kind { OTHER, MESH, MODEL, PARTICLES, SUN, LAMP, ENV, CAMERA } kind = OTHER;
  bool spatial = false, visible = true; mat4 local;
  GpuMesh* mesh = nullptr; GpuMesh* lods[2] = {}; int nLod = 0; rnd::Material mat; bool castShadow = true, closed = false;
  std::shared_ptr<Model> model; bool own = false;
  rnd::Light light; rnd::Sun sun; rnd::Env env; bool current = false;
};
static RC& rcOf(Node* n) {
  RC* rc = (RC*)n->rcache.get();
  if (!rc) { auto sp = std::make_shared<RC>(); rc = sp.get(); n->rcache = sp; }
  if (rc->ver != n->ver || rc->gen != s_gen) {
    RC& r = *rc; r = RC(); r.ver = n->ver; r.gen = s_gen; r.tver = n->tver - 1;
    r.spatial = n->spatial(); r.visible = !(r.spatial || n->is("Control")) || n->b("visible");
    const std::string& t = n->type;
    if (t == "MeshInstance3D") {
      r.castShadow = n->b("cast_shadow"); r.mat = matOf(n);
      int m = n->i("mesh");
      if (m == 9) { r.kind = RC::MODEL; r.model = modelOf(n->s("mesh_file"));
        vec4 ac = n->c("albedo_color"); r.own = !n->s("albedo_texture").empty() || ac.x != 1 || ac.y != 1 || ac.z != 1; }
      else { r.kind = RC::MESH; r.mesh = meshLod(n, 0); r.closed = m != 5 && m != 8;
        if (r.mesh) for (int l = 1; l <= 2; l++) { GpuMesh* g = meshLod(n, l); if (!g) break; r.lods[r.nLod++] = g; } }
    } else if (t == "CPUParticles3D") r.kind = RC::PARTICLES;
    else if (t == "DirectionalLight3D") { r.kind = RC::SUN; rnd::Sun& s = r.sun; s.on = true; s.color = lin3(n->c("light_color")); s.energy = n->f("light_energy");
      s.shadows = n->b("shadow_enabled"); s.angular = n->f("light_angular_distance"); s.maxDist = n->f("directional_shadow_max_distance"); s.bias = n->f("shadow_bias"); s.pcss = n->b("shadow_soft"); }
    else if (t == "OmniLight3D" || t == "SpotLight3D") { r.kind = RC::LAMP; rnd::Light& L = r.light; bool spot = t == "SpotLight3D"; L.type = spot ? 1 : 0; L.color = lin3(n->c("light_color"));
      L.energy = n->f("light_energy"); L.range = n->f(spot ? "spot_range" : "omni_range"); L.atten = n->f(spot ? "spot_attenuation" : "omni_attenuation");
      L.angle = n->f("spot_angle"); L.angleAtt = n->f("spot_angle_attenuation"); L.shadow = n->b("shadow_enabled"); L.shadowBias = n->f("shadow_bias"); L.id = n->id; }
    else if (t == "WorldEnvironment") { r.kind = RC::ENV; r.env = envFrom(n); }
    else if (t == "Camera3D") { r.kind = RC::CAMERA; r.current = n->b("current"); }
  }
  if (rc->tver != n->tver) { rc->local = rc->spatial ? n->local() : mat4(); rc->tver = n->tver; }
  uint64_t fno = meshes::frameNo(); if (rc->mesh) { rc->mesh->lastUse = fno; for (int l = 0; l < rc->nLod; l++) rc->lods[l]->lastUse = fno; }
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
  e.glow = w->b("glow_enabled"); e.glowIntensity = w->f("glow_intensity"); e.glowThreshold = w->f("glow_hdr_threshold");
  e.fog = w->b("fog_enabled"); e.fogColor = lin3(w->c("fog_light_color")); e.fogDensity = w->f("fog_density"); e.fogSunScatter = w->f("fog_sun_scatter");
  e.fogHeight = w->f("fog_height"); e.fogHeightDensity = w->f("fog_height_density");
  e.adjust = w->b("adjustment_enabled"); e.bright = w->f("adjustment_brightness"); e.contrast = w->f("adjustment_contrast"); e.satur = w->f("adjustment_saturation");
  e.vignette = w->f("vignette");
  e.volumetric = w->b("volumetric_fog_enabled"); e.volDensity = w->f("volumetric_fog_density"); e.volAnisotropy = w->f("volumetric_fog_anisotropy");
  e.volLength = w->f("volumetric_fog_length"); e.volIntensity = w->f("volumetric_fog_intensity");
  e.contactShadows = w->b("contact_shadows"); e.chromatic = w->f("chromatic_aberration"); e.grain = w->f("film_grain"); e.sharpen = w->f("sharpen");
  e.motionBlur = w->f("motion_blur"); e.dof = w->b("dof_enabled"); e.dofFocus = w->f("dof_focus_distance"); e.dofAperture = w->f("dof_blur_amount");
  e.ssil = w->b("ssil_enabled"); e.ssilIntensity = w->f("ssil_intensity");
  e.clouds = w->b("clouds_enabled"); e.cloudCover = w->f("clouds_coverage"); e.cloudDensity = w->f("clouds_density"); e.cloudHeight = w->f("clouds_height");
  e.cloudThick = w->f("clouds_thickness"); e.cloudWind = w->f("clouds_wind_speed"); e.cloudWindDir = w->f("clouds_wind_direction"); e.cloudShadows = w->b("clouds_shadows");
  return e;
}

static void walk(Node* n, const mat4& parentG, bool parentSpatial, Frame& F) {
  if (n->freed) return;
  RC& rc = rcOf(n);
  bool sp = rc.spatial; if (!rc.visible) return;
  mat4 G = sp ? (parentSpatial ? parentG * rc.local : rc.local) : parentG;
  switch (rc.kind) {
    case RC::MESH: case RC::MODEL: {
      mat4 prev = n->hasPrev ? n->prevGlobal : G;
      if (rc.kind == RC::MODEL) {
        if (auto md = rc.model) {
          for (size_t ni = 0; ni < md->nodes.size(); ni++) { const auto& nd = md->nodes[ni]; if (nd.mesh < 0) continue;
            for (int pi : md->meshPrims[nd.mesh]) { const Prim& P = md->prims[pi]; rnd::Draw d; d.buf = P.buf; d.vOff = P.vOff; d.iOff = P.iOff; d.count = (uint32_t)P.count;
              d.M = G * md->restGlobal[ni]; d.prevM = prev * md->restGlobal[ni];
              if (rc.own || P.mat < 0 || P.mat >= (int)md->mats.size()) d.mat = rc.mat;
              else { const Material& mm = md->mats[P.mat]; rnd::Material r; r.albedo = mm.baseColor; r.tAlb = mm.albedo; r.tNrm = mm.normal; r.tORM = mm.mr;
                r.rough = mm.rough; r.metal = mm.metal; r.normalScale = mm.normalScale; r.aoK = 0; r.emission = mm.emissiveF; r.tEm = mm.emissive;
                r.flags = mm.blend ? 16 : mm.mask ? 1 : 0; r.kind = mm.kind == 5 ? 1 : 0; r.refract = mm.kind == 5 ? .5f : 0.f; if (mm.kind == 5) r.flags = 16; r.alphaCut = mm.alphaCut; r.doubleSided = mm.doubleSided; d.mat = r; }
              d.castShadow = rc.castShadow; d.box = xformBox(P.box, d.M); F.draws.push_back(d); F.drawNodes.push_back(n); }
          }
        }
      } else if (GpuMesh* g = rc.mesh) {
        rnd::Draw d; d.buf = g->buf.buf; d.vOff = 0; d.iOff = g->iOff; d.count = g->count; d.M = G; d.prevM = prev; d.mat = rc.mat;
        d.castShadow = rc.castShadow; d.closed = rc.closed; d.box = xformBox(g->box, G);
        for (int l = 0; l < rc.nLod; l++) { d.lod[l] = {rc.lods[l]->buf.buf, 0, rc.lods[l]->iOff, rc.lods[l]->count}; } d.nLod = rc.nLod;
        F.draws.push_back(d); F.drawNodes.push_back(n);
      }
      n->prevGlobal = G; n->hasPrev = true; break; }
    case RC::PARTICLES: particles::draws(n, G, F); break;
    case RC::SUN: if (!F.hasSun) { F.hasSun = true; F.sun = rc.sun; F.sun.dir = normalize(G.col(2)); } break;
    case RC::LAMP: { rnd::Light L = rc.light; L.pos = G.pos(); L.dir = normalize(-G.col(2)); F.lights.push_back(L); break; }
    case RC::ENV: if (!F.hasEnv) { F.hasEnv = true; F.env = rc.env; } break;
    case RC::CAMERA: if (!F.firstCamera) F.firstCamera = n; if (!F.camera && rc.current) F.camera = n; break;
    default: break;
  }
  for (size_t i = 0; i < n->children.size(); i++) walk(n->children[i].get(), G, sp || parentSpatial, F);
}
void collect(Node* root, Frame& F, const Preview* pv) {
  // память векторов сохраняется между кадрами
  F.draws.clear(); F.drawNodes.clear(); F.lights.clear(); F.sun = rnd::Sun(); F.env = rnd::Env(); F.hasSun = F.hasEnv = false; F.camera = F.firstCamera = nullptr;
  if (!root) return;
  walk(root, mat4(), false, F);
  if (!F.camera) F.camera = F.firstCamera;
  if (pv) {
    if (!F.hasSun && pv->sun) { F.sun.on = true; float alt = pv->sunAlt * PI / 180, az = pv->sunAz * PI / 180;   // солнце предпросмотра
      F.sun.dir = normalize(vec3(std::cos(alt) * std::sin(az), std::sin(alt), std::cos(alt) * std::cos(az))); F.sun.energy = pv->sunEnergy; F.sun.color = pv->sunColor; F.sun.shadows = pv->sunShadows; F.sun.maxDist = pv->shadowDist; }
    if (!F.hasEnv && pv->env) { F.env = rnd::Env(); F.env.bg = pv->sky; F.env.tonemap = pv->tonemap; F.env.exposure = pv->exposure; F.env.glow = pv->glow; F.env.ssao = pv->ssao; F.env.ssr = pv->ssr; F.env.white = pv->white;
      F.env.fog = pv->fog; F.env.fogDensity = pv->fogDensity; F.env.autoExposure = pv->autoExposure; F.env.volumetric = pv->volumetric; F.env.clouds = pv->clouds; F.env.ssil = pv->ssil;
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
