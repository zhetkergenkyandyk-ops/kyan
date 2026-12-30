#include "collide.h"
#include <algorithm>

namespace phys {
namespace {
const float SHRINK = .04f;   // скругление острых форм: ядро меньше на столько — касание остаётся неглубоким, и нормаль GJK точна
inline float coreShrink(float minHalf) { return std::min(SHRINK, minHalf * .2f); }

// ---------------- опорные функции ----------------
struct Convex {
  int t = 0; vec3 c, x[3], h; float r = 0, rad = 0; const vec3* v = nullptr; int nv = 0; const Hull* hull = nullptr; vec3 tri[3];
  Convex() {}
  Convex(const Shape& s, vec3 org) : t(s.type), c(s.R.pos() - org) {
    for (int i = 0; i < 3; i++) x[i] = s.R.col(i);
    if (t == 0) { r = coreShrink(std::min(s.half.x, std::min(s.half.y, s.half.z))); h = s.half - vec3(r); }
    else if (t == 1) r = s.r;
    else if (t == 2) { r = s.r; h.y = std::max(0.f, s.h * .5f - r); }
    else if (t == 3) { r = coreShrink(std::min(s.r, s.h * .5f)); rad = s.r - r; h.y = s.h * .5f - r; }
    else { hull = s.hull.get(); r = hull->cr; v = hull->core.data(); nv = (int)hull->core.size(); }
  }
  Convex(const vec3* p, vec3 org) : t(6), v(tri), nv(3) { for (int i = 0; i < 3; i++) tri[i] = p[i] - org; c = (tri[0] + tri[1] + tri[2]) / 3; }
  vec3 local(vec3 d) const { return {dot(d, x[0]), dot(d, x[1]), dot(d, x[2])}; }
  vec3 world(vec3 l) const { return c + x[0] * l.x + x[1] * l.y + x[2] * l.z; }
  static int best(const vec3* p, int n, vec3 d) { int k = 0; float m = dot(p[0], d); for (int i = 1; i < n; i++) { float q = dot(p[i], d); if (q > m) { m = q; k = i; } } return k; }
  vec3 sup(vec3 d) const {   // самая дальняя точка ядра в направлении d
    switch (t) {
      case 0: { vec3 l = local(d); return world({std::copysign(h.x, l.x), std::copysign(h.y, l.y), std::copysign(h.z, l.z)}); }
      case 1: return c;
      case 2: return c + x[1] * std::copysign(h.y, dot(d, x[1]));
      case 3: { vec3 l = local(d); float k = hypot2(l.x, l.z); k = k > 1e-12f ? rad / k : 0; return world({l.x * k, std::copysign(h.y, l.y), l.z * k}); }
      case 5: return world(v[best(v, nv, local(d))]);
      default: return tri[best(tri, 3, d)]; }
  }
  // сколько форма (со скруглением, но с острыми рёбрами) простирается вдоль n
  float extent(vec3 n) const {
    if (t == 0) { vec3 l = local(n); return dot(c, n) + std::fabs(l.x) * (h.x + r) + std::fabs(l.y) * (h.y + r) + std::fabs(l.z) * (h.z + r); }
    if (t == 3) { vec3 l = local(n); return dot(c, n) + std::fabs(l.y) * (h.y + r) + hypot2(l.x, l.z) * (rad + r); }
    if (t == 5) { vec3 l = local(n); return dot(c, n) + dot(hull->v[best(hull->v.data(), (int)hull->v.size(), l)], l); }
    return dot(sup(n), n) + r;
  }
  // опорная грань в направлении d (вершины по кругу) и её нормаль; 2 точки — отрезок, 0 — точка
  int face(vec3 d, vec3* o, vec3& n) const {
    vec3 l = local(d); n = d;
    if (t == 0) { vec3 H = h + vec3(r); vec3 a{std::fabs(l.x), std::fabs(l.y), std::fabs(l.z)}; int k = a.x > a.y ? (a.x > a.z ? 0 : 2) : (a.y > a.z ? 1 : 2), u = (k + 1) % 3, w = (k + 2) % 3;
      n = l[k] > 0 ? x[k] : -x[k]; vec3 m = c + n * H[k], U = x[u] * H[u], W = x[w] * H[w]; o[0] = m + U + W; o[1] = m - U + W; o[2] = m - U - W; o[3] = m + U - W; return 4; }
    if (t == 2) { o[0] = c - x[1] * h.y + d * r; o[1] = c + x[1] * h.y + d * r; return h.y > 1e-4f ? 2 : 0; }
    if (t == 3) { float R = rad + r, H = h.y + r, k = hypot2(l.x, l.z);
      if (std::fabs(l.y) < .7f) { vec3 s = (x[0] * l.x + x[2] * l.z) * (R / k); o[0] = c + s - x[1] * H; o[1] = c + s + x[1] * H; return 2; }
      n = l.y > 0 ? x[1] : -x[1]; float a0 = k > 1e-6f ? std::atan2(l.z, l.x) : 0;   // вершина — точно под наклоном: край диска касается без зазора
      for (int i = 0; i < 12; i++) { float a = a0 + i * TAU / 12; o[i] = c + n * H + x[0] * (std::cos(a) * R) + x[2] * (std::sin(a) * R); } return 12; }
    if (t == 5) { const Hull::Face* b = &hull->f[0]; float m = -2; for (auto& f : hull->f) { float q = dot(f.n, l); if (q > m) { m = q; b = &f; } }
      n = world(b->n) - c; int k = std::min(b->count, 16); for (int i = 0; i < k; i++) o[i] = world(hull->v[hull->idx[b->first + i]]); return k; }
    if (t == 6) { n = normalize(cross(tri[1] - tri[0], tri[2] - tri[0])); if (dot(n, d) < 0) n = -n; for (int i = 0; i < 3; i++) o[i] = tri[i]; return 3; }
    return 0;
  }
};

// ---------------- GJK: расстояние между ядрами ----------------
// ближайшая к началу координат точка треугольника; w — веса вершин (Эриксон)
vec3 nearTri(vec3 a, vec3 b, vec3 c, float* w) {
  vec3 ab = b - a, ac = c - a; float d1 = -dot(ab, a), d2 = -dot(ac, a), d3 = -dot(ab, b), d4 = -dot(ac, b), d5 = -dot(ab, c), d6 = -dot(ac, c);
  float vc = d1 * d4 - d3 * d2, vb = d5 * d2 - d1 * d6, va = d3 * d6 - d5 * d4; w[0] = w[1] = w[2] = 0;
  if (d1 <= 0 && d2 <= 0) w[0] = 1; else if (d3 >= 0 && d4 <= d3) w[1] = 1; else if (d6 >= 0 && d5 <= d6) w[2] = 1;
  else if (vc <= 0 && d1 >= 0 && d3 <= 0) { w[1] = d1 / (d1 - d3); w[0] = 1 - w[1]; }
  else if (vb <= 0 && d2 >= 0 && d6 <= 0) { w[2] = d2 / (d2 - d6); w[0] = 1 - w[2]; }
  else if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { w[2] = (d4 - d3) / ((d4 - d3) + (d5 - d6)); w[1] = 1 - w[2]; }
  else { float k = 1 / (va + vb + vc); w[1] = vb * k; w[2] = vc * k; w[0] = 1 - w[1] - w[2]; }
  return a * w[0] + b * w[1] + c * w[2];
}
struct Simplex { vec3 y[4], a[4]; float w[4]; int n = 0; };   // y = a − b
bool nearest(Simplex& s, vec3& v) {   // ближайшая к началу точка симплекса, лишние вершины убираются; false — начало внутри тетраэдра
  float w[4] = {1, 0, 0, 0}; const vec3* y = s.y;
  if (s.n == 1) v = y[0];
  else if (s.n == 2) { vec3 d = y[1] - y[0]; float L = dot(d, d); w[1] = L > 0 ? clampf(-dot(y[0], d) / L, 0, 1) : 0; w[0] = 1 - w[1]; v = y[0] + d * w[1]; }
  else if (s.n == 3) v = nearTri(y[0], y[1], y[2], w);
  else { static const int F[4][4] = {{0, 1, 2, 3}, {0, 1, 3, 2}, {0, 2, 3, 1}, {1, 2, 3, 0}}; float best = 1e30f;
    for (auto& f : F) { vec3 a = y[f[0]], n = cross(y[f[1]] - a, y[f[2]] - a); if (dot(a, n) * dot(y[f[3]] - a, n) < 0) continue;   // начало по ту же сторону, что и четвёртая вершина
      float q[3]; vec3 p = nearTri(a, y[f[1]], y[f[2]], q); float L = dot(p, p);
      if (L < best) { best = L; v = p; w[f[3]] = 0; for (int k = 0; k < 3; k++) w[f[k]] = q[k]; } }
    if (best == 1e30f) return false; }
  int m = 0; for (int i = 0; i < s.n; i++) if (w[i] > 0) { s.y[m] = s.y[i]; s.a[m] = s.a[i]; s.w[m++] = w[i]; }
  s.n = m; return true;
}
enum { FAR_, NEAR_, OVER_ };
// n — от A к B, d — расстояние между ядрами, pa — ближайшая точка ядра A. Дальше maxD — FAR_
int gjk(const Convex& A, const Convex& B, vec3 v, float maxD, vec3& n, float& d, vec3& pa) {
  Simplex S; if (dot(v, v) < 1e-12f) v = A.c - B.c; if (dot(v, v) < 1e-12f) v = {0, 1, 0};
  float vv = 1e30f;
  for (int it = 0; it < 40; it++) {
    vec3 a = A.sup(-v), y = a - B.sup(v); float vy = dot(v, y);
    if (vy > 0 && vy * vy > maxD * maxD * dot(v, v)) { d = vy / length(v); return FAR_; }   // разделяющая плоскость дальше порога
    if (S.n && vv - vy <= 1e-6f * vv) break;
    bool dup = false; for (int i = 0; i < S.n; i++) if (S.y[i].x == y.x && S.y[i].y == y.y && S.y[i].z == y.z) dup = true; if (dup) break;
    S.y[S.n] = y; S.a[S.n++] = a; vec3 nv; if (!nearest(S, nv)) return OVER_;
    float q = dot(nv, nv); if (q < 1e-9f) return OVER_; if (q >= vv) break; v = nv; vv = q;
  }
  d = std::sqrt(vv); n = v / -d; pa = {}; for (int i = 0; i < S.n; i++) pa += S.a[i] * S.w[i];
  return d > maxD ? FAR_ : NEAR_;
}

// ---------------- выпуклый многогранник, растущий по точке: и для EPA, и для оболочек моделей ----------------
struct Poly {
  struct F { int v[3]; vec3 n; float d; bool live; };
  std::vector<vec3> v, a; std::vector<F> f; std::vector<std::pair<int, int>> rim;
  void face(int i, int j, int k) { F x{{i, j, k}, cross(v[j] - v[i], v[k] - v[i]), 0, true}; float l = length(x.n); x.n = l > 1e-14f ? x.n / l : vec3(); x.d = l > 1e-14f ? dot(x.n, v[i]) : 1e30f; f.push_back(x); }
  // тетраэдр из набора точек: две дальние, дальняя от прямой, дальняя от плоскости; false — точки в одной плоскости
  bool start(const std::vector<vec3>& p, const std::vector<vec3>* pa = nullptr) {
    v.clear(); a.clear(); f.clear(); if (p.size() < 4) return false; int k[4] = {0, 0, 0, 0}; float m = 0;
    auto far = [&](int i, auto&& g) { m = 0; for (size_t j = 0; j < p.size(); j++) { float q = g(p[j]); if (q > m) { m = q; k[i] = (int)j; } } return m > 1e-10f; };
    if (!far(1, [&](vec3 q) { return dot(q - p[0], q - p[0]); })) return false; vec3 e = normalize(p[k[1]] - p[0]);
    if (!far(2, [&](vec3 q) { vec3 c = cross(q - p[0], e); return dot(c, c); })) return false; vec3 n = normalize(cross(p[k[1]] - p[0], p[k[2]] - p[0]));
    if (!far(3, [&](vec3 q) { float c = dot(q - p[0], n); return c * c; })) return false;
    if (dot(p[k[3]] - p[0], n) > 0) std::swap(k[1], k[2]);
    for (int i : k) { v.push_back(p[i]); a.push_back(pa ? (*pa)[i] : p[i]); }
    face(0, 1, 2); face(0, 2, 3); face(0, 3, 1); face(1, 3, 2); return true;
  }
  bool add(vec3 p, vec3 pa) {   // видимые из p грани заменяются веером от их общего края
    rim.clear(); bool any = false;
    for (auto& x : f) if (x.live && dot(x.n, p) - x.d > 1e-6f) { x.live = false; any = true;
      for (int e = 0; e < 3; e++) { std::pair<int, int> ed{x.v[e], x.v[(e + 1) % 3]}; auto it = std::find(rim.begin(), rim.end(), std::make_pair(ed.second, ed.first)); if (it != rim.end()) rim.erase(it); else rim.push_back(ed); } }
    if (!any) return false; int k = (int)v.size(); v.push_back(p); a.push_back(pa); for (auto& e : rim) face(e.first, e.second, k); return true;
  }
};
// глубина проникновения ядер: ближайшая к началу грань разности Минковского (начало может быть и чуть снаружи)
bool epa(const Convex& A, const Convex& B, vec3& n, float& d, vec3& pa) {
  static thread_local Poly P; static thread_local std::vector<vec3> y, a; y.clear(); a.clear();
  for (int i = 0; i < 14; i++) { vec3 q = i < 6 ? vec3(i / 2 == 0, i / 2 == 1, i / 2 == 2) * (i & 1 ? -1.f : 1.f) : vec3(i & 1 ? 1.f : -1.f, i & 2 ? 1.f : -1.f, i & 4 ? 1.f : -1.f); a.push_back(A.sup(q)); y.push_back(a.back() - B.sup(-q)); }
  if (!P.start(y, &a)) return false;
  for (size_t i = 0; i < y.size(); i++) P.add(y[i], a[i]);
  const Poly::F* b = nullptr;
  for (int it = 0; it < 48; it++) { b = nullptr; for (auto& x : P.f) if (x.live && x.d < 1e29f && (!b || x.d < b->d)) b = &x; if (!b) return false;
    vec3 q = A.sup(b->n), z = q - B.sup(-b->n); if (dot(z, b->n) - b->d < 1e-4f + 1e-4f * std::fabs(b->d) || !P.add(z, q)) break; }
  b = nullptr; for (auto& x : P.f) if (x.live && x.d < 1e29f && (!b || x.d < b->d)) b = &x; if (!b) return false;
  float w[3]; vec3 o = b->n * b->d; nearTri(P.v[b->v[0]] - o, P.v[b->v[1]] - o, P.v[b->v[2]] - o, w);
  n = b->n; d = -b->d; pa = P.a[b->v[0]] * w[0] + P.a[b->v[1]] * w[1] + P.a[b->v[2]] * w[2]; return true;
}
// нормаль от A к B, расстояние s между поверхностями и точка на поверхности A; false — дальше margin
bool closest(const Convex& A, const Convex& B, float margin, vec3 hint, vec3& n, float& s, vec3& pa) {
  float R = A.r + B.r, d = 0;
  if (A.t == 1 && B.t <= 2) {   // шар с шаром, капсулой, коробкой — ближайшая точка сразу
    vec3 e = A.c - B.c, q = B.c, l; float rb = B.r;
    if (B.t == 2) q += B.x[1] * clampf(dot(e, B.x[1]), -B.h.y, B.h.y);
    else if (B.t == 0) { rb = 0; l = B.local(e); vec3 H = B.h + vec3(B.r), c{clampf(l.x, -H.x, H.x), clampf(l.y, -H.y, H.y), clampf(l.z, -H.z, H.z)}; q = B.world(c);
      if (c.x == l.x && c.y == l.y && c.z == l.z) { int k = 0; float m = 1e30f; for (int i = 0; i < 3; i++) if (H[i] - std::fabs(l[i]) < m) { m = H[i] - std::fabs(l[i]); k = i; }   // центр внутри — к ближней грани
        n = l[k] > 0 ? -B.x[k] : B.x[k]; s = -m - A.r; pa = A.c + n * A.r; return true; } }
    vec3 v = q - A.c; d = length(v); n = d > 1e-6f ? v / d : vec3(0, -1, 0); s = d - A.r - rb; pa = A.c + n * A.r; return s <= margin; }
  int g = gjk(A, B, -hint, margin + R * 1.75f, n, d, pa); if (g == FAR_) { s = d - R * 1.75f; return false; }   // 1,75: острый угол выступает за скругление
  if (g == OVER_) {
    if (B.t == 6) { n = normalize(cross(B.tri[1] - B.tri[0], B.tri[2] - B.tri[0])); if (dot(A.c - B.c, n) > 0) n = -n; pa = A.sup(n); }   // треугольник тонкий: выталкиваем вдоль его нормали
    else if (!epa(A, B, n, d, pa)) { n = cross(A.x[1], B.x[1]); if (dot(n, n) < 1e-8f) n = B.c - A.c; n = normalize(n); pa = A.sup(n); }   // оси капсул пересеклись
  }
  s = -A.extent(n) - B.extent(-n); if (!A.r && !B.r) s = std::max(s, d); pa += n * A.r; return s <= margin;
}

// ---------------- точки касания: отсечение опорных граней ----------------
void manifold(const Convex& A, const Convex& B, vec3 n, float s, vec3 pa, float margin, vec3 org, std::vector<Contact>& out) {
  vec3 fa[16], fb[16], na, nb; int ka = A.face(n, fa, na), kb = B.face(-n, fb, nb); float ca = ka > 2 ? dot(na, n) : -1, cb = kb > 2 ? -dot(nb, n) : -1;
  auto point = [&] { out.push_back({pa + n * (s * .5f) + org, n, s}); };
  if (ka < 2 || kb < 2) return point();
  bool lines = ka == 2 && kb == 2; if (lines ? std::fabs(dot(normalize(fa[1] - fa[0]), normalize(fb[1] - fb[0]))) < .98f : std::max(ca, cb) < .985f) return point();   // ребро к ребру
  bool refA = lines || ca >= cb - .001f; const vec3* rf = refA ? fa : fb; int kr = refA ? ka : kb; vec3 rn = lines ? n : refA ? na : nb;
  vec3 p[32], q[32]; int k = refA ? kb : ka; std::copy(refA ? fb : fa, (refA ? fb : fa) + k, p);
  vec3 mid; for (int i = 0; i < kr; i++) mid += rf[i] / (float)kr;
  for (int e = 0; e < kr && k; e++) {   // боковые плоскости опорной грани (у отрезка — его торцы)
    vec3 pn = lines ? rf[e] - rf[1 - e] : cross(rf[(e + 1) % kr] - rf[e], rn); float o = dot(pn, rf[e]); if (dot(pn, mid) > o) { pn = -pn; o = -o; }
    int m = 0; for (int i = 0; i < k; i++) { vec3 u = p[i], w = p[(i + 1) % k]; float du = dot(u, pn) - o, dw = dot(w, pn) - o; if (du <= 0) q[m++] = u;
      if ((du < 0) != (dw < 0) && (k > 2 || i == 0) && m < 31) q[m++] = lerp(u, w, du / (du - dw)); if (m > 30) break; }
    k = m; std::copy(q, q + k, p); }
  size_t was = out.size(); vec3 on = refA ? rn : -rn;
  for (int i = 0; i < k; i++) { float g = lines ? dot(p[i] - closestSeg(rf[0], rf[1], p[i]), rn) : dot(p[i] - rf[0], rn); if (g <= margin) out.push_back({p[i] - rn * (g * .5f) + org, on, g}); }
  if (out.size() == was) point();
}
// форма A в осях сетки B: дерево треугольников одно на все копии модели, как бы они ни стояли
struct InMesh { Shape a; mat4 R; InMesh(const Shape& A, const Shape& B) : a(A), R(B.R) { a.R = rigidInv(R) * A.R; fitBox(a); } };
}   // namespace

vec3 closestSeg(vec3 a, vec3 b, vec3 p) { vec3 d = b - a; float L = dot(d, d); return L < 1e-12f ? a : a + d * clampf(dot(p - a, d) / L, 0, 1); }

static void collideMesh(const Shape& A, const Shape& B, float margin, std::vector<Contact>& out) {
  vec3 org = A.R.pos(), n, pa; float s; Convex a(A, org);
  // сетка: сначала касания гранью; касание ребра, лежащего на уже найденной грани, — ложное (стык треугольников на ровном полу)
  struct E { const vec3* t; vec3 n, pa; float s; }; static thread_local std::vector<E> edges; static thread_local std::vector<const vec3*> flat; edges.clear(); flat.clear();
  B.tm->tree.query(grow(A.box, margin), [&](uint32_t i) { const vec3* t = &B.tm->v[i * 3]; vec3 N = cross(t[1] - t[0], t[2] - t[0]); float l = length(N); if (l < 1e-12f) return;
    Convex b(t, org); if (!closest(a, b, margin, {}, n, s, pa)) return;
    if (std::fabs(dot(n, N)) < .999f * l) edges.push_back({t, n, pa, s}); else { flat.push_back(t); manifold(a, b, n, s, pa, margin, org, out); } });
  for (auto& e : edges) { vec3 p = e.pa + e.n * e.s; float w[3]; bool inner = false;
    for (const vec3* t : flat) { vec3 q = p + org; if (length(nearTri(t[0] - q, t[1] - q, t[2] - q, w)) < 1e-3f) { inner = true; break; } }
    if (!inner) manifold(a, Convex(e.t, org), e.n, e.s, e.pa, margin, org, out); }
}
float collide(const Shape& A0, const Shape& B, float margin, std::vector<Contact>& out, vec3 hint) {
  if (A0.type == 4 || (B.type == 4 && !B.tm)) return 0;
  if (B.type == 4) { InMesh M(A0, B); size_t k = out.size(); collideMesh(M.a, B, margin, out); for (; k < out.size(); k++) { out[k].p = xformPoint(M.R, out[k].p); out[k].n = xformDir(M.R, out[k].n); } return 0; }
  vec3 org = A0.R.pos(), n, pa; float s; Convex a(A0, org), b(B, org); if (!closest(a, b, margin, hint, n, s, pa)) return s; manifold(a, b, n, s, pa, margin, org, out); return 0;
}
bool deepest(const Shape& A, const Shape& B, vec3& n, float& depth) {
  if (A.type == 4 || !boxHit(A.box, B.box)) return false;
  vec3 m, pa; float s; depth = 0; auto take = [&](const Convex& a, const Convex& b) { if (closest(a, b, 0, {}, m, s, pa) && -s > depth) { depth = -s; n = -m; } };
  if (B.type != 4) { vec3 o = A.R.pos(); take(Convex(A, o), Convex(B, o)); return depth > 0; }
  if (!B.tm) return false; InMesh M(A, B); vec3 o = M.a.R.pos(); Convex a(M.a, o); B.tm->tree.query(M.a.box, [&](uint32_t i) { take(a, Convex(&B.tm->v[i * 3], o)); }); n = xformDir(M.R, n);
  return depth > 0;
}
// сближение: пока не коснулись, сдвигаемся до опорной плоскости ближайшей точки — выпуклая форма лежит целиком за ней.
// Уже касается, но не приближается — не помеха (можно скользить вдоль стены и отходить от неё)
static bool advance(Convex a, vec3 d, const Convex& b, float& t, vec3& n, vec3& p, bool inside = false) {   // inside — начало внутри формы тоже касание
  float x = 0, g = 0; vec3 m, pa, c0 = a.c, v; const float len = length(d), eps = 1e-5f + 1e-6f * len;
  for (int it = 0; it < 48; it++) { a.c = c0 + d * x; int r = gjk(a, b, v, 1e30f, m, g, pa); g -= a.r + b.r; pa += m * a.r;
    if (r == OVER_ && (it || !closest(a, b, 1, {}, m, g, pa))) return false;
    if (inside && !it && g < 0) break;
    float k = dot(d, m); if (k <= 1e-4f * len) return false;
    if (g < eps) break; if ((x += std::max(g - eps * .5f, eps * .5f) / k) > 1) return false; v = -m; }
  t = x; n = -m; p = pa; return true;
}
bool castShape(const Shape& A, vec3 d, const Shape& B, float& t, vec3& n, vec3& p) {
  if (A.type == 4) return false; auto swept = [&](const AABB& b, vec3 e) { AABB q = b; q.add(b.lo + e); q.add(b.hi + e); return q; }; if (!boxHit(swept(A.box, d), B.box)) return false;
  float x; vec3 m, pp; bool hit = false; t = 2; auto take = [&](const Convex& a, vec3 e, const Convex& b, vec3 o) { if (advance(a, e, b, x, m, pp) && x < t) { t = x; n = m; p = pp + o; hit = true; } };
  if (B.type != 4) { vec3 o = A.R.pos(); take(Convex(A, o), d, Convex(B, o), o); return hit; }
  if (!B.tm) return false; InMesh M(A, B); vec3 o = M.a.R.pos(), e = m3T(rotOf(M.R)) * d; Convex a(M.a, o);
  B.tm->tree.query(swept(M.a.box, e), [&](uint32_t i) { take(a, e, Convex(&B.tm->v[i * 3], o), o); }); n = xformDir(M.R, n); p = xformPoint(M.R, p);
  return hit;
}
bool castRay(vec3 o, vec3 d, const Shape& B, float& t, vec3& n) {
  if (B.type == 4) { uint32_t i; mat4 I = rigidInv(B.R); vec3 e = xformDir(I, d); if (!B.tm || !B.tm->tree.ray(xformPoint(I, o), e, 1, t, &i)) return false;
    const vec3* p = &B.tm->v[i * 3]; n = normalize(cross(p[1] - p[0], p[2] - p[0])); if (dot(n, e) > 0) n = -n; n = xformDir(B.R, n); return true; }
  if (B.type == 0) {   // коробка — самая частая форма: точный ответ по трём парам плоскостей
    vec3 e = o - B.R.pos(); float t0 = -1e30f, t1 = 1e30f;
    for (int i = 0; i < 3; i++) { vec3 x = B.R.col(i); float a = dot(e, x), k = dot(d, x), h = B.half[i]; if (std::fabs(k) < 1e-12f) { if (std::fabs(a) > h) return false; continue; }
      float s = k > 0 ? -1.f : 1.f, u = (s * h - a) / k, w = (-s * h - a) / k; if (u > t0) { t0 = u; n = x * s; } t1 = std::min(t1, w); if (t0 > t1) return false; }
    if (t1 < 0 || t0 > 1) return false; t = std::max(t0, 0.f); return true; }
  Convex a; a.t = 1; a.r = 1e-4f; vec3 p; return advance(a, d, Convex(B, o), t, n, p, true);
}

void fitBox(Shape& s) {
  if (s.type == 4) { if (!s.tm) return; vec3 c = xformPoint(s.R, (s.tm->box.lo + s.tm->box.hi) * .5f), h = (s.tm->box.hi - s.tm->box.lo) * .5f, e;
    for (int i = 0; i < 3; i++) e[i] = std::fabs(s.R.m[i]) * h.x + std::fabs(s.R.m[4 + i]) * h.y + std::fabs(s.R.m[8 + i]) * h.z; s.box.lo = c - e; s.box.hi = c + e; return; }
  Convex c(s, {}); for (int i = 0; i < 3; i++) { vec3 a; a[i] = 1; s.box.hi[i] = c.extent(a); s.box.lo[i] = -c.extent(-a); }
}
void unitInertia(const Shape& s, float& vol, vec3& com, m3& I) {
  float r = s.r, h = s.h; com = {}; vec3 d;
  if (s.type == 5) { vol = s.hull->vol; com = s.hull->com; I = s.hull->I; return; }
  if (s.type == 0) { vec3 q = s.half * s.half; vol = 8 * s.half.x * s.half.y * s.half.z; d = vec3(q.y + q.z, q.x + q.z, q.x + q.y) / 3; }
  else if (s.type == 3) { vol = PI * r * r * h; float x = (3 * r * r + h * h) / 12; d = {x, r * r * .5f, x}; }
  else { float L = s.type == 1 ? 0 : std::max(h - 2 * r, 0.f), vc = PI * r * r * L, vs = 4.f / 3 * PI * r * r * r; vol = vc + vs; float mc = vc / vol, ms = vs / vol;   // шар и капсула
    float x = mc * (L * L / 12 + r * r * .25f) + ms * (.4f * r * r + L * L * .25f + .375f * L * r); d = {x, mc * r * r * .5f + ms * .4f * r * r, x}; }
  I = m3diag(d);
}

bool Hull::build(std::vector<vec3> pts, int maxVerts) {
  if (pts.size() > 256) {   // у подробной модели берутся крайние точки по направлениям, равномерно разложенным по сфере
    std::vector<int> k; for (int i = 0; i < 256; i++) { float y = 1 - (i + .5f) / 128, q = std::sqrt(1 - y * y), a = i * 2.399963f; k.push_back(Convex::best(pts.data(), (int)pts.size(), {q * std::cos(a), y, q * std::sin(a)})); }
    std::sort(k.begin(), k.end()); k.erase(std::unique(k.begin(), k.end()), k.end()); std::vector<vec3> p; for (int i : k) p.push_back(pts[i]); pts.swap(p); }
  Poly P; if (!P.start(pts)) return false; AABB bb; for (auto& p : pts) bb.add(p); float eps = length(bb.hi - bb.lo) * .003f;
  while ((int)P.v.size() < maxVerts) { int b = -1; float m = eps; for (auto& x : P.f) if (x.live) for (size_t i = 0; i < pts.size(); i++) { float q = dot(x.n, pts[i]) - x.d; if (q > m && q < 1e29f) { m = q; b = (int)i; } } if (b < 0 || !P.add(pts[b], {})) break; }
  // объём, центр и инерция — суммой тетраэдров; грани — треугольники одной плоскости вместе, вершины по кругу
  m3 C = m3diag({}); vol = 0; com = {}; vec3 o = (bb.lo + bb.hi) * .5f; std::vector<int> map(P.v.size(), -1); std::vector<uint8_t> used(P.f.size(), 0);
  for (auto& x : P.f) if (x.live) { vec3 a = P.v[x.v[0]] - o, b = P.v[x.v[1]] - o, c = P.v[x.v[2]] - o, s = a + b + c; float det = dot(a, cross(b, c)); vol += det / 6; com += s * (det / 24); C = C + (m3outer(s, s) + m3outer(a, a) + m3outer(b, b) + m3outer(c, c)) * (det / 120); }
  if (vol < 1e-12f) return false; com = com / vol; C = C * (1 / vol) + m3outer(com, com) * -1.f; float tr = C.c[0].x + C.c[1].y + C.c[2].z; I = m3diag(vec3(tr)) + C * -1.f; com += o;
  for (size_t i = 0; i < P.f.size(); i++) if (P.f[i].live && !used[i] && P.f[i].d < 1e29f) { vec3 n = P.f[i].n; std::vector<int> g;
    for (size_t j = i; j < P.f.size(); j++) if (P.f[j].live && !used[j] && (P.f[j].d > 1e29f || (dot(P.f[j].n, n) > .9995f && std::fabs(P.f[j].d - P.f[i].d) < eps))) { used[j] = 1; if (P.f[j].d < 1e29f) for (int k : P.f[j].v) if (std::find(g.begin(), g.end(), k) == g.end()) g.push_back(k); }
    vec3 m; for (int k : g) m += P.v[k] / (float)g.size(); vec3 u = normalize(P.v[g[0]] - m), w = cross(n, u);
    std::sort(g.begin(), g.end(), [&](int a, int b) { vec3 x = P.v[a] - m, y = P.v[b] - m; return std::atan2(dot(x, w), dot(x, u)) < std::atan2(dot(y, w), dot(y, u)); });
    f.push_back({n, (int)idx.size(), (int)g.size()}); for (int k : g) { if (map[k] < 0) { map[k] = (int)v.size(); v.push_back(P.v[k]); } idx.push_back(map[k]); } }
  // ядро: каждая вершина сдвигается внутрь на cr от всех своих граней (наименьшие квадраты)
  float in = 1e30f; for (auto& x : f) in = std::min(in, dot(x.n, v[idx[x.first]] - com)); cr = coreShrink(std::max(in, 0.f)); core = v;
  for (size_t i = 0; i < v.size(); i++) { m3 A = m3diag(vec3(1e-4f)); vec3 b; for (auto& x : f) for (int k = 0; k < x.count; k++) if (idx[x.first + k] == (int)i) { A = A + m3outer(x.n, x.n); b += x.n; } core[i] = v[i] + m3inv(A) * b * -cr; }
  return true;
}
}
