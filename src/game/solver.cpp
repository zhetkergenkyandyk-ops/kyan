// Quanta: решатель твёрдых тел. Мягкий шаг с подшагами (как Box2D v3): контакты и суставы — пружины нужной жёсткости,
// «расслабление» убирает лишнюю скорость выталкивания. Контакты раскрашены: в одном цвете каждое тело встречается один раз,
// поэтому цвет считается в нескольких потоках и по четыре контакта сразу (SIMD). Порядок не зависит от числа потоков.
#include "physics.h"
#include "../core/jobs.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace phys {
// ---------------- числа по четыре ----------------
typedef float f4 __attribute__((vector_size(16))); typedef int32_t i4 __attribute__((vector_size(16)));
static inline f4 F4(float x) { return f4{x, x, x, x}; }
static inline f4 pick(i4 m, f4 a, f4 b) { return (f4)((m & (i4)a) | (~m & (i4)b)); }
static inline f4 max4(f4 a, f4 b) { return pick(a > b, a, b); }
static inline f4 sqrt4(f4 a) {
#if defined(__SSE__)
  return __builtin_ia32_sqrtps(a);
#else
  for (int i = 0; i < 4; i++) a[i] = std::sqrt(a[i]); return a;
#endif
}
static inline f4 shrink(f4 lim, f4 len2) { f4 k = lim / sqrt4(len2 + 1e-20f); return pick(k < 1.f, k, F4(1)); }   // множитель, чтобы длина не превышала lim
struct W3 { f4 x, y, z; };
static inline W3 operator+(const W3& a, const W3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline W3 operator-(const W3& a, const W3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline W3 operator*(const W3& a, f4 k) { return {a.x * k, a.y * k, a.z * k}; }
static inline f4 dot(const W3& a, const W3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline W3 cross(const W3& a, const W3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline void put(W3& w, int l, vec3 v) { w.x[l] = v.x; w.y[l] = v.y; w.z[l] = v.z; }
static inline vec3 take(const W3& w, int l) { return {w.x[l], w.y[l], w.z[l]}; }

struct alignas(16) Vel { vec3 v; float im = 0; vec3 w; float p0 = 0; vec3 dp; float p1 = 0; vec3 th; float p2 = 0; };   // скорости; сдвиг и поворот с начала шага
struct Man {                      // контакт пары форм: до 4 точек с общей нормалью (от A к B)
  int a, b; uint32_t shapes; vec3 n; int np = 0; bool touch = false; struct P { vec3 rA, rB, lA, lB; float s, s0, P; } p[4]; vec3 Pt, Pr; float Pw = 0;   // P, Pt, Pw, Pr — импульсы: нормаль, трение, верчение, качение
  vec3 rp, ln; quat rq; float margin = 0, gap = 0;   // где B стояло относительно A, когда искались точки, и нормаль в осях A; gap — зазор, если касания нет (np = 0)
};
struct alignas(16) Wide {         // четыре контакта из разных пар тел
  int a[4], b[4], m[4], np = 0; bool roll = false, bounce = false; W3 n, t[2], kv, cA, cB, wtA[3], wtB[3]; f4 imA, imB, mt[3], Pt[3], mu, e, br, ms, is, rl; W3 rm[3], iA[3], iB[3], Pr;
  struct P { W3 rA, rB, wA, wB; f4 s, m, P, top, rel, arm; } p[4];
};
struct Solver {
  std::vector<Vel> vel{1}; std::vector<int> act{-1}; std::vector<Man> man, old; std::vector<uint64_t> hk; std::vector<int> hv; std::vector<Wide> wide; std::vector<int> range;   // act — тело по месту в vel; место 0 — неподвижное
  std::vector<JointRT*> js; std::vector<int> jrange; std::unordered_set<uint64_t> noCol; std::vector<std::vector<Man>> part; std::vector<jobs::Stage> stages; int nd = 0;
  static uint64_t pk(int a, int b) { return a < b ? (uint64_t)a << 32 | (uint32_t)b : (uint64_t)b << 32 | (uint32_t)a; }
  static size_t h(uint64_t k) { return (size_t)((k * 0x9e3779b97f4a7c15ull) >> 32); }
  void index() { size_t n = 64; while (n < old.size() * 2 + 2) n *= 2; hk.assign(n, ~0ull); hv.resize(n);   // пара тел → первый её контакт прошлого шага
    for (int i = 0; i < (int)old.size(); i++) { uint64_t k = pk(old[i].a, old[i].b); if (i && pk(old[i - 1].a, old[i - 1].b) == k) continue; size_t j = h(k) & (n - 1); while (hk[j] != ~0ull) j = (j + 1) & (n - 1); hk[j] = k; hv[j] = i; } }
  int find(uint64_t k) const { size_t n = hk.size(), j = h(k) & (n - 1); while (hk[j] != ~0ull) { if (hk[j] == k) return hv[j]; j = (j + 1) & (n - 1); } return -1; }
};
World::World() : sv(new Solver) {} World::~World() = default; World::World(World&&) = default; World& World::operator=(World&&) = default;

static m3 rotQ(quat q) { return rotOf(fromQuat(q)); }
static void basis(vec3 n, vec3& a, vec3& b) { a = normalize(cross(n, std::fabs(n.y) < .7f ? vec3(0, 1, 0) : vec3(1, 0, 0))); b = cross(n, a); }
struct Soft { float br, ms, is; Soft(float hz, float zeta, float h) { float om = TAU * hz, a = 2 * zeta + h * om, b = h * om * a; is = 1 / (1 + b); ms = b * is; br = om / a; } };   // мягкое ограничение: скорость исправления, доли массы и импульса

// ---------------- узкая фаза: пары форм двух тел → контакты ----------------
// до 4 точек: самая глубокая, самая дальняя от неё, наибольший треугольник, наибольший четырёхугольник
static int reduce4(Contact* c, int n, vec3 nrm) {
  if (n <= 4) return n; auto best = [&](int k, auto&& f) { int b = k; float m = -1e30f; for (int i = k; i < n; i++) { float q = f(c[i].p); if (q > m) { m = q; b = i; } } std::swap(c[k], c[b]); return m; };
  { int b = 0; for (int i = 1; i < n; i++) if (c[i].s < c[b].s) b = i; std::swap(c[0], c[b]); }
  best(1, [&](vec3 p) { return dot(p - c[0].p, p - c[0].p); }); best(2, [&](vec3 p) { return std::fabs(dot(cross(c[1].p - c[0].p, p - c[0].p), nrm)); });
  float s = dot(cross(c[1].p - c[0].p, c[2].p - c[0].p), nrm) < 0 ? -1.f : 1.f; auto out = [&](vec3 a, vec3 b, vec3 p) { return -s * dot(cross(b - a, p - a), nrm); };
  return best(3, [&](vec3 p) { return std::max(out(c[0].p, c[1].p, p), std::max(out(c[1].p, c[2].p, p), out(c[2].p, c[0].p, p))); }) > 1e-6f ? 4 : 3;
}
static void meet(const Solver& S, const Body& A, int a, const Body& B, int b, float margin, bool warm, std::vector<Man>& out) {
  static thread_local std::vector<Contact> cv; int prev = warm ? S.find(Solver::pk(a, b)) : -1, last = prev; while (last >= 0 && last < (int)S.old.size() && S.old[last].a == a && S.old[last].b == b) last++;
  // положение B относительно A с прошлого поиска почти не изменилось — точки те же, меняется только зазор (куча в покое почти ничего не стоит)
  const m3 R = rotOf(A.R), Rb = rotOf(B.R), Rt = m3T(R); const bool two = B.dynamic(); const vec3 xb = two ? B.x : B.R.pos(), rp = Rt * (xb - A.x); const quat rq = conj(A.q) * (B.q);
  if (prev >= 0 && (S.old[prev].margin >= margin * .5f || !S.old[prev].np)) { const Man& O = S.old[prev]; vec3 d = O.rp - rp; float c = O.rq.x * rq.x + O.rq.y * rq.y + O.rq.z * rq.z + O.rq.w * rq.w, turn = 2 * std::sqrt(std::max(1 - c * c, 0.f));
    if (!O.np) { vec3 e = B.box.hi - B.box.lo; if (O.gap - margin > length(d) + turn * length(e)) { out.push_back(O); return; } }
    else if (dot(d, d) < 2e-6f && turn < .008f) { for (int i = prev; i < last; i++) { out.push_back(S.old[i]); Man& M = out.back(); M.n = R * M.ln; M.touch = false;
        for (int k = 0; k < M.np; k++) { auto& p = M.p[k]; p.rA = R * p.lA; p.rB = Rb * p.lB; p.s = p.s0 + dot(xb + p.rB - A.x - p.rA, M.n); M.touch |= p.s < .005f; } M.Pt -= M.n * dot(M.Pt, M.n); } return; } }
  float gap = 1e9f; const size_t first = out.size();
  for (uint32_t ia = 0; ia < A.shapes.size(); ia++) for (uint32_t ib = 0; ib < B.shapes.size(); ib++) {
    const Shape& sa = A.shapes[ia], &sb = B.shapes[ib]; if (!boxHit(grow(sa.box, margin), sb.box)) { gap = 0; continue; } cv.clear(); uint32_t id = ia << 16 | ib;
    vec3 hint; for (int i = prev; i < last; i++) if (S.old[i].shapes == id) { hint = S.old[i].n; break; } gap = std::min(gap, collide(sa, sb, margin, cv, hint));
    // на сетке тело может касаться пола и стены сразу: точки делятся по нормалям
    for (size_t k = 0, groups = 0; k < cv.size() && groups < 4; groups++) {
      size_t g = k; for (size_t i = k + 1; i < cv.size(); i++) if (cv[i].s < cv[g].s) g = i; std::swap(cv[k], cv[g]); vec3 n = cv[k].n; size_t e = k + 1;
      for (size_t i = e; i < cv.size(); i++) if (dot(cv[i].n, n) > .9f) std::swap(cv[e++], cv[i]);
      if (sb.type == 4) { size_t w = k + 1; for (size_t i = w; i < e; i++) { bool dup = false; for (size_t j = k; j < w; j++) dup |= dot(cv[i].p - cv[j].p, cv[i].p - cv[j].p) < 1e-6f; if (!dup) cv[w++] = cv[i]; } cv.erase(cv.begin() + w, cv.begin() + e); e = w; }
      Man M; M.a = a; M.b = b; M.shapes = id; M.n = n; M.np = reduce4(&cv[k], (int)(e - k), n); M.rp = rp; M.rq = rq; M.ln = Rt * n; M.margin = margin;
      const Man* O = nullptr; for (int i = prev; i < last; i++) if (S.old[i].shapes == id && dot(S.old[i].n, n) > .9f) { O = &S.old[i]; break; }
      for (int i = 0; i < M.np; i++) { auto& p = M.p[i]; const Contact& c = cv[k + i]; p.rA = c.p - A.x; p.rB = c.p - xb; p.lA = Rt * p.rA; p.lB = m3T(Rb) * p.rB; p.s = p.s0 = c.s; p.P = 0; M.touch |= c.s < .005f;
        float bd = 4e-4f; if (O) for (int j = 0; j < O->np; j++) { vec3 d = O->p[j].lA - p.lA; float q = dot(d, d); if (q < bd) { bd = q; p.P = O->p[j].P; } } }   // тёплый старт: та же точка тела
      if (O) { M.Pt = O->Pt - n * dot(O->Pt, n); M.Pw = O->Pw; M.Pr = O->Pr; }
      out.push_back(M); k = e; } }
  if (out.size() == first && gap > margin && gap < 1e8f) { Man M; M.a = a; M.b = b; M.shapes = 0; M.rp = rp; M.rq = rq; M.margin = margin; M.gap = gap; out.push_back(M); }   // не касаются: запомнить зазор
}

// ---------------- контакты ----------------
static void prepare(World& w, Solver& S, Wide& c, const Soft& dyn, const Soft& stat) {
  const Config& C = w.cfg;
  for (int l = 0; l < 4; l++) { if (c.m[l] < 0) continue; const Man& M = S.man[c.m[l]]; const Body& A = w.bodies[M.a], &B = w.bodies[M.b]; bool two = B.dynamic(); int ia = c.a[l], ib = c.b[l];
    m3 IB = two ? B.iI : m3diag({}); float ima = S.vel[ia].im, imb = two ? S.vel[ib].im : 0; const Soft& s = two ? dyn : stat; vec3 t[3]; basis(M.n, t[0], t[1]); t[2] = M.n; put(c.n, l, M.n); put(c.t[0], l, t[0]); put(c.t[1], l, t[1]);
    c.imA[l] = ima; c.imB[l] = imb; c.br[l] = s.br; c.ms[l] = s.ms; c.is[l] = s.is; c.mu[l] = std::sqrt(A.friction * B.friction) * C.frictionScale; c.e[l] = std::max(A.bounce, B.bounce) * C.bounceScale; c.np = std::max(c.np, M.np); c.bounce |= c.e[l] > 0;
    vec3 ca, cb; for (int i = 0; i < M.np; i++) { ca += M.p[i].rA / (float)M.np; cb += M.p[i].rB / (float)M.np; } put(c.cA, l, ca); put(c.cB, l, cb);
    vec3 kv; if (!two) kv = B.cv + cross(B.cw, cb); put(c.kv, l, kv); vec3 dv = S.vel[ib].v - S.vel[ia].v + kv;
    for (int i = 0; i < M.np; i++) { const auto& q = M.p[i]; auto& p = c.p[i]; vec3 na = cross(q.rA, M.n), nb = cross(q.rB, M.n), wa = A.iI * na, wb = IB * nb; put(p.rA, l, q.rA); put(p.rB, l, q.rB); put(p.wA, l, wa); put(p.wB, l, wb);
      float k = ima + imb + dot(na, wa) + dot(nb, wb); p.m[l] = k > 0 ? 1 / k : 0; p.s[l] = q.s; p.P[l] = q.P; p.arm[l] = length(q.rA - ca); p.rel[l] = dot(dv + cross(S.vel[ib].w, q.rB) - cross(S.vel[ia].w, q.rA), M.n); }
    for (int i = 0; i < 3; i++) { vec3 ra = i < 2 ? cross(ca, t[i]) : M.n, rb = i < 2 ? cross(cb, t[i]) : M.n, wa = A.iI * ra, wb = IB * rb; put(c.wtA[i], l, wa); put(c.wtB[i], l, wb); float k = (i < 2 ? ima + imb : 0) + dot(ra, wa) + dot(rb, wb); c.mt[i][l] = k > 1e-12f ? 1 / k : 0; c.Pt[i][l] = i < 2 ? dot(M.Pt, t[i]) : M.Pw; }
    if (A.shapes.size() == 1 && A.shapes[0].round() && A.roll > 0) { c.roll = true; c.rl[l] = A.roll * A.shapes[0].r; m3 K = m3inv(A.iI + IB); for (int i = 0; i < 3; i++) { put(c.rm[i], l, K.c[i]); put(c.iA[i], l, A.iI.c[i]); put(c.iB[i], l, IB.c[i]); } put(c.Pr, l, M.Pr); } }
}
struct Side { W3 v, w; f4 im, pad; };
static inline void flip(f4& r0, f4& r1, f4& r2, f4& r3) {   // транспонирование 4×4
  f4 a = __builtin_shufflevector(r0, r1, 0, 4, 1, 5), b = __builtin_shufflevector(r2, r3, 0, 4, 1, 5), c = __builtin_shufflevector(r0, r1, 2, 6, 3, 7), d = __builtin_shufflevector(r2, r3, 2, 6, 3, 7);
  r0 = __builtin_shufflevector(a, b, 0, 1, 4, 5); r1 = __builtin_shufflevector(a, b, 2, 3, 6, 7); r2 = __builtin_shufflevector(c, d, 0, 1, 4, 5); r3 = __builtin_shufflevector(c, d, 2, 3, 6, 7);
}
static inline f4 load(const Vel* V, const int* i, int off, W3& o) { f4 r[4]; for (int l = 0; l < 4; l++) r[l] = *(const f4*)((const float*)&V[i[l]] + off); flip(r[0], r[1], r[2], r[3]); o = {r[0], r[1], r[2]}; return r[3]; }
static inline void save(Vel* V, const int* i, Side& s) { flip(s.v.x, s.v.y, s.v.z, s.im); flip(s.w.x, s.w.y, s.w.z, s.pad); const f4 v[4] = {s.v.x, s.v.y, s.v.z, s.im}, w[4] = {s.w.x, s.w.y, s.w.z, s.pad};
  for (int l = 0; l < 4; l++) if (V[i[l]].im > 0) { *(f4*)&V[i[l]].v = v[l]; *(f4*)&V[i[l]].w = w[l]; } }
enum { WARM, SOLVE, RELAX, BOUNCE, INTEGRATE, MOVE, JOINT0, JOINT1, JOINT2 };
static void solve(Vel* V, Wide& c, int pass, f4 invH, f4 maxPush, f4 thresh) {
  if (pass == BOUNCE && !c.bounce) return;
  Side A, B; A.im = load(V, c.a, 0, A.v); A.pad = load(V, c.a, 4, A.w); B.im = load(V, c.b, 0, B.v); B.pad = load(V, c.b, 4, B.w); const f4 zero = {}, half = F4(.5f);
  auto normal = [&](const Wide::P& p, f4 i) { A.v = A.v - c.n * (i * c.imA); A.w = A.w - p.wA * i; B.v = B.v + c.n * (i * c.imB); B.w = B.w + p.wB * i; };
  auto slide = [&](int k, f4 i) { if (k < 2) { A.v = A.v - c.t[k] * (i * c.imA); B.v = B.v + c.t[k] * (i * c.imB); } A.w = A.w - c.wtA[k] * i; B.w = B.w + c.wtB[k] * i; };
  auto spin = [&](const W3& i) { A.w = A.w - (c.iA[0] * i.x + c.iA[1] * i.y + c.iA[2] * i.z); B.w = B.w + (c.iB[0] * i.x + c.iB[1] * i.y + c.iB[2] * i.z); };
  if (pass == WARM) { for (int i = 0; i < c.np; i++) normal(c.p[i], c.p[i].P); for (int k = 0; k < 3; k++) slide(k, c.Pt[k]); if (c.roll) spin(c.Pr); }
  else if (pass == BOUNCE) { for (int i = 0; i < c.np; i++) { auto& p = c.p[i]; f4 vn = dot(B.v - A.v + c.kv, c.n) + dot(B.w, cross(p.rB, c.n)) - dot(A.w, cross(p.rA, c.n)); i4 on = (p.rel < -thresh) & (p.top > zero) & (c.e > zero);   // упругость: по скорости сближения до удара
      f4 np = max4(p.P - p.m * (vn + c.e * p.rel), zero); np = pick(on, np, p.P); normal(p, np - p.P); p.P = np; } }
  else {
    W3 pa, ta, pb, tb; load(V, c.a, 8, pa); load(V, c.a, 12, ta); load(V, c.b, 8, pb); load(V, c.b, 12, tb); f4 dn = dot(pb - pa, c.n), na = dot(ta, c.n), nb = dot(tb, c.n), ta2 = dot(ta, ta), tb2 = dot(tb, tb), sum = zero, arm = zero;
    for (int i = 0; i < c.np; i++) { auto& p = c.p[i]; W3 ra = cross(p.rA, c.n), rb = cross(p.rB, c.n);
      f4 s = p.s + dn + dot(tb, rb) - dot(ta, ra) + half * (nb * dot(tb, p.rB) - tb2 * dot(c.n, p.rB) - na * dot(ta, p.rA) + ta2 * dot(c.n, p.rA));   // зазор после сдвига и поворота (второй порядок по углу)
      i4 apart = s > zero; f4 bias = s * invH, ms = F4(1), is = zero; if (pass == SOLVE) { bias = pick(apart, bias, max4(c.br * s, -maxPush)); ms = pick(apart, ms, c.ms); is = pick(apart, is, c.is); } else bias = pick(apart, bias, zero);
      f4 vn = dot(B.v - A.v + c.kv, c.n) + dot(B.w, rb) - dot(A.w, ra), np = max4(p.P - p.m * ms * (vn + bias) - is * p.P, zero); normal(p, np - p.P); p.top = max4(p.top, np); p.P = np; sum += np; arm += np * p.arm; }
    // трение — в центре контакта: две касательные с общим пределом и верчение вокруг нормали
    f4 lim = c.mu * sum, i0, i1; W3 dv = B.v + cross(B.w, c.cB) - A.v - cross(A.w, c.cA) + c.kv; i0 = c.Pt[0] - c.mt[0] * dot(dv, c.t[0]); i1 = c.Pt[1] - c.mt[1] * dot(dv, c.t[1]);
    f4 q = shrink(lim, i0 * i0 + i1 * i1); i0 *= q; i1 *= q;
    slide(0, i0 - c.Pt[0]); slide(1, i1 - c.Pt[1]); c.Pt[0] = i0; c.Pt[1] = i1;
    f4 lw = c.mu * arm, iw = c.Pt[2] - c.mt[2] * dot(B.w - A.w, c.n); iw = max4(-lw, pick(iw < lw, iw, lw)); slide(2, iw - c.Pt[2]); c.Pt[2] = iw;
    if (c.roll) { W3 dw = B.w - A.w, np = c.Pr - (c.rm[0] * dw.x + c.rm[1] * dw.y + c.rm[2] * dw.z); np = np * shrink(c.rl * sum, dot(np, np)); spin(np - c.Pr); c.Pr = np; } }   // сопротивление качению
  save(V, c.a, A); save(V, c.b, B);
}

// ---------------- суставы ----------------
// собрать сустав из свойств узла; false — не действует
bool World::wire(JointRT& J) {
  Node* j = J.n; Body* A = at(J.a), *B = at(J.b);
  if (J.valid && J.wired == epoch && J.ver == j->ver && J.tver == j->tver && A && (B || !J.b)) return J.active && (A->dynamic() || (B && B->dynamic()));
  auto bodyOf = [&](const char* k) { const std::string& p = j->s(k); return p.empty() ? nullptr : body(j->find(p)); }; bool same = J.valid && J.tver == j->tver; uint64_t pa = J.a, pb = J.b;
  J.ver = j->ver; J.tver = j->tver; J.wired = epoch; A = bodyOf("node_a"); B = bodyOf("node_b"); if (!A) std::swap(A, B); J.valid = true; J.a = A ? key((int)(A - bodies.data())) : 0; J.b = B ? key((int)(B - bodies.data())) : 0; J.active = A && A != B && j->b("enabled");
  if (!J.active) { J.valid = false; return false; }
  const std::string& t = j->type; J.useDist = t == "SpringJoint3D";
  if (!same || pa != J.a || pb != J.b) {   // где сустав относительно тел сейчас
    vec3 sc; mat4 JR = unscaled(j->global(), sc), Bi = B ? rigidInv(B->R) : mat4(), IA = rigidInv(A->R); vec3 p = JR.pos(), q = p; if (J.useDist) { vec3 ab = j->v3("anchor_b"); q = B ? xformPoint(B->R, ab) : p + ab; }
    J.la = xformPoint(IA, p); J.lb = xformPoint(Bi, q); J.qa = quatFromMat(IA * JR); J.qb = quatFromMat(Bi * JR); J.len0 = length(q - p); for (int i = 0; i < 3; i++) J.lin[i] = J.ang[i] = JointAxis(); J.dist = JointAxis(); }
  auto f = [&](const std::string& k) { return j->f(k); };
  auto axis = [&](JointAxis& X, int mode, float lo, float hi, const std::string& pre, bool drive) { JointAxis o = X; X = JointAxis(); X.mode = (uint8_t)mode; X.lo = std::min(lo, hi); X.hi = std::max(lo, hi);
    if (drive && j->b(pre + "spring_enabled")) { X.spring = true; if (X.mode == 1) X.mode = 0; X.hz = std::max(f(pre + "spring_hz"), .001f); X.zeta = std::max(f(pre + "spring_damping"), .001f); X.rest = f(pre + "spring_target"); }
    if (drive && j->b(pre + "motor_enabled")) { X.motor = true; X.motorV = f(pre + "motor_target_velocity"); X.motorMax = std::max(f(pre + "motor_max_force"), 0.f); }
    if (!B && !J.useDist) { float l = X.lo; X.lo = -X.hi; X.hi = -l; X.rest = -X.rest; X.motorV = -X.motorV; }   // сустав к миру: пользователь задаёт движение тела, решатель — мира относительно тела
    X.P = o.P; X.Plo = o.Plo; X.Phi = o.Phi; X.Ps = o.Ps; X.Pm = o.Pm; };
  int free = 0; for (int i = 0; i < 3; i++) { axis(J.lin[i], J.useDist ? 0 : 1, 0, 0, "", false); axis(J.ang[i], t == "PinJoint3D" || J.useDist ? 0 : 1, 0, 0, "", false); } J.twist = 0;
  auto lim = [&](JointAxis& X) { axis(X, j->b("use_limit") ? 2 : 0, f("lower_limit"), f("upper_limit"), "", true); };
  if (t == "HingeJoint3D") { J.twist = 2; lim(J.ang[2]); } else if (t == "SliderJoint3D") { lim(J.lin[0]); if (j->b("free_rotation")) J.ang[0].mode = 0; }
  else if (t == "ConeTwistJoint3D") for (int i = 0; i < 3; i++) { float a = i ? f("swing_span") : f("twist_span"); axis(J.ang[i], a >= PI * .999f ? 0 : 2, -a, a, "", true); J.ang[i].rest = 0; }
  else if (t == "Generic6DOFJoint3D") { const char* ax[3] = {"x_", "y_", "z_"}; for (int k = 0; k < 6; k++) { std::string p = std::string(k < 3 ? "linear_" : "angular_") + ax[k % 3]; int m = j->i(p + "mode"); axis(k < 3 ? J.lin[k] : J.ang[k - 3], m == 0 ? 1 : m == 1 ? 0 : 2, f(p + "lower"), f(p + "upper"), p, true); } }
  else if (J.useDist) { float len = f("length") > 0 ? f("length") : J.len0, lo = f("min_length"), hi = f("max_length"); JointAxis& X = J.dist; X.spring = f("spring_hz") > 0; X.hz = f("spring_hz"); X.zeta = std::max(f("spring_damping"), .001f); X.rest = len; X.mode = lo > 0 || hi > 0 ? 2 : X.spring ? 0 : 1; X.lo = X.mode == 1 ? len : lo; X.hi = hi > 0 ? hi : 1e9f; }
  for (int i = 0; i < 3; i++) if (J.ang[i].mode != 1) free++;
  if (t == "Generic6DOFJoint3D" && free == 1) for (int i = 0; i < 3; i++) if (J.ang[i].mode != 1) J.twist = i;
  J.free = free; J.motorOn = false; for (int i = 0; i < 3; i++) J.motorOn |= (J.lin[i].motor && J.lin[i].motorV != 0) || (J.ang[i].motor && J.ang[i].motorV != 0);
  J.hz = f("stiffness_hz"); J.zeta = f("damping_ratio"); J.breakF = f("break_force"); J.breakT = f("break_torque"); J.noCollide = B && j->b("exclude_nodes_from_collision"); return A->dynamic() || (B && B->dynamic());
}
// pass: JOINT0 — тёплый старт, JOINT1 — с исправлением положения, JOINT2 — расслабление
static void solveJoint(World& w, Solver& S, JointRT& J, int pass, float h) {
  Body* A = w.at(J.a), *B = w.at(J.b); static const m3 zero = m3diag(vec3()); static const vec3 E[3] = {vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1)};
  struct End { vec3 v, w, x, r; quat q; float im = 0; const m3* I = &zero; Vel* o = nullptr; } e[2];
  for (int k = 0; k < 2; k++) if (Body* b = k ? B : A) { End& s = e[k]; vec3 l = k ? J.lb : J.la;
      if (b->sv) { Vel& V = S.vel[b->sv]; s.v = V.v; s.w = V.w; } if (b->dynamic()) { s.x = b->x; s.q = b->q; s.im = b->im; s.I = &b->iI; s.o = &S.vel[b->sv]; s.r = rotate(b->q, l - b->com); } else { s.q = quatFromMat(b->R); s.x = b->R.pos(); s.r = rotate(s.q, l); } }
    else e[k].r = k ? J.lb : J.la;
  End& a = e[0], &b = e[1]; vec3 d = b.x + b.r - a.x - a.r; const Soft sj(J.hz > 0 ? J.hz : w.cfg.jointHz, J.zeta > 0 ? J.zeta : w.cfg.jointDamping, h); const float invH = 1 / h; const bool bias = pass == JOINT1;
  auto row = [&](JointAxis& X, float C, float K, auto&& vel, auto&& apply) {   // одна степень свободы: мотор, пружина, закрепление или пределы
    if (K < 1e-12f || X.idle()) return; float m = 1 / K; if (pass == JOINT0) { if (float P = X.sum()) apply(P); return; }
    if (X.motor) { float mx = X.motorMax * h, np = clampf(X.Pm - m * (vel() - X.motorV), -mx, mx); apply(np - X.Pm); X.Pm = np; }
    if (X.spring) { Soft s(X.hz, X.zeta, h); float i = -m * s.ms * (vel() + s.br * (C - X.rest)) - s.is * X.Ps; X.Ps += i; apply(i); }
    if (X.mode == 1) { float i = bias ? -m * sj.ms * (vel() + sj.br * (C - X.lo)) - sj.is * X.P : -m * vel(); X.P += i; apply(i); }
    if (X.mode == 2) for (int k = 0; k < 2; k++) { float s = k ? -1.f : 1.f, c = k ? X.hi - C : C - X.lo, &P = k ? X.Phi : X.Plo, v = s * vel(); float np = std::max(c > 0 ? P - m * (v + c * invH) : bias ? P - m * sj.ms * (v + sj.br * c) - sj.is * P : P - m * v, 0.f); apply(s * (np - P)); P = np; } };
  auto lin = [&](JointAxis& X, vec3 n, vec3 ra0, float C) { vec3 ra = cross(ra0, n), rb = cross(b.r, n), wa = *a.I * ra, wb = *b.I * rb;
    row(X, C, a.im + b.im + dot(ra, wa) + dot(rb, wb), [&] { return dot(b.v - a.v, n) + dot(b.w, rb) - dot(a.w, ra); }, [&](float i) { a.v -= n * (i * a.im); a.w -= wa * i; b.v += n * (i * b.im); b.w += wb * i; }); };
  const quat qa = a.q * J.qa;
  if (J.useDist) { float L = length(d); lin(J.dist, L > 1e-6f ? d / L : rotate(qa, E[1]), a.r, L); }
  else for (int i = 0; i < 3; i++) { vec3 n = rotate(qa, E[i]); lin(J.lin[i], n, a.r + d, dot(d, n)); }
  if (!(J.ang[0].idle() && J.ang[1].idle() && J.ang[2].idle())) {   // поворот B относительно A: «кручение» вокруг свободной оси и «качание» остальных
    quat r = conj(qa) * (b.q * J.qb); if (r.w < 0) r = {-r.x, -r.y, -r.z, -r.w}; vec3 q(r.x, r.y, r.z), an = q * 2.f;
    if (J.free) { float t = q[J.twist], l = std::sqrt(t * t + r.w * r.w); vec3 u = E[J.twist] * (l > 1e-9f ? t / l : 0); quat sw = r * quat(-u.x, -u.y, -u.z, l > 1e-9f ? r.w / l : 1); float s = sw.w < 0 ? -1.f : 1.f;
      an = {2 * std::atan2(s * sw.x, s * sw.w), 2 * std::atan2(s * sw.y, s * sw.w), 2 * std::atan2(s * sw.z, s * sw.w)}; an[J.twist] = 2 * std::atan2(t, r.w); }
    for (int i = 0; i < 3; i++) { vec3 n = rotate(qa, E[i]), wa = *a.I * n, wb = *b.I * n; row(J.ang[i], an[i], dot(n, wa) + dot(n, wb), [&] { return dot(b.w - a.w, n); }, [&](float k) { a.w -= wa * k; b.w += wb * k; }); } }
  for (End& s : e) if (s.o) { s.o->v = s.v; s.o->w = s.w; }
}

// ---------------- машина: подвеска лучами, сцепление шин по кругу трения, мотор, тормоз, руль ----------------
void World::vehicle(Body& b, float dt) {
  Node* vn = b.n; std::vector<Node*> wl; std::vector<uint64_t> ex{vn->id}; int drive = 0; for (auto& c : vn->children) { ex.push_back(c->id); if (!c->freed && c->type == "VehicleWheel3D") { wl.push_back(c.get()); drive += c->b("use_as_traction"); } }
  if (wl.empty()) return; const mat4 G = vn->global(); const vec3 up = b.R.col(1), fwd = -b.R.col(2); const float engine = vn->f("engine_force"), brake = std::max(vn->f("brake"), 0.f), steer = vn->f("steering"), share = b.mass / wl.size(); b.s.sleep = 0;
  for (Node* w : wl) { WheelRT& W = wheels[w->id]; if (!W.init) { W.init = true; W.restPos = w->v3("position"); W.restRot = w->v3("rotation"); }
    float rad = std::max(w->f("wheel_radius"), .01f), rest = std::max(w->f("suspension_rest_length"), 0.f); vec3 top = xformPoint(G, W.restPos) + up * rest; Hit hit; bool pull = w->b("use_as_traction");
    W.steer = w->b("use_as_steering") ? steer : 0; W.contact = raycast(top, top - up * (rest + rad), hit, ex, b.mask); W.ground = W.contact ? hit.collider : nullptr; W.comp = W.skid = 0;
    if (W.contact) { W.comp = rest - std::max(hit.t - rad, 0.f); vec3 r = hit.pos - b.x, vp = b.v + cross(b.w, r); if (Body* g = body(hit.collider)) vp -= g->kind == 2 ? g->v + cross(g->w, hit.pos - g->x) : g->cv;
      float om = TAU * std::max(w->f("suspension_hz"), .05f), k = share * om * om, Fs = std::max(k * W.comp - 2 * std::max(w->f("suspension_damping"), 0.f) * std::sqrt(k * share) * dot(vp, up), 0.f), mx = w->f("max_suspension_force"); if (mx > 0) Fs = std::min(Fs, mx);
      vec3 f = fwd * std::cos(W.steer) + cross(up, fwd) * std::sin(W.steer); f = normalize(f - hit.normal * dot(f, hit.normal)); vec3 side = cross(hit.normal, f); float vf = dot(vp, f), stop = std::fabs(vf) * share;
      float Jf = (pull ? engine / drive * dt : 0) - vf * share * clampf(w->f("rolling_resistance"), 0, 1) * dt; if (w->b("use_as_brake")) Jf -= std::copysign(std::min(brake * dt, stop), vf);
      vec3 T = side * (-dot(vp, side) * share * clampf(w->f("lateral_grip"), 0, 1)) + f * Jf; float grip = std::max(w->f("friction_slip"), 0.f) * Fs * dt, L = length(T); if (L > grip && L > 0) { W.skid = 1 - grip / L; T *= grip / L; }
      vec3 J = up * (Fs * dt) + T; b.v += J * b.im; b.w += b.iI * cross(r, J); if (Body* g = body(hit.collider)) if (g->dynamic()) { vec3& v = g->sv ? sv->vel[g->sv].v : g->v, &w2 = g->sv ? sv->vel[g->sv].w : g->w; v -= J * g->im; w2 -= g->iI * cross(hit.pos - g->x, J); g->s.sleep = 0; }   // опора получает отдачу
      W.spin = wrapAngle(W.spin - vf / rad * dt); W.rpm = vf / rad * 60 / TAU; }
    else if (pull && std::fabs(engine) > 1e-3f) W.spin = wrapAngle(W.spin - std::copysign(8 * dt, engine));
    w->put("position", W.restPos + vec3(0, W.comp / std::max(b.scale.y, 1e-4f), 0)); w->put("rotation", W.restRot + vec3(W.spin, W.steer, 0)); }
}

// ---------------- зоны: тяжесть, сопротивление среды, поток, плавучесть ----------------
void World::zones(float dt) {
  for (auto& b : bodies) if (b.kind == 2) { b.g = gravity; b.sF = b.F; b.sT = b.T; b.sld = b.ld + cfg.linearDamp; b.sad = b.ad + cfg.angularDamp; }
  std::vector<Body*> zs; for (auto& a : bodies) if (a.kind == 3 && !a.s.overlaps.empty() && (a.n->i("gravity_space_override") || a.n->b("damp_override") || a.n->b("flow_enabled") || a.n->b("fluid_enabled"))) zs.push_back(&a);
  std::stable_sort(zs.begin(), zs.end(), [](Body* x, Body* y) { return x->n->i("priority") < y->n->i("priority"); });
  for (int pass = 0; pass < 2; pass++) for (Body* a : zs) { const Node* n = a->n; int mode = n->i("gravity_space_override"); bool flow = n->b("flow_enabled"), fluid = n->b("fluid_enabled"), damp = n->b("damp_override"); mat4 G = n->global();
    vec3 dir = n->v3("gravity_direction"), ctr = xformPoint(G, n->v3("gravity_point_center")), fv = xformDir(a->R, n->v3("flow_velocity")); float g = n->f("gravity"), fk = clampf(n->f("flow_strength"), 0, .5f / dt); dir = length(dir) > 0 ? normalize(dir) : vec3(0, -1, 0);
    for (uint64_t k : a->s.overlaps) { Body* b = at(k); if (!b || !b->dynamic()) continue;
      if (!pass) {   // сначала тяжесть и затухание всех зон: заменяют — по приоритету, добавляют — поверх
        if (mode) { vec3 gv = n->b("gravity_point") ? normalize(ctr - b->R.pos()) * g : dir * g; if (mode == 2) b->g = gv; } if (damp) { b->sld = std::max(b->sld, n->f("linear_damp")); b->sad = std::max(b->sad, n->f("angular_damp")); } continue; }
      if (mode == 1) b->g += n->b("gravity_point") ? normalize(ctr - b->R.pos()) * g : dir * g; if (!flow && !fluid) continue; b->s.sleep = 0;   // в потоке и в воде тело не засыпает
      if (!fluid) { b->sF += (fv - b->v) * (fk * b->mass); continue; }   // ветер тянет к скорости потока
      // закон Архимеда: каждая форма — по погружённой части, сила — в её центре (лодка выравнивается)
      float gl = length(b->g), top = G.pos().y + n->f("fluid_surface") * a->scale.y, rho = std::max(n->f("fluid_density"), 0.f), drag = std::max(n->f("fluid_drag"), 0.f), wet = 0, all = 0; vec3 up = gl > 1e-5f ? b->g / -gl : vec3();
      for (auto& s : b->shapes) { float vol; vec3 c; m3 I; unitInertia(s, vol, c, I); float hy = s.box.hi.y - s.box.lo.y, fr = clampf((top - s.box.lo.y) / std::max(hy, 1e-6f), 0, 1); all += vol; if (fr <= 0) continue;
        vec3 F = up * (rho * vol * fr * gl), p = (s.box.lo + s.box.hi) * .5f; p.y = s.box.lo.y + hy * fr * .5f; b->sF += F; b->sT += cross(p - b->x, F); wet += vol * fr; }
      if (wet > 0) { float k2 = drag * wet / all; b->sld += k2; b->sad += k2; if (flow) b->sF += (fv - b->v) * (k2 * b->mass); } } }
}

// ---------------- шаг твёрдых тел ----------------
void World::solveRigid(float dt) {
  Solver& S = *sv; const Config& C = cfg; const int SUB = clampi(C.substeps, 1, 64), ITER = clampi(C.iterations, 1, 64), RLX = clampi(C.relaxIterations, 0, 64), REST = std::max(1, (int)std::ceil(std::max(C.sleepTime, 0.f) / dt)); const float h = dt / SUB, spec = std::max(C.speculativeMargin, 0.f); static const bool one = getenv("QUANTA_PHYS_MT") && !atoi(getenv("QUANTA_PHYS_MT")); const bool mt = C.threads && !one;
  zones(dt); S.vel.resize(1); S.act.resize(1); S.man.swap(S.old); S.man.clear(); if (!C.contactWarmStart) S.old.clear(); S.index();
  auto reach = [&](const Body& b) { return b.kind == 2 ? (b.ccd && C.continuous ? length(b.v) * dt * 1.1f + std::min(length(b.w), 20.f) * dt * .25f : 0.f) : 0.f; };
  auto enter = [&](int i) {   // тело участвует в шаге: центр масс, инерция в мире, начальные скорости
    Body& b = bodies[i]; if (b.sv) return; b.sv = (int)S.vel.size(); if (i < (int)hot.size()) hot[i].sv = b.sv; Vel V; S.act.push_back(i);
    if (b.dynamic()) { if (b.asleep) b.asleep = false; m3 R = rotOf(b.R); b.x = b.R.pos() + R * b.com; b.iI = R * b.iIl * m3T(R); if (b.locked) { m3 L = m3diag(b.lockA); b.iI = L * b.iI * L; b.v = b.v * b.lockL; b.w = b.w * b.lockA; }
      if (b.vehicle) vehicle(b, dt); b.g = b.g * b.gscale; V.im = b.im; V.v = b.v; V.w = b.w; }
    else { V.v = b.kind == 1 ? b.v : vec3(); if (b.moved) { vec3 d = b.R.pos() - b.R0.pos(); if (length(d) < 5) { V.v = d / dt; quat q = quatFromMat(b.R * rigidInv(b.R0)); if (q.w < 0) q = {-q.x, -q.y, -q.z, -q.w}; V.w = vec3(q.x, q.y, q.z) * (2 / dt); } } }   // движущаяся платформа — по сдвигу с прошлого шага
    S.vel.push_back(V); };
  auto awakeNow = [&](Body& b) { return b.dynamic() && !(b.asleep && b.s.sleep >= REST); };
  S.js.clear(); S.noCol.clear(); for (auto& kv : joints) if (wire(kv.second)) { S.js.push_back(&kv.second); JointRT& J = kv.second; if (J.noCollide) S.noCol.insert(Solver::pk((int)(uint32_t)J.a, (int)(uint32_t)J.b)); if (J.motorOn) for (uint64_t k : {J.a, J.b}) if (Body* b = at(k)) b->s.sleep = 0; }
  std::sort(S.js.begin(), S.js.end(), [](JointRT* a, JointRT* b) { return a->n->id < b->n->id; });
  for (int i = 0; i < (int)bodies.size(); i++) if (awakeNow(bodies[i])) enter(i);
  auto pullIn = [&] { for (JointRT* J : S.js) { Body* a = at(J->a), *b = at(J->b); if ((a->sv && a->dynamic()) || (b && b->sv && b->dynamic())) for (Body* x : {a, b}) if (x && !x->sv) enter((int)(x - bodies.data())); } };
  // 1) пары: неспящие тела ищут соседей в дереве; задетое спящее просыпается и ищет своих — так просыпается вся куча
  for (size_t from = 1; pullIn(), from < S.act.size();) {
    const size_t to = S.act.size(); for (size_t k = from; k < to; k++) link(S.act[k], spec + reach(bodies[S.act[k]]));
    const size_t grain = 16, parts = (to - from + grain - 1) / grain; if (S.part.size() < parts) S.part.resize(parts);
    auto work = [&](size_t c) { auto& out = S.part[c]; out.clear(); static thread_local std::vector<int> near;
      for (size_t k = from + c * grain; k < std::min(to, from + (c + 1) * grain); k++) { const int i = S.act[k]; const Body& A = bodies[i]; if (!A.dynamic()) continue; const float ra = spec + reach(A); const Near me = hot[i]; near.clear();
        for (int j : A.near) { const Near& o = hot[j]; if (!boxHit(me.box, o.box) || (o.dyn && o.sv && o.sv < (int)k) || !((me.layer & o.mask) | (o.layer & me.mask)) || (!S.noCol.empty() && S.noCol.count(Solver::pk(i, j)))) continue; near.push_back(j); }
        std::sort(near.begin(), near.end()); for (int j : near) { const Body& B = bodies[j]; float m = std::min(ra + reach(B) + (B.kind == 1 ? length(B.v) * dt : 0), 200.f); bool swap = B.dynamic() && j < i; meet(S, swap ? B : A, swap ? j : i, swap ? A : B, swap ? i : j, m, C.contactWarmStart, out); } } };
    // спящему соседу нужны центр масс и поворот до узкой фазы
    if (mt && to - from > 32) jobs::each(parts, 1, work); else for (size_t c = 0; c < parts; c++) work(c);
    const size_t m0 = S.man.size(); for (size_t c = 0; c < parts; c++) S.man.insert(S.man.end(), S.part[c].begin(), S.part[c].end());
    for (size_t m = m0; m < S.man.size(); m++) for (int j : {S.man[m].a, S.man[m].b}) { Body& B = bodies[j]; if (B.sv) continue; bool near = S.man[m].touch; if (B.dynamic() && !near) { const Body& A = bodies[j == S.man[m].a ? S.man[m].b : S.man[m].a]; for (int q = 0; q < S.man[m].np; q++) near |= S.man[m].p[q].s < length(A.v) * dt; }   // спящее будит касание или летящее в него тело
      if (B.dynamic() ? near : B.kind == 1 || B.moved) enter(j); }
    from = to; }
  const int NV = (int)S.vel.size(); awake = 0; for (int k = 1; k < NV; k++) awake += bodies[S.act[k]].dynamic(); contacts = 0; for (auto& M : S.man) contacts += M.np > 0;
  // 2) острова (для сна): тела, связанные касаниями и суставами
  std::vector<int> par(NV); for (int k = 0; k < NV; k++) par[k] = k; auto root = [&](int i) { while (par[i] != i) i = par[i] = par[par[i]]; return i; }; auto unite = [&](int a, int b) { a = root(a); b = root(b); if (a != b) par[std::max(a, b)] = std::min(a, b); };
  for (auto& M : S.man) if (M.touch && bodies[M.b].dynamic() && bodies[M.b].sv) unite(bodies[M.a].sv, bodies[M.b].sv);
  // 3) суставы — группами: связанные цепочкой тела решаются по порядку в одном потоке, разные группы — в разных
  { std::vector<int> jp(NV); for (int k = 0; k < NV; k++) jp[k] = k; auto jr = [&](int i) { while (jp[i] != i) i = jp[i] = jp[jp[i]]; return i; }; auto side = [&](uint64_t k) { Body* b = at(k); return b && b->dynamic() ? b->sv : 0; };
    S.js.erase(std::remove_if(S.js.begin(), S.js.end(), [&](JointRT* J) { return !side(J->a) && !side(J->b); }), S.js.end());
    for (JointRT* J : S.js) { int a = side(J->a), b = side(J->b); if (a && b) { unite(a, b); a = jr(a); b = jr(b); if (a != b) jp[std::max(a, b)] = std::min(a, b); } }
    auto group = [&](JointRT* J) { int a = side(J->a); return jr(a ? a : side(J->b)); }; std::stable_sort(S.js.begin(), S.js.end(), [&](JointRT* a, JointRT* b) { return group(a) < group(b); });
    S.jrange.clear(); for (int i = 0; i < (int)S.js.size(); i++) if (!i || group(S.js[i]) != group(S.js[i - 1])) S.jrange.push_back(i); S.jrange.push_back((int)S.js.size());
    if (!C.jointWarmStart) for (JointRT* J : S.js) for (JointAxis* X : {&J->lin[0], &J->lin[1], &J->lin[2], &J->ang[0], &J->ang[1], &J->ang[2], &J->dist}) X->P = X->Plo = X->Phi = X->Ps = X->Pm = 0; }
  // 4) раскраска: сначала пары подвижных тел, потом контакты с неподвижными (они решаются последними — опора твёрже)
  { std::vector<uint64_t> used(NV, 0); std::vector<int> col[2][64]; auto dyn = [&](int i) { return bodies[i].dynamic() ? bodies[i].sv : 0; };
    for (int st = 0; st < 2; st++) { std::fill(used.begin(), used.end(), 0); for (int i = 0; i < (int)S.man.size(); i++) { int a = dyn(S.man[i].a), b = dyn(S.man[i].b); if (!a || !S.man[i].np || (b == 0) != (st == 1) || (!b && bodies[S.man[i].b].dynamic())) continue;
        uint64_t u = used[a] | used[b]; if (!b) u = used[a]; int c = u == ~0ull ? 63 : std::min(__builtin_ctzll(~u), 63); if (c < 63) { used[a] |= 1ull << c; if (b) used[b] |= 1ull << c; } col[st][c].push_back(i); } }
    S.wide.clear(); S.range.assign(1, 0); S.nd = 0; std::vector<int> serial;
    for (int st = 0; st < 2; st++) for (int c = 0; c < 64; c++) { auto& v = col[st][c]; if (v.empty()) continue; int per = c == 63 ? 1 : 4;   // 63 — не поместившиеся в цвета: по одному и по порядку
        for (size_t i = 0; i < v.size(); i += per) { S.wide.emplace_back(); Wide& W = S.wide.back(); for (int l = 0; l < 4; l++) { bool on = l < per && i + l < v.size(); const Man* M = on ? &S.man[v[i + l]] : nullptr; W.m[l] = on ? v[i + l] : -1; W.a[l] = on ? bodies[M->a].sv : 0; W.b[l] = on ? bodies[M->b].sv : 0; } }
        S.range.push_back((int)S.wide.size()); serial.push_back(c == 63); }
    colors = (int)S.range.size() - 1;
    // 5) стадии шага — одна цепочка на все потоки
    const Soft dynS(std::min(std::max(C.contactHz, .1f), .25f / h), std::max(C.contactDamping, 0.f), h), statS(2 * std::min(std::max(C.contactHz, .1f), .25f / h), std::max(C.contactDamping, 0.f), h);
    enum { PREP = 100, STORE }; auto& Q = S.stages; Q.clear(); auto add = [&](int op, int arg, size_t n, size_t g) { if (n) Q.push_back({op, arg, n, g}); };
    auto contactPass = [&](int op) { for (int c = 0; c < colors; c++) { size_t n = S.range[c + 1] - S.range[c]; add(op, c, n, serial[c] ? n : 8); } }; const size_t groups = S.jrange.size() - 1;
    add(PREP, 0, S.wide.size(), 16);
    for (int s = 0; s < SUB; s++) { add(INTEGRATE, 0, NV - 1, 128); contactPass(WARM); add(JOINT0, 0, groups, 1); for (int i = 0; i < ITER; i++) { add(JOINT1, 0, groups, 1); contactPass(SOLVE); } add(MOVE, 0, NV - 1, 128); for (int i = 0; i < RLX; i++) { add(JOINT2, 0, groups, 1); contactPass(RELAX); } }
    contactPass(BOUNCE); add(STORE, 0, S.wide.size(), 32);
    const f4 invH = F4(1 / h), push = F4(std::max(C.maxPush, 0.f)), thr = F4(std::max(C.restitutionThreshold, 0.f)); Vel* V = S.vel.data();
    auto run = [&](const jobs::Stage& q, size_t a, size_t b) {
      if (q.op <= BOUNCE) { Wide* W = &S.wide[S.range[q.arg]]; for (size_t i = a; i < b; i++) solve(V, W[i], q.op, invH, push, thr); }
      else if (q.op == INTEGRATE) for (size_t k = a + 1; k <= b; k++) { Vel& s = V[k]; Body& o = bodies[S.act[k]]; if (!s.im) continue;   // тяжесть, силы, затухание, пределы скорости
          s.v = s.v * (1 / (1 + h * o.sld)) + (o.g + o.sF * s.im) * h; s.w = s.w * (1 / (1 + h * o.sad)) + o.iI * o.sT * h;
          float w2 = dot(s.w, s.w); if (C.gyroscopic && o.gyro && w2 > .01f && !o.locked) {   // гироскопический момент (неявный шаг): волчок, гайка Джанибекова
            m3 R = rotQ(o.q), Rt = m3T(R); const m3& I = o.Il; vec3 w = Rt * s.w, L = I * w, f = cross(w, L) * h; auto sk = [](vec3 q) { return m3{{{0, q.z, -q.y}, {-q.z, 0, q.x}, {q.y, -q.x, 0}}}; }; m3 K = I + (sk(w) * I + sk(L) * -1.f) * h; s.w = R * (w - m3inv(K) * f); w2 = dot(s.w, s.w); }
          float v2 = dot(s.v, s.v), mv = std::min(o.maxV, std::max(C.maxLinearVelocity, 1.f)), mw = std::min(o.maxW, std::max(C.maxAngularVelocity, 1.f)); if (v2 > mv * mv) s.v *= mv / std::sqrt(v2); if (w2 > mw * mw) s.w *= mw / std::sqrt(w2); if (o.locked) { s.v = s.v * o.lockL; s.w = s.w * o.lockA; } }
      else if (q.op == MOVE) for (size_t k = a + 1; k <= b; k++) { Vel& s = V[k]; Body& o = bodies[S.act[k]]; if (s.im && o.locked) { s.v = s.v * o.lockL; s.w = s.w * o.lockA; }
          s.dp += s.v * h; s.th += s.w * h; if (!s.im) continue; o.x += s.v * h; quat d = quat(s.w.x * h * .5f, s.w.y * h * .5f, s.w.z * h * .5f, 0) * o.q; o.q = qnorm({o.q.x + d.x, o.q.y + d.y, o.q.z + d.z, o.q.w + d.w}); }
      else if (q.op <= JOINT2) for (size_t g = a; g < b; g++) for (int i = S.jrange[g]; i < S.jrange[g + 1]; i++) solveJoint(*this, S, *S.js[i], q.op, h);
      else if (q.op == PREP) for (size_t i = a; i < b; i++) prepare(*this, S, S.wide[i], dynS, statS);
      else for (size_t i = a; i < b; i++) { Wide& W = S.wide[i]; for (int l = 0; l < 4; l++) if (W.m[l] >= 0) { Man& M = S.man[W.m[l]]; M.Pt = take(W.t[0], l) * W.Pt[0][l] + take(W.t[1], l) * W.Pt[1][l]; M.Pw = W.Pt[2][l]; M.Pr = W.roll ? take(W.Pr, l) : vec3(); for (int k = 0; k < M.np; k++) { M.p[k].P = W.p[k].P[l]; M.touch |= M.p[k].P > 0; } } } };
    lastLanes = mt && S.wide.size() + groups * 4 > 24 ? jobs::threads() : 1; jobs::chain(Q.data(), Q.size(), run, lastLanes); }
  // 6) сон: остров засыпает, когда все его тела достаточно долго почти неподвижны
  std::vector<int> calm(NV, REST); for (int k = 1; k < NV; k++) { Body& b = bodies[S.act[k]]; if (!b.dynamic()) continue; const Vel& V = S.vel[k]; b.v = V.v; b.w = V.w; bool slow = b.canSleep && C.sleeping && length(b.v) < C.sleepLinear && length(b.w) < C.sleepAngular; b.s.sleep = slow ? b.s.sleep + 1 : 0; int& c = calm[root(k)]; c = std::min(c, b.s.sleep); }
  for (int k = 1; k < NV; k++) { Body& b = bodies[S.act[k]]; if (b.dynamic() && calm[root(k)] >= REST) { b.asleep = true; b.v = b.w = {}; } }
  // 7) запись в узлы: положение, поворот, скорости; формы и коробки — на новое место
  auto write = [&](size_t k) { Body& b = bodies[S.act[k + 1]]; if (!b.dynamic()) return; Node* n = b.n; m3 R = rotQ(b.q); b.R = phys::rigid(R, b.x - R * b.com); place(b); const bool same = n->ver == b.ver;
    const Node* P = n->parent && n->parent->spatial() ? n->parent : nullptr; static thread_local struct { const Node* p; uint64_t sig; mat4 I; bool unit; } pc = {};
    if (P) { const mat4& G = P->globalRef(); if (pc.p != P || pc.sig != P->gcSig) { static const mat4 one; pc = {P, P->gcSig, inverse(G), !std::memcmp(G.m, one.m, sizeof one.m)}; } }
    if (!P || pc.unit) n->putPose(b.R); else { mat4 L = pc.I * b.R; for (int c = 0; c < 3; c++) { vec3 a = normalize(L.col(c)); L.m[c * 4] = a.x; L.m[c * 4 + 1] = a.y; L.m[c * 4 + 2] = a.z; } n->putPose(L); } n->put("linear_velocity", b.v); n->put("angular_velocity", b.w); if (same) b.ver = n->ver; n->globalRef(); b.gsig = n->gcSig; };
  if (Node::moves) for (int k = 1; k < NV; k++) if (Body& b = bodies[S.act[k]]; b.dynamic()) b.n->moving();   // в журнал сдвигов — до потоков
  auto solo = [&](size_t k) { return bodies[S.act[k + 1]].alone; }; if (mt && NV > 129) jobs::each(NV - 1, 64, [&](size_t k) { if (!solo(k)) write(k); }); else for (int k = 0; k < NV - 1; k++) if (!solo(k)) write(k);
  for (int k = 0; k < NV - 1; k++) if (solo(k)) write(k); for (int k = 1; k < NV; k++) if (bodies[S.act[k]].dynamic()) link(S.act[k], 0);
  // 8) сигналы: разрушение суставов, начало и конец касаний (после записи — обработчик может менять что угодно)
  struct Ev { uint64_t who; const char* s; uint64_t o; }; std::vector<Ev> ev; std::vector<Node*> broken;
  for (JointRT* J : S.js) { float f = J->dist.sum() * J->dist.sum(), t = 0; for (int i = 0; i < 3; i++) { f += J->lin[i].sum() * J->lin[i].sum(); t += J->ang[i].sum() * J->ang[i].sum(); } J->force = std::sqrt(f) / h; J->torque = std::sqrt(t) / h; if ((J->breakF > 0 && J->force > J->breakF) || (J->breakT > 0 && J->torque > J->breakT)) broken.push_back(J->n); }
  std::vector<uint64_t> sum(NV, 0); std::vector<std::vector<uint64_t>> list(NV); auto each = [&](auto&& f) { for (size_t i = 0; i < S.man.size(); i++) { const Man& M = S.man[i]; if (M.touch) { f(bodies[M.a], M.b); if (bodies[M.b].kind == 2) f(bodies[M.b], M.a); } } };
  // обычно касания те же: сравнивается сумма ключей, списки строятся только у изменившихся тел
  each([&](Body& b, int o) { if (b.sv) sum[b.sv] += key(o) * 0x9e3779b97f4a7c15ull; }); each([&](Body& b, int o) { if (b.sv && sum[b.sv] != b.touchSum) list[b.sv].push_back(key(o)); });
  for (int k = 1; k < NV; k++) { Body& b = bodies[S.act[k]]; b.sv = hot[S.act[k]].sv = 0; if (!b.dynamic() || sum[k] == b.touchSum) continue; b.touchSum = sum[k]; auto& now = list[k]; std::sort(now.begin(), now.end()); now.erase(std::unique(now.begin(), now.end()), now.end()); uint64_t me = key(S.act[k]);
    for (uint64_t o : now) if (!std::binary_search(b.s.touching.begin(), b.s.touching.end(), o)) ev.push_back({me, "body_entered", o}); for (uint64_t o : b.s.touching) if (!std::binary_search(now.begin(), now.end(), o)) ev.push_back({me, "body_exited", o}); b.s.touching.swap(now); }
  for (Node* j : broken) { j->set("enabled", Var::Bool(false)); if (emit) emit(j, "broken", nullptr); }
  if (emit) for (auto& e : ev) { Body* a = at(e.who), *b = at(e.o); if (a && b) emit(a->n, e.s, b->n); }
}
}
