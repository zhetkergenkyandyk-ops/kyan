#include "../scene/auto_char.h"
#include "behaviors.h"
#include "runtime.h"
#include "../scene/world.h"
#include "../core/util.h"
#include "audio.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <sstream>

namespace beh {
using game::Runtime;

bool isBehavior(const Node* n) {
  static const char* k[] = {"Rotator3D", "Oscillator3D", "PathFollow3D", "Follow3D", "LookAt3D", "SpringArm3D", "RemoteTransform3D", "Lifetime",
                            "Spawner3D", "LightFlicker3D", "VisibleOnScreenNotifier3D", "ActionListener", "ConstantForce3D",
                            "AutoCharacter3D", "CharacterController3D", "VehicleController", "Health", "DamageZone", "Pickup", "Teleporter", "JumpPad", "SceneChanger", "RadialImpulse3D",
                            "AnimationPlayer", "TriggerAction", "Checkpoint", "Respawn", "CameraShake", "VarLabel", "LiveAnimation3D"};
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
  else if (n->type == "RadialImpulse3D") s.playing = n->b("fire_on_start");
  else if (n->type == "CharacterController3D") { if (n->b("active") && n->b("capture_mouse") && n->b("mouse_look") && n->i("mode") <= 1) R.mouseMode = 2; }
  else if (n->type == "Health" || n->type == "Respawn") { if (n->parent && n->parent->spatial()) { mat4 G = n->parent->global(); s.basePos = G.pos(); s.baseRot = n->parent->v3("rotation"); } }
  else if (n->type == "AnimationPlayer") {   // автозапуск: без сигнала (подключения ещё не готовы), но сразу в первом кадре анимации
    std::string ap = n->s("autoplay"); s.anims = anim::parse(s.animSrc = n->s("animations"));
    if (const anim::Anim* a = ap.empty() ? nullptr : anim::find(s.anims, ap)) { s.anim = ap; s.playing = true; s.t = 0; n->set("current_animation", Var::Str(ap)); anim::apply(n, *a, 0); }
    else if (!ap.empty()) R.error("AnimationPlayer " + n->name + ": нет анимации «" + ap + "» для автозапуска");
  }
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

static void zoneComponents(Runtime& R, Node* n, St& s, float h);
static void act(Runtime& R, Node* n, int dir);
static void characterController(Runtime& R, Node* n, St& s, float h);
static void controllerLook(Runtime& R, Node* n, St& s);
static void vehicleController(Runtime& R, Node* n, St& s, float h);
// ---------------- управление ----------------
void play(Runtime& R, Node* n, int dir) {
  auto it = R.beh.st.find(n->id); if (it == R.beh.st.end()) return; St& s = it->second;
  if (n->type == "Oscillator3D") {
    if (dir == 0) dir = s.t >= 1 ? -1 : s.t <= 0 ? 1 : -s.dir;
    s.dir = dir; s.playing = true; s.wait = 0; s.done = false;
  } else if (n->type == "PathFollow3D") { if (dir) s.dir = dir; s.playing = true; s.done = false; }
  else if (n->type == "Lifetime") { s.t = 0; s.done = false; s.playing = true; }
  else if (n->type == "LiveAnimation3D") n->set("active", Var::Bool(true));
  else s.playing = true;
}
void stop(Runtime& R, Node* n) { if (n->type == "LiveAnimation3D") n->set("active", Var::Bool(false)); auto it = R.beh.st.find(n->id); if (it != R.beh.st.end()) it->second.playing = false; }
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
    else if (n->type == "ConstantForce3D") constantForce(R, n, h);
    else if (n->type == "VehicleController") vehicleController(R, n, s, h); }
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
static void autoCharacter(Runtime& R, Node* n, St& s, float h);
void physicsLate(Runtime& R, float h) {
  std::vector<uint64_t> ids = R.beh.ids;
  for (uint64_t id : ids) { auto it = R.nodes.find(id); if (it == R.nodes.end()) continue; Node* n = it->second; if (n->freed || !n->inTree) continue;
    St& s = R.beh.st[id];
    if (n->type == "Follow3D") follow(R, n, s, h);
    else if (n->type == "LookAt3D") lookAt(R, n, s, h);
    else if (n->type == "CharacterController3D") characterController(R, n, s, h);
    else if (n->type == "AutoCharacter3D") autoCharacter(R, n, s, h);
    else if (n->type == "DamageZone" || n->type == "Pickup" || n->type == "Teleporter" || n->type == "JumpPad" || n->type == "SceneChanger" ||
             n->type == "TriggerAction" || n->type == "Checkpoint") zoneComponents(R, n, s, h);
    else if (n->type == "RadialImpulse3D" && s.playing) { s.playing = false; fireImpulse(R, n); } }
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
    else if (t == "CharacterController3D") controllerLook(R, n, s);
    else if (t == "Health") { if (s.cd > 0) s.cd -= dt; float rg = n->f("regeneration"); if (rg != 0 && !s.done) {
        float mx = n->f("max_health"), hp = n->f("health"), nh = clampf(hp + rg * dt, 0, mx); if (nh != hp) { n->set("health", Var::Float(nh)); if (nh <= 0) damage(R, n, 1e-6f); } } }
    else if (t == "Pickup") { if (s.wait > 0) { s.wait -= dt; if (s.wait <= 0 && n->parent) { n->parent->set("visible", Var::Bool(true)); n->parent->set("monitoring", Var::Bool(true)); s.inside.clear(); } } }
    else if (t == "SceneChanger") { if (s.playing) { s.wait -= dt; if (s.wait <= 0) { s.playing = false; std::string sc = n->s("scene"); if (!sc.empty()) R.changeScene(sc); } } }
    else if (t == "VisibleOnScreenNotifier3D") {
      bool v = R.frames > 0 && onScreen(R, n); if (v != s.visible) { s.visible = v; R.emitSignal(n, v ? "screen_entered" : "screen_exited"); }
    } else if (t == "AnimationPlayer") {
      if (!s.playing) continue; if (s.animSrc != n->s("animations")) s.anims = anim::parse(s.animSrc = n->s("animations"));
      const anim::Anim* a = anim::find(s.anims, s.anim); if (!a) { s.playing = false; continue; }
      double len = std::max(a->length, 1e-4f); s.t += dt * n->f("speed_scale") * s.dir; bool fin = false;
      if (a->loop) { s.t = std::fmod(s.t, len); if (s.t < 0) s.t += len; }
      else if (s.t >= len) { s.t = len; fin = true; } else if (s.t <= 0) { s.t = 0; fin = true; }
      anim::apply(n, *a, (float)s.t);
      if (fin) { s.playing = false; s.done = true; std::string nm = s.anim; R.emitSignalVar(n, "animation_finished", Var::Str(nm)); }
    } else if (t == "LiveAnimation3D") { live::step(n, s.live, dt); }
    else if (t == "TriggerAction") {
      if (s.pending && s.wait > 0) { s.wait -= dt; if (s.wait <= 0) { int d = s.pending; s.pending = 0; act(R, n, d); } }
    } else if (t == "Respawn") {
      Node* p = n->parent; if (!p || !p->spatial()) continue;
      if (!s.playing && p->global().pos().y < n->f("fall_height")) { s.playing = true; s.wait = n->f("delay"); }
      if (s.playing) { s.wait -= dt; if (s.wait <= 0) respawn(R, n); }
    } else if (t == "CameraShake") { s.base = std::max(0.f, s.base - n->f("decay") * dt); s.phase += dt; }
    else if (t == "VarLabel") {
      auto vi = R.vars.find(n->s("variable")); std::string val;
      if (vi == R.vars.end()) val = "0";
      else if (vi->second.t == Var::STRING) val = vi->second.s;
      else if (vi->second.t == Var::BOOL) val = vi->second.b ? "да" : "нет";
      else { char b[64]; snprintf(b, sizeof b, "%.*f", clampi(n->i("decimals"), 0, 6), vi->second.num()); val = b; }
      std::string f = n->s("format"), txt; size_t at = f.find("{}"); txt = at == std::string::npos ? f + val : f.substr(0, at) + val + f.substr(at + 2);
      if (txt != n->s("text")) { if (s.init && n->b("pop")) s.base = 1; n->set("text", Var::Str(txt)); }
      s.init = true; s.base = std::max(0.f, s.base - dt * 4);
    } else if (t == "ActionListener") {
      std::string a = n->s("action"); bool known = false; for (auto& ac : R.cfg.actions) if (ac.first == a) known = true;
      bool p, r; if (known) { p = R.actionJust(a, true); r = R.actionJust(a, false); }
      else { int c = game::keyCode(a); p = c >= 0 && c < 1024 && R.key[c] && !R.prevKey[c]; r = c >= 0 && c < 1024 && !R.key[c] && R.prevKey[c]; }
      if (p) R.emitSignal(n, "pressed"); if (r) R.emitSignal(n, "released");
    }
  }
}

