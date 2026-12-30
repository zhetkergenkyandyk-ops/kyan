#include "physics.h"
#include "../scene/fluid.h"
#include "../scene/world.h"
#include "../core/util.h"
#include "../core/bvh.h"
#include "../core/jobs.h"
#include <atomic>
#include <numeric>
#include <algorithm>
#include <cstring>
#include <unordered_set>

namespace phys {
// ---------------- треугольники с BVH (общий построитель core/bvh.h: тот же, что у лучей редактора) ----------------
struct TriMesh {
  std::vector<vec3> v;                 // по 3 вершины на треугольник (мир); после build() не меняется — дерево ссылается на него
  bvh::Tree tree; AABB box;
  int ntri() const { return (int)v.size() / 3; }
  void build() { tree.build(v.data(), nullptr, (uint32_t)ntri()); box = tree.box; }
  static bool ov(const AABB& a, const AABB& b) { return bvh::Tree::overlap(a, b); }
  template <class F> void query(const AABB& q, F&& f) const { tree.query(q, [&](uint32_t t) { f((int)t); }); }
};

static void setCol(mat4& R, int c, vec3 v) { R.m[c * 4] = v.x; R.m[c * 4 + 1] = v.y; R.m[c * 4 + 2] = v.z; }
static mat4 unscaled(const mat4& G, vec3& s) {
  mat4 R = G; int bad = 0;
  for (int c = 0; c < 3; c++) { vec3 a = G.col(c); float l = length(a); s[c] = l; if (l > 1e-8f) { R.m[c * 4] /= l; R.m[c * 4 + 1] /= l; R.m[c * 4 + 2] /= l; } else bad |= 1 << c; }
  // нулевой масштаб по оси (например, появление «из точки» через tween): ось нулевой длины давала в toLocal всегда 0,
  // и плоская коробка считалась «внутри» для любой точки — ловила все лучи на расстоянии 0. Достраиваем ось перпендикуляром.
  if (bad) {
    int nb = (bad & 1) + (bad >> 1 & 1) + (bad >> 2 & 1);
    if (nb == 1) { int c = bad == 1 ? 0 : bad == 2 ? 1 : 2; vec3 x = cross(R.col((c + 1) % 3), R.col((c + 2) % 3)); float l = length(x);
      if (l > 1e-6f) setCol(R, c, x / l); else nb = 2, bad |= 1 << (c + 1) % 3; }
    if (nb == 2) { int g = !(bad & 1) ? 0 : !(bad & 2) ? 1 : 2; vec3 a = R.col(g), h = std::fabs(a.x) < .9f ? vec3(1, 0, 0) : vec3(0, 1, 0);
      vec3 u = normalize(cross(a, h)); setCol(R, (g + 1) % 3, u); setCol(R, (g + 2) % 3, cross(a, u)); }
    if (nb == 3) { setCol(R, 0, {1, 0, 0}); setCol(R, 1, {0, 1, 0}); setCol(R, 2, {0, 0, 1}); }
  }
  return R;
}
static vec3 toLocal(const mat4& R, vec3 p) { vec3 d = p - R.pos(); return {dot(d, R.col(0)), dot(d, R.col(1)), dot(d, R.col(2))}; }
static vec3 toWorldDir(const mat4& R, vec3 v) { return R.col(0) * v.x + R.col(1) * v.y + R.col(2) * v.z; }
static void core(const Shape& s, vec3& a, vec3& b, float& r) {   // сфера/капсула: отрезок и радиус
  vec3 c = s.R.pos(); r = s.r;
  if (s.type == 1) { a = b = c; return; }
  float hh = std::max(0.f, s.h * .5f - s.r); vec3 up = s.R.col(1); a = c - up * hh; b = c + up * hh;
}
static void shapeBox(Shape& s) {
  s.box = AABB();
  if (s.type == 0) { for (int i = 0; i < 8; i++) s.box.add(xformPoint(s.R, {i & 1 ? s.half.x : -s.half.x, i & 2 ? s.half.y : -s.half.y, i & 4 ? s.half.z : -s.half.z})); }
  else if (s.type == 4) { if (s.tm) s.box = s.tm->box; }
  else { vec3 a, b; float r; core(s, a, b, r); s.box.add(a - vec3(r)); s.box.add(a + vec3(r)); s.box.add(b - vec3(r)); s.box.add(b + vec3(r)); }
}

// ---------------- ближайшие точки ----------------
static vec3 closestSeg(vec3 a, vec3 b, vec3 p) { vec3 ab = b - a; float L = dot(ab, ab); if (L < 1e-12f) return a; float t = clampf(dot(p - a, ab) / L, 0, 1); return a + ab * t; }
static void segSeg(vec3 p1, vec3 q1, vec3 p2, vec3 q2, vec3& c1, vec3& c2) {
  vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2; float a = dot(d1, d1), e = dot(d2, d2), f = dot(d2, r), s, t;
  if (a <= 1e-10f && e <= 1e-10f) { c1 = p1; c2 = p2; return; }
  if (a <= 1e-10f) { s = 0; t = clampf(f / e, 0, 1); }
  else { float c = dot(d1, r); if (e <= 1e-10f) { t = 0; s = clampf(-c / a, 0, 1); }
    else { float b = dot(d1, d2), den = a * e - b * b; s = den != 0 ? clampf((b * f - c * e) / den, 0, 1) : 0; t = (b * s + f) / e;
      if (t < 0) { t = 0; s = clampf(-c / a, 0, 1); } else if (t > 1) { t = 1; s = clampf((b - c) / a, 0, 1); } } }
  c1 = p1 + d1 * s; c2 = p2 + d2 * t;
}
static vec3 closestTri(vec3 p, vec3 a, vec3 b, vec3 c) {
  vec3 ab = b - a, ac = c - a, ap = p - a; float d1 = dot(ab, ap), d2 = dot(ac, ap); if (d1 <= 0 && d2 <= 0) return a;
  vec3 bp = p - b; float d3 = dot(ab, bp), d4 = dot(ac, bp); if (d3 >= 0 && d4 <= d3) return b;
  float vc = d1 * d4 - d3 * d2; if (vc <= 0 && d1 >= 0 && d3 <= 0) return a + ab * (d1 / (d1 - d3));
  vec3 cp = p - c; float d5 = dot(ab, cp), d6 = dot(ac, cp); if (d6 >= 0 && d5 <= d6) return c;
  float vb = d5 * d2 - d1 * d6; if (vb <= 0 && d2 >= 0 && d6 <= 0) return a + ac * (d2 / (d2 - d6));
  float va = d3 * d6 - d5 * d4; if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
  float den = 1 / (va + vb + vc); return a + ab * (vb * den) + ac * (vc * den);
}
// знаковое расстояние до коробки и наружная нормаль
static float sdBox(const Shape& b, vec3 p, vec3* n) {
  vec3 l = toLocal(b.R, p); vec3 q{std::fabs(l.x) - b.half.x, std::fabs(l.y) - b.half.y, std::fabs(l.z) - b.half.z};
  if (q.x > 0 || q.y > 0 || q.z > 0) {
    vec3 cl{clampf(l.x, -b.half.x, b.half.x), clampf(l.y, -b.half.y, b.half.y), clampf(l.z, -b.half.z, b.half.z)}; vec3 d = l - cl; float dist = length(d);
    if (n) *n = toWorldDir(b.R, dist > 1e-9f ? d / dist : vec3(0, 1, 0));
    return dist;
  }
  int ax = q.x > q.y ? (q.x > q.z ? 0 : 2) : (q.y > q.z ? 1 : 2); vec3 nl(0, 0, 0); nl[ax] = l[ax] >= 0 ? 1.f : -1.f;
  if (n) *n = toWorldDir(b.R, nl);
  return q[ax];
}
static float& comp(vec3& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }

// ---------------- пары форм: нормаль от B к A, глубина ----------------
static bool coreBox(vec3 a, vec3 b, float r, const Shape& box, vec3& n, float& depth) {
  float lo = 0, hi = 1;
  if (length(b - a) > 1e-6f) for (int i = 0; i < 28; i++) { float m1 = lo + (hi - lo) / 3, m2 = hi - (hi - lo) / 3;
    if (sdBox(box, lerp(a, b, m1), nullptr) < sdBox(box, lerp(a, b, m2), nullptr)) hi = m2; else lo = m1; }
  vec3 p = lerp(a, b, (lo + hi) * .5f); float d = sdBox(box, p, &n); depth = r - d; return depth > 0;
}
static bool boxBox(const Shape& A, const Shape& B, vec3& n, float& depth) {
  vec3 Aa[3] = {A.R.col(0), A.R.col(1), A.R.col(2)}, Ba[3] = {B.R.col(0), B.R.col(1), B.R.col(2)}; vec3 T = A.R.pos() - B.R.pos();
  float best = 1e30f; vec3 bn(0, 1, 0);
  auto test = [&](vec3 L, float bias) {
    float l = length(L); if (l < 1e-5f) return true; L = L / l;
    float ra = A.half.x * std::fabs(dot(Aa[0], L)) + A.half.y * std::fabs(dot(Aa[1], L)) + A.half.z * std::fabs(dot(Aa[2], L));
    float rb = B.half.x * std::fabs(dot(Ba[0], L)) + B.half.y * std::fabs(dot(Ba[1], L)) + B.half.z * std::fabs(dot(Ba[2], L));
    float dd = dot(T, L), ov = ra + rb - std::fabs(dd); if (ov < 0) return false;
    if (ov + bias < best) { best = ov + bias; bn = dd < 0 ? -L : L; depth = ov; }
    return true;
  };
  for (int i = 0; i < 3; i++) if (!test(Aa[i], 0) || !test(Ba[i], 0)) return false;
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) if (!test(cross(Aa[i], Ba[j]), .01f)) return false;
  n = bn; return depth > 0;
}
static bool sphereTri(vec3 p, float r, const vec3* t, vec3& n, float& depth) {
  vec3 N = cross(t[1] - t[0], t[2] - t[0]); float nl = length(N); if (nl < 1e-12f) return false; N = N / nl;
  vec3 q = closestTri(p, t[0], t[1], t[2]); vec3 v = p - q; float d = length(v), s = dot(p - t[0], N);
  if (s >= 0) { if (d >= r) return false; n = d > 1e-6f ? v / d : N; depth = r - d; return true; }
  if (s > -(r + .35f) && std::fabs(d - std::fabs(s)) < 1e-3f) { n = N; depth = r - s; return true; }   // за плоскостью — выталкиваем вперёд
  return false;
}
static bool pairContact(const Shape& A, const Shape& B, vec3& n, float& depth) {
  bool ab = A.type == 0, bb = B.type == 0;
  if (ab && bb) return boxBox(A, B, n, depth);
  if (!ab && !bb) { vec3 a1, b1, a2, b2; float r1, r2; core(A, a1, b1, r1); core(B, a2, b2, r2); vec3 c1, c2; segSeg(a1, b1, a2, b2, c1, c2);
    vec3 d = c1 - c2; float l = length(d); depth = r1 + r2 - l; if (depth <= 0) return false; n = l > 1e-6f ? d / l : vec3(0, 1, 0); return true; }
  if (!ab && bb) { vec3 a, b; float r; core(A, a, b, r); return coreBox(a, b, r, B, n, depth); }
  vec3 a, b; float r; core(B, a, b, r); if (!coreBox(a, b, r, A, n, depth)) return false; n = -n; return true;
}
// самый глубокий контакт A с B (B может быть сеткой треугольников)
static bool deepest(const Shape& A, const Shape& B, vec3& n, float& depth) {
  if (!TriMesh::ov(A.box, B.box)) return false;
  if (A.type == 4) return false;
  if (B.type != 4) return pairContact(A, B, n, depth);
  if (!B.tm) return false;
  bool any = false; depth = 0;
  static thread_local std::vector<vec3> pts; pts.clear(); float pr = 0;   // без выделения памяти на каждый вызов
  if (A.type == 0) { for (int i = 0; i < 8; i++) pts.push_back(xformPoint(A.R, {i & 1 ? A.half.x : -A.half.x, i & 2 ? A.half.y : -A.half.y, i & 4 ? A.half.z : -A.half.z})); pts.push_back(A.R.pos()); pr = .001f; }
  else { vec3 a, b; core(A, a, b, pr); int k = 1 + (int)std::ceil(length(b - a) / std::max(pr, .01f)); for (int i = 0; i <= k; i++) pts.push_back(lerp(a, b, (float)i / k)); }
  B.tm->query(A.box, [&](int t) { const vec3* tri = &B.tm->v[t * 3];
    for (auto& p : pts) { vec3 nn; float dd; if (sphereTri(p, pr, tri, nn, dd) && dd > depth) { depth = dd; n = nn; any = true; } } });
  return any;
}

// ---------------- сборка мира ----------------
static std::map<uint64_t, std::shared_ptr<TriMesh>> s_tmCache;
static uint64_t fnv(const void* p, size_t n, uint64_t h = 1469598103934665603ull) { const uint8_t* b = (const uint8_t*)p; for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; } return h; }
static std::shared_ptr<TriMesh> triMeshFor(Node* body) {
  std::vector<Node*> src; if (body->parent && body->parent->type == "MeshInstance3D") src.push_back(body->parent);
  for (auto& c : body->children) if (c->type == "MeshInstance3D") src.push_back(c.get());
  if (src.empty()) return nullptr;
  uint64_t h = 1469598103934665603ull; std::vector<std::pair<Node*, mat4>> parts;
  for (Node* m : src) { mat4 G = m->global(); h = fnv(G.m, sizeof G.m, h); std::string k = m->get("mesh").text() + m->get("size").text() + m->get("plane_size").text() + m->get("radius").text() + m->get("height").text() + m->s("mesh_file") + m->get("subdivide").text();
    h = fnv(k.data(), k.size(), h); parts.push_back({m, G}); }
  auto it = s_tmCache.find(h); if (it != s_tmCache.end()) return it->second;
  auto tm = std::make_shared<TriMesh>();
  for (auto& pr : parts) { std::vector<vec3> loc; world::triangles(pr.first, loc); for (auto& p : loc) tm->v.push_back(xformPoint(pr.second, p)); }
  tm->build();
  // раньше при >256 сетках кэш очищался целиком и сетки строились заново; теперь уходят только те, что ни одному телу не нужны
  if (s_tmCache.size() > 256) for (auto e = s_tmCache.begin(); e != s_tmCache.end();) { if (e->second.use_count() == 1) e = s_tmCache.erase(e); else ++e; }
  s_tmCache[h] = tm; return tm;
}
// Тело пересобирается, только когда изменилось то, из чего оно собрано: сам узел, его предки (матрица — по tver),
// дети-формы и сетки (ver/tver). Иначе берётся прошлое — те же числа, что дала бы сборка заново.
// Раньше каждый sync (дважды за шаг) заново считал матрицы всех тел через синусы и косинусы.
template <class F> static void walkTree(Node* n, F& f) { f(n); for (size_t i = 0; i < n->children.size(); i++) walkTree(n->children[i].get(), f); }
static int kindOf(const Node* n) { return n->is("StaticBody3D") ? 0 : n->is("CharacterBody3D") ? 1 : n->is("RigidBody3D") ? 2 : 3; }
static void stampOf(const Node* n, int kind, std::vector<uint64_t>& w) {
  w.clear();
  for (const Node* q = n; q; q = q->parent) { bool sp = q->spatial(); w.push_back((uint64_t)(uintptr_t)q); w.push_back(q->id); w.push_back((uint64_t)q->tver << 1 | (sp ? 1u : 0u)); if (!sp) break; }
  w.push_back(~0ull);
  for (auto& cu : n->children) { const Node* c = cu.get();
    bool shape = c->type == "CollisionShape3D", mesh = kind == 0 && c->type == "MeshInstance3D";   // сетки нужны только статике (треугольники)
    if (!shape && !mesh) continue;
    w.push_back((uint64_t)(uintptr_t)c); w.push_back(c->id); w.push_back((uint64_t)c->ver << 32 | c->tver); w.push_back((c->freed ? 1u : 0u) | (shape ? 2u : 0u) | (mesh ? 4u : 0u)); }
  if (kind == 0 && n->parent && n->parent->type == "MeshInstance3D") { w.push_back(~1ull); w.push_back(n->parent->ver); }
}
static void buildBody(Body& b, Node* n, int kind) {
  b.n = n; b.kind = kind; b.shapes.clear(); b.box = AABB(); b.dirty = false;
  for (auto& cu : n->children) { Node* c = cu.get(); if (c->freed || c->type != "CollisionShape3D" || c->b("disabled")) continue;
    Shape s; s.node = c; s.type = c->i("shape"); vec3 sc; s.R = unscaled(c->global(), sc);
    if (s.type == 0) s.half = c->v3("size") * .5f * sc;
    else if (s.type == 1) s.r = c->f("radius") * std::max(sc.x, std::max(sc.y, sc.z));
    else if (s.type == 2 || s.type == 3) { s.r = c->f("radius") * std::max(sc.x, sc.z); s.h = std::max(c->f("height") * sc.y, s.r * 2); }
    else if (s.type == 4) { if (b.kind != 0) continue; s.tm = triMeshFor(n); if (!s.tm) continue; }
    shapeBox(s); b.shapes.push_back(std::move(s)); }
  for (auto& s : b.shapes) { b.box.add(s.box.lo); b.box.add(s.box.hi); }
}
Body* World::body(Node* n) { auto it = where.find(n); return it != where.end() && it->second < (int)bodies.size() && bodies[it->second].n == n ? &bodies[it->second] : nullptr; }
void World::sync(Node* root) {
  prev.swap(bodies); bodies.clear(); bodies.reserve(prev.size());
  bool structChanged = false, treeDirty = false; size_t k = 0;
  // 1) обход дерева (один поток): какие узлы — тела и из какого прошлого тела их можно взять.
  // Заодно прогреваются кэши типа и матриц предков: дальше потоки их только читают
  if (items.size() < prev.size() + 16) items.resize(prev.size() + 16);
  size_t ni = 0;
  jointNodes.clear();
  auto visit = [&](Node* n) {
    n->spatial();
    if (!n->freed && n->is("Joint3D")) jointNodes.push_back(n);
    if (n->freed || !n->is("CollisionObject3D")) return;
    if (n->parent) n->parent->global();
    int src = -1;
    if (k < prev.size() && prev[k].n == n) src = (int)k;
    else { structChanged = true; auto it = where.find(n); if (it != where.end() && it->second < (int)prev.size() && prev[it->second].n == n) src = it->second; }
    k++;
    if (ni == items.size()) items.resize(items.size() * 2);
    SyncItem& I = items[ni++]; I.n = n; I.kind = kindOf(n); I.src = src; I.mode = 2;
  };
  if (root) walkTree(root, visit);
  // 2) подписи и сборка подвижных тел — в потоках (каждый пишет только своё тело и узлы его форм);
  // статика собирается в одном потоке: её треугольники берутся из общего кэша
  auto prep = [&](size_t i) { SyncItem& I = items[i]; stampOf(I.n, I.kind, I.stamp);
    Body* src = I.src >= 0 ? &prev[I.src] : nullptr;
    if (src && !src->dirty && src->kind == I.kind && src->stamp == I.stamp) { I.mode = 0; return; }
    if (I.kind == 0 || (src && src->kind == 0)) { I.mode = 2; return; }
    I.mode = 1; I.wasKind = src ? src->kind : -2; I.wasEmpty = !src || src->shapes.empty();
    Body& b = src ? *src : I.fresh; buildBody(b, I.n, I.kind); b.stamp = I.stamp; };
  if (ni >= 256) jobs::each(ni, 64, prep); else for (size_t i = 0; i < ni; i++) prep(i);
  // 3) по порядку обхода — в список тел
  for (size_t i = 0; i < ni; i++) { SyncItem& I = items[i]; Body* src = I.src >= 0 ? &prev[I.src] : nullptr;
    if (I.mode == 0) { bodies.push_back(std::move(*src)); src->n = nullptr; continue; }
    if (I.mode == 1) { bodies.push_back(src ? std::move(*src) : std::move(I.fresh)); if (src) src->n = nullptr; else I.fresh = Body();
      if (I.wasKind == 0 || I.kind == 0 || I.wasKind != I.kind || I.wasEmpty != bodies.back().shapes.empty()) treeDirty = true; continue; }
    int wasKind = src ? src->kind : -2; bool wasEmpty = !src || src->shapes.empty();
    bodies.emplace_back(); Body& b = bodies.back(); if (src) { b = std::move(*src); src->n = nullptr; }
    buildBody(b, I.n, I.kind); b.stamp = I.stamp;
    if (wasKind == 0 || I.kind == 0 || wasKind != I.kind || wasEmpty != b.shapes.empty()) treeDirty = true;
  }
  if (k != prev.size()) structChanged = true;
  prev.clear();   // остались тела узлов, которых больше нет
  if (structChanged) reindex();
  if (structChanged || treeDirty) buildTree();
  staticMoved = false; refreshParams();
  // сетка подвижных: при смене состава тел — перестроить при первом запросе; иначе остаётся, а тела, вышедшие из своих
  // ячеек, уходят в loose (как в шаге) — те же кандидаты, но без сортировки всей сетки каждый шаг
  if (structChanged || treeDirty || !grid.built || grid.st.size() != bodies.size()) grid.built = false;
  else for (int bi : dyn) noteMoved(bi);
  if (structChanged || state.size() != stateSeen) {
    for (auto it = state.begin(); it != state.end();) { if (!index.count(it->first)) it = state.erase(it); else ++it; }
    stateSeen = state.size(); }
}
void World::reindex() {
  index.clear(); where.clear(); dupIds = false; index.reserve(bodies.size()); where.reserve(bodies.size());
  for (int i = 0; i < (int)bodies.size(); i++) { Node* n = bodies[i].n; if (!n) continue; where.emplace(n, i); if (!index.emplace(n->id, i).second) dupIds = true; }
}
template <class F> void World::eachById(uint64_t id, F&& f) const {   // все тела с этим id по порядку (повторяться id не должны, но проверяем)
  if (dupIds) { for (auto& b : bodies) if (b.n && b.n->id == id) f(b.n); return; }
  auto it = index.find(id); if (it != index.end() && bodies[it->second].n) f(bodies[it->second].n);
}
void World::clear() {
  bodies.clear(); prev.clear(); state.clear(); index.clear(); where.clear(); dupIds = false; platG.clear();
  statics.nodes.clear(); statics.idx.clear(); dyn.clear(); staticMoved = false; stateSeen = 0; grid = DynGrid();
  jointNodes.clear(); joints.clear(); wheels.clear();
}
void World::forgetFreed() {
  for (size_t i = 0; i < bodies.size(); i++) { Body& b = bodies[i]; if (!b.n || !b.n->freed) continue;
    auto w = where.find(b.n); if (w != where.end() && w->second == (int)i) where.erase(w);
    auto x = index.find(b.n->id); if (x != index.end() && x->second == (int)i) index.erase(x);
    b.n = nullptr; b.kind = -1; b.shapes.clear(); b.box = AABB(); b.stamp.clear(); }
  jointNodes.erase(std::remove_if(jointNodes.begin(), jointNodes.end(), [](Node* j) { return j->freed; }), jointNodes.end());
}
static void addId(std::vector<uint64_t>& v, uint64_t id) { auto it = std::lower_bound(v.begin(), v.end(), id); if (it == v.end() || *it != id) v.insert(it, id); }
static bool hasId(const std::vector<uint64_t>& v, uint64_t id) { return std::binary_search(v.begin(), v.end(), id); }

