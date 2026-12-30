#include "../scene/auto_char.h"
#include "behaviors.h"
#include "runtime.h"
#include "../scene/world.h"
#include "../core/util.h"
#include "../scene/particles.h"
#include "lua_api.h"
#include "audio.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <sstream>

namespace beh {
using game::Runtime;

Kind kindOf(const Node* n) {
  static const std::unordered_map<std::string, Kind> k = {{"Rotator3D", ROTATOR}, {"Oscillator3D", OSCILLATOR}, {"PathFollow3D", PATH}, {"LightFlicker3D", FLICKER}, {"AnimationPlayer", ANIM},
    {"AutoCharacter3D", CHARACTER}, {"CPUParticles3D", PARTICLES}, {"GPUParticles3D", GPARTICLES}, {"OverTime", OVERTIME}, {"Follow3D", FOLLOW}, {"LookAt3D", LOOKAT}, {"SpringArm3D", SPRINGARM},
    {"RemoteTransform3D", REMOTE}, {"Lifetime", LIFETIME}, {"Spawner3D", SPAWNER}, {"VisibleOnScreenNotifier3D", ONSCREEN}, {"ActionListener", LISTENER}, {"ConstantForce3D", FORCE},
    {"CharacterController3D", CONTROLLER}, {"VehicleController", VEHICLE}, {"Health", HEALTH}, {"DamageZone", ZONE}, {"Teleporter", ZONE}, {"JumpPad", ZONE}, {"Checkpoint", ZONE}, {"Pickup", PICKUP},
    {"SceneChanger", CHANGER}, {"TriggerAction", TRIGGER}, {"RadialImpulse3D", IMPULSE}, {"Respawn", RESPAWN}, {"CameraShake", SHAKE}, {"VarLabel", VARLABEL}, {"LiveAnimation3D", LIVE}};
  auto it = k.find(n->type); return it == k.end() ? NONE : it->second;
}
bool isBehavior(const Node* n) { const Kind k = kindOf(n); return k != NONE && k != PARTICLES && k != GPARTICLES; }
// когда вид работает: до сборки тел, после скриптов, после движения, раз в кадр
enum { MOVE = 1, LATE = 2, POST = 4, FRAME = 8 };
static int phases(Kind k) {
  switch (k) { case ROTATOR: case OSCILLATOR: case PATH: case FORCE: case VEHICLE: return MOVE; case CHARACTER: case FOLLOW: case LOOKAT: case ZONE: case IMPULSE: return LATE;
    case CONTROLLER: case PICKUP: case CHANGER: case TRIGGER: return LATE | FRAME; case SPRINGARM: case REMOTE: return POST; case SCRIPT: case NONE: return 0; default: return FRAME; }
}
template <class F> static void run(Runtime& R, int phase, F f) {   // список может вырасти по ходу (спавнер), удалённые остаются пустыми местами до compact
  auto& U = R.beh.units; for (size_t i = 0, e = U.size(); i < e; i++) { const Unit u = U[i]; if (!u.doze && u.n && (phases(u.kind) & phase) && u.n->inTree && !u.n->freed) f(u.kind, u.n, *u.s); }
}
static void compact(Data& D) {
  if (!D.holes) return; size_t k = 0; for (Unit& u : D.units) if (u.n) { u.s->at = k; D.units[k++] = u; } D.units.resize(k); D.holes = 0;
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
  Kind k = kindOf(n); if (n->type == "Camera3D") R.beh.lazy.cams.push_back(n->id);
  if (k == NONE && lapi::has(&R, n, "_wake")) k = SCRIPT;
  if (k == NONE) return;
  auto put = R.beh.st.try_emplace(n->id); St& s = put.first->second; if (put.second) { s.at = R.beh.units.size(); R.beh.units.push_back({n->id, n, &s, k, false}); } else { const size_t at = s.at; s = St(); s.at = at; }
  lazy::enter(R, n, k);
  if (k == OSCILLATOR) { s.playing = n->b("active"); s.wait = n->f("delay"); }
  else if (k == PATH || k == ROTATOR || k == OVERTIME) s.playing = n->b("active");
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
void forget(Runtime& R, Node* n) {
  lazy::forget(R, n); auto it = R.beh.st.find(n->id); if (it != R.beh.st.end()) { R.beh.units[it->second.at].n = nullptr; R.beh.holes++; R.beh.st.erase(it); }
  R.beh.templates.erase(n->id);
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
  if (s.target) { auto it = R.nodes.find(s.target); if (it != R.nodes.end() && !it->second->freed && it->second->inTree) { lazy::touch(R, it->second); return it->second; } s.target = 0; }
  Node* t = findTarget(R, n, n->s("target")); if (t) { s.target = t->id; lazy::touch(R, t); } return t;
}

static void zoneComponents(Runtime& R, Node* n, St& s, float h);
static void act(Runtime& R, Node* n, int dir);
static void characterController(Runtime& R, Node* n, St& s, float h);
static void controllerLook(Runtime& R, Node* n, St& s);
static void vehicleController(Runtime& R, Node* n, St& s, float h);
static void stroll(Runtime& R, Node* n, St& s, double h);
// ---------------- управление ----------------
void play(Runtime& R, Node* n, int dir) {
  lazy::wake(R, n); auto it = R.beh.st.find(n->id); if (it == R.beh.st.end()) return; St& s = it->second;
  if (n->type == "Oscillator3D") {
    if (dir == 0) dir = s.t >= 1 ? -1 : s.t <= 0 ? 1 : -s.dir;
    s.dir = dir; s.playing = true; s.wait = 0; s.done = false;
  } else if (n->type == "PathFollow3D") { if (dir) s.dir = dir; s.playing = true; s.done = false; }
  else if (n->type == "Lifetime") { s.t = 0; s.done = false; s.playing = true; }
  else if (n->type == "LiveAnimation3D") n->set("active", Var::Bool(true));
  else { s.playing = true; if (n->type == "OverTime" && s.done) s.done = false, s.t = 0; }
}
void stop(Runtime& R, Node* n) { lazy::wake(R, n); if (n->type == "LiveAnimation3D") n->set("active", Var::Bool(false)); auto it = R.beh.st.find(n->id); if (it != R.beh.st.end()) it->second.playing = false; }
bool isPlaying(Runtime& R, Node* n) { lazy::touch(R, n); auto it = R.beh.st.find(n->id); return it != R.beh.st.end() && it->second.playing; }

// ---------------- шаг физики ----------------
static mat4 basisOf(const mat4& G) { mat4 B = G; for (int k = 0; k < 3; k++) { vec3 a = G.col(k); float l = length(a); if (l > 1e-8f) for (int i = 0; i < 3; i++) B.m[k * 4 + i] /= l; } B.m[12] = B.m[13] = B.m[14] = 0; return B; }
static vec3 scaleOf(const mat4& G) { return {length(G.col(0)), length(G.col(1)), length(G.col(2))}; }
static mat4 lookBasis(vec3 fwd) {   // −Z смотрит вдоль fwd
  vec3 z = -fwd; float l = length(z); z = l > 1e-6f ? z / l : vec3(0, 0, 1);
  vec3 up = std::fabs(z.y) > .999f ? vec3(0, 0, 1) : vec3(0, 1, 0); vec3 x = normalize(cross(up, z)), y = cross(z, x);
  mat4 B; for (int i = 0; i < 3; i++) { B.m[i] = x[i]; B.m[4 + i] = y[i]; B.m[8 + i] = z[i]; } return B;
}
static float ease(int mode, float t) { return mode == 0 || mode == 3 ? .5f - .5f * std::cos(t * PI) : t; }

// Качание и путь идут по времени точно: остаток шага после края не теряется, поэтому один шаг в час — то же, что 216 000 шагов по 1/60 с
static void oscillator(Runtime& R, Node* n, St& s, double h) {
  Node* p = spatialParent(n); if (!p) return;
  if (!s.init) { s.init = true; s.basePos = p->v3("position"); s.baseRot = p->v3("rotation"); s.baseScale = p->v3("scale"); }
  if (!s.playing) return;
  const int mode = n->i("mode"); const double dur = std::max(n->f("duration"), .001f), rest = std::max(n->f("pause"), 0.f), lap = mode == 2 ? dur + rest : 2 * (dur + rest); const double was = s.t;
  while (h > 0 && s.playing) {
    if (s.wait > 0) { const double d = std::min(s.wait, h); s.wait -= d; h -= d; if (s.wait < 1e-9) s.wait = 0; continue; }
    if (mode != 3 && h > 2 * lap) h = std::fmod(h, lap) + lap;   // целые круги ничего не меняют
    const double left = (s.dir > 0 ? 1 - s.t : s.t) * dur; if (h < left) { s.t += s.dir * h / dur; break; }
    h -= left; const bool end = s.dir > 0; s.t = end ? 1 : 0; s.wait = rest;
    if (mode == 3) { s.playing = false; s.wait = 0; } else if (mode == 2) s.t = 0, s.dir = 1; else s.dir = -s.dir;
    R.emitSignal(n, end ? "reached_end" : "reached_start"); if (mode == 3) R.emitSignal(n, "finished");
  }
  if (s.t == was && s.phase != 0) return; s.phase = 1;   // стоит на краю — нечего менять
  const float f = ease(mode, (float)s.t); p->put("position", s.basePos + n->v3("offset") * f);
  const vec3 ro = n->v3("rotation_offset"), so = n->v3("scale_offset");
  if (dot(ro, ro) > 0) p->put("rotation", s.baseRot + ro * (PI / 180 * f)); if (dot(so, so) > 0) p->put("scale", s.baseScale + so * f);
}
static void rotator(Node* n, St& s, double h) {   // поворот вокруг постоянной оси: за любое время — одна формула
  Node* p = spatialParent(n); if (!p || !s.playing) return;
  const vec3 w = n->v3("speed") * (PI / 180); const double sp = length(w); if (sp < 1e-9) return;
  const quat q = quatFromMat(p->local()), d = quat::axisAngle(w * (float)(1 / sp), (float)std::fmod(sp * h, 2 * (double)TAU));
  mat4 L = fromQuat(qnorm(n->i("space") == 1 ? d * q : q * d)); const vec3 at = p->v3("position"); L.m[12] = at.x; L.m[13] = at.y; L.m[14] = at.z; p->putPose(L);
}
// положение на ломаной по пройденному расстоянию; tan — направление
static bool alongPath(const std::vector<vec3>& pts, float d, vec3& pos, vec3& tan) {
  if (pts.empty()) return false; if (pts.size() == 1) { pos = pts[0]; tan = {0, 0, -1}; return true; }
  for (size_t i = 0; i + 1 < pts.size(); i++) { float L = length(pts[i + 1] - pts[i]);
    if (d <= L || i + 2 == pts.size()) { float t = L > 1e-6f ? clampf(d / L, 0, 1) : 0; pos = pts[i] + (pts[i + 1] - pts[i]) * t; tan = L > 1e-6f ? (pts[i + 1] - pts[i]) / L : vec3(0, 0, -1); return true; }
    d -= L; }
  return false;
}
static void pathFollow(Runtime& R, Node* n, St& s, double h) {
  Node* path = n->parent; if (!path || path->type != "Path3D") return;
  uint64_t sig = path->serial * 31 + path->ver; for (auto& c : path->children) if (c->type == "Marker3D") sig = (sig ^ (c->serial * 977 + c->tver * 2 + c->freed)) * 0x9e3779b97f4a7c15ull;   // метки двигали?
  if (sig != s.pathSig) { s.pathSig = sig; s.pathLen = 0; world::pathPoints(path, s.pts); for (size_t i = 0; i + 1 < s.pts.size(); i++) s.pathLen += length(s.pts[i + 1] - s.pts[i]); }
  const double total = s.pathLen; if (s.pts.size() < 2 || total < 1e-5) return;
  if ((float)s.phase != n->f("progress")) s.phase = n->f("progress");   // «Пройдено» поменял скрипт; иначе счёт — в double
  if (s.playing) {
    const int lm = n->i("loop_mode"); const double sp = n->f("speed"); double p = s.phase + sp * s.dir * h;
    if (lm == 0) { p = std::fmod(p, total); if (p < 0) p += total; }
    else if (lm == 1) { if (p < 0 || p > total) { double u = std::fmod(p, 2 * total); if (u < 0) u += 2 * total; const bool back = u > total; if (back) { u = 2 * total - u; } if (back) s.dir = -s.dir; p = u; } }
    else if (p >= total || p <= 0) { p = p >= total ? total : 0; s.playing = false; }
    s.phase = p; n->set("progress", Var::Float((float)p)); if (!s.playing) R.emitSignal(n, "finished");
  }
  vec3 pos, tan; if (!alongPath(s.pts, (float)std::min(std::max(s.phase, 0.0), total), pos, tan)) return;
  if (n->b("rotate")) { if (n->f("speed") * s.dir < 0) tan = -tan; mat4 L = lookBasis(tan); L.m[12] = pos.x; L.m[13] = pos.y; L.m[14] = pos.z; n->putPose(L); }
  else n->put("position", pos);
}
static void constantForce(Runtime& R, Node* n, float h) {
  Node* p = n->parent; if (!p || !n->b("active")) return;
  vec3 f = n->v3("force"); if (n->b("local") && p->spatial()) f = xformDir(basisOf(p->global()), f);
  if (p->is("RigidBody3D")) { if (p->b("freeze")) return; p->set("linear_velocity", Var::Vec3(p->v3("linear_velocity") + f * (h / std::max(p->f("mass"), .001f)))); R.world.st(p).sleep = 0; }
  else if (p->is("CharacterBody3D")) p->set("velocity", Var::Vec3(p->v3("velocity") + f * h));
}
void physicsMove(Runtime& R, float h) {
  compact(R.beh); R.beh.physT += h;
  run(R, MOVE, [&](Kind k, Node* n, St& s) { if (k == FORCE) constantForce(R, n, h); else if (k == VEHICLE) vehicleController(R, n, s, h); else advance(R, n, s, k, h); });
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
    if (go && n->b("around")) { vec3 d2; bool hop; if (crowd::steer(R, t->id, tp, pos, 0, true, d2, hop)) dir = d2; }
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
  crowd::begin(R, h);
  run(R, LATE, [&](Kind k, Node* n, St& s) {
    if (k == FOLLOW) follow(R, n, s, h); else if (k == LOOKAT) lookAt(R, n, s, h); else if (k == CONTROLLER) characterController(R, n, s, h); else if (k == CHARACTER) autoCharacter(R, n, s, h);
    else if (k == IMPULSE) { if (s.playing) { s.playing = false; fireImpulse(R, n); } } else zoneComponents(R, n, s, h); });
  // после движения: штанга и копирование (видят уже новое положение)
  run(R, POST, [&](Kind k, Node* n, St& s) { if (k == SPRINGARM) springArm(R, n); else remoteTransform(R, n, s); });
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
static void flicker(Node* n, St& s, double dt) {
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
  compact(R.beh); R.beh.frameT += dt; particles::tick();
  run(R, FRAME, [&](Kind k, Node* n, St& s) {
    if (k == LIFETIME) {
      if (!s.playing || s.done) return; s.t += dt; if (s.t < n->f("time")) return;
      s.done = true; R.emitSignal(n, "timeout"); int a = n->i("action");
      if (a == 0) R.queueFree(n->parent && n->parent != R.scene.get() ? n->parent : n);
      else if (a == 1 && n->parent && (n->parent->spatial() || n->parent->is("Control"))) n->parent->set("visible", Var::Bool(false));
    } else if (k == SPAWNER) {
      if (!s.playing) return;
      s.alive.erase(std::remove_if(s.alive.begin(), s.alive.end(), [&](uint64_t a) { auto q = R.nodes.find(a); return q == R.nodes.end() || q->second->freed; }), s.alive.end());
      s.t += dt; float iv = std::max(n->f("interval"), .001f); if (s.t < iv) return; s.t = std::fmod(s.t, (double)iv);
      int amount = std::max(n->i("amount"), 1), mx = n->i("max_alive"), total = n->i("total");
      for (int c = 0; c < amount; c++) { if (mx > 0 && (int)s.alive.size() >= mx) break; if (total > 0 && s.spawned >= total) { s.playing = false; break; } if (!spawn(R, n)) { s.playing = false; break; } }
    } else if (k < LAZY) advance(R, n, s, k, dt);
    else if (k == GPARTICLES) particles::advance(n, dt);
    else if (k == CONTROLLER) controllerLook(R, n, s);
    else if (k == HEALTH) { if (s.cd > 0) s.cd -= dt; float rg = n->f("regeneration"); if (rg != 0 && !s.done) {
        float mx = n->f("max_health"), hp = n->f("health"), nh = clampf(hp + rg * dt, 0, mx); if (nh != hp) { n->set("health", Var::Float(nh)); if (nh <= 0) damage(R, n, 1e-6f); } } }
    else if (k == PICKUP) { if (s.wait > 0) { s.wait -= dt; if (s.wait <= 0 && n->parent) { n->parent->set("visible", Var::Bool(true)); n->parent->set("monitoring", Var::Bool(true)); s.inside.clear(); } } }
    else if (k == CHANGER) { if (s.playing) { s.wait -= dt; if (s.wait <= 0) { s.playing = false; std::string sc = n->s("scene"); if (!sc.empty()) R.changeScene(sc); } } }
    else if (k == ONSCREEN) {
      bool v = R.frames > 0 && onScreen(R, n); if (v != s.visible) { s.visible = v; R.emitSignal(n, v ? "screen_entered" : "screen_exited"); }
    } else if (k == LIVE) { live::step(n, s.live, dt); }
    else if (k == TRIGGER) {
      if (s.pending && s.wait > 0) { s.wait -= dt; if (s.wait <= 0) { int d = s.pending; s.pending = 0; act(R, n, d); } }
    } else if (k == RESPAWN) {
      Node* p = n->parent; if (!p || !p->spatial()) return;
      if (!s.playing && p->global().pos().y < n->f("fall_height")) { s.playing = true; s.wait = n->f("delay"); }
      if (s.playing) { s.wait -= dt; if (s.wait <= 0) respawn(R, n); }
    } else if (k == SHAKE) { s.base = std::max(0.f, s.base - n->f("decay") * dt); s.phase += dt; }
    else if (k == VARLABEL) {
      auto vi = R.vars.find(n->s("variable")); std::string val;
      if (vi == R.vars.end()) val = "0";
      else if (vi->second.t == Var::STRING) val = vi->second.s;
      else if (vi->second.t == Var::BOOL) val = vi->second.b ? "да" : "нет";
      else { char b[64]; snprintf(b, sizeof b, "%.*f", clampi(n->i("decimals"), 0, 6), vi->second.num()); val = b; }
      std::string f = n->s("format"), txt; size_t at = f.find("{}"); txt = at == std::string::npos ? f + val : f.substr(0, at) + val + f.substr(at + 2);
      if (txt != n->s("text")) { if (s.init && n->b("pop")) s.base = 1; n->set("text", Var::Str(txt)); }
      s.init = true; s.base = std::max(0.f, s.base - dt * 4);
    } else if (k == LISTENER) {
      std::string a = n->s("action"); bool known = false; for (auto& ac : R.cfg.actions) if (ac.first == a) known = true;
      bool p, r; if (known) { p = R.actionJust(a, true); r = R.actionJust(a, false); }
      else { int c = game::keyCode(a); p = c >= 0 && c < 1024 && R.key[c] && !R.prevKey[c]; r = c >= 0 && c < 1024 && !R.key[c] && R.prevKey[c]; }
      if (p) R.emitSignal(n, "pressed"); if (r) R.emitSignal(n, "released");
    }
  });
}


// ---------------- состояние на любой момент времени ----------------
static void animation(Runtime& R, Node* n, St& s, double dt) {
  if (!s.playing) return; if (s.animSrc != n->s("animations")) s.anims = anim::parse(s.animSrc = n->s("animations"));
  const anim::Anim* a = anim::find(s.anims, s.anim); if (!a) { s.playing = false; return; }
  double len = std::max(a->length, 1e-4f); s.t += dt * n->f("speed_scale") * s.dir; bool fin = false;
  if (a->loop) { s.t = std::fmod(s.t, len); if (s.t < 0) s.t += len; }
  else if (s.t >= len) { s.t = len; fin = true; } else if (s.t <= 0) { s.t = 0; fin = true; }
  anim::apply(n, *a, (float)s.t);
  if (fin) { s.playing = false; s.done = true; std::string nm = s.anim; R.emitSignalVar(n, "animation_finished", Var::Str(nm)); }
}
// «Меняется со временем»: значение — функция прошедшего времени, поэтому дерево, выросшее без нас, — одно вычисление
static double overK(const Node* n, double t, bool& end) {
  const double dur = std::max(n->f("duration"), .001f); const int rep = n->i("repeat"); double u = t / dur; end = rep == 0 && u >= 1;
  if (rep == 0) u = std::min(u, 1.0); else if (rep == 1) { u = std::fmod(u, 2); if (u > 1) u = 2 - u; } else u = std::fmod(u, 1);
  switch (n->i("curve")) { case 1: return u * u * (3 - 2 * u); case 2: return 1 - (1 - u) * (1 - u); case 3: return u * u; } return u;
}
static void overTime(Runtime& R, Node* n, St& s, double dt) {
  Node* p = n->parent; if (!p) return; const int what = n->i("what"); const std::string prop = what == 4 ? n->s("property") : what == 3 ? p->is("Light3D") ? "light_energy" : "emission_energy" : "";
  if (what < 3 ? !p->spatial() : prop.empty() || (what == 3 && !p->is("Light3D") && !p->is("MeshInstance3D"))) return;
  if (!s.init) { s.init = true; s.t = n->f("elapsed"); s.basePos = p->v3("position"); s.baseRot = p->v3("rotation"); s.baseScale = p->v3("scale"); s.base = what >= 3 ? p->f(prop) : 0; dt = 0; }
  else if (!s.playing || s.done) return;
  s.t += dt; bool end; const float k = (float)overK(n, s.t, end), v = n->f("from") + (n->f("to") - n->f("from")) * k;
  if (what == 0) p->put("scale", s.baseScale * std::max(v, 1e-4f)); else if (what == 1) p->put("position", s.basePos + n->v3("amount") * k); else if (what == 2) p->put("rotation", s.baseRot + n->v3("amount") * (PI / 180 * k));
  else p->set(prop, Var::Float(what == 3 ? s.base * v : v));
  if (!end || !s.playing) return;
  s.done = true; s.playing = false; R.emitSignal(n, "finished"); const int a = n->i("at_end");
  if (a == 1 && (p->spatial() || p->is("Control"))) p->set("visible", Var::Bool(false)); else if (a == 2) R.queueFree(p != R.scene.get() ? p : n);
}
void advance(Runtime& R, Node* n, St& s, Kind k, double dt) {
  switch (k) { case ROTATOR: rotator(n, s, dt); break; case OSCILLATOR: oscillator(R, n, s, dt); break; case PATH: pathFollow(R, n, s, dt); break; case FLICKER: flicker(n, s, dt); break;
    case ANIM: animation(R, n, s, dt); break; case PARTICLES: particles::advance(n, dt); break; case OVERTIME: overTime(R, n, s, dt); break; case CHARACTER: stroll(R, n, s, dt); break; default: break; }
}
double nextEvent(Node* n, const St& s, Kind k) {
  const double never = 1e30; if (!s.playing) return never;
  if (k == OSCILLATOR) return s.wait + (s.dir > 0 ? 1 - s.t : s.t) * std::max(n->f("duration"), .001f);
  if (k == PATH && n->i("loop_mode") == 2) { const double v = n->f("speed") * s.dir; return v > 0 ? (s.pathLen - s.phase) / v : v < 0 ? s.phase / -v : never; }
  if (k == ANIM) { const anim::Anim* a = anim::find(s.anims, s.anim); const double v = n->f("speed_scale") * s.dir; return !a || a->loop || v == 0 ? never : v > 0 ? (a->length - s.t) / v : s.t / -v; }
  if (k == OVERTIME && n->i("repeat") == 0) return n->f("duration") - s.t;
  return never;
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
  for (const Unit& u : R.beh.units) { Node* q = u.n; if (!q || u.kind != SHAKE) continue;   // тряска камер рядом
    if (q->freed || !q->b("on_explosions") || !q->parent || !q->parent->spatial()) continue;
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
bool strolls(Node* n, const St& s) { const int m = n->i("control"); return !s.prog.active() && s.vy == 0 && (m == 0 || m == 2) && !(s.halted && m == 2); }   // идёт по простому плану — можно считать формулой
static const St::Traits& traits(Node* n, St& s) {
  St::Traits& t = s.traits; if (t.ver == n->ver) return t; t.ver = n->ver; t.mode = n->i("control"); t.walk = n->f("walk_speed"); t.run = std::max(n->f("run_speed"), t.walk); t.jump = n->f("jump_height"); t.far = n->f("run_distance"); t.stop = n->f("stop_distance");
  t.over = n->b("jump_over"); t.avoid = n->b("avoid"); return t;
}
static bool autoWants(Node* n, St& s) { return s.hasGoal || traits(n, s).mode != 0 || s.moved || s.prog.active() || s.vy != 0; }
static void pickGoal(Runtime& R, Node* n, St& s) {   // новое место для прогулки
  uint64_t k = n->id * 2654435761u + (uint64_t)R.physFrames * 40503u; float a = (float)(k % 628) * .01f, r = n->f("radius") * (.35f + .65f * (float)((k / 628) % 100) * .01f);
  s.goal = s.home + vec3(std::cos(a) * r, 0, std::sin(a) * r); s.hasGoal = true; s.goalRun = (k / 62800) % 6 == 0;
}
static void rest(Runtime& R, Node* n, St& s) { s.hasGoal = false; s.pause = 1.5f + (float)((n->id * 7 + R.physFrames) % 20) * .1f; R.emitSignal(n, "arrived"); }
static Node* bodyOf(Node* n) { return n->parent && n->parent->is("CharacterBody3D") ? n->parent : n; }
// Прогулка без зрителей: тот же план (цель, шаг, отдых, препятствия), но кусками по нескольку метров — один луч вперёд и один под ноги вместо десятка лучей каждый шаг
static void stroll(Runtime& R, Node* n, St& s, double h) {
  const int mode = n->i("control"); if (!s.hasGoal && mode != 2) return;
  Node* actor = bodyOf(n); vec3 p = n->global().pos(); if (!s.homeSet) { s.homeSet = true; s.home = p; }
  const float walk = std::max(n->f("walk_speed"), .01f), run = std::max(n->f("run_speed"), walk), far = n->f("run_distance"); const vec3 was = p; bool through = false;
  std::vector<uint64_t> skip; for (Node* q = actor; q; q = q->parent) skip.push_back(q->id); actor->walk([&](Node* q) { skip.push_back(q->id); });
  s.walk = {};
  for (int guard = 0; h > 1e-6 && guard < 400; guard++) {
    if (!s.hasGoal) { if (mode != 2) break; const double d = std::min(h, (double)std::max(s.pause, 0.f)); s.pause -= (float)d; h -= d; if (s.pause <= 1e-6f) pickGoal(R, n, s); continue; }
    vec3 d = s.goal - p; d.y = 0; const float dist = length(d); if (dist <= .25f) { rest(R, n, s); continue; } d = d / dist;
    const bool fast = s.goalRun || dist > far; const float sp = fast ? run : walk, len = std::min({fast && !s.goalRun ? dist - far + .01f : dist - .249f, (float)(sp * h), 4.f}); h -= len / sp; s.walk = d * sp;
    phys::Hit hit; if (R.world.raycast(p + vec3(0, .6f, 0), p + vec3(0, .6f, 0) + d * (len + .3f), hit, skip) && hit.normal.y < .7f) {
      if (mode == 2) { p = p + d * std::max(hit.t - .35f, 0.f); s.hasGoal = false; s.pause = .3f; s.walk = {}; } else p = p + d * len, through = true;   // к цели идёт в обход — считаем, что обошёл
    } else p = p + d * len;
    if (R.world.raycast(p + vec3(0, .55f + len, 0), p - vec3(0, 100, 0), hit, skip)) p.y = hit.pos.y;
  }
  for (int i = 0; through && i < 40; i++) { if (R.world.overlapSphere(p + vec3(0, .9f, 0), .3f).empty()) break; vec3 d = s.goal - p; d.y = 0; if (length(d) < .5f) break; p = p + normalize(d) * .5f; }   // не оказаться внутри стены
  s.vy = 0; s.moved = length(s.walk) > .02f; s.stuckPos = p; s.stuckT = s.avoidT = 0; if (length(p - was) > 1e-5f) actor->setGlobalPos(p + (actor == n ? vec3() : actor->global().pos() - was));
}
static void autoCharacter(Runtime& R, Node* n, St& s, float h) {
  if (!autoWants(n, s)) return;
  Node* actor = n->parent && n->parent->is("CharacterBody3D") ? n->parent : n;
  bool body = actor != n;
  vec3 feet = n->global().pos();
  if (!s.homeSet) { s.homeSet = true; s.home = feet; s.stuckPos = feet; }
  const St::Traits T = traits(n, s); const int mode = T.mode; float walk = T.walk, run = T.run, g = std::max(length(R.world.gravity), .01f);
  auto flat = [](vec3 v) { v.y = 0; return v; };
  auto norm = [](vec3 v) { float l = length(v); return l > 1e-5f ? v / l : vec3(0, 0, 0); };
  Node* tgt = mode == 1 ? target(R, n, s) : nullptr;
  // лучи не должны задевать самого себя (и цель, к которой идём)
  std::vector<uint64_t> list; Node* also = nullptr;
  auto skip = [&]() -> const std::vector<uint64_t>& { if (list.empty()) { for (Node* q = actor; q; q = q->parent) list.push_back(q->id); for (Node* t : {actor, tgt, also}) if (t) t->walk([&](Node* q) { list.push_back(q->id); }); } return list; };   // собирается, только если дойдёт до лучей
  const crowd::Config& cc = R.cfg.crowd; bool wall = false; const bool many = cc.on && R.crowd.agents >= cc.minGroup; const crowd::Soul soul = many ? crowd::soulOf(n->id, cc) : crowd::Soul(); const float jh = T.jump; walk *= soul.pace; run *= soul.pace;

  vec3 dir(0, 0, 0); float speed = 0; bool jump = false;
  bool ground = body ? R.world.st(actor).onFloor : s.vy == 0;
  auto held = [&](const char* k) { int i = game::keyCode(k); return i >= 0 && i < 1024 && R.key[i]; };
  if (s.prog.active() && mode == 3 && (held("w") || held("a") || held("s") || held("d") || held("up") || held("down") || held("left") || held("right") || held("space"))) cancelCommand(R, n);
  CharStep cs; bool command = s.prog.active();
  if (command) { commandStep(R, n, s, h, ground, cs); dir = cs.dir; speed = cs.speed; jump = cs.jump > 0; if (cs.skip) { auto it = R.nodes.find(cs.skip); if (it != R.nodes.end()) also = it->second; } }
  auto toward = [&](vec3 p, float stop, bool fast) {   // true — ещё идти
    vec3 d = flat(p - feet); float dist = length(d); if (dist <= stop) return false;
    dir = norm(d); speed = fast || dist > T.far ? run : walk;
    if (!fast && speed == walk) speed = std::min(walk, std::max((dist - stop) * 3.f, .5f));   // у цели притормаживает
    return true;
  };
  if (mode == 4 && R.physJustP[600]) { cancelCommand(R, n); command = false;   // клик левой кнопкой: идти туда
    mat4 IVP = inverse(R.proj * R.view); float x = R.mouse.x / std::max(R.vpSize.x, 1.f) * 2 - 1, y = R.mouse.y / std::max(R.vpSize.y, 1.f) * 2 - 1;
    vec4 a = IVP * vec4(x, y, 1, 1), b = IVP * vec4(x, y, .001f, 1); vec3 o = a.xyz() / a.w, d = normalize(b.xyz() / b.w - o);
    phys::Hit hit; if (R.world.raycast(o, o + d * 500.f, hit, skip())) { s.goal = hit.pos; s.hasGoal = true; s.goalRun = false; }
  }
  if ((R.physFrames + n->id) % 3 == 0 || h > .03f) s.crush = crowd::push(R, n, feet, s.steer, s.queue); bool queue = s.queue; const vec3 crush = s.crush;   // соседей смотрит 20 раз в секунду
  auto sway = [&](vec3 d) {   // не строем: каждый чуть забирает в свою сторону
    const float a = soul.side * (.18f + .22f * std::sin(soul.phase + (float)R.time * (.5f + soul.nerve))), c0 = std::cos(a), s0 = std::sin(a); const vec3 d2{d.x * c0 + d.z * s0, 0, -d.x * s0 + d.z * c0}; return crowd::open(R, feet, d2, 1) ? d2 : d; };
  const float ring = .4f + std::sqrt((float)R.crowd.agents) * cc.space * .6f;   // на сколько толпа разрастается вокруг цели
  auto led = [&](uint64_t key, vec3 to) {   // куда шагать, решает общее поле; спрашивает о нём каждый в свой момент
    if (!cc.on) return; s.steerT -= h; if (s.steerT <= 0) { s.steerT = cc.think * (.6f + .8f * soul.nerve); s.led = crowd::steer(R, key, to, feet, T.over ? jh : 0, s.lost && T.avoid, s.steer, s.hop) != 0; if (!s.led) s.steer = dir; else if (many) s.steer = sway(s.steer); }
    if (s.led) { dir = s.steer; jump |= s.hop && ground; }
  };
  if (command || (s.halted && mode != 3)) {   // выполняет команду или ему велели стоять
  } else if (s.hasGoal) {
    const float left = length(flat(s.goal - feet));
    if (!toward(s.goal, .25f, s.goalRun) || (queue && left < ring)) { rest(R, n, s); speed = 0; s.lost = s.led = false; s.arrived = true; } else { s.arrived = false; if (mode != 2 || s.lost) led(crowd::keyOf(s.goal), s.goal); else s.led = false; }
  } else if (mode == 1 && tgt && tgt->spatial()) {
    vec3 tp = tgt->global().pos(); float stop = T.stop;
    bool was = length(s.walk) > .05f;
    const float left = length(flat(tp - feet)); if (left > stop + (s.arrived ? ring + .8f : ring)) queue = false;
    if (!toward(tp, was ? stop : stop + .4f, false) || queue || (s.arrived && left < stop + ring + .4f)) { speed = 0; if (!s.arrived) { if (was) R.emitSignal(n, "arrived"); s.arrived = true; s.react = soul.delay; } s.lost = false; if (!was) autochar::lookTo(n, flat(tp - feet)); }
    else if (s.arrived && (s.react -= h) > 0) speed = 0;   // цель ушла — каждый замечает это в свой миг
    else { s.arrived = false; led(tgt->id, tp); }
  } else if (mode == 2) {   // гуляет: выбрал место — дошёл — постоял — выбрал другое
    s.pause -= h;
    if (s.pause <= 0) {
      pickGoal(R, n, s);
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
  if (speed > 0 && !(s.led && !command && mode != 3) && (command ? cs.avoid : mode != 3)) {
    float look = .45f + speed * .22f;
    auto clear = [&](vec3 d, float y) { if (y <= .3f && crowd::open(R, feet, d, look)) return true; wall = true; vec3 side = cross(vec3(0, 1, 0), d) * .22f; for (float k : {-1.f, 0.f, 1.f}) { vec3 from = feet + side * k + vec3(0, y, 0); phys::Hit hit; if (R.world.raycast(from, from + d * look, hit, skip()) && hit.normal.y < .7f) return false; } return true; };
    if (s.avoidT > 0) { s.avoidT -= h; float c0 = std::cos(s.avoidAng), s0 = std::sin(s.avoidAng); dir = {dir.x * c0 + dir.z * s0, 0, -dir.x * s0 + dir.z * c0}; }
    float dist = command ? cs.dist : s.hasGoal ? length(flat(s.goal - feet)) : tgt ? length(flat(tgt->global().pos() - feet)) : 1e9f;
    if (dist > .7f && !clear(dir, .3f)) {
      if (T.over && jh > .2f && clear(dir, jh)) { if (ground) jump = true; }
      else if (T.avoid && s.avoidT <= 0) {
        for (float a : {.6f, -.6f, 1.2f, -1.2f, 1.9f, -1.9f, 2.6f}) { float c0 = std::cos(a), s0 = std::sin(a); vec3 d2{dir.x * c0 + dir.z * s0, 0, -dir.x * s0 + dir.z * c0};
          if (clear(d2, .3f)) { s.avoidAng = a; s.avoidT = .45f; dir = d2; break; } }
      }
    }
    // застрял: долго почти не сдвигается
    s.stuckT += h; if (s.stuckT > 1.2f) { if (length(flat(feet - s.stuckPos)) < std::min(.35f, speed * .25f)) { if (mode == 2 && !command) { s.hasGoal = false; s.pause = .2f; } else if (cc.on && !command && !s.lost) s.lost = true; else if (ground && T.over) jump = true; } s.stuckT = 0; s.stuckPos = feet; }
  } else { s.stuckT = 0; s.stuckPos = feet; s.avoidT = 0; }

  vec3 want = dir * speed;
  if (dot(crush, crush) > (speed > 0 ? 1e-4f : .07f) && !command && mode != 3) { const vec3 w2 = want + crush * (walk * .9f); const float l = length(w2); if (l > 1e-3f && (body || crowd::open(R, feet, w2 / l, .3f))) want = w2; }   // расступиться, но не в стену
  vec3 dv = want - s.walk; float dl = length(dv), step = 14.f * h; s.walk = dl <= step || cs.air ? want : s.walk + dv * (step / dl);
  if (many && ground && !jump && !body && !command && mode != 3) crowd::slide(R, feet, s.walk);
  float jumpV = cs.jump > 0 ? cs.jump : std::sqrt(2 * g * T.jump * 1.15f);
  s.moved = speed > 0 || length(s.walk) > .02f;
  if (body) {
    vec3 v = actor->v3("velocity"); v.x = s.walk.x; v.z = s.walk.z;
    if (jump && ground) { v.y = jumpV; R.world.st(actor).onFloor = false; }
    else if (ground && v.y < 0) v.y = 0;
    v = v + R.world.gravity * h; actor->set("velocity", Var::Vec3(v)); R.world.moveAndSlide(actor, h);
  } else {   // без физического тела: сам стоит на полу (луч вниз), идёт по ступенькам и падает
    if (jump && ground) s.vy = jumpV;
    else if (!ground && !command && mode != 3 && s.moved) { const vec3 a = feet + vec3(0, .25f, 0), d = norm(s.walk); phys::Hit w; if (R.world.raycast(a, a + d * (.3f + length(s.walk) * h), w, skip()) && w.normal.y < .7f) s.walk = {}; }   // в прыжке сквозь стену не пролетает
    vec3 p = feet + s.walk * h;
    float fy; if (!jump && s.vy == 0 && !wall && crowd::flat(R, p, fy) && std::fabs(fy - p.y) < .4f) { p.y = fy; if (length(p - feet) > 1e-5f) actor->setGlobalPos(p); return; }   // ровный пол знают все
    phys::Hit hit; bool has = R.world.raycast(p + vec3(0, .55f, 0), p + vec3(0, -100.f, 0), hit, skip());
    if (has && s.vy <= 0 && p.y - hit.pos.y < (s.vy == 0 ? .4f : .02f - s.vy * h)) { p.y = hit.pos.y; s.vy = 0; }
    else if (has || s.vy > 0) { s.vy -= g * h; p.y += s.vy * h; if (has && s.vy <= 0 && p.y < hit.pos.y) { p.y = hit.pos.y; s.vy = 0; } }
    else s.vy = 0;
    if (length(p - feet) > 1e-5f) actor->setGlobalPos(p);
  }
}
bool autoWalk(Runtime& R, Node* n, vec3 point, bool fast) {
  if (!n || n->type != "AutoCharacter3D") return false; lazy::wake(R, n); cancelCommand(R, n); St& s = R.beh.st[n->id]; s.halted = false; s.goal = point; s.hasGoal = true; s.goalRun = fast; return true;
}
void autoStop(Runtime& R, Node* n) { if (n && n->type == "AutoCharacter3D") { lazy::wake(R, n); cancelCommand(R, n); St& s = R.beh.st[n->id]; s.hasGoal = false; s.pause = 3; } }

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
  if (n->type != "AnimationPlayer") return false; lazy::wake(R, n); St& s = animSt(R, n);
  std::string name = name0.empty() ? (s.anim.empty() && !s.anims.empty() ? s.anims[0].name : s.anim) : name0;
  const anim::Anim* a = anim::find(s.anims, name); if (!a) { R.error("AnimationPlayer " + n->name + ": нет анимации «" + name + "»"); return false; }
  dir = dir < 0 ? -1 : 1; bool same = name == s.anim, fresh = !same || s.done || (!s.playing && s.t == 0 && dir > 0);
  if (!same || s.done) s.t = dir > 0 ? 0 : a->length;
  s.anim = name; s.dir = dir; s.playing = true; s.done = false; n->set("current_animation", Var::Str(name)); anim::apply(n, *a, (float)s.t);
  if (fresh) R.emitSignalVar(n, "animation_started", Var::Str(name));
  return true;
}
void animStop(Runtime& R, Node* n, bool reset) { lazy::wake(R, n); St& s = R.beh.st[n->id]; s.playing = false; if (reset) { s.t = 0; s.done = false; } }
void animSeek(Runtime& R, Node* n, float t) { lazy::wake(R, n); St& s = animSt(R, n); s.t = std::max(t, 0.f); s.done = false; if (const anim::Anim* a = anim::find(s.anims, s.anim)) { s.t = std::min(s.t, (double)a->length); anim::apply(n, *a, (float)s.t); } }
bool animPlaying(Runtime& R, Node* n) { lazy::touch(R, n); auto it = R.beh.st.find(n->id); return it != R.beh.st.end() && it->second.playing; }
float animPosition(Runtime& R, Node* n) { lazy::touch(R, n); auto it = R.beh.st.find(n->id); return it == R.beh.st.end() ? 0.f : (float)it->second.t; }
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
  for (const Unit& u : R.beh.units) if (u.kind == LIVE && u.n && !u.n->freed && u.n->inTree) layer.apply(u.n, u.s->live, interp);
}
bool liveKick(Runtime& R, Node* n, vec3 velocity) {
  if (n->type != "LiveAnimation3D") return false; live::kick(R.beh.st[n->id].live, velocity); return true;
}
void shake(Runtime& R, Node* n, float amount) { St& s = R.beh.st[n->id]; s.base = clampf(s.base + amount, 0, 1); }
static float wobble(double t, float seed) { return (float)(std::sin(t * 1.0 + seed) * .5 + std::sin(t * 2.31 + seed * 3.7) * .3 + std::sin(t * 4.79 + seed * 7.1) * .2); }
mat4 cameraShake(Runtime& R, const Node* cam) {
  mat4 M; if (!cam) return M;
  for (auto& c : cam->children) { if (c->freed || c->type != "CameraShake") continue; auto it = R.beh.st.find(c->id); if (it == R.beh.st.end() || it->second.base <= 0) continue;
    float k = it->second.base * it->second.base, a = c->f("strength") * k * R.cfg.shakeScale; double ph = it->second.phase * c->f("frequency");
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
