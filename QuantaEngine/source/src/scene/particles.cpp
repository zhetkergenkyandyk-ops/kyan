#include "particles.h"
#include "../render/mesh.h"
#include <unordered_map>
#include <algorithm>
#include <cmath>

namespace particles {
struct P { vec3 pos, vel; float age = 0, life = 1; };
struct Em { std::vector<P> ps; float acc = 0, time = 0; uint32_t seed = 12345; bool done = false; int emitted = 0; };
static std::unordered_map<uint64_t, Em> s_em;
static float rnd(Em& e) { e.seed = e.seed * 1664525u + 1013904223u; return (e.seed >> 8) * (1.f / 16777216.f); }

static void spawn(Node* n, Em& e, const mat4& G) {
  P p; float r1 = rnd(e), r2 = rnd(e), r3 = rnd(e);
  vec3 lp{0, 0, 0}; int sh = n->i("emission_shape"); float rad = n->f("emission_radius");
  if (sh == 1) { vec3 d = normalize(vec3(r1 * 2 - 1, r2 * 2 - 1, r3 * 2 - 1) + vec3(1e-4f, 0, 0)); lp = d * (rad * std::cbrt(rnd(e))); }
  else if (sh == 2) { vec3 b = n->v3("emission_box"); lp = {(r1 - .5f) * b.x, (r2 - .5f) * b.y, (r3 - .5f) * b.z}; }
  else if (sh == 3) { float a = r1 * 6.2831853f; lp = {std::cos(a) * rad, 0, std::sin(a) * rad}; }
  p.pos = G.pos() + G.col(0) * lp.x + G.col(1) * lp.y + G.col(2) * lp.z;
  // направление в пределах конуса разброса
  vec3 dir = n->v3("direction"); if (length(dir) < 1e-5f) dir = {0, 1, 0}; dir = normalize(G.col(0) * dir.x + G.col(1) * dir.y + G.col(2) * dir.z);
  float spread = n->f("spread"); float ct = 1 - rnd(e) * (1 - std::cos(spread)), st = std::sqrt(std::max(0.f, 1 - ct * ct)), ph = rnd(e) * 6.2831853f;
  vec3 up = std::fabs(dir.y) < .99f ? vec3(0, 1, 0) : vec3(1, 0, 0); vec3 t1 = normalize(cross(up, dir)), t2 = cross(dir, t1);
  vec3 d = dir * ct + t1 * (st * std::cos(ph)) + t2 * (st * std::sin(ph));
  float vmin = n->f("initial_velocity_min"), vmax = std::max(vmin, n->f("initial_velocity_max"));
  p.vel = d * (vmin + (vmax - vmin) * rnd(e));
  p.life = n->f("lifetime") * (1 - n->f("randomness") * rnd(e)); if (p.life <= 0) p.life = .01f;
  e.ps.push_back(p); e.emitted++;
}
static void stepOne(Node* n, float dt) {
  Em& e = s_em[n->id]; if (e.seed == 12345) e.seed = (uint32_t)(n->id * 2654435761u) | 1;
  mat4 G = n->global(); int amount = std::max(1, n->i("amount")); float life = std::max(.01f, n->f("lifetime"));
  bool emitting = n->b("emitting") && !e.done;
  if (emitting) {
    float expl = n->f("explosiveness");
    if (expl >= .999f) { if (e.time <= 0 || e.acc >= life) { for (int i = 0; i < amount && (int)e.ps.size() < amount * 2; i++) spawn(n, e, G); e.acc = 0; if (n->b("one_shot")) e.done = true; } e.acc += dt; }
    else { float rate = amount / life * (1 + expl * 3); e.acc += dt * rate;
      while (e.acc >= 1 && (int)e.ps.size() < amount + 4) { spawn(n, e, G); e.acc -= 1; if (n->b("one_shot") && e.emitted >= amount) { e.done = true; break; } }
      if (e.acc > 4) e.acc = 0; }
  }
  e.time += dt;
  vec3 g = n->v3("gravity"); float damp = n->f("damping");
  for (auto& p : e.ps) { p.age += dt; p.vel = p.vel + g * dt; if (damp > 0) p.vel = p.vel * std::max(0.f, 1 - damp * dt); p.pos = p.pos + p.vel * dt; }
  e.ps.erase(std::remove_if(e.ps.begin(), e.ps.end(), [](const P& p) { return p.age >= p.life; }), e.ps.end());
}
void step(Node* root, float dt) {
  if (!root || dt <= 0) return;
  root->walk([&](Node* q) { if (q->type == "CPUParticles3D" && !q->freed) stepOne(q, std::min(dt, .1f)); });
}
void restart(Node* n) { s_em.erase(n->id); }
int alive(Node* n) { auto it = s_em.find(n->id); return it == s_em.end() ? 0 : (int)it->second.ps.size(); }
void draws(Node* n, const mat4& G, world::Frame& F) {
  (void)G; auto it = s_em.find(n->id); if (it == s_em.end() || it->second.ps.empty()) return;
  bool sph = n->i("particle_mesh") == 1;
  GpuMesh* m = sph ? meshes::get("pt_sphere", [] { return meshes::sphere(.5f, 1, 10, 6); }) : meshes::get("pt_box", [] { return meshes::box({1, 1, 1}); });
  if (!m) return;
  vec4 c0 = n->c("color_start"), c1 = n->c("color_end"); float s0 = n->f("scale_start"), s1 = n->f("scale_end"), en = n->f("emission_energy"); bool sh = n->b("cast_shadow");
  auto lin = [](float x) { return std::pow(std::max(x, 0.f), 2.2f); };
  size_t np = it->second.ps.size(); F.draws.reserve(F.draws.size() + np); F.drawNodes.reserve(F.drawNodes.size() + np);
  for (auto& p : it->second.ps) {
    float t = clampf(p.age / p.life, 0, 1); float sc = s0 + (s1 - s0) * t; if (sc <= 1e-4f) continue;
    vec4 c{c0.x + (c1.x - c0.x) * t, c0.y + (c1.y - c0.y) * t, c0.z + (c1.z - c0.z) * t, 1};
    rnd::Draw d; d.buf = m->buf.buf; d.vOff = 0; d.iOff = m->iOff; d.count = m->count;
    mat4 M; M.m[0] = M.m[5] = M.m[10] = sc; M.m[12] = p.pos.x; M.m[13] = p.pos.y; M.m[14] = p.pos.z; d.M = M;
    mat4 PM = M; vec3 pp = p.pos - p.vel * (1 / 60.f); PM.m[12] = pp.x; PM.m[13] = pp.y; PM.m[14] = pp.z; d.prevM = PM;
    d.mat.albedo = {lin(c.x), lin(c.y), lin(c.z), 1}; d.mat.rough = .6f; d.mat.emission = vec3(lin(c.x), lin(c.y), lin(c.z)) * en;
    d.castShadow = sh; d.closed = true; d.box = {p.pos - vec3(sc), p.pos + vec3(sc)};
    F.draws.push_back(d); F.drawNodes.push_back(n);
  }
}
}