// ---------------- отбор кандидатов: BVH статики + перебор подвижных ----------------
static bool noNaN(const AABB& b) { return b.lo.x == b.lo.x && b.lo.y == b.lo.y && b.lo.z == b.lo.z && b.hi.x == b.hi.x && b.hi.y == b.hi.y && b.hi.z == b.hi.z; }
static float slack(const AABB& b) {   // запас на округление при проверке луча: растёт с величиной координат
  float m = std::max(std::max(std::max(std::fabs(b.lo.x), std::fabs(b.lo.y)), std::max(std::fabs(b.lo.z), std::fabs(b.hi.x))), std::max(std::fabs(b.hi.y), std::fabs(b.hi.z)));
  return 1e-4f * (1 + m);
}
static bool ovm(const AABB& a, const AABB& b, float m) { return a.lo.x - m <= b.hi.x && a.hi.x + m >= b.lo.x && a.lo.y - m <= b.hi.y && a.hi.y + m >= b.lo.y && a.lo.z - m <= b.hi.z && a.hi.z + m >= b.lo.z; }
static int splitTree(BoxTree& T, const std::vector<Body>& B, const std::vector<vec3>& C, int first, int count) {
  BoxTree::N nd; nd.first = first; nd.count = count; AABB cb;
  for (int i = first; i < first + count; i++) { int bi = T.idx[i]; const AABB& b = B[bi].box;
    nd.b.lo = {std::min(nd.b.lo.x, b.lo.x), std::min(nd.b.lo.y, b.lo.y), std::min(nd.b.lo.z, b.lo.z)}; nd.b.hi = {std::max(nd.b.hi.x, b.hi.x), std::max(nd.b.hi.y, b.hi.y), std::max(nd.b.hi.z, b.hi.z)};
    nd.m = std::max(nd.m, slack(b)); cb.add(C[bi]); }
  int me = (int)T.nodes.size(); T.nodes.push_back(nd);
  if (count <= 4) return me;
  vec3 ext = cb.hi - cb.lo; int ax = ext.x > ext.y ? (ext.x > ext.z ? 0 : 2) : (ext.y > ext.z ? 1 : 2);
  int mid = first + count / 2;
  std::nth_element(T.idx.begin() + first, T.idx.begin() + mid, T.idx.begin() + first + count, [&](int a, int b) { return C[a][ax] < C[b][ax]; });
  int l = splitTree(T, B, C, first, mid - first), r = splitTree(T, B, C, mid, first + count - mid);
  T.nodes[me].l = l; T.nodes[me].r = r; T.nodes[me].count = 0; return me;
}
void World::buildTree() {
  statics.nodes.clear(); statics.idx.clear(); dyn.clear();
  for (int i = 0; i < (int)bodies.size(); i++) { const Body& b = bodies[i]; if (!b.n || b.kind < 0 || b.kind == 3 || b.shapes.empty()) continue;
    if (b.kind == 0 && noNaN(b.box)) statics.idx.push_back(i); else dyn.push_back(i); }
  if (statics.idx.empty()) return;
  std::vector<vec3> C(bodies.size());
  for (int i : statics.idx) { const AABB& b = bodies[i].box; vec3 c = b.lo * .5f + b.hi * .5f; for (int a = 0; a < 3; a++) if (!(c[a] == c[a])) comp(c, a) = 0; C[i] = c; }
  statics.nodes.reserve(statics.idx.size() / 2 + 2); splitTree(statics, bodies, C, 0, (int)statics.idx.size());
}
// тела (не области, не пустые), прошедшие проверки, — по возрастанию индекса, то есть в том же порядке, что и полный перебор
static bool movable(const Body& b) { return b.n && b.kind >= 0 && b.kind != 3 && !b.shapes.empty(); }
template <class NodeOk, class BodyOk> static void gatherStatics(const World& w, NodeOk&& nodeOk, BodyOk&& bodyOk, int skip, std::vector<int>& out) {
  out.clear();
  if (!w.statics.nodes.empty()) { int st[128]; int sp = 0; st[sp++] = 0;   // глубина дерева не больше log2(числа тел), стека хватает
    while (sp) { const BoxTree::N& nd = w.statics.nodes[st[--sp]]; if (!nodeOk(nd)) continue;
      if (nd.l < 0) { for (int i = nd.first; i < nd.first + nd.count; i++) { int bi = w.statics.idx[i]; const Body& b = w.bodies[bi]; if (bi != skip && b.n && b.kind == 0 && bodyOk(b)) out.push_back(bi); } }
      else { st[sp++] = nd.l; st[sp++] = nd.r; } } }
  if (out.size() > 1) std::sort(out.begin(), out.end());
}
template <class NodeOk, class BodyOk> static void gather(const World& w, NodeOk&& nodeOk, BodyOk&& bodyOk, int skip, std::vector<int>& out) {
  out.clear();
  if (w.staticMoved) {   // статическое тело сдвинуто move_and_slide — до sync дерево статики устарело, перебираем всё
    for (int i = 0; i < (int)w.bodies.size(); i++) { const Body& b = w.bodies[i]; if (i != skip && movable(b) && bodyOk(b)) out.push_back(i); }
    return; }
  gatherStatics(w, nodeOk, bodyOk, skip, out);
  size_t ns = out.size();
  for (int bi : w.dyn) { const Body& b = w.bodies[bi]; if (bi != skip && movable(b) && bodyOk(b)) out.push_back(bi); }
  if (ns && ns < out.size()) std::inplace_merge(out.begin(), out.begin() + ns, out.end());
}
// ---- сетка подвижных тел ----
static const int GRID_MIN = 48;   // меньше подвижных — перебор быстрее сетки
static bool finiteBox(const AABB& b) { for (int a = 0; a < 3; a++) if (!(std::fabs(b.lo[a]) < 1e7f) || !(std::fabs(b.hi[a]) < 1e7f) || b.lo[a] > b.hi[a]) return false; return true; }
static inline uint64_t cellKey(int64_t x, int64_t y, int64_t z) { return ((uint64_t)(x & 0x1FFFFF) << 42) | ((uint64_t)(y & 0x1FFFFF) << 21) | (uint64_t)(z & 0x1FFFFF); }
static inline bool cellRange(const AABB& b, float inv, int64_t lo[3], int64_t hi[3], int maxCells) {
  int64_t n = 1;
  for (int a = 0; a < 3; a++) { lo[a] = (int64_t)std::floor(b.lo[a] * inv); hi[a] = (int64_t)std::floor(b.hi[a] * inv); n *= hi[a] - lo[a] + 1; if (n > maxCells) return false; }
  return true;
}
void World::buildGrid() const {
  DynGrid& G = grid; G.ent.clear(); G.loose.clear();
  G.reg.assign(bodies.size(), AABB()); G.st.assign(bodies.size(), 0); G.mark.assign(bodies.size(), 0); G.stamp = 0;
  std::vector<float> ext; ext.reserve(dyn.size());   // размер ячейки — две средние (по медиане) величины тела
  for (int bi : dyn) { const AABB& b = bodies[bi].box; if (finiteBox(b)) ext.push_back(std::max(b.hi.x - b.lo.x, std::max(b.hi.y - b.lo.y, b.hi.z - b.lo.z))); }
  float cs = 2; if (!ext.empty()) { std::nth_element(ext.begin(), ext.begin() + ext.size() / 2, ext.end()); cs = clampf(ext[ext.size() / 2] * 2, .25f, 64.f); }
  G.inv = 1 / cs; float margin = cs * .25f;
  for (int bi : dyn) { const Body& b = bodies[bi]; if (!movable(b)) continue;
    AABB r = b.box; r.lo -= vec3(margin); r.hi += vec3(margin); int64_t lo[3], hi[3];
    if (!finiteBox(b.box) || !cellRange(r, G.inv, lo, hi, 64)) { G.st[bi] = 2; G.loose.push_back(bi); continue; }   // огромные и «битые» — всегда перебираются
    G.st[bi] = 1; G.reg[bi] = r;
    for (int64_t x = lo[0]; x <= hi[0]; x++) for (int64_t y = lo[1]; y <= hi[1]; y++) for (int64_t z = lo[2]; z <= hi[2]; z++) G.ent.push_back({cellKey(x, y, z), bi});
  }
  std::sort(G.ent.begin(), G.ent.end()); G.built = true;
}
void World::noteMoved(int bi) {
  DynGrid& G = grid; if (!G.built || bi < 0 || bi >= (int)G.st.size() || G.st[bi] != 1) return;
  const AABB& b = bodies[bi].box; const AABB& r = G.reg[bi];
  if (b.lo.x >= r.lo.x && b.lo.y >= r.lo.y && b.lo.z >= r.lo.z && b.hi.x <= r.hi.x && b.hi.y <= r.hi.y && b.hi.z <= r.hi.z) return;
  G.st[bi] = 2; G.loose.push_back(bi);
  if (G.loose.size() > 64) G.built = false;   // много вышедших — перестроить при следующем запросе
}
static const bool s_noGrid = getenv("QUANTA_PHYS_NOGRID") != nullptr;   // проверка: полный перебор должен дать то же самое
void World::candidates(const AABB& q, int skip, std::vector<int>& out) const {
  auto nodeOk = [&](const BoxTree::N& nd) { return TriMesh::ov(nd.b, q); }; auto bodyOk = [&](const Body& b) { return TriMesh::ov(q, b.box); };
  int64_t lo[3], hi[3]; const bool noGrid = s_noGrid;
  if (noGrid || staticMoved || (int)dyn.size() < GRID_MIN || !finiteBox(q)) { gather(*this, nodeOk, bodyOk, skip, out); return; }
  if (!grid.built) buildGrid();
  if (!cellRange(q, grid.inv, lo, hi, 256)) { gather(*this, nodeOk, bodyOk, skip, out); return; }   // запрос размером с полмира — перебор
  gatherStatics(*this, nodeOk, bodyOk, skip, out);
  DynGrid& G = grid; size_t ns = out.size();
  if (++G.stamp == 0) { std::fill(G.mark.begin(), G.mark.end(), 0u); G.stamp = 1; }
  auto test = [&](int bi) { if (G.mark[bi] == G.stamp) return; G.mark[bi] = G.stamp; const Body& b = bodies[bi]; if (bi != skip && movable(b) && bodyOk(b)) out.push_back(bi); };
  for (int64_t x = lo[0]; x <= hi[0]; x++) for (int64_t y = lo[1]; y <= hi[1]; y++) for (int64_t z = lo[2]; z <= hi[2]; z++) {
    uint64_t k = cellKey(x, y, z);
    for (auto it = std::lower_bound(G.ent.begin(), G.ent.end(), std::pair<uint64_t, int>(k, INT32_MIN)); it != G.ent.end() && it->first == k; ++it) test(it->second);
  }
  for (int bi : G.loose) test(bi);
  if (out.size() - ns > 1) std::sort(out.begin() + ns, out.end());
  if (ns && ns < out.size()) std::inplace_merge(out.begin(), out.begin() + ns, out.end());
}
static void moveShapes(Body& b, vec3 d) { b.dirty = true; for (auto& s : b.shapes) { s.R.m[12] += d.x; s.R.m[13] += d.y; s.R.m[14] += d.z; s.box.lo += d; s.box.hi += d; } b.box.lo += d; b.box.hi += d; }
// только положение: раньше матрица раскладывалась заново (поворот через asin/atan2 — медленно, и поворот понемногу «плыл»)
static void setGlobalPos(Node* n, vec3 p) { n->setGlobalPos(p); }

