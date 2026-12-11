// Quanta: декодер .vzm — перенос vzm-decoder.js (Volnorez) на C++.
// Арифметика повторяет JS побитово (те же типы: Int32Array/Float32Array/Uint8ClampedArray, Math.round, Math.hypot V8,
// таблица косинусов V8), поэтому результат совпадает с JS-декодером байт в байт
// (сверено с vzm-decoder.js на наборе файлов со всеми видами потоков и картинок: JSON, буферы и пиксели — побайтно).
// Файл собирается с -ffp-contract=off (без слияния a*b+c в FMA — иначе последние биты разошлись бы с JS).
#include "vzm.h"
#include "../core/json.h"
#include <stb_image.h>
#include <stb_image_write.h>
#include <simplewebp.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <stdexcept>
#include <thread>

namespace vzm {
namespace {

struct Fail : std::runtime_error { using std::runtime_error::runtime_error; };
[[noreturn]] void fail(const std::string& m) { throw Fail(m); }

const size_t MAXPIX = (size_t)1 << 28;    // картинка до 16384×16384
const int64_t MAXCOUNT = (int64_t)1 << 27;   // элементов в аксессоре

inline uint16_t r16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
inline uint32_t r32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
inline float rf32(const uint8_t* p) { uint32_t u = r32(p); float f; std::memcpy(&f, &u, 4); return f; }
inline void w32(std::vector<uint8_t>& v, uint32_t x) { for (int i = 0; i < 4; i++) v.push_back((uint8_t)(x >> (8 * i))); }

// ---- арифметика как в JS ----
inline int32_t toI32(int64_t v) { return (int32_t)(uint32_t)(uint64_t)v; }   // ToInt32 для целых
inline uint32_t toU32(int64_t v) { return (uint32_t)(uint64_t)v; }
inline double jsRound(double x) { double r = std::floor(x); if (x - r >= 0.5) r += 1; return r; }   // Math.round (половина — вверх)
inline uint8_t clampU8(double v) { if (!(v > 0)) return 0; if (v >= 255) return 255; return (uint8_t)std::nearbyint(v); }   // Uint8ClampedArray (половина — к чётному)
inline uint8_t clampU8i(int64_t v) { return v <= 0 ? 0 : v >= 255 ? 255 : (uint8_t)v; }
inline int64_t uz(uint64_t v) { return (v & 1) ? -(int64_t)((v >> 1) + 1) : (int64_t)(v >> 1); }   // зигзаг → со знаком
inline int clz32(uint32_t x) { return x ? __builtin_clz(x) : 32; }
inline int zb(int64_t m) { if (m <= 0) return 0; int r = 32 - clz32((uint32_t)(uint64_t)m); return r < 11 ? r : 11; }   // vziZB
inline int sgn(int64_t v) { return (v > 0) - (v < 0); }
inline int64_t iabs(int64_t v) { return v < 0 ? -v : v; }
double hypot3(double a, double b, double c) {   // Math.hypot из V8: нормировка по максимуму + суммирование Кэхэна
  double v[3] = {std::fabs(a), std::fabs(b), std::fabs(c)}, mx = 0; bool nan = false;
  for (double x : v) { if (std::isnan(x)) nan = true; else if (x > mx) mx = x; }
  if (std::isinf(mx)) return mx;
  if (nan) return NAN;
  if (mx == 0) return 0;
  double sum = 0, comp = 0;
  for (double x : v) { if (std::isnan(x)) continue; double n = x / mx, s = n * n - comp, pre = sum + s; comp = (pre - sum) - s; sum = pre; }
  return std::sqrt(sum) * mx;
}

// ======================= адаптивный двоичный кодер (как в LZMA) =======================
struct RC {
  const uint8_t* G; size_t n, p = 0; uint32_t range = 0xFFFFFFFFu, code = 0;
  std::vector<uint16_t> T, H; uint8_t LN[16] = {};
  RC(const uint8_t* g, size_t len, bool ints = true) : G(g), n(len) {
    if (ints) { T.assign(128 * 32, 1024); H.assign(128 * 32 * 4, 1024); }
    for (int i = 0; i < 5; i++) code = (code << 8) | next();
  }
  inline uint32_t next() { uint32_t c = p < n ? G[p] : 0; p++; return c; }   // за концом — нули (как G[p]|0 в JS)
  inline void norm() { if (range < (1u << 24)) { range <<= 8; code = (code << 8) | next(); } }
  inline int bit(uint16_t* P, size_t i) {
    uint32_t pr = P[i], bound = (range >> 11) * pr; int b;
    if (code < bound) { range = bound; P[i] = (uint16_t)(pr + ((2048 - pr) >> 5)); b = 0; }
    else { code -= bound; range -= bound; P[i] = (uint16_t)(pr - (pr >> 5)); b = 1; }
    norm(); return b;
  }
  inline int dir() { range >>= 1; int b = 0; if (code >= range) { code -= range; b = 1; } norm(); return b; }
  uint32_t integer(int c0) {   // c0 < 16 — контекст задаёт код, не данные
    int ctx = c0 * 8 + LN[c0]; uint32_t m = 1;
    for (int i = 0; i < 5; i++) m = (m << 1) | (uint32_t)bit(T.data(), (size_t)ctx * 32 + m);
    int nb = (int)m - 32; LN[c0] = (uint8_t)(nb > 7 ? 7 : nb);
    uint64_t x = 1; uint32_t t = 1; int na = nb < 2 ? nb : 2;
    for (int i = 0; i < na; i++) { int b = bit(H.data(), ((size_t)ctx * 32 + nb) * 4 + t); t = (t << 1) | (uint32_t)b; x = x * 2 + (uint64_t)b; }
    for (int i = na; i < nb; i++) x = x * 2 + (uint64_t)dir();
    return (uint32_t)(x - 1);
  }
};

// источник целых для потоков геометрии
struct IntSrc { virtual ~IntSrc() {} virtual uint64_t get(int c0) = 0; };
struct RCSrc : IntSrc { RC rc; RCSrc(const uint8_t* g, size_t n) : rc(g, n) {} uint64_t get(int c0) override { return rc.integer(c0); } };
struct VRSrc : IntSrc {   // varint (7 бит в байте)
  std::vector<uint8_t> own; const uint8_t* G; size_t n, p = 0;
  VRSrc(const uint8_t* g, size_t len) : G(g), n(len) {}
  explicit VRSrc(std::vector<uint8_t>&& v) : own(std::move(v)) { G = own.data(); n = own.size(); }
  uint64_t get(int) override {
    uint64_t v = 0; int s = 0; uint8_t c;
    do { c = p < n ? G[p] : 0; p++; if (s > 56) fail("varint слишком длинный"); v += (uint64_t)(c & 127) << s; s += 7; } while (c & 128);
    return v;
  }
};
struct LZD : IntSrc {   // LZ поверх чисел: повтор (длина, расстояние) или литерал адаптивным кодером
  RC rc; uint16_t FL[32], RP[32]; std::vector<uint32_t> S; uint64_t rem = 0, dist = 1, last = 1;
  LZD(const uint8_t* g, size_t n) : rc(g, n) { std::fill(FL, FL + 32, (uint16_t)1024); std::fill(RP, RP + 32, (uint16_t)1024); S.reserve(1 << 16); }
  uint32_t copy(int c0) {
    if (dist > S.size()) fail("LZ: ссылка раньше начала потока");
    uint32_t v = S[S.size() - dist]; S.push_back(v); rem--;
    int nb = 31 - clz32(v + 1); rc.LN[c0] = (uint8_t)(nb > 7 ? 7 : nb); return v;
  }
  uint64_t get(int c0) override {
    if (rem > 0) return copy(c0);
    if (rc.bit(FL, (size_t)c0)) {
      if (rc.bit(RP, (size_t)c0)) dist = last; else dist = (uint64_t)rc.integer(12) + 1;
      last = dist; rem = (uint64_t)rc.integer(11) + 3; return copy(c0);
    }
    uint32_t v = rc.integer(c0); S.push_back(v); return v;
  }
};
std::vector<uint8_t> lzBytes(const uint8_t* g, size_t n, size_t count) {   // байты, закодированные LZD (контекст — старшие 4 бита прошлого)
  LZD r(g, n); std::vector<uint8_t> u(count);
  for (size_t q = 0; q < count; q++) u[q] = (uint8_t)r.get(q ? u[q - 1] >> 4 : 0);
  return u;
}

// ======================= CRC32, контейнеры =======================
struct CrcTab { uint32_t t[256]; CrcTab() { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[i] = c; } } };
uint32_t crc32(const uint8_t* u, size_t n) {
  static const CrcTab tab; const uint32_t* T = tab.t;
  uint32_t c = 0xFFFFFFFFu; for (size_t i = 0; i < n; i++) c = T[(c ^ u[i]) & 255] ^ (c >> 8); return c ^ 0xFFFFFFFFu;
}
std::vector<uint8_t> inflateRaw(const uint8_t* d, size_t n, size_t hint) {
  if (n > 0x7FFFFFFF) fail("сжатый кусок слишком большой");
  int outLen = 0; char* o = stbi_zlib_decode_malloc_guesssize_headerflag((const char*)d, (int)n, (int)std::min<size_t>(std::max<size_t>(hint, 1024), 1u << 30), &outLen, 0);
  if (!o) fail("deflate: данные испорчены");
  std::vector<uint8_t> v((uint8_t*)o, (uint8_t*)o + outLen); free(o); return v;
}
typedef std::map<std::string, std::vector<uint8_t>> Files;
const char MARK[] = "/*VZDATA\n";
long findMark(const uint8_t* u, size_t n) {
  const size_t m = sizeof(MARK) - 1; if (n < m) return -1;
  for (size_t i = 0; i + m <= n; i++) { const void* q = std::memchr(u + i, '/', n - i - m + 1); if (!q) return -1; i = (const uint8_t*)q - u; if (!std::memcmp(u + i, MARK, m)) return (long)(i + m); }
  return -1;
}
struct Head { std::string name; int method; uint32_t size, len, crc; };
// VZM3: '*' в данных записан как '*',0 — данные не закрывают комментарий; конец — «*/»
std::vector<uint8_t> unstuff(const uint8_t* u, size_t n) {
  long p0 = findMark(u, n); if (p0 < 0) fail("это не .vzm (нет блока данных)");
  std::vector<uint8_t> b; b.reserve(n - p0);
  for (size_t p = (size_t)p0; p < n; p++) { uint8_t c = u[p]; if (c == 0x2A) { if (p + 1 < n && u[p + 1] == 0x2F) break; b.push_back(0x2A); p++; } else b.push_back(c); }
  return b;
}
size_t readHeads(const std::vector<uint8_t>& b, std::vector<Head>& hd) {
  if (b.size() < 6 || r32(b.data()) != 0x3344415A) fail("плохой заголовок VZD3");
  int cnt = r16(b.data() + 4); size_t o = 6;
  for (int i = 0; i < cnt; i++) {
    if (o + 2 > b.size()) fail("обрезан список файлов");
    size_t nl = r16(b.data() + o); if (o + 2 + nl + 13 > b.size()) fail("обрезан список файлов");
    Head h; h.name.assign((const char*)b.data() + o + 2, nl); o += 2 + nl;
    h.method = b[o]; h.size = r32(b.data() + o + 1); h.len = r32(b.data() + o + 5); h.crc = r32(b.data() + o + 9); o += 13; hd.push_back(h);
  }
  return o;
}
Files readVza(const uint8_t* u, size_t n) {
  std::vector<uint8_t> b = unstuff(u, n); std::vector<Head> hd; size_t o = readHeads(b, hd); Files F;
  for (auto& h : hd) {
    if (o + h.len > b.size()) fail("обрезан файл " + h.name);
    const uint8_t* d = b.data() + o; o += h.len; std::vector<uint8_t> v;
    if (h.method == 2) { if (h.size > (1u << 30)) fail("слишком большой файл " + h.name); v = lzBytes(d, h.len, h.size); }
    else if (h.method == 1) v = inflateRaw(d, h.len, h.size);
    else v.assign(d, d + h.len);
    if (crc32(v.data(), v.size()) != h.crc) fail("CRC не сходится: " + h.name);
    F[h.name] = std::move(v);
  }
  return F;
}
Files readZip(const uint8_t* u, size_t n) {
  if (n < 22) fail("это не zip");
  size_t e = n - 22; for (;; e--) { if (r32(u + e) == 0x06054b50) break; if (e == 0) fail("это не zip"); }
  int cnt = r16(u + e + 10); size_t p = r32(u + e + 16); Files F;
  for (int i = 0; i < cnt; i++) {
    if (p + 46 > n) fail("zip: обрезан каталог");
    int method = r16(u + p + 10); size_t cs = r32(u + p + 20), us = r32(u + p + 24), nl = r16(u + p + 28), xl = r16(u + p + 30), cl = r16(u + p + 32), lo = r32(u + p + 42);
    if (p + 46 + nl > n || lo + 30 > n) fail("zip: обрезан каталог");
    std::string name((const char*)u + p + 46, nl);
    size_t ln = r16(u + lo + 26), lx = r16(u + lo + 28), d0 = lo + 30 + ln + lx;
    if (d0 > n || cs > n - d0) fail("zip: обрезан файл " + name);
    F[name] = method == 8 ? inflateRaw(u + d0, cs, us) : std::vector<uint8_t>(u + d0, u + d0 + cs);
    p += 46 + nl + xl + cl;
  }
  return F;
}
Files readAny(const uint8_t* u, size_t n) { return n >= 2 && u[0] == 0x50 && u[1] == 0x4b ? readZip(u, n) : readVza(u, n); }

// ======================= VZI: вейвлет CDF 9/7 =======================
const double VA = -1.586134342059924, VB = -0.052980118572961, VC = 0.882911075530934, VD = 0.443506852043971, VK = 1.149604398860241;
inline void lift(double* x, int n, double c, int par) { for (int i = par; i < n; i += 2) { double l = i > 0 ? x[i - 1] : x[i + 1], r = i + 1 < n ? x[i + 1] : x[i - 1]; x[i] += c * (l + r); } }
void vziI1(double* x, int n, double* t) {
  if (n < 2) return;
  int h = (n + 1) >> 1;
  for (int i = 0; i < n; i++) t[i] = (i & 1) ? x[h + (i >> 1)] / VK : x[i >> 1] * VK;
  for (int i = 0; i < n; i++) x[i] = t[i];
  lift(x, n, -VD, 0); lift(x, n, -VC, 1); lift(x, n, -VB, 0); lift(x, n, -VA, 1);
}
void vziSizes(int w, int h, int L, std::vector<int>& ws, std::vector<int>& hs) { ws = {w}; hs = {h}; for (int l = 1; l <= L; l++) { ws.push_back((ws[l - 1] + 1) >> 1); hs.push_back((hs[l - 1] + 1) >> 1); } }
void vziInv(float* P, int w, int h, int L) {
  std::vector<int> ws, hs; vziSizes(w, h, L, ws, hs); int m = std::max(w, h);
  const int CB = 16;   // столбцы — пачками (каждый столбец считается отдельно, как в JS; пачка — только ради кэша)
  std::vector<double> xs((size_t)m * CB), t(m), x(m);
  for (int l = L; l >= 1; l--) {
    int W = ws[l - 1], H = hs[l - 1];
    for (int c0 = 0; c0 < W; c0 += CB) {
      int nc = std::min(CB, W - c0);
      for (int i = 0; i < H; i++) { const float* row = P + (size_t)i * w + c0; for (int k = 0; k < nc; k++) xs[(size_t)k * m + i] = row[k]; }
      for (int k = 0; k < nc; k++) vziI1(&xs[(size_t)k * m], H, t.data());
      for (int i = 0; i < H; i++) { float* row = P + (size_t)i * w + c0; for (int k = 0; k < nc; k++) row[k] = (float)xs[(size_t)k * m + i]; }
    }
    for (int y = 0; y < H; y++) { float* row = P + (size_t)y * w; for (int i = 0; i < W; i++) x[i] = row[i]; vziI1(x.data(), W, t.data()); for (int i = 0; i < W; i++) row[i] = (float)x[i]; }
  }
}
struct Band { int o, l, x0, y0, bw, bh, par; };
std::vector<Band> vziBands(int w, int h, int L) {
  std::vector<int> ws, hs; vziSizes(w, h, L, ws, hs); std::vector<Band> B; B.push_back({0, L, 0, 0, ws[L], hs[L], -1});
  for (int l = L; l >= 1; l--) {
    B.push_back({1, l, ws[l], 0, ws[l - 1] - ws[l], hs[l], -1});
    B.push_back({2, l, 0, hs[l], ws[l], hs[l - 1] - hs[l], -1});
    B.push_back({3, l, ws[l], hs[l], ws[l - 1] - ws[l], hs[l - 1] - hs[l], -1});
  }
  for (auto& b : B) if (b.o && b.l < L) for (size_t k = 0; k < B.size(); k++) if (B[k].o == b.o && B[k].l == b.l + 1) { b.par = (int)k; break; }
  for (auto& b : B) if (b.par >= 0 && b.bw > 0 && b.bh > 0 && (B[b.par].bw <= 0 || B[b.par].bh <= 0)) fail("VZI: пустая родительская полоса");
  return B;
}
struct VModel {   // контекстная модель (общая у кодировщика и декодера)
  int nc; std::vector<uint16_t> Z, U, M, S;
  explicit VModel(int n = 24) : nc(n), Z((size_t)n * 12, 1024), U((size_t)n * 12 * 24, 1024), M((size_t)n * 12 * 24, 1024), S((size_t)n * 9, 1024) {}
};
inline int32_t decodeVal(RC& rc, VModel& M, int cls, int z, int s) {
  size_t zi = (size_t)cls * 12 + z;
  if (!rc.bit(M.Z.data(), zi)) return 0;
  int n = 0; while (n < 22 && rc.bit(M.U.data(), zi * 24 + n)) n++;
  int32_t x = 1; if (n > 0) { x = 2 + rc.bit(M.M.data(), zi * 24 + n); for (int i = 1; i < n; i++) x = x * 2 + rc.dir(); }
  return rc.bit(M.S.data(), (size_t)cls * 9 + s) ? -x : x;
}
// обход коэффициентов плоскости в порядке кодирования; f(i, cls, z, s, isLL, pr)
template <class Fn> void vziWalk(int32_t* Q, int w, const std::vector<Band>& B, int g, Fn&& f, const int32_t* Q0) {
  for (const Band& b : B) {
    bool isLL = b.o == 0; int lg = b.l == 1 ? 0 : b.l == 2 ? 1 : 2, cls = isLL ? 18 + g : (g * 3 + lg) * 3 + (b.o - 1), o = b.o;
    if (b.bw > 0 && b.bh > 0 && (cls < 0 || cls >= 24)) fail("VZI: группа плоскости вне модели");
    const Band* p = b.par >= 0 ? &B[b.par] : nullptr;
    for (int y = 0; y < b.bh; y++) for (int x = 0; x < b.bw; x++) {
      size_t i = (size_t)(b.y0 + y) * w + b.x0 + x;
      int64_t L = x > 0 ? Q[i - 1] : 0, U = y > 0 ? Q[i - w] : 0, UL = x > 0 && y > 0 ? Q[i - w - 1] : 0, UR = y > 0 && x + 1 < b.bw ? Q[i - w + 1] : 0;
      if (isLL) {
        int64_t pr;
        if (x == 0 && y == 0) pr = 0; else if (y == 0) pr = L; else if (x == 0) pr = U;
        else { int64_t mx = std::max(L, U), mn = std::min(L, U); pr = UL >= mx ? mn : UL <= mn ? mx : L + U - UL; }
        int64_t gr = x > 0 && y > 0 ? iabs(L - UL) + iabs(U - UL) : x > 0 ? iabs(L) : iabs(U);
        f(i, cls, zb(toI32(gr) >> 1), 4, true, pr);
      } else {
        int64_t L2 = x > 1 ? Q[i - 2] : 0, U2 = y > 1 ? Q[i - 2 * (size_t)w] : 0, P = 0, Pn = 0;
        if (p) {
          int px = std::min(p->bw - 1, x >> 1), py = std::min(p->bh - 1, y >> 1); size_t pi = (size_t)(p->y0 + py) * w + p->x0 + px;
          P = Q[pi]; Pn = (px + 1 < p->bw ? iabs(Q[pi + 1]) : 0) + (py + 1 < p->bh ? iabs(Q[pi + w]) : 0);
        }
        // направление: у вертикальных деталей (HL) важнее сосед сверху, у горизонтальных (LH) — слева
        int64_t m = (o == 1 ? iabs(L) + 3 * iabs(U) : o == 2 ? 3 * iabs(L) + iabs(U) : 2 * iabs(L) + 2 * iabs(U)) + iabs(UL) + iabs(UR) + iabs(L2) + iabs(U2) + 2 * iabs(P) + Pn + (Q0 ? 3 * iabs((int64_t)Q0[i]) : 0);
        f(i, cls, zb(m), (sgn(L) + 1) * 3 + sgn(U) + 1, false, (int64_t)0);
      }
    }
  }
}
// 2^(v/4) — как Math.pow в V8 после округления до float32 (проверено для |v| ≤ 4000)
double pow2q(int64_t v) {
  static const double C[4] = {1.0, 0x1.306fe0a31b715p+0, 0x1.6a09e667f3bcdp+0, 0x1.ae89f995ad3aep+0};
  int64_t q = v >= 0 ? v / 4 : -((-v + 3) / 4); int r = (int)(v - 4 * q);
  if (q > 1100) return INFINITY;
  if (q < -1100) return 0;
  return std::ldexp(C[r], (int)q);
}
struct Img { int w = 0, h = 0; std::vector<uint8_t> d; };
Img vziDecode(const uint8_t* u, size_t n) {
  if (n < 21 || r32(u) != 0x32495A56) fail("не VZI2");
  int w = r16(u + 4), h = r16(u + 6), L = u[8], mode = u[9], np = u[10], alpha = u[11]; const uint8_t* ch = u + 12; double rb = rf32(u + 16); size_t o = 20;
  if (!w || !h) fail("VZI: пустая картинка");
  if (L > 15) fail("VZI: слишком много уровней");
  if (np < 1 || np > 8) fail("VZI: число плоскостей");
  if (mode == 0 && np < 3 + (alpha ? 1 : 0)) fail("VZI: мало плоскостей для YCoCg");
  if (mode == 1 && np < 2) fail("VZI: мало плоскостей для нормали");
  size_t N = (size_t)w * h; if (N > MAXPIX) fail("VZI: слишком большая картинка");
  std::vector<Band> B = vziBands(w, h, L);
  struct Pl { int g; std::vector<double> st; }; std::vector<Pl> pl(np);
  for (int p = 0; p < np; p++) { if (o + 1 + 4 * B.size() > n) fail("VZI: обрезан заголовок"); pl[p].g = u[o++]; for (size_t k = 0; k < B.size(); k++) { pl[p].st.push_back(rf32(u + o)); o += 4; } }
  if (o >= n) fail("VZI: обрезан заголовок");
  int aq = u[o++], mw = 0, mh = 0; if (aq) { if (o + 4 > n) fail("VZI: обрезан заголовок"); mw = r16(u + o); mh = r16(u + o + 2); o += 4; if (!mw || !mh || (size_t)mw * mh > MAXPIX) fail("VZI: карта квантования"); }
  RC rc(u + o, n - o, false);
  std::vector<float> map;
  if (aq) { map.resize((size_t)mw * mh); VModel AM; int64_t prev = 0;
    for (size_t k = 0; k < map.size(); k++) { int64_t v = decodeVal(rc, AM, 20, k % mw ? (int)std::min<int64_t>(7, iabs(prev)) : 0, 4) + prev; prev = v; map[k] = (float)pow2q(v); } }
  auto aqAt = [&](const Band& b, int x, int y) -> double { if (map.empty()) return 1; int bx = std::min(mw - 1, (x << b.l) >> 3), by = std::min(mh - 1, (y << b.l) >> 3); return map[(size_t)by * mw + bx]; };
  std::vector<int32_t> Qfirst; std::vector<std::vector<float>> planes(np);
  for (int pi = 0; pi < np; pi++) {
    VModel M; std::vector<int32_t> Q(N, 0); int32_t* Qd = Q.data();
    vziWalk(Qd, w, B, pl[pi].g, [&](size_t i, int cls, int z, int s, bool isLL, int64_t pr) { int32_t v = decodeVal(rc, M, cls, z, s); Qd[i] = isLL ? toI32(pr + v) : v; },
            Qfirst.empty() ? nullptr : Qfirst.data());
    std::vector<float>& F = planes[pi]; F.assign(N, 0.f);
    for (size_t bi = 0; bi < B.size(); bi++) {
      const Band& b = B[bi]; double st = pl[pi].st[bi];
      for (int y = 0; y < b.bh; y++) for (int x = 0; x < b.bw; x++) {
        size_t i = (size_t)(b.y0 + y) * w + b.x0 + x; int32_t q = Q[i]; double sq = st * aqAt(b, x, y);
        F[i] = b.o == 0 ? (float)(q * sq) : q == 0 ? 0.f : (float)((q > 0 ? q + rb : q - rb) * sq);
      }
    }
    vziInv(F.data(), w, h, L);
    if (Qfirst.empty()) Qfirst = std::move(Q);
  }
  Img im; im.w = w; im.h = h; im.d.resize(N * 4);
  for (size_t i = 0; i < N; i++) {
    uint8_t* d = &im.d[i * 4];
    if (mode == 0) { double Y = (double)planes[0][i] + 128, Co = planes[1][i], Cg = planes[2][i], t = Y - Cg; d[0] = clampU8(t + Co); d[1] = clampU8(Y + Cg); d[2] = clampU8(t - Co); d[3] = alpha ? clampU8((double)planes[3][i] + 128) : 255; }
    else if (mode == 1) { d[0] = clampU8((double)planes[0][i] + 128); d[1] = clampU8((double)planes[1][i] + 128); double nx = d[0] / 127.5 - 1, ny = d[1] / 127.5 - 1;
      d[2] = clampU8(jsRound((std::sqrt(std::max(0.0, 1 - nx * nx - ny * ny)) * .5 + .5) * 255)); d[3] = 255; }
    else { d[0] = d[1] = d[2] = 255; d[3] = 255; for (int p = 0; p < np - (alpha ? 1 : 0); p++) if (ch[p] < 4) d[ch[p]] = clampU8((double)planes[p][i] + 128); if (alpha) d[3] = clampU8((double)planes[np - 1][i] + 128); }
  }
  return im;
}

// ======================= VZJ: коэффициенты ДКП 8×8 =======================
const uint8_t ZZ[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
// (u ? 1 : √½)·cos((2x+1)uπ/16)/2 — ровно те значения, что даёт Math.cos в V8 (у glibc часть отличается в последнем бите)
const uint64_t COSB[64] = {
  0x3fd6a09e667f3bcd, 0x3fdf6297cff75cb0, 0x3fdd906bcf328d46, 0x3fda9b66290ea1a3, 0x3fd6a09e667f3bcd, 0x3fd1c73b39ae68c9, 0x3fc87de2a6aea964, 0x3fb8f8b83c69a60d,
  0x3fd6a09e667f3bcd, 0x3fda9b66290ea1a3, 0x3fc87de2a6aea964, 0xbfb8f8b83c69a608, 0xbfd6a09e667f3bcc, 0xbfdf6297cff75cb0, 0xbfdd906bcf328d47, 0xbfd1c73b39ae68c8,
  0x3fd6a09e667f3bcd, 0x3fd1c73b39ae68c9, 0xbfc87de2a6aea962, 0xbfdf6297cff75cb0, 0xbfd6a09e667f3bce, 0x3fb8f8b83c69a60c, 0x3fdd906bcf328d44, 0x3fda9b66290ea1a6,
  0x3fd6a09e667f3bcd, 0x3fb8f8b83c69a60d, 0xbfdd906bcf328d46, 0xbfd1c73b39ae68c8, 0x3fd6a09e667f3bcb, 0x3fda9b66290ea1a6, 0xbfc87de2a6aea965, 0xbfdf6297cff75cb2,
  0x3fd6a09e667f3bcd, 0xbfb8f8b83c69a608, 0xbfdd906bcf328d47, 0x3fd1c73b39ae68c5, 0x3fd6a09e667f3bce, 0xbfda9b66290ea1a2, 0xbfc87de2a6aea971, 0x3fdf6297cff75cb0,
  0x3fd6a09e667f3bcd, 0xbfd1c73b39ae68c6, 0xbfc87de2a6aea96d, 0x3fdf6297cff75cb0, 0xbfd6a09e667f3bc5, 0xbfb8f8b83c69a602, 0x3fdd906bcf328d46, 0xbfda9b66290ea1a1,
  0x3fd6a09e667f3bcd, 0xbfda9b66290ea1a4, 0x3fc87de2a6aea967, 0x3fb8f8b83c69a61d, 0xbfd6a09e667f3bc9, 0x3fdf6297cff75cb2, 0xbfdd906bcf328d43, 0x3fd1c73b39ae68c2,
  0x3fd6a09e667f3bcd, 0xbfdf6297cff75cb0, 0x3fdd906bcf328d44, 0xbfda9b66290ea1a2, 0x3fd6a09e667f3bc4, 0xbfd1c73b39ae68c2, 0x3fc87de2a6aea95f, 0xbfb8f8b83c69a616};
struct CosTab { double t[64]; CosTab() { for (int i = 0; i < 64; i++) std::memcpy(&t[i], &COSB[i], 8); } };
const double* cosTab() { static const CosTab tab; return tab.t; }
void vzjIDCT(const double* F, float* out, size_t o, size_t stride) {
  const double* C = cosTab(); double t[64];
  for (int y = 0; y < 8; y++) for (int u = 0; u < 8; u++) { double s = 0; for (int v = 0; v < 8; v++) s += C[y * 8 + v] * F[v * 8 + u]; t[y * 8 + u] = s; }
  for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) { double s = 0; for (int u = 0; u < 8; u++) s += C[x * 8 + u] * t[y * 8 + u]; out[o + y * stride + x] = (float)(s + 128); }
}
template <class IO> void vzjWalkComp(int32_t* C, int bw, int bh, int g, IO&& io) {
  std::vector<uint8_t> NZ((size_t)bw * bh);
  for (int by = 0; by < bh; by++) for (int bx = 0; bx < bw; bx++) {
    size_t bi = (size_t)by * bw + bx, b = bi * 64; bool hl = bx > 0, hu = by > 0;
    size_t L = b - 64, U = b - (size_t)bw * 64, UL = b - (size_t)bw * 64 - 64;
    int64_t dl = hl ? C[L] : hu ? C[U] : 0, du = hu ? C[U] : dl, dul = hl && hu ? C[UL] : du, pr;
    { int64_t mx = std::max(dl, du), mn = std::min(dl, du); pr = !hl || !hu ? dl : dul >= mx ? mn : dul <= mn ? mx : dl + du - dul; }
    C[b] = toI32(io(20 + g, zb(iabs(dl - dul) + iabs(du - dul)), 4) + pr);
    int pn = ((hl ? NZ[bi - 1] : 0) + (hu ? NZ[bi - bw] : 0) + 1) >> 1;
    int32_t n = io(22 + g, std::min(11, pn >> 1), 4); NZ[bi] = (uint8_t)n; int64_t rem = n;
    for (int k = 1; k < 64 && rem > 0; k++) {
      int64_t lk = hl ? C[L + k] : 0, uk = hu ? C[U + k] : 0, pk = C[b + k - 1];
      int z = std::min(5, zb(2 * (iabs(lk) + iabs(uk)) + iabs(pk))) * 2 + (rem * 3 > 64 - k ? 1 : 0);
      int32_t v = io(24 + g * 40 + std::min(39, k - 1), z, (sgn(lk) + 1) * 3 + sgn(uk) + 1); C[b + k] = v; if (v) rem--;
    }
  }
}
Img vzjDecode(const uint8_t* u, size_t n) {
  if (n < 11 || r32(u) != 0x314A5A56) fail("не VZJ");
  int w = r16(u + 4), h = r16(u + 6), nc = u[8], Hm = u[9], Vm = u[10]; size_t o = 11;
  if (!w || !h) fail("VZJ: пустая картинка");
  if (nc < 1 || nc == 2 || nc > 4) fail("VZJ: число компонент");
  if (!Hm || !Vm) fail("VZJ: прореживание");
  if ((size_t)w * h > MAXPIX) fail("VZJ: слишком большая картинка");
  struct Comp { int H, V, bw, bh; uint16_t Q[64]; std::vector<float> P; int pw, ph; };
  std::vector<Comp> comps(nc);
  for (auto& cp : comps) {
    if (o + 6 + 128 > n) fail("VZJ: обрезан заголовок");
    cp.H = u[o]; cp.V = u[o + 1]; cp.bw = r16(u + o + 2); cp.bh = r16(u + o + 4); o += 6; for (int k = 0; k < 64; k++) { cp.Q[k] = r16(u + o); o += 2; }
    if (!cp.H || !cp.V || (size_t)cp.bw * cp.bh * 64 > MAXPIX) fail("VZJ: размеры компоненты");
    cp.pw = cp.bw * 8; cp.ph = cp.bh * 8;
    double sx = (double)cp.H / Hm, sy = (double)cp.V / Vm;   // читаемые точки должны лежать внутри плоскости
    if (sx == 1 && sy == 1) { if (cp.pw < w || cp.ph < h) fail("VZJ: компонента меньше картинки"); }
    else if (std::floor((w - .5) * sx - .5) > cp.pw - 1 || std::floor((h - .5) * sy - .5) > cp.ph - 1 || !cp.pw || !cp.ph) fail("VZJ: компонента меньше картинки");
  }
  RC rc(u + o, n - o, false);
  for (int ci = 0; ci < nc; ci++) {
    Comp& cp = comps[ci]; VModel M(104); std::vector<int32_t> C((size_t)cp.bw * cp.bh * 64, 0);
    vzjWalkComp(C.data(), cp.bw, cp.bh, ci == 0 ? 0 : 1, [&](int cls, int z, int s) { return decodeVal(rc, M, cls, z, s); });
    cp.P.assign((size_t)cp.pw * cp.ph, 0.f); double F[64];
    for (int by = 0; by < cp.bh; by++) for (int bx = 0; bx < cp.bw; bx++) {
      size_t b = ((size_t)by * cp.bw + bx) * 64; for (int k = 0; k < 64; k++) F[ZZ[k]] = (double)C[b + k] * cp.Q[k];
      vzjIDCT(F, cp.P.data(), (size_t)by * 8 * cp.pw + bx * 8, cp.pw);
    }
  }
  auto samp = [&](const Comp& cp, int x, int y) -> double {
    double sx = (double)cp.H / Hm, sy = (double)cp.V / Vm; if (sx == 1 && sy == 1) return cp.P[(size_t)y * cp.pw + x];
    double fx = (x + .5) * sx - .5, fy = (y + .5) * sy - .5, x0 = std::floor(fx), y0 = std::floor(fy), ax = fx - x0, ay = fy - y0;
    int cx0 = std::max(0, (int)x0), cx1 = std::min(cp.pw - 1, (int)x0 + 1), cy0 = std::max(0, (int)y0), cy1 = std::min(cp.ph - 1, (int)y0 + 1); const float* P = cp.P.data(); size_t pw = cp.pw;
    return ((double)P[cy0 * pw + cx0] * (1 - ax) + (double)P[cy0 * pw + cx1] * ax) * (1 - ay) + ((double)P[cy1 * pw + cx0] * (1 - ax) + (double)P[cy1 * pw + cx1] * ax) * ay;
  };
  Img im; im.w = w; im.h = h; im.d.resize((size_t)w * h * 4);
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
    uint8_t* d = &im.d[((size_t)y * w + x) * 4]; double yy = samp(comps[0], x, y);
    if (nc == 1) d[0] = d[1] = d[2] = clampU8(yy);
    else { double cb = samp(comps[1], x, y) - 128, cr = samp(comps[2], x, y) - 128; d[0] = clampU8(yy + 1.402 * cr); d[1] = clampU8(yy - .344136 * cb - .714136 * cr); d[2] = clampU8(yy + 1.772 * cb); }
    d[3] = 255;
  }
  return im;
}

