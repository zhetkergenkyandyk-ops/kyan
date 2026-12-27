#include "life.h"
#include "core/jobs.h"
#include "gfx/res.h"
#include <algorithm>

// плавная кривая по опорным точкам (Катмулл — Ром): рога, бивни и хвосты без изломов
static void curve(std::vector<vec3>& p, std::vector<float>& r, int parts = 4) {
  if (p.size() < 3) return;
  std::vector<vec3> q; std::vector<float> w; const int n = (int)p.size();
  for (int i = 0; i + 1 < n; i++) {
    vec3 a = p[std::max(0, i - 1)], b = p[i], c = p[i + 1], d = p[std::min(n - 1, i + 2)];
    for (int k = 0; k < parts; k++) {
      float t = (float)k / parts, t2 = t * t, t3 = t2 * t;
      q.push_back((b * 2.f + (c - a) * t + (a * 2.f - b * 5.f + c * 4.f - d) * t2 + (b * 3.f - a - c * 3.f + d) * t3) * .5f);
      w.push_back(lerpf(r[i], r[i + 1], t));
    }
  }
  q.push_back(p.back()); w.push_back(r.back()); p = std::move(q); r = std::move(w);
}
static MeshData tube(std::vector<vec3> p, std::vector<float> r, int sides) {
  curve(p, r, p.size() > 10 ? 2 : 4);
  return mg::tube(p, r, sides >= 5 ? std::max(sides, 12) : sides);
}

// ---------------- шум 3D ----------------
static float hash3(int x, int y, int z, uint32_t s) { return (hashU((uint32_t)x * 73856093u ^ hashU((uint32_t)y * 19349663u ^ hashU((uint32_t)z * 83492791u ^ s))) >> 8) / 16777216.f; }
static float vnoise3(vec3 p, uint32_t s) {
  int ix = (int)std::floor(p.x), iy = (int)std::floor(p.y), iz = (int)std::floor(p.z); float u = p.x - ix, v = p.y - iy, w = p.z - iz;
  u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v); w = w * w * (3 - 2 * w);
  auto L = [&](int k) { return lerpf(lerpf(hash3(ix, iy, iz + k, s), hash3(ix + 1, iy, iz + k, s), u), lerpf(hash3(ix, iy + 1, iz + k, s), hash3(ix + 1, iy + 1, iz + k, s), u), v); };
  return lerpf(L(0), L(1), w);
}
// расстояние до ближайшей точки решётки Вороного: чешуя и пятна
static float cells(vec3 p, uint32_t s) {
  int ix = (int)std::floor(p.x), iy = (int)std::floor(p.y), iz = (int)std::floor(p.z); float best = 9;
  for (int k = -1; k <= 1; k++) for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
    vec3 c{ix + i + hash3(ix + i, iy + j, iz + k, s), iy + j + hash3(ix + i, iy + j, iz + k, s + 1), iz + k + hash3(ix + i, iy + j, iz + k, s + 2)};
    vec3 d = c - p; best = std::min(best, dot(d, d));
  }
  return std::sqrt(best);
}

// ---------------- поверхность вокруг скелета ----------------
static float segDist(vec3 p, const Bone& b, float* tOut = nullptr) {
  vec3 ab = b.b - b.a; float l2 = dot(ab, ab); float t = l2 > 1e-8f ? saturate(dot(p - b.a, ab) / l2) : 0;
  if (tOut) *tOut = t;
  return length(p - b.a - ab * t) - lerpf(b.ra, b.rb, t);
}

struct SkinDef { vec3 base, belly, pattern, back; int style = 0; float freq = 3, bump = 0, bumpFreq = 20; uint32_t seed = 1; float height = 1, blend = .45f; bool aquatic = false; };

static vec3 skinColor(const SkinDef& s, vec3 p, vec3 n) {
  vec3 c = lerp(s.base, s.back, sstep(.3f, .95f, n.y));
  c = lerp(c, s.belly, sstep(-.1f, -.75f, n.y));
  float warp = vnoise3(p * (s.freq * 1.7f), s.seed + 9);
  if (s.style == 0) {                 // пятна
    float d = cells(p * s.freq + vec3(warp * .5f), s.seed);
    c = lerp(c, s.pattern, sstep(.55f, .38f, d) * sstep(-.5f, .1f, n.y));
  } else if (s.style == 1) {          // полосы поперёк тела
    float v = std::sin(p.z * s.freq * 5 + warp * 5 + p.y * 2);
    c = lerp(c, s.pattern, sstep(.25f, .75f, v) * sstep(-.3f, .3f, n.y));
  } else if (s.style == 2) {          // сетка
    float d = cells(p * s.freq * 1.5f, s.seed);
    c = lerp(c, s.pattern, sstep(.55f, .8f, d));
  } else {                            // разводы
    c = lerp(c, s.pattern, sstep(.45f, .72f, vnoise3(p * s.freq + vec3(warp), s.seed + 3)));
  }
  float mottle = .9f + .2f * vnoise3(p * (s.freq * 4), s.seed + 5);
  float pore = .97f + .06f * vnoise3(p * (s.bumpFreq * .6f), s.seed + 6);
  float ground = s.aquatic ? 1.f : .72f + .28f * sstep(0.f, s.height * .5f, p.y);   // ноги темнее от пыли
  return c * (mottle * pore * ground);
}

// мясистый нарост, сплавленный с телом: горб, хобот, клешня… Двигается вместе с суставом joint
struct Blob { vec3 a, b; float ra, rb; int joint; vec3 tint = vec3(1); };

static MeshData surface(const std::vector<Bone>& bones, const SkinDef& sk, int res, std::vector<Blob> add = {}) {
  AABB box; for (const Bone& b : bones) { float r = std::max(b.ra, b.rb) * 1.3f + .03f; box.add(b.a - vec3(r)); box.add(b.a + vec3(r)); box.add(b.b - vec3(r)); box.add(b.b + vec3(r)); }
  for (const Blob& b : add) { float r = std::max(b.ra, b.rb) * 1.3f + .03f; box.add(b.a - vec3(r)); box.add(b.a + vec3(r)); box.add(b.b - vec3(r)); box.add(b.b + vec3(r)); }
  vec3 ext = box.hi - box.lo; float cell = std::max(ext.x, std::max(ext.y, ext.z)) / res;
  int nx = (int)(ext.x / cell) + 3, ny = (int)(ext.y / cell) + 3, nz = (int)(ext.z / cell) + 3; vec3 o = box.lo - vec3(cell);
  std::vector<float> f((size_t)nx * ny * nz);
  for (Blob& b : add) { b.ra = std::max(b.ra, cell * 1.3f); b.rb = std::max(b.rb, cell * 1.3f); }   // тоньше клетки сетка порвалась бы на бусины
  const float bump = std::min(sk.bump * .2f, cell * .08f), wide = .14f * std::max(1.f, sk.height);
  auto blobDist = [](vec3 p, const Blob& b) { Bone q; q.a = b.a; q.b = b.b; q.ra = b.ra; q.rb = b.rb; return segDist(p, q); };
  auto sdf = [&](vec3 p) {
    float d = 1e9f;
    for (const Bone& b : bones) {
      float e = segDist(p, b); float k = std::min(wide, (b.ra + b.rb) * sk.blend);
      float h = saturate(.5f + .5f * (d - e) / std::max(k, 1e-4f));
      d = d * (1 - h) + e * h - k * h * (1 - h);   // не lerp: при d = 1e9 тот теряет точность
    }
    for (const Blob& b : add) {
      float e = blobDist(p, b); float k = std::max(cell * 2.5f, (b.ra + b.rb) * .45f);
      float h = saturate(.5f + .5f * (d - e) / k);
      d = d * (1 - h) + e * h - k * h * (1 - h);
    }
    if (std::fabs(d) < .08f && bump > 0) d += (vnoise3(p * (sk.bumpFreq * .3f), sk.seed + 12) - .5f) * bump * 2;
    return d;
  };
  jobs::each((size_t)nz, 1, [&](size_t z) { for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) f[(z * ny + y) * nx + x] = sdf(o + vec3((float)x, (float)y, (float)z) * cell); });
  auto F = [&](int x, int y, int z) { return f[((size_t)z * ny + y) * nx + x]; };
  MeshData m; std::vector<int> id((size_t)nx * ny * nz, -1);
  for (int z = 0; z + 1 < nz; z++) for (int y = 0; y + 1 < ny; y++) for (int x = 0; x + 1 < nx; x++) {
    float c[8]; int mask = 0; for (int k = 0; k < 8; k++) { c[k] = F(x + (k & 1), y + ((k >> 1) & 1), z + (k >> 2)); if (c[k] < 0) mask |= 1 << k; }
    if (mask == 0 || mask == 255) continue;
    vec3 sum(0); int n = 0;
    for (int a = 0; a < 8; a++) for (int bit = 1; bit < 8; bit <<= 1) {
      if (a & bit) continue; int b = a | bit; if ((c[a] < 0) == (c[b] < 0)) continue;
      float t = c[a] / (c[a] - c[b]);
      vec3 pa{(float)(a & 1), (float)((a >> 1) & 1), (float)(a >> 2)}, pb{(float)(b & 1), (float)((b >> 1) & 1), (float)(b >> 2)};
      sum += lerp(pa, pb, t); n++;
    }
    vec3 p = o + (vec3((float)x, (float)y, (float)z) + sum * (1.f / n)) * cell;
    Vertex v; v.px = p.x; v.py = p.y; v.pz = p.z;
    id[((size_t)z * ny + y) * nx + x] = (int)m.v.size(); m.v.push_back(v); m.box.add(p);
  }
  // четырёхугольники вокруг рёбер со сменой знака
  for (int z = 0; z < nz - 1; z++) for (int y = 0; y < ny - 1; y++) for (int x = 0; x < nx - 1; x++) {
    bool in0 = F(x, y, z) < 0;
    for (int axis = 0; axis < 3; axis++) {
      int d[3] = {x, y, z}; d[axis]++; if ((F(d[0], d[1], d[2]) < 0) == in0) continue;
      int u = (axis + 1) % 3, w = (axis + 2) % 3; int q[4]; bool ok = true;
      static const int off[4][2] = {{-1, -1}, {0, -1}, {0, 0}, {-1, 0}};
      for (int k = 0; k < 4; k++) { int c[3] = {x, y, z}; c[u] += off[k][0]; c[w] += off[k][1]; if (c[u] < 0 || c[w] < 0) { ok = false; break; } q[k] = id[((size_t)c[2] * ny + c[1]) * nx + c[0]]; if (q[k] < 0) ok = false; }
      if (!ok) continue;
      if (!in0) std::swap(q[1], q[3]);
      m.i.insert(m.i.end(), {(uint32_t)q[0], (uint32_t)q[1], (uint32_t)q[2], (uint32_t)q[0], (uint32_t)q[2], (uint32_t)q[3]});
    }
  }
  {   // сглаживание сетки: проходы «сжать — расправить» убирают ступеньки, объём остаётся
    std::vector<vec3> pos(m.v.size()), avg(m.v.size()); std::vector<int> n(m.v.size());
    for (size_t i = 0; i < m.v.size(); i++) pos[i] = vec3(m.v[i].px, m.v[i].py, m.v[i].pz);
    for (int pass = 0; pass < 6; pass++) {
      std::fill(avg.begin(), avg.end(), vec3(0)); std::fill(n.begin(), n.end(), 0);
      for (size_t t = 0; t + 2 < m.i.size(); t += 3) for (int e = 0; e < 3; e++) { uint32_t a = m.i[t + e], b = m.i[t + (e + 1) % 3]; avg[a] += pos[b]; n[a]++; avg[b] += pos[a]; n[b]++; }
      float step = pass % 2 ? -.53f : .5f;
      for (size_t i = 0; i < pos.size(); i++) if (n[i]) pos[i] = pos[i] + (avg[i] * (1.f / n[i]) - pos[i]) * step;
    }
    for (size_t i = 0; i < m.v.size(); i++) { m.v[i].px = pos[i].x; m.v[i].py = pos[i].y; m.v[i].pz = pos[i].z; }
  }
  // нормали из поля, цвет из узора, веса костей по близости
  jobs::each(m.v.size(), 256, [&](size_t i) {
    Vertex& v = m.v[i]; vec3 p{v.px, v.py, v.pz}; float e = cell * .6f;
    vec3 n = normalize(vec3(sdf(p + vec3(e, 0, 0)) - sdf(p - vec3(e, 0, 0)), sdf(p + vec3(0, e, 0)) - sdf(p - vec3(0, e, 0)), sdf(p + vec3(0, 0, e)) - sdf(p - vec3(0, 0, e))));
    v.nx = n.x; v.ny = n.y; v.nz = n.z; v.u = p.z; v.v = p.y;
    vec3 c = skinColor(sk, p, n);
    for (const Blob& b : add) c = c * lerp(vec3(1), b.tint, saturate(1 - blobDist(p, b) / (cell * 3)));
    v.col[0] = (uint8_t)(saturate(c.x) * 255); v.col[1] = (uint8_t)(saturate(c.y) * 255); v.col[2] = (uint8_t)(saturate(c.z) * 255); v.col[3] = 255;
    int bj[4] = {0, 0, 0, 0}; float bd[4] = {1e9f, 1e9f, 1e9f, 1e9f};
    auto near4 = [&](float d, int joint) {   // четыре ближайших РАЗНЫХ сустава
      for (int q = 0; q < 4; q++) if (bj[q] == joint && bd[q] < 1e8f) { if (d >= bd[q]) return; for (int t = q; t < 3; t++) { bd[t] = bd[t + 1]; bj[t] = bj[t + 1]; } bd[3] = 1e9f; break; }
      for (int q = 0; q < 4; q++) if (d < bd[q]) { for (int t = 3; t > q; t--) { bd[t] = bd[t - 1]; bj[t] = bj[t - 1]; } bd[q] = d; bj[q] = joint; break; }
    };
    for (size_t k = 0; k < bones.size(); k++) near4(segDist(p, bones[k]), (int)k);
    for (const Blob& b : add) near4(blobDist(p, b), b.joint);
    float w[4], sum = 0; for (int s = 0; s < 4; s++) { w[s] = bd[s] > 1e8f ? 0 : std::exp(-std::max(0.f, bd[s] - bd[0]) / .035f); sum += w[s]; }
    for (int s = 0; s < 4; s++) { v.j[s] = (uint8_t)bj[s]; v.w[s] = (uint8_t)(w[s] / sum * 255 + .5f); }
  });
  return m;
}