void World::refreshParams() {
  for (auto& b : bodies) { if (!b.n || b.kind < 0) continue; const Node* n = b.n;
    b.layer = (uint32_t)std::max(n->i("collision_layer"), 0); b.mask = (uint32_t)std::max(n->i("collision_mask"), 0);
    if (b.kind == 0 && n->is("StaticBody3D")) { b.cv = n->v3("constant_linear_velocity"); b.cw = n->v3("constant_angular_velocity"); } else { b.cv = b.cw = vec3(); } }
}
// ---------------- персонаж ----------------
void World::notePlatforms() {
  platG.clear(); for (auto& b : bodies) if (b.kind == 0 && b.n && !b.n->freed && b.n->type == "AnimatableBody3D") platG[b.n->id] = b.n->global();
}
bool World::moveAndSlide(Node* n, float dt) {
  Body* me = body(n); State& S = st(n);
  vec3 vel = n->v3("velocity"), vel0 = vel; bool wasFloor = S.onFloor; uint64_t floorWas = S.floorId;
  S.onFloor = S.onWall = S.onCeil = false; S.floorId = 0;
  // стоял на движущемся теле — сдвинуться вместе с ним (на сколько оно сдвинулось с конца прошлого шага)
  if (wasFloor && floorWas && me && !me->shapes.empty()) { auto pg = platG.find(floorWas); auto bi = index.find(floorWas);
    if (pg != platG.end() && bi != index.end() && bi->second >= 0 && bi->second < (int)bodies.size() && bodies[bi->second].n && !bodies[bi->second].n->freed) {
      mat4 D = bodies[bi->second].n->global() * inverse(pg->second); vec3 p0 = n->global().pos(), p1 = xformPoint(D, p0), d = p1 - p0;
      if (length(d) > 1e-6f && length(d) < 5 && n->b("ride_platforms")) { int mi0 = (int)(me - bodies.data()); setGlobalPos(n, p1); moveShapes(*me, d); noteMoved(mi0); } } }
  // стоял на поверхности со скоростью (конвейер, карусель) — едет вместе с ней
  if (wasFloor && floorWas && me && !me->shapes.empty() && n->b("ride_platforms")) { auto bi = index.find(floorWas);
    if (bi != index.end() && bi->second >= 0 && bi->second < (int)bodies.size()) { const Body& fb = bodies[bi->second];
      if (fb.n && !fb.n->freed && (dot(fb.cv, fb.cv) > 0 || dot(fb.cw, fb.cw) > 0)) { vec3 p0 = n->global().pos(); vec3 d = (fb.cv + cross(fb.cw, p0 - fb.n->global().pos())) * dt;
        if (length(d) > 1e-7f && length(d) < 5) { int mi0 = (int)(me - bodies.data()); setGlobalPos(n, p0 + d); moveShapes(*me, d); noteMoved(mi0); } } } }
  if (!me || me->shapes.empty()) { setGlobalPos(n, n->global().pos() + vel * dt); return false; }
  int mi = (int)(me - bodies.data()); if (me->kind == 0) staticMoved = true;   // сдвигаем статику: дерево статики до sync устарело
  std::vector<int> cand;
  float cosMax = std::cos(n->f("floor_max_angle")); vec3 pos = n->global().pos(), start = pos;
  float minDim = 1e9f; for (auto& s : me->shapes) minDim = std::min(minDim, s.type == 0 ? std::min(s.half.x, std::min(s.half.y, s.half.z)) : s.r);
  float len = length(vel * dt); int steps = clampi((int)std::ceil(len / std::max(minDim * .45f, .02f)), 1, 24);
  bool collided = false;
  const int maxSlides = clampi(n->i("max_slides"), 1, 32); const bool stopOnSlope = n->b("floor_stop_on_slope"), slideCeil = n->b("slide_on_ceiling");
  const float charMass = std::max(n->f("mass"), .1f), pushK = std::max(n->f("push_force"), 0.f);
  auto resolve = [&](bool snapping) {
    for (int it = 0; it < maxSlides; it++) {
      vec3 bn; float bd = 0; Body* other = nullptr;
      candidates(me->box, mi, cand);   // те же тела и в том же порядке, что и полный перебор с проверкой коробок
      for (auto& ms : me->shapes) for (int oi : cand) { Body& b = bodies[oi]; if (!layersHit(*me, b)) continue;
        for (auto& os : b.shapes) { vec3 nn; float dd; if (deepest(ms, os, nn, dd) && dd > bd) { bd = dd; bn = nn; other = &b; } } }
      if (bd <= 1e-5f) break;
      collided = true; vec3 push = bn * bd;
      if (bn.y >= cosMax) { S.onFloor = true; S.floorN = bn; S.floorId = other && other->n ? other->n->id : 0;
        if (stopOnSlope) push = vec3(0, bd / std::max(bn.y, .2f), 0); if (vel.y < 0) vel.y = 0; }
      else { if (bn.y <= -.7f) { S.onCeil = true; if (!slideCeil) { vel.x = vel.z = 0; } } else { S.onWall = true; S.wallN = bn; }
        float vn = dot(vel, bn); if (vn < 0 && !snapping) vel -= bn * vn; }
      if (other && other->kind == 2 && pushK > 0 && !other->n->b("freeze")) {   // толкаем твёрдое тело: импульс в точке касания (высокий ящик опрокинется)
        Node* on = other->n; vec3 dir = -bn; dir.y = std::max(dir.y, 0.f); float dl = length(dir);
        if (dl > 1e-4f) { dir = dir / dl; float want = std::min(std::max(dot(vel0, dir), 0.f), 8.f), have = dot(on->v3("linear_velocity"), dir);
          if (want > have) { float m = std::max(on->f("mass"), .05f), mcap = std::min(m, charMass);   // масса персонажа: тяжёлое толкается медленнее
            vec3 c = pos; const AABB& ob = other->box; c = {clampf(c.x, ob.lo.x, ob.hi.x), clampf(c.y, ob.lo.y, ob.hi.y), clampf(c.z, ob.lo.z, ob.hi.z)};
            applyImpulse(on, dir * ((want - have) * mcap * .5f * pushK), c - on->global().pos()); } } }
      pos += push; moveShapes(*me, push); noteMoved(mi);
    }
  };
  for (int s = 0; s < steps; s++) { vec3 d = vel * (dt / steps); pos += d; moveShapes(*me, d); noteMoved(mi); resolve(false); }
  // прилипание к полу (спуск по склонам и ступенькам)
  if (wasFloor && !S.onFloor && vel.y <= .01f && n->f("floor_snap_length") > 0) {
    float snap = n->f("floor_snap_length"); snap = snap > 0 ? snap + length(vec3(vel.x, 0, vel.z)) * dt * 1.2f : 0; vec3 sv(0, -snap, 0); vec3 save = pos;
    pos += sv; moveShapes(*me, sv); noteMoved(mi); bool f0 = S.onFloor; resolve(true);
    if (!S.onFloor) { vec3 back = save - pos; pos = save; moveShapes(*me, back); noteMoved(mi); S.onFloor = f0; }
  }
  setGlobalPos(n, pos); n->set("velocity", Var::Vec3(vel)); (void)start;
  return collided;
}

// ---------------- твёрдые тела и области ----------------
// свойства тела — один раз за шаг (и заново после сигналов: обработчик в Lua мог их поменять)
static inline void params(Body& b, uint32_t sn) {
  if (b.pstep == sn) return; b.pstep = sn; const Node* n = b.n;
  b.freeze = n->b("freeze"); b.mass = n->f("mass"); b.bounce = n->f("bounce"); b.friction = n->f("friction"); b.gscale = n->f("gravity_scale"); b.damp = n->f("linear_damp");
}
// ---- многопоточный шаг ----
// кандидаты для задачи полосы my: общая сетка только читается, подвижные тела дальних полос пропускаются (их коробки
// в это время меняют другие потоки), вышедшие из своей ячейки сетки тела — в L.loose. my < 0 — без отбора (области)
void World::candidatesMT(const AABB& q, int skip, int my, Lane& L, std::vector<int>& out) const {
  const int reach = (my & 1) ? 2 : 1;   // нутро — до соседних стыков, стык — до соседних стыков и обеих полос
  auto foreign = [&](int bi) { return my >= 0 && reg[bi] >= 0 && std::abs(reg[bi] - my) > reach; };
  auto nodeOk = [&](const BoxTree::N& nd) { return TriMesh::ov(nd.b, q); }; auto bodyOk = [&](const Body& b) { return TriMesh::ov(q, b.box); };
  int64_t lo[3], hi[3];
  bool useGrid = !s_noGrid && !staticMoved && (int)dyn.size() >= GRID_MIN && finiteBox(q) && grid.built && cellRange(q, grid.inv, lo, hi, 256);
  if (!useGrid) {
    out.clear();
    if (staticMoved) { for (int i = 0; i < (int)bodies.size(); i++) { if (i == skip || foreign(i)) continue; const Body& b = bodies[i]; if (movable(b) && bodyOk(b)) out.push_back(i); } return; }
    gatherStatics(*this, nodeOk, bodyOk, skip, out); size_t ns = out.size();
    for (int bi : dyn) { if (bi == skip || foreign(bi)) continue; const Body& b = bodies[bi]; if (movable(b) && bodyOk(b)) out.push_back(bi); }
    if (ns && ns < out.size()) std::inplace_merge(out.begin(), out.begin() + ns, out.end());
    return;
  }
  gatherStatics(*this, nodeOk, bodyOk, skip, out);
  const DynGrid& G = grid; size_t ns = out.size();
  if (L.mark.size() != bodies.size()) { L.mark.assign(bodies.size(), 0u); L.stamp = 0; }
  if (++L.stamp == 0) { std::fill(L.mark.begin(), L.mark.end(), 0u); L.stamp = 1; }
  auto test = [&](int bi) { if (L.mark[bi] == L.stamp) return; L.mark[bi] = L.stamp; if (bi == skip || foreign(bi)) return; const Body& b = bodies[bi]; if (movable(b) && bodyOk(b)) out.push_back(bi); };
  for (int64_t x = lo[0]; x <= hi[0]; x++) for (int64_t y = lo[1]; y <= hi[1]; y++) for (int64_t z = lo[2]; z <= hi[2]; z++) {
    uint64_t k = cellKey(x, y, z);
    for (auto it = std::lower_bound(G.ent.begin(), G.ent.end(), std::pair<uint64_t, int>(k, INT32_MIN)); it != G.ent.end() && it->first == k; ++it) test(it->second);
  }
  for (int bi : G.loose) test(bi);
  for (int bi : L.loose) test(bi);
  if (out.size() - ns > 1) std::sort(out.begin() + ns, out.end());
  if (ns && ns < out.size()) std::inplace_merge(out.begin(), out.begin() + ns, out.end());
}
static inline bool inside(const AABB& b, const AABB& r) { return b.lo.x >= r.lo.x && b.lo.y >= r.lo.y && b.lo.z >= r.lo.z && b.hi.x <= r.hi.x && b.hi.y <= r.hi.y && b.hi.z <= r.hi.z; }