// ======================= VZL: без потерь =======================
template <class IO> void vzlWalk(int32_t* P, int w, int h, int pl, IO&& io) {
  int64_t lastRun = 0;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
    size_t i = (size_t)y * w + x;
    int64_t L = x > 0 ? P[i - 1] : y > 0 ? P[i - w] : 0, U = y > 0 ? P[i - w] : L, UL = x > 0 && y > 0 ? P[i - w - 1] : U, UR = y > 0 && x + 1 < w ? P[i - w + 1] : U, LL = x > 1 ? P[i - 2] : L;
    int64_t g = iabs(L - UL) + iabs(U - UL) + iabs(UR - U) + iabs(L - LL);
    if (g == 0 && x > 0) {   // серия: вокруг всё одинаковое — длина серии значений, равных L
      int32_t nr = io(12 + pl, std::min(11, zb(lastRun)), 4); lastRun = nr;
      if (nr < 0 || nr > w - x) fail("VZL: неверная длина серии");
      for (int k = 0; k < nr; k++) P[i + k] = (int32_t)L;
      x += nr; if (x >= w) continue;
      size_t i2 = (size_t)y * w + x; int64_t U2 = y > 0 ? P[i2 - w] : L, base = U2 != L ? U2 : L;
      P[i2] = toI32(io(18 + pl, 0, 4) + base); continue;
    }
    int64_t mx = std::max(L, U), mn = std::min(L, U), pr = UL >= mx ? mn : UL <= mn ? mx : L + U - UL;
    P[i] = toI32(io(pl * 2 + (iabs(L - U) > 8 ? 1 : 0), std::min(11, zb(g)), 4) + pr);
  }
}
Img vzlDecode(const uint8_t* u, size_t n) {
  if (n < 14 || r32(u) != 0x314C5A56) fail("не VZL");
  uint32_t w = r32(u + 4), h = r32(u + 8); int np = u[12], ycc = u[13] & 1, lz = u[13] & 2;
  if (!w || !h || (uint64_t)w * h > MAXPIX) fail("VZL: размеры");
  if (np < 1 || np > (lz ? 4 : 8)) fail("VZL: число плоскостей");
  if (ycc && np < 3) fail("VZL: мало плоскостей для YCoCg");
  size_t N = (size_t)w * h; std::vector<std::vector<int32_t>> P(np);
  if (lz) {
    LZD r(u + 14, n - 14);
    for (int p = 0; p < np; p++) {
      std::vector<int32_t>& A = P[p]; A.assign(N, 0);
      for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++) {
        size_t i = (size_t)y * w + x;
        int64_t L = x > 0 ? A[i - 1] : y > 0 ? A[i - w] : 0, U = y > 0 ? A[i - w] : L, UL = x > 0 && y > 0 ? A[i - w - 1] : U, UR = y > 0 && x + 1 < w ? A[i - w + 1] : U;
        int64_t mx = std::max(L, U), mn = std::min(L, U), pr = UL >= mx ? mn : UL <= mn ? mx : L + U - UL, g = iabs(L - UL) + iabs(U - UL) + iabs(UR - U);
        int c = g == 0 ? 0 : g < 4 ? 1 : g < 16 ? 2 : 3;
        A[i] = toI32(pr + uz(r.get(p * 4 + c)));
      }
    }
  } else {
    RC rc(u + 14, n - 14, false);
    for (int p = 0; p < np; p++) { VModel M; P[p].assign(N, 0); vzlWalk(P[p].data(), (int)w, (int)h, std::min(p, 5), [&](int c, int z, int s) { return decodeVal(rc, M, c, z, s); }); }
  }
  Img im; im.w = (int)w; im.h = (int)h; im.d.resize(N * 4);
  for (size_t i = 0; i < N; i++) {
    int64_t r, g, b;
    if (ycc) { int64_t Y = P[0][i], Co = P[1][i], Cg = P[2][i], t = Y - (P[2][i] >> 1); g = Cg + t; b = t - (P[1][i] >> 1); r = b + Co; (void)Y; }
    else { r = P[0][i]; g = np > 1 ? P[1][i] : r; b = np > 2 ? P[2][i] : r; }
    uint8_t* d = &im.d[i * 4]; d[0] = clampU8i(r); d[1] = clampU8i(g); d[2] = clampU8i(b); d[3] = np == 4 || (np == 2 && !ycc) ? clampU8i(P[np - 1][i]) : 255;
  }
  return im;
}

