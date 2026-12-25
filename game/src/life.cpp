#include "life.h"
#include "core/jobs.h"
#include "gfx/res.h"
#include <algorithm>

// веса нейросети походки (обучает tools/train_gait.cpp)
static const float GAIT_NET[gait::NW] = {
#include "gait_weights.inc"
};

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

struct SkinDef { vec3 base, belly, pattern, back; int style = 0; float freq = 3, bump = 0, bumpFreq = 20; uint32_t seed = 1; float height = 1; };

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
  float mottle = .82f + .36f * vnoise3(p * (s.freq * 6), s.seed + 5);
  float pore = .9f + .2f * sstep(.2f, .7f, cells(p * (s.bumpFreq * 1.3f), s.seed + 6));
  float ground = .72f + .28f * sstep(0.f, s.height * .5f, p.y);   // ноги темнее от пыли
  return c * (mottle * pore * ground);
}

static MeshData surface(const std::vector<Bone>& bones, const SkinDef& sk, int res) {
  AABB box; for (const Bone& b : bones) { float r = std::max(b.ra, b.rb) * 1.3f + .03f; box.add(b.a - vec3(r)); box.add(b.a + vec3(r)); box.add(b.b - vec3(r)); box.add(b.b + vec3(r)); }
  vec3 ext = box.hi - box.lo; float cell = std::max(ext.x, std::max(ext.y, ext.z)) / res;
  int nx = (int)(ext.x / cell) + 3, ny = (int)(ext.y / cell) + 3, nz = (int)(ext.z / cell) + 3; vec3 o = box.lo - vec3(cell);
  std::vector<float> f((size_t)nx * ny * nz);
  auto sdf = [&](vec3 p) {
    float d = 1e9f;
    for (const Bone& b : bones) {
      float e = segDist(p, b); float k = std::min(.14f, (b.ra + b.rb) * .45f);
      float h = saturate(.5f + .5f * (d - e) / std::max(k, 1e-4f));
      d = d * (1 - h) + e * h - k * h * (1 - h);   // не lerp: при d = 1e9 тот теряет точность
    }
    if (std::fabs(d) < .08f && sk.bump > 0) d += (cells(p * sk.bumpFreq, sk.seed + 11) - .5f) * sk.bump + (vnoise3(p * (sk.bumpFreq * .3f), sk.seed + 12) - .5f) * sk.bump * 1.6f;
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
  // нормали из поля, цвет из узора, веса костей по близости
  jobs::each(m.v.size(), 256, [&](size_t i) {
    Vertex& v = m.v[i]; vec3 p{v.px, v.py, v.pz}; float e = cell * .6f;
    vec3 n = normalize(vec3(sdf(p + vec3(e, 0, 0)) - sdf(p - vec3(e, 0, 0)), sdf(p + vec3(0, e, 0)) - sdf(p - vec3(0, e, 0)), sdf(p + vec3(0, 0, e)) - sdf(p - vec3(0, 0, e))));
    v.nx = n.x; v.ny = n.y; v.nz = n.z; v.u = p.z; v.v = p.y;
    vec3 c = skinColor(sk, p, n); v.col[0] = (uint8_t)(saturate(c.x) * 255); v.col[1] = (uint8_t)(saturate(c.y) * 255); v.col[2] = (uint8_t)(saturate(c.z) * 255); v.col[3] = 255;
    int bj[4] = {0, 0, 0, 0}; float bd[4] = {1e9f, 1e9f, 1e9f, 1e9f};
    for (size_t k = 0; k < bones.size(); k++) {
      float d = segDist(p, bones[k]);
      for (int s = 0; s < 4; s++) if (d < bd[s]) { for (int t = 3; t > s; t--) { bd[t] = bd[t - 1]; bj[t] = bj[t - 1]; } bd[s] = d; bj[s] = (int)k; break; }
    }
    float w[4], sum = 0; for (int s = 0; s < 4; s++) { w[s] = bd[s] > 1e8f ? 0 : std::exp(-std::max(0.f, bd[s] - bd[0]) / .035f); sum += w[s]; }
    for (int s = 0; s < 4; s++) { v.j[s] = (uint8_t)bj[s]; v.w[s] = (uint8_t)(w[s] / sum * 255 + .5f); }
  });
  return m;
}

// деталь, жёстко привязанная к одной кости
static void rigid(MeshData& dst, MeshData src, const mat4& M, vec3 color, int bone) {
  size_t a = dst.v.size(); mg::append(dst, src, M, color);
  for (size_t i = a; i < dst.v.size(); i++) { Vertex& v = dst.v[i]; v.j[0] = (uint8_t)bone; v.j[1] = v.j[2] = v.j[3] = 0; v.w[0] = 255; v.w[1] = v.w[2] = v.w[3] = 0; }
}

static std::string beastName(Rng& r) {
  static const char* a[] = {"ка", "му", "ри", "то", "зо", "ве", "ны", "ха", "лу", "ги", "ор", "эн", "ша", "ду", "пи"};
  static const char* b[] = {"рат", "лон", "мис", "гор", "вун", "тек", "пад", "зир", "нок", "шур", "бик", "сол"};
  std::string s = a[r.irange(0, 14)]; if (r.chance(.4f)) s += a[r.irange(0, 14)]; s += b[r.irange(0, 11)];
  // первая буква — прописная (UTF-8, кириллица а..я)
  unsigned char c0 = s[0], c1 = s[1];
  if (c0 == 0xD0 && c1 >= 0xB0 && c1 <= 0xBF) s[1] = (char)(c1 - 0x20);
  else if (c0 == 0xD1 && c1 >= 0x80 && c1 <= 0x8F) { s[0] = (char)0xD0; s[1] = (char)(c1 + 0x20); }
  return s;
}

// ---------------- вид ----------------
static BeastKind makeKind(const PlanetDesc& d, int diet, uint32_t seed) {
  Rng r(seed); BeastKind k; k.diet = diet; k.name = beastName(r);
  float g = d.gravity / 9.81f;
  bool cold = d.tempC < -5, hot = d.tempC > 30, wet = d.humidity > .55f, dry = d.humidity < .28f, toxic = d.toxin > .005f, irr = d.radiation > .35f;
  float stocky = clampf(std::pow(g, .9f), .6f, 1.6f);
  if (cold) stocky *= 1.22f;
  if (hot) stocky *= .86f;
  float size = r.range(.75f, 1.25f) * clampf(1.05f / std::pow(g, .6f), .7f, 1.45f) * (diet == 1 ? 1.05f : diet == 2 ? .55f : 1.f);
  if (cold) size *= 1.12f;
  k.size = size;
  k.legs = diet == 2 ? 0 : (g > 1.15f ? (r.chance(.6f) ? 6 : 4) : toxic && r.chance(.45f) ? 6 : r.chance(.22f) ? 2 : 4);
  float bodyR = .24f * size * std::sqrt(stocky) * r.range(.85f, 1.15f);
  float L = size * (k.legs == 6 ? r.range(1.0f, 1.35f) : k.legs == 2 ? r.range(.45f, .6f) : r.range(.6f, 1.0f)) * (cold ? .85f : 1);
  float legLen = size * r.range(.55f, .85f) / std::pow(g, .55f) * (hot ? 1.12f : cold ? .8f : 1) * (diet == 1 ? 1.08f : 1) * (k.legs == 6 ? .8f : 1);
  float legR = .062f * size * stocky * (k.legs == 2 ? 1.3f : 1);
  float hipY = legLen * .93f + bodyR * .25f;
  float cy = hipY + bodyR * .35f;
  k.hipY = cy; k.bodyLen = L;
  float headR = bodyR * r.range(.55f, .72f) * (diet == 1 ? 1.12f : 1);
  float neckL = size * r.range(.18f, diet == 0 ? .6f : .34f) * (g > 1.2f ? .7f : 1);
  float neckUp = r.range(.35f, 1.0f);
  float tailL = size * r.range(.25f, .95f) * (cold ? .6f : 1) * (k.legs == 2 ? 1.4f : 1);
  auto bone = [&](vec3 a, vec3 b, float ra, float rb) { k.bones.push_back({a, b, ra, rb}); return (int)k.bones.size() - 1; };

  if (diet == 2) {
    // летун: тело, голова, хвост; крылья — отдельно
    bodyR = .11f * size; L = .42f * size; cy = 0; k.hipY = 0;
    bone({0, 0, -L * .5f}, {0, 0, 0}, bodyR * .8f, bodyR);
    bone({0, 0, 0}, {0, .01f, L * .35f}, bodyR, bodyR * .75f);
    bone({0, .01f, L * .35f}, {0, .05f, L * .55f}, bodyR * .5f, bodyR * .42f);
    bone({0, .05f, L * .55f}, {0, .03f, L * .82f}, bodyR * .55f, bodyR * .16f);
    bone({0, .03f, L * .7f}, {0, .0f, L * .85f}, bodyR * .18f, bodyR * .08f);
    bone({0, 0, -L * .5f}, {0, 0, -L * .9f}, bodyR * .5f, bodyR * .22f);
    bone({0, 0, -L * .9f}, {0, 0, -L * 1.3f}, bodyR * .22f, bodyR * .08f);
    bone({0, 0, -L * 1.3f}, {0, 0, -L * 1.6f}, bodyR * .08f, bodyR * .03f);
    headR = bodyR * .55f;
  } else {
    float z0 = -L * .5f, z1 = L * .5f, hump = r.range(-.04f, .1f) * size;
    bone({0, cy - bodyR * .06f, z0}, {0, cy + hump, 0}, bodyR * r.range(.8f, 1.0f), bodyR * r.range(.95f, 1.15f));        // таз
    bone({0, cy + hump, 0}, {0, cy + (k.legs == 2 ? .12f * size : 0), z1}, bodyR * r.range(.95f, 1.15f), bodyR * r.range(.85f, 1.05f));   // грудь
    vec3 n0 = k.bones[1].b, n1 = n0 + normalize(vec3(0, neckUp, 1)) * neckL;
    bone(n0, n1, bodyR * .55f, headR * .72f);
    vec3 h1 = n1 + normalize(vec3(0, -.25f, 1)) * (headR * r.range(1.7f, 2.5f));
    bone(n1, h1, headR, headR * r.range(.34f, .55f));
    bone(n1 + vec3(0, -headR * .5f, headR * .2f), h1 + vec3(0, -headR * .48f, -headR * .15f), headR * .42f, headR * .16f);   // челюсть
    vec3 t0 = k.bones[0].a, t1 = t0 + vec3(0, -.05f, -1) * (tailL * .4f), t2 = t1 + vec3(0, -.22f, -1) * (tailL * .33f), t3 = t2 + vec3(0, -.2f, -1) * (tailL * .3f);
    bone(t0, t1, bodyR * .55f, bodyR * .3f);
    bone(t1, t2, bodyR * .3f, bodyR * .16f);
    bone(t2, t3, bodyR * .16f, bodyR * .05f);
    if (dry && diet == 0) { k.bones[0].rb *= 1.18f; k.bones[1].ra *= 1.3f; }   // горб с запасом воды и жира
    if (d.pressure < .6f) k.bones[1].rb *= 1.25f;                              // бочкообразная грудь: большие лёгкие
    // ноги
    int pairs = k.legs / 2;
    for (int p = 0; p < pairs; p++) for (int s = -1; s <= 1; s += 2) {
      float z = pairs == 1 ? 0 : lerpf(z0 + bodyR * .2f, z1 - bodyR * .15f, (float)p / (pairs - 1));
      BeastKind::Leg lg;
      lg.hip = {s * bodyR * .72f, cy - bodyR * .3f, z};
      lg.foot = {s * (bodyR * .9f + (k.legs == 6 ? legLen * .45f : legR)), legR * .55f, z + (k.legs == 2 ? legR : 0) + (k.legs == 6 ? (p - 1) * legLen * .22f : 0)};
      bool hind = pairs == 1 || p == 0;
      lg.pole = k.legs == 6 ? normalize(vec3((float)s, 1.1f, 0)) : normalize(vec3(s * .12f, 0, hind ? 1.f : -1.f));
      float dist = length(lg.foot - lg.hip), tot = std::max(dist * 1.24f, legLen * (k.legs == 6 ? 1.3f : 1.f));
      lg.l1 = tot * .52f; lg.l2 = tot * .48f;
      lg.phase = k.legs == 2 ? (s < 0 ? 0 : .5f) : k.legs == 4 ? (((p == 0) == (s < 0)) ? 0 : .5f) : (((p % 2 == 0) == (s < 0)) ? 0 : .5f);
      // колено в позе привязки
      vec3 dir = normalize(lg.foot - lg.hip); float a = (lg.l1 * lg.l1 - lg.l2 * lg.l2 + dist * dist) / (2 * dist), h = std::sqrt(std::max(0.f, lg.l1 * lg.l1 - a * a));
      vec3 knee = lg.hip + dir * a + normalize(lg.pole - dir * dot(lg.pole, dir)) * h;
      lg.bone = bone(lg.hip, knee, legR * (hind ? 2.0f : 1.6f), legR * .9f);
      bone(knee, lg.foot, legR * .95f, legR * .55f);
      bone(lg.foot, lg.foot + vec3(0, -legR * .15f, legR * 1.6f), legR * .62f, legR * .42f);
      k.leg.push_back(lg);
    }
    float L2 = std::max(k.hipY, .1f), span = pairs == 1 ? L * .5f : (k.leg.back().hip.z - k.leg.front().hip.z) * .5f;
    k.body.legs = k.legs;
    k.body.a = clampf(span / L2, k.legs == 2 ? .15f : k.legs == 4 ? .3f : .45f, k.legs == 2 ? .5f : k.legs == 4 ? 1.0f : 1.1f);
    k.body.w = clampf(std::fabs(k.leg[0].foot.x) / L2, .18f, .5f);
  }

  // окраска: под цвет местности, хищники контрастнее
  SkinDef sk; sk.seed = seed; sk.height = std::max(k.hipY, .3f);
  vec3 ground = d.biome == B_ICE ? vec3(.72f, .76f, .8f) : d.biome == B_DESERT ? vec3(.62f, .46f, .28f) : d.biome == B_TOXIC ? vec3(.35f, .26f, .45f) : d.biome == B_VOLCANIC ? vec3(.12f, .09f, .08f) : d.biome == B_STEPPE ? vec3(.55f, .42f, .22f) : vec3(.28f, .25f, .16f);
  vec3 own = hsv(r.f(), r.range(.3f, .75f), r.range(.25f, .65f));
  if (cold) ground = vec3(.74f, .77f, .80f);
  sk.base = srgbToLin(lerp(own, ground, cold ? .8f : diet == 2 ? .2f : d.biome == B_DESERT ? .78f : .55f));   // в мороз мех белёсый — маскировка на снегу
  sk.back = sk.base * r.range(.35f, .7f);
  sk.belly = srgbToLin(lerp(ground, vec3(.85f, .80f, .68f), .6f));
  sk.pattern = diet == 1 ? sk.base * .14f : r.chance(.5f) ? sk.base * .35f : srgbToLin(hsv(r.f(), .65f, .7f));
  if (cold || d.biome == B_DESERT) sk.pattern = sk.base * .42f;   // на снегу и на песке пятна блёклые
  sk.style = diet == 1 ? 1 : r.irange(0, 3); sk.freq = r.range(3, 7) / size;
  sk.bumpFreq = (cold ? 38.f : dry ? 24.f : 32.f) / size; sk.bump = (cold ? .028f : dry ? .012f : wet ? .002f : .006f) * size;
  MeshData skin = surface(k.bones, sk, diet == 2 ? 90 : 160);

  MeshData gloss, glow;
  vec3 iris = srgbToLin(diet == 1 ? hsv(r.range(.08f, .15f), .9f, .85f) : hsv(r.range(.05f, .13f), .75f, .42f));
  int headBone = 3; const Bone hd = k.bones[headBone];
  bool dim = d.orbitAU > 1.8f;   // далёкое солнце — большие глаза
  float eyeR = headR * (irr ? .2f : toxic ? .24f : r.range(.17f, .27f)) * (dim ? 1.45f : 1);
  int eyePairs = toxic && r.chance(.5f) ? 2 : 1;
  for (int e = 0; e < eyePairs; e++) for (int s = -1; s <= 1; s += 2) {
    vec3 p = lerp(hd.a, hd.b, .34f + e * .26f) + vec3(s * lerpf(hd.ra, hd.rb, .34f + e * .26f) * (.82f - e * .04f), lerpf(hd.ra, hd.rb, .34f) * (.42f + e * .1f), 0);
    float er = eyeR * (1 - e * .35f); bool lum = irr || d.biome == B_VOLCANIC;
    rigid(lum ? glow : gloss, mg::ellipsoid(vec3(er), 18, 14), translate(p), lum ? vec3(1) : iris, headBone);
    vec3 look = normalize(vec3((float)s, .08f, .55f));
    rigid(gloss, mg::ellipsoid({er * .42f, er * (diet == 1 ? .66f : .46f), er * (diet == 1 ? .2f : .46f)}, 14, 10), translate(p + look * (er * .78f)), vec3(.004f, .003f, .003f), headBone);
    std::vector<vec3> lid; std::vector<float> lr;
    for (int i = 0; i <= 8; i++) { float a = -1.35f + i * .34f; lid.push_back(p + vec3(s * er * .5f * std::cos(a * .5f), er * (.62f + .45f * std::cos(a)), er * 1.12f * std::sin(a))); lr.push_back(er * (.26f - .02f * std::abs(i - 4))); }
    rigid(skin, mg::tube(lid, lr, 7), mat4(), sk.back, headBone);
  }
  // ноздри, рот и уши
  {
    float hr = hd.rb; vec3 nose = hd.b;
    for (int s = -1; s <= 1; s += 2) rigid(gloss, mg::ellipsoid({hr * .14f, hr * .11f, hr * .1f}, 8, 6), translate(nose + vec3(s * hr * .42f, hr * .25f, hr * .86f)), vec3(.012f, .008f, .007f), headBone);
    if (diet != 2) for (int s = -1; s <= 1; s += 2) {
      std::vector<vec3> path; std::vector<float> rad;
      for (int i = 0; i <= 8; i++) { float u = i / 8.f; vec3 c = lerp(hd.a, hd.b, .42f + .6f * u); float rr = lerpf(hd.ra, hd.rb, .42f + .6f * u); path.push_back(c + vec3(s * rr * (u > .98f ? .3f : .93f), -rr * (.36f + .06f * std::sin(u * 3)), 0)); rad.push_back(headR * .035f); }
      rigid(gloss, mg::tube(path, rad, 5), mat4(), sk.back * .25f, headBone);
    }
    if (diet != 2 && !(wet && !cold) && r.chance(.8f)) {
      float el = headR * r.range(.9f, 2.1f) * (hot ? 1.5f : cold ? .65f : 1);   // в жару уши крупнее — отдают тепло
      for (int s = -1; s <= 1; s += 2) {
        vec3 base = hd.a + vec3(s * hd.ra * .68f, hd.ra * .66f, -headR * .1f), dir = normalize(vec3(s * .55f, .8f, -.35f));
        std::vector<vec3> path; std::vector<float> rad;
        for (int i = 0; i <= 7; i++) { float u = i / 7.f; path.push_back(base + dir * (el * u) + vec3(0, 0, -el * .22f * u * u)); rad.push_back(el * .17f * std::sin(PI * (.22f + .78f * u)) + .003f); }
        MeshData ear = mg::tube(path, rad, 10);
        for (auto& v : ear.v) { vec3 q{v.px, v.py, v.pz}; float t = std::max(0.f, dot(q - base, dir)); vec3 c = base + dir * t; q.z = c.z - el * .22f * (t / el) * (t / el) + (q.z - c.z) * .38f; v.pz = q.z; }
        rigid(skin, ear, mat4(), lerp(sk.base, sk.back, .4f), headBone);
      }
    }
  }
  if (diet != 2) {
    // рога или клыки
    if (diet == 1) for (int s = -1; s <= 1; s += 2) for (int t = 0; t < 3; t++) {
      vec3 p = lerp(hd.a, hd.b, .55f + t * .17f) + vec3(s * lerpf(hd.ra, hd.rb, .55f + t * .17f) * .62f, -lerpf(hd.ra, hd.rb, .55f + t * .17f) * .5f, 0);
      std::vector<vec3> path = {p, p + vec3(s * headR * .04f, -headR * (t == 2 ? .55f : .28f), headR * .06f)};
      rigid(gloss, mg::tube(path, {headR * .09f, .002f}, 6), mat4(), srgbToLin({.85f, .8f, .68f}), headBone);
    } else if (r.chance(.7f)) for (int s = -1; s <= 1; s += 2) {
      vec3 p = hd.a + vec3(s * headR * .55f, headR * .7f, headR * .2f);
      float hl = headR * r.range(1.0f, 2.6f), curl = r.range(-.8f, .6f);
      std::vector<vec3> path; std::vector<float> rad;
      for (int i = 0; i <= 8; i++) { float u = i / 8.f; path.push_back(p + vec3(s * u * hl * .45f, std::sin(u * 1.9f) * hl * .75f, curl * u * u * hl)); rad.push_back(headR * .17f * (1 - u * .9f) * (1 + .12f * (i % 2))); }
      rigid(gloss, mg::tube(path, rad, 8), mat4(), srgbToLin({.38f, .30f, .2f}), headBone);
    }
    // когти
    for (const auto& lg : k.leg) for (int c = -1; c <= 1; c++) {
      vec3 p = k.bones[lg.bone + 2].b + vec3(c * legR * .3f, 0, 0);
      std::vector<vec3> path = {p, p + vec3(c * legR * .25f, -legR * .35f, legR * .7f)};
      rigid(gloss, mg::tube(path, {legR * .2f, .002f}, 5), mat4(), vec3(.03f, .025f, .02f), lg.bone + 2);
    }
    // гребень-радиатор в жару, жабры-фильтры в ядовитом воздухе, шипы у хищников
    if (hot) {
      for (int bi = 0; bi < 2; bi++) { const Bone& b = k.bones[bi]; for (int i = 0; i < 6; i++) {
        float u = (i + .5f) / 6; vec3 p = lerp(b.a, b.b, u) + vec3(0, lerpf(b.ra, b.rb, u) * .9f, 0);
        float hh = bodyR * (.5f + 1.1f * std::sin(PI * (bi * .5f + u * .5f)));
        std::vector<vec3> path = {p, p + vec3(0, hh, -hh * .25f)};
        rigid(gloss, mg::tube(path, {bodyR * .1f, .006f}, 6), mat4(), sk.pattern * 1.2f, bi);
      } }
    } else if (diet == 1 || g > 1.15f) {
      for (int bi = 0; bi < 2; bi++) { const Bone& b = k.bones[bi]; for (int i = 0; i < 4; i++) {
        float u = (i + .5f) / 4; vec3 p = lerp(b.a, b.b, u) + vec3(0, lerpf(b.ra, b.rb, u) * .88f, 0);
        std::vector<vec3> path = {p, p + vec3(0, bodyR * .42f, -bodyR * .28f)};
        rigid(gloss, mg::tube(path, {bodyR * .1f, .002f}, 6), mat4(), sk.back * .7f, bi);
      } }
    }
    if (toxic) for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 4; i++) {
      const Bone& nk = k.bones[2]; float u = .15f + i * .24f; vec3 p = lerp(nk.a, nk.b, u) + vec3(s * lerpf(nk.ra, nk.rb, u) * .9f, 0, 0);
      std::vector<vec3> path = {p, p + vec3(s * bodyR * .2f, -bodyR * .05f, -bodyR * .12f), p + vec3(s * bodyR * .3f, -bodyR * .2f, -bodyR * .3f)};
      rigid(gloss, mg::tube(path, {bodyR * .09f, bodyR * .06f, .004f}, 6), mat4(), srgbToLin({.8f, .25f, .45f}), 2);
    }
  }
  if (irr || toxic) for (int bi : {0, 1, 5}) if (bi < (int)k.bones.size()) { const Bone& b = k.bones[bi]; for (int s = -1; s <= 1; s += 2) for (int i = 0; i < 5; i++) {
    float u = (i + .5f) / 5; vec3 p = lerp(b.a, b.b, u) + vec3(s * lerpf(b.ra, b.rb, u) * .95f, lerpf(b.ra, b.rb, u) * .18f, 0);
    rigid(glow, mg::ellipsoid(vec3(bodyR * .065f), 8, 6), translate(p), vec3(1), bi);
  } }

  if (diet == 2) {
    // крылья: перепонка между передней кромкой из двух костей; кости 8..11
    float span = .85f * size * clampf(1.5f / std::sqrt(std::max(d.pressure, .2f)), .8f, 1.6f);
    for (int s = -1; s <= 1; s += 2) {
      vec3 root{s * bodyR * .6f, .02f, L * .18f}, mid = root + vec3(s * span * .45f, 0, L * .12f), tip = mid + vec3(s * span * .55f, 0, -L * .45f);
      int bi = (int)k.bones.size(); bone(root, mid, .02f * size, .014f * size); bone(mid, tip, .014f * size, .003f);
      MeshData w; const int NU = 24, NV = 8;
      for (int i = 0; i <= NU; i++) {
        float u = (float)i / NU; vec3 lead = u < .45f ? lerp(root, mid, u / .45f) : lerp(mid, tip, (u - .45f) / .55f);
        float chord = L * (.95f - .85f * u * u) * (1 - .16f * std::fabs(std::sin(u * PI * 4.5f)));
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
  k.skin = upload(skin);
  if (!gloss.i.empty()) { mg::finish(gloss); k.gloss = upload(gloss); }
  if (!glow.i.empty()) { mg::finish(glow); k.glow = upload(glow); }
  k.skinMat = rnd::Material(); k.skinMat.flags = 8; k.skinMat.rough = wet ? .34f : cold ? .85f : dry ? .68f : .55f; k.skinMat.doubleSided = diet == 2;
  // детали кожи в шейдере: 0 чешуя, 1 мех, 2 влажная, 3 морщинистая шкура
  k.skinMat.kind = 4;
  int hide = cold ? 1 : wet ? 2 : dry ? 0 : (int)(hashU(seed ^ 0x51u) % 2) * 3;
  k.skinMat.refract = (hide * 250 + clampi((int)(size * 100), 1, 249)) * .001f + .0002f;
  k.glossMat = rnd::Material(); k.glossMat.flags = 8; k.glossMat.rough = .16f;
  vec3 gc = srgbToLin(hsv(r.f(), .7f, 1));
  k.glowMat = rnd::Material(); k.glowMat.flags = 8; k.glowMat.albedo = vec4(gc, 1); k.glowMat.emission = gc * 3.f; k.glowMat.rough = .3f;

  // ходовые качества и описание приспособлений
  k.speed = (diet == 1 ? 1.5f : 1.0f) * std::sqrt(std::max(legLen, .2f)) * 1.1f;
  k.run = (diet == 1 ? 6.4f : 5.6f) * std::sqrt(std::max(legLen, .2f)) / std::pow(g, .25f);
  k.stride = std::max(.35f, legLen * (k.legs == 6 ? .7f : .95f));
  k.hp = 25 * size * size * stocky; k.bite = 7 * size * (1 + d.danger);
  k.voice = clampf(1.3f / size * (d.pressure > 1.3f ? .8f : d.pressure < .5f ? 1.35f : 1), .35f, 3.f);
  k.role = diet == 0 ? "травоядное" : diet == 1 ? "хищник" : "летающее";
  std::string t;
  auto add = [&](const std::string& s) { t += "• " + s + "\n"; };
  if (diet == 2) add(d.pressure > 1.2f ? "плотный воздух легко держит крылья" : g < .75f ? "слабая гравитация позволяет парить" : "широкие перепончатые крылья");
  else {
    if (g > 1.12f) add(k.legs == 6 ? "шесть коротких толстых ног — высокая гравитация" : "массивные короткие ноги — высокая гравитация");
    else if (g < .8f) add("длинные тонкие ноги и крупный рост — слабая гравитация");
    else add(std::to_string(k.legs) + (k.legs == 4 ? " ноги" : k.legs == 2 ? " ноги, хвост как противовес" : " ног"));
  }
  if (cold) add("густой белёсый мех и плотное тело — сберегают тепло");
  if (cold && diet != 2) add("маленькие уши и короткий хвост — меньше мёрзнут");
  if (dry && diet == 0) add("горб с запасом воды и жира");
  if (d.pressure < .6f && diet != 2) add("широкая грудь — воздух разрежён");
  if (dim) add("крупные глаза — солнце далеко");
  if (hot) add("гребень на спине отдаёт лишнее тепло");
  if (wet) add("гладкая влажная кожа — воздух насыщен влагой");
  if (dry && !cold) add("сухая чешуя бережёт воду");
  if (toxic) add("жаберные фильтры на шее — воздух ядовит");
  if (irr) add("светящиеся органы и глаза — сильная радиация");
  if (d.biome == B_VOLCANIC) add("тёмная жаростойкая шкура");
  k.traits = t;
  return k;
}

// ---------------- жизнь ----------------
void Fauna::clear() {
  if (kinds.empty()) return;
  gpu::waitIdle();
  for (auto& k : kinds) for (auto* m : {&k.skin, &k.gloss, &k.glow}) if (*m) meshes::release(m->release());
  kinds.clear(); beasts.clear(); calls.clear();
}

void Fauna::place(const Planet& p, Beast& b, vec3 around, float r0, float r1) {
  for (int it = 0; it < 40; it++) {
    float a = rng.range(0, TAU), d = rng.range(r0, r1); float x = clampf(around.x + std::cos(a) * d, -980, 980), z = clampf(around.z + std::sin(a) * d, -980, 980);
    float y = p.height(x, z);
    if ((p.water && y < p.waterLevel + .2f) || p.normal(x, z).y < .8f) continue;
    b.pos = {x, y, z}; b.goal = b.home = b.pos; b.yaw = rng.range(0, TAU); b.fresh = true; return;
  }
  b.pos = {around.x + r1, p.height(around.x + r1, around.z), around.z}; b.goal = b.home = b.pos; b.fresh = true;
}

void Fauna::spawn(const Planet& p) {
  clear();
  const PlanetDesc& d = p.desc; rng = Rng(d.seed ^ 0xFA0A);
  if (d.life <= .05f) return;
  int nH = d.herbivores > .05f ? clampi((int)(d.herbivores * 1.4f) + 3, 3, 16) : 0;
  int nP = d.predators > .02f ? clampi((int)(d.predators * 1.5f) + 1, 1, 4) : 0;
  int kindsH = nH > 0 ? (d.life > .5f ? 2 : 1) : 0;
  int nF = d.pressure > .5f && d.life > .25f ? clampi((int)(d.life * d.pressure * 8), 2, 10) : 0;
  auto addKind = [&](int diet, uint32_t seed) { kinds.push_back(makeKind(d, diet, seed)); return (int)kinds.size() - 1; };
  auto addBeasts = [&](int k, int n, float r0, float r1) {
    vec3 herd = p.landing; Beast h; place(p, h, p.landing, r0, r1); herd = h.pos;
    for (int i = 0; i < n; i++) {
      Beast b; b.kind = k; b.hp = kinds[k].hp; b.t = rng.range(0, 100); b.phase = rng.f(); b.call = rng.range(2, 14);
      if (kinds[k].diet == 2) { b.home = b.pos = p.landing + vec3(rng.range(-90, 90), rng.range(14, 45), rng.range(-90, 90)); b.speed = rng.range(6, 10); b.phase = rng.range(0, TAU); b.timer = rng.range(18, 60); }
      else place(p, b, herd, 1, 14);
      b.bones.assign(kinds[k].bones.size() * 2, mat4());
      beasts.push_back(std::move(b));
    }
  };
  for (int i = 0; i < kindsH; i++) { int k = addKind(0, d.seed * 13u + i); addBeasts(k, (nH + kindsH - 1) / kindsH, 25 + i * 35.f, 60 + i * 50.f); }
  if (nP > 0) addBeasts(addKind(1, d.seed * 17u + 5), nP, 110, 220);
  if (nF > 0) addBeasts(addKind(2, d.seed * 19u + 9), nF, 40, 90);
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
  if (k.diet == 2) {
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
    float dz = (s.z - .91f) * L + std::sin(b.t * 1.6f) * .006f * k.size;   // подъём тела и дыхание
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
    down += s.pitch * .6f;   // голова держится ровнее тела
    A[2] = n0; B[2] = n0 + turnAbout(nd, vec3(0), headYaw, down);
    for (int i = 3; i <= 4; i++) {
      vec3 rel = k.bones[i].a - k.bones[2].b; A[i] = B[2] + turnAbout(rel, vec3(0), headYaw * 1.4f, down * .9f);
      B[i] = A[i] + turnAbout(k.bones[i].b - k.bones[i].a, vec3(0), headYaw * 1.4f, down * .9f + (i == 4 ? b.bite * .9f : 0));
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
      vec3 w = (b.M * vec4(foot.x, 0, foot.z, 1)).xyz();
      float gy = p.height(w.x, w.z);
      vec3 local = (inv * vec4(w.x, gy, w.z, 1)).xyz();
      foot.y += clampf(local.y, -k.hipY * .4f, k.hipY * .4f);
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
  if (b.fresh) { std::copy(b.bones.begin(), b.bones.begin() + n, b.bones.begin() + n); b.prevM = b.M; b.fresh = false; }
}

static float angDiff(float a, float b) { float d = std::fmod(a - b + PI, TAU); if (d < 0) d += TAU; return d - PI; }

float Fauna::update(const Planet& p, float dt, vec3 player, bool outside) {
  calls.clear(); float damage = 0;
  for (size_t idx = 0; idx < beasts.size(); idx++) {
    Beast& b = beasts[idx]; BeastKind& k = kinds[b.kind];
    b.t += dt; b.prevM = b.M; b.bite = std::max(0.f, b.bite - dt * 2.5f);
    vec3 toP = player - b.pos; float dP = length(toP);
    if (dP > 320) { place(p, b, player, 130, 230); if (k.diet == 2) { b.home = player + vec3(0, 30, 0); b.pos = b.home + vec3(150, 0, 0); } continue; }
    b.call -= dt;
    if (b.call < 0) { b.call = rng.range(7, 26); if (dP < 90) calls.push_back({b.pos, k.voice * rng.range(.9f, 1.1f), k.diet}); }
    if (k.diet == 2) {
      // кружит вокруг своего центра, иногда переселяясь
      b.timer -= dt; b.phase += dt * (6.5f / std::max(.4f, k.size * 1.6f));
      float rad = 30 + 14 * std::sin(b.t * .13f + (float)idx);
      float ang = b.t * b.speed / rad + (float)idx * 1.3f;
      vec3 target = b.home + vec3(std::cos(ang) * rad, std::sin(b.t * .31f + (float)idx) * 5, std::sin(ang) * rad);
      target.y = std::max(target.y, std::max(p.height(target.x, target.z), p.water ? p.waterLevel : -1000.f) + 9);
      vec3 v = target - b.pos; float l = length(v);
      vec3 step = l > .01f ? v * (std::min(b.speed * dt, l) / l) : vec3(0); b.pos += step;
      if (length(step) > 1e-4f) { float want = std::atan2(step.x, step.z); float da = angDiff(want, b.yaw); b.yaw += clampf(da, -2 * dt, 2 * dt); b.pitch = lerpf(b.pitch, clampf(step.y / std::max(length(step), 1e-4f), -.5f, .5f), dt * 3); }
      if (b.timer < 0) { b.timer = rng.range(20, 60); b.home = player + vec3(rng.range(-80, 80), rng.range(16, 45), rng.range(-80, 80)); }
      b.M = translate(b.pos) * rotY(b.yaw) * rotX(-b.pitch);
      pose(p, b);
      continue;
    }
    float want = 0; vec3 dest = b.goal;
    if (b.state == 4) { b.timer -= dt; if (b.timer < 0) { place(p, b, player, 140, 220); b.state = 0; b.hp = k.hp; b.timer = 3; } b.speed = 0; continue; }
    b.timer -= dt;
    bool nearShip = (b.pos.x - p.landing.x) * (b.pos.x - p.landing.x) + (b.pos.z - p.landing.z) * (b.pos.z - p.landing.z) < 22 * 22;
    if (k.diet == 1) {
      float best = 34; vec3 prey; int preyIdx = -1; bool found = false;
      if (outside && dP < best) { best = dP * .8f; prey = player; found = true; }
      for (size_t j = 0; j < beasts.size(); j++) { Beast& o = beasts[j]; if (kinds[o.kind].diet != 0 || o.state == 4) continue; float d = length(o.pos - b.pos); if (d < best) { best = d; prey = o.pos; preyIdx = (int)j; found = true; } }
      if (found && !nearShip && b.timer < 6) {
        b.state = 3; dest = prey; want = k.run * .92f;
        float d = length(vec3(prey.x - b.pos.x, 0, prey.z - b.pos.z));
        float reach = k.bodyLen * .5f + .9f * k.size;
        if (d < reach) {
          want = 0;
          if (b.bite <= 0 && b.timer < 0) {
            b.bite = 1; b.timer = 1.6f; calls.push_back({b.pos, k.voice * .8f, 1});
            if (preyIdx < 0) damage += k.bite;
            else { Beast& o = beasts[preyIdx]; o.hp -= k.bite * 2; o.state = 2; o.timer = 4; if (o.hp <= 0) { o.state = 4; o.timer = 40; b.timer = 20; b.state = 0; } }
          }
        }
      } else if (b.state == 3) { b.state = 0; b.timer = 2; }
    } else {
      // травоядное: пугается хищника и бегущего рядом человека
      vec3 threat; bool scared = false;
      if (outside && dP < 7) { threat = player; scared = true; }
      for (const Beast& o : beasts) if (kinds[o.kind].diet == 1 && o.state != 4 && length(o.pos - b.pos) < 16) { threat = o.pos; scared = true; }
      if (scared && b.state != 2) { b.state = 2; b.timer = rng.range(3, 6); calls.push_back({b.pos, k.voice * 1.3f, 0}); }
      if (scared) { vec3 away = b.pos - threat; away.y = 0; b.goal = b.pos + normalize(away) * 18.f; }
      if (b.state == 2) { dest = b.goal; want = k.run * .85f; if (b.timer < 0 && !scared) { b.state = 0; b.timer = 3; } }
    }
    if (b.state <= 1) {
      if (b.timer < 0) {
        if (b.state == 0) {
          b.state = 1; b.timer = rng.range(5, 14);
          float a = rng.range(0, TAU), d = rng.range(3, 16); b.goal = b.home + vec3(std::cos(a) * d, 0, std::sin(a) * d);
          if (rng.chance(.15f)) b.home += vec3(rng.range(-20, 20), 0, rng.range(-20, 20));
        } else { b.state = 0; b.timer = rng.range(3, 11); }
      }
      if (b.state == 1) { dest = b.goal; want = k.speed; if (length(vec3(dest.x - b.pos.x, 0, dest.z - b.pos.z)) < 1) { b.state = 0; b.timer = rng.range(3, 11); want = 0; } }
    }
    float L = std::max(k.hipY, .1f), g = std::max(p.desc.gravity, 1.f), unitT = std::sqrt(L / g), unitV = std::sqrt(g * L);
    if (b.fresh) { gait::reset(k.body, b.gait); b.gait.phase = rng.f(); b.acc = 0; b.speed = 0; }
    float yaw0 = b.yaw;
    vec3 dir{dest.x - b.pos.x, 0, dest.z - b.pos.z};
    if (length(dir) > .2f && (want > 0 || b.state == 3)) { float da = angDiff(std::atan2(dir.x, dir.z), b.yaw); float rate = (b.state >= 2 ? 3.5f : 1.6f) * dt; b.yaw += clampf(da, -rate, rate); }
    float dyaw = angDiff(b.yaw, yaw0);
    // тело на ногах: нейросеть решает, как переставлять лапы, чтобы идти с нужной скоростью и не раскачиваться;
    // ускорение, торможение и крен на повороте получаются из физики
    gait::Cmd cmd; cmd.v = clampf(want / unitV, 0.f, 2.0f);
    if (dP < 160) {
      cmd.turn = dt > 0 ? clampf(b.speed * dyaw / dt / g, -.25f, .25f) : 0.f;
      gait::State& s = b.gait;
      for (int i = 0; i < k.legs; i++) {
        const auto& lg = k.leg[(size_t)i];
        if (s.stance[i]) s.fx[i] += dyaw * lg.foot.x / L;   // опорная стопа стоит на месте, пока тело поворачивается
        vec4 local(lg.foot.x, 0, lg.foot.z + (s.fx[i] - k.body.hipX(i)) * L, 1);
        vec3 w = (b.M * local).xyz();
        cmd.gz[i] = clampf((p.height(w.x, w.z) - w.y) / L, -.22f, .22f);
      }
      b.acc += std::min(dt, .2f) / unitT;
      for (int n = 0; n < 48 && b.acc >= gait::STEP; n++, b.acc -= gait::STEP) gait::step(k.body, s, cmd, GAIT_NET);
      b.acc = std::min(b.acc, gait::STEP);   // при очень низком FPS не копить долг
      if (!(std::fabs(s.pitch) < .7f && std::fabs(s.roll) < .7f && s.z > .45f && s.z < 1.45f)) { float v = s.v, ph = s.phase; gait::reset(k.body, s); s.v = v; s.phase = ph; }
    } else b.gait.v += clampf(cmd.v - b.gait.v, -dt / unitT * .4f, dt / unitT * .4f);   // далеко — без физики
    b.speed = b.gait.v * unitV;
    vec3 fwd{std::sin(b.yaw), 0, std::cos(b.yaw)};
    vec3 next = b.pos + fwd * (b.speed * dt);
    float ny = p.height(next.x, next.z);
    bool blocked = (p.water && ny < p.waterLevel + .15f) || std::fabs(next.x) > 990 || std::fabs(next.z) > 990 || p.normal(next.x, next.z).y < .68f || (k.diet == 1 && b.state == 3 && (next.x - p.landing.x) * (next.x - p.landing.x) + (next.z - p.landing.z) * (next.z - p.landing.z) < 18 * 18);
    if (blocked) { b.yaw += 2.2f * dt + .15f; b.speed *= .5f; b.gait.v *= .5f; b.goal = b.home; }
    else b.pos = {next.x, ny, next.z};
    // не проходить сквозь человека
    if (outside) { vec3 d{b.pos.x - player.x, 0, b.pos.z - player.z}; float l = length(d), minD = k.bodyLen * .5f + .5f; if (l < minD && l > .01f) b.pos += d * ((minD - l) / l); }
    float grazeT = (k.diet == 0 && b.state == 0 && std::sin(b.t * .45f + (float)idx) > -.2f) ? 1.f : 0.f;
    b.head += clampf(grazeT - b.head, -dt * 1.2f, dt * .7f);
    float half = k.bodyLen * .5f;
    float yf = p.height(b.pos.x + fwd.x * half, b.pos.z + fwd.z * half), yb = p.height(b.pos.x - fwd.x * half, b.pos.z - fwd.z * half);
    b.pitch = lerpf(b.pitch, clampf(std::atan2(yf - yb, k.bodyLen + .01f), -.45f, .45f), std::min(1.f, dt * 6));
    b.M = translate(b.pos) * rotY(b.yaw) * rotX(-b.pitch);
    if (dP < 160 || b.fresh) pose(p, b);
    else std::copy(b.bones.begin(), b.bones.begin() + k.bones.size(), b.bones.begin() + k.bones.size());
  }
  return damage;
}

void Fauna::draw(Frame& f) {
  for (Beast& b : beasts) {
    BeastKind& k = kinds[b.kind];
    mat4 M = b.M, prev = b.prevM;
    if (b.state == 4) M = translate(b.pos + vec3(0, k.bodyLen * .12f, 0)) * rotY(b.yaw) * rotZ(1.5f) * translate(vec3(0, -k.hipY * .55f, 0)), prev = M;
    if (length(b.pos - f.cam.pos) > 260) continue;
    float r = (k.bodyLen + k.hipY) * 1.6f + 1;
    auto part = [&](const std::unique_ptr<GpuMesh>& m, const rnd::Material& mat) {
      if (!m) return;
      rnd::Draw& d = f.add(m.get(), M, mat, true);
      d.prevM = prev; d.bones = b.bones.data(); d.nBones = (int)k.bones.size(); d.nLod = 0; d.clu = nullptr;
      d.box = AABB(); d.box.add(b.pos - vec3(r)); d.box.add(b.pos + vec3(r));
    };
    part(k.skin, k.skinMat); part(k.gloss, k.glossMat); part(k.glow, k.glowMat);
  }
}

bool Fauna::hit(vec3 eye, vec3 dir, float range, float damage) {
  for (Beast& b : beasts) {
    BeastKind& k = kinds[b.kind]; if (b.state == 4 || k.diet == 2) continue;
    vec3 c = b.pos + vec3(0, k.hipY, 0); float t = dot(c - eye, dir);
    if (t < 0 || t > range + k.bodyLen * .5f || length(eye + dir * t - c) > k.bodyLen * .7f + .25f) continue;
    b.hp -= damage; b.state = k.diet == 1 ? 0 : 2; b.timer = k.diet == 1 ? 9 : 5;
    vec3 away = b.pos - eye; away.y = 0; b.goal = b.pos + normalize(away) * 20.f;
    if (k.diet == 1) { b.state = 1; b.timer = 9; }
    if (b.hp <= 0) { b.state = 4; b.timer = 60; }
    return true;
  }
  return false;
}

const BeastKind* Fauna::look(vec3 eye, vec3 dir, float range, float* dist) const {
  const BeastKind* best = nullptr; float bt = range;
  for (const Beast& b : beasts) {
    const BeastKind& k = kinds[b.kind];
    vec3 c = b.pos + vec3(0, k.hipY, 0); float t = dot(c - eye, dir);
    if (t < 0 || t > bt) continue;
    if (length(eye + dir * t - c) < k.bodyLen * .8f + .4f) { bt = t; best = &k; }
  }
  if (best && dist) *dist = bt;
  return best;
}
