#include "vegetation.h"
#include "../gfx/res.h"
#include <cmath>
#include <algorithm>

namespace veg {
namespace {
const float TAU_ = 6.2831853f;
struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed) { s = seed * 747796405u + 2891336453u; s ^= s >> 16; if (!s) s = 1; for (int i = 0; i < 3; i++) next(); }
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float f() { return (float)(next() >> 8) * (1.f / 16777216.f); }
  float r(float a, float b) { return a + (b - a) * f(); }
  vec3 dir() { float z = r(-1, 1), a = r(0, TAU_), q = std::sqrt(std::max(0.f, 1 - z * z)); return {q * std::cos(a), z, q * std::sin(a)}; }
};
inline vec3 mix3(vec3 a, vec3 b, float t) { return a + (b - a) * t; }
inline float clamp01(float x) { return std::min(std::max(x, 0.f), 1.f); }
inline float smooth(float a, float b, float x) { float t = clamp01((x - a) / (b - a)); return t * t * (3 - 2 * t); }
inline uint8_t u8(float x) { return (uint8_t)std::lround(clamp01(x) * 255.f); }
inline vec3 safeNorm(vec3 v, vec3 fb) { float l = length(v); return l > 1e-6f ? v / l : fb; }
inline float dot(vec2 a, vec2 b) { return a.x * b.x + a.y * b.y; }
inline vec2 normalize(vec2 a) { float l = length(a); return l > 1e-6f ? a * (1 / l) : vec2(0, -1); }
Vertex vtx(vec3 p, vec3 n, float u, float v, vec3 c, float wind) {
  Vertex x; x.px = p.x; x.py = p.y; x.pz = p.z; x.nx = n.x; x.ny = n.y; x.nz = n.z; x.u = u; x.v = v;
  x.col[0] = u8(c.x); x.col[1] = u8(c.y); x.col[2] = u8(c.z); x.col[3] = u8(wind); return x;
}
uint32_t add(MeshData& m, const Vertex& v) { m.v.push_back(v); m.box.add({v.px, v.py, v.pz}); return (uint32_t)m.v.size() - 1; }
}

// ================= трава =================
MeshData grassTile(const GrassParams& P, int variant) {
  MeshData m; Rng R((uint32_t)P.seed * 7919u + (uint32_t)variant * 104729u + 17u);
  int n = std::max(1, (int)std::lround(P.density * TILE * TILE));
  m.v.reserve((size_t)n * 7); m.i.reserve((size_t)n * BLADE_IDX);
  const float lv[4] = {0, .36f, .7f, 1};
  const vec3 up{0, 1, 0};
  for (int b = 0; b < n; b++) {
    // все случайные числа травинки берутся всегда (порядок не зависит от цветков) — плитки разных вариантов независимы
    vec3 o{R.r(-.5f, .5f) * TILE, 0, R.r(-.5f, .5f) * TILE};
    float th = R.r(0, TAU_); vec3 s{std::cos(th), 0, std::sin(th)}, bd{-std::sin(th), 0, std::cos(th)};
    bool flower = R.f() < P.flowers;
    float hr = R.r(-1, 1), wr = R.r(.7f, 1.3f), lr = R.r(.08f, .42f), cr = R.r(-1, 1), dr = R.f(), dm0 = R.r(.35f, .95f), fr = R.r(0, TAU_), fs = R.r(.8f, 1.2f), fc = R.r(.85f, 1.1f);
    float h = P.height * std::max(.2f, 1 + P.heightRand * hr) * (flower ? 1.2f : 1.f);
    float w = P.width * wr * (flower ? .4f : 1.f), lean = lr * h * (flower ? .35f : 1.f);
    float br = 1 + P.colorRand * cr; float dm = dr < P.dryAmount ? dm0 : 0;
    vec3 cb = mix3(P.base, P.dry * .55f, dm) * (br * .5f), ct = mix3(P.tip, P.dry, dm) * br;   // у корня темнее — затенение в гуще
    uint32_t id[7]; int k = 0; vec3 tipP;
    for (int l = 0; l < 4; l++) {
      float t = lv[l]; vec3 c = o + up * (h * t) + bd * (lean * t * t);
      float slope = 2 * lean * t / std::max(h, 1e-3f);   // наклон осевой линии: верхняя сторона смотрит вверх и назад от изгиба
      vec3 nrm = normalize(up * 1.25f + safeNorm(up * slope - bd, up) * .55f);
      vec3 col = mix3(cb, ct, std::pow(t, .8f)); float wind = t * t;
      if (l < 3) { float hw = w * .5f * (1 - std::pow(t, 1.3f)) + .002f;
        id[k++] = add(m, vtx(c - s * hw, nrm, 0, 1 - t, col, wind)); id[k++] = add(m, vtx(c + s * hw, nrm, 1, 1 - t, col, wind)); }
      else { id[k++] = add(m, vtx(c, nrm, .5f, 0, col, wind)); tipP = c; }
    }
    for (int l = 0; l < 2; l++) { uint32_t a0 = id[l * 2], a1 = id[l * 2 + 1], b0 = id[l * 2 + 2], b1 = id[l * 2 + 3]; m.i.insert(m.i.end(), {a0, a1, b0, b0, a1, b1}); }
    m.i.insert(m.i.end(), {id[4], id[5], id[6]});
    if (flower) {   // головка: пять лепестков звёздочкой (ровно BLADE_IDX индексов, как травинка)
      vec3 c = tipP + up * .006f; float rr = .045f * fs; vec3 fcol = P.flower * fc;
      uint32_t ci = add(m, vtx(c, up, .5f, .5f, fcol * .7f + vec3(.25f, .2f, 0), 1));
      for (int p = 0; p < 5; p++) { float a = fr + p * TAU_ / 5;
        uint32_t p0 = add(m, vtx(c + vec3(std::cos(a - .34f), .25f, std::sin(a - .34f)) * rr, up, 0, 0, fcol, 1));
        uint32_t p1 = add(m, vtx(c + vec3(std::cos(a + .34f), .25f, std::sin(a + .34f)) * rr, up, 1, 0, fcol, 1));
        m.i.insert(m.i.end(), {ci, p0, p1}); }
    }
  }
  return m;
}

