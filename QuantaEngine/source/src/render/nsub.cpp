// Quanta: .nsub — сборка (C++-версия nsub-build.mjs) и загрузка. Формат и схема уточнения — в nsub.h.
// Собирается с -ffp-contract=off: уточнение должно считаться одинаково в сборщике и в движке на любой машине
// (иначе решения «острое ребро или нет» могли бы разойтись в последнем бите).
#include "nsub.h"
#include "model.h"
#include "vzm.h"
#include "../core/json.h"
#include "../core/util.h"
#include <cgltf.h>
#include <stb_image.h>
#include <meshoptimizer/meshoptimizer.h>
#include <sdefl.h>
#include <memory>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <thread>
#include "../core/jobs.h"
#include <unordered_map>


namespace nsub {
namespace {

struct Fail : std::runtime_error { using std::runtime_error::runtime_error; };
[[noreturn]] void fail(const std::string& m) { throw Fail(m); }
const uint32_t MAGIC = 0x4253554E;          // 'NSUB'
const char SCHEME[] = "quanta-pn1";
const double CREASE_COS = 0.5;              // угол между гранями больше 60° — острое ребро (середина по прямой)
const uint32_t NONE = 0xFFFFFFFFu;

inline uint16_t r16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
inline uint32_t r32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
inline void w32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back((uint8_t)(x >> (8 * i))); }
inline double jsRound(double x) { double r = std::floor(x); if (x - r >= 0.5) r += 1; return r; }
std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char* f, ...) {
  va_list a, b; va_start(a, f); va_copy(b, a); int n = vsnprintf(nullptr, 0, f, a); va_end(a);
  std::string s(n > 0 ? (size_t)n : 0, '\0'); if (n > 0) vsnprintf(&s[0], (size_t)n + 1, f, b); va_end(b); return s;
}

// ---------------- gzip ----------------
uint32_t crc32(const uint8_t* p, size_t n) {
  static const struct T { uint32_t t[256]; T() { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[i] = c; } } } tab;
  uint32_t c = 0xFFFFFFFFu; for (size_t i = 0; i < n; i++) c = tab.t[(c ^ p[i]) & 255] ^ (c >> 8); return c ^ 0xFFFFFFFFu;
}
std::vector<uint8_t> gzip(const std::vector<uint8_t>& raw) {
  if (raw.size() > 0x7FFF0000) fail("файл больше 2 ГБ");
  std::unique_ptr<sdefl> s(new sdefl());   // ~1 МБ состояния — не на стеке
  std::vector<uint8_t> o = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 2, 255};   // gzip: deflate, «наилучшее сжатие», ОС неизвестна
  size_t h = o.size(); o.resize(h + (size_t)sdefl_bound((int)raw.size()));
  int zl = sdeflate(s.get(), o.data() + h, raw.data(), (int)raw.size(), SDEFL_LVL_MAX);
  if (zl <= 0) fail("сжатие не удалось");
  o.resize(h + (size_t)zl); w32(o, crc32(raw.data(), raw.size())); w32(o, (uint32_t)raw.size());
  return o;
}
std::vector<uint8_t> gunzip(const uint8_t* p, size_t n) {
  if (n >= 4 && r32(p) == MAGIC) return std::vector<uint8_t>(p, p + n);   // без сжатия
  if (n < 18 || p[0] != 0x1f || p[1] != 0x8b || p[2] != 8) fail("это не .nsub (не gzip)");
  uint8_t flg = p[3]; size_t o = 10;
  if (flg & 4) { if (o + 2 > n) fail("gzip: обрезан"); o += 2 + r16(p + o); }
  if (flg & 8) { while (o < n && p[o]) o++; o++; }
  if (flg & 16) { while (o < n && p[o]) o++; o++; }
  if (flg & 2) o += 2;
  if (o + 8 >= n || n - o - 8 > 0x7FFFFFFF) fail("gzip: обрезан");
  uint32_t isize = r32(p + n - 4); int outLen = 0;
  char* d = stbi_zlib_decode_malloc_guesssize_headerflag((const char*)p + o, (int)(n - o - 8), (int)std::min<uint32_t>(std::max<uint32_t>(isize, 4096), 1u << 30), &outLen, 0);
  if (!d) fail("gzip: данные испорчены");
  std::vector<uint8_t> v((uint8_t*)d, (uint8_t*)d + outLen); free(d);
  if (crc32(v.data(), v.size()) != r32(p + n - 8)) fail("gzip: CRC не сходится");
  return v;
}

// ---------------- сетка: нормали, рёбра, уточнение ----------------
struct MeshF { std::vector<float> P, N; std::vector<uint32_t> I; };

