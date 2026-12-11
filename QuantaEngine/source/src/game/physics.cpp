#include "physics.h"
#include "../scene/world.h"
#include "../core/util.h"
#include <algorithm>
#include <cstring>

namespace phys {
// ---------------- треугольники с BVH ----------------
struct TriMesh {
  std::vector<vec3> v;                 // по 3 вершины на треугольник (мир)
  struct BN { AABB b; int l = -1, r = -1, first = 0, count = 0; };
  std::vector<BN> nodes; std::vector<int> idx; AABB box;
  int ntri() const { return (int)v.size() / 3; }
  void build() {
    int n = ntri(); idx.resize(n); for (int i = 0; i < n; i++) idx[i] = i;
    nodes.clear(); nodes.reserve(n * 2 / 3 + 2); box = AABB(); for (auto& p : v) box.add(p);
    if (n) split(0, n);
  }
  int split(int first, int count) {
    BN nd; nd.first = first; nd.count = count; AABB cb;
    for (int i = first; i < first + count; i++) { int t = idx[i]; for (int k = 0; k < 3; k++) nd.b.add(v[t * 3 + k]); cb.add((v[t * 3] + v[t * 3 + 1] + v[t * 3 + 2]) / 3.f); }
    int me = (int)nodes.size(); nodes.push_back(nd);
    if (count <= 4) return me;
    vec3 ext = cb.hi - cb.lo; int ax = ext.x > ext.y ? (ext.x > ext.z ? 0 : 2) : (ext.y > ext.z ? 1 : 2);
    int mid = first + count / 2;
    std::nth_element(idx.begin() + first, idx.begin() + mid, idx.begin() + first + count, [&](int a, int b) {
      return v[a * 3][ax] + v[a * 3 + 1][ax] + v[a * 3 + 2][ax] < v[b * 3][ax] + v[b * 3 + 1][ax] + v[b * 3 + 2][ax]; });
    int l = split(first, mid - first), r = split(mid, first + count - mid);
    nodes[me].l = l; nodes[me].r = r; nodes[me].count = 0; return me;
  }
  static bool ov(const AABB& a, const AABB& b) { return a.lo.x <= b.hi.x && a.hi.x >= b.lo.x && a.lo.y <= b.hi.y && a.hi.y >= b.lo.y && a.lo.z <= b.hi.z && a.hi.z >= b.lo.z; }
  template <class F> void query(const AABB& q, F&& f) const {
    if (nodes.empty()) return;
    int st[64]; int sp = 0; st[sp++] = 0;
    while (sp) { const BN& n = nodes[st[--sp]]; if (!ov(n.b, q)) continue;
      if (n.l < 0) { for (int i = n.first; i < n.first + n.count; i++) f(idx[i]); } else if (sp < 62) { st[sp++] = n.l; st[sp++] = n.r; } }
  }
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
  auto visit = [&](Node* n) {
    if (n->freed || !n->is("CollisionObject3D")) return;
    int kind = kindOf(n); stampOf(n, kind, scratch);
    Body* src = nullptr;
    if (k < prev.size() && prev[k].n == n) src = &prev[k];
    else { structChanged = true; auto it = where.find(n); if (it != where.end() && it->second < (int)prev.size() && prev[it->second].n == n) src = &prev[it->second]; }
    k++;
    if (src && !src->dirty && src->kind == kind && src->stamp == scratch) { bodies.push_back(std::move(*src)); src->n = nullptr; return; }
    int wasKind = src ? src->kind : -2; bool wasEmpty = !src || src->shapes.empty();
    bodies.emplace_back(); Body& b = bodies.back(); if (src) { b = std::move(*src); src->n = nullptr; }
    buildBody(b, n, kind); b.stamp = scratch;
    if (wasKind == 0 || kind == 0 || wasKind != kind || wasEmpty != b.shapes.empty()) treeDirty = true;
  };
  if (root) walkTree(root, visit);
  if (k != prev.size()) structChanged = true;
  prev.clear();   // остались тела узлов, которых больше нет
  if (structChanged) reindex();
  if (structChanged || treeDirty) buildTree();
  staticMoved = false;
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
  bodies.clear(); prev.clear(); state.clear(); index.clear(); where.clear(); dupIds = false;
  statics.nodes.clear(); statics.idx.clear(); dyn.clear(); staticMoved = false; stateSeen = 0;
}
void World::forgetFreed() {
  for (size_t i = 0; i < bodies.size(); i++) { Body& b = bodies[i]; if (!b.n || !b.n->freed) continue;
    auto w = where.find(b.n); if (w != where.end() && w->second == (int)i) where.erase(w);
    auto x = index.find(b.n->id); if (x != index.end() && x->second == (int)i) index.erase(x);
    b.n = nullptr; b.kind = -1; b.shapes.clear(); b.box = AABB(); b.stamp.clear(); }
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
template <class NodeOk, class BodyOk> static void gather(const World& w, NodeOk&& nodeOk, BodyOk&& bodyOk, int skip, std::vector<int>& out) {
  out.clear();
  if (w.staticMoved) {   // статическое тело сдвинуто move_and_slide — до sync дерево статики устарело, перебираем всё
    for (int i = 0; i < (int)w.bodies.size(); i++) { const Body& b = w.bodies[i]; if (i != skip && b.n && b.kind >= 0 && b.kind != 3 && !b.shapes.empty() && bodyOk(b)) out.push_back(i); }
    return; }
  if (!w.statics.nodes.empty()) { int st[128]; int sp = 0; st[sp++] = 0;   // глубина дерева не больше log2(числа тел), стека хватает
    while (sp) { const BoxTree::N& nd = w.statics.nodes[st[--sp]]; if (!nodeOk(nd)) continue;
      if (nd.l < 0) { for (int i = nd.first; i < nd.first + nd.count; i++) { int bi = w.statics.idx[i]; const Body& b = w.bodies[bi]; if (bi != skip && b.n && b.kind == 0 && bodyOk(b)) out.push_back(bi); } }
      else { st[sp++] = nd.l; st[sp++] = nd.r; } } }
  size_t ns = out.size(); if (ns > 1) std::sort(out.begin(), out.end());
  for (int bi : w.dyn) { const Body& b = w.bodies[bi]; if (bi != skip && b.n && b.kind >= 0 && b.kind != 3 && !b.shapes.empty() && bodyOk(b)) out.push_back(bi); }
  if (ns && ns < out.size()) std::inplace_merge(out.begin(), out.begin() + ns, out.end());
}
void World::candidates(const AABB& q, int skip, std::vector<int>& out) const {
  gather(*this, [&](const BoxTree::N& nd) { return TriMesh::ov(nd.b, q); }, [&](const Body& b) { return TriMesh::ov(q, b.box); }, skip, out);
}
static void moveShapes(Body& b, vec3 d) { b.dirty = true; for (auto& s : b.shapes) { s.R.m[12] += d.x; s.R.m[13] += d.y; s.R.m[14] += d.z; s.box.lo += d; s.box.hi += d; } b.box.lo += d; b.box.hi += d; }
static void setGlobalPos(Node* n, vec3 p) { mat4 G = n->global(); G.m[12] = p.x; G.m[13] = p.y; G.m[14] = p.z; n->setGlobal(G); }

// ---------------- персонаж ----------------
bool World::moveAndSlide(Node* n, float dt) {
  Body* me = body(n); State& S = st(n);
  vec3 vel = n->v3("velocity"); bool wasFloor = S.onFloor;
  S.onFloor = S.onWall = S.onCeil = false;
  if (!me || me->shapes.empty()) { setGlobalPos(n, n->global().pos() + vel * dt); return false; }
  int mi = (int)(me - bodies.data()); if (me->kind == 0) staticMoved = true;   // сдвигаем статику: дерево статики до sync устарело
  std::vector<int> cand;
  float cosMax = std::cos(n->f("floor_max_angle")); vec3 pos = n->global().pos(), start = pos;
  float minDim = 1e9f; for (auto& s : me->shapes) minDim = std::min(minDim, s.type == 0 ? std::min(s.half.x, std::min(s.half.y, s.half.z)) : s.r);
  float len = length(vel * dt); int steps = clampi((int)std::ceil(len / std::max(minDim * .45f, .02f)), 1, 24);
  bool collided = false;
  auto resolve = [&](bool snapping) {
    for (int it = 0; it < 6; it++) {
      vec3 bn; float bd = 0; Body* other = nullptr;
      candidates(me->box, mi, cand);   // те же тела и в том же порядке, что и полный перебор с проверкой коробок
      for (auto& ms : me->shapes) for (int oi : cand) { Body& b = bodies[oi];
        for (auto& os : b.shapes) { vec3 nn; float dd; if (deepest(ms, os, nn, dd) && dd > bd) { bd = dd; bn = nn; other = &b; } } }
      if (bd <= 1e-5f) break;
      collided = true; vec3 push = bn * bd;
      if (bn.y >= cosMax) { S.onFloor = true; S.floorN = bn; push = vec3(0, bd / std::max(bn.y, .2f), 0); if (vel.y < 0) vel.y = 0; }
      else { if (bn.y <= -.7f) { S.onCeil = true; } else { S.onWall = true; S.wallN = bn; }
        float vn = dot(vel, bn); if (vn < 0 && !snapping) vel -= bn * vn; }
      if (other && other->kind == 2 && !other->n->b("freeze")) {   // толкаем твёрдое тело
        vec3 lv = other->n->v3("linear_velocity"); float m = std::max(other->n->f("mass"), .05f); vec3 hv = -bn; hv.y = std::min(hv.y, 0.f);
        other->n->set("linear_velocity", Var::Vec3(lv + hv * (std::min(length(vel), 6.f) * .6f / m + .5f))); state[other->n->id].sleep = 0; }
      pos += push; moveShapes(*me, push);
    }
  };
  for (int s = 0; s < steps; s++) { vec3 d = vel * (dt / steps); pos += d; moveShapes(*me, d); resolve(false); }
  // прилипание к полу (спуск по склонам и ступенькам)
  if (wasFloor && !S.onFloor && vel.y <= .01f) {
    float snap = .12f + length(vec3(vel.x, 0, vel.z)) * dt * 1.2f; vec3 sv(0, -snap, 0); vec3 save = pos;
    pos += sv; moveShapes(*me, sv); bool f0 = S.onFloor; resolve(true);
    if (!S.onFloor) { vec3 back = save - pos; pos = save; moveShapes(*me, back); S.onFloor = f0; }
  }
  setGlobalPos(n, pos); n->set("velocity", Var::Vec3(vel)); (void)start;
  return collided;
}

// ---------------- твёрдые тела и области ----------------
void World::step(float dt) {
  std::vector<int> cand; std::vector<uint64_t> touch; std::vector<std::pair<uint64_t, Node*>> now;
  for (size_t bi = 0; bi < bodies.size(); bi++) {
    Body& b = bodies[bi];
    if (b.kind != 2 || b.shapes.empty()) continue;
    Node* n = b.n; if (n->b("freeze")) continue;
    State& S = st(n); vec3 vel = n->v3("linear_velocity");
    if (S.sleep > 60 && length(vel) < .05f) continue;
    vel += gravity * n->f("gravity_scale") * dt; vel = vel * std::max(0.f, 1 - n->f("linear_damp") * dt);
    float minDim = 1e9f; for (auto& s : b.shapes) minDim = std::min(minDim, s.type == 0 ? std::min(s.half.x, std::min(s.half.y, s.half.z)) : s.r);
    int steps = clampi((int)std::ceil(length(vel) * dt / std::max(minDim * .5f, .02f)), 1, 16);
    vec3 pos = n->global().pos(); float invM = 1 / std::max(n->f("mass"), .001f); float bounce = n->f("bounce"), fr = n->f("friction");
    bool ground = false; vec3 groundN(0, 1, 0); touch.clear();
    for (int s = 0; s < steps; s++) {
      vec3 d = vel * (dt / steps); pos += d; moveShapes(b, d);
      for (int it = 0; it < 4; it++) {
        vec3 bn; float bd = 0; Body* other = nullptr;
        candidates(b.box, (int)bi, cand);
        for (auto& ms : b.shapes) for (int oi : cand) { Body& o = bodies[oi];
          for (auto& os : o.shapes) { vec3 nn; float dd; if (deepest(ms, os, nn, dd) && dd > bd) { bd = dd; bn = nn; other = &o; } } }
        if (bd <= 1e-5f) break;
        addId(touch, other->n->id);
        vec3 ov(0, 0, 0); float invB = 0;
        if (other->kind == 2 && !other->n->b("freeze")) { ov = other->n->v3("linear_velocity"); invB = 1 / std::max(other->n->f("mass"), .001f); }
        float share = invM / (invM + invB); vec3 push = bn * (bd * share); pos += push; moveShapes(b, push);
        if (invB > 0) { vec3 opush = -bn * (bd * (1 - share)); moveShapes(*other, opush); setGlobalPos(other->n, other->n->global().pos() + opush); }
        vec3 rv = vel - ov; float vn = dot(rv, bn);
        if (vn < 0) {
          float e = vn < -1.f ? std::max(bounce, invB > 0 ? other->n->f("bounce") : (other->kind == 0 ? other->n->f("bounce") : 0.f)) : 0.f;
          float j = -(1 + e) * vn / (invM + invB); vel += bn * (j * invM);
          if (invB > 0) { other->n->set("linear_velocity", Var::Vec3(ov - bn * (j * invB))); state[other->n->id].sleep = 0; }
          vec3 vt = rv - bn * dot(rv, bn); float vtl = length(vt);
          float mu = other->kind == 0 ? std::sqrt(fr * other->n->f("friction")) : fr;
          if (vtl > 1e-6f) { float dv = std::min(vtl, mu * std::fabs(j) * invM * 1.f); vel -= vt / vtl * dv; }
        }
        if (bn.y > .6f) { ground = true; groundN = bn; }
      }
    }
    // качение сфер и капсул: поворот по скорости
    if (b.shapes[0].type != 0 && ground) {
      float r = b.shapes[0].r; vec3 w = cross(groundN, vel) / std::max(r, .01f); float a = length(w) * dt;
      if (a > 1e-6f) { mat4 G = n->global(); vec3 p = G.pos(); G.m[12] = G.m[13] = G.m[14] = 0; quat q = quat::axisAngle(normalize(w), a); G = fromQuat(q) * G; G.m[12] = p.x; G.m[13] = p.y; G.m[14] = p.z; n->setGlobal(G); }
    }
    S.sleep = (ground && length(vel) < .08f) ? S.sleep + 1 : 0;
    setGlobalPos(n, pos); n->set("linear_velocity", Var::Vec3(vel));
    if (emit) { for (uint64_t id : touch) if (!hasId(S.touching, id)) eachById(id, [&](Node* o) { emit(n, "body_entered", o); });
      for (uint64_t id : S.touching) if (!hasId(touch, id)) eachById(id, [&](Node* o) { emit(n, "body_exited", o); }); }   // раньше body_exited не было вовсе
    S.touching = touch;
  }
  // области
  for (size_t ai = 0; ai < bodies.size(); ai++) {
    Body& a = bodies[ai];
    if (a.kind != 3 || !a.n->b("monitoring")) continue;
    now.clear(); candidates(a.box, (int)ai, cand);
    for (int oi : cand) { Body& o = bodies[oi]; bool hit = false;
      for (auto& as : a.shapes) { for (auto& os : o.shapes) { vec3 nn; float dd; if (as.type != 4 && deepest(as, os, nn, dd)) { hit = true; break; } if (os.type != 4 && deepest(os, as, nn, dd)) { hit = true; break; } } if (hit) break; }
      if (hit) now.push_back({o.n->id, o.n}); }
    // по возрастанию id; при повторе id остаётся последнее тело (как было с std::map)
    std::stable_sort(now.begin(), now.end(), [](const std::pair<uint64_t, Node*>& x, const std::pair<uint64_t, Node*>& y) { return x.first < y.first; });
    size_t w = 0; for (size_t i = 0; i < now.size(); i++) { if (w && now[w - 1].first == now[i].first) now[w - 1] = now[i]; else now[w++] = now[i]; } now.resize(w);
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
bool World::raycast(vec3 from, vec3 to, Hit& h, const std::vector<uint64_t>& exclude) const {
  vec3 rd = to - from; float L = length(rd); if (L < 1e-8f) return false; rd = rd / L; float best = L; bool any = false;
  // кандидаты — тела, чья коробка задевает коробку отрезка (с запасом на округление): остальные луч задеть не может.
  // Перебор по возрастанию индекса — как раньше, поэтому и при равных расстояниях попадание то же.
  AABB q; q.add(from); q.add(to); float mq = slack(q); std::vector<int> cand;
  gather(*this, [&](const BoxTree::N& nd) { return ovm(nd.b, q, nd.m + mq); }, [&](const Body& b) { return ovm(q, b.box, mq + slack(b.box)); }, -1, cand);
  for (int bi : cand) { const Body& b = bodies[bi];
    if (std::find(exclude.begin(), exclude.end(), b.n->id) != exclude.end()) continue;
    for (auto& s : b.shapes) {
      float t = -1; vec3 nrm;
      if (s.type == 0) { vec3 nl; t = rayBoxL(toLocal(s.R, from), {dot(rd, s.R.col(0)), dot(rd, s.R.col(1)), dot(rd, s.R.col(2))}, s.half, nl); nrm = toWorldDir(s.R, nl); }
      else if (s.type == 4) { if (!s.tm) continue; AABB q; q.add(from); q.add(from + rd * best);
        s.tm->query(q, [&](int ti) { const vec3* tr = &s.tm->v[ti * 3]; float tt; if (world::rayTri(from, rd, tr[0], tr[1], tr[2], tt) && tt < best && (t < 0 || tt < t)) { t = tt; nrm = normalize(cross(tr[1] - tr[0], tr[2] - tr[0])); if (dot(nrm, rd) > 0) nrm = -nrm; } }); }
      else { vec3 a, bb; float r; core(s, a, bb, r); t = rayCapsule(from, rd, a, bb, r); if (t >= 0) { vec3 p = from + rd * t; nrm = normalize(p - closestSeg(a, bb, p)); } }
      if (t >= 0 && t < best) { best = t; any = true; h.t = t; h.pos = from + rd * t; h.normal = nrm; h.collider = b.n; }
    }
  }
  return any;
}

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
