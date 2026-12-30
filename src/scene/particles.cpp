#include "particles.h"
#include "../render/mesh.h"
#include <unordered_map>
#include <algorithm>
#include <cmath>

namespace particles {
float amountScale = 1;
struct P { vec3 pos, vel; float age = 0, life = 1; };
struct Em { std::vector<P> ps; float acc = 0, time = 0, lastDt = 0; uint32_t seed = 12345; bool done = false; int emitted = 0; };   // lastDt — шаг последнего кадра (векторы движения)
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
  mat4 G = n->global(); int amount = std::max(1, (int)std::lround(n->i("amount") * amountScale)); float life = std::max(.01f, n->f("lifetime"));
  bool emitting = n->b("emitting") && !e.done;
  if (emitting) {
    float expl = n->f("explosiveness");
    if (expl >= .999f) { if (e.time <= 0 || e.acc >= life) { for (int i = 0; i < amount && (int)e.ps.size() < amount * 2; i++) spawn(n, e, G); e.acc = 0; if (n->b("one_shot")) e.done = true; } e.acc += dt; }
    else { float rate = amount / life * (1 + expl * 3); e.acc += dt * rate;
      while (e.acc >= 1 && (int)e.ps.size() < amount + 4) { spawn(n, e, G); e.acc -= 1; if (n->b("one_shot") && e.emitted >= amount) { e.done = true; break; } }
      if (e.acc > 4) e.acc = 0; }
  }
  e.time += dt; e.lastDt = dt;
  vec3 g = n->v3("gravity"); float damp = n->f("damping");
  for (auto& p : e.ps) { p.age += dt; p.vel = p.vel + g * dt; if (damp > 0) p.vel = p.vel * std::max(0.f, 1 - damp * dt); p.pos = p.pos + p.vel * dt; }
  e.ps.erase(std::remove_if(e.ps.begin(), e.ps.end(), [](const P& p) { return p.age >= p.life; }), e.ps.end());
}
// ---- GPUParticles3D: часы испускателя (сами частицы — на видеокарте) ----
// Часы испускания идут, только пока испускатель включён (однократный выброс случается при включении, даже если оно позже начала);
// шаг движения — всегда (уже рождённые долетают). Часы — в double и отсчитываются от начала цикла: точность не падает за часы игры.
struct GClock { double t = -1e-3; float dt = 0; uint32_t step = 0, gen = 1; mat4 M, prevM; bool hasM = false; uint64_t seen = 0; double motion = 0; };
static std::unordered_map<uint64_t, GClock> s_gc;   // по Node::serial: у копии сцены в игре — свои часы
static uint64_t s_gcTick = 0;
static void stepClock(Node* n, float dt) {
  GClock& k = s_gc[n->serial]; k.seen = s_gcTick;
  float sdt = std::max(dt * n->f("speed_scale"), 0.f);
  mat4 G = n->global();
  if (!k.hasM) { k.M = k.prevM = G; k.hasM = true; } else { k.prevM = k.M; k.M = G; }
  if (sdt <= 0) return;   // остановлено — видеокарта не делает шаг, частицы стоят
  if (n->b("emitting")) k.t += sdt;
  k.dt = sdt; k.motion += sdt; k.step++;
}
void tick() {
  if ((++s_gcTick & 255) == 0) for (auto it = s_gc.begin(); it != s_gc.end();) if (it->second.seen + 600 < s_gcTick) it = s_gc.erase(it); else ++it;
}
void advance(Node* n, double dt) {
  if (dt <= 0) return; if (n->type == "GPUParticles3D") { stepClock(n, (float)std::min(dt, .1)); return; }
  if (dt <= .1) { stepOne(n, (float)dt); return; }
  // долго не считались: живы только рождённые за последнюю жизнь частицы — её и проигрываем, шагами покрупнее
  const float life = std::max(.01f, n->f("lifetime")); Em& e = s_em[n->id]; const double span = std::min(dt, (double)life * (n->b("one_shot") ? 3 : 1));
  if (dt > span) e.ps.clear(), e.time += (float)(dt - span);
  const int k = clampi((int)std::ceil(span * 30), 1, 90); for (int i = 0; i < k; i++) stepOne(n, (float)(span / k));
}
void step(Node* root, float dt) {
  if (!root || dt <= 0) return;
  tick();
  root->walk([&](Node* q) { if (q->freed) return; if (q->type == "CPUParticles3D") stepOne(q, std::min(dt, .1f)); else if (q->type == "GPUParticles3D") stepClock(q, std::min(dt, .1f)); });
}
void restart(Node* n) {
  s_em.erase(n->id);
  auto it = s_gc.find(n->serial); if (it != s_gc.end()) { uint32_t g = it->second.gen + 1; it->second = GClock(); it->second.gen = g; }
}
int alive(Node* n) {
  if (n->type == "GPUParticles3D") { auto it = s_gc.find(n->serial); return it == s_gc.end() ? 0 : std::max(rnd::particleCount(n->serial), 0); }
  auto it = s_em.find(n->id); return it == s_em.end() ? 0 : (int)it->second.ps.size();
}
void emitter(Node* n, const mat4& G, world::Frame& F) {
  auto lin = [](float x) { return std::pow(std::max(x, 0.f), 2.2f); };
  auto it = s_gc.find(n->serial); GClock* k = it == s_gc.end() ? nullptr : &it->second;
  rnd::Emitter e; e.key = n->serial; e.amount = (uint32_t)std::max((int)std::lround(n->i("amount") * amountScale), 1);
  e.lifetime = std::max(n->f("lifetime"), .01f);
  // часы: номер цикла начала шага и время от его начала (так float хватает надолго)
  double t1 = k ? k->t : -1e-3, t0 = k ? t1 - (n->b("emitting") ? (double)k->dt : 0.0) : t1;
  if (k && k->step == 0) t0 = t1;
  double cyc = std::floor(t0 / e.lifetime); e.cycle = (int)std::max(std::min(cyc, 2e9), -2e9);
  e.t0 = (float)(t0 - cyc * e.lifetime); e.t1 = (float)(t1 - cyc * e.lifetime); e.dt = k ? k->dt : 0; e.time = k ? (float)std::fmod(k->motion, 3600.0) : 0;
  e.step = k ? k->step : 0; e.gen = k ? k->gen : 1;
  e.M = k ? k->M : G; e.prevM = k ? k->prevM : G;
  e.emitting = n->b("emitting"); e.oneShot = n->b("one_shot"); e.lifeRand = n->f("randomness"); e.explosiveness = n->f("explosiveness");
  e.shape = n->i("emission_shape"); e.radius = n->f("emission_radius"); e.box = n->v3("emission_box");
  e.dir = n->v3("direction"); e.spread = n->f("spread"); e.vmin = n->f("initial_velocity_min"); e.vmax = std::max(e.vmin, n->f("initial_velocity_max"));
  e.gravity = n->v3("gravity"); e.damping = n->f("damping"); e.turbulence = n->f("turbulence"); e.turbScale = 1.f / std::max(n->f("turbulence_size"), .01f);
  e.collide = n->b("collide_floor"); e.floorY = n->f("floor_height"); e.bounce = n->f("bounce"); e.friction = n->f("friction");
  e.mode = std::min(std::max(n->i("draw_mode"), 0), 3);
  e.scale0 = n->f("scale_start"); e.scale1 = n->f("scale_end"); e.sizeRand = n->f("size_randomness");
  vec4 c0 = n->c("color_start"), c1 = n->c("color_end");
  e.col0 = {lin(c0.x), lin(c0.y), lin(c0.z), c0.w}; e.col1 = {lin(c1.x), lin(c1.y), lin(c1.z), c1.w};
  e.emission = n->f("emission_energy"); e.lit = n->b("lit"); e.softness = n->f("softness"); e.stretch = n->f("stretch"); e.spin = n->f("spin");
  std::string tex = n->s("texture"); e.tex = tex.empty() || e.mode >= 2 ? 0 : world::texture(tex, true);
  e.seed = (uint32_t)(n->id * 2654435761u) | 1u;
  // где могут оказаться частицы: испускатель ± размер формы + путь за жизнь (скорость, гравитация, вихри) + размер частицы
  vec3 o = G.pos(); float sc = std::max(std::max(length(G.col(0)), length(G.col(1))), length(G.col(2)));
  float shapeR = e.shape == 2 ? length(e.box) * .5f : e.shape == 0 ? 0.f : e.radius;
  float L = e.lifetime, reach = shapeR * sc + e.vmax * L + .5f * length(e.gravity) * L * L + e.turbulence * L * L * .5f + std::max(e.scale0, e.scale1) + e.stretch * e.vmax;
  if (k) { vec3 pm = k->prevM.pos(); o = (o + pm) * .5f; reach += length(G.pos() - pm) * .5f; }
  reach = std::min(reach, 1e5f); e.bounds = {o - vec3(reach), o + vec3(reach)};
  if (e.collide) e.bounds.lo.y = std::max(e.bounds.lo.y, e.floorY - std::max(e.scale0, e.scale1));
  if (e.mode >= 2) {
    GpuMesh* m = e.mode == 2 ? meshes::get("pt_sphere", [] { return meshes::sphere(.5f, 1, 10, 6); }) : meshes::get("pt_box", [] { return meshes::box({1, 1, 1}); });
    if (m) e.mesh = {m->buf.buf, 0, m->iOff, m->count};
  }
  // «заместитель» в списке рисунков: без геометрии, несёт материал частиц-сеток и номер для выбора мышью
  rnd::Draw d; d.count = 0; d.buf = e.mesh.buf; d.M = G; d.prevM = G; d.box = e.bounds; d.castShadow = false;
  d.mat.albedo = {1, 1, 1, 1}; d.mat.rough = .6f; d.mat.emission = vec3(e.emission, e.emission, e.emission); d.mat.flags = 256;
  e.draw = (int)F.draws.size(); F.draws.push_back(d); F.drawNodes.push_back(n);
  F.emitters.push_back(e);
}
void draws(Node* n, const mat4& G, world::Frame& F) {
  (void)G; auto it = s_em.find(n->id); if (it == s_em.end() || it->second.ps.empty()) return;
  bool sph = n->i("particle_mesh") == 1;
  GpuMesh* m = sph ? meshes::get("pt_sphere", [] { return meshes::sphere(.5f, 1, 10, 6); }) : meshes::get("pt_box", [] { return meshes::box({1, 1, 1}); });
  if (!m) return;
  vec4 c0 = n->c("color_start"), c1 = n->c("color_end"); float s0 = n->f("scale_start"), s1 = n->f("scale_end"), en = n->f("emission_energy"); bool sh = n->b("cast_shadow");
  auto lin = [](float x) { return std::pow(std::max(x, 0.f), 2.2f); };
  size_t np = it->second.ps.size(); F.draws.reserve(F.draws.size() + np); F.drawNodes.reserve(F.drawNodes.size() + np);
  const float stepDt = it->second.lastDt;   // где частица была кадр назад — по настоящему шагу, а не по 1/60 с (TAA и размытие движения при любой частоте кадров)
  for (auto& p : it->second.ps) {
    float t = clampf(p.age / p.life, 0, 1); float sc = s0 + (s1 - s0) * t; if (sc <= 1e-4f) continue;
    vec4 c{c0.x + (c1.x - c0.x) * t, c0.y + (c1.y - c0.y) * t, c0.z + (c1.z - c0.z) * t, 1};
    rnd::Draw d; d.buf = m->buf.buf; d.vOff = 0; d.iOff = m->iOff; d.count = m->count;
    mat4 M; M.m[0] = M.m[5] = M.m[10] = sc; M.m[12] = p.pos.x; M.m[13] = p.pos.y; M.m[14] = p.pos.z; d.M = M;
    mat4 PM = M; vec3 pp = p.pos - p.vel * stepDt; PM.m[12] = pp.x; PM.m[13] = pp.y; PM.m[14] = pp.z; d.prevM = PM;
    d.mat.albedo = {lin(c.x), lin(c.y), lin(c.z), 1}; d.mat.rough = .6f; d.mat.emission = vec3(lin(c.x), lin(c.y), lin(c.z)) * en;
    d.castShadow = sh; d.closed = true; d.box = {p.pos - vec3(sc), p.pos + vec3(sc)};
    F.draws.push_back(d); F.drawNodes.push_back(n);
  }
}
}