// ======================= WebP и поканальные текстуры =======================
uint8_t* webpDecode(const uint8_t* p, size_t n, int* w, int* h) {
  simplewebp* sw = nullptr;
  if (simplewebp_load_from_memory((void*)p, n, nullptr, &sw) != SIMPLEWEBP_NO_ERROR || !sw) return nullptr;
  size_t W = 0, H = 0; simplewebp_get_dimensions(sw, &W, &H);
  if (!W || !H || W * H > MAXPIX) { simplewebp_unload(sw); return nullptr; }
  uint8_t* buf = (uint8_t*)malloc(W * H * 4);
  if (!buf || simplewebp_decode(sw, buf, nullptr) != SIMPLEWEBP_NO_ERROR) { free(buf); simplewebp_unload(sw); return nullptr; }
  simplewebp_unload(sw); *w = (int)W; *h = (int)H; return buf;
}
// «QPLN»: u32 w, u32 h, u8 K, u8 z, u8 ch[K], затем картинка шириной w·K (полосы каналов слева направо, берётся красный)
Img unplanar(const uint8_t* q, size_t n) {
  if (n < 14 || std::memcmp(q, "QPLN", 4)) fail("не QPLN");
  uint32_t W = r32(q + 4), H = r32(q + 8); int K = q[12], z = q[13]; if (n < 14 + (size_t)K || !K || !W || !H || (uint64_t)W * H * K > MAXPIX) fail("поканальная текстура: заголовок");
  const uint8_t* CH = q + 14; int iw = 0, ih = 0;
  uint8_t* P = webpDecode(q + 14 + K, n - 14 - K, &iw, &ih);
  if (!P) { int c; P = stbi_load_from_memory(q + 14 + K, (int)std::min<size_t>(n - 14 - K, 0x7FFFFFFF), &iw, &ih, &c, 4); }
  if (!P) fail("поканальная текстура: картинка не читается");
  if ((uint32_t)iw != W * K || (uint32_t)ih != H) { free(P); fail("поканальная текстура: размеры не сходятся"); }
  Img im; im.w = (int)W; im.h = (int)H; im.d.resize((size_t)W * H * 4);
  for (uint32_t y = 0; y < H; y++) for (uint32_t x = 0; x < W; x++) {
    uint8_t* D = &im.d[((size_t)y * W + x) * 4]; D[0] = D[1] = D[2] = z ? 128 : 255; D[3] = 255;
    for (int k = 0; k < K; k++) if (CH[k] < 4) D[CH[k]] = P[((size_t)y * W * K + (size_t)k * W + x) * 4];
    if (z) { double nx = D[0] / 127.5 - 1, ny = D[1] / 127.5 - 1; D[2] = clampU8(jsRound((std::sqrt(std::max(0.0, 1 - nx * nx - ny * ny)) * .5 + .5) * 255)); }
  }
  free(P); return im;
}
Img decodeOwn(const uint8_t* p, size_t n) {   // свои форматы картинок
  uint32_t m = n >= 4 ? r32(p) : 0;
  if (m == 0x32495A56) return vziDecode(p, n);
  if (m == 0x314A5A56) return vzjDecode(p, n);
  if (m == 0x314C5A56) return vzlDecode(p, n);
  if (n >= 4 && !std::memcmp(p, "QPLN", 4)) return unplanar(p, n);
  fail("неизвестный формат картинки");
}
std::vector<uint8_t> toPng(const Img& im) {
  std::vector<uint8_t> v;
  int ok = stbi_write_png_to_func([](void* ctx, void* data, int size) { auto* o = (std::vector<uint8_t>*)ctx; o->insert(o->end(), (uint8_t*)data, (uint8_t*)data + size); },
                                  &v, im.w, im.h, 4, im.d.data(), im.w * 4);
  if (!ok) fail("PNG не записан");
  return v;
}