void vertexNormals(const std::vector<float>& P, const std::vector<uint32_t>& I, std::vector<float>& N) {   // по площадям
  size_t nv = P.size() / 3; std::vector<double> a(nv * 3, 0.0);
  for (size_t t = 0; t + 2 < I.size(); t += 3) {
    const float *A = &P[(size_t)I[t] * 3], *B = &P[(size_t)I[t + 1] * 3], *C = &P[(size_t)I[t + 2] * 3];
    double ux = (double)B[0] - A[0], uy = (double)B[1] - A[1], uz = (double)B[2] - A[2], vx = (double)C[0] - A[0], vy = (double)C[1] - A[1], vz = (double)C[2] - A[2];
    double x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx;
    for (int j = 0; j < 3; j++) { double* o = &a[(size_t)I[t + j] * 3]; o[0] += x; o[1] += y; o[2] += z; }
  }
  N.resize(nv * 3);
  for (size_t k = 0; k < nv; k++) {
    double x = a[k * 3], y = a[k * 3 + 1], z = a[k * 3 + 2], l = std::sqrt(x * x + y * y + z * z);
    if (l > 0) { N[k * 3] = (float)(x / l); N[k * 3 + 1] = (float)(y / l); N[k * 3 + 2] = (float)(z / l); } else { N[k * 3] = 0; N[k * 3 + 1] = 1; N[k * 3 + 2] = 0; }
  }
}
void faceNormals(const std::vector<float>& P, const std::vector<uint32_t>& I, std::vector<double>& F) {
  F.assign(I.size(), 0.0);
  for (size_t t = 0; t + 2 < I.size(); t += 3) {
    const float *A = &P[(size_t)I[t] * 3], *B = &P[(size_t)I[t + 1] * 3], *C = &P[(size_t)I[t + 2] * 3];
    double ux = (double)B[0] - A[0], uy = (double)B[1] - A[1], uz = (double)B[2] - A[2], vx = (double)C[0] - A[0], vy = (double)C[1] - A[1], vz = (double)C[2] - A[2];
    double x = uy * vz - uz * vy, y = uz * vx - ux * vz, z = ux * vy - uy * vx, l = std::sqrt(x * x + y * y + z * z);
    if (l > 0) { F[t] = x / l; F[t + 1] = y / l; F[t + 2] = z / l; }
  }
}
// рёбра по первому появлению: треугольники по порядку, рёбра v0v1, v1v2, v2v0
struct Edges { uint32_t n = 0; std::vector<uint32_t> a, b, t0, t1, te; std::vector<uint8_t> cnt; };
Edges edges(const std::vector<uint32_t>& I) {
  size_t nt = I.size() / 3; Edges E; E.te.resize(nt * 3);
  size_t cap = 64; while (cap < nt * 4) cap <<= 1;
  std::vector<uint64_t> K(cap, UINT64_MAX); std::vector<uint32_t> V(cap); size_t mask = cap - 1;
  E.a.reserve(nt * 3 / 2 + 16); E.b.reserve(nt * 3 / 2 + 16); E.t0.reserve(nt * 3 / 2 + 16); E.t1.reserve(nt * 3 / 2 + 16); E.cnt.reserve(nt * 3 / 2 + 16);
  for (size_t t = 0; t < nt; t++) for (int j = 0; j < 3; j++) {
    uint32_t u = I[t * 3 + j], v = I[t * 3 + (j + 1) % 3]; uint64_t k = u < v ? (uint64_t)u << 32 | v : (uint64_t)v << 32 | u;
    uint64_t h = k * 0x9E3779B97F4A7C15ull; size_t i = (size_t)(h ^ (h >> 29)) & mask;
    while (K[i] != UINT64_MAX && K[i] != k) i = (i + 1) & mask;
    uint32_t e;
    if (K[i] == k) { e = V[i]; if (E.cnt[e] == 1) E.t1[e] = (uint32_t)t; if (E.cnt[e] < 255) E.cnt[e]++; }
    else { K[i] = k; e = V[i] = E.n++; E.a.push_back(u); E.b.push_back(v); E.t0.push_back((uint32_t)t); E.t1.push_back(NONE); E.cnt.push_back(1); }
    E.te[t * 3 + j] = e;
  }
  return E;
}
// середина ребра (m[0..2]) и направление смещения (m[3..5], единичное)
void midpoint(const MeshF& M, const std::vector<double>& F, const Edges& E, uint32_t e, double m[6]) {
  uint32_t a = E.a[e], b = E.b[e];
  const float *pa = &M.P[(size_t)a * 3], *pb = &M.P[(size_t)b * 3];
  const double* f0 = &F[(size_t)E.t0[e] * 3]; const double* f1 = E.cnt[e] >= 2 ? &F[(size_t)E.t1[e] * 3] : nullptr;
  bool crease = E.cnt[e] != 2 || f0[0] * f1[0] + f0[1] * f1[1] + f0[2] * f1[2] < CREASE_COS;
  double d[3];
  if (crease) {   // прямая; смещение — по нормалям граней плюс «наружу от граней» (у почти сложенных граней — гребень,
                  // кромка тонкой пластины — одна сумма нормалей близка к нулю и смотрит куда попало)
    for (int k = 0; k < 3; k++) { m[k] = ((double)pa[k] + (double)pb[k]) * 0.5; d[k] = f1 ? f0[k] + f1[k] : f0[k]; }
    if (f1) {
      double ex = (double)pb[0] - pa[0], ey = (double)pb[1] - pa[1], ez = (double)pb[2] - pa[2], el = std::sqrt(ex * ex + ey * ey + ez * ez);
      if (el > 0) { ex /= el; ey /= el; ez /= el;
        for (uint32_t t : {E.t0[e], E.t1[e]}) {
          const uint32_t* tv = &M.I[(size_t)t * 3]; uint32_t c = tv[0] != a && tv[0] != b ? tv[0] : tv[1] != a && tv[1] != b ? tv[1] : tv[2];
          const float* pc = &M.P[(size_t)c * 3]; double wx = (double)pc[0] - pa[0], wy = (double)pc[1] - pa[1], wz = (double)pc[2] - pa[2], de = wx * ex + wy * ey + wz * ez;
          wx -= de * ex; wy -= de * ey; wz -= de * ez; double wl = std::sqrt(wx * wx + wy * wy + wz * wz);
          if (wl > 0) { d[0] -= wx / wl; d[1] -= wy / wl; d[2] -= wz / wl; } } }
    }
  } else {        // кривая PN-треугольника: (A+B)/2 − ((B−A)·Na·Na + (A−B)·Nb·Nb)/8
    const float *na = &M.N[(size_t)a * 3], *nb = &M.N[(size_t)b * 3];
    double wab = 0, wba = 0; for (int k = 0; k < 3; k++) { wab += ((double)pb[k] - pa[k]) * na[k]; wba += ((double)pa[k] - pb[k]) * nb[k]; }
    for (int k = 0; k < 3; k++) { m[k] = ((double)pa[k] + (double)pb[k]) * 0.5 - (wab * na[k] + wba * nb[k]) * 0.125; d[k] = (double)na[k] + (double)nb[k]; }
  }
  double l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
  if (!(l > 1e-12)) { for (int k = 0; k < 3; k++) d[k] = f0[k]; l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); }
  if (!(l > 1e-12)) { d[0] = 0; d[1] = 1; d[2] = 0; l = 1; }
  for (int k = 0; k < 3; k++) m[3 + k] = d[k] / l;
}
inline bool bitAt(const uint8_t* f, uint32_t e) { return (f[e >> 3] >> (e & 7)) & 1; }
// FNV-1a по индексам уровня: сверка «у движка вышла та же сетка, что у сборщика»
uint32_t indexHash(const std::vector<uint32_t>& I) {
  uint32_t h = 2166136261u; for (uint32_t v : I) for (int k = 0; k < 4; k++) { h ^= (v >> (8 * k)) & 255; h *= 16777619u; } return h;
}
inline double d2(const float* a, const float* b) { double x = (double)a[0] - b[0], y = (double)a[1] - b[1], z = (double)a[2] - b[2]; return x * x + y * y + z * z; }
// деление отмеченных рёбер (новые вершины — в конец, по порядку рёбер) и треугольников 1→2/3/4
void refine(MeshF& M, const Edges& E, const std::vector<double>& F, const uint8_t* flags, const int8_t* res, uint32_t nSplit, double scale) {
  uint32_t nv = (uint32_t)(M.P.size() / 3), k = 0; std::vector<uint32_t> mid(E.n, NONE); std::vector<float> add; add.reserve((size_t)nSplit * 3);
  for (uint32_t e = 0; e < E.n; e++) if (bitAt(flags, e)) {
    if (k >= nSplit) fail("уровень: отмеченных рёбер больше, чем остатков");
    double m[6]; midpoint(M, F, E, e, m); double s = res[k] / 127.0 * scale;
    for (int c = 0; c < 3; c++) add.push_back((float)(m[c] + m[3 + c] * s));
    mid[e] = nv + k++;
  }
  if (k != nSplit) fail("уровень: число делений не сходится");
  std::vector<uint32_t> J; J.reserve(M.I.size() + (size_t)nSplit * 9);
  auto tri = [&](uint32_t a, uint32_t b, uint32_t c) { J.push_back(a); J.push_back(b); J.push_back(c); };
  for (size_t t = 0; t < M.I.size() / 3; t++) {
    const uint32_t* v = &M.I[t * 3]; uint32_t m3[3] = {mid[E.te[t * 3]], mid[E.te[t * 3 + 1]], mid[E.te[t * 3 + 2]]};
    int ns = (m3[0] != NONE) + (m3[1] != NONE) + (m3[2] != NONE);
    if (ns == 0) tri(v[0], v[1], v[2]);
    else if (ns == 1) { int j = m3[0] != NONE ? 0 : m3[1] != NONE ? 1 : 2; tri(v[j], m3[j], v[(j + 2) % 3]); tri(m3[j], v[(j + 1) % 3], v[(j + 2) % 3]); }
    else if (ns == 2) { int u = m3[0] == NONE ? 0 : m3[1] == NONE ? 1 : 2; uint32_t v0 = v[u], v1 = v[(u + 1) % 3], v2 = v[(u + 2) % 3], a = m3[(u + 1) % 3], b = m3[(u + 2) % 3];
      // диагональ — от середины более длинного из двух рёбер (позиции до деления у сборщика и движка одинаковы)
      if (d2(&M.P[(size_t)v2 * 3], &M.P[(size_t)v0 * 3]) > d2(&M.P[(size_t)v1 * 3], &M.P[(size_t)v2 * 3])) { tri(v0, v1, b); tri(v1, a, b); tri(a, v2, b); }
      else { tri(v0, v1, a); tri(v0, a, b); tri(a, v2, b); } }
    else { tri(v[0], m3[0], m3[2]); tri(m3[0], v[1], m3[1]); tri(m3[1], v[2], m3[2]); tri(m3[0], m3[1], m3[2]); }
  }
  M.P.insert(M.P.end(), add.begin(), add.end());
  M.I.swap(J);
}

// ---------------- острые рёбра для показа ----------------
// В файле у вершины одна нормаль, и на острых рёбрах (куб, кромки) она усреднена через ребро — грани шли пятнами.
// Для показа вершина делится по «секторам» граней между острыми рёбрами (тот же порог, что в уточнении), нормаль сектора —
// по площадям его граней. Вершины без острых рёбер не трогаются: у них нормаль уровня (на уровне 0 — нормаль из файла).
MeshF splitCreases(const MeshF& M) {
  size_t nt = M.I.size() / 3, nv = M.P.size() / 3; Edges E = edges(M.I); std::vector<double> F; faceNormals(M.P, M.I, F);
  std::vector<uint32_t> par(nt * 3); for (size_t i = 0; i < par.size(); i++) par[i] = (uint32_t)i;
  auto find = [&](uint32_t x) { while (par[x] != x) { par[x] = par[par[x]]; x = par[x]; } return x; };
  auto corner = [&](uint32_t t, uint32_t v) { const uint32_t* tv = &M.I[(size_t)t * 3]; return (uint32_t)(t * 3 + (tv[0] == v ? 0 : tv[1] == v ? 1 : 2)); };
  for (uint32_t e = 0; e < E.n; e++) {
    if (E.cnt[e] != 2) continue;
    const double *f0 = &F[(size_t)E.t0[e] * 3], *f1 = &F[(size_t)E.t1[e] * 3];
    if (f0[0] * f1[0] + f0[1] * f1[1] + f0[2] * f1[2] < CREASE_COS) continue;
    for (uint32_t v : {E.a[e], E.b[e]}) { uint32_t x = find(corner(E.t0[e], v)), y = find(corner(E.t1[e], v)); if (x != y) par[std::max(x, y)] = std::min(x, y); }
  }
  std::vector<uint32_t> first(nv, NONE); std::vector<uint8_t> multi(nv, 0);
  for (size_t c = 0; c < nt * 3; c++) { uint32_t v = M.I[c], r = find((uint32_t)c); if (first[v] == NONE) first[v] = r; else if (first[v] != r) multi[v] = 1; }
  MeshF O; O.I.resize(nt * 3); std::vector<uint32_t> out(nt * 3, NONE); std::vector<double> acc;
  for (size_t c = 0; c < nt * 3; c++) {
    uint32_t v = M.I[c], r = multi[v] ? find((uint32_t)c) : first[v];
    if (out[r] == NONE) { out[r] = (uint32_t)(O.P.size() / 3); for (int k = 0; k < 3; k++) { O.P.push_back(M.P[(size_t)v * 3 + k]); O.N.push_back(M.N[(size_t)v * 3 + k]); acc.push_back(0); } }
    O.I[c] = out[r];
    if (multi[v]) { const float *A = &M.P[(size_t)M.I[c / 3 * 3] * 3], *B = &M.P[(size_t)M.I[c / 3 * 3 + 1] * 3], *C = &M.P[(size_t)M.I[c / 3 * 3 + 2] * 3];
      double ux = (double)B[0] - A[0], uy = (double)B[1] - A[1], uz = (double)B[2] - A[2], wx = (double)C[0] - A[0], wy = (double)C[1] - A[1], wz = (double)C[2] - A[2];
      double* a = &acc[(size_t)out[r] * 3]; a[0] += uy * wz - uz * wy; a[1] += uz * wx - ux * wz; a[2] += ux * wy - uy * wx; }
  }
  for (size_t i = 0; i < O.P.size() / 3; i++) { const double* a = &acc[i * 3]; double l = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    if (l > 0) for (int k = 0; k < 3; k++) O.N[i * 3 + k] = (float)(a[k] / l); }
  return O;
}