MeshData sdfMesh(const std::vector<Bone>& bones, int res, float blend) {
  SkinDef sk; sk.blend = blend; sk.base = sk.back = sk.belly = sk.pattern = vec3(1);
  MeshData m = surface(bones, sk, res);
  for (Vertex& v : m.v) { v.col[0] = v.col[1] = v.col[2] = v.col[3] = 255; v.j[0] = v.j[1] = v.j[2] = v.j[3] = 0; v.w[0] = 255; v.w[1] = v.w[2] = v.w[3] = 0; }
  return m;
}

// деталь, жёстко привязанная к одной кости
static void rigid(MeshData& dst, MeshData src, const mat4& M, vec3 color, int bone) {
  size_t a = dst.v.size(); mg::append(dst, src, M, color);
  for (size_t i = a; i < dst.v.size(); i++) { Vertex& v = dst.v[i]; v.j[0] = (uint8_t)bone; v.j[1] = v.j[2] = v.j[3] = 0; v.w[0] = 255; v.w[1] = v.w[2] = v.w[3] = 0; }
}

// ---------------- облик вида ----------------
static Fauna::Look makeLook(const PlanetDesc& d, const BeastKind& k) {
  uint32_t seed = k.seed; Rng r(seed ^ 0x51AB);
  float g = d.gravity / 9.81f;
  bool cold = d.tempC < -5, hot = d.tempC > 30, wet = d.humidity > .55f, dry = d.humidity < .28f, toxic = d.toxin > .005f, irr = d.radiation > .35f;
  int diet = k.diet; float size = k.size, bodyR = k.bodyR, headR = k.headR, legR = k.legR, L_ = k.bodyLen; (void)L_;
  // окраска: под цвет местности, хищники контрастнее
  SkinDef sk; sk.seed = seed; sk.height = std::max(k.hipY, .3f);
  int tc = k.tactic; bool apex = tc == TC_APEX, night = tc == TC_NIGHT, stalker = tc == TC_STALKER, pack = tc == TC_PACK, diver = tc == TC_DIVER;
  vec3 ground = d.biome == B_ICE ? vec3(.72f, .76f, .8f) : d.biome == B_DESERT ? vec3(.62f, .46f, .28f) : d.biome == B_TOXIC ? vec3(.35f, .26f, .45f) : d.biome == B_VOLCANIC ? vec3(.12f, .09f, .08f) : d.biome == B_STEPPE ? vec3(.55f, .42f, .22f) : vec3(.28f, .25f, .16f);
  vec3 own = hsv(r.f(), r.range(.3f, .75f), r.range(.25f, .65f));
  if (cold) ground = vec3(.74f, .77f, .80f);
  sk.base = srgbToLin(lerp(own, ground, cold ? .8f : diet == 2 ? .2f : d.biome == B_DESERT ? .78f : .55f));   // в мороз мех белёсый — маскировка на снегу
  sk.back = sk.base * r.range(.35f, .7f);
  if (diet == 0 && !cold && r.chance(.4f)) sk.base = srgbToLin(lerp(hsv(r.f(), r.range(.5f, .85f), r.range(.4f, .75f)), ground, r.range(.1f, .35f)));   // яркие породы
  sk.belly = srgbToLin(lerp(ground, vec3(.85f, .80f, .68f), .6f));
  sk.pattern = diet == 1 ? sk.base * .14f : r.chance(.5f) ? sk.base * .35f : srgbToLin(hsv(r.f(), .65f, .7f));
  if (cold || d.biome == B_DESERT) sk.pattern = sk.base * .42f;   // на снегу и на песке пятна блёклые
  // окраска по образу охоты
  if (stalker) { sk.base = srgbToLin(lerp(own, ground, .88f)); sk.back = sk.base * .55f; sk.pattern = sk.base * .3f; }
  if (pack && !cold) { sk.base = srgbToLin(lerp(vec3(.55f, .30f, .14f), ground, .45f)); sk.back = sk.base * .4f; sk.pattern = sk.base * .18f; }
  if (apex) { sk.base = sk.base * .42f; sk.back = sk.base * .5f; sk.belly = sk.belly * .6f; sk.pattern = srgbToLin(vec3(.48f, .12f, .08f)) * (cold ? .6f : 1); }
  if (night) { sk.base = srgbToLin(lerp(vec3(.10f, .10f, .15f), ground, .18f)); sk.back = sk.base * .45f; sk.belly = sk.base * 1.6f; sk.pattern = sk.base * .2f; }
  if (diver) { sk.base = srgbToLin(lerp(own * .55f, ground, .25f)); sk.back = sk.base * .45f; }
  sk.style = stalker || apex ? 1 : pack ? 0 : diet == 1 ? 3 : r.irange(0, 3); sk.freq = r.range(3, 7) / size;
  sk.bumpFreq = (cold ? 38.f : dry ? 24.f : 32.f) / size; sk.bump = (cold ? .028f : dry ? .012f : wet ? .002f : .006f) * size;
  std::vector<Blob> add;
  {
    const int fm = k.form, H = 3; const Bone hd = k.bones[H];
    auto chain = [&](std::vector<vec3> q, std::vector<float> rr, int joint, vec3 tint = vec3(1)) {
      curve(q, rr, 3);
      for (size_t i = 0; i + 1 < q.size(); i++) add.push_back({q[i], q[i + 1], rr[i], rr[i + 1], joint, tint});
    };
    if (fm == FM_SHELL) for (int bi = 0; bi < 2; bi++) { const Bone& b = k.bones[bi]; float rr = std::max(b.ra, b.rb); vec3 up(0, rr * .4f, 0), ax = (b.b - b.a) * .12f;
      for (int s = -1; s <= 1; s++) { vec3 side(s * rr * .42f, s ? -rr * .12f : 0, 0); chain({b.a - ax + up + side, b.b + ax + up + side}, {rr * .84f, rr * .84f}, bi, vec3(.85f, .83f, .8f)); } }
    if (fm == FM_MAMMOTH) { vec3 t0 = hd.b; chain({t0 - vec3(0, 0, headR * .2f), t0 + vec3(0, -headR * .9f, headR * .7f), t0 + vec3(0, -headR * 2.0f, headR * .6f), t0 + vec3(0, -headR * 2.6f, headR * 1.1f)}, {headR * .5f, headR * .3f, headR * .2f, headR * .13f}, H); }
    if (fm == FM_CAMEL) for (int bi = 0; bi < 2; bi++) { const Bone& b = k.bones[bi]; vec3 m_ = lerp(b.a, b.b, bi ? .55f : .45f); float rr = std::max(b.ra, b.rb); chain({m_ + vec3(0, rr * .2f, 0), m_ + vec3(0, rr * 1.25f, -rr * .1f)}, {rr * .85f, rr * .36f}, bi); }
    if (fm == FM_BEAR) { const Bone& b = k.bones[1]; vec3 c = b.b + vec3(0, b.rb * .3f, -b.rb * .4f); chain({c - vec3(0, 0, b.rb * .5f), c + vec3(0, b.rb * .1f, b.rb * .2f)}, {b.rb * .7f, b.rb * .75f}, 1); }
    if (fm == FM_GORILLA) { const Bone& b = k.bones[1]; for (int s = -1; s <= 1; s += 2) chain({b.b + vec3(s * b.rb * .2f, b.rb * .15f, -b.rb * .7f), b.b + vec3(s * b.rb * .6f, b.rb * .05f, -b.rb * .4f)}, {b.rb * .68f, b.rb * .55f}, 1);
      chain({hd.a + vec3(-headR * .5f, headR * .55f, headR * .55f), hd.a + vec3(headR * .5f, headR * .55f, headR * .55f)}, {headR * .26f, headR * .26f}, H, vec3(.8f)); }
    if (fm == FM_HYENA) for (int s = -1; s <= 1; s += 2) chain({hd.a + vec3(s * headR * .5f, headR * .45f, 0), hd.a + vec3(s * headR * .8f, headR * 1.2f, -headR * .1f)}, {headR * .3f, headR * .18f}, H, vec3(.7f));
    if (fm == FM_SCORPION) { vec3 t0 = k.bones[0].a; float L = k.bodyLen;
      chain({t0, t0 + vec3(0, L * .35f, -L * .28f), t0 + vec3(0, L * .75f, -L * .12f), t0 + vec3(0, L * .85f, L * .28f)}, {bodyR * .5f, bodyR * .34f, bodyR * .24f, bodyR * .24f}, 0, vec3(.8f));
      for (int s = -1; s <= 1; s += 2) { vec3 p = k.bones[1].b + vec3(s * k.bones[1].rb * .6f, -k.bones[1].rb * .2f, 0), e_ = p + vec3(s * bodyR * 1.2f, bodyR * .1f, bodyR * 1.2f), w_ = e_ + vec3(-s * bodyR * .2f, 0, bodyR * 1.0f);
        chain({p, e_, w_}, {bodyR * .3f, bodyR * .2f, bodyR * .34f}, 1, vec3(.8f)); } }
  }
  MeshData skin = surface(k.bones, sk, diet == 2 ? (k.tactic == TC_SOARER ? 150 : diver ? 110 : 80) : apex ? 180 : pack ? 140 : 160, add);
  // мягкие накладные детали красятся тем же узором, что и шкура под ними
  auto soft = [&](MeshData src, const mat4& M, int bone) {
    size_t a = skin.v.size(); rigid(skin, std::move(src), M, vec3(1), bone);
    for (size_t i = a; i < skin.v.size(); i++) { Vertex& v = skin.v[i]; vec3 c = skinColor(sk, {v.px, v.py, v.pz}, {v.nx, v.ny, v.nz});
      v.col[0] = (uint8_t)(saturate(c.x) * 255); v.col[1] = (uint8_t)(saturate(c.y) * 255); v.col[2] = (uint8_t)(saturate(c.z) * 255); }
  };

  MeshData gloss, glow;
  vec3 iris = srgbToLin(diet == 1 ? hsv(r.range(.08f, .15f), .9f, .85f) : hsv(r.range(.05f, .13f), .75f, .42f));
  int headBone = 3; const Bone hd = k.bones[headBone];
  bool dim = d.orbitAU > 1.8f;   // далёкое солнце — большие глаза
  float eyeR = headR * (irr ? .2f : toxic ? .24f : r.range(.17f, .27f)) * (dim ? 1.45f : 1) * (night ? 1.3f : 1);
  int eyePairs = toxic && r.chance(.5f) ? 2 : 1;
  for (int e = 0; e < eyePairs; e++) for (int s = -1; s <= 1; s += 2) {
    vec3 p = lerp(hd.a, hd.b, .34f + e * .26f) + vec3(s * lerpf(hd.ra, hd.rb, .34f + e * .26f) * ((diet == 1 ? .64f : .9f) - e * .04f), lerpf(hd.ra, hd.rb, .34f) * (.42f + e * .1f), diet == 1 ? headR * .22f : -headR * .05f);
    float er = eyeR * (1 - e * .35f); bool lum = irr || d.biome == B_VOLCANIC || night;
    rigid(lum ? glow : gloss, mg::ellipsoid(vec3(er), 18, 14), translate(p), lum ? vec3(1) : iris, headBone);
    vec3 look = normalize(vec3((float)s, .08f, .55f));
    rigid(gloss, mg::ellipsoid({er * .42f, er * (diet == 1 ? .66f : .46f), er * (diet == 1 ? .2f : .46f)}, 14, 10), translate(p + look * (er * .78f)), vec3(.004f, .003f, .003f), headBone);
    std::vector<vec3> lid; std::vector<float> lr;
    for (int i = 0; i <= 8; i++) { float a = -1.35f + i * .34f; lid.push_back(p + vec3(s * er * .5f * std::cos(a * .5f), er * (.62f + .45f * std::cos(a)), er * 1.12f * std::sin(a))); lr.push_back(er * (.26f - .02f * std::abs(i - 4))); }
    soft(tube(lid, lr, 7), mat4(), headBone);
  }
  // ноздри, рот и уши
  {
    float hr = hd.rb; vec3 nose = hd.b;
    for (int s = -1; s <= 1; s += 2) rigid(gloss, mg::ellipsoid({hr * .14f, hr * .11f, hr * .1f}, 8, 6), translate(nose + vec3(s * hr * .42f, hr * .25f, hr * .86f)), vec3(.012f, .008f, .007f), headBone);
    if (diet != 2) for (int s = -1; s <= 1; s += 2) {
      std::vector<vec3> path; std::vector<float> rad;
      for (int i = 0; i <= 8; i++) { float u = i / 8.f; vec3 c = lerp(hd.a, hd.b, .42f + .6f * u); float rr = lerpf(hd.ra, hd.rb, .42f + .6f * u); path.push_back(c + vec3(s * rr * (u > .98f ? .3f : .93f), -rr * (.36f + .06f * std::sin(u * 3)), 0)); rad.push_back(headR * .035f); }
      rigid(gloss, tube(path, rad, 5), mat4(), sk.back * .25f, headBone);
    }
    if (diet != 2 && !(wet && !cold) && r.chance(.8f)) {
      float el = headR * r.range(.9f, 2.1f) * (hot ? 1.5f : cold ? .65f : 1);   // в жару уши крупнее — отдают тепло
      for (int s = -1; s <= 1; s += 2) {
        vec3 base = hd.a + vec3(s * hd.ra * .68f, hd.ra * .66f, -headR * .1f), dir = normalize(vec3(s * .55f, .8f, -.35f));
        std::vector<vec3> path; std::vector<float> rad;
        for (int i = 0; i <= 7; i++) { float u = i / 7.f; path.push_back(base + dir * (el * u) + vec3(0, 0, -el * .22f * u * u)); rad.push_back(el * .17f * std::sin(PI * (.22f + .78f * u)) + .003f); }
        MeshData ear = tube(path, rad, 10);
        for (auto& v : ear.v) { vec3 q{v.px, v.py, v.pz}; float t = std::max(0.f, dot(q - base, dir)); vec3 c = base + dir * t; q.z = c.z - el * .22f * (t / el) * (t / el) + (q.z - c.z) * .38f; v.pz = q.z; }
        soft(std::move(ear), mat4(), headBone);
      }
    }
  }
  if (diet != 2) {
    // рога или клыки
    if (diet == 1) for (int s = -1; s <= 1; s += 2) for (int t = 0; t < (apex ? 4 : 3); t++) {
      vec3 p = lerp(hd.a, hd.b, .55f + t * .17f) + vec3(s * lerpf(hd.ra, hd.rb, .55f + t * .17f) * .62f, -lerpf(hd.ra, hd.rb, .55f + t * .17f) * .5f, 0);
      std::vector<vec3> path = {p, p + vec3(s * headR * .04f, -headR * (t == 2 ? .55f : .28f) * (apex || stalker ? 1.5f : 1), headR * .06f)};
      rigid(gloss, tube(path, {headR * .09f, .002f}, 6), mat4(), srgbToLin({.85f, .8f, .68f}), headBone);
    }
    // ---- приметы породы: по ним видно, чем зверь ответит ----
    const int fm = k.form; const vec3 horn = srgbToLin({.42f, .33f, .22f}), ivory = srgbToLin({.88f, .84f, .72f}), hoof = srgbToLin({.07f, .055f, .045f});
    auto spike = [&](MeshData& dst, vec3 a, vec3 b, float ra, vec3 col, int bone, int sides = 6) { rigid(dst, tube({a, lerp(a, b, .55f) + vec3(0, length(b - a) * .06f, 0), b}, {ra, ra * .62f, .002f}, sides), mat4(), col, bone); };
    auto horns = [&](float len, float curl, float thick, vec3 col) {
      for (int s = -1; s <= 1; s += 2) {
        vec3 p = hd.a + vec3(s * headR * .55f, headR * .7f, headR * .2f); std::vector<vec3> path; std::vector<float> rad;
        for (int i = 0; i <= 8; i++) { float u = i / 8.f; path.push_back(p + vec3(s * u * len * .45f, std::sin(u * 1.9f) * len * .75f, curl * u * u * len)); rad.push_back(thick * (1 - u * .9f) * (1 + .12f * (i % 2))); }
        rigid(gloss, tube(path, rad, 8), mat4(), col, headBone);
      }
    };
    if (fm == FM_ANTLER) for (int s = -1; s <= 1; s += 2) {   // ветвистые рога
      vec3 p = hd.a + vec3(s * headR * .5f, headR * .75f, 0); float len = headR * r.range(3.2f, 4.6f);
      vec3 m1 = p + vec3(s * len * .28f, len * .42f, -len * .12f), m2 = m1 + vec3(s * len * .16f, len * .4f, len * .1f);
      rigid(gloss, tube({p, m1, m2}, {headR * .16f, headR * .11f, headR * .03f}, 8), mat4(), horn, headBone);
      spike(gloss, p + (m1 - p) * .45f, p + (m1 - p) * .45f + vec3(s * len * .05f, len * .1f, len * .4f), headR * .09f, horn, headBone);
      spike(gloss, m1, m1 + vec3(-s * len * .04f, len * .3f, len * .24f), headR * .08f, horn, headBone);
      spike(gloss, m1 + (m2 - m1) * .5f, m1 + (m2 - m1) * .5f + vec3(s * len * .22f, len * .14f, -len * .1f), headR * .07f, horn, headBone);
    }
    else if (fm == FM_GRAZER && r.chance(.7f)) horns(headR * r.range(.7f, 1.5f), r.range(-.6f, .4f), headR * .14f, horn);
    if (fm == FM_SHELL) {   // панцирь куполом, шипастый по краю, и булава на хвосте
      for (int bi = 0; bi < 2; bi++) {
        const Bone& b = k.bones[bi]; vec3 mid = lerp(b.a, b.b, .5f); float rr = std::max(b.ra, b.rb), ln = length(b.b - b.a) * .5f + rr * .6f;
        for (int i = 0; i < 4; i++) for (int s = -1; s <= 1; s++) {
          float u = (i + .5f) / 4 * 2 - 1, a_ = s * .75f;
          vec3 q = mid + vec3(std::sin(a_) * rr * 1.3f, rr * .42f + std::cos(a_) * rr * .98f, u * ln * .7f);
          rigid(gloss, mg::ellipsoid({rr * .2f, rr * .1f, rr * .22f}, 10, 6), translate(q) * rotZ(-a_), horn * (s ? .8f : 1.2f), bi);
        }
        for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 3; i++) { vec3 q = lerp(b.a, b.b, (i + .5f) / 3) + vec3(s * rr * 1.22f, rr * .1f, 0); spike(gloss, q, q + vec3(s * rr * .5f, -rr * .08f, 0), rr * .12f, ivory * .7f, bi); }
      }
      rigid(gloss, mg::ellipsoid(vec3(bodyR * .42f, bodyR * .36f, bodyR * .48f), 14, 10), translate(k.bones[7].b), horn, 7);
      for (int s = -1; s <= 1; s += 2) spike(gloss, k.bones[7].b, k.bones[7].b + vec3(s * bodyR * .85f, bodyR * .15f, -bodyR * .2f), bodyR * .14f, ivory * .8f, 7);
    }
    if (fm == FM_TUSKER) {   // бивни и носорог
      for (int s = -1; s <= 1; s += 2) {
        vec3 p = lerp(hd.a, hd.b, .72f) + vec3(s * hd.rb * .85f, -hd.rb * .35f, 0); float len = headR * r.range(2.2f, 3.2f);
        rigid(gloss, tube({p, p + vec3(s * len * .18f, -len * .28f, len * .42f), p + vec3(s * len * .3f, len * .02f, len * .78f), p + vec3(s * len * .24f, len * .36f, len * .86f)}, {headR * .17f, headR * .13f, headR * .08f, .003f}, 8), mat4(), ivory, headBone);
      }
      spike(gloss, hd.b + vec3(0, hd.rb * .7f, -hd.rb * .5f), hd.b + vec3(0, hd.rb * .7f + headR * 1.5f, headR * .2f), headR * .22f, horn, headBone, 8);
    }
    if (fm == FM_SPINY) {   // шуба из игл
      Rng q(seed ^ 0x517E);
      for (int bi : {0, 1, 5}) { const Bone& b = k.bones[bi]; for (int i = 0; i < (bi == 5 ? 22 : 55); i++) {
        float u = q.f(), a_ = q.range(-1.45f, 1.45f), rr = lerpf(b.ra, b.rb, u);
        vec3 n_{std::sin(a_), std::cos(a_), 0}, p = lerp(b.a, b.b, u) + n_ * (rr * .9f), dir = normalize(n_ + vec3(q.range(-.2f, .2f), .1f, -.9f));
        float len = bodyR * q.range(.8f, 1.6f);
        rigid(gloss, tube({p, p + dir * len}, {bodyR * .055f, .001f}, 4), mat4(), q.chance(.3f) ? ivory * .8f : horn * .6f, bi);
      } }
    }
    if (fm == FM_LONGNECK) { const Bone& nk = k.bones[2]; for (int i = 0; i < 12; i++) { float u = (i + .5f) / 12; vec3 p = lerp(nk.a, nk.b, u) + vec3(0, 0, -lerpf(nk.ra, nk.rb, u)); spike(gloss, p, p + vec3(0, bodyR * .08f, -bodyR * .34f), bodyR * .09f, sk.back * .8f, 2); }
      horns(headR * .8f, -.2f, headR * .13f, horn); }
    if (fm == FM_CRESTED) {   // веер за головой и парус вдоль спины
      vec3 fc = srgbToLin(hsv(r.f(), .7f, .8f));
      for (int i = 0; i < 9; i++) { float a_ = -1.5f + i * .375f; vec3 p = hd.a + vec3(std::sin(a_) * headR * .6f, std::cos(a_) * headR * .6f, -headR * .2f), q = hd.a + vec3(std::sin(a_) * headR * 2.3f, std::cos(a_) * headR * 2.3f, -headR * .8f);
        rigid(gloss, tube({p, q}, {headR * .1f, .004f}, 6), mat4(), horn, headBone);
        if (i < 8) { float b_ = a_ + .1875f; rigid(skin, mg::ellipsoid({headR * .3f, headR * .7f, headR * .05f}, 10, 8), translate(hd.a + vec3(std::sin(b_) * headR * 1.25f, std::cos(b_) * headR * 1.25f, -headR * .45f)) * rotZ(-b_), fc, headBone); } }
      for (int bi = 0; bi < 2; bi++) { const Bone& b = k.bones[bi]; for (int i = 0; i < 9; i++) { float u = (i + .5f) / 9; vec3 p = lerp(b.a, b.b, u) + vec3(0, lerpf(b.ra, b.rb, u) * .9f, 0); float hh = bodyR * (.4f + 1.2f * std::sin(PI * (bi * .5f + u * .5f)));
        rigid(skin, mg::ellipsoid({bodyR * .045f, hh * .5f, length(b.b - b.a) / 13}, 8, 6), translate(p + vec3(0, hh * .45f, 0)), i % 2 ? fc : sk.back, bi); } }
    }
    if (fm == FM_RUNNER) { for (int i = 0; i < 6; i++) { vec3 p = hd.a + vec3(0, hd.ra * .8f, i * headR * .18f); spike(gloss, p, p + vec3((i % 2 ? 1 : -1) * headR * .2f, headR * (1.4f - i * .12f), -headR * 1.1f), headR * .07f, sk.pattern * 1.6f, headBone); }
      for (int i = -3; i <= 3; i++) spike(gloss, k.bones[7].b, k.bones[7].b + vec3(i * bodyR * .28f, bodyR * (.6f - std::abs(i) * .1f), -bodyR * 1.4f), bodyR * .08f, sk.pattern * 1.4f, 7); }
    if (fm == FM_SABRE) for (int s = -1; s <= 1; s += 2) { vec3 p = lerp(hd.a, hd.b, .78f) + vec3(s * hd.rb * .6f, -hd.rb * .25f, 0); rigid(gloss, tube({p, p + vec3(s * headR * .05f, -headR * .8f, headR * .14f), p + vec3(0, -headR * 1.55f, -headR * .05f)}, {headR * .13f, headR * .09f, .002f}, 7), mat4(), ivory, headBone); }
    if (fm == FM_CRAWLER) for (int s = -1; s <= 1; s += 2) { vec3 p = hd.b + vec3(s * hd.rb * .7f, -hd.rb * .2f, -hd.rb * .4f); rigid(gloss, tube({p, p + vec3(s * headR * .9f, -headR * .15f, headR * .75f), p + vec3(s * headR * .15f, -headR * .25f, headR * 1.5f)}, {headR * .15f, headR * .1f, .002f}, 7), mat4(), vec3(.02f, .015f, .012f), headBone); }
    if (fm == FM_WOLF) { const Bone& nk = k.bones[2]; Rng q(seed ^ 0x3A9E); for (int i = 0; i < 46; i++) { float u = q.f() * .8f, a_ = q.range(-1.7f, 1.7f), rr = lerpf(nk.ra, nk.rb, u); vec3 n_{std::sin(a_), std::cos(a_), 0}, p = lerp(nk.a, nk.b, u) + n_ * (rr * .9f); rigid(skin, tube({p, p + normalize(n_ * .5f + vec3(0, 0, -1)) * (bodyR * q.range(.5f, 1.0f))}, {bodyR * .09f, .002f}, 4), mat4(), sk.back * (q.chance(.5f) ? 1.f : 1.5f), 2); } }
    if (fm == FM_HOPPER) for (int s = -1; s <= 1; s += 2) {   // длинные уши
      vec3 p = hd.a + vec3(s * headR * .4f, headR * .6f, 0);
      soft(tube({p - vec3(0, headR * .2f, 0), p + vec3(s * headR * .4f, headR * 1.6f, -headR * .3f), p + vec3(s * headR * .6f, headR * 2.8f, -headR * 1.1f)}, {headR * .3f, headR * .34f, headR * .03f}, 14), mat4(), headBone);
    }
    if (fm == FM_MAMMOTH) {   // хобот, загнутые бивни и косматая шуба
      for (int s = -1; s <= 1; s += 2) { vec3 p = hd.b + vec3(s * hd.rb * .8f, -hd.rb * .3f, -hd.rb * .6f);
        rigid(gloss, tube({p, p + vec3(s * headR * .7f, -headR * 1.3f, headR * .8f), p + vec3(s * headR * .9f, -headR * 1.1f, headR * 2.2f), p + vec3(s * headR * .3f, -headR * .2f, headR * 2.7f)}, {headR * .2f, headR * .16f, headR * .09f, .003f}, 8), mat4(), ivory, headBone); }
      Rng q(seed ^ 0x3A11);
      for (int bi = 0; bi < 2; bi++) { const Bone& b = k.bones[bi]; for (int i = 0; i < 70; i++) { float u = q.f(), a_ = q.range(-2.4f, 2.4f), rr = lerpf(b.ra, b.rb, u); vec3 n_{std::sin(a_), std::cos(a_), 0}, p = lerp(b.a, b.b, u) + n_ * (rr * .92f);
        rigid(skin, tube({p, p + vec3(n_.x * rr * .2f, -rr * q.range(.25f, .6f), -rr * .2f)}, {bodyR * .06f, .002f}, 4), mat4(), sk.back * (q.chance(.5f) ? .9f : 1.4f), bi); } }
    }
    if (fm == FM_FRILL) {   // костяной воротник и три рога
      vec3 fc = srgbToLin(hsv(r.f(), .65f, .7f)), c_ = hd.a + vec3(0, headR * .5f, -headR * .5f);
      rigid(skin, mg::ellipsoid({headR * 1.9f, headR * 1.7f, headR * .16f}, 22, 16), translate(c_) * rotX(-.45f), lerp(sk.base, fc, .5f), headBone);
      for (int i = 0; i < 9; i++) { float a_ = -1.9f + i * .475f; vec3 p = c_ + vec3(std::sin(a_) * headR * 1.8f, std::cos(a_) * headR * 1.55f, -std::cos(a_) * headR * .65f); spike(gloss, p, p + vec3(std::sin(a_) * headR * .5f, std::cos(a_) * headR * .5f, -headR * .35f), headR * .13f, ivory * .8f, headBone); }
      for (int s = -1; s <= 1; s += 2) { vec3 p = hd.a + vec3(s * headR * .5f, headR * .55f, headR * .45f); spike(gloss, p, p + vec3(s * headR * .25f, headR * 1.1f, headR * 1.7f), headR * .2f, ivory, headBone, 8); }
      spike(gloss, hd.b + vec3(0, hd.rb * .7f, -hd.rb * .4f), hd.b + vec3(0, hd.rb * .7f + headR * .9f, headR * .25f), headR * .17f, ivory, headBone, 8);
    }
    if (fm == FM_STILT) { for (int s = -1; s <= 1; s += 2) { vec3 p = hd.a + vec3(s * headR * .35f, headR * .7f, 0); spike(gloss, p, p + vec3(s * headR * .8f, headR * 2.0f, -headR * .2f), headR * .08f, sk.back, headBone); rigid(gloss, mg::ellipsoid(vec3(headR * .16f), 10, 8), translate(p + vec3(s * headR * .8f, headR * 2.0f, -headR * .2f)), sk.pattern * 1.8f, headBone); } }
    if (fm == FM_CROC) {   // ряды костяных щитков и зубы наружу
      for (int bi : {0, 1, 5, 6}) { const Bone& b = k.bones[bi]; for (int i = 0; i < 6; i++) { float u = (i + .5f) / 6; vec3 p = lerp(b.a, b.b, u); float rr = lerpf(b.ra, b.rb, u);
        for (int s = -1; s <= 1; s += 2) spike(gloss, p + vec3(s * rr * .45f, rr * .85f, 0), p + vec3(s * rr * .55f, rr * 1.35f, -rr * .25f), rr * .16f, sk.back * .6f, bi, 5); } }
      for (int i = 0; i < 7; i++) for (int s = -1; s <= 1; s += 2) { float u = .3f + i * .1f; vec3 p = lerp(hd.a, hd.b, u) + vec3(s * lerpf(hd.ra, hd.rb, u) * .9f, -lerpf(hd.ra, hd.rb, u) * .35f, 0); spike(gloss, p, p + vec3(s * headR * .04f, -headR * .3f, 0), headR * .05f, ivory, headBone, 5); }
    }
    if (fm == FM_SCORPION) {   // жало и пальцы клешней (сами клешни и хвост — часть тела)
      vec3 tip = k.bones[0].a + vec3(0, k.bodyLen * .85f, k.bodyLen * .28f);
      spike(gloss, tip, tip + vec3(0, -bodyR * .6f, bodyR * .7f), bodyR * .2f, vec3(.02f, .015f, .012f), 0, 12);
      for (int s = -1; s <= 1; s += 2) { vec3 w_ = k.bones[1].b + vec3(s * (k.bones[1].rb * .6f + bodyR), -k.bones[1].rb * .2f + bodyR * .1f, bodyR * 2.2f);
        for (int j = -1; j <= 1; j += 2) spike(gloss, w_ + vec3(j * bodyR * .15f, 0, -bodyR * .1f), w_ + vec3(j * bodyR * .12f, 0, bodyR * .9f), bodyR * .18f, sk.back * .5f, 1, 12); }
    }
    if (fm == FM_HYENA) { Rng q(seed ^ 0x41E2); for (int i = 0; i < 34; i++) { const Bone& nk = k.bones[i % 2 ? 1 : 2]; float u = q.f(), rr = lerpf(nk.ra, nk.rb, u); vec3 p = lerp(nk.a, nk.b, u) + vec3(0, rr * .9f, 0);
        rigid(skin, tube({p, p + vec3(q.range(-.2f, .2f) * rr, rr * q.range(.5f, .9f), -rr * .4f)}, {bodyR * .07f, .002f}, 4), mat4(), sk.pattern, i % 2 ? 1 : 2); }
    }
    if (apex && fm != FM_BEAR && fm != FM_GORILLA && fm != FM_SCORPION) horns(headR * r.range(1.4f, 2.6f), r.range(-.8f, .2f), headR * .17f, ivory * .8f);
    // ноги: у хищников когти, у травоядных копыта
    for (const auto& lg : k.leg) {
      if (diet == 1) {
        for (int c = -1; c <= 1; c++) { vec3 p = k.bones[lg.bone + 2].b + vec3(c * legR * .3f, 0, 0); rigid(gloss, tube({p, p + vec3(c * legR * .25f, -legR * .35f, legR * .9f)}, {legR * .24f, .002f}, 5), mat4(), vec3(.03f, .025f, .02f), lg.bone + 2); }
        if (fm == FM_RAPTOR) { vec3 p = k.bones[lg.bone + 2].a + vec3(0, legR * .3f, legR * .3f); rigid(gloss, tube({p, p + vec3(0, legR * 1.3f, legR * 1.0f), p + vec3(0, legR * .5f, legR * 2.1f)}, {legR * .34f, legR * .2f, .002f}, 6), mat4(), ivory * .8f, lg.bone + 2); }
      } else {
        vec3 p = lerp(k.bones[lg.bone + 2].a, k.bones[lg.bone + 2].b, .75f);
        rigid(gloss, mg::ellipsoid({legR * .78f, legR * .5f, legR * .9f}, 10, 8), translate(p), hoof, lg.bone + 2);
      }
    }
    // гребень-радиатор и шипы вдоль хребта — только у хищников
    if (diet == 1) {
      for (int bi = 0; bi < 2; bi++) { const Bone& b = k.bones[bi]; int n_ = hot ? 6 : 4; for (int i = 0; i < n_; i++) {
        float u = (i + .5f) / n_; vec3 p = lerp(b.a, b.b, u) + vec3(0, lerpf(b.ra, b.rb, u) * .88f, 0);
        float hh = bodyR * (hot ? .5f + 1.1f * std::sin(PI * (bi * .5f + u * .5f)) : apex ? 1.0f : .42f);
        rigid(gloss, tube({p, p + vec3(0, hh, -hh * (hot ? .25f : .6f))}, {bodyR * .1f, .003f}, 6), mat4(), hot ? sk.pattern * 1.2f : sk.back * .7f, bi);
      } }
    }
    if (toxic) for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 4; i++) {
      const Bone& nk = k.bones[2]; float u = .15f + i * .24f; vec3 p = lerp(nk.a, nk.b, u) + vec3(s * lerpf(nk.ra, nk.rb, u) * .9f, 0, 0);
      std::vector<vec3> path = {p, p + vec3(s * bodyR * .2f, -bodyR * .05f, -bodyR * .12f), p + vec3(s * bodyR * .3f, -bodyR * .2f, -bodyR * .3f)};
      rigid(gloss, tube(path, {bodyR * .09f, bodyR * .06f, .004f}, 6), mat4(), srgbToLin({.8f, .25f, .45f}), 2);
    }
  }
  if (irr || toxic || night) for (int bi : {0, 1, 5}) if (bi < (int)k.bones.size()) { const Bone& b = k.bones[bi]; for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 5; i++) {
    float u = (i + .5f) / 5; vec3 p = lerp(b.a, b.b, u) + vec3(s * lerpf(b.ra, b.rb, u) * .95f, lerpf(b.ra, b.rb, u) * .18f, 0);
    rigid(glow, mg::ellipsoid(vec3(bodyR * .065f), 8, 6), translate(p), vec3(1), bi);
  } }

  if (diet == 2) {
    // крылья: перепонка между передней кромкой из двух костей; кости 8..11
    float span = .85f * size * clampf(1.5f / std::sqrt(std::max(d.pressure, .2f)), .8f, 1.6f);
    for (int s = -1; s <= 1; s += 2) {
      vec3 root{s * bodyR * .6f, .02f, L_ * .09f}, mid = root + vec3(s * span * .45f, 0, L_ * .06f), tip = mid + vec3(s * span * .55f, 0, -L_ * .22f);
      int bi = s < 0 ? 8 : 10;
      MeshData w; const int NU = 24, NV = 8;
      for (int i = 0; i <= NU; i++) {
        float u = (float)i / NU; vec3 lead = u < .45f ? lerp(root, mid, u / .45f) : lerp(mid, tip, (u - .45f) / .55f);
        float chord = L_ * .5f * (.95f - .85f * u * u) * (1 - .16f * std::fabs(std::sin(u * PI * 4.5f)));
        for (int j = 0; j <= NV; j++) {
          float v = (float)j / NV; vec3 p = lead + vec3(0, std::sin(v * PI) * .025f * size, -chord * v);
          Vertex q; q.px = p.x; q.py = p.y; q.pz = p.z; q.ny = 1; q.u = u; q.v = v;
          vec3 c = skinColor(sk, p, {0, 1, 0}); if (j == 0) c = sk.back * .6f; c = lerp(c, sk.pattern, sstep(.7f, 1.f, u) * .6f);
          q.col[0] = (uint8_t)(saturate(c.x) * 255); q.col[1] = (uint8_t)(saturate(c.y) * 255); q.col[2] = (uint8_t)(saturate(c.z) * 255); q.col[3] = 255;
          float o = sstep(.34f, .56f, u), in = sstep(0.f, .14f, u);
          q.j[0] = (uint8_t)bi; q.j[1] = (uint8_t)(bi + 1); q.j[2] = 0; q.w[0] = (uint8_t)(255 * in * (1 - o)); q.w[1] = (uint8_t)(255 * o); q.w[2] = (uint8_t)(255 - q.w[0] - q.w[1]); q.w[3] = 0;
          w.v.push_back(q); w.box.add(p);
        }
      }
      for (int i = 0; i < NU; i++) for (int j = 0; j < NV; j++) { uint32_t a = i * (NV + 1) + j, b = a + NV + 1; if (s > 0) w.i.insert(w.i.end(), {a, b, b + 1, a, b + 1, a + 1}); else w.i.insert(w.i.end(), {a, b + 1, b, a, a + 1, b + 1}); }
      uint32_t base = (uint32_t)skin.v.size(); skin.v.insert(skin.v.end(), w.v.begin(), w.v.end()); for (uint32_t ix : w.i) skin.i.push_back(base + ix);
      skin.box.add(w.box.lo); skin.box.add(w.box.hi);
    }
  }

  if (cold && diet != 2) {
    Rng fr(seed ^ 0xF0Bu); size_t n = skin.v.size(); skin.v.reserve(n + n * 2); float len = .075f * size;
    for (size_t i = 0; i < n; i++) {
      if (!fr.chance(.55f)) continue;
      Vertex v = skin.v[i]; vec3 p{v.px, v.py, v.pz}, nn{v.nx, v.ny, v.nz};
      if (p.y < k.hipY * .35f) continue;   // голени без шерсти
      vec3 dir = normalize(nn * .55f + vec3(fr.range(-.25f, .25f), -.35f + fr.range(-.15f, .15f), -.8f));
      vec3 side = normalize(cross(dir, nn) + vec3(1e-4f, 0, 0)) * (.0085f * size);
      float l = len * fr.range(.6f, 1.4f) * (v.j[0] == 3 || v.j[0] == 4 ? .32f : 1);   // на морде короче
      uint32_t base = (uint32_t)skin.v.size();
      Vertex a = v, b = v, c = v; a.px = p.x + side.x; a.py = p.y + side.y; a.pz = p.z + side.z; b.px = p.x - side.x; b.py = p.y - side.y; b.pz = p.z - side.z;
      vec3 tip = p + dir * l; c.px = tip.x; c.py = tip.y; c.pz = tip.z;
      for (int q = 0; q < 3; q++) c.col[q] = (uint8_t)std::min(255.f, c.col[q] * 1.35f + 8);
      skin.v.push_back(a); skin.v.push_back(b); skin.v.push_back(c);
      skin.i.insert(skin.i.end(), {base, base + 1, base + 2, base, base + 2, base + 1}); skin.box.add(tip);
    }
  }
  Fauna::Look L;
  L.skin = upload(skin);
  if (!gloss.i.empty()) { mg::finish(gloss); L.gloss = upload(gloss); }
  if (!glow.i.empty()) { mg::finish(glow); L.glow = upload(glow); }
  L.body = std::move(skin);
  L.skinMat = rnd::Material(); L.skinMat.flags = 8; L.skinMat.rough = wet ? .34f : cold ? .85f : dry ? .68f : .55f; L.skinMat.doubleSided = diet == 2;
  // детали кожи в шейдере: 0 чешуя, 1 мех, 2 влажная, 3 морщинистая шкура
  L.skinMat.kind = 4;
  int hide = cold ? 1 : wet ? 2 : dry ? 0 : (int)(hashU(seed ^ 0x51u) % 2) * 3;
  L.skinMat.refract = (hide * 250 + clampi((int)(size * 100), 1, 249)) * .001f + .0002f;
  L.glossMat = rnd::Material(); L.glossMat.flags = 8; L.glossMat.rough = .16f;
  vec3 gc = srgbToLin(night ? vec3(1.f, .55f, .12f) : hsv(r.f(), .7f, 1));
  L.glowMat = rnd::Material(); L.glowMat.flags = 8; L.glowMat.albedo = vec4(gc, 1); L.glowMat.emission = gc * 3.f; L.glowMat.rough = .3f;

  return L;
}