// ================= твёрдые тела: 6 степеней свободы =================
// Каждое тело — центр масс, ориентация (кватернион), линейная и угловая скорость, тензор инерции из форм.
// Столкновения дают многоточечные контакты (коробка на полу — 4 точки, капсула на боку — 2), решатель — последовательные
// импульсы с «мягким шагом» (substepping + soft contacts, как в Box2D v3 / Rubikon): нормальный импульс, кулоново трение
// по двум касательным с конусом трения, упругость с порогом скорости, сопротивление качению, тёплый старт по кэшу
// контактов, спекулятивные контакты (быстрые тела не пролетают сквозь стены), острова и сон.
namespace {
struct m3 {   // 3×3 по столбцам
  vec3 c[3];
  vec3 operator*(vec3 v) const { return c[0] * v.x + c[1] * v.y + c[2] * v.z; }
};
inline m3 m3diag(vec3 d) { return {{{d.x, 0, 0}, {0, d.y, 0}, {0, 0, d.z}}}; }
inline m3 m3zero() { return {{{0, 0, 0}, {0, 0, 0}, {0, 0, 0}}}; }
inline m3 m3T(const m3& a) { return {{{a.c[0].x, a.c[1].x, a.c[2].x}, {a.c[0].y, a.c[1].y, a.c[2].y}, {a.c[0].z, a.c[1].z, a.c[2].z}}}; }
inline m3 m3mul(const m3& a, const m3& b) { return {{a * b.c[0], a * b.c[1], a * b.c[2]}}; }
inline m3 m3add(const m3& a, const m3& b) { return {{a.c[0] + b.c[0], a.c[1] + b.c[1], a.c[2] + b.c[2]}}; }
inline m3 m3scale(const m3& a, float k) { return {{a.c[0] * k, a.c[1] * k, a.c[2] * k}}; }
inline m3 m3inv(const m3& a) {
  vec3 r0 = cross(a.c[1], a.c[2]), r1 = cross(a.c[2], a.c[0]), r2 = cross(a.c[0], a.c[1]); float det = dot(a.c[0], r0);
  if (std::fabs(det) < 1e-20f) return m3zero();
  float id = 1 / det; return m3T({{r0 * id, r1 * id, r2 * id}});
}
inline m3 rotOf(const mat4& R) { return {{R.col(0), R.col(1), R.col(2)}}; }
inline m3 rotQ(quat q) { return rotOf(fromQuat(q)); }
inline quat integrateQ(quat q, vec3 w, float h) {   // q' = q + h/2 · (0, w) · q
  quat dq(w.x * h * .5f, w.y * h * .5f, w.z * h * .5f, 0); quat r = dq * q;
  return qnorm({q.x + r.x, q.y + r.y, q.z + r.z, q.w + r.w});
}
inline void basis(vec3 n, vec3& t1, vec3& t2) {
  t1 = std::fabs(n.x) > .57f ? vec3(n.y, -n.x, 0) : vec3(0, n.z, -n.y); t1 = normalize(t1); t2 = cross(n, t1);
}
inline bool roundShape(const Shape& s) { return s.type == 1 || s.type == 2 || s.type == 3; }

// ---- масса, центр масс и инерция тела из его форм (в системе тела без масштаба) ----
// объём и инерция единичной массы формы в её собственной системе
void shapeUnitInertia(const Shape& s, float& vol, vec3& I) {
  if (s.type == 0) { vec3 h = s.half; vol = 8 * h.x * h.y * h.z; I = {(h.y * h.y + h.z * h.z) / 3, (h.x * h.x + h.z * h.z) / 3, (h.x * h.x + h.y * h.y) / 3}; return; }
  float r = s.r;
  if (s.type == 1) { vol = 4.f / 3 * PI * r * r * r; float k = .4f * r * r; I = {k, k, k}; return; }
  if (s.type == 3) { float h = s.h; vol = PI * r * r * h; float x = (3 * r * r + h * h) / 12; I = {x, r * r * .5f, x}; return; }
  float L = std::max(s.h - 2 * r, 0.f); float vc = PI * r * r * L, vs = 4.f / 3 * PI * r * r * r; vol = vc + vs;
  float mc = vol > 0 ? vc / vol : 0, ms = vol > 0 ? vs / vol : 1;
  float iy = mc * r * r * .5f + ms * .4f * r * r;
  float ix = mc * (L * L / 12 + r * r * .25f) + ms * (.4f * r * r + L * L * .25f + .375f * L * r);
  I = {ix, iy, ix};
}
struct MassInfo { float mass = 1, invMass = 1; vec3 com; m3 invI; };   // com и invI — в системе тела (без масштаба)
MassInfo massInfo(const Body& b, const mat4& Rb, float mass, bool lockRot, vec3 comOff = {}, float iscale = 1) {
  MassInfo mi; mi.mass = std::max(mass, .001f); mi.invMass = 1 / mi.mass;
  float vt = 0; struct P { float v; vec3 I; m3 R; vec3 o; }; P ps[16]; int np = 0;
  m3 RbT = m3T(rotOf(Rb)); vec3 pb = Rb.pos();
  for (auto& s : b.shapes) { if (s.type == 4 || np == 16) continue; P p; shapeUnitInertia(s, p.v, p.I); p.v = std::max(p.v, 1e-9f);
    p.R = m3mul(RbT, rotOf(s.R)); p.o = RbT * (s.R.pos() - pb); vt += p.v; ps[np++] = p; }
  if (!np) { mi.invI = m3diag({1, 1, 1}); return mi; }
  vec3 com(0, 0, 0); for (int i = 0; i < np; i++) com += ps[i].o * (ps[i].v / vt);
  m3 I = m3zero();
  for (int i = 0; i < np; i++) { float m = mi.mass * ps[i].v / vt; vec3 o = ps[i].o - com;
    m3 Is = m3mul(m3mul(ps[i].R, m3diag(ps[i].I * m)), m3T(ps[i].R));                 // поворот формы в тело
    float oo = dot(o, o); m3 pa = {{vec3(oo - o.x * o.x, -o.y * o.x, -o.z * o.x), vec3(-o.x * o.y, oo - o.y * o.y, -o.z * o.y), vec3(-o.x * o.z, -o.y * o.z, oo - o.z * o.z)}};
    I = m3add(I, m3add(Is, m3scale(pa, m))); }                                      // + теорема Штейнера
  // смещённый центр масс: инерция относительно новой точки (теорема Штейнера), затем множитель инерции
  float dd = dot(comOff, comOff);
  if (dd > 0) { vec3 o = comOff; m3 pa = {{vec3(dd - o.x * o.x, -o.y * o.x, -o.z * o.x), vec3(-o.x * o.y, dd - o.y * o.y, -o.z * o.y), vec3(-o.x * o.z, -o.y * o.z, dd - o.z * o.z)}};
    I = m3add(I, m3scale(pa, mi.mass)); }
  I = m3scale(I, std::max(iscale, .01f));
  mi.com = com + comOff; mi.invI = lockRot ? m3zero() : m3inv(I);
  return mi;
}

// ---- узкая фаза: точки-кандидаты {точка, нормаль от A к B, расстояние (минус — проникновение)} ----
struct Cand { vec3 p, n; float s; };
void roundCore(const Shape& s, vec3& a, vec3& b, float& r) {
  vec3 c = s.R.pos(); r = s.r; if (s.type == 1) { a = b = c; return; }
  float hh = std::max(0.f, s.h * .5f - s.r); vec3 up = s.R.col(1); a = c - up * hh; b = c + up * hh;
}
void roundRound(const Shape& A, const Shape& B, float margin, std::vector<Cand>& out) {
  vec3 a1, b1, a2, b2; float r1, r2; roundCore(A, a1, b1, r1); roundCore(B, a2, b2, r2);
  vec3 c1, c2; segSeg(a1, b1, a2, b2, c1, c2); vec3 d = c2 - c1; float l = length(d);
  float s = l - r1 - r2; if (s > margin) return;
  vec3 n = l > 1e-6f ? d / l : vec3(0, 1, 0);
  out.push_back({c1 + n * (r1 + s * .5f), n, s});
  vec3 d1 = b1 - a1, d2 = b2 - a2; float l1 = length(d1), l2 = length(d2);
  if (l1 > 1e-4f && l2 > 1e-4f && std::fabs(dot(d1 / l1, d2 / l2)) > .97f) {   // почти параллельные капсулы — две точки по краям перекрытия
    for (vec3 e : {a2, b2}) { vec3 q = closestSeg(a1, b1, e); float ss = dot(e - q, n) - r1 - r2; if (ss < margin) out.push_back({q + n * (r1 + ss * .5f), n, ss}); }
    for (vec3 e : {a1, b1}) { vec3 q = closestSeg(a2, b2, e); float ss = dot(q - e, n) - r1 - r2; if (ss < margin) out.push_back({e + n * (r1 + ss * .5f), n, ss}); }
  }
}
void roundBox(const Shape& A, const Shape& B, float margin, std::vector<Cand>& out, bool flip) {   // A — круглая, B — коробка
  vec3 a, b; float r; roundCore(A, a, b, r);
  float lo = 0, hi = 1;
  if (length(b - a) > 1e-6f) for (int i = 0; i < 24; i++) { float m1 = lo + (hi - lo) / 3, m2 = hi - (hi - lo) / 3;
    if (sdBox(B, lerp(a, b, m1), nullptr) < sdBox(B, lerp(a, b, m2), nullptr)) hi = m2; else lo = m1; }
  vec3 pts[3] = {lerp(a, b, (lo + hi) * .5f), a, b}; int np = length(b - a) > 1e-6f ? 3 : 1;
  vec3 n0; bool have = false;
  for (int i = 0; i < np; i++) { vec3 nb; float d = sdBox(B, pts[i], &nb); float s = d - r; if (s > margin) continue;
    vec3 n = -nb; if (have && dot(n, n0) < .95f) continue; if (!have) { n0 = n; have = true; }
    vec3 p = pts[i] + n * (r + s * .5f); out.push_back({p, flip ? -n : n, s}); }
}
// коробка — коробка: SAT (15 осей) + отсечение грани (до 8 точек, потом сокращаются до 4)
void boxBox(const Shape& A, const Shape& B, float margin, std::vector<Cand>& out) {
  vec3 a[3] = {A.R.col(0), A.R.col(1), A.R.col(2)}, b[3] = {B.R.col(0), B.R.col(1), B.R.col(2)}; vec3 d = B.R.pos() - A.R.pos();
  auto proj = [](const vec3* ax, vec3 h, vec3 L) { return h.x * std::fabs(dot(ax[0], L)) + h.y * std::fabs(dot(ax[1], L)) + h.z * std::fabs(dot(ax[2], L)); };
  float sA = -1e30f, sB = -1e30f, sE = -1e30f; int fA = 0, fB = 0, eA = 0, eB = 0; vec3 nE;
  for (int i = 0; i < 3; i++) { float s = std::fabs(dot(d, a[i])) - A.half[i] - proj(b, B.half, a[i]); if (s > margin) return; if (s > sA) { sA = s; fA = i; } }
  for (int i = 0; i < 3; i++) { float s = std::fabs(dot(d, b[i])) - B.half[i] - proj(a, A.half, b[i]); if (s > margin) return; if (s > sB) { sB = s; fB = i; } }
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) { vec3 L = cross(a[i], b[j]); float l = length(L); if (l < 1e-4f) continue; L = L / l;
    float s = std::fabs(dot(d, L)) - proj(a, A.half, L) - proj(b, B.half, L); if (s > margin) return; if (s > sE) { sE = s; eA = i; eB = j; nE = L; } }
  const float relTol = .95f, absTol = .005f;
  float sF = std::max(sA, sB);
  if (sE > relTol * sF + absTol) {   // ребро — ребро: одна точка
    vec3 n = dot(d, nE) < 0 ? -nE : nE;
    vec3 pa = A.R.pos(); for (int k = 0; k < 3; k++) if (k != eA) pa += a[k] * (A.half[k] * (dot(a[k], n) > 0 ? 1.f : -1.f));
    vec3 pb = B.R.pos(); for (int k = 0; k < 3; k++) if (k != eB) pb += b[k] * (B.half[k] * (dot(b[k], n) > 0 ? -1.f : 1.f));
    vec3 c1, c2; segSeg(pa - a[eA] * A.half[eA], pa + a[eA] * A.half[eA], pb - b[eB] * B.half[eB], pb + b[eB] * B.half[eB], c1, c2);
    float s = dot(c2 - c1, n); out.push_back({(c1 + c2) * .5f, n, s}); return;
  }
  // опорная грань — у той коробки, где разделение больше (с допуском в пользу A — меньше «дрожания» выбора)
  bool refA = !(sB > relTol * sA + absTol);
  const Shape& R = refA ? A : B; const Shape& I = refA ? B : A; const vec3* ra = refA ? a : b; const vec3* ia = refA ? b : a;
  int f = refA ? fA : fB; vec3 dd = refA ? d : -d;
  vec3 nRef = dot(dd, ra[f]) > 0 ? ra[f] : -ra[f];   // наружу от опорной коробки, к другой
  int k = 0; float bestD = -1; for (int i = 0; i < 3; i++) { float t = std::fabs(dot(ia[i], nRef)); if (t > bestD) { bestD = t; k = i; } }
  vec3 nI = dot(ia[k], nRef) > 0 ? -ia[k] : ia[k];   // грань второй коробки, смотрящая навстречу
  int u = (k + 1) % 3, v = (k + 2) % 3; vec3 cI = I.R.pos() + nI * I.half[k];
  vec3 poly[16], tmp[16]; int n = 4;
  poly[0] = cI + ia[u] * I.half[u] + ia[v] * I.half[v]; poly[1] = cI - ia[u] * I.half[u] + ia[v] * I.half[v];
  poly[2] = cI - ia[u] * I.half[u] - ia[v] * I.half[v]; poly[3] = cI + ia[u] * I.half[u] - ia[v] * I.half[v];
  vec3 cR = R.R.pos();
  for (int side = 0; side < 3; side++) { if (side == f) continue;
    for (float sg : {1.f, -1.f}) { vec3 pn = ra[side] * sg; float off = dot(cR, pn) + R.half[side]; int m = 0;   // оставить dot(p, pn) <= off
      for (int i = 0; i < n; i++) { vec3 p = poly[i], q = poly[(i + 1) % n]; float dp = dot(p, pn) - off, dq = dot(q, pn) - off;
        if (dp <= 0) tmp[m++] = p;
        if ((dp < 0) != (dq < 0) && m < 16) { float t = dp / (dp - dq); tmp[m++] = lerp(p, q, t); } }
      n = std::min(m, 16); for (int i = 0; i < n; i++) poly[i] = tmp[i]; if (!n) return; } }
  vec3 fc = cR + nRef * R.half[f]; vec3 nAB = refA ? nRef : -nRef;
  for (int i = 0; i < n; i++) { float s = dot(poly[i] - fc, nRef); if (s > margin) continue; out.push_back({poly[i] - nRef * (s * .5f), nAB, s}); }
}
// выпуклая форма A против треугольников B (только статика): вершины коробки к треугольникам, вершины треугольников в коробку;
// круглые — точки оси к ближайшей точке треугольника
void convexMesh(const Shape& A, const Shape& B, float margin, std::vector<Cand>& out) {
  if (!B.tm) return;
  AABB q = A.box; q.lo -= vec3(margin); q.hi += vec3(margin);
  vec3 ctr = A.R.pos();
  vec3 bv[8]; if (A.type == 0) for (int i = 0; i < 8; i++) bv[i] = xformPoint(A.R, {i & 1 ? A.half.x : -A.half.x, i & 2 ? A.half.y : -A.half.y, i & 4 ? A.half.z : -A.half.z});
  vec3 ra, rb; float rr = 0; if (A.type != 0) roundCore(A, ra, rb, rr);
  float thick = A.type == 0 ? 2 * std::max(A.half.x, std::max(A.half.y, A.half.z)) : 2 * rr;
  B.tm->query(q, [&](int t) {
    const vec3* tr = &B.tm->v[t * 3]; vec3 N = cross(tr[1] - tr[0], tr[2] - tr[0]); float nl = length(N); if (nl < 1e-12f) return; N = N / nl;
    if (dot(ctr - tr[0], N) < 0) N = -N;   // нормаль треугольника — к телу (сетки бывают двусторонними)
    if (A.type == 0) {
      for (int i = 0; i < 8; i++) { float s = dot(bv[i] - tr[0], N); if (s > margin || s < -thick) continue;
        vec3 pp = bv[i] - N * s; vec3 c = closestTri(pp, tr[0], tr[1], tr[2]); if (length(c - pp) > 1e-4f) continue;
        out.push_back({bv[i] - N * (s * .5f), -N, s}); }
      for (int i = 0; i < 3; i++) { vec3 nb; float s = sdBox(A, tr[i], &nb); if (s > margin) continue; out.push_back({tr[i] - nb * (s * .5f), nb, s}); }
    } else {
      int k = 1 + (int)std::ceil(length(rb - ra) / std::max(rr, .01f));
      for (int i = 0; i <= k; i++) { vec3 p = lerp(ra, rb, k ? (float)i / k : 0.f); vec3 c = closestTri(p, tr[0], tr[1], tr[2]); vec3 v = c - p; float dl = length(v);
        float sp = dot(p - tr[0], N); vec3 n; float s;
        if (sp < 0 && std::fabs(dl - std::fabs(sp)) < 1e-3f) { n = -N; s = sp - rr; }    // центр прошёл за плоскость — толкаем вперёд
        else { n = dl > 1e-6f ? v / dl : -N; s = dl - rr; }
        if (s > margin || s < -thick) continue;
        out.push_back({p + n * (rr + s * .5f), n, s}); }
    }
  });
}
void collide(const Shape& A, const Shape& B, float margin, std::vector<Cand>& out) {
  if (A.type == 4) return;
  if (B.type == 4) { convexMesh(A, B, margin, out); return; }
  bool ra = roundShape(A), rb = roundShape(B);
  if (ra && rb) roundRound(A, B, margin, out);
  else if (ra) roundBox(A, B, margin, out, false);
  else if (rb) roundBox(B, A, margin, out, true);
  else boxBox(A, B, margin, out);
}

// ---- решатель ----
struct SB {   // тело в решателе
  int bi = -1; Node* n = nullptr; float invM = 0; m3 invIl, invI, dq; vec3 com, x, v, w, dp, scale; quat q, q0;
  float gscale = 1, ldamp = 0, adamp = 0; bool dyn = false; int island = -1; float roll = 0;
  vec3 g, F, T, lockL{1, 1, 1}, lockA{1, 1, 1}; bool locked = false, ccd = true, canSleep = true; float maxV = 500, maxW = 120;
};
struct CP { vec3 rA, rB, lA, rnA, rnB, wnA, wnB, rtA[2], rtB[2], wtA[2], wtB[2]; float adj = 0, nM = 0, tM[2] = {0, 0}, rel = 0, Pn = 0, Pt[2] = {0, 0}, maxPn = 0; };
struct Man {
  int a = -1, b = -1; int ob = -1; vec3 kv; uint64_t key = 0;   // b < 0 — неподвижное/кинематическое тело ob со скоростью kv
  vec3 n, t[2]; float mu = .5f, e = 0, roll = 0; int np = 0; CP p[4]; m3 rollM; vec3 Proll; bool sensor = false;
};
struct Cached { vec3 lA[4]; float Pn[4], Pt[4][2]; int np = 0; vec3 Proll; };
// сустав в решателе: сторона — подвижное тело sb[k] или неподвижное (начало тела x, поворот q, скорость v/w; мир — нулевые)
struct JSide { int k = -1; vec3 x, v, w; quat q; };
struct JRow {
  Node* n = nullptr; JointRT* rt = nullptr; JSide A, B; int island = -1;
  vec3 la, lb; quat qa, qb;                 // точка и оси сустава в системах тел
  JointAxis lin[3], ang[3]; int twist = 0; bool angAllLocked = true, linAllFree = false, angAllFree = false;
  bool dist = false, dRigid = false, dSpring = false; float dLen = 0, dMin = 0, dMax = 0, dHz = 0, dZeta = 0, Pd = 0, Pdl = 0, Pdh = 0;
  float hz = 60, zeta = 2, breakF = 0, breakT = 0; bool motorOn = false;
};
inline uint64_t pairKey(int a, int b) { if (a > b) std::swap(a, b); return (uint64_t)(uint32_t)a << 32 | (uint32_t)b; }
// сокращение многоугольника контактов до 4 точек: самая глубокая, самая дальняя от неё, наибольший треугольник, наибольший четырёхугольник
int reduce4(Cand* c, int n, vec3 nrm, Cand* out) {
  if (n <= 4) { for (int i = 0; i < n; i++) out[i] = c[i]; return n; }
  int i0 = 0; for (int i = 1; i < n; i++) if (c[i].s < c[i0].s) i0 = i;
  int i1 = -1; float bd = -1; for (int i = 0; i < n; i++) { float d = dot(c[i].p - c[i0].p, c[i].p - c[i0].p); if (d > bd) { bd = d; i1 = i; } }
  int i2 = -1; float ba = -1; for (int i = 0; i < n; i++) { float a = dot(cross(c[i1].p - c[i0].p, c[i].p - c[i0].p), nrm); if (std::fabs(a) > ba) { ba = std::fabs(a); i2 = i; } }
  vec3 P0 = c[i0].p, P1 = c[i1].p, P2 = c[i2].p; float og = dot(cross(P1 - P0, P2 - P0), nrm) >= 0 ? 1.f : -1.f;
  auto ar = [&](vec3 a, vec3 b, vec3 p) { return dot(cross(b - a, p - a), nrm) * og; };
  int i3 = -1; float bq = 0;   // четвёртая — дальше всех за пределами треугольника
  for (int i = 0; i < n; i++) { if (i == i0 || i == i1 || i == i2) continue;
    float out_ = -std::min({ar(P0, P1, c[i].p), ar(P1, P2, c[i].p), ar(P2, P0, c[i].p)}); if (out_ > bq) { bq = out_; i3 = i; } }
  int m = 0; out[m++] = c[i0]; if (i1 != i0) out[m++] = c[i1]; if (i2 != i0 && i2 != i1) out[m++] = c[i2]; if (i3 >= 0) out[m++] = c[i3];
  return m;
}
}  // namespace

struct World::Rigid {
  std::vector<SB> sb; std::vector<int> slot;            // slot[индекс тела] → индекс в sb (−1 — не подвижное)
  std::vector<Man> man; std::unordered_map<uint64_t, Cached> cache;
  std::vector<std::vector<Man>> perBody, perStatic;
  std::vector<int> parent; std::vector<std::vector<int>> islandMan, islandBody, islandJoint;
  std::vector<JRow> jr; std::unordered_set<uint64_t> noCol;   // суставы шага; пары тел, которые не сталкиваются (соединены суставом)
};
void World::RigidDel::operator()(Rigid* r) const { delete r; }

static int findRoot(std::vector<int>& p, int i) { while (p[i] != i) { p[i] = p[p[i]]; i = p[i]; } return i; }

// импульс в точке (Lua: apply_impulse(j, точка), apply_torque_impulse, apply_force)
void World::applyImpulse(Node* n, vec3 J, vec3 at, vec3 angular) {
  if (!n || n->b("freeze")) return;
  float m = std::max(n->f("mass"), .001f);
  n->set("linear_velocity", Var::Vec3(n->v3("linear_velocity") + J / m));
  vec3 L = cross(at, J) + angular;
  if (dot(L, L) > 0 && !n->b("lock_rotation")) { Body* b = body(n);
    mat4 G = n->global(); vec3 sc; mat4 R = unscaled(G, sc); m3 Rm = rotOf(R);
    m3 invIl = m3diag({1 / (m * .1667f), 1 / (m * .1667f), 1 / (m * .1667f)}); vec3 com(0, 0, 0);
    if (b && !b->shapes.empty()) { MassInfo mi = massInfo(*b, R, m, false, n->v3("center_of_mass"), n->f("inertia_scale")); invIl = mi.invI; com = mi.com; }
    if (dot(at, at) > 0) L = cross(at - Rm * com, J) + angular;
    m3 invI = m3mul(m3mul(Rm, invIl), m3T(Rm));
    n->set("angular_velocity", Var::Vec3(n->v3("angular_velocity") + invI * L)); }
  state[n->id].sleep = 0;
}