// ======================= геометрия =======================
struct EdgeMap {   // ребро (a,b) → вершина напротив; открытая адресация, рост по заполнению
  std::vector<uint64_t> K; std::vector<uint32_t> V; size_t mask = 0, cnt = 0;
  explicit EdgeMap(size_t expect) { size_t c = 64; while (c < expect * 2) c <<= 1; K.assign(c, UINT64_MAX); V.resize(c); mask = c - 1; }
  static size_t hh(uint64_t k) { k ^= k >> 33; k *= 0xff51afd7ed558ccdull; k ^= k >> 33; k *= 0xc4ceb9fe1a85ec53ull; k ^= k >> 33; return (size_t)k; }
  void grow() { std::vector<uint64_t> k2; std::vector<uint32_t> v2; k2.swap(K); v2.swap(V); K.assign(k2.size() * 2, UINT64_MAX); V.resize(k2.size() * 2); mask = K.size() - 1; cnt = 0; for (size_t i = 0; i < k2.size(); i++) if (k2[i] != UINT64_MAX) set(k2[i], v2[i]); }
  void set(uint64_t k, uint32_t v) {
    if ((cnt + 1) * 10 > K.size() * 7) grow();
    size_t i = hh(k) & mask; while (K[i] != UINT64_MAX && K[i] != k) i = (i + 1) & mask;
    if (K[i] == UINT64_MAX) cnt++;
    K[i] = k; V[i] = v;
  }
  bool find(uint64_t k, uint32_t& v) const { size_t i = hh(k) & mask; while (K[i] != UINT64_MAX) { if (K[i] == k) { v = V[i]; return true; } i = (i + 1) & mask; } return false; }
};
inline uint64_t ekey(uint32_t a, uint32_t b) { return a < b ? (uint64_t)a << 32 | b : (uint64_t)b << 32 | a; }
struct Pred { std::vector<int32_t> A, B, D; };
void checkIdx(const std::vector<uint32_t>& ix, uint32_t nv) { for (uint32_t v : ix) if (v >= nv) fail("индекс вершины вне диапазона"); }
// предсказание параллелограммом: у новой вершины — две старые соседки по треугольнику и вершина напротив их ребра
Pred buildPred(const std::vector<uint32_t>& ix, uint32_t nv) {
  checkIdx(ix, nv); Pred P; P.A.assign(nv, -1); P.B.assign(nv, -1); P.D.assign(nv, -1);
  EdgeMap E(ix.size() / 2 + 16); uint32_t hw = 0;
  for (size_t t = 0; t + 2 < ix.size(); t += 3) {
    uint32_t c[3] = {ix[t], ix[t + 1], ix[t + 2]};
    for (int j = 0; j < 3; j++) {
      uint32_t v = c[j]; if (v != hw) continue; hw++;
      uint32_t o1 = c[(j + 1) % 3], o2 = c[(j + 2) % 3]; bool k1 = o1 < v, k2 = o2 < v;
      if (k1 && k2) { P.A[v] = (int32_t)o1; P.B[v] = (int32_t)o2; uint32_t d; if (E.find(ekey(o1, o2), d)) P.D[v] = (int32_t)d; }
      else if (k1) P.A[v] = (int32_t)o1; else if (k2) P.A[v] = (int32_t)o2;
    }
    E.set(ekey(c[0], c[1]), c[2]); E.set(ekey(c[1], c[2]), c[0]); E.set(ekey(c[2], c[0]), c[1]);
  }
  return P;
}
inline int64_t predict(const Pred* P, const int32_t* Q, uint32_t k, int nc, int c, int64_t M) {
  if (P && P->A[k] >= 0) {
    int64_t a = Q[(size_t)P->A[k] * nc + c]; if (P->B[k] < 0) return a;
    int64_t b = Q[(size_t)P->B[k] * nc + c]; if (P->D[k] < 0) return (int64_t)(toI32(a + b) >> 1);
    int64_t v = a + b - Q[(size_t)P->D[k] * nc + c]; return v < 0 ? 0 : v > M ? M : v;
  }
  return k ? Q[(size_t)(k - 1) * nc + c] : 0;
}
// октаэдрическая упаковка нормали (предсказание по геометрии)
inline void octq(double x, double y, double z, double M, int32_t* out) {
  double l = std::fabs(x) + std::fabs(y) + std::fabs(z); if (!(l > 0)) return;
  double u = x / l, v = y / l;
  if (z < 0) { double a = (1 - std::fabs(v)) * (u >= 0 ? 1 : -1), b = (1 - std::fabs(u)) * (v >= 0 ? 1 : -1); u = a; v = b; }
  out[0] = (int32_t)jsRound((u * .5 + .5) * M); out[1] = (int32_t)jsRound((v * .5 + .5) * M);
}
struct PosQ { std::vector<int32_t> Q; int bits[3]; double mn[3], mx[3]; uint32_t count; };
void dequantPos(const PosQ& ep, uint32_t nv, std::vector<double>& f) {
  f.resize((size_t)nv * 3);
  for (uint32_t k = 0; k < nv; k++) for (int c = 0; c < 3; c++) { double m = std::ldexp(1.0, ep.bits[c]) - 1; f[k * 3 + c] = ep.mn[c] + (m != 0 ? ep.Q[k * 3 + c] / m : 0) * (ep.mx[c] - ep.mn[c]); }
}
inline void triN(const double* f, uint32_t a, uint32_t b, uint32_t c, double& x, double& y, double& z) {
  const double *A = f + (size_t)a * 3, *B = f + (size_t)b * 3, *C = f + (size_t)c * 3;
  double ux = B[0] - A[0], uy = B[1] - A[1], uz_ = B[2] - A[2], vx = C[0] - A[0], vy = C[1] - A[1], vz = C[2] - A[2];
  x = uy * vz - uz_ * vy; y = uz_ * vx - ux * vz; z = ux * vy - uy * vx;
}
std::vector<int32_t> geoN(const PosQ& ep, const std::vector<uint32_t>& ix, uint32_t nv, int nb) {
  std::vector<double> f; dequantPos(ep, nv, f); std::vector<double> n((size_t)nv * 3, 0.0); std::vector<int32_t> out((size_t)nv * 2, -1); double M = std::ldexp(1.0, nb) - 1;
  for (size_t t = 0; t + 2 < ix.size(); t += 3) { double x, y, z; triN(f.data(), ix[t], ix[t + 1], ix[t + 2], x, y, z); for (int j = 0; j < 3; j++) { double* o = &n[(size_t)ix[t + j] * 3]; o[0] += x; o[1] += y; o[2] += z; } }
  for (uint32_t k = 0; k < nv; k++) octq(n[k * 3], n[k * 3 + 1], n[k * 3 + 2], M, &out[k * 2]);
  return out;
}
// v3.1: нормали «по своим треугольникам» (S) и «сваренные по одинаковым позициям» (W)
void geoN2(const PosQ& ep, const std::vector<uint32_t>& ix, uint32_t nv, int nb, std::vector<int32_t>& S, std::vector<int32_t>& W) {
  std::vector<double> f; dequantPos(ep, nv, f); double M = std::ldexp(1.0, nb) - 1;
  std::vector<uint32_t> ord(nv), grp(nv); for (uint32_t k = 0; k < nv; k++) ord[k] = k;
  const int32_t* Q = ep.Q.data();
  std::sort(ord.begin(), ord.end(), [&](uint32_t a, uint32_t b) { const int32_t *A = Q + (size_t)a * 3, *B = Q + (size_t)b * 3; for (int c = 0; c < 3; c++) if (A[c] != B[c]) return A[c] < B[c]; return a < b; });
  uint32_t ng = 0; for (uint32_t i = 0; i < nv; i++) { if (i && std::memcmp(Q + (size_t)ord[i] * 3, Q + (size_t)ord[i - 1] * 3, 12)) ng++; grp[ord[i]] = ng; }
  if (nv) ng++;
  std::vector<double> n((size_t)nv * 3, 0.0), gn((size_t)ng * 3, 0.0);
  for (size_t t = 0; t + 2 < ix.size(); t += 3) {
    double x, y, z; triN(f.data(), ix[t], ix[t + 1], ix[t + 2], x, y, z);
    for (int j = 0; j < 3; j++) { uint32_t o = ix[t + j]; double* a = &n[(size_t)o * 3]; a[0] += x; a[1] += y; a[2] += z; double* g = &gn[(size_t)grp[o] * 3]; g[0] += x; g[1] += y; g[2] += z; }
  }
  S.assign((size_t)nv * 2, -1); W.assign((size_t)nv * 2, -1);
  for (uint32_t k = 0; k < nv; k++) { octq(n[k * 3], n[k * 3 + 1], n[k * 3 + 2], M, &S[k * 2]); const double* g = &gn[(size_t)grp[k] * 3]; octq(g[0], g[1], g[2], M, &W[k * 2]); }
}
void octDec(double u, double v, float* out) {   // vzmOct
  double z = 1 - std::fabs(u) - std::fabs(v), x = u, y = v;
  if (z < 0) { x = (1 - std::fabs(v)) * (u >= 0 ? 1 : -1); y = (1 - std::fabs(u)) * (v >= 0 ? 1 : -1); }
  double l = hypot3(x, y, z); if (!(l != 0) || std::isnan(l)) l = 1;
  out[0] = (float)(x / l); out[1] = (float)(y / l); out[2] = (float)(z / l);
}