// ---------------- водные ----------------
// плоский плавник веером из первой точки, привязан к одной кости; материал двусторонний
static void fin(MeshData& m, std::initializer_list<vec3> pts, vec3 color, int bone) {
  std::vector<vec3> p(pts); vec3 n = normalize(cross(p[1] - p[0], p[2] - p[0])); uint32_t base = (uint32_t)m.v.size();
  for (size_t i = 0; i < p.size(); i++) {
    Vertex v; v.px = p[i].x; v.py = p[i].y; v.pz = p[i].z; v.nx = n.x; v.ny = n.y; v.nz = n.z; v.u = p[i].z; v.v = p[i].y;
    float k = i ? .75f : 1.f; v.col[0] = (uint8_t)(saturate(color.x * k) * 255); v.col[1] = (uint8_t)(saturate(color.y * k) * 255); v.col[2] = (uint8_t)(saturate(color.z * k) * 255); v.col[3] = 255;
    v.j[0] = (uint8_t)bone; v.j[1] = v.j[2] = v.j[3] = 0; v.w[0] = 255; v.w[1] = v.w[2] = v.w[3] = 0; m.v.push_back(v); m.box.add(p[i]);
  }
  for (uint32_t i = 1; i + 1 < (uint32_t)p.size(); i++) m.i.insert(m.i.end(), {base, base + i, base + i + 1});
}