void World::stepRigid(float dt) {
  if (!rg) rg.reset(new Rigid);
  Rigid& R = *rg; const int N = (int)bodies.size();
  const Config& C0 = cfg;
  const int SUB = clampi(C0.substeps, 1, 64), ITER = clampi(C0.iterations, 1, 64), RELAX = clampi(C0.relaxIterations, 0, 64); const float h = dt / SUB, invH = 1 / h;
  const int SLEEP_FRAMES = std::max(1, (int)std::ceil(std::max(C0.sleepTime, 0.f) / dt)); const float SLEEP_V = C0.sleepLinear, SLEEP_W = C0.sleepAngular;
  // зоны с гравитацией и сопротивлением среды (Area3D): по пересечениям прошлого шага
  struct AreaFx { vec3 add; bool rep = false; int prio = INT32_MIN; vec3 repG; bool damp = false; float ld = 0, ad = 0;
    vec3 flowV; float flowK = 0;                                   // поток (ветер, течение): тело тянется к скорости потока
    struct Fl { float surf, dens, drag; vec3 flowV; }; Fl fl[4]; int nfl = 0; };   // жидкость: уровень поверхности, плотность, вязкость
  std::unordered_map<uint64_t, AreaFx> afx;
  for (auto& a : bodies) { if (a.kind != 3 || !a.n || a.n->freed) continue; int mode = a.n->i("gravity_space_override"); bool dmp = a.n->b("damp_override");
    bool flow = a.n->b("flow_enabled"), fluid = a.n->b("fluid_enabled"); if (!mode && !dmp && !flow && !fluid) continue;
    auto sit = state.find(a.n->id); if (sit == state.end()) continue;
    mat4 AG = a.n->global(); float g = a.n->f("gravity"); bool pt = a.n->b("gravity_point"); vec3 dir = a.n->v3("gravity_direction"); float dl = length(dir); dir = dl > 0 ? dir / dl : vec3(0, -1, 0);
    vec3 ctr = xformPoint(AG, a.n->v3("gravity_point_center")); int prio = a.n->i("priority");
    vec3 asc; mat4 AR = unscaled(AG, asc); vec3 fv = xformDir(AR, a.n->v3("flow_velocity")); float fk = std::min(std::max(a.n->f("flow_strength"), 0.f), .5f / std::max(dt, 1e-4f));
    for (uint64_t id : sit->second.overlaps) { AreaFx& F = afx[id];
      if (flow) { F.flowV = F.flowK > 0 ? (F.flowV * F.flowK + fv * fk) / std::max(F.flowK + fk, 1e-6f) : fv; F.flowK += fk; }
      if (fluid && F.nfl < 4) F.fl[F.nfl++] = {AG.pos().y + a.n->f("fluid_surface") * asc.y, std::max(a.n->f("fluid_density"), 0.f), std::max(a.n->f("fluid_drag"), 0.f), flow ? fv : vec3()};   // течение воды — только если включён поток
      if (!mode && !dmp) continue;
      if (mode) { vec3 gv = dir * g;
        if (pt) { Node* on = nullptr; eachById(id, [&](Node* o) { on = o; }); if (on) { vec3 d = ctr - on->global().pos(); float l = length(d); gv = l > 1e-4f ? d * (g / l) : vec3(); } }
        if (mode == 1) F.add += gv; else if (prio >= F.prio) { F.rep = true; F.prio = prio; F.repG = gv; } }
      if (dmp) { F.damp = true; F.ld = std::max(F.ld, a.n->f("linear_damp")); F.ad = std::max(F.ad, a.n->f("angular_damp")); } } }
  R.sb.clear(); R.slot.assign(N, -1);
  // 1) подвижные тела: масса, инерция, центр масс, скорость
  for (int bi = 0; bi < N; bi++) { Body& b = bodies[bi];
    if (b.kind != 2 || !b.n || b.shapes.empty()) continue; params(b, stepNo); if (b.freeze) continue;
    Node* n = b.n; SB s; s.bi = bi; s.n = n; s.dyn = true;
    mat4 G = n->global(); mat4 Ru = unscaled(G, s.scale);
    MassInfo mi = massInfo(b, Ru, b.mass, n->b("lock_rotation"), n->v3("center_of_mass"), n->f("inertia_scale"));
    s.invM = mi.invMass; s.invIl = mi.invI; s.com = mi.com;
    m3 Rm = rotOf(Ru); s.q = s.q0 = quatFromMat(Ru); s.x = Ru.pos() + Rm * s.com;
    s.invI = m3mul(m3mul(Rm, s.invIl), m3T(Rm));
    s.v = n->v3("linear_velocity"); s.w = n->v3("angular_velocity");
    s.gscale = b.gscale; s.ldamp = b.damp; s.adamp = n->f("angular_damp"); s.roll = n->f("rolling_friction");
    s.F = n->v3("constant_force"); s.T = n->v3("constant_torque"); s.maxV = std::max(n->f("max_linear_velocity"), 0.f); s.maxW = std::max(n->f("max_angular_velocity"), 0.f);
    s.ccd = n->b("continuous_cd"); s.canSleep = n->b("can_sleep") && C0.sleeping;
    s.lockL = {n->b("lock_linear_x") ? 0.f : 1.f, n->b("lock_linear_y") ? 0.f : 1.f, n->b("lock_linear_z") ? 0.f : 1.f};
    s.lockA = {n->b("lock_angular_x") ? 0.f : 1.f, n->b("lock_angular_y") ? 0.f : 1.f, n->b("lock_angular_z") ? 0.f : 1.f};
    s.locked = s.lockL.x * s.lockL.y * s.lockL.z * s.lockA.x * s.lockA.y * s.lockA.z == 0;
    if (s.lockA.x * s.lockA.y * s.lockA.z == 0) { m3 Pm = m3diag(s.lockA); s.invI = m3mul(m3mul(Pm, s.invI), Pm); }   // запрет вращения вокруг мировых осей
    if (s.lockL.x * s.lockL.y * s.lockL.z == 0) { s.v = s.v * s.lockL; } s.w = s.w * s.lockA;
    s.g = gravity * s.gscale;
    { auto fx = afx.find(n->id); if (fx != afx.end()) { const AreaFx& F = fx->second; vec3 base = F.rep ? F.repG : gravity; s.g = (base + F.add) * s.gscale;
        if (F.damp) { s.ldamp = F.ld; s.adamp = F.ad; }
        float mass = s.invM > 0 ? 1 / s.invM : 0;
        if (F.flowK > 0 || F.nfl > 0) s.canSleep = false;                    // в потоке и в воде тело не засыпает (иначе зона его «теряет»)
        if (F.flowK > 0 && F.nfl == 0) s.F += (F.flowV - s.v) * (F.flowK * mass);   // в воде течение действует через вязкость (ниже)          // ветер / течение: тянет к скорости потока
        // плавучесть по Архимеду: каждая форма — по своей погружённой части; сила в центре погружённой части (лодка выравнивается)
        vec3 gb = base + F.add; float gl = length(gb); vec3 upv = gl > 1e-5f ? gb / -gl : vec3(0, 1, 0); if (gl < 1e-5f) gl = 0;
        for (int fi = 0; fi < F.nfl; fi++) { const auto& L = F.fl[fi]; float subAll = 0, volAll = 0;
          for (auto& sh : b.shapes) { if (sh.type == 4) continue; float vol; vec3 In; shapeUnitInertia(sh, vol, In);
            float hgt = sh.box.hi.y - sh.box.lo.y; float frac = hgt > 1e-6f ? clampf((L.surf - sh.box.lo.y) / hgt, 0, 1) : 0; volAll += vol; if (frac <= 0) continue;
            vec3 Fb = upv * (L.dens * vol * frac * gl); vec3 pc = (sh.box.lo + sh.box.hi) * .5f; pc.y = (sh.box.lo.y + std::min(L.surf, sh.box.hi.y)) * .5f;
            s.F += Fb; s.T += cross(pc - s.x, Fb); subAll += vol * frac; }
          float fr = volAll > 0 ? subAll / volAll : 0;
          if (fr > 0) { s.ldamp += L.drag * fr; s.adamp += L.drag * fr; if (dot(L.flowV, L.flowV) > 0) s.F += (L.flowV - s.v) * (L.drag * fr * mass); } } } }
    R.slot[bi] = (int)R.sb.size(); R.sb.push_back(s); }
  const int NS = (int)R.sb.size();
  auto asleep = [&](int k) { const SB& s = R.sb[k]; State& S = st(s.n); return s.canSleep && S.sleep >= SLEEP_FRAMES && length(s.v) < SLEEP_V && length(s.w) < SLEEP_W; };
  std::vector<uint8_t> sleeping(NS, 0); for (int k = 0; k < NS; k++) sleeping[k] = asleep(k);
  // скорость кинематических тел: персонаж — velocity, движущееся тело — по сдвигу с прошлого шага
  auto kinVel = [&](const Body& o) -> vec3 {
    if (!o.n) return {}; if (o.kind == 1) return o.n->v3("velocity");
    if (o.kind == 2) return o.n->v3("linear_velocity");   // замороженное
    auto it = platG.find(o.n->id); if (it != platG.end()) return (o.n->global().pos() - it->second.pos()) / dt + o.cv;
    return o.cv; };
  // скорость точки неподвижной поверхности: движение тела + «конвейер» и «карусель» (constant_linear/angular_velocity)
  auto kinVelAt = [&](const Body& o, vec3 p) -> vec3 { vec3 v = kinVel(o); if (o.n && dot(o.cw, o.cw) > 0) v += cross(o.cw, p - o.n->global().pos()); return v; };
  // ---- суставы: собрать строки решателя (точки и оси — в системах тел, захвачены при первом шаге) ----
  R.jr.clear(); R.noCol.clear();
  auto bodyIndex = [&](Node* x) -> int { if (!x) return -1; auto it = where.find(x); return it != where.end() && it->second < N && bodies[it->second].n == x ? it->second : -1; };
  auto poseOf = [&](Node* x, vec3& p, quat& q) { if (!x) { p = {}; q = quat(); return; } vec3 sc; mat4 Ru = unscaled(x->global(), sc); p = Ru.pos(); q = quatFromMat(Ru); };
  for (Node* j : jointNodes) {
    if (j->freed || !j->b("enabled")) continue;
    Node* na = j->find(j->s("node_a")); Node* nb = j->find(j->s("node_b"));
    if (na && (na->freed || !na->is("CollisionObject3D"))) na = nullptr; if (nb && (nb->freed || !nb->is("CollisionObject3D"))) nb = nullptr;
    if (na == nb) continue; if (!na) { std::swap(na, nb); }   // соединение с миром: тело — всегда сторона A
    if (!na) continue;
    int ba = bodyIndex(na), bb = bodyIndex(nb); int ka = ba >= 0 ? R.slot[ba] : -1, kb = bb >= 0 ? R.slot[bb] : -1;
    if (ka < 0 && kb < 0) continue;
    JointRT& rt = joints[j->id]; uint64_t ida = na->id, idb = nb ? nb->id : 0;
    if (rt.broken) continue;
    const std::string& t = j->type;
    if (!rt.valid || rt.a != ida || rt.b != idb || rt.tver != j->tver) {   // захват: где сустав относительно тел сейчас
      JointRT f; f.valid = true; f.a = ida; f.b = idb; f.tver = j->tver;
      vec3 jsc; mat4 JR = unscaled(j->global(), jsc); vec3 pj = JR.pos(); quat qj = quatFromMat(JR);
      vec3 pa; quat qa; poseOf(na, pa, qa); f.la = rotate(conj(qa), pj - pa); f.qa = conj(qa) * qj;
      vec3 pb; quat qb; poseOf(nb, pb, qb);
      vec3 pjB = pj; if (t == "SpringJoint3D") { vec3 ab = j->v3("anchor_b"); pjB = nb ? pb + rotate(qb, ab) : pj + ab; }
      f.lb = rotate(conj(qb), pjB - pb); f.qb = conj(qb) * qj; f.len0 = length(pjB - pj);
      rt = f; }
    JRow J; J.n = j; J.rt = &rt; J.la = rt.la; J.lb = rt.lb; J.qa = rt.qa; J.qb = rt.qb;
    auto side = [&](JSide& S, int k, int bi, Node* x) { S.k = k; if (k >= 0) return; poseOf(x, S.x, S.q); if (bi >= 0) S.v = kinVel(bodies[bi]); };
    side(J.A, ka, ba, na); side(J.B, kb, bb, nb);
    J.hz = j->f("stiffness_hz") > 0 ? j->f("stiffness_hz") : C0.jointHz; J.zeta = j->f("damping_ratio") > 0 ? j->f("damping_ratio") : C0.jointDamping;
    J.breakF = j->f("break_force"); J.breakT = j->f("break_torque");
    for (int i = 0; i < 3; i++) { J.lin[i].mode = 1; J.ang[i].mode = 1; }
    auto lim = [&](JointAxis& A, bool use, float lo, float hi) { A.mode = use ? 2 : 0; A.lo = std::min(lo, hi); A.hi = std::max(lo, hi); };
    auto spring = [&](JointAxis& A, const char* pre) { std::string p = pre; if (!j->b((p + "spring_enabled").c_str())) return; A.spring = true; if (A.mode == 1) A.mode = 0;
      A.springHz = std::max(j->f((p + "spring_hz").c_str()), .001f); A.springZeta = std::max(j->f((p + "spring_damping").c_str()), 0.f); A.rest = j->f((p + "spring_target").c_str()); };
    auto motor = [&](JointAxis& A, const char* pre) { std::string p = pre; if (!j->b((p + "motor_enabled").c_str())) return; A.motor = true;
      A.motorV = j->f((p + "motor_target_velocity").c_str()); A.motorMax = std::max(j->f((p + "motor_max_force").c_str()), 0.f); };
    if (t == "PinJoint3D") { for (int i = 0; i < 3; i++) J.ang[i].mode = 0; }
    else if (t == "HingeJoint3D") { J.twist = 2; lim(J.ang[2], j->b("use_limit"), j->f("lower_limit"), j->f("upper_limit")); spring(J.ang[2], ""); motor(J.ang[2], ""); }
    else if (t == "SliderJoint3D") { lim(J.lin[0], j->b("use_limit"), j->f("lower_limit"), j->f("upper_limit")); spring(J.lin[0], ""); motor(J.lin[0], "");
      if (j->b("free_rotation")) { J.twist = 0; J.ang[0].mode = 0; } }
    else if (t == "ConeTwistJoint3D") { J.twist = 0; float sw = j->f("swing_span"), tw = j->f("twist_span");
      if (sw >= PI * .999f) { J.ang[1].mode = J.ang[2].mode = 0; } else { lim(J.ang[1], true, -sw, sw); lim(J.ang[2], true, -sw, sw); }
      if (tw >= PI * .999f) J.ang[0].mode = 0; else lim(J.ang[0], true, -tw, tw);
      if (j->b("spring_enabled")) for (int i = 0; i < 3; i++) { JointAxis& A = J.ang[i]; A.spring = true; A.springHz = std::max(j->f("spring_hz"), .001f); A.springZeta = std::max(j->f("spring_damping"), 0.f); A.rest = 0; } }
    else if (t == "Generic6DOFJoint3D") { static const char* ax[3] = {"x", "y", "z"};
      for (int i = 0; i < 3; i++) for (int a = 0; a < 2; a++) { std::string p = std::string(a ? "angular_" : "linear_") + ax[i] + "_"; JointAxis& A = a ? J.ang[i] : J.lin[i];
        int m = j->i((p + "mode").c_str()); A.mode = m == 0 ? 1 : m == 1 ? 0 : 2; A.lo = std::min(j->f((p + "lower").c_str()), j->f((p + "upper").c_str())); A.hi = std::max(j->f((p + "lower").c_str()), j->f((p + "upper").c_str()));
        spring(A, p.c_str()); motor(A, p.c_str()); }
      J.twist = 0; }
    else if (t == "SpringJoint3D") { J.dist = true; for (int i = 0; i < 3; i++) { J.lin[i].mode = 0; J.ang[i].mode = 0; }
      J.dLen = j->f("length") > 0 ? j->f("length") : rt.len0; J.dMin = j->f("min_length"); J.dMax = j->f("max_length");
      J.dHz = j->f("spring_hz"); J.dZeta = std::max(j->f("spring_damping"), 0.f); J.dSpring = J.dHz > 0; J.dRigid = !J.dSpring && J.dMin <= 0 && J.dMax <= 0;
      J.Pd = rt.Pd; J.Pdl = rt.Pdl; J.Pdh = rt.Pdh; }
    // FixedJoint3D — всё закреплено (значения по умолчанию)
    // сустав к миру: решатель считает движение мира относительно тела, а пользователь задаёт движение тела — меняем знак
    if (!nb) for (int i = 0; i < 3; i++) for (JointAxis* A : {&J.lin[i], &J.ang[i]}) { float lo = A->lo; A->lo = -A->hi; A->hi = -lo; A->rest = -A->rest; A->motorV = -A->motorV; }
    int nl = 0; for (int i = 0; i < 3; i++) if (J.ang[i].mode != 1) { nl++; if (t != "HingeJoint3D" && t != "ConeTwistJoint3D" && t != "Generic6DOFJoint3D" && t != "SliderJoint3D") J.twist = i; }
    J.angAllLocked = nl == 0; J.angAllFree = true; J.linAllFree = true;
    for (int i = 0; i < 3; i++) { if (J.ang[i].mode != 0 || J.ang[i].spring || J.ang[i].motor) J.angAllFree = false; if (J.lin[i].mode != 0 || J.lin[i].spring || J.lin[i].motor) J.linAllFree = false; }
    if (t == "Generic6DOFJoint3D" && nl == 1) for (int i = 0; i < 3; i++) if (J.ang[i].mode != 1) J.twist = i;
    if (C0.jointWarmStart) for (int i = 0; i < 3; i++) { auto cp = [](JointAxis& d, const JointAxis& s) { d.P = s.P; d.Plo = s.Plo; d.Phi = s.Phi; d.Ps = s.Ps; d.Pm = s.Pm; };
      cp(J.lin[i], rt.lin[i]); cp(J.ang[i], rt.ang[i]); }
    for (int i = 0; i < 3; i++) if ((J.lin[i].motor && J.lin[i].motorV != 0) || (J.ang[i].motor && J.ang[i].motorV != 0)) J.motorOn = true;
    if (J.motorOn) { if (ka >= 0) { sleeping[ka] = 0; st(R.sb[ka].n).sleep = 0; } if (kb >= 0) { sleeping[kb] = 0; st(R.sb[kb].n).sleep = 0; } }
    if (j->b("exclude_nodes_from_collision") && ba >= 0 && bb >= 0) R.noCol.insert(pairKey(ba, bb));
    R.jr.push_back(J);
  }
  // ---- машины (VehicleBody3D): подвеска лучами, сцепление шин по кругу трения, мотор, тормоз, руль ----
  for (int k = 0; k < NS; k++) { SB& s = R.sb[k]; Node* vn = s.n; if (vn->type != "VehicleBody3D") continue;
    std::vector<Node*> wl; for (auto& c : vn->children) if (!c->freed && c->type == "VehicleWheel3D") wl.push_back(c.get());
    if (wl.empty()) continue;
    mat4 G = vn->global(); vec3 vsc; mat4 Ru = unscaled(G, vsc); vec3 up = Ru.col(1), fwd0 = -Ru.col(2);
    float engine = vn->f("engine_force"), brake = std::max(vn->f("brake"), 0.f), steer = vn->f("steering");
    int nTr = 0; for (Node* w : wl) if (w->b("use_as_traction")) nTr++;
    float mass = s.invM > 0 ? 1 / s.invM : 1, mShare = mass / wl.size();
    std::vector<uint64_t> ex{vn->id}; for (auto& c : vn->children) ex.push_back(c->id);
    uint32_t mask = (uint32_t)std::max(vn->i("collision_mask"), 0); bool moving = std::fabs(engine) > 1e-3f;
    for (Node* w : wl) { WheelRT& W = wheels[w->id];
      if (!W.init) { W.init = true; W.restPos = w->v3("position"); W.restRot = w->v3("rotation"); W.restScale = w->v3("scale"); }
      float rad = std::max(w->f("wheel_radius"), .01f), rest = std::max(w->f("suspension_rest_length"), 0.f);
      vec3 centerRest = xformPoint(G, W.restPos), mount = centerRest + up * rest;
      W.steer = w->b("use_as_steering") ? steer : 0.f;
      Hit hit; W.contact = raycast(mount, mount - up * (rest + rad), hit, ex, mask); float dist = rest;
      float cs = std::cos(W.steer), sn = std::sin(W.steer); vec3 fwd = fwd0 * cs + cross(up, fwd0) * sn;
      if (W.contact) {
        dist = std::max(hit.t - rad, 0.f); W.comp = rest - dist; W.ground = hit.collider;
        vec3 r = hit.pos - s.x; vec3 vp = s.v + cross(s.w, r);
        float f = std::max(w->f("suspension_hz"), .05f), ze = std::max(w->f("suspension_damping"), 0.f);
        float kS = mShare * (2 * PI * f) * (2 * PI * f), cD = 2 * ze * std::sqrt(kS * mShare);
        float Fs = kS * W.comp - cD * dot(vp, up); float mxF = w->f("max_suspension_force"); Fs = std::max(Fs, 0.f); if (mxF > 0) Fs = std::min(Fs, mxF);
        vec3 nrm = hit.normal; vec3 fw = fwd - nrm * dot(fwd, nrm); float fl = length(fw); fw = fl > 1e-5f ? fw / fl : fwd; vec3 lat = cross(nrm, fw);
        float vlong = dot(vp, fw), vlat = dot(vp, lat);
        float grip = std::max(w->f("friction_slip"), 0.f) * Fs * dt;
        float Jlat = -vlat * mShare * clampf(w->f("lateral_grip"), 0, 1);
        float Jlong = (w->b("use_as_traction") && nTr ? engine / nTr : 0.f) * dt;
        float wb = brake * (w->b("use_as_brake") ? 1.f : 0.f) * dt; if (wb > 0) { float stopJ = std::fabs(vlong) * mShare; Jlong += -(vlong > 0 ? 1.f : -1.f) * std::min(wb, stopJ); }
        Jlong -= vlong * mShare * clampf(w->f("rolling_resistance"), 0, 1) * dt;
        vec3 Jt = lat * Jlat + fw * Jlong; float jl = length(Jt); W.skid = 0;
        if (jl > grip && jl > 0) { W.skid = 1 - grip / jl; Jt = Jt * (grip / jl); }
        vec3 J = up * (Fs * dt) + Jt;
        s.v += J * s.invM; s.w += s.invI * cross(r, J);
        W.spin = wrapAngle(W.spin - vlong / rad * dt); W.rpm = vlong / rad * 60 / TAU;
      } else { W.comp = 0; W.ground = nullptr; W.skid = 0; if (w->b("use_as_traction") && moving) W.spin = wrapAngle(W.spin - (engine > 0 ? 1.f : -1.f) * 8 * dt); }
      vec3 cl = W.restPos + vec3(0, W.comp / std::max(vsc.y, 1e-4f), 0);
      w->set("position", Var::Vec3(cl)); w->set("rotation", Var::Vec3(W.restRot + vec3(W.spin, W.steer, 0)));
    }
    sleeping[k] = 0; st(vn).sleep = 0;
  }
  // 2) широкая фаза: подвижные — сортировка с проходом по оси X; статика — BVH. Узкая — в потоках, по телу
  std::vector<std::pair<float, int>> sap; sap.reserve(NS); std::vector<AABB> ex(NS);
  const float specM = std::max(C0.speculativeMargin, 0.f);
  for (int k = 0; k < NS; k++) { const SB& s = R.sb[k]; AABB e = bodies[s.bi].box; float m = specM + (s.ccd ? length(s.v) * dt * 1.2f + length(s.w) * dt * .5f : 0.f);
    e.lo -= vec3(m); e.hi += vec3(m); ex[k] = e; sap.push_back({e.lo.x, k}); }
  std::sort(sap.begin(), sap.end());
  std::vector<std::vector<int>> pairs(NS);   // для тела k — другие подвижные (k < j), с которыми коробки пересекаются
  for (size_t i = 0; i < sap.size(); i++) { int k = sap[i].second; const AABB& a = ex[k];
    for (size_t j = i + 1; j < sap.size() && sap[j].first <= a.hi.x; j++) { int l = sap[j].second; const AABB& b = ex[l];
      if (a.lo.y > b.hi.y || a.hi.y < b.lo.y || a.lo.z > b.hi.z || a.hi.z < b.lo.z) continue;
      if (sleeping[k] && sleeping[l]) continue;
      if (!layersHit(bodies[R.sb[k].bi], bodies[R.sb[l].bi])) continue;
      if (!R.noCol.empty() && R.noCol.count(pairKey(R.sb[k].bi, R.sb[l].bi))) continue;
      if (k < l) pairs[k].push_back(l); else pairs[l].push_back(k); } }
  // прочие (не твёрдые) тела, кроме статики в дереве: персонажи, замороженные — перебираются по коробкам
  std::vector<int> others; for (int bi : dyn) if (R.slot[bi] < 0 && movable(bodies[bi])) others.push_back(bi);
  if ((int)R.perBody.size() < NS) R.perBody.resize(NS);
  auto makeMan = [&](int k, int l, int ob, const Body& A, const Body& B, std::vector<Man>& outM, std::vector<Cand>& cv) {
    const SB& sa = R.sb[k];
    float va = sa.ccd ? length(sa.v) : 0.f, vb = l >= 0 ? (R.sb[l].ccd ? length(R.sb[l].v) : 0.f) : length(kinVel(B));
    float margin = std::min(specM + (va + vb) * dt * 1.1f, 200.f);
    for (int ia = 0; ia < (int)A.shapes.size(); ia++) for (int ib = 0; ib < (int)B.shapes.size(); ib++) {
      const Shape& SA = A.shapes[ia]; const Shape& SBs = B.shapes[ib];
      AABB qa = SA.box; qa.lo -= vec3(margin); qa.hi += vec3(margin); if (!TriMesh::ov(qa, SBs.box)) continue;
      cv.clear(); collide(SA, SBs, margin, cv); if (cv.empty()) continue;
      // группы по нормали (на сетке тело может касаться пола и стены сразу): до 4 многообразий по 4 точки
      std::sort(cv.begin(), cv.end(), [](const Cand& x, const Cand& y) { return x.s < y.s; });
      Cand grp[4][24]; int gn[4] = {0, 0, 0, 0}; vec3 gN[4]; int ng = 0;
      for (auto& c : cv) { int g = -1; for (int i = 0; i < ng; i++) if (dot(c.n, gN[i]) > .9f) { g = i; break; }
        if (g < 0) { if (ng == 4) continue; g = ng++; gN[g] = c.n; }
        bool dup = false; for (int i = 0; i < gn[g]; i++) if (dot(grp[g][i].p - c.p, grp[g][i].p - c.p) < 1e-6f) { dup = true; break; }
        if (!dup && gn[g] < 24) grp[g][gn[g]++] = c; }
      for (int g = 0; g < ng; g++) {
        Man M; M.a = k; M.b = l; M.ob = l < 0 ? ob : -1; M.n = gN[g]; basis(M.n, M.t[0], M.t[1]);
        M.key = fnv(&A.n->id, 8, fnv(&B.n->id, 8)) ^ ((uint64_t)(ia * 977 + ib * 131 + g) << 48);
        Cand red[4]; M.np = reduce4(grp[g], gn[g], M.n, red);
        for (int i = 0; i < M.np; i++) { M.p[i].lA = red[i].p; M.p[i].adj = red[i].s; }
        outM.push_back(M); } }
  };
  if ((int)R.perStatic.size() < NS) R.perStatic.resize(NS);
  jobs::each((size_t)NS, 16, [&](size_t ku) { int k = (int)ku; auto& outM = R.perBody[k]; outM.clear();
    thread_local std::vector<Cand> cv; const Body& A = bodies[R.sb[k].bi];
    for (int l : pairs[k]) makeMan(k, l, -1, A, bodies[R.sb[l].bi], outM, cv); });
  // 3) острова: подвижные, связанные контактами. Остров спит, если все его тела спят
  R.parent.resize(NS); for (int k = 0; k < NS; k++) R.parent[k] = k;
  for (int k = 0; k < NS; k++) for (auto& m : R.perBody[k]) { int x = findRoot(R.parent, m.a), y = findRoot(R.parent, m.b); if (x != y) R.parent[std::max(x, y)] = std::min(x, y); }
  for (auto& J : R.jr) if (J.A.k >= 0 && J.B.k >= 0) { int x = findRoot(R.parent, J.A.k), y = findRoot(R.parent, J.B.k); if (x != y) R.parent[std::max(x, y)] = std::min(x, y); }
  std::vector<int> isl(NS, -1); int NI = 0;
  for (int k = 0; k < NS; k++) { int r = findRoot(R.parent, k); if (isl[r] < 0) isl[r] = NI++; R.sb[k].island = isl[r]; }
  std::vector<uint8_t> islSleep(NI, 1);
  for (int k = 0; k < NS; k++) if (!sleeping[k]) islSleep[R.sb[k].island] = 0;
  for (auto& J : R.jr) J.island = R.sb[J.A.k >= 0 ? J.A.k : J.B.k].island;
  // статика, персонажи, замороженные — для тел неспящих островов (и разбуженных в этом шаге)
  jobs::each((size_t)NS, 16, [&](size_t ku) { int k = (int)ku; auto& outM = R.perStatic[k]; outM.clear();
    if (islSleep[R.sb[k].island]) return;
    thread_local std::vector<Cand> cv; thread_local std::vector<int> cand;
    const SB& sa = R.sb[k]; const Body& A = bodies[sa.bi];
    auto nodeOk = [&](const BoxTree::N& nd) { return TriMesh::ov(nd.b, ex[k]); }; auto bodyOk = [&](const Body& b) { return TriMesh::ov(ex[k], b.box); };
    gatherStatics(*this, nodeOk, bodyOk, sa.bi, cand);
    auto jointed = [&](int bi) { return !R.noCol.empty() && R.noCol.count(pairKey(sa.bi, bi)); };
    for (int bi : cand) if (layersHit(A, bodies[bi]) && !jointed(bi)) makeMan(k, -1, bi, A, bodies[bi], outM, cv);
    for (int bi : others) if (bi != sa.bi && layersHit(A, bodies[bi]) && !jointed(bi) && TriMesh::ov(ex[k], bodies[bi].box)) makeMan(k, -1, bi, A, bodies[bi], outM, cv); });
  R.man.clear(); for (int k = 0; k < NS; k++) { for (auto& m : R.perStatic[k]) R.man.push_back(m); for (auto& m : R.perBody[k]) R.man.push_back(m); }
  if ((int)R.islandBody.size() < NI) { R.islandBody.resize(NI); R.islandMan.resize(NI); R.islandJoint.resize(NI); }
  for (int i = 0; i < NI; i++) { R.islandBody[i].clear(); R.islandMan[i].clear(); R.islandJoint[i].clear(); }
  for (int i = 0; i < (int)R.jr.size(); i++) R.islandJoint[R.jr[i].island].push_back(i);
  for (int k = 0; k < NS; k++) R.islandBody[R.sb[k].island].push_back(k);
  for (int i = 0; i < (int)R.man.size(); i++) R.islandMan[R.sb[R.man[i].a].island].push_back(i);
  // 4) подготовка контактов: материалы, плечи, массы, тёплый старт
  for (auto& M : R.man) {
    SB& A = R.sb[M.a]; const Body& BA = bodies[A.bi]; const Body& BB = M.b >= 0 ? bodies[R.sb[M.b].bi] : bodies[M.ob];
    float fa = BA.friction, fb = !BB.n ? 1.f : BB.kind == 1 ? .5f : BB.n->f("friction"), ea = BA.bounce, eb = BB.n ? BB.n->f("bounce") : 0;
    M.mu = std::sqrt(std::max(fa, 0.f) * std::max(fb, 0.f)); M.e = std::max(ea, eb);
    { vec3 cp(0, 0, 0); for (int i = 0; i < M.np; i++) cp += M.p[i].lA; if (M.np) cp = cp / (float)M.np; M.kv = M.b < 0 ? kinVelAt(BB, cp) : vec3(); }
    bool roundA = BA.shapes.size() == 1 && roundShape(BA.shapes[0]);
    M.roll = roundA ? A.roll * BA.shapes[0].r : 0;
    const SB* Bp = M.b >= 0 ? &R.sb[M.b] : nullptr;
    vec3 vA = A.v, wA = A.w, vB = Bp ? Bp->v : M.kv, wB = Bp ? Bp->w : vec3();
    auto cit = R.cache.find(M.key); const Cached* C = cit != R.cache.end() ? &cit->second : nullptr;
    m3 RAt = m3T(rotQ(A.q));
    for (int i = 0; i < M.np; i++) { CP& c = M.p[i]; vec3 p = c.lA; float s = c.adj;
      c.rA = p - A.x; c.rB = Bp ? p - Bp->x : vec3(); c.adj = s - dot(c.rB - c.rA, M.n);
      // якобианы на весь шаг: плечо × направление и его отклик через обратную инерцию
      c.rnA = cross(c.rA, M.n); c.rnB = Bp ? cross(c.rB, M.n) : vec3(); c.wnA = A.invI * c.rnA; c.wnB = Bp ? Bp->invI * c.rnB : vec3();
      float k = A.invM + dot(c.rnA, c.wnA) + (Bp ? Bp->invM + dot(c.rnB, c.wnB) : 0); c.nM = k > 0 ? 1 / k : 0;
      for (int t = 0; t < 2; t++) { c.rtA[t] = cross(c.rA, M.t[t]); c.rtB[t] = Bp ? cross(c.rB, M.t[t]) : vec3(); c.wtA[t] = A.invI * c.rtA[t]; c.wtB[t] = Bp ? Bp->invI * c.rtB[t] : vec3();
        float kt = A.invM + dot(c.rtA[t], c.wtA[t]) + (Bp ? Bp->invM + dot(c.rtB[t], c.wtB[t]) : 0); c.tM[t] = kt > 0 ? 1 / kt : 0; }
      vec3 dv = vB + cross(wB, c.rB) - vA - cross(wA, c.rA); c.rel = dot(dv, M.n);
      c.lA = RAt * c.rA; c.Pn = c.Pt[0] = c.Pt[1] = 0; c.maxPn = 0;
      if (C) { int best = -1; float bd = .02f * .02f; for (int j = 0; j < C->np; j++) { float d = dot(C->lA[j] - c.lA, C->lA[j] - c.lA); if (d < bd) { bd = d; best = j; } }
        if (best >= 0) { c.Pn = C->Pn[best]; c.Pt[0] = C->Pt[best][0]; c.Pt[1] = C->Pt[best][1]; } } }
    M.Proll = C && M.roll > 0 ? C->Proll : vec3();
    if (M.roll > 0) { m3 K = A.invI; if (Bp) K = m3add(K, Bp->invI); M.rollM = m3inv(K); }
  }
  // мягкие контакты: жёсткость 30 Гц (с неподвижными — 60 Гц), затухание 10
  auto soft = [](float hz, float zeta, float hh, float& biasRate, float& massScale, float& impScale) {
    float om = 2 * PI * hz, a1 = 2 * zeta + hh * om, a2 = hh * om * a1, a3 = 1 / (1 + a2); biasRate = om / a1; massScale = a2 * a3; impScale = a3; };
  float hz = std::min(std::max(C0.contactHz, .1f), .25f / h), zeta = std::max(C0.contactDamping, 0.f); float brD, msD, isD, brS, msS, isS; soft(hz, zeta, h, brD, msD, isD); soft(2 * hz, zeta, h, brS, msS, isS);
  const float maxLin = std::max(C0.maxLinearVelocity, 1.f);
  const float maxPush = std::max(C0.maxPush, 0.f), restThresh = std::max(C0.restitutionThreshold, 0.f);
  // импульсы по нормали и касательным: скорость тела меняется на P/m, угловая — на I⁻¹(r × P)
  auto pushN = [&](const Man& M, const CP& c, float imp) { SB& A = R.sb[M.a]; A.v -= M.n * (imp * A.invM); A.w -= c.wnA * imp;
    if (M.b >= 0) { SB& B = R.sb[M.b]; B.v += M.n * (imp * B.invM); B.w += c.wnB * imp; } };
  auto pushT = [&](const Man& M, const CP& c, float i0, float i1) { SB& A = R.sb[M.a]; A.v -= (M.t[0] * i0 + M.t[1] * i1) * A.invM; A.w -= c.wtA[0] * i0 + c.wtA[1] * i1;
    if (M.b >= 0) { SB& B = R.sb[M.b]; B.v += (M.t[0] * i0 + M.t[1] * i1) * B.invM; B.w += c.wtB[0] * i0 + c.wtB[1] * i1; } };
  auto relV = [&](const Man& M, vec3& dv, vec3& wA, vec3& wB) { const SB& A = R.sb[M.a]; wA = A.w; if (M.b >= 0) { dv = R.sb[M.b].v - A.v; wB = R.sb[M.b].w; } else { dv = M.kv - A.v; wB = {}; } };
  auto solveMan = [&](Man& M, bool useBias) {
    SB& A = R.sb[M.a]; SB* B = M.b >= 0 ? &R.sb[M.b] : nullptr; float totalN = 0;
    float br = B ? brD : brS, ms = B ? msD : msS, is = B ? isD : isS;
    vec3 dpAB = (B ? B->dp : vec3()) - A.dp;
    for (int i = 0; i < M.np; i++) { CP& c = M.p[i];
      vec3 d = dpAB + (B ? B->dq * c.rB - c.rB : vec3()) - (A.dq * c.rA - c.rA); float s = dot(d, M.n) + c.adj + (B ? dot(c.rB, M.n) : 0) - dot(c.rA, M.n);
      float bias = 0, mS = 1, iS = 0;
      if (s > 0) bias = s * invH;                                   // спекулятивный: можно подойти ровно до касания
      else if (useBias) { bias = std::max(br * s, -maxPush); mS = ms; iS = is; }
      vec3 dv, wA, wB; relV(M, dv, wA, wB);
      float vn = dot(dv, M.n) + dot(wB, c.rnB) - dot(wA, c.rnA);
      float imp = -c.nM * mS * (vn + bias) - iS * c.Pn; float np = std::max(c.Pn + imp, 0.f); imp = np - c.Pn; c.Pn = np; c.maxPn = std::max(c.maxPn, imp);
      totalN += c.Pn; pushN(M, c, imp); }
    for (int i = 0; i < M.np; i++) { CP& c = M.p[i]; float lim = M.mu * c.Pn;   // трение — по двум касательным, с конусом
      vec3 dv, wA, wB; relV(M, dv, wA, wB);
      float i0 = -c.tM[0] * (dot(dv, M.t[0]) + dot(wB, c.rtB[0]) - dot(wA, c.rtA[0])), i1 = -c.tM[1] * (dot(dv, M.t[1]) + dot(wB, c.rtB[1]) - dot(wA, c.rtA[1]));
      float p0 = c.Pt[0] + i0, p1 = c.Pt[1] + i1; float pl = std::sqrt(p0 * p0 + p1 * p1);
      if (pl > lim && pl > 0) { p0 *= lim / pl; p1 *= lim / pl; }
      pushT(M, c, p0 - c.Pt[0], p1 - c.Pt[1]); c.Pt[0] = p0; c.Pt[1] = p1; }
    if (M.roll > 0) {   // сопротивление качению и верчению (мяч на траве останавливается)
      vec3 dw = (B ? B->w : vec3()) - A.w; vec3 imp = -(M.rollM * dw); vec3 np = M.Proll + imp; float lim = M.roll * totalN, l = length(np);
      if (l > lim && l > 0) np = np * (lim / l); imp = np - M.Proll; M.Proll = np;
      A.w -= A.invI * imp; if (B) B->w += B->invI * imp; }
  };
  // ---- суставы: последовательные импульсы с мягкими ограничениями (как контакты, Box2D v3).
  // pass 0 — тёплый старт (накопленные импульсы), 1 — решение с исправлением положения, 2 — расслабление (без выталкивания)
  auto solveJoint = [&](JRow& J, int pass) {
    SB* A = J.A.k >= 0 ? &R.sb[J.A.k] : nullptr; SB* B = J.B.k >= 0 ? &R.sb[J.B.k] : nullptr;
    vec3 dvA = J.A.v, dwA = J.A.w, dvB = J.B.v, dwB = J.B.w;
    vec3& vA = A ? A->v : dvA; vec3& wA = A ? A->w : dwA; vec3& vB = B ? B->v : dvB; vec3& wB = B ? B->w : dwB;
    vec3 sxA = A ? A->x : J.A.x, sxB = B ? B->x : J.B.x; quat qA = A ? A->q : J.A.q, qB = B ? B->q : J.B.q;
    float imA = A ? A->invM : 0, imB = B ? B->invM : 0; m3 IA = A ? A->invI : m3zero(), IB = B ? B->invI : m3zero();
    vec3 rA = rotQ(qA) * (J.la - (A ? A->com : vec3())), rB = rotQ(qB) * (J.lb - (B ? B->com : vec3()));
    vec3 d = (sxB + rB) - (sxA + rA);
    float brJ, msJ, isJ; soft(J.hz, J.zeta, h, brJ, msJ, isJ); const bool bias = pass == 1;
    auto row = [&](JointAxis& X, float C, float Cdot, float K, auto&& apply) {
      if (K <= 1e-12f) return; float m = 1 / K;
      if (pass == 0) { float P = X.P + X.Plo - X.Phi + X.Ps + X.Pm; if (P != 0) apply(P); return; }
      if (X.motor) { float im = -m * (Cdot - X.motorV), mx = X.motorMax * h, np = clampf(X.Pm + im, -mx, mx); im = np - X.Pm; X.Pm = np; apply(im); Cdot += im * K; }
      if (X.spring) { float br, ms, is; soft(X.springHz, std::max(X.springZeta, .001f), h, br, ms, is); float im = -m * ms * (Cdot + br * (C - X.rest)) - is * X.Ps; X.Ps += im; apply(im); Cdot += im * K; }
      if (X.mode == 1) { float b0 = 0, ms = 1, is = 0; if (bias) { b0 = brJ * C; ms = msJ; is = isJ; }
        float im = -m * ms * (Cdot + b0) - is * X.P; X.P += im; apply(im); }
      else if (X.mode == 2) {
        { float c = C - X.lo, b0 = 0, ms = 1, is = 0; if (c > 0) b0 = c * invH; else if (bias) { b0 = brJ * c; ms = msJ; is = isJ; }
          float im = -m * ms * (Cdot + b0) - is * X.Plo, np = std::max(X.Plo + im, 0.f); im = np - X.Plo; X.Plo = np; apply(im); Cdot += im * K; }
        { float c = X.hi - C, b0 = 0, ms = 1, is = 0; if (c > 0) b0 = c * invH; else if (bias) { b0 = brJ * c; ms = msJ; is = isJ; }
          float im = -m * ms * (-Cdot + b0) - is * X.Phi, np = std::max(X.Phi + im, 0.f); im = np - X.Phi; X.Phi = np; apply(-im); } }
    };
    static const vec3 E[3] = {vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1)};
    const quat qAw = qA * J.qa;
    if (J.dist) {   // пружина / верёвка / стержень между двумя точками
      float L = length(d); vec3 n = L > 1e-6f ? d / L : rotate(qAw, E[1]);
      vec3 ra = cross(rA, n), rb = cross(rB, n); float K = imA + imB + dot(ra, IA * ra) + dot(rb, IB * rb);
      auto apply = [&](float im) { vA -= n * (im * imA); wA -= IA * ra * im; vB += n * (im * imB); wB += IB * rb * im; };
      auto cdot = [&]() { return dot(vB + cross(wB, rB) - vA - cross(wA, rA), n); };
      if (K > 1e-12f) { float m = 1 / K;
        if (pass == 0) { float P = J.Pd + J.Pdl - J.Pdh; if (P != 0) apply(P); }
        else { float C = L - J.dLen;
          if (J.dRigid) { float b0 = 0, ms = 1, is = 0; if (bias) { b0 = brJ * C; ms = msJ; is = isJ; } float im = -m * ms * (cdot() + b0) - is * J.Pd; J.Pd += im; apply(im); }
          else {
            if (J.dSpring) { float br, ms, is; soft(J.dHz, std::max(J.dZeta, .001f), h, br, ms, is); float im = -m * ms * (cdot() + br * C) - is * J.Pd; J.Pd += im; apply(im); }
            if (J.dMin > 0) { float c = L - J.dMin, b0 = 0, ms = 1, is = 0; if (c > 0) b0 = c * invH; else if (bias) { b0 = brJ * c; ms = msJ; is = isJ; }
              float im = -m * ms * (cdot() + b0) - is * J.Pdl, np = std::max(J.Pdl + im, 0.f); im = np - J.Pdl; J.Pdl = np; apply(im); }
            if (J.dMax > 0) { float c = J.dMax - L, b0 = 0, ms = 1, is = 0; if (c > 0) b0 = c * invH; else if (bias) { b0 = brJ * c; ms = msJ; is = isJ; }
              float im = -m * ms * (-cdot() + b0) - is * J.Pdh, np = std::max(J.Pdh + im, 0.f); im = np - J.Pdh; J.Pdh = np; apply(-im); } } } }
    } else if (!J.linAllFree) {   // три линейные оси в системе сустава на теле A
      vec3 arm = rA + d;
      for (int i = 0; i < 3; i++) { JointAxis& X = J.lin[i]; if (X.mode == 0 && !X.spring && !X.motor) continue;
        vec3 ax = rotate(qAw, E[i]); vec3 ra = cross(arm, ax), rb = cross(rB, ax);
        float K = imA + imB + dot(ra, IA * ra) + dot(rb, IB * rb);
        float C = dot(d, ax), Cdot = dot(vB + cross(wB, rB) - vA - cross(wA, arm), ax);
        row(X, C, Cdot, K, [&](float im) { vA -= ax * (im * imA); wA -= IA * ra * im; vB += ax * (im * imB); wB += IB * rb * im; }); } }
    if (!J.angAllFree) {   // три угловые оси: поворот B относительно A (свободная ось — «кручение», остальные — «качание»)
      quat qr = conj(qAw) * (qB * J.qb); if (qr.w < 0) qr = quat(-qr.x, -qr.y, -qr.z, -qr.w);
      float ang[3];
      if (J.angAllLocked) { ang[0] = 2 * qr.x; ang[1] = 2 * qr.y; ang[2] = 2 * qr.z; }
      else { int t = J.twist; float tc = t == 0 ? qr.x : t == 1 ? qr.y : qr.z, tl = std::sqrt(tc * tc + qr.w * qr.w);
        quat tw = tl > 1e-9f ? quat(t == 0 ? tc / tl : 0, t == 1 ? tc / tl : 0, t == 2 ? tc / tl : 0, qr.w / tl) : quat();
        quat sw = qr * conj(tw); if (sw.w < 0) sw = quat(-sw.x, -sw.y, -sw.z, -sw.w);
        ang[0] = 2 * std::atan2(sw.x, sw.w); ang[1] = 2 * std::atan2(sw.y, sw.w); ang[2] = 2 * std::atan2(sw.z, sw.w); ang[t] = 2 * std::atan2(tc, qr.w); }
      for (int i = 0; i < 3; i++) { JointAxis& X = J.ang[i]; if (X.mode == 0 && !X.spring && !X.motor) continue;
        vec3 ax = rotate(qAw, E[i]); vec3 ia = IA * ax, ib = IB * ax; float K = dot(ax, ia) + dot(ax, ib);
        row(X, ang[i], dot(wB - wA, ax), K, [&](float im) { wA -= ia * im; wB += ib * im; }); } }
  };
  auto solveIsland = [&](size_t ii) {
    if (islSleep[ii]) return;
    auto& bs = R.islandBody[ii]; auto& ms = R.islandMan[ii]; auto& js = R.islandJoint[ii];
    for (int k : bs) { SB& s = R.sb[k]; s.dp = {}; s.q0 = s.q; s.dq = m3diag({1, 1, 1}); }
    for (int sub = 0; sub < SUB; sub++) {
      for (int k : bs) { SB& s = R.sb[k];   // скорости: тяжесть (с зонами), постоянные силы, затухание (сопротивление среды)
        s.v = s.v * (1 / (1 + h * s.ldamp)) + (s.g + s.F * s.invM) * h; s.w = s.w * (1 / (1 + h * s.adamp)) + s.invI * s.T * h;
        float lv = length(s.v); if (lv > s.maxV) s.v = s.v * (s.maxV / lv); float lw = length(s.w); if (lw > s.maxW) s.w = s.w * (s.maxW / lw);
        if (s.locked) { s.v = s.v * s.lockL; s.w = s.w * s.lockA; } }
      for (int mi : ms) {   // тёплый старт — в каждом подшаге: накопленные импульсы держат вес стопки с первой итерации
        Man& M = R.man[mi]; for (int i = 0; i < M.np; i++) { CP& c = M.p[i]; pushN(M, c, c.Pn); pushT(M, c, c.Pt[0], c.Pt[1]); }
        if (M.roll > 0) { SB& A = R.sb[M.a]; A.w -= A.invI * M.Proll; if (M.b >= 0) { SB& B = R.sb[M.b]; B.w += B.invI * M.Proll; } } }
      for (int ji : js) solveJoint(R.jr[ji], 0);
      for (int it = 0; it < ITER; it++) { for (int ji : js) solveJoint(R.jr[ji], 1); for (int mi : ms) solveMan(R.man[mi], true); }
      for (int k : bs) { SB& s = R.sb[k]; if (s.locked) { s.v = s.v * s.lockL; s.w = s.w * s.lockA; } { float vl = length(s.v); if (vl > maxLin) s.v = s.v * (maxLin / vl); } s.x += s.v * h; s.dp += s.v * h; s.q = integrateQ(s.q, s.w, h); s.dq = rotQ(s.q * conj(s.q0)); }
      for (int it = 0; it < RELAX; it++) { for (int ji : js) solveJoint(R.jr[ji], 2); for (int mi : ms) solveMan(R.man[mi], false); }   // «расслабление»: без смещения — тела не отпрыгивают от проникновения
      for (int k : bs) { SB& s = R.sb[k]; if (s.locked) { s.v = s.v * s.lockL; s.w = s.w * s.lockA; } }
    }
    for (int mi : ms) { Man& M = R.man[mi]; if (M.e <= 0) continue;   // упругость: по скорости сближения до удара
      for (int i = 0; i < M.np; i++) { CP& c = M.p[i]; if (c.rel > -restThresh || c.maxPn <= 0) continue;
        vec3 dv, wA, wB; relV(M, dv, wA, wB); float vn = dot(dv, M.n) + dot(wB, c.rnB) - dot(wA, c.rnA);
        float imp = -c.nM * (vn + M.e * c.rel); float np = std::max(c.Pn + imp, 0.f); imp = np - c.Pn; c.Pn = np; pushN(M, c, imp); } }
  };
  jobs::each((size_t)NI, 1, solveIsland);
  lastRegions = NI; lastLanes = std::min(jobs::threads(), std::max(NI, 1));
  // суставы: импульсы — на следующий шаг, нагрузка, разрушение
  std::vector<Node*> broken;
  for (auto& J : R.jr) { JointRT& rt = *J.rt; float fl2 = 0, ft2 = 0;
    for (int i = 0; i < 3; i++) { rt.lin[i] = J.lin[i]; rt.ang[i] = J.ang[i];
      float pl = J.lin[i].P + J.lin[i].Plo - J.lin[i].Phi + J.lin[i].Ps + J.lin[i].Pm, pa = J.ang[i].P + J.ang[i].Plo - J.ang[i].Phi + J.ang[i].Ps + J.ang[i].Pm; fl2 += pl * pl; ft2 += pa * pa; }
    if (J.dist) { rt.Pd = J.Pd; rt.Pdl = J.Pdl; rt.Pdh = J.Pdh; float pd = J.Pd + J.Pdl - J.Pdh; fl2 += pd * pd; }
    rt.force = std::sqrt(fl2) * invH; rt.torque = std::sqrt(ft2) * invH;
    if ((J.breakF > 0 && rt.force > J.breakF) || (J.breakT > 0 && rt.torque > J.breakT)) { rt.broken = true; broken.push_back(J.n); } }
  for (Node* j : broken) { JointRT& rt = joints[j->id]; rt.broken = false; rt.valid = false; j->set("enabled", Var::Bool(false));
    if (emit) { emit(j, "broken", nullptr); ++stepNo; } }
  // 5) кэш импульсов для следующего шага
  R.cache.clear();
  for (auto& M : R.man) { Cached C; C.np = M.np; C.Proll = M.Proll; for (int i = 0; i < M.np; i++) { C.lA[i] = M.p[i].lA; C.Pn[i] = M.p[i].Pn; C.Pt[i][0] = M.p[i].Pt[0]; C.Pt[i][1] = M.p[i].Pt[1]; }
    R.cache[M.key] = C; }
  // 6) запись в узлы, сон, касания и сигналы (по порядку тел, как раньше)
  std::vector<std::vector<uint64_t>> touch(NS);
  for (auto& M : R.man) { bool t = false; for (int i = 0; i < M.np; i++) if (M.p[i].Pn > 0 || M.p[i].adj < .005f) { t = true; break; } if (!t) continue;
    const Body& BB = M.b >= 0 ? bodies[R.sb[M.b].bi] : bodies[M.ob]; if (!BB.n) continue;
    addId(touch[M.a], BB.n->id); if (M.b >= 0) addId(touch[M.b], R.sb[M.a].n->id); }
  for (int k = 0; k < NS; k++) { SB& s = R.sb[k]; Node* n = s.n; State& S = st(n);
    if (islSleep[s.island]) { if (length(s.v) > 0 || length(s.w) > 0) { n->set("linear_velocity", Var::Vec3({})); n->set("angular_velocity", Var::Vec3({})); } continue; }
    bool slow = s.canSleep && length(s.v) < SLEEP_V && length(s.w) < SLEEP_W; S.sleep = slow ? S.sleep + 1 : 0;
    m3 Rm = rotQ(s.q); vec3 origin = s.x - Rm * s.com;
    mat4 G; for (int c = 0; c < 3; c++) { vec3 col = Rm.c[c] * s.scale[c]; G.m[c * 4] = col.x; G.m[c * 4 + 1] = col.y; G.m[c * 4 + 2] = col.z; }
    G.m[12] = origin.x; G.m[13] = origin.y; G.m[14] = origin.z;
    Body& b = bodies[s.bi]; mat4 Gold = n->global(); vec3 sc0; mat4 R0 = unscaled(Gold, sc0); m3 R0t = m3T(rotOf(R0)); vec3 p0 = R0.pos();
    n->setGlobal(G); n->set("linear_velocity", Var::Vec3(s.v)); n->set("angular_velocity", Var::Vec3(s.w));
    // формы — тем же движением (до sync, чтобы области и лучи этого шага видели новое положение)
    b.box = AABB(); b.dirty = true;
    for (auto& sh : b.shapes) { m3 rel = m3mul(R0t, rotOf(sh.R)); vec3 o = R0t * (sh.R.pos() - p0); m3 nr = m3mul(Rm, rel); vec3 np = origin + Rm * o;
      for (int c = 0; c < 3; c++) { sh.R.m[c * 4] = nr.c[c].x; sh.R.m[c * 4 + 1] = nr.c[c].y; sh.R.m[c * 4 + 2] = nr.c[c].z; }
      sh.R.m[12] = np.x; sh.R.m[13] = np.y; sh.R.m[14] = np.z; shapeBox(sh); b.box.add(sh.box.lo); b.box.add(sh.box.hi); }
    noteMoved(s.bi);
    if (emit) { bool sent = false;
      for (uint64_t id : touch[k]) if (!hasId(S.touching, id)) eachById(id, [&](Node* o) { emit(n, "body_entered", o); sent = true; });
      for (uint64_t id : S.touching) if (!hasId(touch[k], id)) eachById(id, [&](Node* o) { emit(n, "body_exited", o); sent = true; });
      if (sent) ++stepNo; }
    S.touching = touch[k]; }
}