// ================= текстуры =================
namespace {
struct Canvas {
  int w; std::vector<vec4> px;
  Canvas(int W, vec3 bg) : w(W), px((size_t)W * W, vec4(bg.x, bg.y, bg.z, 0)) {}
  void put(int x, int y, vec3 c, float a) {
    if (a <= 0) return; x = ((x % w) + w) % w; y = ((y % w) + w) % w; vec4& p = px[(size_t)y * w + x];
    p.x += (c.x - p.x) * a; p.y += (c.y - p.y) * a; p.z += (c.z - p.z) * a; p.w = 1 - (1 - p.w) * (1 - a);
  }
};
// отрезок толщиной r0→r1 (веточка, хвоинка)
void segment(Canvas& C, vec2 a, vec2 b, float r0, float r1, vec3 c0, vec3 c1, bool wrap = false) {
  float x0 = std::floor(std::min(a.x, b.x) - std::max(r0, r1) - 2), x1 = std::ceil(std::max(a.x, b.x) + std::max(r0, r1) + 2);
  float y0 = std::floor(std::min(a.y, b.y) - std::max(r0, r1) - 2), y1 = std::ceil(std::max(a.y, b.y) + std::max(r0, r1) + 2);
  vec2 ab = b - a; float L2 = std::max(dot(ab, ab), 1e-6f);
  for (int y = (int)y0; y <= (int)y1; y++) for (int x = (int)x0; x <= (int)x1; x++) {
    if (!wrap && (x < 0 || y < 0 || x >= C.w || y >= C.w)) continue;
    vec2 q{x + .5f - a.x, y + .5f - a.y}; float t = clamp01(dot(q, ab) / L2); vec2 d = q - ab * t;
    float r = r0 + (r1 - r0) * t, cov = clamp01(r + .5f - std::sqrt(dot(d, d)));
    C.put(x, y, mix3(c0, c1, t), cov);
  }
}
// лист: основание, направление, длина и ширина (пиксели), форма: 0 — овальный, 1 — берёзовый (треугольно-яйцевидный, зубчатый)
void leafShape(Canvas& C, vec2 base, vec2 dir, float len, float wid, vec3 col, int shape) {
  vec2 nr{-dir.y, dir.x}; float ext = len + wid;
  int x0 = (int)std::floor(base.x - ext), x1 = (int)std::ceil(base.x + ext), y0 = (int)std::floor(base.y - ext), y1 = (int)std::ceil(base.y + ext);
  for (int y = std::max(y0, 0); y <= std::min(y1, C.w - 1); y++) for (int x = std::max(x0, 0); x <= std::min(x1, C.w - 1); x++) {
    vec2 q{x + .5f - base.x, y + .5f - base.y}; float u = dot(q, dir), v = dot(q, nr), t = u / len;
    if (t < -.02f || t > 1.02f) continue;
    float tc = clamp01(t), prof;
    if (shape == 0) prof = std::pow(std::max(std::sin(3.14159f * tc), 0.f), .72f) * (1 - .28f * tc);
    else { prof = tc < .32f ? std::sin(tc / .32f * 1.5708f) : std::pow(1 - (tc - .32f) / .68f, .85f); prof *= 1 + .06f * std::sin(tc * 60.f); }   // зубчики по краю
    float r = wid * .5f * prof, d = std::fabs(v) - r;
    float cov = clamp01(.5f - d); if (cov <= 0) continue;
    float rib = std::exp(-v * v / 2.2f);
    float vp = t * 8.f - std::fabs(v) / std::max(wid, 1.f) * 2.6f, vl = std::fabs(vp - std::floor(vp) - .5f), vein = smooth(.38f, .48f, vl) * (1 - rib);
    float edge = std::fabs(v) / std::max(r, 1e-3f);
    vec3 c = col * ((.78f + .34f * tc) * (1 + .16f * rib) * (1 + .07f * vein) * (.9f + .14f * edge));
    C.put(x, y, c, cov);
  }
}
// мипы с сохранением плотности: доля «непрозрачных» (альфа ≥ ½) на каждом уровне — как на исходном (листва не тает вдали)
std::vector<std::vector<uint8_t>> coverageMips(const Canvas& C, bool srgb) {
  auto enc = [srgb](float x) { x = clamp01(x); return srgb ? (x <= .0031308f ? x * 12.92f : 1.055f * std::pow(x, 1 / 2.4f) - .055f) : x; };
  std::vector<vec4> cur = C.px; int w = C.w;
  auto cover = [](const std::vector<vec4>& p, float s) { size_t n = 0; for (auto& q : p) if (q.w * s >= .5f) n++; return (float)n / (float)p.size(); };
  float c0 = cover(cur, 1);
  std::vector<std::vector<uint8_t>> out;
  for (;;) {
    float sc = 1;
    if (w != C.w) { float lo = .5f, hi = 6; for (int it = 0; it < 18; it++) { float mid = (lo + hi) * .5f; if (cover(cur, mid) < c0) lo = mid; else hi = mid; } sc = hi; }
    std::vector<uint8_t> b((size_t)w * w * 4);
    for (size_t i = 0; i < cur.size(); i++) { b[i * 4] = u8(enc(cur[i].x)); b[i * 4 + 1] = u8(enc(cur[i].y)); b[i * 4 + 2] = u8(enc(cur[i].z)); b[i * 4 + 3] = u8(cur[i].w * sc); }
    out.push_back(std::move(b));
    if (w == 1) break;
    int nw = w / 2; std::vector<vec4> nx((size_t)nw * nw);
    for (int y = 0; y < nw; y++) for (int x = 0; x < nw; x++) {
      const vec4 &a = cur[(size_t)(2 * y) * w + 2 * x], &b2 = cur[(size_t)(2 * y) * w + 2 * x + 1], &c = cur[(size_t)(2 * y + 1) * w + 2 * x], &d = cur[(size_t)(2 * y + 1) * w + 2 * x + 1];
      nx[(size_t)y * nw + x] = vec4((a.x + b2.x + c.x + d.x) * .25f, (a.y + b2.y + c.y + d.y) * .25f, (a.z + b2.z + c.z + d.z) * .25f, (a.w + b2.w + c.w + d.w) * .25f);
    }
    cur.swap(nx); w = nw;
  }
  return out;
}
// бесшовный шум значений (период p клеток по x и y)
float hashf(int x, int y, uint32_t s) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; return (float)((h ^ (h >> 16)) & 0xffffff) / 16777216.f; }
float vnoise(float x, float y, int px, int py, uint32_t s) {
  int xi = (int)std::floor(x), yi = (int)std::floor(y); float fx = x - xi, fy = y - yi; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
  auto H = [&](int a, int b) { return hashf(((a % px) + px) % px, ((b % py) + py) % py, s); };
  float a = H(xi, yi), b = H(xi + 1, yi), c = H(xi, yi + 1), d = H(xi + 1, yi + 1);
  return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
float fbm(float u, float v, int px, int py, uint32_t s, int oct) {   // u, v в [0,1)
  float r = 0, amp = .5f, norm = 0;
  for (int o = 0; o < oct; o++) { r += vnoise(u * px, v * py, px, py, s + o * 101u) * amp; norm += amp; amp *= .5f; px *= 2; py *= 2; }
  return r / norm;
}
struct BarkMaps { std::vector<float> h; std::vector<vec3> c; int w = 256; };
BarkMaps barkMaps(int type) {
  BarkMaps B; int W = B.w; B.h.resize((size_t)W * W); B.c.resize((size_t)W * W);
  Rng R(911u + type);
  if (type == BIRCH) {
    // белая кора: лёгкий серый шум, тёмные горизонтальные чёрточки (чечевички) и редкие пятна
    for (int y = 0; y < W; y++) for (int x = 0; x < W; x++) { float u = (x + .5f) / W, v = (y + .5f) / W;
      float n = fbm(u, v, 8, 3, 5u, 4); B.c[(size_t)y * W + x] = vec3(.92f, .9f, .86f) * (.9f + .14f * n); B.h[(size_t)y * W + x] = .6f + .2f * n; }
    for (int k = 0; k < 90; k++) {
      float cx = R.r(0, (float)W), cy = R.r(0, (float)W), len = R.r(8, 46), th = R.r(1, 3.2f); float dark = R.r(.08f, .35f);
      for (int y = (int)(cy - th - 2); y <= (int)(cy + th + 2); y++) for (int x = (int)(cx - len * .5f - 2); x <= (int)(cx + len * .5f + 2); x++) {
        float dx = std::max(std::fabs(x + .5f - cx) - len * .5f, 0.f), dy = std::fabs(y + .5f - cy), sh = std::sqrt(dx * dx + dy * dy) - th * (1 - std::fabs(x + .5f - cx) / (len * .5f + 1) * .6f);
        float a = clamp01(.5f - sh); if (a <= 0) continue; size_t i = (size_t)((y % W + W) % W) * W + (size_t)((x % W + W) % W);
        B.c[i] = mix3(B.c[i], vec3(dark, dark * .95f, dark * .9f), a); B.h[i] = B.h[i] * (1 - a * .7f); }
    }
    for (int k = 0; k < 7; k++) {   // крупные тёмные пятна
      float cx = R.r(0, (float)W), cy = R.r(0, (float)W), rx = R.r(10, 30), ry = R.r(4, 10);
      for (int y = (int)(cy - ry - 2); y <= (int)(cy + ry + 2); y++) for (int x = (int)(cx - rx - 2); x <= (int)(cx + rx + 2); x++) {
        float dx = (x + .5f - cx) / rx, dy = (y + .5f - cy) / ry; float n = fbm((x + .5f) / W, (y + .5f) / W, 16, 16, 77u, 3);
        float a = clamp01((1 - std::sqrt(dx * dx + dy * dy)) * 3 + (n - .5f) * 2); if (a <= 0) continue; size_t i = (size_t)((y % W + W) % W) * W + (size_t)((x % W + W) % W);
        B.c[i] = mix3(B.c[i], vec3(.12f, .11f, .1f), a * .85f); B.h[i] *= 1 - a * .3f; }
    }
    return B;
  }
  // обычная кора: продольные волокна и трещины (у ели — короче, «чешуйками»)
  bool con = type == CONIFER;
  for (int y = 0; y < W; y++) for (int x = 0; x < W; x++) {
    float u = (x + .5f) / W, v = (y + .5f) / W;
    float fib = fbm(u, v, con ? 10 : 16, con ? 6 : 2, 3u, 4);
    float cr = fbm(u + .37f * fbm(u, v, 4, 4, 9u, 2), v, con ? 6 : 7, con ? 4 : 2, 21u, 4);
    float ridge = 1 - std::fabs(cr * 2 - 1); float crack = smooth(.72f, .93f, ridge);
    float hgt = .55f * fib + .45f * (1 - crack);
    B.h[(size_t)y * W + x] = hgt;
    float tone = (.62f + .5f * fib) * (1 - .62f * crack);
    vec3 c = con ? vec3(1.f, .86f, .78f) : vec3(.95f, .93f, .9f);
    B.c[(size_t)y * W + x] = c * tone;
  }
  return B;
}
}
uint32_t leafTexture(int type) {
  static uint32_t s_tex[3] = {0, 0, 0}; type = std::min(std::max(type, 0), 2);
  if (s_tex[type]) return s_tex[type];
  const int W = 512; Rng R(1234u + type * 77u);
  // цвета светлые: оттенок даёт цвет вершин (параметры дерева, осень)
  vec3 bg = type == CONIFER ? vec3(.55f, .7f, .55f) : vec3(.78f, .9f, .6f);
  Canvas C(W, bg); vec3 twig{.5f, .42f, .33f};
  auto bez = [](vec2 a, vec2 b, vec2 c, float t) { float s = 1 - t; return a * (s * s) + b * (2 * s * t) + c * (t * t); };
  if (type == CONIFER) {
    // лапа ели: центральная веточка, четыре пары боковых, хвоинки по обе стороны каждой
    struct Tw { vec2 a, b; float r; }; std::vector<Tw> tw;
    vec2 a{256, 506}, b{250, 18}; tw.push_back({a, b, 4.f});
    for (int k = 0; k < 4; k++) { float f = .2f + .19f * k; vec2 p = a + (b - a) * f; float L = 200 - 32 * k;
      for (int sd = -1; sd <= 1; sd += 2) { vec2 d = normalize(vec2(sd * 1.f, -1.05f)); vec2 e = p + d * L; e.x = std::min(std::max(e.x, 18.f), (float)W - 18); e.y = std::max(e.y, 18.f); tw.push_back({p, e, 2.6f}); } }
    for (auto& t : tw) {
      vec2 d = normalize(t.b - t.a), nr{-d.y, d.x}; float L = length(t.b - t.a);
      for (float s = 10; s < L - 4; s += 4.2f) {
        vec2 p = t.a + d * s; float nl = R.r(30, 42) * (1 - .35f * s / L);
        for (int sd = -1; sd <= 1; sd += 2) { vec2 nd = normalize(d * .62f + nr * (sd * .78f)); vec2 jt{R.r(-1.5f, 1.5f), R.r(-1.5f, 1.5f)};
          float g = R.r(.8f, 1.12f); vec3 c0 = vec3(.42f, .58f, .45f) * g, c1 = vec3(.62f, .78f, .58f) * g;
          segment(C, p + jt, p + jt + nd * nl, 1.6f, .45f, c0, c1); }
      }
      segment(C, t.a, t.b, t.r, t.r * .45f, twig * .8f, twig);
    }
  } else {
    // кисть листьев на веточке: листья поочерёдно слева/справа, на конце — верхушечный
    bool birch = type == BIRCH; const int nTw = 3;
    // три веточки веером из нижней середины: листья мельче (≈ ладонь при карточке ~0.9 м)
    const vec2 ends[3] = {{92, 120}, {262, 40}, {430, 130}}, mids[3] = {{150, 330}, {240, 260}, {372, 320}};
    for (int tI = 0; tI < nTw; tI++) {
      vec2 a{256.f + (tI - 1) * 14.f, 508}, c = ends[tI], m = mids[tI];
      if (birch) { c.y += 70; m.y += 40; }
      int nL = birch ? 9 : 8; std::vector<vec2> pts; for (int k = 0; k <= 20; k++) pts.push_back(bez(a, m, c, k / 20.f));
      for (int k = 0; k + 1 < (int)pts.size(); k++) segment(C, pts[k], pts[k + 1], 3.f - 2.f * k / 20.f, 3.f - 2.f * (k + 1) / 20.f, twig * .85f, twig);
      for (int l = 0; l <= nL; l++) {
        float f = l == nL ? 1.f : .14f + .8f * l / nL; vec2 p = bez(a, m, c, f), p2 = bez(a, m, c, std::min(f + .02f, 1.f));
        vec2 d = normalize(p2 - p); if (l == nL) d = normalize(c - m);
        float side = l == nL ? 0.f : (l % 2 ? 1.f : -1.f), ang = side * R.r(.55f, 1.0f);
        vec2 ld{d.x * std::cos(ang) - d.y * std::sin(ang), d.x * std::sin(ang) + d.y * std::cos(ang)};
        if (f < .3f && tI != 1) continue;   // у основания боковых веточек — без листьев (не густо у черешка)
        float len = (birch ? R.r(62, 84) : R.r(88, 118)) * (1 - .22f * f), wid = len * (birch ? .66f : .5f);
        // лист не выходит за край картинки
        vec2 tip = p + ld * len; float k = 1; if (tip.x < 10) k = std::min(k, (p.x - 10) / std::max(p.x - tip.x, 1.f)); if (tip.x > W - 10) k = std::min(k, (W - 10 - p.x) / std::max(tip.x - p.x, 1.f));
        if (tip.y < 10) k = std::min(k, (p.y - 10) / std::max(p.y - tip.y, 1.f)); if (tip.y > W - 10) k = std::min(k, (W - 10 - p.y) / std::max(tip.y - p.y, 1.f));
        len *= std::max(k, .45f); wid = std::min(wid, len * .7f);
        float g = R.r(.82f, 1.12f); vec3 col = (birch ? vec3(.86f, .97f, .62f) : vec3(.8f, .94f, .62f)) * g; if (R.f() < .18f) col = col * vec3(1.08f, 1.f, .82f);
        vec2 stalk = p + ld * (birch ? 10.f : 7.f); segment(C, p, stalk, 1.6f, 1.2f, twig, col * .8f);
        leafShape(C, stalk, ld, len, wid, col, birch ? 1 : 0);
      }
    }
  }
  s_tex[type] = texFromMips(coverageMips(C, true), W, W, true, GL_CLAMP_TO_EDGE);
  return s_tex[type];
}
uint32_t barkTexture(int type) {
  static uint32_t s_tex[3] = {0, 0, 0}; type = std::min(std::max(type, 0), 2);
  if (s_tex[type]) return s_tex[type];
  BarkMaps B = barkMaps(type); int W = B.w; std::vector<uint8_t> px((size_t)W * W * 4);
  auto enc = [](float x) { x = clamp01(x); return x <= .0031308f ? x * 12.92f : 1.055f * std::pow(x, 1 / 2.4f) - .055f; };
  for (size_t i = 0; i < B.c.size(); i++) { px[i * 4] = u8(enc(B.c[i].x)); px[i * 4 + 1] = u8(enc(B.c[i].y)); px[i * 4 + 2] = u8(enc(B.c[i].z)); px[i * 4 + 3] = 255; }
  s_tex[type] = texFromRGBA(px.data(), W, W, true);
  return s_tex[type];
}
uint32_t barkNormal(int type) {
  static uint32_t s_tex[3] = {0, 0, 0}; type = std::min(std::max(type, 0), 2);
  if (s_tex[type]) return s_tex[type];
  BarkMaps B = barkMaps(type); int W = B.w; std::vector<uint8_t> px((size_t)W * W * 4);
  auto H = [&](int x, int y) { return B.h[(size_t)((y % W + W) % W) * W + (size_t)((x % W + W) % W)]; };
  float k = type == BIRCH ? 2.f : 5.f;
  for (int y = 0; y < W; y++) for (int x = 0; x < W; x++) {
    float dx = (H(x + 1, y) - H(x - 1, y)) * k, dy = (H(x, y + 1) - H(x, y - 1)) * k; vec3 n = normalize(vec3(-dx, -dy, 1));
    size_t i = (size_t)y * W + x; px[i * 4] = u8(n.x * .5f + .5f); px[i * 4 + 1] = u8(n.y * .5f + .5f); px[i * 4 + 2] = u8(n.z * .5f + .5f); px[i * 4 + 3] = 255;
  }
  s_tex[type] = texFromRGBA(px.data(), W, W, false);
  return s_tex[type];
}