static Fauna::Look makeWaterLook(const PlanetDesc& d, const BeastKind& k) {
  Rng r(k.seed ^ 0xA9A7u);
  bool toxic = d.toxin > .005f || d.biome == B_TOXIC, irr = d.radiation > .35f;
  int t = k.tactic; float len = k.bodyLen, R = k.bodyR;
  Fauna::Look L; MeshData skin, gloss, glow;
  vec3 glowColor = srgbToLin(hsv(r.f(), .6f, 1));
  if (t == TC_JELLY) {
    vec3 c = srgbToLin(hsv(toxic ? r.range(.2f, .35f) : r.range(.5f, .95f), .45f, .95f));
    std::vector<vec3> path; std::vector<float> rad;   // купол: кольца от края к макушке
    for (int i = 0; i <= 10; i++) { float a = i / 10.f * PI * .5f; path.push_back({0, -R * .12f + std::sin(a) * R * .75f, 0}); rad.push_back(std::max(.01f, std::cos(a) * R * (i == 0 ? 1.04f : 1.f))); }
    rigid(skin, tube(path, rad, 28), mat4(), c, 0);
    for (int i = 0; i < 6; i++) {
      const Bone& b = k.bones[(size_t)i + 1]; std::vector<vec3> tp; std::vector<float> tr;
      for (int j = 0; j <= 12; j++) { float u = j / 12.f; vec3 q = lerp(b.a, b.b, u); q.x += std::sin(u * 9 + i) * R * .14f * u; q.z += std::cos(u * 7 + i * 2) * R * .14f * u; tp.push_back(q); tr.push_back(R * .06f * (1 - u * .85f)); }
      rigid(skin, tube(tp, tr, 6), mat4(), c * 1.1f, i + 1);
      rigid(glow, mg::ellipsoid(vec3(R * .07f), 8, 6), translate(b.a + vec3(b.a.x * .7f, 0, b.a.z * .7f)), vec3(1), 0);
    }
    for (int i = 0; i < 4; i++) { float a = i * TAU / 4 + .5f; rigid(glow, mg::ellipsoid({R * .12f, R * .07f, R * .28f}, 10, 8), translate(vec3(std::cos(a) * R * .25f, R * .52f, std::sin(a) * R * .25f)) * rotY(PI * .5f - a), vec3(1), 0); }
  } else {
    SkinDef sk; sk.seed = k.seed; sk.aquatic = true; sk.blend = .7f;
    vec3 water = d.biome == B_TOXIC ? vec3(.30f, .38f, .10f) : d.biome == B_OCEAN ? vec3(.08f, .22f, .34f) : vec3(.12f, .22f, .20f);
    float hue = r.f();
    vec3 own = t == TC_SHOAL ? hsv(hue, r.range(.55f, .85f), r.range(.55f, .85f)) : hsv(hue, r.range(.15f, .4f), r.range(.2f, .4f));
    sk.base = srgbToLin(lerp(own, water, t == TC_SHOAL ? .15f : .5f)); sk.back = sk.base * .32f;
    sk.belly = srgbToLin(t == TC_SHOAL ? vec3(.86f, .88f, .86f) : vec3(.72f, .74f, .70f));
    sk.pattern = t == TC_SHOAL ? srgbToLin(hsv(std::fmod(hue + .45f, 1.f), .8f, .9f)) : t == TC_SHARK ? sk.base * .4f : sk.base * 2.2f;
    sk.style = t == TC_SHOAL ? 1 : t == TC_SHARK ? r.irange(0, 1) * 3 : 0; sk.freq = (t == TC_SHOAL ? 2.2f : 3.5f) / std::max(.25f, len * .4f);
    sk.bumpFreq = 40.f / std::max(.5f, len * .5f); sk.bump = .004f * std::min(len, 4.f); sk.height = 1;
    skin = surface(k.bones, sk, t == TC_SHOAL ? 70 : t == TC_SHARK ? 130 : 180);
    float flat_ = t == TC_SHOAL ? .52f : t == TC_SHARK ? .82f : .9f;   // тело сжато с боков
    skin.box = AABB();
    for (Vertex& v : skin.v) { v.px *= flat_; vec3 n = normalize(vec3(v.nx / flat_, v.ny, v.nz)); v.nx = n.x; v.ny = n.y; v.nz = n.z; skin.box.add({v.px, v.py, v.pz}); }
    vec3 fc = sk.back * 1.6f;
    if (t == TC_LEVIATHAN) {
      fc = sk.back * 1.3f;
      for (float s : {-1.f, 1.f}) {
        fin(skin, {{0, 0, -len * .46f}, {s * len * .06f, 0, -len * .49f}, {s * len * .19f, 0, -len * .6f}, {s * len * .06f, 0, -len * .57f}, {0, 0, -len * .53f}}, fc, 4);   // хвостовая лопасть
        fin(skin, {{s * R * .7f, -R * .45f, len * .16f}, {s * R * 2.6f, -R * 1.2f, -len * .04f}, {s * R * 2.3f, -R * 1.2f, -len * .09f}, {s * R * .8f, -R * .5f, len * .05f}}, fc, 0);
      }
      fin(skin, {{0, R * .8f, -len * .1f}, {0, R * 1.3f, -len * .19f}, {0, R * .62f, -len * .2f}}, fc, 2);
      for (int i = 0; i < 9; i++) { float u = i / 8.f; vec3 p{0, R * (.86f - .1f * u), len * (-.02f + .3f * u)}; rigid(gloss, mg::ellipsoid({R * .09f, R * .06f, R * .12f}, 8, 6), translate(p), sk.base * 1.8f, u > .7f ? 1 : 0); }   // наросты на спине
    } else {
      float s_ = t == TC_SHARK ? 1.f : .7f;
      fin(skin, {{0, R * .85f, len * .1f}, {0, R + len * .14f * s_, -len * .05f}, {0, R + len * .09f * s_, -len * .055f}, {0, R * .78f, -len * .09f}}, fc, 0);       // спинной
      fin(skin, {{0, 0, -len * .45f}, {0, len * .15f * s_, -len * .62f}, {0, len * .02f, -len * .54f}, {0, -len * .1f * s_, -len * .59f}}, fc, 4);                   // хвост
      for (float s : {-1.f, 1.f}) fin(skin, {{s * R * flat_ * .8f, -R * .35f, len * .17f}, {s * (R * 2.3f * s_), -R * 1.0f, len * .01f}, {s * R * flat_ * .8f, -R * .45f, len * .06f}}, fc, 0);   // грудные
      fin(skin, {{0, -R * .5f, -len * .25f}, {0, -R - len * .05f * s_, -len * .34f}, {0, -R * .3f, -len * .35f}}, fc, 3);
    }
    vec3 iris = srgbToLin(hsv(r.range(.08f, .16f), .7f, .9f));
    float er = t == TC_SHOAL ? R * .2f : R * .11f, hz = len * (t == TC_LEVIATHAN ? .3f : .34f);
    float headW = R * (t == TC_LEVIATHAN ? .78f : .66f) * flat_;
    for (float s : {-1.f, 1.f}) {
      rigid(irr ? glow : gloss, mg::ellipsoid(vec3(er), 14, 10), translate(vec3(s * headW, R * .15f, hz)), irr ? vec3(1) : iris, 1);
      rigid(gloss, mg::ellipsoid({er * .45f, er * .55f, er * .45f}, 10, 8), translate(vec3(s * (headW + er * .75f), R * .15f, hz + er * .2f)), vec3(.004f), 1);
      std::vector<vec3> mouth; std::vector<float> mr;
      for (int i = 0; i <= 6; i++) { float u = i / 6.f; float z = lerpf(len * .455f, len * .3f, u); mouth.push_back({s * headW * (.25f + .8f * std::sqrt(u)), -R * .34f, z}); mr.push_back(R * .035f); }
      rigid(gloss, tube(mouth, mr, 5), mat4(), sk.back * .2f, 1);
      if (t == TC_SHARK) {
        for (int i = 0; i < 6; i++) { float u = (i + .3f) / 6.5f; vec3 p{s * headW * (.25f + .8f * std::sqrt(u)), -R * .37f, lerpf(len * .455f, len * .3f, u)}; rigid(gloss, tube({p, p + vec3(0, -R * .16f, 0)}, {R * .04f, .002f}, 5), mat4(), srgbToLin({.92f, .9f, .82f}), 1); }   // зубы
        for (int i = 0; i < 4; i++) { float z = len * (.17f - .035f * i); std::vector<vec3> g = {{s * R * flat_ * .99f, R * .28f, z}, {s * R * flat_ * 1.02f, -R * .05f, z - len * .006f}, {s * R * flat_ * .95f, -R * .38f, z}}; rigid(gloss, tube(g, {R * .012f, R * .025f, R * .012f}, 5), mat4(), sk.back * .25f, 0); }   // жабры
      }
    }
    if (irr || (toxic && t != TC_SHARK)) for (float s : {-1.f, 1.f}) for (int i = 0; i < 6; i++) { float z = len * (.2f - .09f * i); int bone = z >= 0 ? 0 : z > -len * .2f ? 2 : 3; float rr = bone == 0 ? R : bone == 2 ? R * .82f : R * .55f; rigid(glow, mg::ellipsoid(vec3(R * .07f), 8, 6), translate(vec3(s * rr * flat_ * .98f, R * .05f, z)), vec3(1), bone); }
  }
  L.skin = upload(skin);
  if (!gloss.i.empty()) { mg::finish(gloss); L.gloss = upload(gloss); }
  if (!glow.i.empty()) { mg::finish(glow); L.glow = upload(glow); }
  L.body = std::move(skin);
  L.skinMat = rnd::Material(); L.skinMat.flags = 8; L.skinMat.doubleSided = true; L.skinMat.rough = t == TC_SHOAL ? .22f : .34f; L.skinMat.metal = t == TC_SHOAL ? .35f : 0;
  if (t == TC_JELLY) { L.skinMat.rough = .2f; L.skinMat.emission = glowColor * .5f; }
  else { L.skinMat.kind = 4; L.skinMat.refract = ((t == TC_SHOAL ? 0 : 2) * 250 + clampi((int)(k.size * 100), 1, 249)) * .001f + .0002f; }
  L.glossMat = rnd::Material(); L.glossMat.flags = 8; L.glossMat.rough = .12f;
  L.glowMat = rnd::Material(); L.glowMat.flags = 8; L.glowMat.albedo = vec4(glowColor, 1); L.glowMat.emission = glowColor * 3.f; L.glowMat.rough = .3f;
  return L;
}