void World::step(float dt) {
  std::vector<int> cand; std::vector<uint64_t> touch; std::vector<std::pair<uint64_t, Node*>> now;
  ++stepNo;
  stepRigid(dt);
  // области: пересечения считаются заранее (в нескольких потоках, если областей много), сигналы — по порядку
  auto overlapsOf = [&](size_t ai, std::vector<int>& cand, std::vector<std::pair<uint64_t, Node*>>& now, Lane* L) {
    Body& a = bodies[ai];
    now.clear(); if (L) candidatesMT(a.box, (int)ai, -1, *L, cand); else candidates(a.box, (int)ai, cand);
    for (int oi : cand) { Body& o = bodies[oi]; bool hit = false; if (!(a.mask & o.layer)) continue;
      for (auto& as : a.shapes) { for (auto& os : o.shapes) { vec3 nn; float dd; if (as.type != 4 && deepest(as, os, nn, dd)) { hit = true; break; } if (os.type != 4 && deepest(os, as, nn, dd)) { hit = true; break; } } if (hit) break; }
      if (hit) now.push_back({o.n->id, o.n}); }
    // по возрастанию id; при повторе id остаётся последнее тело (как было с std::map)
    std::stable_sort(now.begin(), now.end(), [](const std::pair<uint64_t, Node*>& x, const std::pair<uint64_t, Node*>& y) { return x.first < y.first; });
    size_t w = 0; for (size_t i = 0; i < now.size(); i++) { if (w && now[w - 1].first == now[i].first) now[w - 1] = now[i]; else now[w++] = now[i]; } now.resize(w);
  };
  std::vector<int> areas; for (size_t ai = 0; ai < bodies.size(); ai++) if (bodies[ai].kind == 3 && bodies[ai].n->b("monitoring")) areas.push_back((int)ai);
  auto& pre = areaMT; std::vector<uint8_t> have(bodies.size(), 0);
  if (areas.size() >= 32 && jobs::threads() > 1) {
    if (!s_noGrid && !staticMoved && (int)dyn.size() >= GRID_MIN && !grid.built) buildGrid();
    if (pre.size() < bodies.size()) pre.resize(bodies.size());
    int nl = std::min(jobs::threads(), (int)areas.size()); if ((int)lanesMT.size() < nl) lanesMT.resize(nl);
    std::atomic<size_t> next{0};
    jobs::lanes(nl, [&](size_t lane) { Lane& L = lanesMT[lane];
      L.loose.clear();
      for (size_t t; (t = next.fetch_add(1)) < areas.size();) overlapsOf(areas[t], L.cand, pre[areas[t]], &L); });
    for (int ai : areas) have[ai] = 1;
  }
  for (size_t ai = 0; ai < bodies.size(); ai++) {
    Body& a = bodies[ai];
    if (a.kind != 3 || !a.n->b("monitoring")) continue;
    if (have[ai]) now.swap(pre[ai]); else overlapsOf(ai, cand, now, nullptr);
    auto inNow = [&](uint64_t id) { return std::binary_search(now.begin(), now.end(), std::pair<uint64_t, Node*>(id, nullptr), [](const std::pair<uint64_t, Node*>& x, const std::pair<uint64_t, Node*>& y) { return x.first < y.first; }); };
    State& S = st(a.n);
    if (emit) { for (auto& e : now) if (!hasId(S.overlaps, e.first)) emit(a.n, "body_entered", e.second);
      for (uint64_t id : S.overlaps) if (!inNow(id)) { Node* gone = nullptr; eachById(id, [&](Node* o) { gone = o; }); if (gone) emit(a.n, "body_exited", gone); } }
    S.overlaps.clear(); for (auto& e : now) S.overlaps.push_back(e.first);
  }
}
std::vector<Node*> World::overlapping(Node* area) const {
  std::vector<Node*> r; auto it = state.find(area->id); if (it == state.end()) return r;
  for (uint64_t id : it->second.overlaps) eachById(id, [&](Node* o) { r.push_back(o); });
  return r;
}