// ================= деревья =================
namespace {
struct Branch { std::vector<vec3> p; std::vector<float> r, w; int level = 0; float tint = 0, bright = 1; };
// труба по точкам (кольца с переносом рамки без закручивания); u — повторов текстуры по кругу, v — метры вдоль / 0.7
void tube(MeshData& m, const Branch& B, int step, int seg, vec3 col, float uRep) {
  std::vector<int> ix; for (int i = 0; i < (int)B.p.size(); i += step) ix.push_back(i); if (ix.back() != (int)B.p.size() - 1) ix.push_back((int)B.p.size() - 1);
  size_t n = ix.size(); if (n < 2) return;
  std::vector<vec3> T(n); for (size_t i = 0; i < n; i++) T[i] = safeNorm(B.p[ix[std::min(i + 1, n - 1)]] - B.p[ix[i > 0 ? i - 1 : 0]], {0, 1, 0});
  auto perp = [](vec3 t) { return std::fabs(t.y) < .95f ? normalize(cross(t, vec3(0, 1, 0))) : normalize(cross(t, vec3(1, 0, 0))); };
  vec3 N = perp(T[0]); float vacc = 0; uint32_t base = (uint32_t)m.v.size();
  for (size_t i = 0; i < n; i++) {
    if (i) { N = N - T[i] * dot(N, T[i]); N = safeNorm(N, perp(T[i])); vacc += length(B.p[ix[i]] - B.p[ix[i - 1]]); }
    vec3 Bn = cross(T[i], N);
    for (int k = 0; k <= seg; k++) { float a = k * TAU_ / seg; vec3 d = N * std::cos(a) + Bn * std::sin(a);
      add(m, vtx(B.p[ix[i]] + d * B.r[ix[i]], d, (float)k / seg * uRep, vacc / .7f, col, B.w[ix[i]])); }
  }
  for (size_t i = 0; i + 1 < n; i++) for (int k = 0; k < seg; k++) {
    uint32_t a0 = base + (uint32_t)(i * (seg + 1) + k), a1 = a0 + 1, b0 = a0 + seg + 1, b1 = b0 + 1;
    m.i.insert(m.i.end(), {a0, a1, b0, b0, a1, b1});
  }
}
// карточка листвы: основание b, ось a (к кончику), сторона s; нормали — от центра кроны (мягкий объём), u/v — по текстуре кисти
void card(MeshData& m, vec3 b, vec3 a, vec3 s, float len, float wid, vec3 col, float wind, vec3 ctr, float nrmFace) {
  vec3 fn = cross(s, a); if (dot(fn, b + a * (len * .5f) - ctr) < 0) fn = -fn;
  vec3 P[4] = {b - s * (wid * .5f), b + s * (wid * .5f), b + a * len + s * (wid * .5f), b + a * len - s * (wid * .5f)};
  float U[4] = {0, 1, 1, 0}, V[4] = {1, 1, 0, 0};
  uint32_t id[4];
  for (int k = 0; k < 4; k++) { vec3 n = safeNorm(safeNorm(P[k] - ctr, {0, 1, 0}) + fn * nrmFace, {0, 1, 0}); id[k] = add(m, vtx(P[k], n, U[k], V[k], col, wind)); }
  m.i.insert(m.i.end(), {id[0], id[1], id[2], id[0], id[2], id[3]});
}
}
void tree(const TreeParams& P, int lod, MeshData& wood, MeshData& leaves) {
  wood = MeshData(); leaves = MeshData(); lod = std::min(std::max(lod, 0), 2);
  Rng R((uint32_t)P.seed * 9973u + 11u);
  const float H = std::max(P.height, .5f), TR = std::max(P.trunk, .02f), S = H / 7.f;   // S — масштаб относительно «типичного» дерева
  const bool con = P.type == CONIFER, birch = P.type == BIRCH;
  std::vector<Branch> br;
  // ---- ствол ----
  float top = con ? H : H * (birch ? .78f : .68f);
  vec2 lean{R.r(-1, 1) * (con ? .01f : .035f) * H, R.r(-1, 1) * (con ? .01f : .035f) * H}; float wob = R.r(0, 6.28f);
  auto trunkAt = [&](float t) { float wb = con ? .003f : .012f; return vec3(lean.x * t * t + std::sin(t * 5 + wob) * wb * H * t, top * t, lean.y * t * t + std::cos(t * 4 + wob) * wb * H * t); };
  auto trunkR = [&](float t) { float r = TR * (con ? std::pow(1 - t, .9f) + .03f : 1 - .6f * t); return r * (1 + .6f * std::exp(-t * 18)); };
  auto trunkW = [&](float t) { return .3f * t * t * top / H; };
  { Branch b; b.level = 0; for (int k = 0; k <= 16; k++) { float t = k / 16.f; b.p.push_back(trunkAt(t)); b.r.push_back(trunkR(t)); b.w.push_back(trunkW(t)); } br.push_back(b); }
  struct Anchor { vec3 p, d; float w; }; std::vector<Anchor> anchors;
  if (!con) {
    // ---- ветви первого порядка (по золотому углу), на них — второго; концы — места для листвы ----
    int n1 = birch ? 10 : 8; float h0a = birch ? .42f : .36f;
    for (int i = 0; i < n1; i++) {
      float h0 = h0a + (.93f - h0a) * (i + R.r(0, .7f)) / n1, u = (h0 - h0a) / (.93f - h0a);
      vec3 a0 = trunkAt(h0); float r0 = trunkR(h0), az = i * 2.39996f + R.r(-.35f, .35f);
      float pitch = (birch ? .8f : .3f) + (birch ? .7f : .75f) * u + R.r(-.15f, .15f);
      float len = H * (birch ? .3f : .46f) * P.crown * (1.12f - .6f * u) * R.r(.85f, 1.1f);
      vec3 d{std::cos(az) * std::cos(pitch), std::sin(pitch), std::sin(az) * std::cos(pitch)};
      Branch b; b.level = 1; vec3 p = a0; float wb = trunkW(h0);
      for (int k = 0; k <= 8; k++) { float t = k / 8.f; b.p.push_back(p); b.r.push_back(std::max(r0 * (birch ? .42f : .52f) * (1 - .85f * t), .006f * S)); b.w.push_back(wb + .42f * t);
        vec3 bend = birch ? vec3(0, t > .45f ? -.3f : .06f, 0) : vec3(0, .11f, 0); vec3 jit = R.dir() * .1f;
        d = normalize(d + bend + jit); p = p + d * (len / 8); }
      br.push_back(b);
      for (int k = 4; k <= 8; k++) anchors.push_back({b.p[k], d, b.w[k]});
      // второй порядок
      int n2 = birch ? 6 : 5;
      for (int j = 0; j < n2; j++) {
        float t2 = .28f + .62f * (j + R.r(0, .5f)) / n2; int ki = std::min((int)(t2 * 8), 7); float ft = t2 * 8 - ki;
        vec3 q = b.p[ki] + (b.p[ki + 1] - b.p[ki]) * ft, bd = safeNorm(b.p[ki + 1] - b.p[ki], d);
        vec3 side = safeNorm(cross(bd, vec3(0, 1, 0)), {1, 0, 0}) * ((j % 2) ? 1.f : -1.f);
        vec3 d2 = normalize(bd * .55f + side * .75f + vec3(0, birch ? -.45f : .22f, 0) + R.dir() * .25f);
        float l2 = len * (birch ? .5f : .42f) * (1 - .45f * t2) * R.r(.8f, 1.15f);
        Branch c; c.level = 2; vec3 p2 = q; float r2 = std::max(b.r[ki] * .55f, .005f * S);
        for (int k = 0; k <= 4; k++) { float t = k / 4.f; c.p.push_back(p2); c.r.push_back(std::max(r2 * (1 - .8f * t), .004f * S)); c.w.push_back(b.w[ki] + .3f * t);
          d2 = normalize(d2 + vec3(0, birch ? -.18f : .06f, 0) + R.dir() * .08f); p2 = p2 + d2 * (l2 / 4); }
        br.push_back(c);
        for (int k = 1; k <= 4; k++) anchors.push_back({c.p[k], d2, c.w[k]});
      }
    }
    // вершина: продолжение ствола вверх
    { vec3 a0 = trunkAt(1); Branch b; b.level = 1; vec3 p = a0, d = normalize(vec3(R.r(-.15f, .15f), 1, R.r(-.15f, .15f))); float len = H - top;
      for (int k = 0; k <= 8; k++) { float t = k / 8.f; b.p.push_back(p); b.r.push_back(std::max(trunkR(1) * (1 - .9f * t), .005f * S)); b.w.push_back(trunkW(1) + .35f * t); d = normalize(d + R.dir() * .06f); p = p + d * (len / 8); }
      br.push_back(b); for (int k = 3; k <= 8; k++) anchors.push_back({b.p[k], d, b.w[k]}); }
  } else {
    // ---- ель: мутовки по 5–6 ветвей, нижние длиннее и свисают ----
    int nw = 18;
    for (int wI = 0; wI < nw; wI++) {
      float t = .1f + .86f * (wI + R.r(-.25f, .25f)) / nw; vec3 a0 = trunkAt(t); int nb = 5 + (R.f() < .5f ? 1 : 0); float az0 = R.r(0, TAU_);
      float u = (t - .1f) / .86f, len = H * .3f * P.crown * std::pow(std::max(1 - u, 0.f), .85f) + .12f * S;
      for (int k = 0; k < 6; k++) {
        float az = az0 + k * TAU_ / nb + R.r(-.25f, .25f), pitch = R.r(-.3f, .05f) - .18f * (1 - u), tint = R.f(), bright = R.r(.85f, 1.1f);
        if (k >= nb) continue;   // случайные числа взяты всегда — форма не зависит от числа ветвей мутовки
        vec3 d{std::cos(az) * std::cos(pitch), std::sin(pitch), std::sin(az) * std::cos(pitch)};
        Branch b; b.level = 1; b.tint = tint; b.bright = bright; float wb = trunkW(t);
        for (int q = 0; q <= 4; q++) { float s = q / 4.f; vec3 p = a0 + d * (len * s) + vec3(0, len * (.16f * s * s - .1f * s), 0);
          b.p.push_back(p); b.r.push_back(std::max(trunkR(t) * .3f * (1 - .8f * s), .005f * S)); b.w.push_back(wb + .5f * s); }
        br.push_back(b);
      }
    }
  }
  // ---- древесина ----
  vec3 barkC = P.bark; float uRep = std::max(1.f, std::round(TAU_ * TR / .55f));
  for (auto& b : br) {
    if (b.level == 2 && lod > 0) continue;            // мелкие ветки вдали не видны за листвой
    if (con && b.level == 1 && lod > 0) continue;     // у ели ветви вдали скрыты лапами
    int seg = b.level == 0 ? (lod == 0 ? 10 : lod == 1 ? 7 : 5) : b.level == 1 ? (lod == 0 ? 6 : 4) : 4;
    int step = b.level == 0 ? (lod == 0 ? 1 : lod == 1 ? 2 : 4) : (lod == 0 ? 1 : 2);
    tube(wood, b, step, seg, barkC, b.level == 0 ? uRep : std::max(1.f, uRep * .5f));
  }
  // ---- листва ----
  AABB ab; for (auto& a : anchors) ab.add(a.p);
  vec3 ctr = con ? vec3(0, H * .45f, 0) : (ab.valid() ? (ab.lo + ab.hi) * .5f : vec3(0, H * .6f, 0));
  float crownR = con ? H * .35f : (ab.valid() ? length(ab.hi - ab.lo) * .35f : H * .3f);
  float lodS = lod == 0 ? 1.f : lod == 1 ? 1.42f : 2.f; int stepC = 1 << lod;
  Rng L((uint32_t)P.seed * 31u + 7u);
  if (!con) {
    // крона — «облака» листвы вокруг концов ветвей (как кучевые облака): карточки ближе к поверхности облака, внутри темнее
    struct Lobe { vec3 c; float r, w; }; std::vector<Lobe> lobes; float vol = 0;
    for (auto& b : br) { if (b.level != 1) continue; size_t n = b.p.size(); vec3 c = b.p[n * 3 / 4]; float len = 0; for (size_t k = 1; k < n; k++) len += length(b.p[k] - b.p[k - 1]);
      float r = std::max(len * (birch ? .42f : .55f), .4f * S); lobes.push_back({c + vec3(0, r * (birch ? -.1f : .15f), 0), r, b.w[n * 3 / 4]}); vol += r * r * r; }
    for (auto& b : br) { if (b.level != 2 || birch) continue; vec3 c = b.p.back(); float r = .7f * S; lobes.push_back({c, r, b.w.back()}); vol += r * r * r; }   // мелкие облачка на концах веточек
    int nc = (int)std::lround((birch ? 420 : 480) * std::max(P.leafDensity, .05f));
    float base = (birch ? .62f : .9f) * P.leafSize * S;
    for (int c = 0; c < nc; c++) {
      float pick = L.f() * vol; vec3 jd = L.dir(), rv = L.dir(); float ru = L.f(), sz = L.r(.75f, 1.25f), tint = L.f(), bright = L.r(.85f, 1.12f);
      if (lobes.empty() || c % stepC) continue;   // дальние уровни: каждая 2-я/4-я карточка того же набора, но крупнее
      size_t li = 0; for (float acc = 0; li < lobes.size(); li++) { acc += lobes[li].r * lobes[li].r * lobes[li].r; if (acc >= pick) break; } li = std::min(li, lobes.size() - 1);
      const Lobe& Lb = lobes[li]; float rf = .45f + .55f * std::cbrt(ru);   // ближе к поверхности облака
      vec3 pos = Lb.c + jd * (Lb.r * rf); if (pos.y < top * .55f) pos.y = top * .55f + (pos.y - top * .55f) * .3f;   // не ниже середины ствола
      vec3 outL = safeNorm(pos - Lb.c, {0, 1, 0}), outC = safeNorm(pos - ctr, {0, 1, 0});
      vec3 a = safeNorm(outL * .8f + rv * .5f + vec3(0, birch ? -.7f : -.15f, 0), {0, 1, 0});
      vec3 s = safeNorm(cross(a, rv), safeNorm(cross(a, vec3(0, 1, 0)), {1, 0, 0}));
      float len = base * sz * lodS, wid = len;
      float ao = (.35f + .65f * rf * rf) * (.7f + .3f * clamp01((pos.y - ctr.y) / std::max(crownR, 1e-3f) + .6f));
      vec3 col = mix3(P.leaf, P.leaf2, tint) * (bright * ao);
      vec3 cN = Lb.c - (outC * (Lb.r * .6f));   // нормали: смесь «облака» и всей кроны
      card(leaves, pos - a * (len * .3f), a, s, len, wid, col, std::min(Lb.w + .3f, 1.f), cN, .3f);
    }
  } else {
    // лапы ели вдоль каждой ветви; вдали — меньше карточек, но длиннее
    for (auto& b : br) {
      if (b.level != 1) continue;
      vec3 a0 = b.p.front(), a1 = b.p.back(); float len = length(a1 - a0); if (len < 1e-3f) continue;
      int nc0 = 2 + (int)(len / (.55f * S)), nc = std::max(1, nc0 >> lod);
      vec3 col = mix3(P.leaf, P.leaf2, b.tint) * b.bright;
      for (int j = 0; j < nc; j++) {
        float s0 = (float)j / nc, s1 = (float)(j + 1) / nc;
        auto at = [&](float s) { float x = s * 4; int k = std::min((int)x, 3); float f = x - k; return b.p[k] + (b.p[k + 1] - b.p[k]) * f; };
        vec3 p0 = at(std::max(s0 - .08f, 0.f)), p1 = at(std::min(s1 + .12f, 1.f)), ax = safeNorm(p1 - p0, {1, 0, 0});
        float clen = length(p1 - p0) * 1.15f, wid = (len * .55f + .3f * S) * (1 - .4f * s0) * (lod ? 1.15f : 1.f);
        vec3 side = safeNorm(cross(ax, vec3(0, 1, 0)), {1, 0, 0}); float roll = (j % 2 ? .32f : -.32f);
        vec3 up2 = cross(side, ax); vec3 sr = side * std::cos(roll) + up2 * std::sin(roll);
        float ao = .5f + .5f * clamp01(s0 + .25f);
        card(leaves, p0, ax, sr, clen, wid, col * ao, std::min(b.w[std::min((int)(s0 * 4), 4)] + .2f, 1.f), {a0.x, p0.y + .3f * S, a0.z}, .4f);
        if (lod == 0 && j % 2 == 0) card(leaves, p0, ax, up2, clen, wid * .7f, col * (ao * .9f), std::min(b.w[std::min((int)(s0 * 4), 4)] + .2f, 1.f), {a0.x, p0.y + .3f * S, a0.z}, .4f);
      }
    }
    // макушка: две скрещенные вертикальные карточки
    vec3 tp = trunkAt(.9f); float tl = H * .14f * lodS * .8f;
    for (int k = 0; k < 2; k++) { vec3 s = k ? vec3(0, 0, 1) : vec3(1, 0, 0); card(leaves, tp, {0, 1, 0}, s, tl, tl * .6f, P.leaf2, .55f, {0, tp.y, 0}, .5f); }
  }
}
}