// ---------------- GLB из сетки ----------------
std::vector<uint8_t> meshGlb(const MeshF& M, const std::string& name, const Json* extras) {
  std::vector<uint8_t> bin; Json views = Json::array(), accs = Json::array();
  auto push = [&](const void* p, size_t n) { while (bin.size() % 4) bin.push_back(0); Json v = Json::object(); v.set("buffer", Json::number(0)); v.set("byteOffset", Json::number((double)bin.size())); v.set("byteLength", Json::number((double)n)); views.a.push_back(std::move(v)); bin.insert(bin.end(), (const uint8_t*)p, (const uint8_t*)p + n); return (double)(views.a.size() - 1); };
  size_t nv = M.P.size() / 3; float mn[3] = {INFINITY, INFINITY, INFINITY}, mx[3] = {-INFINITY, -INFINITY, -INFINITY};
  for (size_t i = 0; i < nv; i++) for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], M.P[i * 3 + k]); mx[k] = std::max(mx[k], M.P[i * 3 + k]); }
  auto acc = [&](double view, int ct, size_t count, const char* type) { Json a = Json::object(); a.set("bufferView", Json::number(view)); a.set("componentType", Json::number(ct)); a.set("count", Json::number((double)count)); a.set("type", Json::string(type)); return a; };
  Json ap = acc(push(M.P.data(), M.P.size() * 4), 5126, nv, "VEC3"); Json lo = Json::array(), hi = Json::array();
  for (int k = 0; k < 3; k++) { lo.a.push_back(Json::number(nv ? mn[k] : 0)); hi.a.push_back(Json::number(nv ? mx[k] : 0)); }
  ap.set("min", std::move(lo)); ap.set("max", std::move(hi)); accs.a.push_back(std::move(ap));
  accs.a.push_back(acc(push(M.N.data(), M.N.size() * 4), 5126, nv, "VEC3"));
  accs.a.push_back(acc(push(M.I.data(), M.I.size() * 4), 5125, M.I.size(), "SCALAR"));
  Json J = Json::object(); { Json a = Json::object(); a.set("version", Json::string("2.0")); a.set("generator", Json::string("Quanta nsub")); J.set("asset", std::move(a)); }
  J.set("scene", Json::number(0)); { Json s = Json::object(), n = Json::array(); n.a.push_back(Json::number(0)); s.set("nodes", std::move(n)); Json ss = Json::array(); ss.a.push_back(std::move(s)); J.set("scenes", std::move(ss)); }
  { Json n = Json::object(); n.set("name", Json::string(name)); n.set("mesh", Json::number(0)); if (extras) n.set("extras", *extras); Json ns = Json::array(); ns.a.push_back(std::move(n)); J.set("nodes", std::move(ns)); }
  { Json at = Json::object(); at.set("POSITION", Json::number(0)); at.set("NORMAL", Json::number(1)); Json pr = Json::object(); pr.set("attributes", std::move(at)); pr.set("indices", Json::number(2));
    Json prs = Json::array(); prs.a.push_back(std::move(pr)); Json m = Json::object(); m.set("primitives", std::move(prs)); Json ms = Json::array(); ms.a.push_back(std::move(m)); J.set("meshes", std::move(ms)); }
  J.set("accessors", std::move(accs)); J.set("bufferViews", std::move(views));
  { Json b = Json::object(); b.set("byteLength", Json::number((double)bin.size())); Json bs = Json::array(); bs.a.push_back(std::move(b)); J.set("buffers", std::move(bs)); }
  while (bin.size() % 4) bin.push_back(0);
  std::string js = J.dump(); while (js.size() % 4) js += ' ';
  std::vector<uint8_t> g; size_t total = 28 + js.size() + bin.size(); if (total > 0xFFFFFFFFu) fail("GLB больше 4 ГБ");
  g.reserve(total); w32(g, 0x46546C67); w32(g, 2); w32(g, (uint32_t)total); w32(g, (uint32_t)js.size()); w32(g, 0x4E4F534A); g.insert(g.end(), js.begin(), js.end());
  w32(g, (uint32_t)bin.size()); w32(g, 0x004E4942); g.insert(g.end(), bin.begin(), bin.end());
  return g;
}