// ---------------- 1.1: готовые компоненты игры ----------------
static bool inGroup(const Node* x, const std::string& g) { return g.empty() || std::find(x->groups.begin(), x->groups.end(), g) != x->groups.end(); }
static float strength(Runtime& R, const std::string& a) { float s = 0; if (a.empty()) return 0; if (!R.actionPressed(a, &s)) return 0; return s > 0 ? s : 1.f; }
static float moveToward(float a, float b, float d) { return std::fabs(b - a) <= d ? b : a + (b > a ? d : -d); }
Node* healthOf(Node* n) {
  if (!n) return nullptr; if (n->type == "Health") return n;
  for (auto& c : n->children) if (!c->freed && c->type == "Health") return c.get();
  return nullptr;
}
static void setVel(Runtime& R, Node* b, vec3 v, bool add) {
  if (b->is("RigidBody3D")) { if (b->b("freeze")) return; b->set("linear_velocity", Var::Vec3(add ? b->v3("linear_velocity") + v : v)); R.world.st(b).sleep = 0; }
  else if (b->is("CharacterBody3D")) b->set("velocity", Var::Vec3(add ? b->v3("velocity") + v : v));
}
bool damage(Runtime& R, Node* target, float amount, Node* source) {
  Node* h = healthOf(target); if (!h || h->freed) return false; (void)source;
  St& s = R.beh.st[h->id]; if (s.done && amount > 0) return true;   // уже мёртв
  if (amount > 0 && (h->b("invulnerable") || s.cd > 0)) return true;
  float mx = std::max(h->f("max_health"), .001f), hp = h->f("health"), nh = clampf(hp - amount, 0, mx);
  if (nh == hp) return true;
  h->set("health", Var::Float(nh));
  if (amount > 0) { s.cd = h->f("invulnerability"); R.emitSignalVar(h, "damaged", Var::Float(hp - nh)); } else R.emitSignalVar(h, "healed", Var::Float(nh - hp));
  if (nh <= 0 && !s.done) {
    s.done = true; R.emitSignal(h, "died"); Node* p = h->parent; int a = h->i("on_death");
    Node* rs = nullptr; if (p) for (auto& c : p->children) if (!c->freed && c->type == "Respawn" && c->b("on_death")) rs = c.get();
    if (rs) { St& r = R.beh.st[rs->id]; if (!r.playing) { r.playing = true; r.wait = rs->f("delay"); } }
    else if (p && p != R.scene.get()) {
      if (a == 0) R.queueFree(p);
      else if (a == 1 && (p->spatial() || p->is("Control"))) p->set("visible", Var::Bool(false));
      else if (a == 2) { if (p->spatial()) { p->setGlobalPos(s.basePos); R.resetInterpolation(p); setVel(R, p, {}, false); }
        h->set("health", Var::Float(mx)); s.done = false; } }
  }
  return true;
}
int fireImpulse(Runtime& R, Node* n) {
  vec3 c = n->global().pos(); float rad = n->f("radius");
  int cnt = R.world.explode(c, rad, n->f("impulse"), n->f("up_bias"), (uint32_t)std::max(n->i("collision_mask"), 0), n->b("affect_characters"));
  float dmg = n->f("damage");
  if (dmg != 0 && R.scene) { std::vector<std::pair<Node*, float>> hits;
    R.scene->walk([&](Node* q) { if (q->freed || q->type != "Health" || !q->parent || !q->parent->spatial()) return;
      float d = length(q->parent->global().pos() - c); if (d <= rad) hits.push_back({q, 1 - d / std::max(rad, 1e-4f)}); });
    for (auto& hq : hits) damage(R, hq.first, dmg * hq.second, n); }
  for (uint64_t id : R.beh.ids) { auto it = R.nodes.find(id); if (it == R.nodes.end()) continue; Node* q = it->second;   // тряска камер рядом
    if (q->freed || q->type != "CameraShake" || !q->b("on_explosions") || !q->parent || !q->parent->spatial()) continue;
    float d = length(q->parent->global().pos() - c), k = clampf(1 - d / std::max(rad * 3, 1e-3f), 0, 1); if (k > 0) shake(R, q, .9f * k); }
  R.emitSignalVar(n, "fired", Var::Int(cnt)); return cnt;
}
void trigger(Runtime& R, Node* n) { St& s = R.beh.st[n->id]; if (s.playing) return; s.playing = true; s.wait = n->f("delay"); }
// кто сейчас в зоне-родителе (Area3D): отфильтрованные по группе; entered — вошедшие с прошлой проверки
static bool zone(Runtime& R, Node* n, St& s, std::vector<Node*>& now, std::vector<Node*>& entered) {
  Node* a = n->parent; if (!a || !a->is("Area3D")) return false; std::string g = n->s("filter_group");
  std::vector<uint64_t> ids; for (Node* b : R.world.overlapping(a)) { if (b->freed || !inGroup(b, g)) continue; now.push_back(b); ids.push_back(b->id);
    if (std::find(s.inside.begin(), s.inside.end(), b->id) == s.inside.end()) entered.push_back(b); }
  s.inside = ids; return true;
}
static mat4 basisOnly(const mat4& G) { mat4 B = G; for (int k = 0; k < 3; k++) { vec3 a = G.col(k); float l = length(a); if (l > 1e-8f) for (int i = 0; i < 3; i++) B.m[k * 4 + i] /= l; } B.m[12] = B.m[13] = B.m[14] = 0; return B; }
static void zoneComponents(Runtime& R, Node* n, St& s, float h) {
  const std::string& t = n->type; std::vector<Node*> now, entered; std::vector<uint64_t> before = s.inside; if (!zone(R, n, s, now, entered)) return;
  for (auto it = s.cool.begin(); it != s.cool.end();) { it->second -= h; if (it->second <= 0) it = s.cool.erase(it); else ++it; }
  if (t == "DamageZone") { if (!n->b("active")) return; int m = n->i("mode"); float dmg = n->f("damage"); vec3 kb = xformDir(basisOnly(n->parent->global()), n->v3("knockback"));
    auto hit = [&](Node* b, float amt) { if (damage(R, b, amt, n) && dot(kb, kb) > 0) setVel(R, b, kb, false); };
    if (m == 0) for (Node* b : entered) hit(b, dmg);
    else if (m == 1) { for (Node* b : now) if (!s.cool.count(b->id)) { hit(b, dmg); s.cool[b->id] = 1; } }
    else for (Node* b : now) damage(R, b, dmg * h, n); }
  else if (t == "Pickup") { if (entered.empty() || s.wait > 0) return; Node* b = entered[0]; Node* a = n->parent;
    std::string var = n->s("variable"); if (!var.empty()) { Var& v = R.vars[var]; v = Var::Float(v.num() + n->f("value")); }
    if (n->f("heal") != 0) damage(R, b, -n->f("heal"), n);
    if (!n->s("sound").empty()) audio::preview(n->s("sound"));
    R.emitSignal(n, "picked", b); int af = n->i("after");
    if (af == 0) R.queueFree(a);
    else if (af == 1) { a->set("visible", Var::Bool(false)); a->set("monitoring", Var::Bool(false)); s.wait = std::max(n->f("respawn_time"), .01f); } }
  else if (t == "Teleporter") { Node* to = findTarget(R, n, n->s("target")); if (!to || !to->spatial()) return;
    for (Node* b : entered) { if (s.cool.count(b->id) || !b->spatial()) continue; mat4 T = to->global(), G = b->global();
      vec3 sc{length(G.col(0)), length(G.col(1)), length(G.col(2))};
      if (n->b("use_target_rotation")) b->setGlobal(translate(T.pos()) * basisOnly(T) * scale(sc)); else b->setGlobalPos(T.pos());
      if (!n->b("keep_velocity")) setVel(R, b, {}, false);
      R.resetInterpolation(b); R.emitSignal(n, "teleported", b);
      // и у телепорта на той стороне: тело уже «внутри», чтобы не отправить его обратно
      for (auto& kv : R.beh.st) kv.second.cool[b->id] = .5; } }
  else if (t == "JumpPad") { vec3 v = n->v3("velocity"); if (n->b("local")) v = xformDir(basisOnly(n->parent->global()), v);
    for (Node* b : entered) { setVel(R, b, v, n->b("add")); if (b->is("CharacterBody3D")) R.world.st(b).onFloor = false; R.emitSignal(n, "launched", b); } }
  else if (t == "SceneChanger") { if (!entered.empty()) trigger(R, n); }
  else if (t == "Checkpoint") { if (entered.empty()) return; vec3 p = n->parent->global().pos() + n->v3("offset");
    if (!R.beh.hasCheckpoint || length(R.beh.checkpoint - p) > 1e-3f) { R.beh.hasCheckpoint = true; R.beh.checkpoint = p; R.emitSignal(n, "reached", entered[0]); } }
  else if (t == "TriggerAction") {
    if (!entered.empty() && before.empty()) {   // зона была пуста — кто-то вошёл
      if (n->b("once") && s.done) return;
      Node* b = entered[0]; s.body = b->id; R.emitSignal(n, "triggered", b);
      if (n->f("delay") > 0) { s.pending = 1; s.wait = n->f("delay"); } else act(R, n, 1);
    } else if (now.empty() && !before.empty()) {   // все вышли
      Node* b = nullptr; auto bi = R.nodes.find(before[0]); if (bi != R.nodes.end() && !bi->second->freed) b = bi->second;
      if (s.pending == 1) { s.pending = 0; s.wait = 0; }   // не успело сработать
      R.emitSignal(n, "exited", b);
      int a = n->i("action"); if (n->b("reverse_on_exit") && (a == 0 || a == 4)) act(R, n, -1);
    }
  }
}
static Node* firstOf(Node* p, const char* type, int depth = 3) {
  for (auto& c : p->children) if (!c->freed && c->is(type)) return c.get();
  if (depth > 0) for (auto& c : p->children) if (!c->freed) if (Node* q = firstOf(c.get(), type, depth - 1)) return q;
  return nullptr;
}
static void characterController(Runtime& R, Node* n, St& s, float h) {
  Node* p = n->parent; if (!p || !p->is("CharacterBody3D") || !n->b("active")) return;
  int mode = n->i("mode"); phys::State& S = R.world.st(p);
  float ix = strength(R, n->s("action_right")) - strength(R, n->s("action_left")), iy = strength(R, n->s("action_back")) - strength(R, n->s("action_forward"));
  if (mode == 3) iy = 0;
  float il = std::sqrt(ix * ix + iy * iy); if (il > 1) { ix /= il; iy /= il; }
  mat4 G = p->global(); auto flat = [](vec3 v) { v.y = 0; float l = length(v); return l > 1e-5f ? v / l : vec3(); };
  vec3 fwd{0, 0, -1}, right{1, 0, 0};
  if (mode == 0 || mode == 4) { fwd = flat(-G.col(2)); right = flat(G.col(0)); }
  else if (Node* cam = R.currentCamera()) { mat4 C = cam->global(); vec3 f = flat(-C.col(2)), r = flat(C.col(0)); if (length(r) > .5f) { right = r; fwd = length(f) > .5f ? f : cross(vec3(0, 1, 0), r); } }
  if (mode == 4) {   // танк: влево/вправо — поворот, вперёд/назад — ход
    float turn = -ix * n->f("turn_speed") * h; if (turn != 0) { vec3 r = p->v3("rotation"); r.y += turn; p->set("rotation", Var::Vec3(r)); } ix = 0; }
  vec3 wish = right * ix + fwd * (-iy);
  bool sprint = strength(R, n->s("action_sprint")) > 0; float spd = sprint ? n->f("sprint_speed") : n->f("speed");
  vec3 v = p->v3("velocity"); bool floor = S.onFloor;
  float acc = length(wish) > 1e-3f ? n->f("acceleration") : n->f("friction"); if (!floor) acc *= n->f("air_control");
  v.x = moveToward(v.x, wish.x * spd, acc * h * (std::fabs(wish.x) > 1e-3f || length(wish) < 1e-3f ? 1.f : 1.f));
  v.z = moveToward(v.z, wish.z * spd, acc * h);
  vec3 g = R.world.gravity * n->f("gravity_scale"); float g0 = length(g); if (v.y < 0) g = g * n->f("fall_multiplier");
  if (floor) { s.coyote = n->f("coyote_time"); s.jumps = 0; } else s.coyote -= h;
  if (R.actionJust(n->s("action_jump"), true)) s.buffer = n->f("jump_buffer") + h; else s.buffer -= h;
  int mj = n->i("max_jumps");
  if (s.buffer > 0 && mj > 0) { bool ok = false;
    if (s.coyote > 0) { ok = true; s.jumps = 1; } else if (s.jumps >= 1 && s.jumps < mj) { ok = true; s.jumps++; } else if (s.jumps == 0 && mj > 1) { ok = true; s.jumps = 2; }
    if (ok) { v.y = std::sqrt(2 * g0 * std::max(n->f("jump_height"), 0.f)); s.buffer = 0; s.coyote = 0; S.onFloor = false; R.emitSignal(n, "jumped"); } }
  if (floor && v.y < 0) v.y = 0;
  v = v + g * h;
  p->set("velocity", Var::Vec3(v)); R.world.moveAndSlide(p, h);
  if (!s.wasFloor && S.onFloor) R.emitSignal(n, "landed"); s.wasFloor = S.onFloor;
  // от 3-го лица и сверху: поворачивается модель (дети, кроме формы и камеры), а не само тело — камера внутри не крутится вместе с ним
  if ((mode == 1 || mode == 2 || mode == 3) && std::sqrt(v.x * v.x + v.z * v.z) > .2f && length(wish) > 1e-3f) {
    float want = std::atan2(-v.x, -v.z), k = 1 - std::exp(-std::max(n->f("turn_speed"), 0.f) * h);
    for (auto& c : p->children) { Node* q = c.get(); if (q->freed || !q->spatial() || q->is("CollisionShape3D") || q->is("Camera3D") || q->is("SpringArm3D") || isBehavior(q)) continue;
      vec3 r = q->v3("rotation"); r.y = r.y + wrapAngle(want - r.y) * k; q->set("rotation", Var::Vec3(r)); } }
}
// ---------------- «Авто-персонаж» ходит сам ----------------
static bool autoWants(Node* n, St& s) { return s.hasGoal || n->i("control") != 0 || s.moved || s.prog.active() || s.vy != 0; }
static void autoCharacter(Runtime& R, Node* n, St& s, float h) {
  if (!autoWants(n, s)) return;
  Node* actor = n->parent && n->parent->is("CharacterBody3D") ? n->parent : n;
  bool body = actor != n;
  vec3 feet = n->global().pos();
  if (!s.homeSet) { s.homeSet = true; s.home = feet; s.stuckPos = feet; }
  int mode = n->i("control");
  float walk = n->f("walk_speed"), run = std::max(n->f("run_speed"), walk), g = std::max(length(R.world.gravity), .01f);
  auto flat = [](vec3 v) { v.y = 0; return v; };
  auto norm = [](vec3 v) { float l = length(v); return l > 1e-5f ? v / l : vec3(0, 0, 0); };
  Node* tgt = mode == 1 ? target(R, n, s) : nullptr;
  // лучи не должны задевать самого себя (и цель, к которой идём)
  std::vector<uint64_t> skip; for (Node* q = actor; q; q = q->parent) skip.push_back(q->id); actor->walk([&](Node* q) { skip.push_back(q->id); }); if (tgt) tgt->walk([&](Node* q) { skip.push_back(q->id); });

  vec3 dir(0, 0, 0); float speed = 0; bool jump = false;
  bool ground = body ? R.world.st(actor).onFloor : s.vy == 0;
  auto held = [&](const char* k) { int i = game::keyCode(k); return i >= 0 && i < 1024 && R.key[i]; };
  if (s.prog.active() && mode == 3 && (held("w") || held("a") || held("s") || held("d") || held("up") || held("down") || held("left") || held("right") || held("space"))) cancelCommand(R, n);
  CharStep cs; bool command = s.prog.active();
  if (command) { commandStep(R, n, s, h, ground, cs); dir = cs.dir; speed = cs.speed; jump = cs.jump > 0; if (cs.skip) { auto it = R.nodes.find(cs.skip); if (it != R.nodes.end()) it->second->walk([&](Node* q) { skip.push_back(q->id); }); } }
  auto toward = [&](vec3 p, float stop, bool fast) {   // true — ещё идти
    vec3 d = flat(p - feet); float dist = length(d); if (dist <= stop) return false;
    dir = norm(d); speed = fast || dist > n->f("run_distance") ? run : walk;
    if (!fast && speed == walk) speed = std::min(walk, std::max((dist - stop) * 3.f, .5f));   // у цели притормаживает
    return true;
  };
  if (mode == 4 && R.physJustP[600]) { cancelCommand(R, n); command = false;   // клик левой кнопкой: идти туда
    mat4 IVP = inverse(R.proj * R.view); float x = R.mouse.x / std::max(R.vpSize.x, 1.f) * 2 - 1, y = R.mouse.y / std::max(R.vpSize.y, 1.f) * 2 - 1;
    vec4 a = IVP * vec4(x, y, 1, 1), b = IVP * vec4(x, y, .001f, 1); vec3 o = a.xyz() / a.w, d = normalize(b.xyz() / b.w - o);
    phys::Hit hit; if (R.world.raycast(o, o + d * 500.f, hit, skip)) { s.goal = hit.pos; s.hasGoal = true; s.goalRun = false; }
  }
  if (command || (s.halted && mode != 3)) {   // выполняет команду или ему велели стоять
  } else if (s.hasGoal) {
    if (!toward(s.goal, .25f, s.goalRun)) { s.hasGoal = false; s.pause = 1.5f + (float)((n->id * 7 + R.physFrames) % 20) * .1f; R.emitSignal(n, "arrived"); }
  } else if (mode == 1 && tgt && tgt->spatial()) {
    vec3 tp = tgt->global().pos(); float stop = n->f("stop_distance");
    bool was = length(s.walk) > .05f;
    if (!toward(tp, was ? stop : stop + .4f, false)) { if (was) R.emitSignal(n, "arrived"); autochar::lookTo(n, flat(tp - feet)); }
  } else if (mode == 2) {   // гуляет: выбрал место — дошёл — постоял — выбрал другое
    s.pause -= h;
    if (s.pause <= 0) {
      uint64_t k = n->id * 2654435761u + (uint64_t)R.physFrames * 40503u; float a = (float)(k % 628) * .01f, r = n->f("radius") * (.35f + .65f * (float)((k / 628) % 100) * .01f);
      s.goal = s.home + vec3(std::cos(a) * r, 0, std::sin(a) * r); s.hasGoal = true; s.goalRun = (k / 62800) % 6 == 0;
    }
  } else if (mode == 3) {   // WASD и стрелки относительно камеры, Shift — бегом, пробел — прыжок
    auto down = [&](const char* a, const char* b) { int i = game::keyCode(a), j = game::keyCode(b); return (i >= 0 && i < 1024 && R.key[i]) || (j >= 0 && j < 1024 && R.key[j]); };
    float ix = (down("d", "right") ? 1.f : 0.f) - (down("a", "left") ? 1.f : 0.f), iy = (down("w", "up") ? 1.f : 0.f) - (down("s", "down") ? 1.f : 0.f);
    vec3 fwd(0, 0, -1), right(1, 0, 0);
    if (Node* cam = R.currentCamera()) { mat4 C = cam->global(); vec3 f = norm(flat(-C.col(2))), r = norm(flat(C.col(0))); if (length(r) > .5f) { right = r; fwd = length(f) > .5f ? f : cross(vec3(0, 1, 0), r); } }
    if (ix != 0 || iy != 0) { dir = norm(right * ix + fwd * iy); speed = down("shift", "shift") ? run : walk; }
    int sp = game::keyCode("space"); if (sp >= 0 && sp < 1024 && R.physJustP[sp]) jump = true;
  }

  // препятствия: смотрим под ноги вперёд; низкое — перепрыгнуть, высокое — обойти
  if (speed > 0 && (command ? cs.avoid : mode != 3)) {
    float look = .45f + speed * .22f, jh = n->f("jump_height");
    auto clear = [&](vec3 d, float y) { vec3 side = cross(vec3(0, 1, 0), d) * .22f; for (float k : {-1.f, 0.f, 1.f}) { vec3 from = feet + side * k + vec3(0, y, 0); phys::Hit hit; if (R.world.raycast(from, from + d * look, hit, skip) && hit.normal.y < .7f) return false; } return true; };
    if (s.avoidT > 0) { s.avoidT -= h; float c0 = std::cos(s.avoidAng), s0 = std::sin(s.avoidAng); dir = {dir.x * c0 + dir.z * s0, 0, -dir.x * s0 + dir.z * c0}; }
    float dist = command ? cs.dist : s.hasGoal ? length(flat(s.goal - feet)) : tgt ? length(flat(tgt->global().pos() - feet)) : 1e9f;
    if (dist > .7f && !clear(dir, .3f)) {
      if (n->b("jump_over") && jh > .2f && clear(dir, jh)) { if (ground) jump = true; }
      else if (n->b("avoid") && s.avoidT <= 0) {
        for (float a : {.6f, -.6f, 1.2f, -1.2f, 1.9f, -1.9f, 2.6f}) { float c0 = std::cos(a), s0 = std::sin(a); vec3 d2{dir.x * c0 + dir.z * s0, 0, -dir.x * s0 + dir.z * c0};
          if (clear(d2, .3f)) { s.avoidAng = a; s.avoidT = .45f; dir = d2; break; } }
      }
    }
    // застрял: долго почти не сдвигается
    s.stuckT += h; if (s.stuckT > 1.2f) { if (length(flat(feet - s.stuckPos)) < std::min(.35f, speed * .25f)) { if (mode == 2 && !command) { s.hasGoal = false; s.pause = .2f; } else if (ground && n->b("jump_over")) jump = true; } s.stuckT = 0; s.stuckPos = feet; }
  } else { s.stuckT = 0; s.stuckPos = feet; s.avoidT = 0; }

  vec3 want = dir * speed, dv = want - s.walk; float dl = length(dv), step = 14.f * h; s.walk = dl <= step || cs.air ? want : s.walk + dv * (step / dl);
  float jumpV = cs.jump > 0 ? cs.jump : std::sqrt(2 * g * n->f("jump_height") * 1.15f);
  s.moved = speed > 0 || length(s.walk) > .02f;
  if (body) {
    vec3 v = actor->v3("velocity"); v.x = s.walk.x; v.z = s.walk.z;
    if (jump && ground) { v.y = jumpV; R.world.st(actor).onFloor = false; }
    else if (ground && v.y < 0) v.y = 0;
    v = v + R.world.gravity * h; actor->set("velocity", Var::Vec3(v)); R.world.moveAndSlide(actor, h);
  } else {   // без физического тела: сам стоит на полу (луч вниз), идёт по ступенькам и падает
    if (jump && ground) s.vy = jumpV;
    vec3 p = feet + s.walk * h;
    phys::Hit hit; bool has = R.world.raycast(p + vec3(0, .55f, 0), p + vec3(0, -100.f, 0), hit, skip);
    if (has && s.vy <= 0 && p.y - hit.pos.y < (s.vy == 0 ? .4f : .02f - s.vy * h)) { p.y = hit.pos.y; s.vy = 0; }
    else if (has || s.vy > 0) { s.vy -= g * h; p.y += s.vy * h; if (has && s.vy <= 0 && p.y < hit.pos.y) { p.y = hit.pos.y; s.vy = 0; } }
    else s.vy = 0;
    if (length(p - feet) > 1e-5f) actor->setGlobalPos(p);
  }
}
bool autoWalk(Runtime& R, Node* n, vec3 point, bool fast) {
  if (!n || n->type != "AutoCharacter3D") return false; cancelCommand(R, n); St& s = R.beh.st[n->id]; s.halted = false; s.goal = point; s.hasGoal = true; s.goalRun = fast; return true;
}
void autoStop(Runtime& R, Node* n) { if (n && n->type == "AutoCharacter3D") { cancelCommand(R, n); St& s = R.beh.st[n->id]; s.hasGoal = false; s.pause = 3; } }