// ---------------- лучи ----------------
static float rayBoxL(vec3 o, vec3 d, vec3 h, vec3& nl) {
  float t0 = -1e30f, t1 = 1e30f; int ax = 0; float sg = 1;
  for (int i = 0; i < 3; i++) { if (std::fabs(d[i]) < 1e-12f) { if (std::fabs(o[i]) > h[i]) return -1; continue; }
    float a = (-h[i] - o[i]) / d[i], b = (h[i] - o[i]) / d[i]; float s = -1; if (a > b) { std::swap(a, b); s = 1; }
    if (a > t0) { t0 = a; ax = i; sg = s; } t1 = std::min(t1, b); if (t0 > t1) return -1; }
  if (t1 < 0) return -1;
  nl = vec3(0, 0, 0); comp(nl, ax) = sg; return t0 >= 0 ? t0 : 0;
}
static float rayCapsule(vec3 ro, vec3 rd, vec3 pa, vec3 pb, float ra) {
  vec3 ba = pb - pa, oa = ro - pa; float baba = dot(ba, ba);
  if (baba < 1e-10f) { float b = dot(oa, rd), c = dot(oa, oa) - ra * ra, h = b * b - c; if (h < 0) return -1; float t = -b - std::sqrt(h); return t >= 0 ? t : (c < 0 ? 0 : -1); }
  float bard = dot(ba, rd), baoa = dot(ba, oa), rdoa = dot(rd, oa), oaoa = dot(oa, oa);
  float a = baba - bard * bard, b = baba * rdoa - baoa * bard, c = baba * oaoa - baoa * baoa - ra * ra * baba, h = b * b - a * c;
  if (h >= 0 && a > 1e-10f) { float t = (-b - std::sqrt(h)) / a; float y = baoa + t * bard; if (y > 0 && y < baba && t >= 0) return t;
    vec3 oc = y <= 0 ? oa : ro - pb; b = dot(rd, oc); c = dot(oc, oc) - ra * ra; h = b * b - c; if (h > 0) { float t2 = -b - std::sqrt(h); if (t2 >= 0) return t2; } }
  return -1;
}
bool World::raycast(vec3 from, vec3 to, Hit& h, const std::vector<uint64_t>& exclude, uint32_t mask) const {
  vec3 rd = to - from; float L = length(rd); if (L < 1e-8f) return false; rd = rd / L; float best = L; bool any = false;
  // кандидаты — тела, чья коробка задевает коробку отрезка (с запасом на округление): остальные луч задеть не может.
  // Перебор по возрастанию индекса — как раньше, поэтому и при равных расстояниях попадание то же.
  AABB q; q.add(from); q.add(to); float mq = slack(q); std::vector<int> cand;
  gather(*this, [&](const BoxTree::N& nd) { return ovm(nd.b, q, nd.m + mq); }, [&](const Body& b) { return ovm(q, b.box, mq + slack(b.box)); }, -1, cand);
  for (int bi : cand) { const Body& b = bodies[bi]; if (!(b.layer & mask)) continue;
    if (std::find(exclude.begin(), exclude.end(), b.n->id) != exclude.end()) continue;
    for (auto& s : b.shapes) {
      float t = -1; vec3 nrm;
      if (s.type == 0) { vec3 nl; t = rayBoxL(toLocal(s.R, from), {dot(rd, s.R.col(0)), dot(rd, s.R.col(1)), dot(rd, s.R.col(2))}, s.half, nl); nrm = toWorldDir(s.R, nl); }
      else if (s.type == 4) { if (!s.tm) continue; float tt; uint32_t ti;   // луч по BVH: ближние узлы первыми, дальние отсекаются
        if (s.tm->tree.ray(from, rd, best, tt, &ti)) { const vec3* tr = &s.tm->v[ti * 3]; t = tt; nrm = normalize(cross(tr[1] - tr[0], tr[2] - tr[0])); if (dot(nrm, rd) > 0) nrm = -nrm; } }
      else { vec3 a, bb; float r; core(s, a, bb, r); t = rayCapsule(from, rd, a, bb, r); if (t >= 0) { vec3 p = from + rd * t; nrm = normalize(p - closestSeg(a, bb, p)); } }
      if (t >= 0 && t < best) { best = t; any = true; h.t = t; h.pos = from + rd * t; h.normal = nrm; h.collider = b.n; }
    }
  }
  return any;
}