// ---------------- сборка: ближайшая точка на исходнике ----------------
void closestOnTri(double px, double py, double pz, const float* a, const float* b, const float* c, double* o) {   // Эриксон
  double abx = (double)b[0] - a[0], aby = (double)b[1] - a[1], abz = (double)b[2] - a[2], acx = (double)c[0] - a[0], acy = (double)c[1] - a[1], acz = (double)c[2] - a[2];
  double apx = px - a[0], apy = py - a[1], apz = pz - a[2], d1 = abx * apx + aby * apy + abz * apz, d2 = acx * apx + acy * apy + acz * apz;
  if (d1 <= 0 && d2 <= 0) { o[0] = a[0]; o[1] = a[1]; o[2] = a[2]; return; }
  double bpx = px - b[0], bpy = py - b[1], bpz = pz - b[2], d3 = abx * bpx + aby * bpy + abz * bpz, d4 = acx * bpx + acy * bpy + acz * bpz;
  if (d3 >= 0 && d4 <= d3) { o[0] = b[0]; o[1] = b[1]; o[2] = b[2]; return; }
  double vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) { double v = d1 / (d1 - d3); o[0] = a[0] + abx * v; o[1] = a[1] + aby * v; o[2] = a[2] + abz * v; return; }
  double cpx = px - c[0], cpy = py - c[1], cpz = pz - c[2], d5 = abx * cpx + aby * cpy + abz * cpz, d6 = acx * cpx + acy * cpy + acz * cpz;
  if (d6 >= 0 && d5 <= d6) { o[0] = c[0]; o[1] = c[1]; o[2] = c[2]; return; }
  double vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) { double w = d2 / (d2 - d6); o[0] = a[0] + acx * w; o[1] = a[1] + acy * w; o[2] = a[2] + acz * w; return; }
  double va = d3 * d6 - d5 * d4;
  if (va <= 0 && (d4 - d3) >= 0 && (d5 - d6) >= 0) { double w = (d4 - d3) / ((d4 - d3) + (d5 - d6)); o[0] = b[0] + ((double)c[0] - b[0]) * w; o[1] = b[1] + ((double)c[1] - b[1]) * w; o[2] = b[2] + ((double)c[2] - b[2]) * w; return; }
  double den = 1 / (va + vb + vc), v = vb * den, w = vc * den;
  o[0] = a[0] + abx * v + acx * w; o[1] = a[1] + aby * v + acy * w; o[2] = a[2] + abz * v + acz * w;
}
struct Grid {   // равномерная сетка ячеек со списками треугольников; запрос — расширяющимися слоями ячеек
  const std::vector<float>* P = nullptr; const std::vector<uint32_t>* I = nullptr;
  double lo[3] = {0, 0, 0}, cs = 1; int dim[3] = {1, 1, 1}; std::vector<uint32_t> cell, list;
  size_t cid(int x, int y, int z) const { return ((size_t)z * dim[1] + y) * dim[0] + x; }
  void span(size_t t, int a[3], int b[3]) const {
    for (int k = 0; k < 3; k++) { double mn = INFINITY, mx = -INFINITY; for (int j = 0; j < 3; j++) { double v = (*P)[(size_t)(*I)[t * 3 + j] * 3 + k]; mn = std::min(mn, v); mx = std::max(mx, v); }
      a[k] = std::clamp((int)std::floor((mn - lo[k]) / cs), 0, dim[k] - 1); b[k] = std::clamp((int)std::floor((mx - lo[k]) / cs), 0, dim[k] - 1); }
  }
  void build(const std::vector<float>& P_, const std::vector<uint32_t>& I_, int G) {
    P = &P_; I = &I_; double hi[3] = {-INFINITY, -INFINITY, -INFINITY}; lo[0] = lo[1] = lo[2] = INFINITY;
    for (size_t i = 0; i < P_.size(); i += 3) for (int k = 0; k < 3; k++) { lo[k] = std::min(lo[k], (double)P_[i + k]); hi[k] = std::max(hi[k], (double)P_[i + k]); }
    cs = std::max({hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]}) / G + 1e-9;
    for (int k = 0; k < 3; k++) dim[k] = (int)std::floor((hi[k] - lo[k]) / cs) + 1;
    size_t nc = (size_t)dim[0] * dim[1] * dim[2], nt = I_.size() / 3; std::vector<uint64_t> cnt(nc + 1, 0);
    for (size_t t = 0; t < nt; t++) { int a[3], b[3]; span(t, a, b); for (int z = a[2]; z <= b[2]; z++) for (int y = a[1]; y <= b[1]; y++) for (int x = a[0]; x <= b[0]; x++) cnt[cid(x, y, z) + 1]++; }
    for (size_t i = 0; i < nc; i++) cnt[i + 1] += cnt[i];
    if (cnt[nc] > 0xFFFFFFF0ull) fail("исходник: слишком много треугольников в сетке поиска");
    cell.assign(cnt.begin(), cnt.end()); list.resize(cnt[nc]); std::vector<uint32_t> fill(cell.begin(), cell.end() - 1);
    for (size_t t = 0; t < nt; t++) { int a[3], b[3]; span(t, a, b); for (int z = a[2]; z <= b[2]; z++) for (int y = a[1]; y <= b[1]; y++) for (int x = a[0]; x <= b[0]; x++) list[fill[cid(x, y, z)]++] = (uint32_t)t; }
  }
  // квадрат расстояния до ближайшей точки поверхности, сама точка — в q
  double closest(double px, double py, double pz, double q[3], uint32_t* tri = nullptr) const {
    int ix = std::clamp((int)std::floor((px - lo[0]) / cs), 0, dim[0] - 1), iy = std::clamp((int)std::floor((py - lo[1]) / cs), 0, dim[1] - 1), iz = std::clamp((int)std::floor((pz - lo[2]) / cs), 0, dim[2] - 1);
    int rmax = std::max({ix, dim[0] - 1 - ix, iy, dim[1] - 1 - iy, iz, dim[2] - 1 - iz});
    double best = INFINITY; q[0] = px; q[1] = py; q[2] = pz; double o[3];
    auto visit = [&](int x, int y, int z) {
      size_t c = cid(x, y, z);
      for (uint32_t j = cell[c]; j < cell[c + 1]; j++) { size_t t = list[j]; const uint32_t* v = &(*I)[t * 3];
        closestOnTri(px, py, pz, &(*P)[(size_t)v[0] * 3], &(*P)[(size_t)v[1] * 3], &(*P)[(size_t)v[2] * 3], o);
        double dx = o[0] - px, dy = o[1] - py, dz = o[2] - pz, d = dx * dx + dy * dy + dz * dz; if (d < best) { best = d; q[0] = o[0]; q[1] = o[1]; q[2] = o[2]; if (tri) *tri = (uint32_t)t; } }
    };
    const double p[3] = {px, py, pz}; const int ic[3] = {ix, iy, iz};
    for (int r = 0; r <= rmax; r++) {   // слой r — ячейки на чебышёвском расстоянии r
      int z0 = std::max(0, iz - r), z1 = std::min(dim[2] - 1, iz + r), y0 = std::max(0, iy - r), y1 = std::min(dim[1] - 1, iy + r), x0 = std::max(0, ix - r), x1 = std::min(dim[0] - 1, ix + r);
      for (int z = z0; z <= z1; z++) for (int y = y0; y <= y1; y++) {
        if (std::abs(z - iz) == r || std::abs(y - iy) == r) { for (int x = x0; x <= x1; x++) visit(x, y, z); }
        else { if (ix - r >= 0) visit(ix - r, y, z); if (r > 0 && ix + r < dim[0]) visit(ix + r, y, z); }
      }
      // непросмотренные ячейки — за гранями куба слоёв 0..r: ближе, чем до ближайшей такой грани, в них ничего нет
      double dm = INFINITY;
      for (int k = 0; k < 3; k++) {
        if (ic[k] - r > 0) dm = std::min(dm, p[k] - (lo[k] + (ic[k] - r) * cs));
        if (ic[k] + r < dim[k] - 1) dm = std::min(dm, lo[k] + (ic[k] + r + 1) * cs - p[k]);
      }
      if (dm == INFINITY || best <= dm * dm) break;
    }
    return best;
  }
  // пересечение прямой m + t·d (|d| = 1) с поверхностью при |t| ≤ tmax: t ближайшего к m пересечения; false — пересечений нет
  bool ray(const double m[3], const double d[3], double tmax, double& tBest) const {
    double o[3]; for (int k = 0; k < 3; k++) o[k] = m[k] - d[k] * tmax;   // отрезок o + s·d, s ∈ [0, 2·tmax]
    double s0 = 0, s1 = 2 * tmax;
    for (int k = 0; k < 3; k++) {   // обрезка по ящику сетки
      double a = lo[k], b = lo[k] + dim[k] * cs;
      if (d[k] == 0) { if (o[k] < a || o[k] > b) return false; continue; }
      double ta = (a - o[k]) / d[k], tb = (b - o[k]) / d[k]; if (ta > tb) std::swap(ta, tb);
      s0 = std::max(s0, ta); s1 = std::min(s1, tb);
    }
    if (s0 > s1) return false;
    int c[3], st[3]; double tn[3], td[3];
    for (int k = 0; k < 3; k++) {
      c[k] = std::clamp((int)std::floor((o[k] + d[k] * s0 - lo[k]) / cs), 0, dim[k] - 1);
      if (d[k] > 0) { st[k] = 1; tn[k] = (lo[k] + (c[k] + 1) * cs - o[k]) / d[k]; td[k] = cs / d[k]; }
      else if (d[k] < 0) { st[k] = -1; tn[k] = (lo[k] + c[k] * cs - o[k]) / d[k]; td[k] = -cs / d[k]; }
      else { st[k] = 0; tn[k] = INFINITY; td[k] = INFINITY; }
    }
    bool hit = false; double best = INFINITY;
    for (;;) {
      size_t ci = cid(c[0], c[1], c[2]);
      for (uint32_t j = cell[ci]; j < cell[ci + 1]; j++) {   // Мёллер — Трумбор, без отсечения задних граней
        const uint32_t* v = &(*I)[(size_t)list[j] * 3]; const float *A = &(*P)[(size_t)v[0] * 3], *B = &(*P)[(size_t)v[1] * 3], *C = &(*P)[(size_t)v[2] * 3];
        double e1[3] = {(double)B[0] - A[0], (double)B[1] - A[1], (double)B[2] - A[2]}, e2[3] = {(double)C[0] - A[0], (double)C[1] - A[1], (double)C[2] - A[2]};
        double pv[3] = {d[1] * e2[2] - d[2] * e2[1], d[2] * e2[0] - d[0] * e2[2], d[0] * e2[1] - d[1] * e2[0]}, det = e1[0] * pv[0] + e1[1] * pv[1] + e1[2] * pv[2];
        if (std::fabs(det) < 1e-30) continue;
        double inv = 1 / det, tv[3] = {o[0] - A[0], o[1] - A[1], o[2] - A[2]}, u = (tv[0] * pv[0] + tv[1] * pv[1] + tv[2] * pv[2]) * inv;
        if (u < -1e-9 || u > 1 + 1e-9) continue;
        double qv[3] = {tv[1] * e1[2] - tv[2] * e1[1], tv[2] * e1[0] - tv[0] * e1[2], tv[0] * e1[1] - tv[1] * e1[0]}, w = (d[0] * qv[0] + d[1] * qv[1] + d[2] * qv[2]) * inv;
        if (w < -1e-9 || u + w > 1 + 1e-9) continue;
        double s = (e2[0] * qv[0] + e2[1] * qv[1] + e2[2] * qv[2]) * inv, t = s - tmax;
        if (s >= 0 && s <= 2 * tmax && std::fabs(t) < best) { best = std::fabs(t); tBest = t; hit = true; }
      }
      int k = tn[0] < tn[1] ? (tn[0] < tn[2] ? 0 : 2) : (tn[1] < tn[2] ? 1 : 2);
      if (tn[k] > s1) break;
      c[k] += st[k]; if (c[k] < 0 || c[k] >= dim[k]) break;
      tn[k] += td[k];
    }
    return hit;
  }
};
template <class Fn> void parallel(size_t n, int threads, Fn&& fn) {
  if (threads <= 0) { jobs::parallelFor(n, 256, fn); return; }   // по умолчанию — пул (все ядра); заданное число потоков — как раньше
  int nt = threads; nt = (int)std::max<size_t>(1, std::min<size_t>(nt, (n + 255) / 256));
  std::atomic<size_t> next{0}; const size_t chunk = 256;
  auto work = [&]() { for (;;) { size_t b = next.fetch_add(chunk); if (b >= n) break; fn(b, std::min(n, b + chunk)); } };
  std::vector<std::thread> th; for (int i = 1; i < nt; i++) th.emplace_back(work); work(); for (auto& t : th) t.join();
}
double err97(const MeshF& M, const Grid& g, int threads) {   // 97-й процентиль расстояния от центров треугольников до исходника
  size_t nt = M.I.size() / 3, step = std::max<size_t>(1, nt / 6000), ns = (nt + step - 1) / step; std::vector<double> ds(ns);
  parallel(ns, threads, [&](size_t b, size_t e) { for (size_t s = b; s < e; s++) { size_t t = s * step; double c[3] = {0, 0, 0}, q[3];
    for (int j = 0; j < 3; j++) for (int k = 0; k < 3; k++) c[k] += M.P[(size_t)M.I[t * 3 + j] * 3 + k] / 3.0;
    ds[s] = std::sqrt(g.closest(c[0], c[1], c[2], q)); } });
  if (ds.empty()) return 0;
  std::sort(ds.begin(), ds.end()); return ds[std::min(ds.size() - 1, (size_t)std::floor(ds.size() * .97))];
}
inline uint32_t pk10(double x) { return (uint32_t)((int)jsRound(std::clamp(x, -1.0, 1.0) * 511) & 1023); }
inline double sx10(uint32_t v) { int32_t s = (int32_t)(v << 22) >> 22; return s / 511.0; }