// ---------------- жизнь ----------------
void Fauna::clear() {
  if (!looks.empty()) {
    gpu::waitIdle();
    for (auto& k : looks) for (auto* m : {&k.skin, &k.gloss, &k.glow}) if (*m) meshes::release(m->release());
    for (auto& s : stains) if (s.second.mesh) meshes::release(s.second.mesh.release());
  }
  looks.clear(); stains.clear(); Ecosystem::clear();
}

void Fauna::spawn(const Planet& p) {
  clear();
  Ecosystem::spawn(p);
  for (BeastKind& k : kinds) {
    looks.push_back(k.diet == 3 ? makeWaterLook(p.desc, k) : makeLook(p.desc, k));
  }
  for (Beast& b : beasts) b.bones.assign(kinds[b.kind].bones.size() * 2, mat4());
}

static mat4 boneFrame(vec3 a, vec3 b, vec3 side) {
  vec3 y = normalize(b - a), x = normalize(side - y * dot(side, y)), z = cross(x, y);
  mat4 m; m(0, 0) = x.x; m(1, 0) = x.y; m(2, 0) = x.z; m(0, 1) = y.x; m(1, 1) = y.y; m(2, 1) = y.z; m(0, 2) = z.x; m(1, 2) = z.y; m(2, 2) = z.z; m(0, 3) = a.x; m(1, 3) = a.y; m(2, 3) = a.z; return m;
}
static mat4 rigidInverse(const mat4& m) {
  mat4 r; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r(i, j) = m(j, i);
  for (int i = 0; i < 3; i++) r(i, 3) = -(r(i, 0) * m(0, 3) + r(i, 1) * m(1, 3) + r(i, 2) * m(2, 3));
  return r;
}
static vec3 boneSide(const Bone& b) { vec3 d = normalize(b.b - b.a); return std::fabs(d.x) > .9f ? vec3(0, 0, 1) : vec3(1, 0, 0); }