// ---------------- запросы: взрыв, пересечения фигур, «толстый» луч ----------------
int World::explode(vec3 c, float radius, float impulse, float upBias, uint32_t mask, bool characters) {
  if (radius <= 0) return 0; int hit = 0; AABB q; q.add(c - vec3(radius)); q.add(c + vec3(radius)); std::vector<int> cand; candidates(q, -1, cand);
  for (int bi : cand) { Body& b = bodies[bi]; if (!b.n || b.n->freed || !(b.layer & mask)) continue;
    vec3 cl{clampf(c.x, b.box.lo.x, b.box.hi.x), clampf(c.y, b.box.lo.y, b.box.hi.y), clampf(c.z, b.box.lo.z, b.box.hi.z)};
    float dist = length(cl - c); if (dist > radius) continue;
    vec3 ctr = (b.box.lo + b.box.hi) * .5f; vec3 dir = ctr - c; float dl = length(dir); dir = dl > 1e-5f ? dir / dl : vec3(0, 1, 0);
    dir = normalize(dir + vec3(0, std::max(upBias, 0.f), 0)); float k = 1 - dist / radius; k = k * k * (3 - 2 * k);   // мягкий спад к краю
    if (b.kind == 2 && !b.n->b("freeze")) { applyImpulse(b.n, dir * (impulse * k), cl - b.n->global().pos()); hit++; }
    else if (b.kind == 1 && characters) { float m = std::max(b.n->f("mass"), .1f); b.n->set("velocity", Var::Vec3(b.n->v3("velocity") + dir * (impulse * k / m))); hit++; } }
  return hit;
}
std::vector<Node*> World::overlapSphere(vec3 c, float r, uint32_t mask) const {
  std::vector<Node*> out; Shape s; s.type = 1; s.r = std::max(r, 1e-4f); s.R = translate(c); shapeBox(s);
  std::vector<int> cand; const_cast<World*>(this)->candidates(s.box, -1, cand);
  for (int bi : cand) { const Body& b = bodies[bi]; if (!b.n || !(b.layer & mask)) continue;
    for (auto& os : b.shapes) { vec3 n; float d; if (deepest(s, os, n, d)) { out.push_back(b.n); break; } } }
  return out;
}
std::vector<Node*> World::overlapBox(const mat4& xf, vec3 half, uint32_t mask) const {
  std::vector<Node*> out; Shape s; s.type = 0; vec3 sc; s.R = unscaled(xf, sc); s.half = half * sc; shapeBox(s);
  std::vector<int> cand; const_cast<World*>(this)->candidates(s.box, -1, cand);
  for (int bi : cand) { const Body& b = bodies[bi]; if (!b.n || !(b.layer & mask)) continue;
    for (auto& os : b.shapes) { vec3 n; float d; if (deepest(s, os, n, d)) { out.push_back(b.n); break; } } }
  return out;
}
bool World::sphereCast(vec3 from, vec3 to, float r, Hit& h, const std::vector<uint64_t>& exclude, uint32_t mask) const {
  r = std::max(r, 1e-4f); vec3 dvec = to - from; float L = length(dvec); vec3 dir = L > 1e-6f ? dvec / L : vec3(0, -1, 0);
  AABB q; q.add(from - vec3(r)); q.add(from + vec3(r)); q.add(to - vec3(r)); q.add(to + vec3(r));
  std::vector<int> cand; const_cast<World*>(this)->candidates(q, -1, cand);
  auto touch = [&](vec3 p, vec3& n, Node*& who) { Shape s; s.type = 1; s.r = r; s.R = translate(p); shapeBox(s); float best = 0; bool any = false;
    for (int bi : cand) { const Body& b = bodies[bi]; if (!b.n || !(b.layer & mask)) continue; if (std::find(exclude.begin(), exclude.end(), b.n->id) != exclude.end()) continue;
      for (auto& os : b.shapes) { vec3 nn; float dd; if (deepest(s, os, nn, dd) && dd > best) { best = dd; n = nn; who = b.n; any = true; } } }
    return any; };
  vec3 n; Node* who = nullptr; float step = std::max(r * .4f, .005f); int ns = std::max(1, (int)std::ceil(L / step));
  if (touch(from, n, who)) { h.t = 0; h.pos = from - n * r; h.normal = n; h.collider = who; return true; }
  float prev = 0;
  for (int i = 1; i <= ns; i++) { float t = L * i / ns;
    if (touch(from + dir * t, n, who)) { float lo = prev, hi = t;   // уточнение границы делением пополам
      for (int k = 0; k < 12; k++) { float m = (lo + hi) * .5f; vec3 nn; Node* w2 = nullptr; if (touch(from + dir * m, nn, w2)) { hi = m; n = nn; who = w2; } else lo = m; }
      h.t = hi; h.pos = from + dir * hi - n * r; h.normal = n; h.collider = who; return true; }
    prev = t; }
  return false;
}

// ---------------- частицы жидкости и газа ----------------
// тела рядом с жидкостью собираются раз за шаг; скорости читаются один раз; импульсы частиц копятся и прикладываются в конце
struct FluidSolids : fluid::Solids {
  World& w; explicit FluidSolids(World& ww) : w(ww) {}
  struct BV { vec3 v, av, o, J, L; int kind = 0; bool mov = false, hit = false; };
  std::vector<int> cand; std::vector<BV> bv;
  void begin(const AABB& q) override {
    cand.clear(); w.candidates(q, -1, cand); bv.assign(cand.size(), BV());
    for (size_t i = 0; i < cand.size(); i++) { const Body& b = w.bodies[cand[i]]; BV& x = bv[i]; x.kind = b.kind; if (!b.n) continue; x.o = b.n->global().pos();
      if (b.kind == 2) { x.v = b.n->v3("linear_velocity"); x.av = b.n->v3("angular_velocity"); x.mov = !b.n->b("freeze"); }
      else if (b.kind == 1) { x.v = b.n->v3("velocity"); x.mov = true; }
      else { x.v = b.cv; x.av = b.cw; } }
  }
  bool push(vec3 p, float r, vec3& n, float& depth, int& body) override {
    Shape s; s.type = 1; s.r = r; s.R = translate(p); shapeBox(s); float best = 0; bool any = false;
    for (size_t i = 0; i < cand.size(); i++) { const Body& b = w.bodies[cand[i]]; if (!b.n || !TriMesh::ov(s.box, b.box)) continue;
      for (auto& os : b.shapes) { vec3 nn; float dd; if (deepest(s, os, nn, dd) && dd > best) { best = dd; n = nn; body = (int)i; any = true; } } }
    depth = best; return any;
  }
  vec3 velocity(int i, vec3 p) override { const BV& x = bv[i]; return x.v + cross(x.av, p - x.o); }
  bool movable(int i) override { return bv[i].mov; }
  void impulse(int i, vec3 J, vec3 at) override { BV& x = bv[i]; x.J = x.J + J; x.L = x.L + cross(at - x.o, J); x.hit = true; }
  void end() override {
    for (size_t i = 0; i < cand.size(); i++) { BV& x = bv[i]; if (!x.hit) continue; Node* n = w.bodies[cand[i]].n; if (!n) continue;
      if (x.kind == 2) w.applyImpulse(n, x.J, {}, x.L);
      else if (x.kind == 1) {   // персонаж: вода тормозит и держит на плаву, но не вдавливает в пол
        float m = std::max(n->f("mass"), 1.f); vec3 dv = x.J / m; dv.y = std::max(dv.y, 0.f); n->set("velocity", Var::Vec3(n->v3("velocity") + dv * .5f)); } }
  }
};
void World::stepFluids(Node* root, float dt) { FluidSolids fs(*this); fluid::step(root, dt, &fs); }

// ---------------- каркас формы для редактора ----------------
void shapeLines(const Node* s, std::vector<vec3>& L) {
  mat4 G = s->global(); int t = s->i("shape");
  auto seg = [&](vec3 a, vec3 b) { L.push_back(xformPoint(G, a)); L.push_back(xformPoint(G, b)); };
  auto circle = [&](vec3 c, vec3 u, vec3 v, float r, int n, float a0 = 0, float a1 = TAU) {
    for (int i = 0; i < n; i++) { float x0 = a0 + (a1 - a0) * i / n, x1 = a0 + (a1 - a0) * (i + 1) / n; seg(c + (u * std::cos(x0) + v * std::sin(x0)) * r, c + (u * std::cos(x1) + v * std::sin(x1)) * r); } };
  vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
  if (t == 0) { vec3 h = s->v3("size") * .5f;
    for (int i = 0; i < 4; i++) { float a = i & 1 ? h.x : -h.x, b = i & 2 ? h.z : -h.z; seg({a, -h.y, b}, {a, h.y, b}); float c = i & 1 ? h.y : -h.y, d = i & 2 ? h.z : -h.z; seg({-h.x, c, d}, {h.x, c, d});
      float e = i & 1 ? h.x : -h.x, f = i & 2 ? h.y : -h.y; seg({e, f, -h.z}, {e, f, h.z}); } }
  else if (t == 1) { float r = s->f("radius"); circle({0, 0, 0}, X, Z, r, 32); circle({0, 0, 0}, X, Y, r, 32); circle({0, 0, 0}, Y, Z, r, 32); }
  else if (t == 2 || t == 3) { float r = s->f("radius"), h = std::max(s->f("height"), r * 2), hh = h * .5f - (t == 2 ? r : 0);
    circle({0, hh, 0}, X, Z, r, 32); circle({0, -hh, 0}, X, Z, r, 32);
    seg({r, -hh, 0}, {r, hh, 0}); seg({-r, -hh, 0}, {-r, hh, 0}); seg({0, -hh, r}, {0, hh, r}); seg({0, -hh, -r}, {0, hh, -r});
    if (t == 2) { circle({0, hh, 0}, X, Y, r, 12, 0, PI); circle({0, hh, 0}, Z, Y, r, 12, 0, PI); circle({0, -hh, 0}, X, Y, r, 12, PI, TAU); circle({0, -hh, 0}, Z, Y, r, 12, PI, TAU); } }
}
}