// ---------------- исходник ----------------
cgltf_result qRead(const cgltf_memory_options*, const cgltf_file_options*, const char* path, cgltf_size* size, void** data) {
  std::vector<uint8_t> b; if (!fs::readBytes(path, b)) return cgltf_result_file_not_found;
  void* p = malloc(b.size() ? b.size() : 1); if (!p) return cgltf_result_out_of_memory; if (!b.empty()) memcpy(p, b.data(), b.size()); *size = b.size(); *data = p; return cgltf_result_success;
}
void qRelease(const cgltf_memory_options*, const cgltf_file_options*, void* data, cgltf_size) { free(data); }
void loadSource(const std::string& path, std::vector<float>& P, std::vector<uint32_t>& I) {
  std::vector<uint8_t> bytes; if (!fs::readBytes(path, bytes)) fail("нет файла " + path);
  if (fs::ext(path) == ".vzm" || ((bytes.size() < 4 || std::memcmp(bytes.data(), "glTF", 4)) && vzm::isVzm(bytes.data(), bytes.size()))) {
    std::vector<uint8_t> g; std::string err; if (!vzm::toGlb(bytes.data(), bytes.size(), g, err, false)) fail("VZM: " + err); bytes.swap(g);
  }
  cgltf_options opt{}; opt.file.read = qRead; opt.file.release = qRelease; cgltf_data* d = nullptr;
  if (cgltf_parse(&opt, bytes.data(), bytes.size(), &d) != cgltf_result_success) fail("glTF не читается: " + path);
  struct Free { cgltf_data* d; ~Free() { cgltf_free(d); } } guard{d};
  if (cgltf_load_buffers(&opt, d, path.c_str()) != cgltf_result_success) fail("glTF: нет буферов " + path);
  for (size_t ni = 0; ni < d->nodes_count; ni++) {
    cgltf_node* n = &d->nodes[ni]; if (!n->mesh) continue; float m[16]; cgltf_node_transform_world(n, m);
    for (size_t pi = 0; pi < n->mesh->primitives_count; pi++) {
      cgltf_primitive& pr = n->mesh->primitives[pi]; if (pr.type != cgltf_primitive_type_triangles) continue;
      const cgltf_accessor* ap = nullptr; for (size_t a = 0; a < pr.attributes_count; a++) if (pr.attributes[a].type == cgltf_attribute_type_position) ap = pr.attributes[a].data;
      if (!ap || !gltfAccessorOK(ap) || (pr.indices && !gltfAccessorOK(pr.indices))) continue;
      size_t base = P.size() / 3, nv = ap->count, ni2 = pr.indices ? pr.indices->count : nv;
      for (size_t v = 0; v < nv; v++) { float f[3] = {0, 0, 0}; cgltf_accessor_read_float(ap, v, f, 3);
        for (int k = 0; k < 3; k++) P.push_back(m[k] * f[0] + m[4 + k] * f[1] + m[8 + k] * f[2] + m[12 + k]); }
      for (size_t k = 0; k + 2 < ni2; k += 3) { uint32_t t[3]; bool ok = true;
        for (int j = 0; j < 3; j++) { size_t x = pr.indices ? cgltf_accessor_read_index(pr.indices, k + j) : k + j; if (x >= nv) ok = false; t[j] = (uint32_t)(base + x); }
        if (ok) for (int j = 0; j < 3; j++) I.push_back(t[j]); }
    }
  }
  if (I.empty()) fail("в модели нет треугольников");
  if (P.size() / 3 > 0xFFFFFFF0u) fail("слишком много вершин");
}
struct PosKey { uint32_t x, y, z; bool operator==(const PosKey& o) const { return x == o.x && y == o.y && z == o.z; } };
struct PosHash { size_t operator()(const PosKey& k) const { uint64_t h = (uint64_t)k.x * 0x9E3779B97F4A7C15ull ^ ((uint64_t)k.y * 0xC2B2AE3D27D4EB4Full + k.z); h ^= h >> 31; h *= 0xff51afd7ed558ccdull; return (size_t)(h ^ (h >> 33)); } };
// исходник: склейка по позиции, нормировка (высота 1, основание y = 0, по центру XZ; плоская модель — по наибольшему размеру), нормали
void loadNormalized(const std::string& path, MeshF& H) {
  std::vector<float> SP; std::vector<uint32_t> SI; loadSource(path, SP, SI);
  size_t nv0 = SP.size() / 3; std::vector<uint32_t> remap(nv0);
  { std::unordered_map<PosKey, uint32_t, PosHash> mp; mp.reserve(nv0);
    for (size_t v = 0; v < nv0; v++) { PosKey k; float f[3] = {SP[v * 3] + 0.f, SP[v * 3 + 1] + 0.f, SP[v * 3 + 2] + 0.f}; std::memcpy(&k, f, 12); remap[v] = mp.emplace(k, (uint32_t)v).first->second; } }
  { std::vector<uint32_t> nw(nv0, NONE); H.I.resize(SI.size());
    for (size_t i = 0; i < SI.size(); i++) { uint32_t v = remap[SI[i]]; if (nw[v] == NONE) { nw[v] = (uint32_t)(H.P.size() / 3); for (int k = 0; k < 3; k++) H.P.push_back(SP[(size_t)v * 3 + k]); } H.I[i] = nw[v]; } }
  double mn[3] = {INFINITY, INFINITY, INFINITY}, mx[3] = {-INFINITY, -INFINITY, -INFINITY};
  for (size_t i = 0; i < H.P.size(); i += 3) for (int k = 0; k < 3; k++) { mn[k] = std::min(mn[k], (double)H.P[i + k]); mx[k] = std::max(mx[k], (double)H.P[i + k]); }
  double Hh = mx[1] - mn[1], ext = std::max({mx[0] - mn[0], mx[1] - mn[1], mx[2] - mn[2]}); if (!(ext > 0) || !std::isfinite(ext)) fail("у модели нулевой размер");
  if (!(Hh > ext * 1e-6)) Hh = ext;
  double cx = (mn[0] + mx[0]) / 2, cz = (mn[2] + mx[2]) / 2;
  for (size_t i = 0; i < H.P.size(); i += 3) { H.P[i] = (float)((H.P[i] - cx) / Hh); H.P[i + 1] = (float)((H.P[i + 1] - mn[1]) / Hh); H.P[i + 2] = (float)((H.P[i + 2] - cz) / Hh); }
  vertexNormals(H.P, H.I, H.N);
}

