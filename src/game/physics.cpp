#include "physics.h"
#include "../scene/fluid.h"
#include "../scene/world.h"
#include "../core/jobs.h"
#include <algorithm>
#include <cstring>
#include <map>

namespace phys {
// ---------------- дерево коробок ----------------
static AABB join(AABB a, const AABB& b) { a.add(b.lo); a.add(b.hi); return a; }
static float area(const AABB& b) { vec3 d = b.hi - b.lo; return d.x * d.y + d.y * d.z + d.z * d.x; }
static bool inside(const AABB& b, const AABB& r) { return b.lo.x >= r.lo.x && b.lo.y >= r.lo.y && b.lo.z >= r.lo.z && b.hi.x <= r.hi.x && b.hi.y <= r.hi.y && b.hi.z <= r.hi.z; }
int BoxTree::alloc() { if (spare < 0) { n.emplace_back(); return (int)n.size() - 1; } int i = spare; spare = n[i].p; n[i] = N(); return i; }
void BoxTree::refit(int i) {
  for (; i >= 0; i = n[i].p) {
    // поворот: ребёнок меняется местами с внуком с другой стороны, если от этого поверхность меньше
    float best = 0; int up = -1, down = -1;
    for (int s = 0; s < 2; s++) { int b = s ? n[i].r : n[i].l, c = s ? n[i].l : n[i].r; if (n[c].l < 0) continue; float a = area(n[c].b);
      for (int k = 0; k < 2; k++) { int g = k ? n[c].r : n[c].l, o = k ? n[c].l : n[c].r; float q = a - area(join(n[b].b, n[o].b)); if (q > best) { best = q; up = g; down = b; } } }
    if (up >= 0) { int c = n[up].p; (n[i].l == down ? n[i].l : n[i].r) = up; (n[c].l == up ? n[c].l : n[c].r) = down; n[up].p = i; n[down].p = c; n[c].b = join(n[n[c].l].b, n[n[c].r].b); }
    n[i].b = join(n[n[i].l].b, n[n[i].r].b);
  }
}
int BoxTree::insert(const AABB& b, int id) {
  int leaf = alloc(); n[leaf].b = b; n[leaf].id = id; if (root < 0) { root = leaf; return leaf; }
  int i = root;
  while (n[i].l >= 0) { float all = area(join(n[i].b, b)), grow = 2 * (all - area(n[i].b)), c[2];
    for (int k = 0; k < 2; k++) { const N& ch = n[k ? n[i].r : n[i].l]; c[k] = grow + area(join(ch.b, b)) - (ch.l < 0 ? 0 : area(ch.b)); }
    if (2 * all < c[0] && 2 * all < c[1]) break; i = c[0] < c[1] ? n[i].l : n[i].r; }
  int p = alloc(), up = n[i].p; n[p].p = up; n[p].l = i; n[p].r = leaf; n[i].p = n[leaf].p = p;
  if (up < 0) root = p; else (n[up].l == i ? n[up].l : n[up].r) = p;
  refit(p); return leaf;
}
void BoxTree::remove(int leaf) {
  int p = n[leaf].p; auto drop = [&](int i) { n[i] = N(); n[i].p = spare; spare = i; }; drop(leaf); if (p < 0) { root = -1; return; }
  int s = n[p].l == leaf ? n[p].r : n[p].l, up = n[p].p; drop(p); n[s].p = up; if (up < 0) root = s; else { (n[up].l == p ? n[up].l : n[up].r) = s; refit(up); }
}

// ---------------- сборка тел из узлов ----------------
mat4 unscaled(const mat4& G, vec3& s) {
  vec3 a[3]; int bad = 0; for (int c = 0; c < 3; c++) { a[c] = G.col(c); s[c] = length(a[c]); if (s[c] > 1e-8f) a[c] = a[c] / s[c]; else bad |= 1 << c; }
  for (int c = 0; bad && c < 3; c++) if (bad & 1 << c) {   // нулевой масштаб по оси: ось достраивается перпендикуляром к остальным
    int u = (c + 1) % 3, w = (c + 2) % 3; vec3 x = bad & 1 << u ? vec3() : a[u], y = bad & 1 << w ? vec3() : a[w]; vec3 k = dot(x, x) > 0 && dot(y, y) > 0 ? cross(x, y) : vec3();
    if (dot(k, k) < 1e-12f) { vec3 e = dot(x, x) > 0 ? x : y; k = dot(e, e) > 0 ? cross(e, std::fabs(e.x) < .9f ? vec3(1, 0, 0) : vec3(0, 1, 0)) : vec3(c == 0, c == 1, c == 2); }
    a[c] = normalize(k); bad &= ~(1 << c); }
  return rigid({{a[0], a[1], a[2]}}, G.pos());
}
static uint64_t mix(uint64_t h, uint64_t v) { h = (h ^ v) * 0x9e3779b97f4a7c15ull; return h ^ h >> 29; }
// форма по сетке модели (родителя тела или соседей формы) в осях тела: одна на все одинаковые копии
struct MeshShape { std::shared_ptr<TriMesh> tm; std::shared_ptr<Hull> hull; };
static MeshShape meshShape(const Body& b, bool hull) {
  static std::map<uint64_t, MeshShape> cache; uint64_t h = hull; std::vector<std::pair<Node*, mat4>> parts; mat4 I = rigidInv(b.R);
  for (Node* m : b.src) if (m->type == "MeshInstance3D") { mat4 M = I * m->globalRef(); for (float v : M.m) h = mix(h, (uint64_t)std::llround(v * 1e5)); parts.push_back({m, M});
    for (const char* k : {"mesh", "size", "plane_size", "radius", "height", "mesh_file", "subdivide", "radial_segments", "rings", "top_radius", "bottom_radius", "left_to_right", "inner_radius", "outer_radius"}) h = mix(h, std::hash<std::string>()(m->get(k).text())); }
  if (parts.empty()) return {}; auto it = cache.find(h); if (it != cache.end()) return it->second;
  std::vector<vec3> v; for (auto& p : parts) { size_t k = v.size(); world::triangles(p.first, v); for (; k < v.size(); k++) v[k] = xformPoint(p.second, v[k]); }
  MeshShape r; if (hull) { r.hull = std::make_shared<Hull>(); if (v.empty() || !r.hull->build(v)) r.hull = nullptr; } else { r.tm = std::make_shared<TriMesh>(); r.tm->v.swap(v); r.tm->build(); }
  if (cache.size() > 256) for (auto e = cache.begin(); e != cache.end();) { if (e->second.tm.use_count() + e->second.hull.use_count() <= 1) e = cache.erase(e); else ++e; }
  return cache[h] = r;
}
void World::build(Body& b) {   // формы, масса и инерция — в осях тела
  b.shapes.clear(); mat4 I = rigidInv(b.R);
  for (Node* c : b.src) { if (c->type != "CollisionShape3D" || c->freed || c->b("disabled")) continue;
    Shape s; s.node = c; s.type = c->i("shape"); vec3 sc; s.L = I * unscaled(c->globalRef(), sc);
    if (s.type == 0) s.half = c->v3("size") * .5f * sc;
    else if (s.type == 1) s.r = c->f("radius") * std::max(sc.x, std::max(sc.y, sc.z));
    else if (s.type <= 3) { s.r = c->f("radius") * std::max(sc.x, sc.z); s.h = c->f("height") * sc.y; if (s.type == 2) s.h = std::max(s.h, s.r * 2); }
    else { if (s.type == 4 && b.kind != 0) s.type = 5; MeshShape m = meshShape(b, s.type == 5); s.tm = m.tm; s.hull = m.hull; s.L = mat4(); if (!s.tm && !s.hull) continue; }   // сетка — только у неподвижных, у остальных — её оболочка
    b.shapes.push_back(std::move(s)); }
}
static void massOf(Body& b) {
  float all = 0; m3 I = m3diag({}); vec3 com; struct P { float v; vec3 c; m3 I; }; std::vector<P> ps;
  for (auto& s : b.shapes) if (s.type != 4) { P p; unitInertia(s, p.v, p.c, p.I); p.v = std::max(p.v, 1e-9f); m3 R = rotOf(s.L); p.c = xformPoint(s.L, p.c); p.I = R * p.I * m3T(R); all += p.v; com += p.c * p.v; ps.push_back(p); }
  com = all > 0 ? com / all : com; auto steiner = [](vec3 o, float m) { return (m3diag(vec3(dot(o, o))) + m3outer(o, o) * -1.f) * m; };   // теорема Штейнера
  for (auto& p : ps) { float m = b.mass * p.v / all; I = I + p.I * m + steiner(p.c - com, m); }
  I = (I + steiner(b.comOff, b.mass)) * b.iscale; b.Il = I; vec3 d(I.c[0].x, I.c[1].y, I.c[2].z), o(I.c[0].y, I.c[1].z, I.c[2].x); float hi = std::max(d.x, std::max(d.y, d.z)); b.gyro = !b.lockRot && !ps.empty() && (std::min(d.x, std::min(d.y, d.z)) < hi * .98f || length(o) > hi * .01f);
  b.com = com + b.comOff; b.im = 1 / b.mass; b.iIl = b.lockRot || ps.empty() ? m3diag({}) : m3inv(I);
}
void World::readProps(Body& b) {
  const Node* n = b.n; b.ver = n->ver; b.layer = (uint32_t)std::max(n->i("collision_layer"), 0); b.mask = (uint32_t)std::max(n->i("collision_mask"), 0);
  b.friction = b.kind == 1 ? .5f : std::max(n->f("friction"), 0.f); b.bounce = n->f("bounce");
  if (b.kind == 0) { b.cv = n->v3("constant_linear_velocity"); b.cw = n->v3("constant_angular_velocity"); }
  if (b.kind == 1) b.v = n->v3("velocity");
  if (b.kind != 2) return;
  vec3 v = n->v3("linear_velocity"), w = n->v3("angular_velocity"); if (length(v - b.v) + length(w - b.w) > 1e-6f) { b.v = v; b.w = w; b.s.sleep = 0; }
  bool fr = n->b("freeze"); if (fr != b.freeze) { b.freeze = fr; b.s.sleep = 0; if (!b.shapes.empty()) wake(b.box); }
  b.mass = std::max(n->f("mass") * cfg.massScale, .001f); b.gscale = n->f("gravity_scale"); b.ld = n->f("linear_damp"); b.ad = n->f("angular_damp"); b.roll = n->f("rolling_friction");
  b.maxV = std::max(n->f("max_linear_velocity"), 0.f); b.maxW = std::max(n->f("max_angular_velocity"), 0.f); b.F = n->v3("constant_force"); b.T = n->v3("constant_torque");
  b.ccd = n->b("continuous_cd"); b.canSleep = n->b("can_sleep"); b.lockRot = n->b("lock_rotation"); b.comOff = n->v3("center_of_mass"); b.iscale = std::max(n->f("inertia_scale"), .01f);
  b.lockL = {n->b("lock_linear_x") ? 0.f : 1.f, n->b("lock_linear_y") ? 0.f : 1.f, n->b("lock_linear_z") ? 0.f : 1.f};
  b.lockA = {n->b("lock_angular_x") ? 0.f : 1.f, n->b("lock_angular_y") ? 0.f : 1.f, n->b("lock_angular_z") ? 0.f : 1.f};
  b.locked = dot(b.lockL, b.lockL) + dot(b.lockA, b.lockA) < 6; massOf(b);
}
void World::place(Body& b) { b.box = AABB(); for (auto& s : b.shapes) { s.R = b.R * s.L; fitBox(s); b.box = join(b.box, s.box); } }
void World::unlink(int i) {
  Body& b = bodies[i]; if (b.leaf < 0) return; auto drop = [&](int k) { auto& v = bodies[k].near; auto it = std::find(v.begin(), v.end(), i); if (it != v.end()) { *it = v.back(); v.pop_back(); } };
  if (b.kind == 2) { for (int k : b.near) if (bodies[k].kind == 2) drop(k); b.near.clear(); } else tree.query(tree.n[b.leaf].b, [&](int k) { if (bodies[k].kind == 2) drop(k); });
  tree.remove(b.leaf); b.leaf = -1;
}
void World::link(int i, float margin) {   // коробка в дереве — с запасом: пока тело не вышло из неё, ни дерево, ни соседи не меняются
  Body& b = bodies[i]; if (b.shapes.empty()) return unlink(i); if (hot.size() < bodies.size()) hot.resize(bodies.size()); hot[i] = {grow(b.box, margin), b.layer, b.mask, b.sv, b.dynamic()}; if (b.leaf >= 0 && inside(margin > 0 ? grow(b.box, margin) : b.box, tree.n[b.leaf].b)) return;
  unlink(i); const AABB f = grow(b.box, margin + (b.kind == 0 && !b.moved ? .001f : .05f + std::min(length(b.v), 20.f) * .04f)); if (b.kind != 3) tree.query(f, [&](int k) { Body& o = bodies[k]; if (o.kind == 3) return; if (o.kind == 2) o.near.push_back(i); if (b.kind == 2) b.near.push_back(k); });
  b.leaf = tree.insert(f, i);
}
bool World::refresh(Body& b) {   // узел изменился — тело собирается заново; иначе ничего не делается
  Node* n = b.n; const mat4& G = n->globalRef(); uint64_t s = 1; for (Node* c : b.src) s = mix(s, (uint64_t)c->ver << 32 | (c == n->parent ? n->tver : c->tver) << 1 | c->freed);
  bool pose = n->gcSig != b.gsig, shp = s != b.sig, prop = n->ver != b.ver; if (!pose && !shp && !prop) return false;
  if (pose) { vec3 sc; b.R = unscaled(G, sc); if (length(sc - b.scale) > 1e-5f * length(sc)) shp = true; b.scale = sc; if (!b.gsig) b.R0 = b.R; b.gsig = n->gcSig; b.q = quatFromMat(b.R); b.s.sleep = 0; }
  if (shp) { build(b); b.sig = s; b.s.sleep = 0; } if (prop || shp) readProps(b); if (pose || shp) place(b); return pose || shp;
}
static int kindOf(const Node* n) {
  static std::unordered_map<const ClassDef*, int> known; const ClassDef* c = n->cls(); auto it = known.find(c); if (it != known.end()) return it->second;
  int k = n->is("StaticBody3D") ? 0 : n->is("CharacterBody3D") ? 1 : n->is("RigidBody3D") ? 2 : n->is("CollisionObject3D") ? 3 : n->is("Joint3D") ? 4 : -1; return known[c] = k;
}
void World::release(int i) {
  Body& b = bodies[i]; if (b.leaf >= 0) { unlink(i); if (b.kind != 3) wake(b.box); }
  uint32_t g = b.gen + 1; b = Body(); b.gen = g; spare.push_back(i);
}
void World::gather(Node* r) {   // состав сцены изменился: какие узлы — тела и суставы
  ++epoch;
  auto visit = [&](auto& self, Node* n, bool inBody) -> void {
    int k = n->freed ? -1 : kindOf(n); if (k == 4) { JointRT& J = joints[n->id]; J.n = n; J.epoch = epoch; }
    if (k >= 0 && k < 4) {
      Body* b = body(n); if (b && b->kind != k) { release(n->phys); b = nullptr; }
      if (!b) { if (spare.empty()) { spare.push_back((int)bodies.size()); bodies.emplace_back(); } n->phys = spare.back(); spare.pop_back(); b = &bodies[n->phys]; b->n = n; b->kind = k; b->ver = ~n->ver; }
      b->epoch = epoch; b->alone = inBody; b->vehicle = n->type == "VehicleBody3D"; std::vector<Node*> src; bool mesh = false;
      for (auto& c : n->children) if (!c->freed && c->type == "CollisionShape3D") { src.push_back(c.get()); mesh |= c->i("shape") >= 4; }
      if (mesh) { b->alone = true; for (auto& c : n->children) if (!c->freed && c->type == "MeshInstance3D") src.push_back(c.get()); if (n->parent && n->parent->type == "MeshInstance3D") src.push_back(n->parent); }
      if (src != b->src) { b->src.swap(src); b->sig = 0; }
      inBody |= k == 2; }
    for (size_t i = 0; i < n->children.size(); i++) self(self, n->children[i].get(), inBody); };
  if (r) visit(visit, r, false);
  for (int i = 0; i < (int)bodies.size(); i++) if (bodies[i].kind >= 0 && bodies[i].epoch != epoch) release(i);
  for (auto it = joints.begin(); it != joints.end();) if (it->second.epoch != epoch) it = joints.erase(it); else ++it;
}
void World::sync(Node* r) {
  uint64_t v = Node::sver; if (r != root || v != seen) { root = r; seen = v; gather(r); }
  static thread_local std::vector<uint8_t> ch; ch.assign(bodies.size(), 0); const Node* warm = nullptr;
  for (auto& b : bodies) if (b.n && b.n->parent != warm) { warm = b.n->parent; if (warm) warm->globalRef(); }   // матрицы предков — заранее: дальше потоки их только читают
  auto one = [&, c = ch.data()](size_t i) { Body& b = bodies[i]; if (b.n && (b.kind == 1 || b.kind == 2) && b.sig && !b.alone) c[i] = refresh(b); };
  if (cfg.threads && bodies.size() > 512) jobs::each(bodies.size(), 128, one);
  for (int i = 0; i < (int)bodies.size(); i++) { Body& b = bodies[i]; if (!b.n) continue; bool was = b.leaf >= 0; AABB old = b.box;
    if (!(refresh(b) || ch[i])) { if (b.leaf >= 0) hot[i].layer = b.layer, hot[i].mask = b.mask; continue; }
    if ((b.kind == 0 || (b.kind == 2 && b.freeze)) && was) { b.moved = true; wake(join(old, b.box)); } link(i, 0); }
}
void World::clear() { World w; w.gravity = gravity; w.cfg = cfg; w.emit = std::move(emit); *this = std::move(w); }
void World::forgetFreed() {
  for (int i = 0; i < (int)bodies.size(); i++) if (bodies[i].n && bodies[i].n->freed) release(i);
  for (auto it = joints.begin(); it != joints.end();) if (it->second.n && it->second.n->freed) it = joints.erase(it); else ++it;
  for (auto& b : bodies) b.src.erase(std::remove_if(b.src.begin(), b.src.end(), [](Node* c) { return c->freed; }), b.src.end());
  for (auto& b : bodies) b.shapes.erase(std::remove_if(b.shapes.begin(), b.shapes.end(), [](const Shape& s) { return s.node && s.node->freed; }), b.shapes.end());
  seen = 0;
}
Body* World::body(const Node* n) { return n && n->phys >= 0 && n->phys < (int)bodies.size() && bodies[n->phys].n == n ? &bodies[n->phys] : nullptr; }
State& World::st(const Node* n) { static State none; Body* b = body(n); if (!b) none = State(); return b ? b->s : none; }
void World::wake(const AABB& q) { tree.query(grow(q, .05f), [&](int i) { if (bodies[i].kind == 2) bodies[i].s.sleep = 0; }); }

// ---------------- персонаж: движение до касания, остаток пути — вдоль препятствия ----------------
bool World::moveAndSlide(Node* n, float dt) {
  Body* me = body(n); vec3 vel = n->v3("velocity"); const vec3 vel0 = vel;
  if (me) refresh(*me); if (!me || me->shapes.empty()) { n->setGlobalPos(n->global().pos() + vel * dt); return false; }
  State& S = me->s; const bool was = S.onFloor; Body* fl = was ? at(S.floorId) : nullptr; S.onFloor = S.onWall = S.onCeil = false; S.floorId = 0;
  const float cosMax = std::cos(n->f("floor_max_angle")) - 1e-4f, snapLen = n->f("floor_snap_length"), stepH = n->f("max_step_height"), skin = std::max(cfg.characterSkin, 1e-5f);
  const float mass = std::max(n->f("mass"), .1f), pushK = std::max(n->f("push_force"), 0.f) * cfg.characterPush; const int maxSlides = clampi(n->i("max_slides"), 1, 32);
  const bool noSlope = n->b("floor_stop_on_slope"), slideCeil = n->b("slide_on_ceiling"); float rad = 1e9f; for (auto& s : me->shapes) rad = std::min(rad, s.type == 0 ? std::min(s.half.x, s.half.z) : s.r);
  auto shift = [&](vec3 d) { for (int k = 0; k < 3; k++) me->R.m[12 + k] += d[k]; for (auto& s : me->shapes) { for (int k = 0; k < 3; k++) s.R.m[12 + k] += d[k]; s.box.lo += d; s.box.hi += d; } me->box.lo += d; me->box.hi += d; };
  if (fl && n->b("ride_platforms")) {   // стоял на движущемся теле или поверхности со скоростью — едет вместе с ней
    vec3 p = me->R.pos(), d = xformPoint(fl->R * rigidInv(fl->R0), p) - p + (fl->cv + cross(fl->cw, p - fl->R.pos())) * dt; if (fl->kind != 2 && length(d) > 1e-7f && length(d) < 5) shift(d); }
  // все тела на пути — один раз
  static thread_local std::vector<int> cand; cand.clear(); AABB q = grow(me->box, .05f + length(vel) * dt + std::max(snapLen + length(vel) * dt * 1.2f, 0.f) + std::max(stepH, 0.f) + rad); int mi = n->phys;
  tree.query(q, [&](int i) { const Body& b = bodies[i]; if (i != mi && b.kind != 3 && layersHit(*me, b) && boxHit(q, b.box)) cand.push_back(i); });
  struct H { float t = 1; vec3 n; int b = -1; };
  auto sweep = [&](vec3 d) { H h; float t; vec3 nn, p; for (auto& a : me->shapes) for (int i : cand) for (auto& o : bodies[i].shapes) if (castShape(a, d, o, t, nn, p) && t < h.t) h = {t, nn, i}; return h; };
  auto go = [&](vec3 d, const H& h) { float k = h.b < 0 ? 1.f : std::max(h.t - skin / std::max(length(d), 1e-9f), 0.f); shift(d * k); return k; };   // подойти, оставив зазор
  bool hitAny = false;
  auto floorIs = [&](vec3 nn, int i) { S.onFloor = true; S.floorN = nn; S.floorId = i >= 0 ? key(i) : 0; if (vel.y < 0) vel.y = 0; };
  auto contact = [&](vec3 nn, int i) {   // пол, стена или потолок; толкаем твёрдое тело импульсом в точке касания
    hitAny = true; if (nn.y >= cosMax) { if (!noSlope) vel -= nn * std::min(dot(vel, nn), 0.f); floorIs(nn, i); }
    else { if (nn.y <= -.7f) { S.onCeil = true; if (!slideCeil) vel.x = vel.z = 0; } else { S.onWall = true; S.wallN = nn; if ((was || S.onFloor) && nn.y > 0) nn = normalize(vec3(nn.x, 0, nn.z)); }   // стоя на полу, по крутой стене не взбирается
      vel -= nn * std::min(dot(vel, nn), 0.f); }
    Body& o = bodies[i]; vec3 dir = -nn; dir.y = std::max(dir.y, 0.f); float dl = length(dir); if (!o.dynamic() || pushK <= 0 || dl < 1e-4f) return nn;
    dir = dir / dl; float want = clampf(dot(vel0, dir), 0, 8), have = dot(o.n->v3("linear_velocity"), dir); vec3 c = me->R.pos(); for (int k = 0; k < 3; k++) c[k] = clampf(c[k], o.box.lo[k], o.box.hi[k]);
    if (want > have) applyImpulse(o.n, dir * ((want - have) * std::min(o.mass, mass) * .5f * pushK), c - o.R.pos()); return nn; };
  // выйти из тел, внутри которых оказались (платформа, поднявшийся пол, появление в стене)
  for (int it = 0; it < 8; it++) { vec3 bn, nn; float bd = 0, d; int bi = -1; for (auto& a : me->shapes) for (int i : cand) for (auto& o : bodies[i].shapes) if (deepest(a, o, nn, d) && d > bd) { bd = d; bn = nn; bi = i; }
    if (bd < 1e-5f) break; contact(bn, bi); shift(bn * (bd + skin)); }
  // ступенька: поднять, продвинуть, опустить — если впереди на неё можно встать
  auto climb = [&](vec3 h) { float L = length(h); if (stepH <= 0 || L < 1e-6f) return false; const vec3 p0 = me->R.pos(); vec3 up(0, stepH, 0); auto back = [&](vec3 p) { shift(p - me->R.pos()); };
    float u = go(up, sweep(up)) * stepH; const vec3 p1 = me->R.pos(); vec3 far = h * (std::max(L, rad) / L); H f = sweep(far); if (f.t * length(far) < L * .5f) { back(p0); return false; }
    go(far, f); vec3 down(0, -u - skin * 2, 0); H t = sweep(down); if (t.b < 0 || t.n.y < cosMax || t.t * -down.y > u + skin) { back(p0); return false; }
    back(p1); go(h, sweep(h)); H g = sweep(down); go(down, g); floorIs(t.n, t.b); return true; };
  vec3 rem = vel * dt, plane[4]; int np = 0;
  for (int it = 0; it < maxSlides && dot(rem, rem) > 1e-12f; it++) {
    H h = sweep(rem); rem *= 1 - go(rem, h); if (h.b < 0) break;
    if (h.n.y < cosMax && h.n.y > -.1f && (was || S.onFloor) && !(bodies[h.b].dynamic() && pushK > 0) && climb({rem.x, 0, rem.z})) { hitAny = true; break; }
    vec3 m = contact(h.n, h.b);
    if (h.n.y >= cosMax && noSlope) rem.y = std::max(rem.y, -(rem.x * m.x + rem.z * m.z) / m.y); else rem -= m * std::min(dot(rem, m), 0.f);   // по полу — с той же скоростью вперёд
    for (int k = 0; k < np; k++) if (dot(rem, plane[k]) < -1e-6f) { vec3 e = cross(m, plane[k]); float L = dot(e, e); rem = L > 1e-6f ? e * (dot(rem, e) / L) : vec3(); }                       // угол — вдоль ребра
    if (np < 4) plane[np++] = m; }
  // прилипание к полу: спуск по склонам и ступенькам
  if (was && !S.onFloor && vel.y <= .01f && snapLen > 0) { vec3 d(0, -(snapLen + hypot2(vel.x, vel.z) * dt * 1.2f), 0); H h = sweep(d); if (h.b >= 0 && h.n.y >= cosMax) { go(d, h); floorIs(h.n, h.b); } }
  bool same = n->ver == me->ver; n->setGlobalPos(me->R.pos()); n->put("velocity", vel); n->globalRef(); me->gsig = n->gcSig; me->v = vel; if (same) me->ver = n->ver; link(mi, 0);
  return hitAny;
}

// ---------------- области ----------------
void World::areas() {
  struct Ev { Node* a; const char* s; uint64_t o; }; std::vector<Ev> ev; std::vector<uint64_t> now[2];
  for (int i = 0; i < (int)bodies.size(); i++) { Body& a = bodies[i]; if (a.kind != 3 || !a.n || !a.n->b("monitoring")) continue; now[0].clear(); now[1].clear();
    if (!a.shapes.empty()) tree.query(a.box, [&](int k) { Body& o = bodies[k]; if (k == i || !(a.mask & o.layer) || !boxHit(a.box, o.box)) return; vec3 n; float d;
      for (auto& x : a.shapes) for (auto& y : o.shapes) if (deepest(x, y, n, d) || (x.type == 4 && deepest(y, x, n, d))) { now[o.kind == 3].push_back(key(k)); return; } });
    for (int t = 0; t < 2; t++) { auto& was = t ? a.s.areas : a.s.overlaps; std::sort(now[t].begin(), now[t].end()); if (now[t] == was) continue;
      for (uint64_t k : now[t]) if (!std::binary_search(was.begin(), was.end(), k)) ev.push_back({a.n, t ? "area_entered" : "body_entered", k});
      for (uint64_t k : was) if (!std::binary_search(now[t].begin(), now[t].end(), k)) ev.push_back({a.n, t ? "area_exited" : "body_exited", k});
      was = now[t]; } }
  if (emit) for (auto& e : ev) if (Body* o = at(e.o)) emit(e.a, e.s, o->n);
}
void World::step(float dt) { solveRigid(dt); areas(); for (auto& b : bodies) if (b.moved || b.kind == 1) { b.R0 = b.R; b.moved = false; } }
std::vector<Node*> World::overlapping(Node* area) const { std::vector<Node*> r; World* w = const_cast<World*>(this); if (Body* a = w->body(area)) for (uint64_t k : a->s.overlaps) if (Body* o = w->at(k)) r.push_back(o->n); return r; }

// ---------------- импульсы, взрыв, лучи и пробные фигуры ----------------
void World::applyImpulse(Node* n, vec3 J, vec3 at_, vec3 angular) {
  Body* b = body(n); if (!n || n->b("freeze")) return; vec3 v = n->v3("linear_velocity"), L = cross(at_, J) + angular;
  if (b) { m3 R = rotOf(b->R); if (dot(at_, at_) > 0) L = cross(at_ - R * b->com, J) + angular; if (dot(L, L) > 0) n->put("angular_velocity", n->v3("angular_velocity") + R * (b->iIl * (m3T(R) * L))); b->s.sleep = 0; }
  n->put("linear_velocity", v + J / (b ? b->mass : std::max(n->f("mass"), .001f)));
}
int World::explode(vec3 c, float radius, float impulse, float upBias, uint32_t mask, bool characters) {
  std::vector<int> cand; int hit = 0; if (radius > 0) tree.query(grow({c, c}, radius), [&](int i) { if (bodies[i].layer & mask) cand.push_back(i); }); std::sort(cand.begin(), cand.end());
  for (int i : cand) { Body& b = bodies[i]; vec3 p = c; for (int k = 0; k < 3; k++) p[k] = clampf(c[k], b.box.lo[k], b.box.hi[k]); float d = length(p - c); if (d > radius || b.n->freed) continue;
    vec3 dir = normalize(normalize((b.box.lo + b.box.hi) * .5f - c) + vec3(0, std::max(upBias, 0.f), 0)); float k = 1 - sstep(0, 1, d / radius);   // мягкий спад к краю
    if (b.dynamic()) { applyImpulse(b.n, dir * (impulse * k), p - b.R.pos()); hit++; }
    else if (b.kind == 1 && characters) { b.n->put("velocity", b.n->v3("velocity") + dir * (impulse * k / std::max(b.n->f("mass"), .1f))); hit++; } }
  return hit;
}
static bool skip(const Body& b, const std::vector<uint64_t>& ex, uint32_t mask, bool ghosts = false) { return b.kind == 3 || (ghosts && b.kind == 1) || !(b.layer & mask) || (!ex.empty() && std::find(ex.begin(), ex.end(), b.n->id) != ex.end()); }
bool World::raycast(vec3 from, vec3 to, Hit& h, const std::vector<uint64_t>& ex, uint32_t mask) const {
  vec3 d = to - from; float L = length(d), best = 2; if (L < 1e-8f || tree.root < 0) return false;
  // ближние узлы дерева первыми; дальше найденного касания не смотрим
  vec3 inv{1 / (std::fabs(d.x) > 1e-20f ? d.x : 1e-20f), 1 / (std::fabs(d.y) > 1e-20f ? d.y : 1e-20f), 1 / (std::fabs(d.z) > 1e-20f ? d.z : 1e-20f)};
  auto enter = [&](const AABB& b) { float t0 = 0, t1 = 1; for (int i = 0; i < 3; i++) { float a = (b.lo[i] - from[i]) * inv[i], c = (b.hi[i] - from[i]) * inv[i]; t0 = std::max(t0, std::min(a, c)); t1 = std::min(t1, std::max(a, c)); } return t0 <= t1 * 1.000001f ? t0 : 3.f; };
  std::pair<int, float> st[256]; int sp = 0; st[sp++] = {tree.root, enter(tree.n[tree.root].b)};
  while (sp) { auto e = st[--sp]; if (e.second >= best || e.second > 1) continue; const BoxTree::N& x = tree.n[e.first];
    if (x.l >= 0) { float a = enter(tree.n[x.l].b), b = enter(tree.n[x.r].b); if (sp > 253) continue; if (a < b) { st[sp++] = {x.r, b}; st[sp++] = {x.l, a}; } else { st[sp++] = {x.l, a}; st[sp++] = {x.r, b}; } continue; }
    const Body& b = bodies[x.id]; if (skip(b, ex, mask, ghosts)) continue; float t; vec3 n; for (auto& s : b.shapes) if (enter(s.box) < best && castRay(from, d, s, t, n) && t < best) { best = t; h = {from + d * t, n, b.n, t * L}; } }
  return best <= 1;
}
bool World::cast(const Shape& s, vec3 d, Hit& h, const std::vector<uint64_t>& ex, uint32_t mask) const {
  float t, best = 2; vec3 n, p; AABB q = s.box; q.add(s.box.lo + d); q.add(s.box.hi + d);
  tree.query(s.box, [&](int i) { const Body& b = bodies[i]; if (!skip(b, ex, mask)) for (auto& o : b.shapes) if (deepest(s, o, n, t) && (best > 0 || t > h.t)) { best = 0; h = {s.R.pos(), n, b.n, t}; } });   // уже внутри
  if (best == 0) { h.t = 0; return true; }
  tree.query(q, [&](int i) { const Body& b = bodies[i]; if (!skip(b, ex, mask)) for (auto& o : b.shapes) if (castShape(s, d, o, t, n, p) && t < best) { best = t; h = {p, n, b.n, t * length(d)}; } });
  return best <= 1;
}
static Shape ball(vec3 c, float r) { Shape s; s.type = 1; s.r = std::max(r, 1e-4f); s.R = translate(c); fitBox(s); return s; }
bool World::sphereCast(vec3 from, vec3 to, float r, Hit& h, const std::vector<uint64_t>& ex, uint32_t mask) const { Shape s = ball(from, r); if (!cast(s, to - from, h, ex, mask)) return false; if (h.t == 0) h.pos = from - h.normal * s.r; return true; }
std::vector<Node*> World::overlap(Shape s, uint32_t mask) const {
  std::vector<int> c; std::vector<Node*> r; vec3 n; float d; fitBox(s);
  tree.query(s.box, [&](int i) { if (!skip(bodies[i], {}, mask, ghosts)) for (auto& o : bodies[i].shapes) if (deepest(s, o, n, d)) { c.push_back(i); break; } }); std::sort(c.begin(), c.end()); for (int i : c) r.push_back(bodies[i].n); return r;
}
std::vector<Node*> World::overlapSphere(vec3 c, float r, uint32_t mask) const { return overlap(ball(c, r), mask); }
std::vector<Node*> World::overlapBox(const mat4& xf, vec3 half, uint32_t mask) const { Shape s; vec3 sc; s.R = unscaled(xf, sc); s.half = half * sc; return overlap(s, mask); }

// ---------------- частицы жидкости и газа: тела рядом собираются раз за шаг, импульсы копятся и прикладываются в конце ----------------
struct FluidSolids : fluid::Solids {
  World& w; explicit FluidSolids(World& ww) : w(ww) {}
  struct BV { int i; vec3 v, av, J, L; bool hit; }; std::vector<BV> bv;
  void begin(const AABB& q) override { bv.clear(); w.tree.query(q, [&](int i) { const Body& b = w.bodies[i]; if (b.kind == 3) return; bv.push_back({i, b.cv, b.cw, {}, {}, false});
      if (b.kind == 2) { bv.back().v = b.n->v3("linear_velocity"); bv.back().av = b.n->v3("angular_velocity"); } else if (b.kind == 1) bv.back().v = b.n->v3("velocity"); }); }
  bool push(vec3 p, float r, vec3& n, float& depth, int& body) override { Shape s = ball(p, r); depth = 0; vec3 m; float d;
    for (size_t i = 0; i < bv.size(); i++) { const Body& b = w.bodies[bv[i].i]; if (boxHit(s.box, b.box)) for (auto& o : b.shapes) if (deepest(s, o, m, d) && d > depth) { depth = d; n = m; body = (int)i; } } return depth > 0; }
  vec3 velocity(int i, vec3 p) override { return bv[i].v + cross(bv[i].av, p - w.bodies[bv[i].i].R.pos()); }
  bool movable(int i) override { const Body& b = w.bodies[bv[i].i]; return b.kind == 1 || b.dynamic(); }
  void impulse(int i, vec3 J, vec3 at) override { BV& x = bv[i]; x.J += J; x.L += cross(at - w.bodies[x.i].R.pos(), J); x.hit = true; }
  void end() override { for (auto& x : bv) if (x.hit) { Node* n = w.bodies[x.i].n; if (w.bodies[x.i].kind == 2) { w.applyImpulse(n, x.J, {}, x.L); continue; }
      vec3 dv = x.J / std::max(n->f("mass"), 1.f); dv.y = std::max(dv.y, 0.f); n->put("velocity", n->v3("velocity") + dv * .5f); } }   // персонаж: вода тормозит и держит на плаву, но не вдавливает в пол
};
void World::stepFluids(Node* r, float dt) { FluidSolids fs(*this); fluid::step(r, dt, &fs); }

// ---------------- каркас формы для редактора ----------------
void shapeLines(const Node* s, std::vector<vec3>& L) {
  mat4 G = s->global(); int t = s->i("shape"); auto seg = [&](vec3 a, vec3 b) { L.push_back(xformPoint(G, a)); L.push_back(xformPoint(G, b)); };
  auto arc = [&](vec3 c, vec3 u, vec3 v, float r, int n, float a0 = 0, float a1 = TAU) { auto p = [&](int i) { float a = a0 + (a1 - a0) * i / n; return c + (u * std::cos(a) + v * std::sin(a)) * r; }; for (int i = 0; i < n; i++) seg(p(i), p(i + 1)); };
  const vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1); float r = s->f("radius"), h = t == 2 ? std::max(s->f("height") * .5f - r, 0.f) : s->f("height") * .5f;
  if (t == 0) { vec3 e = s->v3("size") * .5f; for (int i = 0; i < 8; i++) for (int k = 0; k < 3; k++) if (!(i & 1 << k)) { auto c = [&](int j) { return vec3(j & 1 ? e.x : -e.x, j & 2 ? e.y : -e.y, j & 4 ? e.z : -e.z); }; seg(c(i), c(i | 1 << k)); } }
  else if (t == 1) { arc({}, X, Z, r, 32); arc({}, X, Y, r, 32); arc({}, Y, Z, r, 32); }
  else if (t <= 3) for (float k : {1.f, -1.f}) { arc(Y * (h * k), X, Z, r, 32); for (vec3 a : {X, Z}) { seg(a * (r * k) - Y * h, a * (r * k) + Y * h); if (t == 2) arc(Y * (h * k), a, Y * k, r, 12, 0, PI); } }
}
}