// ---- чтение полей manifest ----
const Json& need(const Json& o, const char* k) { const Json* v = o.get(k); if (!v) fail(std::string("manifest: нет поля ") + k); return *v; }
bool truthy(const Json* v) { if (!v) return false; switch (v->t) { case Json::Bool: return v->b; case Json::Num: return v->n != 0 && !std::isnan(v->n); case Json::Str: return !v->s.empty(); case Json::Arr: case Json::Obj: return true; default: return false; } }
int64_t inum(const Json& v, const char* what, int64_t lo, int64_t hi) {
  if (!v.isNum() || v.n != std::floor(v.n) || v.n < (double)lo || v.n > (double)hi) fail(std::string("manifest: неверное ") + what);
  return (int64_t)v.n;
}
bool optNum(const Json& e, const char* k, int64_t& out) { const Json* v = e.get(k); if (!v || !v->isNum() || v->n != std::floor(v->n)) return false; out = (int64_t)v->n; return true; }
double arrNum(const Json& e, const char* k, int i) { const Json& a = need(e, k); if (!a.isArr() || (size_t)i >= a.a.size() || !a.a[i].isNum()) fail(std::string("manifest: неверное ") + k); return a.a[i].n; }
int bitsAt(const Json& e, int c) { const Json& b = need(e, "bits"); const Json* v = b.isArr() ? ((size_t)c < b.a.size() ? &b.a[c] : nullptr) : &b; if (!v) fail("manifest: мало bits"); return (int)inum(*v, "bits", 0, 31); }
Json numArr(const double* v, int n) { Json a = Json::array(); for (int i = 0; i < n; i++) a.a.push_back(Json::number(v[i])); return a; }