static void controllerLook(Runtime& R, Node* n, St& s) {
  Node* p = n->parent; if (!p || !p->is("CharacterBody3D") || !n->b("active") || !n->b("mouse_look")) return;
  int mode = n->i("mode"); if (mode > 1) return;
  Node* rig = mode == 0 ? firstOf(p, "Camera3D") : firstOf(p, "SpringArm3D"); if (!rig && mode == 1) rig = firstOf(p, "Camera3D");
  if (!s.lookInit) { s.lookInit = true; s.yaw = mode == 0 ? p->v3("rotation").y : rig ? rig->v3("rotation").y : 0; s.pitch = rig ? rig->v3("rotation").x : 0; }
  if (R.mouseMode != 2 && n->b("capture_mouse")) return;
  vec2 m = R.motion; if (m.x == 0 && m.y == 0) return;
  float k = n->f("mouse_sensitivity") * PI / 180; s.yaw -= m.x * k; s.pitch = clampf(s.pitch - m.y * k * (n->b("invert_y") ? -1.f : 1.f), n->f("pitch_min"), n->f("pitch_max"));
  if (mode == 0) { vec3 r = p->v3("rotation"); r.y = s.yaw; p->set("rotation", Var::Vec3(r)); if (rig) { vec3 q = rig->v3("rotation"); q.x = s.pitch; rig->set("rotation", Var::Vec3(q)); } }
  else if (rig) { vec3 q = rig->v3("rotation"); q.x = s.pitch; q.y = s.yaw; rig->set("rotation", Var::Vec3(q)); }
}
static void vehicleController(Runtime& R, Node* n, St& s, float h) {
  Node* p = n->parent; if (!p || p->type != "VehicleBody3D" || !n->b("active")) return;
  float f = strength(R, n->s("action_forward")), b = strength(R, n->s("action_back")), l = strength(R, n->s("action_left")), r = strength(R, n->s("action_right")), hb = strength(R, n->s("action_brake"));
  mat4 G = p->global(); vec3 fw = -G.col(2); float fl = length(fw); fw = fl > 1e-6f ? fw / fl : vec3(0, 0, -1);
  float speed = dot(p->v3("linear_velocity"), fw), mxF = n->f("max_engine_force"), mxB = n->f("max_brake"), vmax = n->f("max_speed");
  float engine = 0, brake = 0;
  if (f > 0) { if (speed < -1) brake = mxB * f; else engine = mxF * f; }
  if (b > 0) { if (speed > 1) brake = std::max(brake, mxB * b); else engine = -mxF * n->f("reverse_ratio") * b; }
  if (vmax > 0 && std::fabs(speed) > vmax && engine * speed > 0) engine = 0;
  if (hb > 0) { brake = mxB * hb; engine = 0; }
  float target = (l - r) * n->f("max_steering") / (1 + std::fabs(speed) / 40);
  s.phase = moveToward((float)s.phase, target, n->f("steering_speed") * h);
  p->set("engine_force", Var::Float(engine)); p->set("brake", Var::Float(brake)); p->set("steering", Var::Float((float)s.phase));
  if (engine != 0) R.world.st(p).sleep = 0;
}
// ---------------- надписи в 3D ----------------
// ---------------- 1.2: анимации и новые кирпичики ----------------
static St& animSt(Runtime& R, Node* n) { St& s = R.beh.st[n->id]; if (s.animSrc != n->s("animations") || (s.anims.empty() && !s.animSrc.empty())) s.anims = anim::parse(s.animSrc = n->s("animations")); return s; }
bool animPlay(Runtime& R, Node* n, const std::string& name0, int dir) {
  if (n->type != "AnimationPlayer") return false; St& s = animSt(R, n);
  std::string name = name0.empty() ? (s.anim.empty() && !s.anims.empty() ? s.anims[0].name : s.anim) : name0;
  const anim::Anim* a = anim::find(s.anims, name); if (!a) { R.error("AnimationPlayer " + n->name + ": нет анимации «" + name + "»"); return false; }
  dir = dir < 0 ? -1 : 1; bool same = name == s.anim, fresh = !same || s.done || (!s.playing && s.t == 0 && dir > 0);
  if (!same || s.done) s.t = dir > 0 ? 0 : a->length;
  s.anim = name; s.dir = dir; s.playing = true; s.done = false; n->set("current_animation", Var::Str(name)); anim::apply(n, *a, (float)s.t);
  if (fresh) R.emitSignalVar(n, "animation_started", Var::Str(name));
  return true;
}
void animStop(Runtime& R, Node* n, bool reset) { St& s = R.beh.st[n->id]; s.playing = false; if (reset) { s.t = 0; s.done = false; } }
void animSeek(Runtime& R, Node* n, float t) { St& s = animSt(R, n); s.t = std::max(t, 0.f); s.done = false; if (const anim::Anim* a = anim::find(s.anims, s.anim)) { s.t = std::min(s.t, (double)a->length); anim::apply(n, *a, (float)s.t); } }
bool animPlaying(Runtime& R, Node* n) { auto it = R.beh.st.find(n->id); return it != R.beh.st.end() && it->second.playing; }
float animPosition(Runtime& R, Node* n) { auto it = R.beh.st.find(n->id); return it == R.beh.st.end() ? 0.f : (float)it->second.t; }
std::vector<std::string> animList(Runtime& R, Node* n) { std::vector<std::string> r; for (auto& a : animSt(R, n).anims) r.push_back(a.name); return r; }
static Node* animPlayerOf(Node* t) {   // сам проигрыватель или первый внутри объекта
  if (!t) return nullptr; if (t->type == "AnimationPlayer") return t;
  for (auto& c : t->children) if (!c->freed && c->type == "AnimationPlayer") return c.get();
  for (auto& c : t->children) if (!c->freed) for (auto& d : c->children) if (!d->freed && d->type == "AnimationPlayer") return d.get();
  return nullptr;
}
static Node* motionOf(Node* t) {   // качание, путь или вращение: сам узел или внутри объекта
  auto ok = [](Node* q) { return q->type == "Oscillator3D" || q->type == "PathFollow3D" || q->type == "Rotator3D" || q->type == "Lifetime" || q->type == "Spawner3D" || q->type == "LiveAnimation3D"; };
  if (!t) return nullptr; if (ok(t)) return t; for (auto& c : t->children) if (!c->freed && ok(c.get())) return c.get(); return nullptr;
}
static void act(Runtime& R, Node* n, int dir) {
  std::string tp = n->s("target"); Node* t = tp.empty() ? n->parent : findTarget(R, n, tp);
  if (!t) { R.error("Действие при входе " + n->name + ": не найдена цель «" + tp + "»"); return; }
  int a = n->i("action");
  if (dir > 0) { St& s = R.beh.st[n->id]; s.done = true; if (!n->s("sound").empty()) audio::preview(n->s("sound")); }
  if (a == 0) { Node* ap = animPlayerOf(t); if (!ap && tp.empty() && t->parent) ap = animPlayerOf(t->parent);
    if (!ap) { R.error("Действие при входе " + n->name + ": у цели нет AnimationPlayer"); return; } animPlay(R, ap, n->s("animation"), dir); }
  else if (a >= 1 && a <= 3) { if (!t->spatial() && !t->is("Control")) return; bool v = a == 1 ? true : a == 2 ? false : !t->b("visible"); t->set("visible", Var::Bool(v)); }
  else if (a == 4) { Node* m = motionOf(t); if (m) play(R, m, dir); }
  else if (a == 5) { if (t != R.scene.get()) R.queueFree(t); }
}
void fireAction(Runtime& R, Node* n) { if (n->type == "TriggerAction") act(R, n, 1); }
void liveApply(Runtime& R, live::Layer& layer, std::unordered_map<const Node*, mat4>* interp) {
  for (uint64_t id : R.beh.ids) {
    auto it = R.nodes.find(id); if (it == R.nodes.end() || it->second->freed || !it->second->inTree || it->second->type != "LiveAnimation3D") continue;
    auto st = R.beh.st.find(id); if (st != R.beh.st.end()) layer.apply(it->second, st->second.live, interp);
  }
}
bool liveKick(Runtime& R, Node* n, vec3 velocity) {
  if (n->type != "LiveAnimation3D") return false; live::kick(R.beh.st[n->id].live, velocity); return true;
}
void shake(Runtime& R, Node* n, float amount) { St& s = R.beh.st[n->id]; s.base = clampf(s.base + amount, 0, 1); }
static float wobble(double t, float seed) { return (float)(std::sin(t * 1.0 + seed) * .5 + std::sin(t * 2.31 + seed * 3.7) * .3 + std::sin(t * 4.79 + seed * 7.1) * .2); }
mat4 cameraShake(Runtime& R, const Node* cam) {
  mat4 M; if (!cam) return M;
  for (auto& c : cam->children) { if (c->freed || c->type != "CameraShake") continue; auto it = R.beh.st.find(c->id); if (it == R.beh.st.end() || it->second.base <= 0) continue;
    float k = it->second.base * it->second.base, a = c->f("strength") * k; double ph = it->second.phase * c->f("frequency");
    M = M * translate(vec3{wobble(ph, 1.3f), wobble(ph, 4.1f), 0} * a) * rotZ(wobble(ph, 7.7f) * a * .12f) * rotX(wobble(ph, 2.9f) * a * .05f) * rotY(wobble(ph, 5.3f) * a * .05f); }
  return M;
}
float popScale(Runtime& R, const Node* l) { auto it = R.beh.st.find(l->id); if (it == R.beh.st.end()) return 1; float b = it->second.base; return 1 + .35f * b * b; }
void respawn(Runtime& R, Node* n) {
  St& s = R.beh.st[n->id]; s.playing = false; Node* p = n->parent; if (!p || !p->spatial()) return;
  vec3 at = R.beh.hasCheckpoint ? R.beh.checkpoint : s.basePos;
  p->setGlobalPos(at); R.resetInterpolation(p); setVel(R, p, {}, false);
  if (Node* h = healthOf(p)) { h->set("health", Var::Float(h->f("max_health"))); R.beh.st[h->id].done = false; }
  R.emitSignal(n, "respawned");
}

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
    std::vector<std::string> ls; { std::stringstream ss(game::active ? game::active->expand(l.n->s("text")) : l.n->s("text")); std::string x; while (std::getline(ss, x)) ls.push_back(x); }
    float lh = fs * 1.15f, y = l.p.y - lh * ls.size() * .5f; vec4 c = l.n->c("font_color"); ImU32 col = ImGui::ColorConvertFloat4ToU32({c.x, c.y, c.z, c.w});
    for (auto& t : ls) { ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str()); ImVec2 p{l.p.x - ts.x * .5f, y};
      if (l.n->b("outline")) { ImU32 oc = IM_COL32(0, 0, 0, (int)(c.w * 200)); float o = std::max(1.f, fs * .06f); for (int i = 0; i < 8; i++) { float a = i * TAU / 8; dl->AddText(f, fs, {p.x + std::cos(a) * o, p.y + std::sin(a) * o}, oc, t.c_str()); } }
      dl->AddText(f, fs, p, col, t.c_str()); y += lh; }
  }
}
}