// нормаль исходника в точке q его треугольника t: нормали вершин по барицентрическим координатам
void srcNormal(const MeshF& H, uint32_t t, const double q[3], double n[3]) {
  const uint32_t* v = &H.I[(size_t)t * 3]; const float *A = &H.P[(size_t)v[0] * 3], *B = &H.P[(size_t)v[1] * 3], *C = &H.P[(size_t)v[2] * 3];
  double e0[3] = {(double)B[0] - A[0], (double)B[1] - A[1], (double)B[2] - A[2]}, e1[3] = {(double)C[0] - A[0], (double)C[1] - A[1], (double)C[2] - A[2]}, e2[3] = {q[0] - A[0], q[1] - A[1], q[2] - A[2]};
  double d00 = e0[0] * e0[0] + e0[1] * e0[1] + e0[2] * e0[2], d01 = e0[0] * e1[0] + e0[1] * e1[1] + e0[2] * e1[2], d11 = e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2];
  double d20 = e2[0] * e0[0] + e2[1] * e0[1] + e2[2] * e0[2], d21 = e2[0] * e1[0] + e2[1] * e1[1] + e2[2] * e1[2], den = d00 * d11 - d01 * d01;
  double b1 = den != 0 ? (d11 * d20 - d01 * d21) / den : 1.0 / 3, b2 = den != 0 ? (d00 * d21 - d01 * d20) / den : 1.0 / 3, b0 = 1 - b1 - b2;
  for (int k = 0; k < 3; k++) n[k] = b0 * H.N[(size_t)v[0] * 3 + k] + b1 * H.N[(size_t)v[1] * 3 + k] + b2 * H.N[(size_t)v[2] * 3 + k];
  double l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); if (l > 0) for (int k = 0; k < 3; k++) n[k] /= l;
}

// разбор .nsub: база, затем уровни (не больше level; level < 0 — все). each(l, cur) — после базы (l = 0) и после каждого уровня.
struct Decoded { MeshF cur; size_t nl = 0, done = 0; std::string note; };
template <class Fn> void decode(const uint8_t* p, size_t n, int level, Decoded& D, Fn&& each) {
  std::vector<uint8_t> raw = gunzip(p, n);
  if (raw.size() < 8 || r32(raw.data()) != MAGIC) fail("это не .nsub");
  size_t ml = r32(raw.data() + 4); if (ml > raw.size() - 8) fail(".nsub: обрезан");
  size_t me = 8 + ml; while (me > 8 && (raw[me - 1] == 0 || raw[me - 1] == ' ')) me--;
  Json meta; std::string jerr; if (!Json::parse((const char*)raw.data() + 8, me - 8, meta, &jerr) || !meta.isObj()) fail(".nsub: meta — " + jerr);
  auto num = [&](const Json* j, const char* what, double lo, double hi) { if (!j || !j->isNum() || !(j->n >= lo && j->n <= hi) || j->n != std::floor(j->n)) fail(std::string(".nsub: неверное поле ") + what); return j->n; };
  uint32_t nV = (uint32_t)num(meta.get("nV"), "nV", 1, 1 << 26), nT = (uint32_t)num(meta.get("nT"), "nT", 1, 1 << 26);
  const Json* box = meta.get("box"); double bmn[3], bmx[3];
  if (!box || !box->isArr() || box->a.size() != 2) fail(".nsub: нет box");
  for (int s = 0; s < 2; s++) { const Json& b = box->a[s]; if (!b.isArr() || b.a.size() != 3) fail(".nsub: box"); for (int k = 0; k < 3; k++) { if (!b.a[k].isNum()) fail(".nsub: box"); (s ? bmx : bmn)[k] = b.a[k].n; } }
  size_t o = 8 + ml, need = (size_t)nV * 6 + (size_t)nV * 4 + (size_t)nT * 12; if (need > raw.size() - o) fail(".nsub: обрезана база");
  MeshF& cur = D.cur; cur.P.resize((size_t)nV * 3); cur.N.resize((size_t)nV * 3); cur.I.resize((size_t)nT * 3);
  for (size_t j = 0; j < (size_t)nV * 3; j++) { int k = (int)(j % 3); cur.P[j] = (float)(bmn[k] + r16(&raw[o + j * 2]) * ((bmx[k] - bmn[k]) / 65535)); }
  o += (size_t)nV * 6;
  for (uint32_t i = 0; i < nV; i++) { uint32_t u = r32(&raw[o + (size_t)i * 4]); double x = sx10(u), y = sx10(u >> 10), z = sx10(u >> 20), l = std::sqrt(x * x + y * y + z * z); if (!(l > 0)) l = 1;
    cur.N[i * 3] = (float)(x / l); cur.N[i * 3 + 1] = (float)(y / l); cur.N[i * 3 + 2] = (float)(z / l); }
  o += (size_t)nV * 4;
  for (size_t j = 0; j < (size_t)nT * 3; j++) { cur.I[j] = r32(&raw[o + j * 4]); if (cur.I[j] >= nV) fail(".nsub: индекс вне вершин"); }
  o += (size_t)nT * 12;
  const Json* lv = meta.get("levels"); D.nl = lv && lv->isArr() ? lv->a.size() : 0; size_t want = level < 0 ? D.nl : std::min(D.nl, (size_t)level);
  const Json* ver = meta.get("ver"); const Json* sch = meta.get("scheme");
  bool ours = ver && ver->isNum() && ver->n == 2 && sch && sch->isStr() && sch->s == SCHEME;
  if (want > 0 && !ours) { D.note = "уровни уточнения пропущены: файл собран другим сборщиком (старый nsub.js) — показана база; пересоберите: Quanta --nsub-build"; want = 0; }
  each((size_t)0, (const MeshF&)cur);
  for (size_t l = 0; l < want; l++) {
    const Json& L = lv->a[l]; if (!L.isObj()) { D.note = "испорчено описание уровня"; break; }
    uint32_t nE = (uint32_t)num(L.get("nEdges"), "nEdges", 0, 4294967295.0), nS = (uint32_t)num(L.get("nSplit"), "nSplit", 0, 4294967295.0); const Json* sc = L.get("scale");
    if (!sc || !sc->isNum() || !std::isfinite(sc->n)) { D.note = "испорчено описание уровня"; break; }
    size_t fb = ((size_t)nE + 7) >> 3; if (fb + nS > raw.size() - o) { D.note = fmt("уровень %zu обрезан", l + 1); break; }
    if (cur.P.size() / 3 + nS > ((size_t)1 << 27) || cur.I.size() / 3 + (size_t)nS * 3 > ((size_t)1 << 28)) { D.note = "дальше слишком много треугольников"; break; }
    Edges E = edges(cur.I); if (E.n != nE) { D.note = fmt("уровень %zu: рёбер %u, в файле %u — файл не от этой схемы", l + 1, E.n, nE); break; }
    const uint8_t* fl = &raw[o]; uint32_t cnt = 0; for (uint32_t e = 0; e < nE; e++) cnt += bitAt(fl, e); if (cnt != nS) { D.note = fmt("уровень %zu испорчен", l + 1); break; }
    std::vector<double> F; faceNormals(cur.P, cur.I, F); const Json* ih = L.get("ih");
    MeshF prev; if (ih) prev = cur;   // на случай расхождения — откат к предыдущему уровню
    refine(cur, E, F, fl, (const int8_t*)&raw[o + fb], nS, sc->n);
    if (ih && (!ih->isNum() || ih->n != (double)indexHash(cur.I))) {
      cur = std::move(prev); D.note = fmt("уровень %zu не сошёлся со сборщиком (другая версия схемы или расхождение вычислений) — показан уровень %zu", l + 1, l); break;
    }
    vertexNormals(cur.P, cur.I, cur.N);
    o += fb + nS; o += (4 - (fb + nS) % 4) % 4; if (o > raw.size()) o = raw.size(); D.done++;
    each(D.done, (const MeshF&)cur);
  }
}

}  // namespace

bool isNsub(const uint8_t* p, size_t n) {
  if (n >= 4 && r32(p) == MAGIC) return true;
  if (n < 18 || p[0] != 0x1f || p[1] != 0x8b) return false;
  try { std::vector<uint8_t> v = gunzip(p, n); return v.size() >= 4 && r32(v.data()) == MAGIC; } catch (...) { return false; }   // gzip без распаковки не проверить: зовите только для файлов без расширения
}