const std::vector<uint8_t>& fileOf(const Files& F, const std::string& name) { auto it = F.find(name); if (it == F.end()) fail("в контейнере нет файла " + name); return it->second; }
const std::vector<uint8_t>& fileOf(const Files& F, const char* name) { return fileOf(F, std::string(name)); }

struct Out {   // буфер GLB
  std::vector<uint8_t> bin; Json views = Json::array();
  int push(const uint8_t* p, size_t n) {
    while (bin.size() % 4) bin.push_back(0);
    Json v = Json::object(); v.set("buffer", Json::number(0)); v.set("byteOffset", Json::number((double)bin.size())); v.set("byteLength", Json::number((double)n));
    views.a.push_back(std::move(v)); bin.insert(bin.end(), p, p + n); return (int)views.a.size() - 1;
  }
};
template <class T> const uint8_t* bytesOf(const std::vector<T>& v) { return (const uint8_t*)v.data(); }

std::vector<uint8_t> decodeGlb(const Files& F, bool png) {
  Json M; std::string jerr; const auto& mf = fileOf(F, "manifest.json");
  if (!Json::parse((const char*)mf.data(), mf.size(), M, &jerr)) fail("manifest.json: " + jerr);
  if (!M.isObj()) fail("manifest.json: не объект");
  if (!M.get("gltf") || !M.get("gltf")->isObj()) fail("manifest: нет gltf");
  Json& J = *M.get("gltf");
  Json* accs = J.get("accessors"); const Json& acc = need(M, "acc"); if (!acc.isArr()) fail("manifest: acc");
  bool V3 = M.get("v") && M.get("v")->isNum() && M.get("v")->n >= 3;
  Out out; J.set("bufferViews", Json::array());
  std::map<int64_t, std::vector<uint32_t>> IX; std::map<int64_t, PosQ> QP;
  const std::vector<uint8_t>* RAW = F.count("raw.bin") ? &F.at("raw.bin") : nullptr;
  std::unique_ptr<IntSrc> RD[4]; const char* kinds[4] = {"idx", "pos", "uv", "nrm"};
  if (V3) {
    const Json* st = M.get("streams");
    for (int k = 0; k < 4; k++) {
      const Json* s = st ? st->get(kinds[k]) : nullptr; if (!s || !s->isObj()) continue;
      const Json* fm = s->get("m"); const Json* ff = s->get("f"); std::string m = fm && fm->isStr() ? fm->s : "";
      if (!ff || !ff->isStr()) fail(std::string("manifest: поток ") + kinds[k] + " без файла");
      const auto& G = fileOf(F, ff->s);
      if (m == "lzb") { int64_t cnt = inum(need(*s, "n"), "streams.n", 0, (int64_t)1 << 31); RD[k].reset(new VRSrc(lzBytes(G.data(), G.size(), (size_t)cnt))); }
      else if (m == "lz") RD[k].reset(new LZD(G.data(), G.size()));
      else if (m == "rc") RD[k].reset(new RCSrc(G.data(), G.size()));
      else RD[k].reset(new VRSrc(G.data(), G.size()));
    }
  }
  const std::vector<uint8_t>* Gp = F.count("geometry.bin") ? &F.at("geometry.bin") : nullptr;
  auto accAt = [&](int64_t i) -> Json& { if (!accs || !accs->isArr() || i < 0 || (size_t)i >= accs->a.size()) fail("manifest: аксессор вне списка"); return accs->a[(size_t)i]; };
  auto kindNo = [&](const std::string& k) { for (int i = 0; i < 4; i++) if (k == kinds[i]) return i; return -1; };
  auto src = [&](int k) -> IntSrc& { if (!RD[k]) fail(std::string("manifest: нет потока ") + kinds[k]); return *RD[k]; };

  for (const Json& e : acc.a) {
    if (!e.isObj()) fail("manifest: acc");
    std::string kind = need(e, "kind").isStr() ? need(e, "kind").s : "";
    int64_t ai = inum(need(e, "i"), "i", 0, INT32_MAX); Json& a = accAt(ai);
    int64_t count = kind == "raw" && !e.get("count") ? 0 : inum(need(e, "count"), "count", 0, MAXCOUNT);
    std::vector<uint8_t> bytes;
    if (V3) {
      if (kind == "idx" || kind == "idxd") {
        IntSrc& rc = src(0); std::vector<uint32_t> u((size_t)count);
        if (kind == "idx") { uint64_t hw = 0; for (int64_t k = 0; k < count; k++) { uint64_t c = rc.get(7 + (int)(k % 3)); if (c > hw) fail("индексы: ссылка вперёд"); u[k] = c == 0 ? (uint32_t)hw++ : (uint32_t)(hw - c); } }
        else { int64_t p = 0; for (int64_t k = 0; k < count; k++) { p += uz(rc.get(10)); u[k] = toU32(p); } }
        bytes.assign(bytesOf(u), bytesOf(u) + u.size() * 4); IX[ai] = std::move(u); a.set("componentType", Json::number(5125));
      } else if (kind == "raw") {
        int64_t off = inum(need(e, "off"), "off", 0, INT64_MAX / 4), len = inum(need(e, "len"), "len", 0, INT64_MAX / 4);
        if (!RAW) fail("в контейнере нет raw.bin");
        size_t o0 = (size_t)std::min<int64_t>(off, (int64_t)RAW->size()), o1 = (size_t)std::min<int64_t>(off + len, (int64_t)RAW->size());   // slice: за концом — обрезается
        bytes.assign(RAW->begin() + o0, RAW->begin() + std::max(o0, o1));
      } else {
        int kn = kindNo(kind); if (kn < 1) fail("manifest: неизвестный вид аксессора " + kind);
        IntSrc& rc = src(kn); int nc = kind == "pos" ? 3 : 2, base = kind == "pos" ? 0 : kind == "uv" ? 3 : 5; uint32_t cnt = (uint32_t)count;
        std::vector<int32_t> Q((size_t)cnt * nc, 0);
        int64_t predI = -1; std::unique_ptr<Pred> P;
        if (optNum(e, "pred", predI) && IX.count(predI)) P.reset(new Pred(buildPred(IX[predI], cnt)));
        std::vector<int32_t> GN; std::vector<int32_t> DP;
        if (truthy(e.get("dup"))) { DP.resize(cnt); for (uint32_t k = 0; k < cnt; k++) { uint64_t d = rc.get(13); if (d > k) fail("повтор вершины: ссылка за начало"); DP[k] = (int32_t)d; } }
        int64_t npos = -1;
        if (optNum(e, "npos", npos) && QP.count(npos) && predI >= 0 && IX.count(predI)) {
          const PosQ& pq = QP[npos]; const std::vector<uint32_t>& ix = IX[predI]; if (pq.count < cnt) fail("нормали: позиций меньше, чем нормалей"); checkIdx(ix, cnt);
          int nb = bitsAt(e, 0);
          if (truthy(e.get("nw"))) {
            std::vector<int32_t> S, W; geoN2(pq, ix, cnt, nb, S, W); GN = S;
            for (uint32_t k = 0; k < cnt; k++) { int32_t s0 = S[k * 2], w0 = W[k * 2]; if (w0 < 0) continue;
              if (s0 < 0 || ((s0 != w0 || S[k * 2 + 1] != W[k * 2 + 1]) && rc.get(14))) { GN[k * 2] = w0; GN[k * 2 + 1] = W[k * 2 + 1]; } }
          } else GN = geoN(pq, ix, cnt, nb);
        }
        for (int c = 0; c < nc; c++) {
          int64_t Mx = ((int64_t)1 << bitsAt(e, c)) - 1;
          for (uint32_t k = 0; k < cnt; k++) {
            if (!DP.empty() && DP[k]) { Q[(size_t)k * nc + c] = Q[(size_t)(k - DP[k]) * nc + c]; continue; }
            int64_t g = !GN.empty() && GN[k * 2] >= 0 ? GN[k * 2 + c] : predict(P.get(), Q.data(), k, nc, c, Mx);
            Q[(size_t)k * nc + c] = toI32(g + uz(rc.get(base + c)));
          }
        }
        if (kind == "nrm") {
          double M2 = std::ldexp(1.0, bitsAt(e, 0)) - 1; std::vector<float> f((size_t)cnt * 3);
          for (uint32_t k = 0; k < cnt; k++) octDec(Q[k * 2] / M2 * 2 - 1, Q[k * 2 + 1] / M2 * 2 - 1, &f[(size_t)k * 3]);
          bytes.assign(bytesOf(f), bytesOf(f) + f.size() * 4); a.set("componentType", Json::number(5126)); a.set("normalized", Json::boolean(false));
        } else {
          std::vector<float> f((size_t)cnt * nc);
          for (uint32_t k = 0; k < cnt; k++) for (int c = 0; c < nc; c++) { double M2 = std::ldexp(1.0, bitsAt(e, c)) - 1, mn = arrNum(e, "mn", c), mx = arrNum(e, "mx", c); f[(size_t)k * nc + c] = (float)(mn + (M2 != 0 ? Q[(size_t)k * nc + c] / M2 : 0) * (mx - mn)); }
          bytes.assign(bytesOf(f), bytesOf(f) + f.size() * 4); a.set("componentType", Json::number(5126)); a.set("normalized", Json::boolean(false));
          if (kind == "pos") {
            double mn[3] = {1e30, 1e30, 1e30}, mx[3] = {-1e30, -1e30, -1e30};
            for (uint32_t k = 0; k < cnt; k++) for (int c = 0; c < 3; c++) { mn[c] = std::min(mn[c], (double)f[k * 3 + c]); mx[c] = std::max(mx[c], (double)f[k * 3 + c]); }
            a.set("min", numArr(mn, 3)); a.set("max", numArr(mx, 3));
            PosQ pq; pq.Q = std::move(Q); pq.count = cnt; for (int c = 0; c < 3; c++) { pq.bits[c] = bitsAt(e, c); pq.mn[c] = arrNum(e, "mn", c); pq.mx[c] = arrNum(e, "mx", c); }
            QP[ai] = std::move(pq);
          }
        }
      }
    } else {   // v2: всё — varint в geometry.bin, у каждого аксессора своё смещение
      if (!Gp) fail("в контейнере нет geometry.bin");
      VRSrc vu(Gp->data(), Gp->size()); vu.p = (size_t)inum(need(e, "off"), "off", 0, INT64_MAX / 4);
      if (kind == "pos" || kind == "uv") {
        int nc = kind == "pos" ? 3 : 2; std::vector<float> f((size_t)count * nc);
        for (int c = 0; c < nc; c++) { double M2 = std::ldexp(1.0, bitsAt(e, c)) - 1, mn = arrNum(e, "mn", c), mx = arrNum(e, "mx", c); int64_t p = 0;
          for (int64_t k = 0; k < count; k++) { p += uz(vu.get(0)); f[(size_t)k * nc + c] = (float)(mn + (M2 != 0 ? (double)p / M2 : 0) * (mx - mn)); } }
        bytes.assign(bytesOf(f), bytesOf(f) + f.size() * 4); a.set("componentType", Json::number(5126)); a.set("normalized", Json::boolean(false));
        if (kind == "pos") { double mn[3] = {1e30, 1e30, 1e30}, mx[3] = {-1e30, -1e30, -1e30};
          for (int64_t k = 0; k < count; k++) for (int c = 0; c < 3; c++) { mn[c] = std::min(mn[c], (double)f[k * 3 + c]); mx[c] = std::max(mx[c], (double)f[k * 3 + c]); }
          a.set("min", numArr(mn, 3)); a.set("max", numArr(mx, 3)); }
      } else if (kind == "nrm") {
        double M2 = std::ldexp(1.0, bitsAt(e, 0)) - 1; std::vector<double> Q((size_t)count * 2); std::vector<float> f((size_t)count * 3);
        for (int c = 0; c < 2; c++) { int64_t p = 0; for (int64_t k = 0; k < count; k++) { p += uz(vu.get(0)); Q[(size_t)k * 2 + c] = (double)p; } }
        for (int64_t k = 0; k < count; k++) octDec(Q[k * 2] / M2 * 2 - 1, Q[k * 2 + 1] / M2 * 2 - 1, &f[(size_t)k * 3]);
        bytes.assign(bytesOf(f), bytesOf(f) + f.size() * 4); a.set("componentType", Json::number(5126)); a.set("normalized", Json::boolean(false));
      } else if (kind == "idx") {
        std::vector<uint32_t> u((size_t)count); uint64_t hw = 0;
        for (int64_t k = 0; k < count; k++) { uint64_t c = vu.get(0); if (c > hw) fail("индексы: ссылка вперёд"); u[k] = c == 0 ? (uint32_t)hw++ : (uint32_t)(hw - c); }
        bytes.assign(bytesOf(u), bytesOf(u) + u.size() * 4); a.set("componentType", Json::number(5125));
      } else if (kind == "idxd") {
        std::vector<uint32_t> u((size_t)count); int64_t p = 0; for (int64_t k = 0; k < count; k++) { p += uz(vu.get(0)); u[k] = toU32(p); }
        bytes.assign(bytesOf(u), bytesOf(u) + u.size() * 4); a.set("componentType", Json::number(5125));
      } else {
        uint64_t L = vu.get(0); size_t o0 = std::min(vu.p, Gp->size()), o1 = (size_t)std::min<uint64_t>(vu.p + L, Gp->size());
        bytes.assign(Gp->begin() + o0, Gp->begin() + std::max(o0, o1));
      }
    }
    a.set("bufferView", Json::number(out.push(bytes.data(), bytes.size()))); a.set("byteOffset", Json::number(0));
  }

  // ---- картинки ----
  Json* imgs = J.get("images"); const Json* mi = M.get("img");
  struct ImgJob { Json* I; std::vector<uint8_t> b; std::string mime; bool decode = false; std::string err; };
  std::vector<ImgJob> jobs; bool anyAvif = false;
  if (mi && mi->isArr()) for (const Json& im : mi->a) {
    if (!im.isObj()) fail("manifest: img");
    int64_t ii = inum(need(im, "i"), "img.i", 0, INT32_MAX);
    if (!imgs || !imgs->isArr() || (size_t)ii >= imgs->a.size()) fail("manifest: картинка вне списка");
    ImgJob jb; jb.I = &imgs->a[(size_t)ii]; const Json* fn = im.get("file"); const Json* mt = im.get("mime"); jb.mime = mt && mt->isStr() ? mt->s : "";
    if (!fn || !fn->isStr() || !F.count(fn->s)) fail("в контейнере нет картинки " + (fn && fn->isStr() ? fn->s : std::string("?")));
    jb.b = F.at(fn->s);
    const Json* pl = im.get("planar");
    if (pl && pl->isObj()) {   // поканальная: в обёртку QPLN (раскодирует decodeImage)
      int64_t pw = inum(need(*pl, "w"), "planar.w", 1, 65535), ph = inum(need(*pl, "h"), "planar.h", 1, 65535); const Json& chs = need(*pl, "ch");
      if (!chs.isArr() || chs.a.empty() || chs.a.size() > 4) fail("manifest: planar.ch");
      std::vector<uint8_t> q = {'Q', 'P', 'L', 'N'}; w32(q, (uint32_t)pw); w32(q, (uint32_t)ph); q.push_back((uint8_t)chs.a.size()); q.push_back(truthy(pl->get("z")) ? 1 : 0);
      for (auto& c : chs.a) q.push_back((uint8_t)inum(c, "planar.ch", 0, 255));
      q.insert(q.end(), jb.b.begin(), jb.b.end()); jb.b.swap(q); jb.mime = "image/x-quanta-planar"; jb.decode = true;
    }
    if (jb.mime == "image/x-vzi" || jb.mime == "image/x-vzj" || jb.mime == "image/x-vzl") jb.decode = true;
    if (jb.mime == "image/avif") anyAvif = true;
    jobs.push_back(std::move(jb));
  }
  if (png) {   // экспорт: свои форматы и WebP → PNG (параллельно)
    std::atomic<size_t> next{0}; auto work = [&]() {
      for (;;) { size_t i = next++; if (i >= jobs.size()) break; ImgJob& jb = jobs[i];
        try {
          if (jb.decode) { jb.b = toPng(decodeOwn(jb.b.data(), jb.b.size())); jb.mime = "image/png"; }
          else if (jb.mime == "image/webp") { int w, h; uint8_t* px = webpDecode(jb.b.data(), jb.b.size(), &w, &h); if (px) { Img im; im.w = w; im.h = h; im.d.assign(px, px + (size_t)w * h * 4); free(px); jb.b = toPng(im); jb.mime = "image/png"; } }
        } catch (const std::exception& ex) { jb.err = ex.what(); } } };
    unsigned nt = std::max(1u, std::min<unsigned>(8, std::thread::hardware_concurrency())); nt = (unsigned)std::min<size_t>(nt, jobs.size());
    std::vector<std::thread> th; for (unsigned k = 1; k < nt; k++) th.emplace_back(work); work(); for (auto& t : th) t.join();
    for (auto& jb : jobs) if (!jb.err.empty()) fail("картинка: " + jb.err);
  }
  for (auto& jb : jobs) { jb.I->set("bufferView", Json::number(out.push(jb.b.data(), jb.b.size()))); jb.I->set("mimeType", Json::string(jb.mime)); jb.I->erase("uri"); }
  if (anyAvif && png) {   // AVIF не раскодируем — оставляем как есть, с расширением (как JS-версия)
    Json* eu = J.get("extensionsUsed"); if (!eu || !eu->isArr()) eu = &J.set("extensionsUsed", Json::array());
    bool has = false; for (auto& x : eu->a) if (x.isStr() && x.s == "EXT_texture_avif") has = true; if (!has) eu->a.push_back(Json::string("EXT_texture_avif"));
    if (Json* tx = J.get("textures")) if (tx->isArr()) for (auto& t : tx->a) { const Json* so = t.get("source"); if (!so || !so->isNum()) continue;
      for (const Json& im : mi->a) { const Json* i = im.get("i"); const Json* mt = im.get("mime"); if (i && i->isNum() && i->n == so->n && mt && mt->isStr() && mt->s == "image/avif") {
        Json ext = Json::object(); ext.set("source", Json::number(so->n)); Json* te = t.get("extensions"); if (!te || !te->isObj()) te = &t.set("extensions", Json::object()); te->set("EXT_texture_avif", std::move(ext)); break; } } }
  }
  J.set("bufferViews", std::move(out.views));
  { Json b = Json::object(); b.set("byteLength", Json::number((double)out.bin.size())); Json arr = Json::array(); arr.a.push_back(std::move(b)); J.set("buffers", std::move(arr)); }
  while (out.bin.size() % 4) out.bin.push_back(0);
  std::string js = J.dump(); while (js.size() % 4) js += ' ';
  std::vector<uint8_t> glb; size_t total = 28 + js.size() + out.bin.size(); if (total > 0xFFFFFFFFu) fail("GLB больше 4 ГБ");
  glb.reserve(total); w32(glb, 0x46546C67); w32(glb, 2); w32(glb, (uint32_t)total);
  w32(glb, (uint32_t)js.size()); w32(glb, 0x4E4F534A); glb.insert(glb.end(), js.begin(), js.end());
  w32(glb, (uint32_t)out.bin.size()); w32(glb, 0x004E4942); glb.insert(glb.end(), out.bin.begin(), out.bin.end());
  return glb;
}
}  // namespace