void Fauna::pose(const Planet& p, Beast& b) {
  BeastKind& k = kinds[b.kind]; size_t n = k.bones.size();
  if (b.bones.size() != n * 2) { b.bones.assign(n * 2, mat4()); b.snap = true; }
  std::copy(b.bones.begin(), b.bones.begin() + n, b.bones.begin() + n);
  std::vector<vec3> A(n), B(n); for (size_t i = 0; i < n; i++) { A[i] = k.bones[i].a; B[i] = k.bones[i].b; }
  auto turnAbout = [](vec3 q, vec3 o, float yaw, float pitch) {
    vec3 d = q - o; float c = std::cos(pitch), s = std::sin(pitch); d = {d.x, d.y * c - d.z * s, d.y * s + d.z * c};
    c = std::cos(yaw); s = std::sin(yaw); d = {d.x * c + d.z * s, d.y, -d.x * s + d.z * c}; return o + d;
  };
  auto chain = [&](int first, int last, int attachTo, float yaw, float pitch) {
    // поворот цепочки костей вокруг начала первой, каждая следующая — ещё немного
    vec3 o = k.bones[first].a, prevEnd = attachTo < 0 ? o : attachTo == 1 ? B[1] : attachTo == 0 ? A[0] : B[attachTo];
    float yy = 0, pp = 0;
    for (int i = first; i <= last; i++) {
      yy += yaw; pp += pitch; vec3 d = k.bones[i].b - k.bones[i].a; vec3 off = i == first ? vec3(0) : k.bones[i].a - k.bones[i - 1].b;
      A[i] = prevEnd + off; B[i] = A[i] + turnAbout(d, vec3(0), yy, pp); prevEnd = B[i];
    }
  };
  if (k.diet == 3 && k.tactic == TC_JELLY) {   // купол толчками, щупальца отстают
    float beat = std::sin(b.phase * 1.3f);
    for (size_t i = 0; i < n; i++) {
      vec3 o = i ? k.bones[i].a : vec3(0, -k.bodyR * .1f, 0); float c = 1 + .13f * beat;
      mat4 m = translate(vec3(o.x * c, o.y, o.z * c)) * (i ? rotZ(std::sin(b.t * 1.1f + (float)i) * .14f - o.x * beat * .7f) * rotX(std::cos(b.t * .9f + (float)i * 1.7f) * .14f + o.z * beat * .7f) : scale(vec3(c, 1 - .2f * beat, c))) * translate(o * -1.f);
      b.bones[i] = m;
    }
    if (b.snap) { std::copy(b.bones.begin(), b.bones.begin() + n, b.bones.begin() + n); b.prevM = b.M; b.snap = false; }
    return;
  }
  if (k.diet == 3) {   // волна по телу: от головы к хвосту; у левиафана — вверх-вниз
    bool up = k.tactic == TC_LEVIATHAN; float amp = (up ? .07f : .1f) + std::min(.1f, b.speed * (up ? .015f : .022f));
    auto bend = [&](vec3 v, float a) { return turnAbout(v, vec3(0), up ? 0 : a, up ? a : 0); };
    B[0] = k.bones[0].b;
    A[1] = B[0]; B[1] = A[1] + bend(k.bones[1].b - k.bones[1].a, -std::sin(b.phase + .5f) * amp * .3f);
    vec3 end = k.bones[0].a;
    for (size_t i = 2; i <= 4; i++) { A[i] = end; B[i] = end + bend(k.bones[i].b - k.bones[i].a, std::sin(b.phase - (float)(i - 2) * 1.0f) * amp * (float)(i - 1)); end = B[i]; }
  } else if (k.diet == 2) {
    float flap = std::sin(b.phase), lag = std::sin(b.phase - .9f);
    float glide = sstep(.2f, .7f, std::sin(b.t * .37f));
    for (size_t i = 8; i + 1 < n; i += 2) {
      float s = k.bones[i].a.x < 0 ? -1.f : 1.f;
      float a1 = lerpf(flap * .75f, .14f, glide), a2 = a1 + lerpf(lag * .55f, .05f, glide);
      vec3 v1 = k.bones[i].b - k.bones[i].a, v2 = k.bones[i + 1].b - k.bones[i + 1].a;
      auto lift = [s](vec3 v, float a) { float c = std::cos(a), sn = std::sin(a); float x = v.x * s; return vec3((x * c - v.y * sn) * s, x * sn + v.y * c, v.z); };
      B[i] = A[i] + lift(v1, a1); A[i + 1] = B[i]; B[i + 1] = A[i + 1] + lift(v2, a2);
    }
    chain(5, 7, -1, std::sin(b.t * 1.7f) * .08f, std::sin(b.phase - 1.6f) * .09f);
  } else {
    float moving = sstep(.05f, .6f, b.speed), run = sstep(k.speed * 1.2f, k.run, b.speed);
    const gait::State& s = b.gait; float L = std::max(k.hipY, .1f);
    float dz = (s.z - .91f) * L + std::sin(b.t * (b.state == BS_SLEEP ? 1.1f : 1.6f)) * .008f * k.size;   // подъём тела и дыхание
    dz -= b.crouch * .28f * L + b.lie * std::max(0.f, k.hipY - k.bodyR * 1.05f);   // крадётся или лежит
    float leap = b.leap >= 0 ? std::sin(PI * saturate(b.leap)) : 0;
    float cp = std::cos(clampf(s.pitch, -.45f, .45f)), sp = std::sin(clampf(s.pitch, -.45f, .45f));
    float cr = std::cos(clampf(s.roll, -.35f, .35f)), sr = std::sin(clampf(s.roll, -.35f, .35f));
    vec3 pivot(0, k.hipY, 0);
    auto carry = [&](vec3 q) {   // точка тела с учётом тангажа, крена и высоты
      vec3 d = q - pivot; d = {d.x, d.y * cp + d.z * sp, d.z * cp - d.y * sp};
      d = {d.x * cr - d.y * sr, d.y * cr + d.x * sr, d.z};
      return pivot + d + vec3(0, dz, 0);
    };
    // шея опускается к траве, когда животное пасётся
    float graze = b.head;
    float headYaw = std::sin(b.t * .6f) * .16f * (1 - moving);
    vec3 n0 = B[1];
    vec3 nd = k.bones[2].b - k.bones[2].a; float nl = length(nd);
    float down = 0; if (graze > 0) { float reach = std::max(0.f, n0.y - .12f * k.size); down = graze * (std::asin(clampf(reach / (nl + length(k.bones[3].b - k.bones[3].a) + .01f), 0, 1)) + std::atan2(nd.y, nd.z)); }
    down += s.pitch * .6f + b.lie * .45f + b.crouch * .25f;   // голова держится ровнее тела
    float roar = b.state == BS_ROAR ? sstep(0.f, .3f, 1.8f - b.timer) : 0;
    down -= roar * .55f;
    A[2] = n0; B[2] = n0 + turnAbout(nd, vec3(0), headYaw, down);
    for (int i = 3; i <= 4; i++) {
      vec3 rel = k.bones[i].a - k.bones[2].b; A[i] = B[2] + turnAbout(rel, vec3(0), headYaw * 1.4f, down * .9f);
      B[i] = A[i] + turnAbout(k.bones[i].b - k.bones[i].a, vec3(0), headYaw * 1.4f, down * .9f + (i == 4 ? std::max(b.bite * .9f, roar * 1.0f + (b.state == BS_WINDUP || b.state == BS_POUNCE ? .7f : 0)) : 0));
    }
    // хвост отстаёт от тела
    chain(5, 7, 0, std::sin(b.t * (1.4f + run * 4) + 1) * .14f - clampf(s.droll * .12f, -.2f, .2f), std::sin(b.t * .9f) * .05f - run * .08f - clampf(s.dpitch * .1f, -.2f, .2f));
    std::vector<uint8_t> isLeg(n, 0); for (auto& lg : k.leg) for (int j = 0; j < 3; j++) isLeg[(size_t)lg.bone + j] = 1;
    for (size_t i = 0; i < n; i++) if (!isLeg[i]) { A[i] = carry(A[i]); B[i] = carry(B[i]); }
    // ноги: в опоре стопа неподвижна относительно земли, в переносе — дугой вперёд
    mat4 inv = inverse(b.M);
    for (size_t li = 0; li < k.leg.size(); li++) {
      auto& lg = k.leg[li];
      // физика идёт равными шагами и отстаёт от кадра на остаток acc — доводим опорную стопу, чтобы не скользила
      float lag = s.stance[li] ? s.v * b.acc : 0.f;
      vec3 foot = lg.foot + vec3(0, s.lift[li] * L, (s.fx[li] - lag - k.body.hipX((int)li)) * L);
      if (leap > 0) {   // в прыжке передние лапы тянутся вперёд, задние — назад
        float dir = lg.hip.z >= 0 && k.legs > 2 ? 1.f : -1.f;
        foot = foot + vec3(0, k.hipY * .3f * leap, dir * k.stride * .55f * leap);
      } else {
        vec3 w = (b.M * vec4(foot.x, 0, foot.z, 1)).xyz();
        float gy = p.height(w.x, w.z);
        vec3 local = (inv * vec4(w.x, gy, w.z, 1)).xyz();
        foot.y += clampf(local.y, -k.hipY * .4f, k.hipY * .4f);
      }
      vec3 hip = carry(lg.hip);
      vec3 d = foot - hip; float dist = clampf(length(d), std::fabs(lg.l1 - lg.l2) + .01f, lg.l1 + lg.l2 - .002f); vec3 dir = normalize(d);
      float a = (lg.l1 * lg.l1 - lg.l2 * lg.l2 + dist * dist) / (2 * dist), h = std::sqrt(std::max(0.f, lg.l1 * lg.l1 - a * a));
      vec3 knee = hip + dir * a + normalize(lg.pole - dir * dot(lg.pole, dir)) * h, end = hip + dir * dist;
      int i = lg.bone; A[i] = hip; B[i] = knee; A[i + 1] = knee; B[i + 1] = end; A[i + 2] = end; B[i + 2] = end + (k.bones[i + 2].b - k.bones[i + 2].a);
    }
  }
  for (size_t i = 0; i < n; i++) {
    vec3 side = boneSide(k.bones[i]);
    b.bones[i] = boneFrame(A[i], B[i], side) * rigidInverse(boneFrame(k.bones[i].a, k.bones[i].b, side));
  }
  if (b.snap) { std::copy(b.bones.begin(), b.bones.begin() + n, b.bones.begin() + n); b.prevM = b.M; b.snap = false; }
}