bool build(const std::string& srcPath, std::vector<uint8_t>& out, const BuildOpt& o, std::string& err, std::string* report) {
  try {
    auto say = [&](const std::string& s) { if (report) *report += s + "\n"; };
    const int TH = o.threads; const double EPS = o.eps;
    // 1. исходник: склейка по позиции, нормировка (высота 1, основание y = 0, по центру XZ)
    MeshF H; loadNormalized(srcPath, H);
    size_t srcTris = H.I.size() / 3;
    say(fmt("исходник: вершин %zu треугольников %zu", H.P.size() / 3, srcTris));
    // 2. сетка поиска ближайшей точки
    Grid grid; grid.build(H.P, H.I, 112);
    // 3. база: упрощение (meshoptimizer, как у JS-сборщика); вершины базы — подмножество вершин исходника
    std::vector<uint32_t> bi(H.I.size()); float serr = 0;
    size_t bn = meshopt_simplify(bi.data(), H.I.data(), H.I.size(), H.P.data(), H.P.size() / 3, 12, (size_t)std::max(1, o.baseTris) * 3, 1.0f, 0, &serr);
    bi.resize(bn); if (bi.empty()) fail("упрощение дало пустую сетку");
    std::vector<float> bp, bnrm; std::vector<uint32_t> BI(bi.size());
    { std::vector<uint32_t> used(H.P.size() / 3, NONE); uint32_t u = 0;
      for (size_t i = 0; i < bi.size(); i++) { uint32_t v = bi[i]; if (used[v] == NONE) { used[v] = u++; for (int k = 0; k < 3; k++) { bp.push_back(H.P[(size_t)v * 3 + k]); bnrm.push_back(H.N[(size_t)v * 3 + k]); } } BI[i] = used[v]; } }
    uint32_t nVb = (uint32_t)(bp.size() / 3);
    say(fmt("база: вершин %u треугольников %zu", nVb, BI.size() / 3));
    // позиции базы — 16 бит по её ящику; дальше всё считается по округлённым, как в движке
    double bmn[3] = {INFINITY, INFINITY, INFINITY}, bmx[3] = {-INFINITY, -INFINITY, -INFINITY};
    for (size_t i = 0; i < bp.size(); i += 3) for (int k = 0; k < 3; k++) { bmn[k] = std::min(bmn[k], (double)bp[i + k]); bmx[k] = std::max(bmx[k], (double)bp[i + k]); }
    std::vector<uint16_t> q16((size_t)nVb * 3); std::vector<uint32_t> N0u(nVb); MeshF cur; cur.P.resize((size_t)nVb * 3); cur.N.resize((size_t)nVb * 3); cur.I = BI;
    for (uint32_t i = 0; i < nVb; i++) {
      for (int k = 0; k < 3; k++) { size_t j = (size_t)i * 3 + k; q16[j] = (uint16_t)jsRound((bp[j] - bmn[k]) / std::max(bmx[k] - bmn[k], 1e-9) * 65535); cur.P[j] = (float)(bmn[k] + q16[j] * ((bmx[k] - bmn[k]) / 65535)); }
      N0u[i] = pk10(bnrm[i * 3]) | pk10(bnrm[i * 3 + 1]) << 10 | pk10(bnrm[i * 3 + 2]) << 20;
      double x = sx10(N0u[i]), y = sx10(N0u[i] >> 10), z = sx10(N0u[i] >> 20), l = std::sqrt(x * x + y * y + z * z); if (!(l > 0)) l = 1;
      cur.N[i * 3] = (float)(x / l); cur.N[i * 3 + 1] = (float)(y / l); cur.N[i * 3 + 2] = (float)(z / l);
    }
    double baseErr = err97(cur, grid, TH); say(fmt("ошибка базы (97-й процентиль) %.2e", baseErr));
    // 4. уровни. Остаток ребра — путь от середины до поверхности исходника вдоль направления смещения: луч в обе стороны
    //    в окне 3·h (h — расстояние до ближайшей точки), так новая вершина ложится на поверхность. Луч не попал
    //    (поверхность почти вдоль направления) — проекция ближайшей точки на направление, как у JS-сборщика.
    struct Lv { uint32_t nEdges, nSplit, ih; double scale, err; size_t tris; std::vector<uint8_t> flags; std::vector<int8_t> res; };
    std::vector<Lv> levels; size_t tris = BI.size() / 3;
    for (int l = 1; l <= o.levels; l++) {
      Edges E = edges(cur.I); std::vector<double> F; faceNormals(cur.P, cur.I, F); size_t nt = cur.I.size() / 3;
      std::vector<double> T(E.n); std::vector<float> len(E.n); std::vector<uint8_t> flag(E.n, 0);
      parallel(E.n, TH, [&](size_t b, size_t e) { for (size_t i = b; i < e; i++) {
        len[i] = (float)std::sqrt(d2(&cur.P[(size_t)E.a[i] * 3], &cur.P[(size_t)E.b[i] * 3]));
        double m[6], q[3], tr; midpoint(cur, F, E, (uint32_t)i, m); double h2 = grid.closest(m[0], m[1], m[2], q);
        if (h2 > 1e-18 && grid.ray(m, m + 3, 3 * std::sqrt(h2) + 1e-7, tr)) T[i] = tr;
        else T[i] = (q[0] - m[0]) * m[3] + (q[1] - m[1]) * m[4] + (q[2] - m[2]) * m[5];
        if (std::fabs(T[i]) > EPS) flag[i] = 1; } });
      // внутри треугольника бывает деталь, которой нет на рёбрах: тогда делим его самое длинное ребро
      std::vector<float> cerr(nt, 0.f);
      parallel(nt, TH, [&](size_t b, size_t e) { for (size_t t = b; t < e; t++) { const uint32_t* te = &E.te[t * 3]; if (flag[te[0]] || flag[te[1]] || flag[te[2]]) continue;
        double c[3] = {0, 0, 0}, q[3]; for (int k = 0; k < 3; k++) c[k] = ((double)cur.P[(size_t)cur.I[t * 3] * 3 + k] + cur.P[(size_t)cur.I[t * 3 + 1] * 3 + k] + cur.P[(size_t)cur.I[t * 3 + 2] * 3 + k]) / 3;
        cerr[t] = (float)std::sqrt(grid.closest(c[0], c[1], c[2], q)); } });
      size_t extra = 0;
      for (size_t t = 0; t < nt; t++) { const uint32_t* te = &E.te[t * 3]; if (flag[te[0]] || flag[te[1]] || flag[te[2]]) continue;
        if (cerr[t] > EPS * 1.6) { uint32_t be = te[0]; for (int j = 1; j < 3; j++) if (len[te[j]] > len[be]) be = te[j]; flag[be] = 1; extra++; } }
      uint32_t nS = 0; double sc = 0; for (uint32_t e = 0; e < E.n; e++) if (flag[e]) { nS++; sc = std::max(sc, std::fabs(T[e])); }
      if (!nS) break;
      sc = std::max(sc, 1e-9);
      Lv lv; lv.nEdges = E.n; lv.nSplit = nS; lv.scale = sc; lv.flags.assign((E.n + 7) >> 3, 0); lv.res.reserve(nS);
      for (uint32_t e = 0; e < E.n; e++) if (flag[e]) { lv.flags[e >> 3] |= (uint8_t)(1 << (e & 7)); lv.res.push_back((int8_t)std::clamp(jsRound(T[e] / sc * 127), -127.0, 127.0)); }
      refine(cur, E, F, lv.flags.data(), lv.res.data(), nS, sc); vertexNormals(cur.P, cur.I, cur.N); tris = cur.I.size() / 3;
      lv.err = err97(cur, grid, TH); lv.tris = tris; lv.ih = indexHash(cur.I);
      say(fmt("уровень %d рёбер %u делим %u (+%zu по центру) треугольников %zu ошибка %.2e масштаб остатка %.2e", l, E.n, nS, extra, tris, lv.err, sc));
      levels.push_back(std::move(lv));
      if (tris > ((size_t)1 << 26)) { say("дальше не делю: слишком много треугольников"); break; }
    }
    // 5. файл
    Json meta = Json::object(); meta.set("ver", Json::number(2)); meta.set("scheme", Json::string(SCHEME)); meta.set("crease", Json::number(CREASE_COS));
    meta.set("nV", Json::number(nVb)); meta.set("nT", Json::number((double)(BI.size() / 3)));
    { Json b = Json::array(), a0 = Json::array(), a1 = Json::array(); for (int k = 0; k < 3; k++) { a0.a.push_back(Json::number(bmn[k])); a1.a.push_back(Json::number(bmx[k])); } b.a.push_back(std::move(a0)); b.a.push_back(std::move(a1)); meta.set("box", std::move(b)); }
    meta.set("baseErr", Json::number(baseErr));
    { Json ls = Json::array(); for (auto& l : levels) { Json j = Json::object(); j.set("nEdges", Json::number(l.nEdges)); j.set("nSplit", Json::number(l.nSplit)); j.set("scale", Json::number(l.scale)); j.set("err", Json::number(l.err)); j.set("tris", Json::number((double)l.tris)); j.set("ih", Json::number(l.ih)); ls.a.push_back(std::move(j)); } meta.set("levels", std::move(ls)); }
    meta.set("baseTris", Json::number((double)(BI.size() / 3))); meta.set("finalTris", Json::number((double)tris)); meta.set("srcTris", Json::number((double)srcTris)); meta.set("eps", Json::number(EPS));
    std::string ms = meta.dump(); size_t pad = (4 - ms.size() % 4) % 4;
    std::vector<uint8_t> bin; w32(bin, MAGIC); w32(bin, (uint32_t)(ms.size() + pad)); bin.insert(bin.end(), ms.begin(), ms.end()); bin.insert(bin.end(), pad, 0);
    for (uint16_t v : q16) { bin.push_back((uint8_t)v); bin.push_back((uint8_t)(v >> 8)); }
    for (uint32_t v : N0u) w32(bin, v);
    for (uint32_t v : BI) w32(bin, v);
    for (auto& l : levels) { bin.insert(bin.end(), l.flags.begin(), l.flags.end()); for (int8_t r : l.res) bin.push_back((uint8_t)r); size_t sz = l.flags.size() + l.res.size(); bin.insert(bin.end(), (4 - sz % 4) % 4, 0); }
    out = gzip(bin);
    say(fmt("сырой размер %zu КБ, gzip %zu КБ", bin.size() / 1024, out.size() / 1024));
    return true;
  } catch (const std::bad_alloc&) { err = "не хватило памяти"; }
  catch (const std::exception& e) { err = e.what(); }
  return false;
}

