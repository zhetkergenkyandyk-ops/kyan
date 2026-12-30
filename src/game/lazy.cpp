#include "lazy.h"
#include "lua_api.h"
#include "runtime.h"
#include "../core/util.h"
#include <algorithm>
#include <cmath>

namespace lazy {
using namespace beh; using game::Runtime;
static const double NEVER = 1e30;
static Runtime* s_R = nullptr;   // чья группа спит: узел, который меняют, сам этого не знает
static bool frameTime(Kind k) { return k == FLICKER || k == ANIM || k == PARTICLES || k == OVERTIME || k == SCRIPT; }
static double now(Runtime& R, Kind k) { return frameTime(k) ? R.beh.frameT : R.beh.physT; }
static Node* mover(Node* n, Kind k) {   // кого двигает (или освещает) поведение
  switch (k) { case ROTATOR: case OSCILLATOR: case FLICKER: case OVERTIME: case FOLLOW: case LOOKAT: case CONTROLLER: case VEHICLE: return n->parent; case ANIM: return anim::rootOf(n);
    case CHARACTER: return n->parent && n->parent->is("CharacterBody3D") ? n->parent : n; case SCRIPT: return n->spatial() ? n : n->parent; default: return n; }
}
void enter(Runtime& R, Node* n, Kind k) {
  s_R = &R; Node::disturbed = [](Node* q) { if (s_R) wake(*s_R, q); };
  if (Node* m = mover(n, k)) if (k < LAZY || k == FOLLOW || k == LOOKAT || k == CONTROLLER) m->movable = true;
}
Node* camera(Runtime& R) {
  Node* first = nullptr; auto& C = R.beh.lazy.cams;
  for (size_t i = 0; i < C.size();) { auto it = R.nodes.find(C[i]); if (it == R.nodes.end()) { C.erase(C.begin() + i); continue; } Node* c = it->second; i++; if (!c->inTree || c->freed) continue; if (c->b("current")) return c; if (!first) first = c; }
  return first;
}
// ---------------- что видно ----------------
enum See { HIDDEN, TINY, SEEN };
struct Eye { vec4 pl[5]; vec3 pos, sweep; float margin, near, tiny = 0; bool ok = false;   // tiny — радиус на метр расстояния, при котором объект ещё «крошечный»
  See sees(vec3 c, float r) const {
    const vec3 d = c - pos; const float R = r + near, l2 = dot(d, d); if (l2 < R * R) return SEEN;
    for (const vec4& p : pl) { const vec3 n = p.xyz(); if (dot(n, c) + p.w + std::max(dot(n, sweep), 0.f) < -(r + margin)) return HIDDEN; }
    return r * r < l2 * tiny * tiny ? TINY : SEEN; }
};
static Eye eyeOf(Runtime& R) {
  Eye e; Node* c = camera(R); if (!c) return e; rnd::Camera cam; const float asp = R.vpSize.x / std::max(R.vpSize.y, 1.f); game::cameraFromNode(c, c->global(), asp, cam);
  const mat4 V = cam.view, M = rnd::projection(cam, asp) * V; auto row = [&](const mat4& m, int i) { return vec4(m(i, 0), m(i, 1), m(i, 2), m(i, 3)); }; const vec4 w = row(M, 3), x = row(M, 0), y = row(M, 1);
  e.pl[0] = w + x; e.pl[1] = w + x * -1.f; e.pl[2] = w + y; e.pl[3] = w + y * -1.f; e.pl[4] = row(V, 2) * -1.f; for (vec4& p : e.pl) p = p * (1 / std::max(length(p.xyz()), 1e-9f));
  e.pos = cam.pos; e.margin = R.cfg.lazy.margin; e.near = R.cfg.lazy.near; e.ok = true;
  if (!cam.ortho) e.tiny = R.cfg.lazy.tiny / std::max(R.vpSize.y * std::fabs(rnd::projection(cam, asp).m[5]), 1.f);   // весь размах движений — tiny точек
  if (R.frame.hasSun && R.frame.sun.on && R.frame.sun.shadows) e.sweep = normalize(R.frame.sun.dir) * -std::min(R.cfg.lazy.shadow, R.frame.sun.maxDist);   // тень тянется от солнца: объект за кадром, а тень — в кадре
  return e;
}
// ---------------- где группа может оказаться ----------------
struct Motion { Node* n; AABB at; bool turns = false; float grow = 1; };
struct Plan { std::vector<Part> parts; std::vector<Motion> moves; bool ok = true, roams = false, script = false; float speed = 0;
  Motion& of(Node* n) { for (Motion& m : moves) if (m.n == n) return m; moves.push_back({n, {}, false, 1}); moves.back().at.add(n->v3("position")); return moves.back(); } };
static float maxAbs(vec3 v) { return std::max({std::fabs(v.x), std::fabs(v.y), std::fabs(v.z)}); }
static bool blocks(const Node* n) {   // с этим внутри группа не спит
  static const char* k[] = {"CollisionObject3D", "Joint3D", "Fluid3D", "RayCast3D", "AudioStreamPlayer3D", "Camera3D", "VehicleWheel3D", "DirectionalLight3D", "WorldEnvironment", "Terrain3D"};
  for (const char* t : k) if (n->is(t)) return true; return false;
}
static bool allowed(Runtime& R, const Node* n, Kind k) {
  const Config& c = R.cfg.lazy; if (n->i("offscreen") == 1) return false;
  return k < LAZY && (k != PARTICLES || c.particles) && (k != CHARACTER || c.characters) && (k != FLICKER || c.lights) && (k != SCRIPT || c.scripts) && (k != ANIM || c.animations);
}
static void describe(Runtime& R, Node* root, Node* n, St& s, Kind k, Plan& P) {
  Node* m = mover(n, k); if (!m) return; const float A = R.cfg.lazy.ahead;
  if (k == ROTATOR) P.of(m).turns = true;
  else if (k == OSCILLATOR && s.init) { Motion& M = P.of(m); M.at.add(s.basePos); M.at.add(s.basePos + n->v3("offset")); if (maxAbs(n->v3("rotation_offset")) > 0) M.turns = true; const vec3 b = s.baseScale + n->v3("scale_offset"), c = m->v3("scale"); M.grow = std::max({1.f, maxAbs(b) / std::max(maxAbs(c), 1e-4f), maxAbs(s.baseScale) / std::max(maxAbs(c), 1e-4f)}); }
  else if (k == OVERTIME && s.init) { Motion& M = P.of(m); const int w = n->i("what"); if (w == 0) M.grow = maxAbs(s.baseScale) * std::max(n->f("from"), n->f("to")) / std::max(maxAbs(m->v3("scale")), 1e-4f); else if (w == 1) { M.at.add(s.basePos); M.at.add(s.basePos + n->v3("amount")); } else if (w == 2) M.turns = true; }
  else if (k == PATH) { Motion& M = P.of(n); M.turns = true; const float v = std::fabs(n->f("speed")); if (n == root && s.pathLen > 4 * v * A) { P.roams = true; P.speed = v; } else for (vec3 p : s.pts) M.at.add(p); }
  else if (k == CHARACTER) { if (m != root || !strolls(n, s)) P.ok = false; P.roams = true; P.speed = std::max(n->f("run_speed"), n->f("walk_speed")); }
  else if (k == ANIM) for (auto& a : s.anims) if (a.name == s.anim) for (auto& t : a.tracks) {
    Node* q = anim::resolve(n, t.path); if (!q || !q->spatial() || (t.prop != "position" && t.prop != "rotation" && t.prop != "scale")) continue; bool in = false; for (Node* u = q; u; u = u->parent) in |= u == root; if (!in) { P.ok = false; return; }
    Motion& M = P.of(q); if (t.prop == "rotation") M.turns = true; for (auto& key : t.keys) if (t.prop == "position") M.at.add(key.v.v3()); else if (t.prop == "scale") M.grow = std::max(M.grow, maxAbs(key.v.v3()) / std::max(maxAbs(q->v3("scale")), 1e-4f)); }
}
static AABB span(Node* n, Plan& P) {   // коробка узла со всем содержимым и всеми их движениями — в осях родителя
  AABB b = world::localBox(n); auto ball = [&](float r) { b.add(vec3(-r)); b.add(vec3(r)); };
  if (n->is("OmniLight3D")) ball(n->f("omni_range")); else if (n->is("SpotLight3D")) ball(n->f("spot_range")); else if (n->is("RectLight3D")) ball(n->f("area_range"));
  else if (n->type == "CPUParticles3D" || n->type == "GPUParticles3D") { const float L = n->f("lifetime"); ball(n->f("emission_radius") + length(n->v3("emission_box")) + n->f("initial_velocity_max") * L + .5f * length(n->v3("gravity")) * L * L + 1); }
  for (auto& c : n->children) if (!c->freed && c->spatial()) { const AABB q = span(c.get(), P); b.add(q.lo); b.add(q.hi); }
  if (!b.valid()) b.add({0, 0, 0});
  mat4 L = n->local(); for (Motion& m : P.moves) if (m.n == n) {
    if (m.grow != 1 || m.turns) { const vec3 far{std::max(std::fabs(b.lo.x), std::fabs(b.hi.x)), std::max(std::fabs(b.lo.y), std::fabs(b.hi.y)), std::max(std::fabs(b.lo.z), std::fabs(b.hi.z))}; const float r = length(far) * maxAbs(n->v3("scale")) * m.grow;
      return {m.at.lo - vec3(r), m.at.hi + vec3(r)}; }
    L.m[12] = L.m[13] = L.m[14] = 0; AABB q; for (int i = 0; i < 8; i++) q.add(xformPoint(L, {i & 1 ? b.hi.x : b.lo.x, i & 2 ? b.hi.y : b.lo.y, i & 4 ? b.hi.z : b.lo.z})); return {q.lo + m.at.lo, q.hi + m.at.hi}; }
  AABB q; for (int i = 0; i < 8; i++) q.add(xformPoint(L, {i & 1 ? b.hi.x : b.lo.x, i & 2 ? b.hi.y : b.lo.y, i & 4 ? b.hi.z : b.lo.z})); return q;
}
static const Node* above(const Node* n) { return n->parent && n->parent->spatial() ? n->parent : nullptr; }
// область и время следующего пересчёта; для идущих далеко — куда успеют дойти за ahead секунд
static void place(Runtime& R, Group& g, Spot& s, const AABB* hull) {
  const Node* up = above(g.n); s.anchor = up; s.sig = 0; if (up) { up->globalRef(); s.sig = up->gcSig; }
  if (hull) { const mat4 G = up ? up->global() : mat4(); const vec3 c = (hull->lo + hull->hi) * .5f, e = (hull->hi - hull->lo) * .5f; const float k = std::max({length(G.col(0)), length(G.col(1)), length(G.col(2))}); s.c = xformPoint(G, c); s.r = length(e) * k; }
  s.due = NEVER; const double t = R.beh.frameT;
  if (g.tiny) s.due = t + 1 / std::max(R.cfg.lazy.rate, .1f);
  if (g.roams) { s.c = g.n->global().pos(); s.r = g.body; s.due = t + R.cfg.lazy.ahead; }
  for (Part& p : g.parts) { if (p.kind == SCRIPT) { const double d = lapi::sleepFor(&R, p.n); if (d > 0) s.due = std::min(s.due, t + d); continue; }
    const double e = beh::nextEvent(p.n, *p.s, p.kind); if (e < NEVER && (lapi::heard(&R, p.n) || (p.kind == OVERTIME && p.n->i("at_end")))) s.due = std::min(s.due, t + std::max(e - (now(R, p.kind) - p.at), 0.0)); }
}
// ---------------- сон ----------------
static bool trySleep(Runtime& R, Node* n, Kind k, const Eye& eye) {
  Node* root = mover(n, k); if (!root || !root->spatial() || root == R.scene.get()) return false;
  for (Node* q = root->parent; q && q != R.scene.get(); q = q->parent) if (q->movable || (q->is("CollisionObject3D") && (q->type != "StaticBody3D"))) root = q;
  if (root->lazy >= 0) return true;
  Plan P; std::vector<Node*> nested;
  root->walk([&](Node* q) { if (!P.ok || q->freed) return; if (q->lazy >= 0) nested.push_back(q);
    auto it = R.beh.st.find(q->id); if (it != R.beh.st.end()) { const Kind kk = R.beh.units[it->second.at].kind; if (kk == ONSCREEN || kk == GPARTICLES || kk == LIFETIME) return; if (!allowed(R, q, kk)) { P.ok = false; return; } P.parts.push_back({q->id, q, &it->second, kk, 0}); if (kk == SCRIPT) P.script = true; }
    if (blocks(q) && !(q->type != "RigidBody3D" && q->is("CollisionObject3D") && n->i("offscreen") == 2)) P.ok = false; });
  if (!P.ok || P.parts.empty()) return false; for (Node* q : nested) wake(R, q);
  for (Part& p : P.parts) { p.at = now(R, p.kind); describe(R, root, p.n, *p.s, p.kind, P); if (!P.ok) return false; }
  auto g = std::make_unique<Group>(); g->id = root->id; g->n = root; g->parts = std::move(P.parts); g->roams = P.roams; g->script = P.script;
  AABB hull = span(root, P); if (P.roams) { const vec3 at = root->v3("position"); g->body = length(vec3(std::max(at.x - hull.lo.x, hull.hi.x - at.x), std::max(at.y - hull.lo.y, hull.hi.y - at.y), std::max(at.z - hull.lo.z, hull.hi.z - at.z))) + P.speed * (R.cfg.lazy.ahead + .1f) + 1; }
  Spot s{}; place(R, *g, s, &hull); const See v = eye.sees(s.c, s.r); if (v == SEEN || (v == TINY && (P.roams || P.script)) || s.due - R.beh.frameT < .1) return false;
  if (v == TINY) g->tiny = true, place(R, *g, s, nullptr);
  State& Z = R.beh.lazy; root->lazy = (int)Z.groups.size(); root->dozing = true; for (Part& p : g->parts) { p.n->dozing = true; R.beh.units[p.s->at].doze = true; Z.asleep++; }
  Z.groups.push_back(std::move(g)); Z.spots.push_back(s); return true;
}
static void advance(Runtime& R, Group& g, bool waking) {
  if (g.busy) return; g.busy = true;
  for (size_t i = 0; i < g.parts.size(); i++) { Part& p = g.parts[i]; if (p.n->freed) continue; const double t = now(R, p.kind), dt = t - p.at; if (dt <= 0 || (!waking && !g.tiny && (p.kind == PARTICLES || p.kind == FLICKER || p.kind == SCRIPT))) continue;
    p.at = t; if (p.kind == SCRIPT) lapi::wakeCall(&R, p.n, dt); else beh::advance(R, p.n, *p.s, p.kind, dt); }
  g.busy = false;
}
static std::unique_ptr<Group> release(Runtime& R, int i) {   // вынуть из спящих, ничего не вычисляя
  State& Z = R.beh.lazy; std::unique_ptr<Group> g = std::move(Z.groups[i]); g->n->lazy = -1; g->n->dozing = false;
  for (Part& p : g->parts) { p.n->dozing = false; p.s->hidden = -1; R.beh.units[p.s->at].doze = false; Z.asleep--; }
  if (i + 1 < (int)Z.groups.size()) { Z.groups[i] = std::move(Z.groups.back()); Z.spots[i] = Z.spots.back(); Z.groups[i]->n->lazy = i; } Z.groups.pop_back(); Z.spots.pop_back(); return g;
}
static Node* groupOf(Node* n) { for (; n; n = n->parent) if (n->lazy >= 0) return n; return nullptr; }
void wake(Runtime& R, Node* n) {
  if (R.beh.lazy.groups.empty()) return; Node* q = groupOf(n); if (!q || R.beh.lazy.groups[q->lazy]->busy) return;
  auto g = release(R, q->lazy); R.beh.lazy.woken++; advance(R, *g, true);
}
void touch(Runtime& R, Node* n) {
  if (R.beh.lazy.groups.empty()) return; Node* q = groupOf(n); if (!q) return; Group& g = *R.beh.lazy.groups[q->lazy];
  if (g.script) wake(R, q); else advance(R, g, false);
}
void wakeAll(Runtime& R, Node* top) { if (R.beh.lazy.groups.empty()) return; wake(R, top); std::vector<Node*> l; top->walk([&](Node* q) { if (q->lazy >= 0) l.push_back(q); }); for (Node* q : l) wake(R, q); }
void forget(Runtime& R, Node* n) {
  if (n->lazy >= 0) release(R, n->lazy);                          // удаляется вся группа
  else if (n->dozing) if (Node* q = groupOf(n)) { Group& g = *R.beh.lazy.groups[q->lazy]; if (g.busy) { g.parts.erase(std::remove_if(g.parts.begin(), g.parts.end(), [&](Part& p) { return p.n == n; }), g.parts.end()); R.beh.lazy.asleep--; } else wake(R, q); }   // только её часть
}
void frame(Runtime& R) {
  State& Z = R.beh.lazy; auto& U = R.beh.units; Z.units = (int)U.size() - R.beh.holes; s_R = &R;
  const Eye eye = R.cfg.lazy.on ? eyeOf(R) : Eye(); if (!eye.ok) { while (!Z.groups.empty()) wake(R, Z.groups.back()->n); return; }
  const double t = R.beh.frameT; std::vector<uint64_t> call;
  auto stale = [](const Spot& s) { return s.anchor && s.anchor->gcSig != s.sig; };
  auto differs = [&](const Group& g, const Spot& s) { const See v = eye.sees(s.c, s.r); return v == SEEN || (v == TINY) != g.tiny; };
  for (size_t i = 0; i < Z.spots.size(); i++) { const Spot& s = Z.spots[i]; if (s.anchor) s.anchor->globalRef(); if (s.due <= t || stale(s) || differs(*Z.groups[i], s)) call.push_back(Z.groups[i]->id); }
  for (uint64_t id : call) { auto it = R.nodes.find(id); if (it == R.nodes.end() || it->second->lazy < 0) continue; Node* n = it->second; Spot& s = Z.spots[n->lazy]; Group& g = *Z.groups[n->lazy];
    if (stale(s) || g.script || eye.sees(s.c, s.r) == SEEN) { wake(R, n); continue; }
    if (differs(g, s)) { if (g.roams) { wake(R, n); continue; } g.tiny = !g.tiny; }
    advance(R, g, false); if (n->lazy < 0 || n->freed) continue;   // обработчик сигнала мог разбудить или удалить
    Spot& q = Z.spots[n->lazy]; place(R, *Z.groups[n->lazy], q, nullptr); if (differs(*Z.groups[n->lazy], q)) wake(R, n); }
  int left = R.cfg.lazy.perFrame;
  for (size_t i = R.frames % 8; i < U.size() && left > 0; i += 8) { const Unit u = U[i]; if (u.doze || !u.n || u.kind >= LAZY || !u.n->inTree || u.n->freed) continue;
    Node* m = mover(u.n, u.kind); St& s = *u.s; if (!m || !m->spatial()) continue;
    if (eye.sees(m->globalRef().pos(), 0) == SEEN) s.hidden = -1; else if (s.hidden < 0) s.hidden = t; else if (t - s.hidden >= R.cfg.lazy.delay) { left--; if (!trySleep(R, u.n, u.kind, eye)) s.hidden = t + 2; } }
}
}