bool isVzm(const uint8_t* p, size_t n) {
  if (n >= 4 && p[0] == 0x50 && p[1] == 0x4b && p[2] == 3 && p[3] == 4) {   // zip: нужен manifest.json внутри
    const char k[] = "manifest.json"; for (size_t i = 0; i + sizeof(k) - 1 <= std::min<size_t>(n, 1 << 20); i++) if (!std::memcmp(p + i, k, sizeof(k) - 1)) return true;
    return false;
  }
  return findMark(p, n) >= 0;
}
bool toGlb(const uint8_t* p, size_t n, std::vector<uint8_t>& glb, std::string& err, bool pngImages) {
  try { Files F = readAny(p, n); glb = decodeGlb(F, pngImages); return true; }
  catch (const std::bad_alloc&) { err = "не хватило памяти (файл испорчен или слишком велик)"; }
  catch (const std::exception& e) { err = e.what(); }
  return false;
}
bool list(const uint8_t* p, size_t n, std::vector<Entry>& out, std::string& err) {
  try {
    out.clear();
    if (n >= 2 && p[0] == 0x50 && p[1] == 0x4b) { Files F = readZip(p, n); for (auto& kv : F) out.push_back({kv.first, (uint32_t)kv.second.size(), (uint32_t)kv.second.size(), 0}); return true; }
    std::vector<uint8_t> b = unstuff(p, n); std::vector<Head> hd; readHeads(b, hd);
    for (auto& h : hd) out.push_back({h.name, h.size, h.len, h.method});
    return true;
  } catch (const std::exception& e) { err = e.what(); return false; }
}
bool unpack(const uint8_t* p, size_t n, std::map<std::string, std::vector<uint8_t>>& files, std::string& err) {
  try { files = readAny(p, n); return true; }
  catch (const std::bad_alloc&) { err = "не хватило памяти"; }
  catch (const std::exception& e) { err = e.what(); }
  return false;
}
uint8_t* decodeImage(const uint8_t* p, size_t n, int* w, int* h, std::string* err) {
  try {
    uint32_t m = n >= 4 ? r32(p) : 0;
    if (m == 0x32495A56 || m == 0x314A5A56 || m == 0x314C5A56 || (n >= 4 && !std::memcmp(p, "QPLN", 4))) {
      Img im = decodeOwn(p, n); uint8_t* px = (uint8_t*)malloc(im.d.size()); if (!px) return nullptr;
      std::memcpy(px, im.d.data(), im.d.size()); *w = im.w; *h = im.h; return px;
    }
    if (n >= 12 && !std::memcmp(p, "RIFF", 4) && !std::memcmp(p + 8, "WEBP", 4)) { uint8_t* px = webpDecode(p, n, w, h); if (!px && err) *err = "WebP не читается"; return px; }
    if (n > 0x7FFFFFFF) { if (err) *err = "картинка слишком большая"; return nullptr; }
    int c; uint8_t* px = stbi_load_from_memory(p, (int)n, w, h, &c, 4);
    if (!px && err) *err = n >= 12 && !std::memcmp(p + 4, "ftypavif", 8) ? "AVIF не поддерживается" : stbi_failure_reason();
    return px;
  } catch (const std::bad_alloc&) { if (err) *err = "не хватило памяти"; }
  catch (const std::exception& e) { if (err) *err = e.what(); }
  return nullptr;
}
}  // namespace vzm