bool toGlb(const uint8_t* p, size_t n, std::vector<uint8_t>& glb, std::string& err, int level, std::string* info) {
  try {
    Decoded D; decode(p, n, level, D, [](size_t, const MeshF&) {});
    Json ex = Json::object(); ex.set("nsubLevel", Json::number((double)D.done)); ex.set("nsubLevels", Json::number((double)D.nl));
    glb = meshGlb(splitCreases(D.cur), "nsub", &ex);
    if (info) *info = fmt("уровень %zu из %zu, вершин %zu, треугольников %zu", D.done, D.nl, D.cur.P.size() / 3, D.cur.I.size() / 3) + (D.note.empty() ? "" : "; " + D.note);
    return true;
  } catch (const std::bad_alloc&) { err = "не хватило памяти"; }
  catch (const std::exception& e) { err = e.what(); }
  return false;
}

bool check(const std::string& srcPath, const uint8_t* p, size_t n, std::string& report, std::string& err, int threads) {
  try {
    MeshF H; loadNormalized(srcPath, H); Grid gs; gs.build(H.P, H.I, 112);
    auto stat = [](std::vector<double>& d) {
      if (d.empty()) return std::string("—");
      std::sort(d.begin(), d.end()); double s = 0; for (double x : d) s += x;
      return fmt("среднее %.2e  97%% %.2e  макс %.2e", s / d.size(), d[std::min(d.size() - 1, (size_t)(d.size() * .97))], d.back());
    };
    const size_t LIM = 400000;   // точек на замер не больше: берётся равномерная выборка
    report += fmt("исходник: треугольников %zu; расстояния — в долях высоты модели\n", H.I.size() / 3);
    Decoded D;
    decode(p, n, -1, D, [&](size_t l, const MeshF& M) {
      size_t nv = M.P.size() / 3, nt = M.I.size() / 3;
      // 1) вершины → исходник; 2) поверхность (центры треугольников и середины рёбер) → исходник; 3) вершины исходника → уровень (пропущенные детали)
      size_t sv = std::max<size_t>(1, nv / LIM), st = std::max<size_t>(1, nt / (LIM / 4));
      std::vector<double> dv((nv + sv - 1) / sv), ds(((nt + st - 1) / st) * 4);
      parallel(dv.size(), threads, [&](size_t b, size_t e) { for (size_t i = b; i < e; i++) { const float* v = &M.P[i * sv * 3]; double q[3]; dv[i] = std::sqrt(gs.closest(v[0], v[1], v[2], q)); } });
      parallel(ds.size() / 4, threads, [&](size_t b, size_t e) { for (size_t i = b; i < e; i++) { const uint32_t* t = &M.I[i * st * 3]; const float *A = &M.P[(size_t)t[0] * 3], *B = &M.P[(size_t)t[1] * 3], *C = &M.P[(size_t)t[2] * 3]; double q[3];
        ds[i * 4] = std::sqrt(gs.closest(((double)A[0] + B[0] + C[0]) / 3, ((double)A[1] + B[1] + C[1]) / 3, ((double)A[2] + B[2] + C[2]) / 3, q));
        ds[i * 4 + 1] = std::sqrt(gs.closest(((double)A[0] + B[0]) / 2, ((double)A[1] + B[1]) / 2, ((double)A[2] + B[2]) / 2, q));
        ds[i * 4 + 2] = std::sqrt(gs.closest(((double)B[0] + C[0]) / 2, ((double)B[1] + C[1]) / 2, ((double)B[2] + C[2]) / 2, q));
        ds[i * 4 + 3] = std::sqrt(gs.closest(((double)C[0] + A[0]) / 2, ((double)C[1] + A[1]) / 2, ((double)C[2] + A[2]) / 2, q)); } });
      Grid gm; gm.build(M.P, M.I, 112); size_t hv = H.P.size() / 3, sh = std::max<size_t>(1, hv / LIM); std::vector<double> dr((hv + sh - 1) / sh);
      parallel(dr.size(), threads, [&](size_t b, size_t e) { for (size_t i = b; i < e; i++) { const float* v = &H.P[i * sh * 3]; double q[3]; dr[i] = std::sqrt(gm.closest(v[0], v[1], v[2], q)); } });
      // нормали: для точек исходника (равномерно по его поверхности) — угол между его нормалью и нормалью уровня в ближайшей точке
      // (сглаженной по барицентрическим и плоской нормалью треугольника); вывернутые — плоская нормаль смотрит против исходника
      std::vector<double> na(dr.size()), nf(dr.size()); std::atomic<size_t> flip{0};
      parallel(dr.size(), threads, [&](size_t b, size_t e) { size_t fc = 0; for (size_t i = b; i < e; i++) { const float* v = &H.P[i * sh * 3]; const float* sn = &H.N[i * sh * 3]; double q[3]; uint32_t t = 0;
        gm.closest(v[0], v[1], v[2], q, &t); double ln[3]; srcNormal(M, t, q, ln);
        na[i] = std::acos(std::clamp(sn[0] * ln[0] + sn[1] * ln[1] + sn[2] * ln[2], -1.0, 1.0)) * 57.29577951308232;
        const uint32_t* tv = &M.I[(size_t)t * 3]; const float *A = &M.P[(size_t)tv[0] * 3], *B = &M.P[(size_t)tv[1] * 3], *C = &M.P[(size_t)tv[2] * 3];
        double ux = (double)B[0] - A[0], uy = (double)B[1] - A[1], uz = (double)B[2] - A[2], vx = (double)C[0] - A[0], vy = (double)C[1] - A[1], vz = (double)C[2] - A[2];
        double fn[3] = {uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx}, fl = std::sqrt(fn[0] * fn[0] + fn[1] * fn[1] + fn[2] * fn[2]); if (!(fl > 0)) fl = 1;
        double c = (fn[0] * sn[0] + fn[1] * sn[1] + fn[2] * sn[2]) / fl; nf[i] = std::acos(std::clamp(c, -1.0, 1.0)) * 57.29577951308232; if (c < 0) fc++; } flip += fc; });
      // узкие треугольники (наименьший угол меньше 10°)
      std::atomic<size_t> thin{0};
      parallel(nt, threads, [&](size_t b, size_t e) { size_t c = 0; for (size_t t = b; t < e; t++) { double L[3];
        for (int j = 0; j < 3; j++) { const float *a = &M.P[(size_t)M.I[t * 3 + j] * 3], *bb = &M.P[(size_t)M.I[t * 3 + (j + 1) % 3] * 3]; double x = (double)a[0] - bb[0], y = (double)a[1] - bb[1], z = (double)a[2] - bb[2]; L[j] = x * x + y * y + z * z; }
        std::sort(L, L + 3); double cs = (L[1] + L[2] - L[0]) / (2 * std::sqrt(L[1] * L[2]) + 1e-300); if (!(cs < 0.98480775301)) c++; } thin += c; });
      auto ang = [](std::vector<double>& a) { std::sort(a.begin(), a.end()); double s = 0; for (double x : a) s += x;
        return a.empty() ? std::string("—") : fmt("среднее %.2f°  медиана %.2f°  97%% %.1f°", s / a.size(), a[a.size() / 2], a[std::min(a.size() - 1, (size_t)(a.size() * .97))]); };
      report += fmt("уровень %zu: вершин %zu треугольников %zu (узких <10°: %.1f%%, вывернутых: %.2f%% площади)\n  вершины → исходник:    %s\n  поверхность → исходник: %s\n  исходник → уровень:     %s\n  нормали сглаженные:     %s\n  нормали плоские:        %s\n",
                    l, nv, nt, 100.0 * thin / std::max<size_t>(1, nt), 100.0 * flip / std::max<size_t>(1, dr.size()), stat(dv).c_str(), stat(ds).c_str(), stat(dr).c_str(), ang(na).c_str(), ang(nf).c_str());
    });
    if (!D.note.empty()) report += D.note + "\n";
    return true;
  } catch (const std::bad_alloc&) { err = "не хватило памяти"; }
  catch (const std::exception& e) { err = e.what(); }
  return false;
}
}  // namespace nsub