Ecosystem::Events Fauna::update(const Planet& p, float dt, const Prey& me, bool night) {
  Events ev = Ecosystem::update(p, dt, me, night);
  for (Beast& b : beasts) {
    if (b.gone) continue;
    size_t n = kinds[b.kind].bones.size();
    vec3 d = b.pos - me.pos;
    if (b.state == BS_DEAD) continue;   // мёртвым телом управляет регдолл
    if (dot(d, d) < (kinds[b.kind].tactic >= TC_SOARER ? 320 * 320 : 180 * 180) || b.snap) pose(p, b);
    else std::copy(b.bones.begin(), b.bones.begin() + n, b.bones.begin() + n);
  }
  return ev;
}

// шкура с пятнами крови: чем ближе к ране, тем темнее и мокрее; вниз от раны тянутся потёки
const GpuMesh* Fauna::skinOf(int i) {
  const Beast& b = beasts[i]; Look& L = looks[b.kind];
  auto it = stains.find(i);
  if (b.wounds.empty()) { if (it != stains.end()) { if (it->second.mesh) meshes::release(it->second.mesh.release()); stains.erase(it); } return L.skin.get(); }
  Stain& s = stains[i];
  if (!s.mesh || s.life != b.life || s.rev != b.woundRev) {
    MeshData m = L.body; uint32_t ns = hashU((uint32_t)i * 977u + b.life);
    vec3 blood = srgbToLin({.36f, .008f, .0f}), clot = srgbToLin({.14f, .004f, .0f});
    for (Vertex& v : m.v) {
      vec3 q{v.px, v.py, v.pz}; float wet = 0, core = 0;
      for (const Wound& w : b.wounds) {
        vec3 e = q - w.at; float drop = std::max(0.f, -e.y);
        if (std::fabs(e.x) > w.r * 3 || std::fabs(e.z) > w.r * 3 || e.y > w.r * 2 || drop > w.r * 9) continue;
        float rag = vnoise3(q * 38.f, ns) * .75f + vnoise3(q * 110.f, ns + 1) * .45f;
        float d = length(e) / w.r + (rag - .6f) * 1.1f;
        wet = std::max(wet, sstep(1.45f, .65f, d)); core = std::max(core, sstep(.75f, .2f, d));
        if (drop > 0) {   // потёки: узкие неровные струйки
          float stream = vnoise3(vec3(q.x * 55, q.y * 3, q.z * 55), ns + 2);
          float side = std::sqrt(e.x * e.x + e.z * e.z) / w.r;
          wet = std::max(wet, sstep(.56f, .72f, stream) * sstep(1.5f, .7f, side) * sstep(9.f, 2.f, drop / w.r) * .95f);
        }
      }
      if (wet <= .01f) continue;
      vec3 c{v.col[0] / 255.f, v.col[1] / 255.f, v.col[2] / 255.f};
      c = lerp(c, lerp(blood, clot, core), std::min(1.f, wet * 1.1f));
      v.col[0] = (uint8_t)(saturate(c.x) * 255); v.col[1] = (uint8_t)(saturate(c.y) * 255); v.col[2] = (uint8_t)(saturate(c.z) * 255);
      v.col[3] = (uint8_t)(255 - 255 * saturate(wet));   // прозрачность вершины = «мокрость» для шейдера шкуры
    }
    if (s.mesh) meshes::release(s.mesh.release());
    s.mesh = upload(m); s.life = b.life; s.rev = b.woundRev;
  }
  return s.mesh.get();
}

