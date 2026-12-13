#include "behaviors.h"
#include "runtime.h"
#include "../scene/world.h"
#include "../core/util.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <sstream>

namespace beh {
using game::Runtime;

bool isBehavior(const Node* n) {
  static const char* k[] = {"Rotator3D", "Oscillator3D", "PathFollow3D", "Follow3D", "LookAt3D", "SpringArm3D", "RemoteTransform3D", "Lifetime",
                            "Spawner3D", "LightFlicker3D", "VisibleOnScreenNotifier3D", "ActionListener", "ConstantForce3D"};
  for (const char* t : k) if (n->type == t) return true;
  return false;
}
static Node* spatialParent(Node* n) { Node* p = n->parent; return p && p->spatial() ? p : nullptr; }

// ---------------- запуск: повторы, разбросы, образцы спавнеров ----------------
void prepare(Runtime& R, Node* top) {
  std::vector<Node*> list; top->walk([&](Node* q) { if (!q->freed) list.push_back(q); });
  for (Node* q : list) {
    if ((q->type == "Array3D" || q->type == "Scatter3D") && !q->b("expanded")) {
      // копии становятся настоящими детьми: у каждой своя физика, скрипты, сигналы; пути подключений не меняются (тот же родитель)
      std::vector<mat4> inst; world::copyLayout(q, R.scene ? R.scene.get() : top, inst);
      std::vector<std::unique_ptr<Node>> tmpl; while (!q->children.empty()) { auto c = q->children.back()->detach(); c->walk([&](Node* x) { R.nodes.erase(x->id); }); tmpl.insert(tmpl.begin(), std::move(c)); }
      for (size_t i = 0; i < inst.size(); i++) for (auto& t : tmpl) {
        auto c = cloneNode(t.get()); if (c->spatial()) c->setLocal(inst[i] * t->local());
        std::string nm = c->name; q->uniqueName(nm); c->name = nm; q->add(std::move(c)); }
      q->set("expanded", Var::Bool(true));
    }
  }
  for (Node* q : list) {
    if (q->type == "Spawner3D" && q->s("scene").empty() && !q->children.empty() && !R.beh.templates.count(q->id)) {
      auto c = q->children.front()->detach(); c->walk([&](Node* x) { R.nodes.erase(x->id); }); R.beh.templates[q->id] = std::move(c);
    }
  }
}
void enter(Runtime& R, Node* n) {
  if (!isBehavior(n)) return;
  if (std::find(R.beh.ids.begin(), R.beh.ids.end(), n->id) == R.beh.ids.end()) R.beh.ids.push_back(n->id);
  St& s = R.beh.st[n->id]; s = St();
  if (n->type == "Oscillator3D") { s.playing = n->b("active"); s.wait = n->f("delay"); }
  else if (n->type == "PathFollow3D" || n->type == "Rotator3D") s.playing = n->b("active");
  else if (n->type == "Spawner3D") { s.playing = n->b("active"); s.t = n->f("interval"); }   // первая партия — сразу
  else if (n->type == "Lifetime") s.playing = n->b("active");
}
void forget(Runtime& R, uint64_t id) {
  if (R.beh.st.erase(id)) R.beh.ids.erase(std::remove(R.beh.ids.begin(), R.beh.ids.end(), id), R.beh.ids.end());
  R.beh.templates.erase(id);
}
Node* findTarget(Runtime& R, Node* from, const std::string& path) {
  if (path.empty()) return nullptr;
  if (path[0] == '@') {   // первый объект группы
    std::string g = path.substr(1); Node* found = nullptr;
    if (R.scene) R.scene->walk([&](Node* q) { if (!found && !q->freed && std::find(q->groups.begin(), q->groups.end(), g) != q->groups.end()) found = q; });
    return found;
  }
  Node* t = from->find(path); return t && !t->freed ? t : nullptr;
}
static Node* target(Runtime& R, Node* n, St& s) {
  if (s.target) { auto it = R.nodes.find(s.target); if (it != R.nodes.end() && !it->second->freed && it->second->inTree) return it->second; s.target = 0; }
  Node* t = findTarget(R, n, n->s("target")); if (t) s.target = t->id; return t;
}

// ---------------- управление ----------------
void play(Runtime& R, Node* n, int dir) {
  auto it = R.beh.st.find(n->id); if (it == R.beh.st.end()) return; St& s = it->second;
  if (n->type == "Oscillator3D") {
    if (dir == 0) dir = s.t >= 1 ? -1 : s.t <= 0 ? 1 : -s.dir;
    s.dir = dir; s.playing = true; s.wait = 0; s.done = false;
  } else if (n->type == "PathFollow3D") { if (dir) s.dir = dir; s.playing = true; s.done = false; }
  else if (n->type == "Lifetime") { s.t = 0; s.done = false; s.playing = true; }
  else s.playing = true;
}
void stop(Runtime& R, Node* n) { auto it = R.beh.st.find(n->id); if (it != R.beh.st.end()) it->second.playing = false; }
bool isPlaying(Runtime& R, Node* n) { auto it = R.beh.st.find(n->id); return it != R.beh.st.end() && it->second.playing; }

// ---------------- шаг физики ----------------
static mat4 basisOf(const mat4& G) { mat4 B = G; for (int k = 0; k < 3; k++) { vec3 a = G.col(k); float l = length(a); if (l > 1e-8f) for (int i = 0; i < 3; i++) B.m[k * 4 + i] /= l; } B.m[12] = B.m[13] = B.m[14] = 0; return B; }
static vec3 scaleOf(const mat4& G) { return {length(G.col(0)), length(G.col(1)), length(G.col(2))}; }
static mat4 lookBasis(vec3 fwd) {   // −Z смотрит вдоль fwd
  vec3 z = -fwd; float l = length(z); z = l > 1e-6f ? z / l : vec3(0, 0, 1);
  vec3 up = std::fabs(z.y) > .999f ? vec3(0, 0, 1) : vec3(0, 1, 0); vec3 x = normalize(cross(up, z)), y = cross(z, x);
  mat4 B; for (int i = 0; i < 3; i++) { B.m[i] = x[i]; B.m[4 + i] = y[i]; B.m[8 + i] = z[i]; } return B;
}
static float ease(int mode, float t) { return mode == 0 || mode == 3 ? .5f - .5f * std::cos(t * PI) : t; }

static void oscillator(Runtime& R, Node* n, St& s, float h) {
  Node* p = spatialParent(n); if (!p) return;
  if (!s.init) { s.init = true; s.basePos = p->v3("position"); s.baseRot = p->v3("rotation"); s.baseScale = p->v3("scale"); }
  if (!s.playing) return;
  if (s.wait > 0) { s.wait -= h; return; }
  int mode = n->i("mode"); float dur = std::max(n->f("duration"), .001f);
  s.t += s.dir * h / dur;
  if (mode == 2) { if (s.t >= 1) { s.t -= std::floor(s.t); R.emitSignal(n, "reached_end"); s.wait = n->f("pause"); } }
  else if (s.t >= 1) { s.t = 1; R.emitSignal(n, "reached_end"); if (mode == 3) { s.playing = false; R.emitSignal(n, "finished"); } else { s.dir = -1; s.wait = n->f("pause"); } }
  else if (s.t <= 0) { s.t = 0; R.emitSignal(n, "reached_start"); if (mode == 3) { s.playing = false; R.emitSignal(n, "finished"); } else { s.dir = 1; s.wait = n->f("pause"); } }
  float f = ease(mode, (float)s.t);
  p->set("position", Var::Vec3(s.basePos + n->v3("offset") * f));
  vec3 ro = n->v3("rotation_offset"); if (ro.x != 0 || ro.y != 0 || ro.z != 0) p->set("rotation", Var::Vec3(s.baseRot + ro * (PI / 180 * f)));
  vec3 so = n->v3("scale_offset"); if (so.x != 0 || so.y != 0 || so.z != 0) p->set("scale", Var::Vec3(s.baseScale + so * f));
}
static void rotator(Node* n, St& s, float h) {
  Node* p = spatialParent(n); if (!p || !s.playing) return;
  vec3 w = n->v3("speed") * (PI / 180 * h); if (w.x == 0 && w.y == 0 && w.z == 0) return;
  vec3 pos, rot, scl; decompose(p->local(), pos, rot, scl); (void)rot;
  mat4 R0 = basisOf(p->local()), dR = rotY(w.y) * rotX(w.x) * rotZ(w.z);
  mat4 Rn = n->i("space") == 1 ? dR * R0 : R0 * dR;
  p->setLocal(translate(pos) * Rn * scale(scl));
}
// положение на ломаной по пройденному расстоянию; tan — направление
static bool alongPath(const std::vector<vec3>& pts, float d, vec3& pos, vec3& tan) {
  if (pts.empty()) return false; if (pts.size() == 1) { pos = pts[0]; tan = {0, 0, -1}; return true; }
  for (size_t i = 0; i + 1 < pts.size(); i++) { float L = length(pts[i + 1] - pts[i]);
    if (d <= L || i + 2 == pts.size()) { float t = L > 1e-6f ? clampf(d / L, 0, 1) : 0; pos = pts[i] + (pts[i + 1] - pts[i]) * t; tan = L > 1e-6f ? (pts[i + 1] - pts[i]) / L : vec3(0, 0, -1); return true; }
    d -= L; }
  return false;
}
static void pathFollow(Runtime& R, Node* n, St& s, float h) {
  Node* path = n->parent; if (!path || path->type != "Path3D") return;
  std::vector<vec3> pts; world::pathPoints(path, pts); if (pts.size() < 2) return;
  float total = 0; for (size_t i = 0; i + 1 < pts.size(); i++) total += length(pts[i + 1] - pts[i]); if (total < 1e-5f) return;
  float prog = n->f("progress");
  if (s.playing) {
    int lm = n->i("loop_mode"); prog += n->f("speed") * s.dir * h;
    if (lm == 0) { prog = std::fmod(prog, total); if (prog < 0) prog += total; }
    else if (lm == 1) { if (prog > total) { prog = 2 * total - prog; s.dir = -s.dir; } else if (prog < 0) { prog = -prog; s.dir = -s.dir; } }
    else if (prog >= total || prog <= 0) { prog = clampf(prog, 0, total); s.playing = false; R.emitSignal(n, "finished"); }
    n->set("progress", Var::Float(prog));
  }
  vec3 pos, tan; if (!alongPath(pts, clampf(prog, 0, total), pos, tan)) return;
  vec3 sc = n->v3("scale");
  if (n->b("rotate")) { if (n->f("speed") * s.dir < 0) tan = -tan; n->setLocal(translate(pos) * lookBasis(tan) * scale(sc)); }
  else n->set("position", Var::Vec3(pos));
}
static void constantForce(Runtime& R, Node* n, float h) {
  Node* p = n->parent; if (!p || !n->b("active")) return;
  vec3 f = n->v3("force"); if (n->b("local") && p->spatial()) f = xformDir(basisOf(p->global()), f);
  if (p->is("RigidBody3D")) { if (p->b("freeze")) return; p->set("linear_velocity", Var::Vec3(p->v3("linear_velocity") + f * (h / std::max(p->f("mass"), .001f)))); R.world.st(p).sleep = 0; }
  else if (p->is("CharacterBody3D")) p->set("velocity", Var::Vec3(p->v3("velocity") + f * h));
}
void physicsMove(Runtime& R, float h) {
  std::vector<uint64_t> ids = R.beh.ids;
  for (uint64_t id : ids) { auto it = R.nodes.find(id); if (it == R.nodes.end()) continue; Node* n = it->second; if (n->freed || !n->inTree) continue;
    St& s = R.beh.st[id];
    if (n->type == "Oscillator3D") oscillator(R, n, s, h);
    else if (n->type == "Rotator3D") rotator(n, s, h);
    else if (n->type == "PathFollow3D") pathFollow(R, n, s, h);
    else if (n->type == "ConstantForce3D") constantForce(R, n, h); }
}
static void follow(Runtime& R, Node* n, St& s, float h) {
  Node* p = spatialParent(n); if (!p || !n->b("active")) return; Node* t = target(R, n, s); if (!t || !t->spatial() || t == p) return;
  vec3 tp = t->global().pos(); mat4 G = p->global(); vec3 pos = G.pos();
  if (n->i("mode") == 0) {
    vec3 want = tp + n->v3("offset"); float k = n->f("smoothing"); vec3 np = k <= 0 ? want : pos + (want - pos) * (1 - std::exp(-k * h));
    mat4 B = n->b("look_at_target") && length(tp - np) > 1e-4f ? lookBasis(tp - np) : basisOf(G);
    p->setGlobal(translate(np) * B * scale(scaleOf(G)));
  } else {
    vec3 d = tp - pos; bool ch = p->is("CharacterBody3D"); if (ch) d.y = 0; float dist = length(d), sp = n->f("speed"), stopD = n->f("stop_distance");
    bool go = dist > stopD + 1e-3f; vec3 dir = dist > 1e-5f ? d / dist : vec3(0, 0, 0);
    if (!go && !s.reached) { s.reached = true; R.emitSignal(n, "reached"); } else if (go && dist > stopD + .5f) s.reached = false;
    if (ch) {
      vec3 v = p->v3("velocity"); v.x = go ? dir.x * sp : 0; v.z = go ? dir.z * sp : 0;
      if (!R.world.st(p).onFloor) v = v + R.world.gravity * h; else if (v.y < 0) v.y = 0;
      p->set("velocity", Var::Vec3(v)); R.world.moveAndSlide(p, h);
    } else if (go) { float step = std::min(sp * h, dist - stopD); p->setGlobalPos(pos + dir * step); }
    if (n->b("look_at_target") && dist > 1e-3f) { mat4 G2 = p->global(); vec3 f = d; if (ch) f.y = 0; if (length(f) > 1e-4f) p->setGlobal(translate(G2.pos()) * lookBasis(f) * scale(scaleOf(G2))); }
  }
}
static void lookAt(Runtime& R, Node* n, St& s, float h) {
  Node* p = spatialParent(n); if (!p || !n->b("active")) return; Node* t = target(R, n, s); if (!t || !t->spatial() || t == p) return;
  mat4 G = p->global(); vec3 pos = G.pos(), d = t->global().pos() - pos; if (n->b("only_y")) d.y = 0; if (length(d) < 1e-4f) return;
  vec3 want = normalize(d), cur = -normalize(G.col(2)); float k = n->f("turn_speed");
  vec3 f = k <= 0 ? want : normalize(cur + (want - cur) * (1 - std::exp(-k * h)));
  if (length(f) < 1e-4f) f = want;
  p->setGlobal(translate(pos) * lookBasis(f) * scale(scaleOf(G)));
}
static void springArm(Runtime& R, Node* n) {
  mat4 G = n->global(); vec3 from = G.pos(), dir = G.col(2); float dl = length(dir); if (dl < 1e-6f) return; dir = dir / dl;
  float L = std::max(n->f("spring_length"), 0.f), dist = L;
  if (n->b("collide") && L > 0) {
    std::vector<uint64_t> ex; for (Node* q = n; q; q = q->parent) ex.push_back(q->id);   // своё тело (игрок) не мешает
    phys::Hit hit; if (R.world.raycast(from, from + dir * L, hit, ex)) dist = std::max(hit.t - n->f("margin"), 0.f);
  }
  float local = dist / std::max(length(G.col(2)), 1e-6f);
  for (auto& c : n->children) if (c->spatial() && !c->freed) { vec3 p = c->v3("position"); if (std::fabs(p.z - local) > 1e-5f) { p.z = local; c->set("position", Var::Vec3(p)); } }
}
static void remoteTransform(Runtime& R, Node* n, St& s) {
  Node* t = target(R, n, s); if (!t || !t->spatial() || t == n) return;
  mat4 G = n->global(), T = t->global(); vec3 p = n->b("update_position") ? G.pos() : T.pos();
  mat4 B = n->b("update_rotation") ? basisOf(G) : basisOf(T); vec3 sc = n->b("update_scale") ? scaleOf(G) : scaleOf(T);
  t->setGlobal(translate(p) * B * scale(sc));
}
void physicsLate(Runtime& R, float h) {
  std::vector<uint64_t> ids = R.beh.ids;
  for (uint64_t id : ids) { auto it = R.nodes.find(id); if (it == R.nodes.end()) continue; Node* n = it->second; if (n->freed || !n->inTree) continue;
    St& s = R.beh.st[id];
    if (n->type == "Follow3D") follow(R, n, s, h);
    else if (n->type == "LookAt3D") lookAt(R, n, s, h); }
  // после движения: штанга и копирование (видят уже новое положение)
  for (uint64_t id : ids) { auto it = R.nodes.find(id); if (it == R.nodes.end()) continue; Node* n = it->second; if (n->freed || !n->inTree) continue;
    if (n->type == "SpringArm3D") springArm(R, n); else if (n->type == "RemoteTransform3D") remoteTransform(R, n, R.beh.st[id]); }
}

// ---------------- кадр ----------------
Node* spawn(Runtime& R, Node* sp) {
  const Node* tmpl = nullptr; std::string sc = sp->s("scene");
  if (!sc.empty()) {
    auto it = R.beh.scenes.find(sc);
    if (it == R.beh.scenes.end()) { std::string err; auto root = loadSceneFile(project::abs(sc), &err); if (!root) { R.error("Спавнер " + sp->name + ": не загружена сцена " + sc + " " + err); R.beh.scenes[sc] = nullptr; return nullptr; }
      root->instance = sc; it = R.beh.scenes.emplace(sc, std::move(root)).first; }
    tmpl = it->second.get();
  } else { auto it = R.beh.templates.find(sp->id); if (it != R.beh.templates.end()) tmpl = it->second.get(); }
  if (!tmpl) return nullptr;
  Node* parent = sp->b("as_children") ? sp : sp->parent ? sp->parent : sp;
  auto c = cloneNode(tmpl); c->fromInstance = false; Node* raw = c.get();
  std::string nm = raw->name; parent->uniqueName(nm); raw->name = nm;
  mat4 G = sp->global(); float rad = sp->f("radius");
  vec3 off{0, 0, 0}; if (rad > 0) { float a = frand() * TAU, r = std::sqrt(frand()) * rad; off = {std::cos(a) * r, 0, std::sin(a) * r}; }
  mat4 M = G * translate(off) * rotY(sp->b("random_rotation") ? frand() * TAU : 0.f) * (raw->spatial() ? tmpl->local() : mat4());
  parent->add(std::move(c));
  if (raw->spatial()) raw->setGlobal(M);
  vec3 v = sp->v3("initial_velocity"); if (v.x != 0 || v.y != 0 || v.z != 0) { vec3 wv = xformDir(basisOf(G), v);
    if (raw->is("RigidBody3D")) raw->set("linear_velocity", Var::Vec3(wv)); else if (raw->is("CharacterBody3D")) raw->set("velocity", Var::Vec3(wv)); }
  R.registerNode(raw); R.enterTree(raw);
  St& s = R.beh.st[sp->id]; s.alive.push_back(raw->id); s.spawned++;
  R.emitSignal(sp, "spawned", raw);
  return raw;
}
static float flame(double t) { return (float)(.5 + .22 * std::sin(t * 1.0) + .16 * std::sin(t * 2.37 + 1.3) + .12 * std::sin(t * 5.13 + .7)); }
static void flicker(Node* n, St& s, float dt) {
  Node* p = n->parent; if (!p) return; const char* prop = p->is("Light3D") ? "light_energy" : p->is("MeshInstance3D") ? "emission_energy" : nullptr; if (!prop) return;
  if (!s.init) { s.init = true; s.base = p->f(prop); }
  if (!n->b("active")) { if (p->f(prop) != s.base) p->set(prop, Var::Float(s.base)); return; }
  s.phase += dt * std::max(n->f("speed"), .01f); float a = clampf(n->f("amount"), 0, 1), k = 1;
  int m = n->i("mode");
  if (m == 0) k = 1 - a * clampf(flame(s.phase * 2.1), 0, 1);
  else if (m == 1) k = 1 - a * (float)(.5 + .5 * std::sin(s.phase * TAU));
  else { s.t -= dt; if (s.t <= 0) { s.visible = frand() < a * .6f; s.t = (s.visible ? .03 + frand() * .15 : .2 + frand() * 1.2) / std::max(n->f("speed") / 8.f, .05f); } k = s.visible ? .05f : 1.f; }
  p->set(prop, Var::Float(s.base * k));
}
static bool onScreen(Runtime& R, Node* n) {
  mat4 G = n->global(); vec3 h = n->v3("size") * .5f; mat4 VP = R.proj * R.view;
  vec4 c[8]; for (int i = 0; i < 8; i++) c[i] = VP * vec4(xformPoint(G, {i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z}), 1);
  auto allOut = [&](auto f) { for (auto& v : c) if (!f(v)) return false; return true; };
  if (allOut([](const vec4& v) { return v.x < -v.w; }) || allOut([](const vec4& v) { return v.x > v.w; }) || allOut([](const vec4& v) { return v.y < -v.w; }) ||
      allOut([](const vec4& v) { return v.y > v.w; }) || allOut([](const vec4& v) { return v.w <= 1e-4f; })) return false;
  return true;
}
void process(Runtime& R, float dt) {
  std::vector<uint64_t> ids = R.beh.ids;
  for (uint64_t id : ids) {
    auto it = R.nodes.find(id); if (it == R.nodes.end()) continue; Node* n = it->second; if (n->freed || !n->inTree) continue;
    St& s = R.beh.st[id]; const std::string& t = n->type;
    if (t == "Lifetime") {
      if (!s.playing || s.done) continue; s.t += dt; if (s.t < n->f("time")) continue;
      s.done = true; R.emitSignal(n, "timeout"); int a = n->i("action");
      if (a == 0) R.queueFree(n->parent && n->parent != R.scene.get() ? n->parent : n);
      else if (a == 1 && n->parent && (n->parent->spatial() || n->parent->is("Control"))) n->parent->set("visible", Var::Bool(false));
    } else if (t == "Spawner3D") {
      if (!s.playing) continue;
      s.alive.erase(std::remove_if(s.alive.begin(), s.alive.end(), [&](uint64_t a) { auto q = R.nodes.find(a); return q == R.nodes.end() || q->second->freed; }), s.alive.end());
      s.t += dt; float iv = std::max(n->f("interval"), .001f); if (s.t < iv) continue; s.t = std::fmod(s.t, (double)iv);
      int amount = std::max(n->i("amount"), 1), mx = n->i("max_alive"), total = n->i("total");
      for (int k = 0; k < amount; k++) { if (mx > 0 && (int)s.alive.size() >= mx) break; if (total > 0 && s.spawned >= total) { s.playing = false; break; } if (!spawn(R, n)) { s.playing = false; break; } }
    } else if (t == "LightFlicker3D") flicker(n, s, dt);
    else if (t == "VisibleOnScreenNotifier3D") {
      bool v = R.frames > 0 && onScreen(R, n); if (v != s.visible) { s.visible = v; R.emitSignal(n, v ? "screen_entered" : "screen_exited"); }
    } else if (t == "ActionListener") {
      std::string a = n->s("action"); bool known = false; for (auto& ac : R.cfg.actions) if (ac.first == a) known = true;
      bool p, r; if (known) { p = R.actionJust(a, true); r = R.actionJust(a, false); }
      else { int c = game::keyCode(a); p = c >= 0 && c < 1024 && R.key[c] && !R.prevKey[c]; r = c >= 0 && c < 1024 && !R.key[c] && R.prevKey[c]; }
      if (p) R.emitSignal(n, "pressed"); if (r) R.emitSignal(n, "released");
    }
  }
}

// ---------------- надписи в 3D ----------------
void drawLabels3D(ImDrawList* dl, Node* root, float uiScale, const std::function<bool(vec3, ImVec2&, float&, float&)>& toScreen, const std::function<bool(vec3)>& occluded) {
  if (!root) return; ImFont* f = game::hud::font ? game::hud::font : ImGui::GetFont();
  struct L { Node* n; ImVec2 p; float px, dist; }; std::vector<L> list;
  std::function<void(Node*)> rec = [&](Node* n) {
    if (n->freed) return; if (n->spatial() && !n->b("visible")) return;
    if (n->type == "Label3D") { vec3 wp = n->global().pos(); ImVec2 sp; float ppm, dist;
      if (toScreen(wp, sp, ppm, dist) && (n->f("max_distance") <= 0 || dist <= n->f("max_distance")) && !(n->b("hide_occluded") && occluded && occluded(wp)))
        list.push_back({n, sp, n->b("fixed_size") ? n->f("font_size") * 100 * uiScale : n->f("font_size") * ppm * length(n->global().col(1)), dist}); }
    for (auto& c : n->children) rec(c.get()); };
  rec(root);
  std::sort(list.begin(), list.end(), [](const L& a, const L& b) { return a.dist > b.dist; });   // дальние — первыми
  for (auto& l : list) {
    float fs = std::min(l.px, 400.f); if (fs < 3) continue;
    std::vector<std::string> ls; { std::stringstream ss(l.n->s("text")); std::string x; while (std::getline(ss, x)) ls.push_back(x); }
    float lh = fs * 1.15f, y = l.p.y - lh * ls.size() * .5f; vec4 c = l.n->c("font_color"); ImU32 col = ImGui::ColorConvertFloat4ToU32({c.x, c.y, c.z, c.w});
    for (auto& t : ls) { ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str()); ImVec2 p{l.p.x - ts.x * .5f, y};
      if (l.n->b("outline")) { ImU32 oc = IM_COL32(0, 0, 0, (int)(c.w * 200)); float o = std::max(1.f, fs * .06f); for (int i = 0; i < 8; i++) { float a = i * TAU / 8; dl->AddText(f, fs, {p.x + std::cos(a) * o, p.y + std::sin(a) * o}, oc, t.c_str()); } }
      dl->AddText(f, fs, p, col, t.c_str()); y += lh; }
  }
}
}