void Fauna::draw(Frame& f) {
  for (int i = 0; i < (int)beasts.size(); i++) {
    Beast& b = beasts[i]; if (b.gone) continue;
    BeastKind& k = kinds[b.kind]; Look& L = looks[b.kind];
    mat4 M = drawMatrix(b), prev = b.prevM;
    float far_ = k.tactic == TC_LEVIATHAN || k.tactic == TC_SOARER ? 800.f : k.tactic == TC_SHOAL || k.tactic == TC_JELLY ? 110.f : 280.f;
    if (length(b.pos - f.cam.pos) > far_) continue;
    float r = (k.bodyLen + k.hipY + k.size) * 1.6f + 1;
    // окрас — наследуемый: светлые и тёмные, густошёрстные и голые видны в одном стаде
    const Genes& g = b.gene; float light = std::exp((g.shade - .5f) * 1.5f), fur = g.coat - .5f, warm = (hash2(i, (int)b.life, 71) - .5f) * .2f;
    vec4 hide{light * (1 + warm + fur * .1f), light * (1 + fur * .12f), light * (1 - warm + fur * .22f), 1};
    auto part = [&](const GpuMesh* m, const rnd::Material& mat, bool coat = false) {
      if (!m) return;
      rnd::Draw& d = f.add(m, M, mat, length(b.pos - f.cam.pos) < 110);
      d.prevM = prev; d.bones = b.bones.data(); d.nBones = (int)k.bones.size(); d.nLod = 0; d.clu = nullptr;
      if (coat) d.tint = hide;
      d.box = AABB(); d.box.add(b.pos - vec3(r)); d.box.add(b.pos + vec3(r));
    };
    part(skinOf(i), L.skinMat, true); part(L.gloss.get(), L.glossMat); part(L.glow.get(), L.glowMat);
  }
}
