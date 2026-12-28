#include "planet.h"
#include "space.h"
#include "core/jobs.h"
#include "scene/vegetation.h"
#include <algorithm>
#include <numeric>

static constexpr float CELL = Planet::CELL;
static constexpr int STRIDE = Planet::CHUNK + 3;   // вершины куска и по одной клетке полей
static int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static uint64_t mix(uint32_t seed, int a, int b) { uint64_t h = seed * 0x9E3779B97F4A7C15ull; h ^= (uint64_t)(uint32_t)a * 0xBF58476D1CE4E5B9ull; h = (h << 27) | (h >> 37); h ^= (uint64_t)(uint32_t)b * 0x94D049BB133111EBull; return h; }

// ---------------- рельеф ----------------
static float craters(float x, float z, uint32_t seed, float cell, float depth) {
  float sum = 0; int cx = (int)std::floor(x / cell), cz = (int)std::floor(z / cell);
  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
    int a = cx + i, b = cz + j; float r0 = hash2(a, b, seed);
    if (r0 > .62f) continue;
    float px = (a + hash2(a, b, seed + 1)) * cell, pz = (b + hash2(a, b, seed + 2)) * cell;
    float rad = cell * (.12f + .38f * hash2(a, b, seed + 3) * hash2(a, b, seed + 4));
    float d = std::sqrt((x - px) * (x - px) + (z - pz) * (z - pz)) / rad;
    if (d > 2) continue;
    float bowl = d < 1 ? d * d - 1 : 0, rim = std::exp(-(d - 1) * (d - 1) * 9.f) * .38f;
    sum += (bowl + rim) * rad * depth;
  }
  return sum;
}

float Planet::rawHeight(float wx0, float wz0) const {
  uint32_t s = desc.seed; float x = wx0 * scaleK, z = wz0 * scaleK;
  float wx = x + fbm2(x / 420, z / 420, 3, s + 1) * 90, wz = z + fbm2(x / 420, z / 420, 3, s + 2) * 90;
  float base = fbm2(wx / 560, wz / 560, 5, s + 3), mask = sstep(-.05f, .45f, fbm2(wx / 980, wz / 980, 2, s + 4));
  float rid = ridge2(wx / 430, wz / 430, 5, s + 5), det = fbm2(x / 38, z / 38, 4, s + 6);
  float hh = 0;
  switch (desc.biome) {
    case B_FOREST: hh = base * 44 + rid * mask * 115 + det * 1.6f; break;
    case B_STEPPE: hh = base * 26 + rid * mask * mask * 55 + det * 1.1f; break;
    case B_DESERT: {
      float mesa = fbm2(wx / 300, wz / 300, 4, s + 9) + fbm2(x / 34, z / 34, 3, s + 12) * .028f - std::pow(1 - std::fabs(fbm2(x / 62, z / 62, 3, s + 13)), 6.f) * .03f;
      float terr = sstep(.165f, .190f, mesa) * 24 + sstep(.215f, .232f, mesa) * 17 + sstep(.335f, .358f, mesa) * 22 + sstep(.392f, .405f, mesa) * 13;
      float wa = desc.windDir * PI / 180, along = x * std::cos(wa) + z * std::sin(wa);
      float ph = along / 17 + fbm2(x / 90, z / 90, 3, s + 10) * 5;
      float dune = std::pow(.5f + .5f * std::sin(ph), 1.8f) * sstep(-.1f, .25f, fbm2(x / 260, z / 260, 2, s + 11));
      hh = base * 18 + terr + dune * 5.5f * (1 - sstep(.1f, .2f, mesa)) + det * (terr > 4 ? 2.4f : .35f);
    } break;
    case B_ICE: hh = base * 30 + std::pow(rid, 1.6f) * mask * 190 + std::fabs(det) * 2.6f; break;
    case B_VOLCANIC: {
      hh = base * 22 + std::pow(rid, 2.f) * 95 + std::fabs(det) * 3.5f;
      float a = hash2(3, 5, s) * TAU, d = std::sqrt((x - std::cos(a) * 620) * (x - std::cos(a) * 620) + (z - std::sin(a) * 620) * (z - std::sin(a) * 620));
      float cone = std::pow(saturate(1 - d / 560), 1.7f) * 260; if (d < 90) cone -= (1 - d / 90) * 60;
      hh += cone;
    } break;
    case B_TOXIC: hh = base * 17 + rid * mask * 48 + det * 1.4f + craters(x, z, s + 20, 160, .12f); break;
    case B_BARREN: hh = base * 26 + rid * mask * 70 + craters(x, z, s + 20, 420, .26f) + craters(x, z, s + 21, 120, .22f) + craters(x, z, s + 22, 34, .2f) + det * .8f; break;
    case B_OCEAN: hh = base * 62 + rid * mask * 75 + det * 1.4f; break;
    default: hh = base * 20; break;
  }
  hh *= reliefK;
  // дальше от начала — свои края: горные цепи, равнины и котловины с озёрами сменяют друг друга без конца
  switch (desc.relief) {   // особый рельеф поверх биома
    case 1: { float c = 1 - std::fabs(fbm2(wx / 390, wz / 390, 3, s + 60)); hh -= sstep(.86f, .97f, c) * 34 + sstep(.93f, .99f, c) * 12; hh += det * .8f; } break;   // каньоны
    case 2: { float m = fbm2(wx / 270, wz / 270, 4, s + 61); hh += sstep(.10f, .14f, m) * 21 + sstep(.24f, .27f, m) * 17 + sstep(.38f, .40f, m) * 14; } break;   // столовые горы
    case 3: { float p_ = vnoise2(x / 46 + fbm2(x / 80, z / 80, 2, s + 62), z / 46, s + 63), m = sstep(-.1f, .3f, fbm2(x / 500, z / 500, 2, s + 64));
              hh += sstep(.70f, .80f, p_) * (18 + 26 * vnoise2(x / 140, z / 140, s + 65)) * m; } break;   // столбы
    case 4: { float b_ = fbm2(wx / 260, wz / 260, 3, s + 66); hh = hh * .6f - sstep(.02f, .34f, b_) * 15 + sstep(-.02f, -.3f, b_) * 9; } break;   // котловины
    case 5: hh += craters(x, z, s + 67, 300, .2f) + craters(x, z, s + 68, 90, .16f); break;
    case 6: { float a = hash2(9, 9, s + 69) * TAU, along_ = x * std::cos(a) + z * std::sin(a); float w_ = std::sin(along_ / 62 + fbm2(x / 300, z / 300, 3, s + 70) * 4);
              hh += std::pow(.5f + .5f * w_, 2.4f) * 24 * sstep(-.3f, .3f, fbm2(x / 700, z / 700, 2, s + 71)); } break;   // гряды
    default: break;
  }
  float r = std::sqrt(x * x + z * z);
  if (r > 700) {
    float far_ = sstep(700, 2400, r);
    float range = sstep(-.1f, .4f, fbm2(x / 2600, z / 2600, 3, s + 30));
    hh += far_ * range * ridge2(x / 1500, z / 1500, 5, s + 31) * (desc.biome == B_BARREN || desc.biome == B_STEPPE ? 190.f : 320.f);
    hh += far_ * fbm2(x / 1900, z / 1900, 3, s + 32) * (desc.biome == B_OCEAN ? 60.f : 34.f);
  }
  if (desc.biome == B_VOLCANIC && r > 1500) {   // другие вулканы
    int cx = (int)std::floor(x / 2200), cz = (int)std::floor(z / 2200);
    if (hash2(cx, cz, s + 33) < .4f) {
      float px = (cx + .3f + .4f * hash2(cx, cz, s + 34)) * 2200, pz = (cz + .3f + .4f * hash2(cx, cz, s + 35)) * 2200;
      float d = std::sqrt((x - px) * (x - px) + (z - pz) * (z - pz));
      float cone = std::pow(saturate(1 - d / 600), 1.7f) * 250; if (d < 90) cone -= (1 - d / 90) * 55;
      hh += cone;
    }
  }
  return hh;
}

float Planet::shapeHeight(float x, float z) const {
  float y = rawHeight(x, z);
  if (!shaped) return y;
  float d = std::sqrt((x - landing.x) * (x - landing.x) + (z - landing.z) * (z - landing.z));
  if (water && d < 90 && y < waterLevel + 2 && landing.y <= waterLevel + 3.1f) y = lerpf(landing.y - .3f, y, sstep(32, 90, d));
  if (d < 34) y = lerpf(landing.y, y, sstep(13, 34, d));
  return y;
}

// те же два треугольника, что в сетке куска
static float tri(float p00, float p10, float p01, float p11, float u, float v) { return u > v ? p00 + (p10 - p00) * u + (p11 - p10) * v : p00 + (p11 - p01) * u + (p01 - p00) * v; }
float Planet::height(float x, float z) const {
  float gx = x / CELL, gz = z / CELL; int ix = (int)std::floor(gx), iz = (int)std::floor(gz); float u = gx - ix, v = gz - iz;
  int cx = floorDiv(ix, CHUNK), cz = floorDiv(iz, CHUNK);
  if (const Chunk* c = chunkAt(cx, cz)) {
    const float* p = &c->h[(size_t)(iz - cz * CHUNK + 1) * STRIDE + (ix - cx * CHUNK + 1)];
    return tri(p[0], p[1], p[STRIDE], p[STRIDE + 1], u, v);
  }
  return tri(shapeHeight(ix * CELL, iz * CELL), shapeHeight((ix + 1) * CELL, iz * CELL), shapeHeight(ix * CELL, (iz + 1) * CELL), shapeHeight((ix + 1) * CELL, (iz + 1) * CELL), u, v);
}
float Planet::localHeight(const Chunk& c, float x, float z) const {
  float gx = clampf(x / CELL - c.cx * CHUNK, -1, CHUNK + .999f), gz = clampf(z / CELL - c.cz * CHUNK, -1, CHUNK + .999f); int ix = (int)std::floor(gx), iz = (int)std::floor(gz);
  const float* p = &c.h[(size_t)(iz + 1) * STRIDE + (ix + 1)];
  return tri(p[0], p[1], p[STRIDE], p[STRIDE + 1], gx - ix, gz - iz);
}
vec3 Planet::localNormal(const Chunk& c, float x, float z) const {
  return normalize(vec3(localHeight(c, x - CELL, z) - localHeight(c, x + CELL, z), 2 * CELL, localHeight(c, x, z - CELL) - localHeight(c, x, z + CELL)));
}
vec3 Planet::normal(float x, float z) const {
  return normalize(vec3(height(x - CELL, z) - height(x + CELL, z), 2 * CELL, height(x, z - CELL) - height(x, z + CELL)));
}
static float nodes(const float* g, float x, float z, int cx, int cz) {
  const int M = Planet::CG; float gx = clampf((x / Planet::SPAN - cx) * (M - 1), 0, M - 1.001f), gz = clampf((z / Planet::SPAN - cz) * (M - 1), 0, M - 1.001f);
  int ix = (int)gx, iz = (int)gz; float u = gx - ix, v = gz - iz;
  return lerpf(lerpf(g[iz * M + ix], g[iz * M + ix + 1], u), lerpf(g[(iz + 1) * M + ix], g[(iz + 1) * M + ix + 1], u), v);
}
float Planet::moisture(float x, float z) const {
  int cx = (int)std::floor(x / SPAN), cz = (int)std::floor(z / SPAN);
  if (const Chunk* c = chunkAt(cx, cz)) return nodes(c->moist, x, z, cx, cz);
  float m, f; climate(x, z, m, f); return m;
}
float Planet::fertility(float x, float z) const {
  int cx = (int)std::floor(x / SPAN), cz = (int)std::floor(z / SPAN);
  if (const Chunk* c = chunkAt(cx, cz)) return nodes(c->fert, x, z, cx, cz);
  float m, f; climate(x, z, m, f); return f;
}
void Planet::setSeason(float time) {
  Rng r(desc.seed ^ 0x5EA50u);
  yearLen = r.range(1200, 2400);                        // секунд игры на год
  float tilt = r.f(); swing = desc.pressure < .05f ? 28.f * tilt : 24.f * tilt * (1 - .5f * saturate(desc.water));   // океан сглаживает
  if (sys.distLy < .01f) swing = std::min(swing, 11.f);   // у дома мягко
  yearPhase = .06f + time / yearLen; yearPhase -= std::floor(yearPhase);
  seasonTemp = swing * std::sin(yearPhase * TAU);
}
int Planet::season() const { return yearPhase >= .125f && yearPhase < .375f ? 1 : yearPhase < .625f && yearPhase >= .375f ? 2 : yearPhase >= .625f && yearPhase < .875f ? 3 : 0; }
const char* Planet::seasonName() const { static const char* n[] = {"весна", "лето", "осень", "зима"}; return swing > 4 ? n[season()] : ""; }
float Planet::growth() const {
  // местная жизнь приспособлена к своему климату: важно, насколько сейчас холоднее или теплее обычного
  return clampf(.75f + seasonTemp / 28.f + (desc.humidity - .5f) * .25f + wx.rain * .3f, .2f, 1.f);
}
vec3 Planet::seasonTint() const {
  float k = sstep(3.f, 14.f, swing); if (k <= 0 || desc.tempC > 30) return vec3(1);
  int s = season(); vec3 t = s == 2 ? vec3(1.6f, 1.02f, .45f) : s == 3 ? vec3(1.12f, .9f, .78f) : s == 0 ? vec3(.95f, 1.1f, .9f) : vec3(1);
  return lerp(vec3(1), t, k);
}
float Planet::temperature(float x, float z) const { return desc.tempC + seasonTemp - std::max(0.f, height(x, z) - std::max(waterLevel, 0.f)) * .06f; }

// влага: ветер несёт воздух над водой, тот набирает пар; поднимаясь на склон, отдаёт его дождём — за горой дождевая тень.
// Считается по пути воздуха к точке, поэтому одинаково работает в любом месте бесконечной планеты
float Planet::rawMoisture(float x, float z) const {
  float wa = desc.windDir * PI / 180; float wx = std::cos(wa), wz = std::sin(wa);
  const float step = 45; bool wetWorld = water && !lava;
  float a = desc.humidity, prev = shapeHeight(x - wx * step * 8, z - wz * step * 8);
  for (int k = 7; k >= 0; k--) {
    float y = shapeHeight(x - wx * step * k, z - wz * step * k);
    if (wetWorld && y < waterLevel) a = std::min(1.f, a + .12f);
    else a = saturate(a - a * std::min(.5f, .02f + std::max(0.f, y - prev) * .012f) + desc.humidity * .018f);
    prev = y;
  }
  float here_ = prev, back = shapeHeight(x - wx * 11, z - wz * 11);
  float rain = a * std::min(.5f, .006f + std::max(0.f, here_ - back) * .022f);
  float shore = 1e9f;
  if (wetWorld) {
    if (here_ < waterLevel) { rain = a * .02f; shore = 0; }
    else for (float rr : {30.f, 90.f}) { for (int k = 0; k < 8 && shore > rr; k++) { float b = k * TAU / 8; if (shapeHeight(x + std::cos(b) * rr, z + std::sin(b) * rr) < waterLevel) shore = rr; } if (shore <= rr) break; }
  }
  float avg = 0; for (int k = 0; k < 8; k++) { float b = k * TAU / 8 + .4f; avg += shapeHeight(x + std::cos(b) * 26, z + std::sin(b) * 26) / 8; }
  float hollow = clampf((avg - here_) * .06f, -.25f, .3f);
  return rain * 20 + std::exp(-shore / 90.f) * .3f + hollow * desc.humidity + fbm2(x / 112, z / 112, 3, desc.seed + 40) * .22f
       + fbm2(x / 1300, z / 1300, 2, desc.seed + 41) * .3f * sstep(500.f, 1800.f, std::sqrt(x * x + z * z));   // дальше — сырые и сухие края
}
void Planet::climate(float x, float z, float& m, float& f) const {
  m = saturate(rawMoisture(x, z) * .7f + moistShift) * sstep(0.f, .04f, desc.humidity);
  float t = desc.tempC - std::max(0.f, shapeHeight(x, z) - std::max(waterLevel, 0.f)) * .06f;
  float tf = saturate(1 - std::fabs(t - 19) / 40);
  f = saturate(desc.life * (.25f + m * 1.1f) * (.35f + tf) * (.6f + desc.soil.organic * .7f));
}

std::unique_ptr<Planet::Chunk> Planet::makeData(int cx, int cz) const {
  auto c = std::make_unique<Chunk>(); c->cx = cx; c->cz = cz;
  c->h.resize((size_t)STRIDE * STRIDE);
  for (int j = 0; j < STRIDE; j++) for (int i = 0; i < STRIDE; i++) c->h[(size_t)j * STRIDE + i] = shapeHeight((cx * CHUNK + i - 1) * CELL, (cz * CHUNK + j - 1) * CELL);
  for (int j = 0; j < CG; j++) for (int i = 0; i < CG; i++) climate((cx + (float)i / (CG - 1)) * SPAN, (cz + (float)j / (CG - 1)) * SPAN, c->moist[j * CG + i], c->fert[j * CG + i]);
  return c;
}

// ---------------- генерация ----------------
void Planet::generate(const SystemDesc& s, int planet) {
  freeMeshes();
  sys = s; index = planet; desc = s.planets[planet];
  shaped = false; moistShift = 0; reliefK = scaleK = 1;
  if (sys.distLy >= .01f) {   // кроме стартовой системы: где-то пологие равнины, где-то острые хребты (сильная тяжесть сглаживает горы)
    Rng v(desc.seed ^ 0x7E44A1u);
    reliefK = v.range(.55f, 1.6f) * clampf(std::sqrt(9.81f / std::max(desc.gravity, 2.f)), .75f, 1.35f);
    scaleK = v.range(.72f, 1.4f);
  }
  lava = desc.biome == B_VOLCANIC;
  float cover = lava ? .2f : desc.water < .03f ? 0 : clampf(desc.water, .03f, .72f);
  if (desc.biome == B_BARREN || desc.biome == B_DESERT) cover = 0;
  water = cover > 0;
  if (water) {   // уровень моря — по доле воды в стартовой округе, один на всю планету
    const int n = 147; std::vector<float> q((size_t)n * n);
    jobs::each((size_t)n, 2, [&](size_t j) { for (int i = 0; i < n; i++) q[j * n + i] = rawHeight(i * 14.f - 1024, (float)j * 14.f - 1024); });
    size_t k = (size_t)(cover * (q.size() - 1)); std::nth_element(q.begin(), q.begin() + k, q.end()); waterLevel = q[k];
  } else waterLevel = -1000;
  {   // общий сдвиг влажности: чтобы в среднем по округе выходила влажность этой планеты
    const int n = 20; std::vector<float> q((size_t)n * n);
    jobs::each(q.size(), 4, [&](size_t k) { q[k] = rawMoisture((k % n) * 100.f - 950, (float)(k / n) * 100.f - 950); });
    float mean = 0; for (float v : q) mean += v / q.size();
    moistShift = std::min(1.f, desc.humidity * 1.25f) - mean * .7f;
  }
  // место посадки: ровно, сухо, ближе к центру, а на живых мирах — с видом на воду
  Rng r(desc.seed ^ 0xBEEF); float best = 1e30f; landing = {0, rawHeight(0, 0), 0};
  for (int it = 0; it < 1600; it++) {
    float a = r.range(0, TAU), d = std::sqrt(r.f()) * (it < 900 ? 420 : 850); float x = std::cos(a) * d, z = std::sin(a) * d;
    float y = rawHeight(x, z), dev = 0; bool dry = !water || y > waterLevel + 3;
    for (int k = 0; k < 8; k++) { float b = k * TAU / 8; float yy = rawHeight(x + std::cos(b) * 13, z + std::sin(b) * 13); dev += std::fabs(yy - y); }
    float score = dev + d * .012f + (dry ? 0 : 1000);
    if (score >= best) continue;
    if (water) { float near = 1e9f; for (int k = 0; k < 16; k++) { float b = k * TAU / 16; for (float rr = 25; rr <= 130; rr += 35) if (rawHeight(x + std::cos(b) * rr, z + std::sin(b) * rr) < waterLevel) near = std::min(near, rr); } score += near > 1000 ? 14.f : near * .03f; }
    if (desc.life > .2f && score < best) {   // на живых мирах — туда, где есть чему расти
      float m = 0, mm, ff; for (int k = 0; k < 4; k++) { float b = k * TAU / 4; climate(x + std::cos(b) * 30, z + std::sin(b) * 30, mm, ff); m += mm / 4; }
      score += std::fabs(m - .6f) * 30;
    }
    if (score < best) { best = score; landing = {x, y, z}; }
  }
  if (water && landing.y < waterLevel + 3) landing.y = waterLevel + 3;   // сплошное море — садимся на островок
  shaped = true;
  ship = landing;
  // данные округи нужны сразу — по ним живут звери и ходит человек
  int cx = (int)std::floor(landing.x / SPAN), cz = (int)std::floor(landing.z / SPAN), w = VIEW * 2 + 1;
  std::vector<std::unique_ptr<Chunk>> made((size_t)w * w);
  jobs::each(made.size(), 1, [&](size_t k) { made[k] = makeData(cx + (int)(k % w) - VIEW, cz + (int)(k / w) - VIEW); });
  for (auto& c : made) { uint64_t id = key(c->cx, c->cz); chunks[id] = std::move(c); }
  drawX = cx; drawZ = cz; shown = false;
  palette();
}

void Planet::palette() {
  Rng r(desc.seed ^ 0x9A11E7);
  bool home = sys.distLy < .01f;
  layers[0] = "grass"; layers[1] = "rock"; layers[2] = "mud"; layers[3] = "forest";
  tiles[0] = 4; tiles[1] = 9; tiles[2] = 4; tiles[3] = 5; roughs[0] = .92f; roughs[1] = .82f; roughs[2] = .7f; roughs[3] = .92f;
  tintA = tintB = tintC = tintD = {1, 1, 1};
  float hue = home ? .27f : (r.chance(.55f) ? r.range(.2f, .36f) : r.range(0, 1));
  leaf = srgbToLin(hsv(hue, r.range(.55f, .72f), .42f)); leaf2 = srgbToLin(hsv(hue - .06f, r.range(.55f, .72f), .56f));
  grassA = srgbToLin(hsv(hue + .02f, .66f, .30f)); grassB = srgbToLin(hsv(hue - .05f, .62f, .60f));
  vec3 alien = home ? vec3(1) : lerp(vec3(1), hsv(hue, .45f, 1.f), .7f);
  if (desc.theme == 4) {   // чужие краски: алая, синяя, белая или золотая растительность
    static const float hues[] = {.0f, .58f, .83f, .13f, .5f}; hue = hues[r.irange(0, 4)]; bool pale = r.chance(.25f);
    leaf = srgbToLin(hsv(hue, pale ? .12f : .8f, pale ? .8f : .5f)); leaf2 = srgbToLin(hsv(hue + .05f, pale ? .2f : .75f, pale ? .9f : .68f));
    grassA = leaf * .55f; grassB = leaf2; alien = lerp(vec3(1), hsv(hue, pale ? .15f : .65f, 1.f), .9f);
  }
  switch (desc.biome) {
    case B_FOREST: tintA = alien * vec3(.50f, .66f, .34f); tintD = alien * vec3(.62f, .68f, .46f); tintB = {.8f, .8f, .8f}; tintC = {.75f, .72f, .66f}; break;
    case B_STEPPE:
      layers[0] = "grass_dry"; layers[2] = "cracked"; layers[3] = "gravel";
      grassA = srgbToLin({.38f, .31f, .12f}); grassB = srgbToLin({.80f, .68f, .34f}); leaf = srgbToLin(hsv(.2f, .5f, .4f)); leaf2 = srgbToLin(hsv(.13f, .6f, .55f)); break;
    case B_DESERT: {
      bool red = r.chance(.45f) && !home;
      layers[0] = red ? "sand_red" : "sand"; layers[1] = "rock"; layers[2] = red ? "red_cracked" : "cracked"; layers[3] = "gravel";
      tiles[0] = 5; tintB = red ? vec3(1.f, .66f, .5f) : vec3(1.f, .82f, .62f); tintD = tintB;
      tintA = red ? vec3(.90f, .66f, .52f) : vec3(.84f, .68f, .49f); tintC = tintA * vec3(.95f, .93f, .9f);
    } break;
    case B_ICE:
      layers[0] = "snow"; layers[1] = "rock_gray"; layers[2] = "ice"; layers[3] = "gravel"; roughs[0] = .55f; roughs[2] = .18f;
      tintB = {.8f, .85f, .95f}; tintD = {.75f, .8f, .9f}; break;
    case B_VOLCANIC:
      layers[0] = "rock_dark"; layers[1] = "rock_gray"; layers[2] = "gravel"; layers[3] = "cracked";
      tintA = {.30f, .26f, .25f}; tintB = {.24f, .19f, .18f}; tintC = {.2f, .17f, .16f}; tintD = {.36f, .17f, .10f}; break;
    case B_TOXIC:
      layers[0] = "mud"; layers[1] = "moss_rock"; layers[2] = "forest"; layers[3] = "cracked";
      roughs[0] = .42f; tintA = {.86f, .92f, .55f}; tintB = {.8f, .9f, .65f}; tintC = {.72f, .6f, .85f}; tintD = {.8f, .82f, .4f};
      leaf = srgbToLin(hsv(.78f, .55f, .42f)); leaf2 = srgbToLin(hsv(.15f, .75f, .6f)); grassA = srgbToLin({.22f, .18f, .30f}); grassB = srgbToLin({.66f, .70f, .16f}); break;
    case B_BARREN:
      layers[0] = "regolith"; layers[1] = "rock_gray"; layers[2] = "gravel"; layers[3] = "regolith";
      tintA = lerp(vec3(.62f, .66f, .72f), desc.colA, .25f); tintB = {.6f, .62f, .66f}; tintC = {.55f, .57f, .6f}; tintD = {.46f, .48f, .52f}; break;
    case B_OCEAN:
      layers[0] = "grass"; layers[2] = "sand_wet"; layers[3] = "sand"; tintA = alien * vec3(.55f, .7f, .38f); tintD = {.85f, .82f, .72f}; break;
    default: break;
  }
  if (!home) {   // свои минералы: камень, песок и пыль каждой планеты окрашены по-своему
    vec3 rock = lerp(vec3(1), hsv(r.f(), r.range(.3f, .75f), 1.f), r.range(.35f, .85f)) * r.range(.75f, 1.12f);
    vec3 soil = lerp(vec3(1), hsv(r.f(), r.range(.2f, .6f), 1.f), r.range(.2f, .7f));
    tintB = tintB * rock; tintC = tintC * soil;
    if (desc.biome == B_DESERT || desc.biome == B_BARREN || desc.biome == B_VOLCANIC) { tintA = tintA * soil; tintD = tintD * rock; }
    if (desc.biome == B_ICE) { vec3 snow = lerp(vec3(1), hsv(r.f(), .28f, 1.f), r.range(.2f, .8f)); tintA = tintA * snow; }
  }
}

vec4 Planet::weights(float x, float z, float y, float ny, float m) const {
  float n = fbm2(x / 55, z / 55, 4, desc.seed + 50), n2 = fbm2(x / 17, z / 17, 3, desc.seed + 51);
  float rock = sstep(.90f, .80f, ny), shore = 0, spec = 0;
  if (water) shore = sstep(3.2f, .6f, y - waterLevel + n2 * 1.5f);
  switch (desc.biome) {
    case B_FOREST: spec = sstep(.0f, .35f, n + (m - .45f) * 1.4f); break;
    case B_OCEAN: spec = sstep(6.f, 2.f, y - waterLevel + n2 * 3); shore = sstep(1.3f, .2f, y - waterLevel + n2); break;
    case B_STEPPE: shore = std::max(shore, sstep(.2f, .45f, n - m + .2f)); spec = sstep(.3f, .5f, n2 + n * .5f); break;
    case B_DESERT: shore = sstep(.2f, .4f, n) * sstep(.93f, .99f, ny); spec = sstep(.28f, .45f, n2); rock = std::max(rock, sstep(12, 30, y - landing.y) * .8f); break;
    case B_ICE: shore = std::max(shore, sstep(.3f, .5f, n)); spec = sstep(.4f, .55f, n2) * .7f; rock = sstep(.82f, .66f, ny); break;
    case B_VOLCANIC: shore = sstep(.1f, .4f, n); spec = sstep(.15f, .45f, n2 - n * .4f); break;
    case B_TOXIC: spec = sstep(.3f, .55f, n2); shore = std::max(shore, sstep(.05f, .35f, n + (m - .5f))); break;
    case B_BARREN: shore = sstep(.25f, .5f, n2); spec = sstep(.15f, .4f, n); break;
    default: break;
  }
  float w1 = rock, w2 = shore * (1 - w1), w3 = spec * (1 - w1 - w2), w0 = std::max(0.f, 1 - w1 - w2 - w3);
  return {w0, w1, w2, w3};
}

// ---------------- сетки ----------------
static void setWeights(Vertex& v, vec4 w) { for (int k = 0; k < 4; k++) v.col[k] = (uint8_t)(saturate(w[k]) * 255 + .5f); }

void Planet::buildChunkMesh(const Chunk& c, int lod, MeshData& m) const {
  int s = 1 << lod, k = CHUNK / s + 1;
  m.v.resize((size_t)k * k);
  for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) {
    float x = (c.cx * CHUNK + i * s) * CELL, z = (c.cz * CHUNK + j * s) * CELL, y = c.h[(size_t)(j * s + 1) * STRIDE + i * s + 1];
    vec3 n = localNormal(c, x, z); Vertex v; v.px = x; v.py = y; v.pz = z; v.nx = n.x; v.ny = n.y; v.nz = n.z; v.u = x / 8; v.v = z / 8;
    setWeights(v, weights(x, z, y, n.y, nodes(c.moist, x, z, c.cx, c.cz))); m.v[(size_t)j * k + i] = v; m.box.add({x, y, z});
  }
  for (int j = 0; j + 1 < k; j++) for (int i = 0; i + 1 < k; i++) {
    uint32_t a = j * k + i, b = a + 1, cc = a + k, d = cc + 1;
    m.i.insert(m.i.end(), {a, d, b, a, cc, d});
  }
  // юбка по краям: закрывает щели между уровнями детализации
  auto skirt = [&](int start, int step, bool flip) {
    for (int i = 0; i + 1 < k; i++) {
      uint32_t a = start + i * step, b = a + step; uint32_t base = (uint32_t)m.v.size();
      for (uint32_t q : {a, b}) { Vertex v = m.v[q]; v.py -= 1.5f * s + 3; m.v.push_back(v); m.box.add({v.px, v.py, v.pz}); }
      if (flip) m.i.insert(m.i.end(), {a, b, base, b, base + 1, base}); else m.i.insert(m.i.end(), {a, base, b, b, base, base + 1});
    }
  };
  skirt(0, 1, false); skirt((k - 1) * k, 1, true); skirt(0, k, true); skirt(k - 1, k, false);
}

// дальний рельеф до горизонта: кольцо вокруг окна кусков, переезжает вместе с ним
void Planet::buildFar() {
  float lo = -VIEW * SPAN, hi = (VIEW + 1) * SPAN;   // окно относительно угла среднего куска
  std::vector<float> co = {-14000, -11000, -8600, -6800, -5400, -4300, -3500, -2850, -2350, -1950, -1650, -1408, -1216};
  co.erase(std::remove_if(co.begin(), co.end(), [&](float v) { return v > lo - SPAN; }), co.end());
  for (float v = lo; v <= hi + .1f; v += SPAN) co.push_back(v);
  for (float v : {1216.f, 1408.f, 1650.f, 1950.f, 2350.f, 2850.f, 3500.f, 4300.f, 5400.f, 6800.f, 8600.f, 11000.f, 14000.f}) if (v > hi + SPAN * .5f) co.push_back(v);
  int n = (int)co.size(); MeshData m; m.v.resize((size_t)n * n);
  float ox = drawX * SPAN, oz = drawZ * SPAN;
  jobs::each((size_t)n, 1, [&](size_t j) { for (int i = 0; i < n; i++) {
    float x = ox + co[i], z = oz + co[j]; float y = shapeHeight(x, z);
    float e = std::max(30.f, std::max(std::fabs(co[i]), std::fabs(co[j])) * .03f);
    vec3 nn = normalize(vec3(rawHeight(x - e, z) - rawHeight(x + e, z), 2 * e, rawHeight(x, z - e) - rawHeight(x, z + e)));
    Vertex v; v.px = x; v.py = y; v.pz = z; v.nx = nn.x; v.ny = nn.y; v.nz = nn.z;
    float rock = sstep(.93f, .8f, nn.y), snow = (desc.tempC < 25 && desc.water > .03f) ? sstep(150, 260, y - std::max(waterLevel, 0.f)) * (1 - rock * .5f) : 0;
    float shore = water ? sstep(3.f, 0.f, y - waterLevel) : 0;
    float spec = sstep(0.f, .4f, fbm2(x / 260, z / 260, 3, desc.seed + 52));
    vec4 w{0, rock, shore, spec * (1 - rock - shore)}; w.x = std::max(0.f, 1 - w.y - w.z - w.w);
    if (desc.biome == B_ICE) w = {1 - rock, rock, 0, 0}; else if (snow > 0) w = w * (1 - snow) + vec4(0, snow, 0, 0);
    setWeights(v, w); m.v[j * n + i] = v;
  } });
  for (auto& v : m.v) m.box.add({v.px, v.py, v.pz});
  for (int j = 0; j + 1 < n; j++) for (int i = 0; i + 1 < n; i++) {
    if (co[i] >= lo - .1f && co[i + 1] <= hi + .1f && co[j] >= lo - .1f && co[j + 1] <= hi + .1f) continue;
    uint32_t a = j * n + i, b = a + 1, c = a + n, d = c + 1; m.i.insert(m.i.end(), {a, d, b, a, c, d});
  }
  if (farRing) meshes::release(farRing.release());
  farRing = upload(m);
}

static MeshData waterGrid(float level) {
  // мелкие клетки у игрока, крупные вдали
  std::vector<float> c = {-12000, -7000, -4200, -2600, -1700, -1150};
  for (float x = -1024; x <= 1024; x += 64) c.push_back(x);
  for (float x : {1150.f, 1700.f, 2600.f, 4200.f, 7000.f, 12000.f}) c.push_back(x);
  MeshData m; int n = (int)c.size();
  for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) { Vertex v; v.px = c[i]; v.py = level; v.pz = c[j]; v.u = c[i] / 24; v.v = c[j] / 24; m.v.push_back(v); m.box.add({v.px, v.py, v.pz}); }
  for (int j = 0; j + 1 < n; j++) for (int i = 0; i + 1 < n; i++) { uint32_t a = j * n + i; m.i.insert(m.i.end(), {a, a + n + 1, a + 1, a, a + (uint32_t)n, a + n + 1}); }
  return m;
}

void Planet::buildMeshes() {
  stopWorker();
  // материал ландшафта: четыре слоя
  auto make = [&](float tileScale) {
    rnd::Material mat; mat.kind = 2; mat.flags = 8;
    uint32_t alb[4], nrm[4]; for (int k = 0; k < 4; k++) { const assets::TexSet& t = assets::tex(layers[k]); alb[k] = t.col; nrm[k] = t.nrm; }
    mat.tAlb = alb[0] | alb[1] << 16; mat.tNrm = alb[2] | alb[3] << 16; mat.tORM = nrm[0] | nrm[1] << 16; mat.tEm = nrm[2] | nrm[3] << 16;
    mat.uv = {1 / (tiles[0] * tileScale), 1 / (tiles[1] * tileScale), 1 / (tiles[2] * tileScale), 1 / (tiles[3] * tileScale)};
    mat.rough = roughs[0]; mat.metal = roughs[1]; mat.alphaCut = roughs[2]; mat.aoK = roughs[3];
    mat.albedo = {2, std::cos(36 * PI / 180), .05f, 1.0f};
    // особенности рельефа для шейдера: 1 — рябь на ровном, 2 — пласты на обрывах
    int style = (desc.biome == B_DESERT ? 1 : 0) | (desc.biome == B_ICE ? 5 : 0) | (desc.biome == B_DESERT || desc.biome == B_BARREN || desc.biome == B_VOLCANIC || desc.biome == B_STEPPE || desc.biome == B_ICE || desc.biome == B_FOREST || desc.biome == B_OCEAN ? 2 : 0);
    mat.refract = style * .1f + .0005f;
    auto pk = [](vec3 c) { return (float)((int)(saturate(c.x) * 255 + .5f) + 256 * (int)(saturate(c.y) * 255 + .5f) + 65536 * (int)(saturate(c.z) * 255 + .5f)); };
    mat.emission = {pk(tintA), pk(tintB), pk(tintC)}; mat.normalScale = pk(tintD);
    return mat;
  };
  terrainMat = make(1); farMat = make(7); farMat.albedo.w = .4f;
  if (water) {
    plane = upload(waterGrid(waterLevel));
    if (lava) {
      const assets::TexSet& t = assets::tex("lava");
      waterMat = rnd::Material(); waterMat.tAlb = t.col; waterMat.tNrm = t.nrm; waterMat.tEm = t.em; waterMat.emission = {5.5f, 5.5f, 5.5f}; waterMat.rough = .75f; waterMat.normalScale = 1; waterMat.flags = 8; waterMat.kind = 3;
    } else if (desc.tempC < -6) {   // замёрзшее море
      waterMat = assets::pbr("ice", {.82f, .9f, 1.f}, .6f); waterMat.uv = {2, 2, 0, 0}; waterMat.kind = 3;   // без клетки от повтора плитки
    } else {
      waterMat = rnd::Material(); waterMat.kind = 1; waterMat.flags = 16; waterMat.rough = .06f; waterMat.refract = .5f; waterMat.doubleSided = true;
      vec3 c = desc.biome == B_TOXIC ? vec3(.36f, .48f, .06f) : desc.biome == B_OCEAN ? vec3(.04f, .30f, .42f) : vec3(.08f, .26f, .28f);
      if (sys.distLy >= .01f) { Rng v(desc.seed ^ 0x3A7E2u); c = lerp(c, hsv(v.f(), v.range(.5f, .85f), v.range(.2f, .45f)), v.range(.1f, .75f)); }
      waterMat.albedo = vec4(srgbToLin(c), .42f);
    }
  }
  buildFlora();
  buildMarks();
  placeDeposits();
  if (onDeposit) for (Deposit& d : deposits) onDeposit(d);   // выработанное у корабля помнится
  // округу достраиваем сразу, дальше работает фоновый поток
  std::vector<Chunk*> all; for (auto& it : chunks) all.push_back(it.second.get());
  std::vector<MeshData> md(all.size() * 4);
  jobs::each(all.size(), 1, [&](size_t k) { Chunk& c = *all[k]; for (int l = 0; l < 4; l++) buildChunkMesh(c, l, md[k * 4 + l]); scatterChunk(c); depositsChunk(c); });
  for (size_t k = 0; k < all.size(); k++) { prune(*all[k]); for (int l = 0; l < 4; l++) all[k]->lod[l] = upload(md[k * 4 + l]); for (const Deposit& d : all[k]->found) { deposits.push_back(d); if (onDeposit) onDeposit(deposits.back()); } }
  showWindow(drawX, drawZ);
  startWorker();
}

std::unique_ptr<Planet::Built> Planet::build(int cx, int cz) const {
  auto b = std::make_unique<Built>(); b->c = makeData(cx, cz);
  for (int l = 0; l < 4; l++) buildChunkMesh(*b->c, l, b->mesh[l]);
  scatterChunk(*b->c); depositsChunk(*b->c);
  return b;
}

void Planet::accept(Built& b) {
  uint64_t id = key(b.c->cx, b.c->cz); pending.erase(id);
  auto it = chunks.find(id);
  if (it != chunks.end() && it->second->lod[0]) return;   // уже есть
  clearPad(*b.c); prune(*b.c);
  for (int l = 0; l < 4; l++) b.c->lod[l] = upload(b.mesh[l]);
  for (const Deposit& d : b.c->found) { deposits.push_back(d); if (onDeposit) onDeposit(deposits.back()); }
  chunks[id] = std::move(b.c);
}

// под кораблём и у трапа — ни деревьев, ни валунов
void Planet::clearPad(Chunk& c) const {
  c.scatter.erase(std::remove_if(c.scatter.begin(), c.scatter.end(), [&](const Inst& in) {
    float r = species[in.species].view > 200 ? 17.f : species[in.species].shadow ? 10.f : 6.f;
    float dx = in.p.x - ship.x, dz = in.p.z - ship.z; return dx * dx + dz * dz < r * r;
  }), c.scatter.end());
}
// ---------------- сбор растений ----------------
Planet::Plant Planet::plantOf(const Inst& in) const {
  const Species& s = species[in.species];
  Plant p; p.kind = s.yield; p.p = in.p; p.scale = in.scale;
  p.id = (uint64_t)(uint32_t)(int32_t)std::lround(in.p.x * 8) * 0x9E3779B97F4A7C15ull ^ (uint64_t)(uint32_t)(int32_t)std::lround(in.p.z * 8) * 0xC2B2AE3D27D4EB4Full ^ (uint64_t)in.species * 2654435761u;
  float w = .5f, h = .6f;
  if (s.model && !s.model->vars.empty()) {
    const AABB& b = s.model->vars[in.variant % s.model->vars.size()].box;
    w = std::max(b.hi.x - b.lo.x, b.hi.z - b.lo.z) * .5f * in.scale * s.stretch.x; h = (b.hi.y - b.lo.y) * in.scale * s.stretch.y;
  } else if (s.kind == 2) { w = .45f * in.scale; h = 1.6f * in.scale; }
  p.radius = s.yield == PY_TREE ? clampf(std::max(s.trunk * in.scale, .2f) + .25f, .35f, 1.2f) : clampf(w * .75f, .3f, 1.1f);
  p.height = std::max(h, .35f);
  return p;
}
bool Planet::findPlant(vec3 eye, vec3 look, float reach, Plant& out) const {
  std::vector<Plant> near_;
  int cx = (int)std::floor(eye.x / SPAN), cz = (int)std::floor(eye.z / SPAN);
  for (int j = cz - 1; j <= cz + 1; j++) for (int i = cx - 1; i <= cx + 1; i++) {
    const Chunk* c = chunkAt(i, j); if (!c) continue;
    for (const Inst& in : c->scatter) {
      if (!species[in.species].yield) continue;
      float dx = in.p.x - eye.x, dz = in.p.z - eye.z; if (dx * dx + dz * dz > (reach + 1.3f) * (reach + 1.3f)) continue;
      near_.push_back(plantOf(in));
    }
  }
  for (float t = .3f; t <= reach; t += .12f) {   // идём по взгляду до первого растения
    vec3 q = eye + look * t;
    for (const Plant& p : near_) {
      float dx = q.x - p.p.x, dz = q.z - p.p.z;
      if (dx * dx + dz * dz < p.radius * p.radius && q.y > p.p.y - .3f && q.y < p.p.y + p.height + .2f) { out = p; out.dist = t; return true; }
    }
  }
  return false;
}
bool Planet::nearestPlant(vec3 from, int kind, Plant& out) const {
  float best = 1e9f;
  for (const auto& it : chunks) for (const Inst& in : it.second->scatter) {
    if (species[in.species].yield != kind) continue;
    float d = length(in.p - from); if (d < best) { best = d; out = plantOf(in); out.dist = d; }
  }
  return best < 1e9f;
}
void Planet::fell(const Plant& plant, vec3 dir) {
  int cx = (int)std::floor(plant.p.x / SPAN), cz = (int)std::floor(plant.p.z / SPAN);
  auto it = chunks.find(key(cx, cz)); if (it == chunks.end()) return;
  auto& v = it->second->scatter;
  for (size_t k = 0; k < v.size(); k++) if (plantOf(v[k]).id == plant.id) {
    if (plant.kind == PY_TREE) falling.push_back({v[k], std::atan2(dir.x, dir.z), -1});
    v.erase(v.begin() + (long)k); return;
  }
}
void Planet::prune(Chunk& c) const {
  if (!felled) return;
  c.scatter.erase(std::remove_if(c.scatter.begin(), c.scatter.end(), [&](const Inst& in) { return species[in.species].yield && felled(plantOf(in).id); }), c.scatter.end());
}
mat4 Planet::instMatrix(const Inst& in) const {
  const Species& s = species[in.species];
  return translate(in.p - vec3(0, s.sink * in.scale * .5f, 0)) * rotY(in.yaw) * scale(s.stretch * in.scale);
}

void Planet::park(vec3 at) {
  ship = at;
  for (auto& it : chunks) clearPad(*it.second);
}

void Planet::showWindow(int cx, int cz) {
  drawX = cx; drawZ = cz; shown = true;
  buildFar();
  // всё, что осталось далеко позади, выгружаем
  for (auto it = chunks.begin(); it != chunks.end();) {
    Chunk& c = *it->second;
    if (std::abs(c.cx - cx) <= VIEW + 1 && std::abs(c.cz - cz) <= VIEW + 1) { ++it; continue; }
    for (auto& l : c.lod) if (l) meshes::release(l.release());
    for (const Deposit& d : c.found) deposits.erase(std::remove_if(deposits.begin(), deposits.end(), [&](const Deposit& q) { return q.id == d.id; }), deposits.end());
    it = chunks.erase(it);
  }
}

void Planet::stream(vec3 eye) {
  if (!worker.joinable()) return;
  int cx = (int)std::floor(eye.x / SPAN), cz = (int)std::floor(eye.z / SPAN);
  std::vector<std::unique_ptr<Built>> got;
  { std::lock_guard<std::mutex> l(mx); size_t n = std::min<size_t>(ready.size(), 3); for (size_t k = 0; k < n; k++) got.push_back(std::move(ready[k])); ready.erase(ready.begin(), ready.begin() + (long)n); }
  for (auto& b : got) accept(*b);
  // чего не хватает в окне вокруг игрока — ближние вперёд
  std::vector<std::pair<int, int>> need;
  for (int j = cz - VIEW; j <= cz + VIEW; j++) for (int i = cx - VIEW; i <= cx + VIEW; i++) { const Chunk* c = chunkAt(i, j); if (!c || !c->lod[0]) need.push_back({i, j}); }
  std::sort(need.begin(), need.end(), [&](const std::pair<int, int>& a, const std::pair<int, int>& b) { return std::max(std::abs(a.first - cx), std::abs(a.second - cz)) < std::max(std::abs(b.first - cx), std::abs(b.second - cz)); });
  if (need.empty()) { if (cx != drawX || cz != drawZ) showWindow(cx, cz); return; }
  if (std::max(std::abs(cx - drawX), std::abs(cz - drawZ)) > 3) {   // прыжок (вернулись к кораблю издалека): строим разом
    std::vector<std::unique_ptr<Built>> now(need.size());
    jobs::each(need.size(), 1, [&](size_t k) { now[k] = build(need[k].first, need[k].second); });
    for (auto& b : now) accept(*b);
    showWindow(cx, cz); return;
  }
  bool added = false;
  {
    std::lock_guard<std::mutex> l(mx);
    for (const auto& q : need) if (pending.insert(key(q.first, q.second)).second) { queue.push_back(q); added = true; }
  }
  if (added) cv.notify_one();
}

void Planet::startWorker() {
  quit = false;
  worker = std::thread([this] {
    for (;;) {
      std::pair<int, int> q;
      { std::unique_lock<std::mutex> l(mx); cv.wait(l, [this] { return quit || !queue.empty(); }); if (quit) return; q = queue.front(); queue.pop_front(); }
      auto b = build(q.first, q.second);   // читает только то, что после generate не меняется
      std::lock_guard<std::mutex> l(mx); ready.push_back(std::move(b));
    }
  });
}
void Planet::stopWorker() {
  if (worker.joinable()) { { std::lock_guard<std::mutex> l(mx); quit = true; } cv.notify_all(); worker.join(); }
  queue.clear(); ready.clear(); pending.clear(); quit = false;
}

void Planet::freeMeshes() {
  stopWorker();
  if (chunks.empty()) return;
  auto rel = [](std::unique_ptr<GpuMesh>& m) { if (m) meshes::release(m.release()); };
  for (auto& l : swardMesh) for (auto& m : l) rel(m);
  bool gpuUsed = farRing || plane || !species.empty();
  if (gpuUsed) gpu::waitIdle();
  for (auto& c : chunks) for (auto& l : c.second->lod) rel(l);
  rel(farRing); rel(plane);
  for (auto& s : species) for (auto& p : s.mesh) for (auto& m : p) rel(m);
  for (auto& c : crystal) rel(c);
  freeMarks();
  chunks.clear(); species.clear(); tufts.clear(); deposits.clear(); shown = false;
}

// ---------------- инопланетная флора ----------------
static void sway(MeshData& d, float height) { for (auto& v : d.v) v.col[3] = (uint8_t)(255 * saturate(v.py / std::max(height, .1f)) * saturate(v.py / std::max(height, .1f))); }
static std::vector<vec3> bend(vec3 base, vec3 dir, float len, vec3 pull, int n) {
  std::vector<vec3> p{base}; vec3 d = normalize(dir); vec3 q = base;
  for (int i = 1; i <= n; i++) { d = normalize(d + pull * (1.f / n)); q += d * (len / n); p.push_back(q); }
  return p;
}
static std::vector<float> taper(float a, float b, int n) { std::vector<float> r; for (int i = 0; i <= n; i++) r.push_back(lerpf(a, b, (float)i / n)); return r; }

// form: 0 грибовидное, 1 стебли с шарами, 2 кристаллы, 3 щупальца, 4 розетка пластин
static void alienPlant(int form, uint32_t seed, vec3 c1, vec3 c2, MeshData& solid, MeshData& glow, float& height) {
  Rng r(seed); height = 1;
  if (form == 0) {
    float H = r.range(1.6f, 3.4f); height = H;
    vec3 lean{r.range(-.35f, .35f), 0, r.range(-.35f, .35f)};
    auto path = bend({0, -.1f, 0}, vec3(lean.x, 1, lean.z), H, {-lean.x * .8f, .4f, -lean.z * .8f}, 10);
    std::vector<float> rad; for (int i = 0; i <= 10; i++) rad.push_back(H * (.055f - .026f * i / 10.f) * (i == 0 ? 1.7f : 1));
    mg::append(solid, mg::tube(path, rad, 12), mat4(), c2);
    float R = H * r.range(.28f, .44f);
    std::vector<vec2> pr = {{.02f, -R * .12f}, {R * .6f, -R * .16f}, {R * .98f, -R * .1f}, {R, 0}, {R * .82f, R * .2f}, {R * .5f, R * .36f}, {R * .2f, R * .43f}, {0, R * .45f}};
    mg::append(solid, mg::lathe(pr, 26), translate(path.back()), c1);
    for (int i = 0; i < 16; i++) {
      float a = r.range(0, TAU), rr = R * r.range(.15f, .85f); float y = R * .45f * std::sqrt(std::max(0.f, 1 - (rr / R) * (rr / R))) ;
      mg::append(glow, mg::ellipsoid(vec3(R * r.range(.025f, .06f)), 8, 6), translate(path.back() + vec3(std::cos(a) * rr, y * .96f, std::sin(a) * rr)));
    }
  } else if (form == 1) {
    int n = r.irange(3, 6); height = 0;
    for (int i = 0; i < n; i++) {
      float H = r.range(.7f, 2.3f), a = r.range(0, TAU); height = std::max(height, H);
      auto path = bend({std::cos(a) * .12f, -.1f, std::sin(a) * .12f}, {std::cos(a) * .5f, 1, std::sin(a) * .5f}, H, {std::cos(a) * r.range(-.5f, .5f), r.range(-.3f, .5f), std::sin(a) * r.range(-.5f, .5f)}, 9);
      mg::append(solid, mg::tube(path, taper(.045f, .018f, 9), 8), mat4(), c1);
      float br = r.range(.07f, .16f);
      mg::append(glow, mg::ellipsoid({br, br * 1.3f, br}, 14, 10), translate(path.back() + vec3(0, br, 0)));
      for (int k = 0; k < 4; k++) { float b = k * TAU / 4 + a; auto s = bend(path.back(), {std::cos(b), .2f, std::sin(b)}, br * 2.6f, {0, 1.2f, 0}, 5); mg::append(solid, mg::tube(s, taper(.022f, .004f, 5), 6), mat4(), c2); }
    }
  } else if (form == 2) {
    int n = r.irange(4, 9); height = 0;
    for (int i = 0; i < n; i++) {
      float H = r.range(.35f, i == 0 ? 2.6f : 1.4f), R = H * r.range(.09f, .16f), a = r.range(0, TAU), t = i == 0 ? r.range(0, .15f) : r.range(.2f, .9f);
      vec3 dir = normalize(vec3(std::cos(a) * t, 1, std::sin(a) * t)); vec3 b{std::cos(a) * t * .5f, -.1f, std::sin(a) * t * .5f};
      std::vector<vec3> path = {b, b + dir * (H * .8f), b + dir * H};
      MeshData m = mg::tube(path, {R, R * .82f, .01f}, 6, false);
      // плоские грани
      MeshData f; for (size_t k = 0; k + 2 < m.i.size(); k += 3) for (int q = 0; q < 3; q++) { f.i.push_back((uint32_t)f.v.size()); f.v.push_back(m.v[m.i[k + q]]); }
      mg::computeNormals(f); mg::finish(f);
      mg::append(i % 2 ? solid : glow, f, mat4(), i % 2 ? c1 : vec3(1));
      height = std::max(height, H);
    }
  } else if (form == 3) {
    int n = r.irange(9, 18); height = 0;
    for (int i = 0; i < n; i++) {
      float H = r.range(.5f, 1.9f), a = r.range(0, TAU);
      auto path = bend({0, -.08f, 0}, {std::cos(a) * r.range(.2f, 1.2f), 1, std::sin(a) * r.range(.2f, 1.2f)}, H, {std::cos(a) * .8f, -1.3f * r.f(), std::sin(a) * .8f}, 10);
      mg::append(solid, mg::tube(path, taper(r.range(.03f, .075f), .006f, 10), 8), mat4(), lerp(c1, c2, r.f()));
      if (r.chance(.35f)) mg::append(glow, mg::ellipsoid(vec3(.025f), 8, 6), translate(path.back()));
      for (auto& p : path) height = std::max(height, p.y);
    }
  } else {
    int n = r.irange(7, 13); height = 0;
    for (int i = 0; i < n; i++) {
      float a = i * 2.39996f, t = .25f + .9f * i / n, L = r.range(.6f, 1.5f);
      auto path = bend({0, 0, 0}, {std::cos(a) * t, 1, std::sin(a) * t}, L, {std::cos(a) * .4f, -.6f, std::sin(a) * .4f}, 8);
      // лист — лента переменной ширины
      MeshData m; vec3 side{-std::sin(a), 0, std::cos(a)};
      for (size_t k = 0; k < path.size(); k++) {
        float u = (float)k / (path.size() - 1), w = L * .17f * std::sin(PI * clampf(u * .9f + .08f, 0, 1));
        vec3 up = normalize(cross(side, normalize(path[std::min(k + 1, path.size() - 1)] - path[k ? k - 1 : 0])));
        for (int q = -1; q <= 1; q++) { Vertex v; vec3 p = path[k] + side * (w * q) + up * (std::abs(q) * w * .35f); v.px = p.x; v.py = p.y; v.pz = p.z; vec3 nn = normalize(up - side * (q * .5f)); v.nx = nn.x; v.ny = nn.y; v.nz = nn.z; vec3 cc = q == 0 ? c2 : c1; v.col[0] = (uint8_t)(cc.x * 255); v.col[1] = (uint8_t)(cc.y * 255); v.col[2] = (uint8_t)(cc.z * 255); m.v.push_back(v); height = std::max(height, p.y); }
      }
      for (uint32_t k = 0; k + 1 < path.size(); k++) for (uint32_t q = 0; q < 2; q++) { uint32_t p0 = k * 3 + q; m.i.insert(m.i.end(), {p0, p0 + 1, p0 + 4, p0, p0 + 4, p0 + 3}); }
      mg::finish(m); mg::append(solid, m, mat4());
    }
  }
  sway(solid, height); sway(glow, height);
}

// ---------------- растительность ----------------
void Planet::buildFlora() {
  species.clear();
  Rng r(desc.seed ^ 0xF10A);
  rules.clear();
  auto addModel = [&](const char* name, float density, float view, float mMin, float mMax, float s0, float s1, vec3 tint = {1, 1, 1}, bool shadow = true, float sink = 0, float slope = .75f) {
    const assets::Model* m = assets::model(name); if (!m) return;
    Species sp; sp.kind = 0; sp.model = m; sp.view = view; sp.tint = tint; sp.shadow = shadow; sp.sink = sink; sp.nvars = (int)m->vars.size();
    for (const char* n : {"fern", "shrub_a", "shrub_b", "nettle", "weed", "iceplant", "rooibos", "quiver_tree", "succulent"}) if (std::string(name) == n) sp.living = true;
    for (const char* n : {"fern", "nettle", "weed", "iceplant"}) if (std::string(name) == n) sp.yield = PY_HERB;
    for (const char* n : {"shrub_a", "shrub_b", "rooibos", "succulent"}) if (std::string(name) == n) sp.yield = PY_BUSH;
    for (const char* n : {"log", "stump", "dead_trunk"}) if (std::string(name) == n) sp.yield = PY_LOG;
    if (std::string(name) == "quiver_tree") sp.yield = PY_TREE;
    species.push_back(std::move(sp)); rules.push_back({density, mMin, mMax, slope, s0, s1});
  };
  // дерево: крона из «сфотографированных» настоящих листьев, оттенок чужого мира красит только листву
  auto addTree = [&](const char* name, float density, float mMin, float mMax, float s0, float s1, float trunk, vec3 tint) {
    const assets::Model* m = assets::model(name); if (!m) return;
    Species sp; sp.kind = 0; sp.model = m; sp.view = 620; sp.tint = tint * 1.35f; sp.nvars = (int)m->vars.size(); sp.trunk = trunk; sp.leafTint = true; sp.living = true; sp.yield = PY_TREE;
    species.push_back(std::move(sp)); rules.push_back({density, mMin, mMax, .72f, s0, s1});
  };
  auto addAlien = [&](int form, float density, float mMin, float mMax, float view, float s0, float s1) {
    Species sp; sp.kind = 2; sp.view = view; sp.nvars = 3;
    vec3 c1 = hsv(r.f(), r.range(.45f, .8f), r.range(.35f, .75f)), c2 = hsv(r.f(), r.range(.25f, .6f), r.range(.3f, .6f));
    vec3 g = hsv(r.f(), r.range(.55f, .9f), 1);
    if (form == 2) { g = desc.biome == B_VOLCANIC ? vec3(1.f, .38f, .08f) : desc.biome == B_ICE ? vec3(.35f, .75f, 1.f) : g; c1 = g * .5f; }
    for (int v = 0; v < 3; v++) {
      MeshData solid, glow; float hh; alienPlant(form, desc.seed * 31 + form * 7 + v, c1, c2, solid, glow, hh);
      if (!solid.i.empty()) sp.mesh[v][0] = upload(solid);
      if (!glow.i.empty()) sp.mesh[v][1] = upload(glow);
    }
    rnd::Material m; m.flags = 8 | 32; m.rough = form == 2 ? .08f : form == 0 ? .45f : .6f; m.metal = form == 2 ? .3f : 0; m.wind = form == 2 ? 0 : .07f; m.doubleSided = form == 4 || form == 0;
    rnd::Material gm = m; gm.albedo = vec4(srgbToLin(g), 1); gm.emission = srgbToLin(g) * (desc.biome == B_TOXIC ? 2.4f : 1.3f); gm.rough = .25f;
    if (form == 2) m.albedo = {1, 1, 1, 1};
    sp.mat[0] = m; sp.mat[1] = gm; sp.glow = form == 2 ? .8f : .5f; sp.living = form != 2; sp.yield = form == 2 ? PY_NONE : PY_ALIEN;
    species.push_back(std::move(sp)); rules.push_back({density, mMin, mMax, .8f, s0, s1});
  };

  bool home = sys.distLy < .01f;
  vec3 plantTint = home ? vec3(1) : lerp(vec3(1), leaf2 * 2.4f, .5f);
  vec3 foliage = home ? vec3(1.f, 1.05f, .95f) : lerp(vec3(1), leaf2 * 3.2f, .7f);
  float alive = sstep(.03f, .5f, desc.life);
  switch (desc.biome) {
    case B_FOREST:
      addTree("tree_oak", 24, .4f, 1, 1.5f, 2.6f, .2f, foliage);
      addTree("tree_fir", 46, .25f, .85f, .9f, 2.1f, .13f, foliage * .92f);
      addTree("tree_small", 30, .45f, 1, 1.2f, 2.4f, .14f, foliage * 1.12f);
      addTree("tree_island", 14, .35f, 1, 1.0f, 2.0f, .2f, foliage * vec3(1.15f, 1.1f, .8f));
      addTree("tree_giant", .9f, .5f, 1, .8f, 1.25f, .7f, foliage * 1.05f);
      addModel("fern", 420, 55, .4f, 1, 1.0f, 2.0f, plantTint, false);
      addModel("shrub_a", 70, 120, .3f, 1, .5f, 1.1f, plantTint);
      addModel("nettle", 110, 55, .5f, 1, 2.6f, 4.8f, plantTint, false);
      addModel("weed", 160, 45, .2f, .9f, 1.8f, 3.2f, plantTint, false);
      addModel("twigs", 130, 30, .3f, 1, .5f, 1.1f, {1, 1, 1}, false, 0, .8f);
      addModel("stones", 130, 35, 0, .8f, .5f, 2.2f, {1, 1, 1}, false, .1f, .7f);
      addModel("rocks_moss", 12, 260, 0, 1, .35f, 1.2f, {1, 1, 1}, true, .25f, 1);
      addModel("boulder", 2.0f, 500, 0, 1, .6f, 3.2f, {1, 1, 1}, true, .4f, 1);
      addModel("boulder_b", 1.6f, 500, 0, 1, .6f, 2.6f, {.85f, .9f, .85f}, true, .4f, 1);
      addModel("log", 5, 130, .4f, 1, .8f, 1.3f);
      addModel("stump", 5, 130, .3f, 1, .8f, 1.2f);
      if (!home && r.chance(.6f)) addAlien(r.irange(0, 1), 8, .45f, 1, 200, .8f, 1.6f);
      break;
    case B_OCEAN:
      addTree("tree_island", 45 * alive, .3f, 1, .9f, 1.9f, .2f, foliage);
      addTree("tree_oak", 14 * alive, .45f, 1, 1.2f, 2.2f, .2f, foliage);
      addAlien(4, 45 * alive, .2f, 1, 180, 1.2f, 3.2f);
      addModel("fern", 260 * alive, 55, .4f, 1, 1.2f, 2.4f, plantTint, false);
      addModel("shrub_a", 45 * alive, 110, .3f, 1, .5f, 1.1f, plantTint);
      addModel("iceplant", 90 * alive, 45, 0, .5f, 2.0f, 3.4f, plantTint, false);
      addModel("stones", 150, 35, 0, 1, .5f, 2.4f, {1, 1, 1}, false, .1f, .7f);
      addModel("rocks_moss", 12, 260, 0, 1, .4f, 1.3f, {1, 1, 1}, true, .25f, 1);
      addModel("boulder", 3, 500, 0, 1, .8f, 3.6f, {1, 1, 1}, true, .4f, 1);
      addModel("crag", .7f, 800, 0, 1, .6f, 2.2f, {.9f, .92f, .95f}, true, .8f, 1);
      break;
    case B_STEPPE:
      addTree("tree_small", 4 * alive, .25f, 1, 1.1f, 2.0f, .14f, foliage * vec3(1.35f, 1.15f, .65f));
      addModel("rooibos", 40 * alive, 110, .08f, .7f, .7f, 1.5f);
      addModel("shrub_b", 55 * alive, 90, .1f, .8f, 1.6f, 3.2f);
      addModel("weed", 200 * alive, 45, .05f, .8f, 2.0f, 3.8f, {1.25f, 1.05f, .7f}, false);
      addModel("dead_trunk", 1.2f, 260, 0, .5f, .7f, 1.3f);
      addModel("stones", 180, 35, 0, 1, .5f, 2.2f, {1.1f, .95f, .8f}, false, .1f, .7f);
      addModel("boulder_dry", 5, 420, 0, 1, .4f, 2.4f, {1, 1, 1}, true, .35f, 1);
      addModel("boulder_c", 1.5f, 420, 0, 1, .5f, 2.4f, {1, .95f, .9f}, true, .35f, 1);
      break;
    case B_DESERT:
      addModel("quiver_tree", 2.2f * alive, 420, 0, 1, 2.5f, 5.5f);
      addModel("succulent", 16 * alive, 80, 0, 1, 1.5f, 3.5f);
      addModel("rooibos", 9 * alive, 100, 0, 1, .6f, 1.2f, {1.3f, 1.05f, .75f});
      addModel("dead_trunk", 1.0f, 300, 0, 1, .6f, 1.3f);
      addModel("stones", 260, 40, 0, 1, .5f, 3.0f, {1.15f, .85f, .62f}, false, .1f, .7f);
      addModel("boulder_dry", 5, 420, 0, 1, .4f, 3.0f, {1.05f, .88f, .7f}, true, .35f, 1);
      addModel("boulder_c", 3, 500, 0, 1, .5f, 3.5f, {1.15f, .86f, .66f}, true, .35f, 1);
      addModel("rock_face", .35f, 800, 0, 1, .8f, 2.2f, {1.1f, .82f, .62f}, true, .9f, 1);
      addModel("cliff", .18f, 900, 0, 1, .9f, 2.0f, {1.15f, .8f, .6f}, true, 1.4f, 1);
      addModel("crag", .3f, 900, 0, 1, .8f, 3.0f, {1.2f, .8f, .55f}, true, 1.0f, 1);
      if (!home && r.chance(.5f)) addAlien(2, 3, 0, 1, 260, .8f, 2.2f);
      break;
    case B_ICE:
      // стланик: карликовые ели и кустарнички, прижатые к земле
      addTree("tree_fir", 150 * alive, 0, 1, .25f, .85f, .06f, {.8f, .9f, .9f});
      addModel("shrub_b", 90 * alive, 80, 0, 1, .9f, 2.0f, {.62f, .55f, .45f});
      addModel("rooibos", 40 * alive, 100, 0, 1, .35f, .8f, {.55f, .5f, .45f});
      addModel("dead_trunk", 1.5f * alive, 260, 0, 1, .5f, 1.0f, {.8f, .85f, .95f});
      addModel("rocks_moss", 9 * alive, 240, 0, 1, .4f, 1.3f, {.75f, .8f, .85f}, true, .3f, 1);
      addModel("boulder", 4, 500, 0, 1, .5f, 3.0f, {.95f, 1.05f, 1.2f}, true, .5f, 1);
      addModel("boulder_b", 3, 500, 0, 1, .5f, 3.0f, {.9f, 1.f, 1.15f}, true, .5f, 1);
      addModel("rock_face", .5f, 900, 0, 1, .8f, 2.6f, {.8f, .9f, 1.05f}, true, 1.2f, 1);
      addModel("crag", .6f, 900, 0, 1, .8f, 3.2f, {.8f, .92f, 1.1f}, true, 1.0f, 1);
      addModel("stones", 120, 40, 0, 1, .5f, 2.6f, {.8f, .9f, 1.05f}, false, .1f, .7f);
      addModel("iceplant", 25 * alive, 50, 0, 1, 2.0f, 3.5f, {.6f, .8f, 1.3f}, false);
      addAlien(2, 7, 0, 1, 320, .6f, 2.8f);
      break;
    case B_VOLCANIC:
      addModel("boulder", 14, 420, 0, 1, .3f, 2.2f, {.26f, .22f, .21f}, true, .4f, 1);
      addModel("boulder_c", 8, 420, 0, 1, .4f, 2.6f, {.22f, .19f, .18f}, true, .4f, 1);
      addModel("crag", 1.2f, 900, 0, 1, .7f, 3.4f, {.2f, .17f, .16f}, true, 1.0f, 1);
      addModel("rock_face", .8f, 900, 0, 1, .8f, 3.0f, {.22f, .18f, .17f}, true, 1.2f, 1);
      addModel("stones", 220, 40, 0, 1, .5f, 2.8f, {.2f, .17f, .16f}, false, .1f, .7f);
      addModel("dead_trunk", 1.5f * alive, 300, 0, 1, .7f, 1.3f, {.18f, .15f, .14f});
      addModel("succulent", 30 * alive, 80, 0, 1, .8f, 2.0f, {.55f, .25f, .2f});   // жаростойкие, с тёмной кожицей
      addModel("rooibos", 22 * alive, 100, 0, 1, .4f, .9f, {.35f, .2f, .16f});
      addAlien(2, 4, 0, 1, 320, .6f, 2.0f);
      break;
    case B_TOXIC:
      addAlien(0, 36, .25f, 1, 420, .8f, 2.6f);
      addAlien(1, 55, .3f, 1, 130, .8f, 1.6f);
      addAlien(3, 60, .2f, 1, 90, .6f, 1.4f);
      addAlien(4, 30, .4f, 1, 90, .6f, 1.4f);
      addTree("tree_small", 8, .4f, 1, 1.0f, 2.0f, .14f, {1.5f, .45f, 1.6f});
      addModel("fern", 260, 55, .35f, 1, 1.3f, 2.8f, {1.1f, .55f, 1.3f}, false);
      addModel("nettle", 80, 50, .4f, 1, 4, 7, {1.3f, 1.2f, .4f}, false);
      addModel("dead_trunk", 3, 260, 0, 1, .7f, 1.4f, {.5f, .45f, .4f});
      addModel("stones", 150, 35, 0, 1, .5f, 2.2f, {.7f, .8f, .5f}, false, .1f, .7f);
      addModel("rocks_moss", 8, 240, 0, 1, .4f, 1.2f, {.8f, .9f, .55f}, true, .25f, 1);
      break;
    case B_BARREN:
      addModel("moon_rock_a", 120, 150, 0, 1, 4.0f, 16.0f, {.8f, .8f, .84f}, true, .02f, 1);
      addModel("moon_rock_b", 240, 90, 0, 1, 3.0f, 11.0f, {.8f, .8f, .84f}, true, .02f, 1);
      addModel("stones", 300, 40, 0, 1, .5f, 2.6f, {.75f, .74f, .76f}, false, .1f, .7f);
      addModel("boulder", 3, 700, 0, 1, .5f, 3.5f, {.7f, .68f, .68f}, true, .5f, 1);
      addModel("crag", .4f, 900, 0, 1, .8f, 3.0f, {.62f, .61f, .62f}, true, 1.0f, 1);
      addModel("cliff", .1f, 900, 0, 1, .8f, 1.6f, {.6f, .59f, .6f}, true, 1.8f, 1);
      break;
    default: break;
  }
  // особый растительный мир поверх биома
  if (desc.theme == 1) { addAlien(1, 70 * alive, .2f, 1, 200, 1.6f, 4.5f); addAlien(0, 14 * alive, .3f, 1, 420, 1.4f, 3.8f); addAlien(3, 45 * alive, .2f, 1, 90, .8f, 1.8f); }
  if (desc.theme == 2) { addAlien(2, 26, 0, 1, 420, .8f, 4.2f); addAlien(2, 2.2f, 0, 1, 700, 4.f, 9.f); }
  if (desc.theme == 3) for (size_t i = 0; i < species.size(); i++) if (species[i].yield == PY_TREE) { rules[i].density *= .45f; rules[i].sMin *= 2.3f; rules[i].sMax *= 2.6f; species[i].trunk *= 1.3f; }
  if (desc.theme == 3 && desc.life > .05f) addTree("tree_giant", 4.5f, .2f, 1, 1.4f, 2.6f, .9f, foliage);
  if (desc.theme == 5) { addModel("boulder", 22, 500, 0, 1, .5f, 4.2f, {1, .96f, .92f}, true, .4f, 1); addModel("crag", 2.4f, 900, 0, 1, .8f, 3.8f, {.95f, .92f, .9f}, true, 1.0f, 1); addModel("rock_face", .9f, 900, 0, 1, .8f, 2.6f, {1, .95f, .9f}, true, 1.1f, 1); addModel("stones", 200, 40, 0, 1, 1.f, 4.f, {1, 1, 1}, false, .1f, .7f); }
  // приспособление: холод прижимает к земле, тяжесть делает приземистым, слабая тяжесть вытягивает,
  // сухость бледнит листву, радиация даёт защитный пигмент, тусклое солнце — тёмную листву
  float g = desc.gravity / 9.81f, flux = sys.lum / std::max(.05f, desc.orbitAU * desc.orbitAU);
  float cold = sstep(8, -40, desc.tempC), hot = sstep(28, 52, desc.tempC), dry = sstep(.30f, .06f, desc.humidity);
  float lowG = sstep(.9f, .6f, g), highG = sstep(1.08f, 1.45f, g), rad = sstep(.4f, 1.2f, desc.radiation), dim = sstep(.45f, .15f, flux), thick = sstep(1.3f, 2.2f, desc.pressure);
  float grow = 1 + .12f * thick;
  float sy = (1 + .45f * lowG - .3f * highG) * (1 - .38f * cold) * (1 - .18f * dry) * grow;
  float sx = (1 + .25f * highG - .2f * lowG) * (1 - .1f * cold) * grow;
  vec3 adapt = lerp(vec3(1), vec3(.72f, .86f, .95f), cold * .8f) * lerp(vec3(1), vec3(1.3f, 1.12f, .72f), dry * .7f) * lerp(vec3(1), vec3(1.4f, .55f, 1.15f), rad) * (1 - .3f * dim);
  for (Species& sp : species) if (sp.living) {
    sp.stretch = {sx, sy, sx}; sp.tint = sp.tint * adapt;
    if (sp.kind == 2) for (int k = 0; k < 2; k++) { sp.mat[k].albedo.x *= adapt.x; sp.mat[k].albedo.y *= adapt.y; sp.mat[k].albedo.z *= adapt.z; }
  }
  floraTraits.clear();
  auto trait = [&](const char* t) { floraTraits += std::string("• ") + t + "\n"; };
  if (desc.life <= .05f) trait("растений нет: здесь не выжить");
  else {
    if (cold > .3f) trait("холод: стелются низко, тёмная хвоя, снег на ветвях");
    if (dry > .5f) trait("сухо: бледные мелкие листья, запасают воду");
    if (hot > .5f && dry <= .5f) trait("жара и влага: буйная широкая листва");
    if (highG > .3f) trait("сильная тяжесть: приземистые и толстые");
    if (lowG > .3f) trait("слабая тяжесть: вытянутые и тонкие");
    if (rad > .3f) trait("радиация: красно-фиолетовый защитный пигмент");
    if (dim > .3f) trait("мало света: тёмная листва");
    if (thick > .3f) trait("плотный воздух: крупные растения");
    if (floraTraits.empty()) trait("мягкий климат: обычный рост");
  }
  // трава: отсканированные кустики с настоящими травинками
  tufts.clear(); swards.clear(); falling.clear(); grassStep = 0;
  if (desc.theme != 4 && desc.life > .05f) { float l = dot(tintA, vec3(.3f, .59f, .11f)); tintA = lerp(vec3(l), tintA, .82f); }   // зелень без кислотного оттенка
  { vec3 avg = std::string(layers[0]) == "grass_dry" ? vec3(.40f, .29f, .18f) : vec3(.31f, .23f, .10f); swardCol = avg * tintA * 1.35f; }
  bool meadow = desc.biome == B_FOREST || desc.biome == B_STEPPE || desc.biome == B_OCEAN || desc.biome == B_TOXIC;
  if (meadow && desc.life > .05f) {
    grassModel[0] = assets::model("grass_a"); grassModel[1] = assets::model("grass_b");
    grassStep = desc.biome == B_FOREST ? .31f : desc.biome == B_OCEAN ? .42f : desc.biome == B_STEPPE ? .46f : .5f;
    grassSize = desc.biome == B_STEPPE ? 2.3f : 2.0f;
    // цветы растут полянами среди травы
    grassModel[2] = assets::model("daisy"); grassModel[3] = assets::model("periwinkle"); grassModel[4] = assets::model("flower"); grassModel[5] = assets::model("periwinkle");
    flowers = desc.biome == B_FOREST ? .5f : desc.biome == B_OCEAN ? .35f : desc.biome == B_STEPPE ? .22f : .3f;
    for (int k = 0; k < 6; k++) { grassVars[k].clear(); if (grassModel[k]) for (size_t v = 0; v < grassModel[k]->vars.size(); v++) { const AABB& b = grassModel[k]->vars[v].box; if (k >= 2 || (b.hi.y > .09f && b.hi.x - b.lo.x > .11f)) grassVars[k].push_back((uint8_t)v); } }
    vec3 base = desc.biome == B_STEPPE ? vec3(1.9f, 1.45f, .7f) : desc.biome == B_TOXIC ? vec3(1.3f, .55f, 1.5f) : desc.biome == B_OCEAN ? vec3(1.1f, 1.15f, .9f) : vec3(1.05f, 1.15f, .85f);
    if (!home && desc.biome != B_TOXIC) base = base * lerp(vec3(1), leaf2 * 3.f, .55f);
    flowerTint = home && desc.biome == B_FOREST ? vec3(1.25f) : desc.biome == B_TOXIC ? vec3(1.6f, .6f, 1.7f) : home ? vec3(1.1f) : lerp(vec3(1), leaf2 * 3.5f, .45f);
    grassTint[0] = base; grassTint[1] = base * vec3(.8f, .9f, .75f); grassTint[2] = base * vec3(1.5f, 1.2f, .7f);   // свежая, тёмная, подсохшая
  }
  // камешки, сухие веточки и пучки под ногами на всех твёрдых мирах
  litter = 0; grassModel[6] = assets::model("stones"); grassModel[7] = assets::model("twigs");
  for (int k = 6; k < 8; k++) { grassVars[k].clear(); if (grassModel[k]) for (size_t v = 0; v < grassModel[k]->vars.size(); v++) grassVars[k].push_back((uint8_t)v); }
  switch (desc.biome) {
    case B_DESERT: litter = .55f; litterTint = {1.25f, .95f, .68f}; litterTwigs = .10f; break;
    case B_ICE: litter = .28f; litterTint = {.85f, .95f, 1.15f}; litterTwigs = 0; break;
    case B_VOLCANIC: litter = .75f; litterTint = {.22f, .19f, .18f}; litterTwigs = .03f; break;
    case B_BARREN: litter = .8f; litterTint = {.72f, .71f, .74f}; litterTwigs = 0; break;
    case B_TOXIC: litter = .35f; litterTint = {.7f, .75f, .5f}; litterTwigs = 0; break;
    case B_STEPPE: litter = .2f; litterTint = {1.1f, .95f, .78f}; litterTwigs = .15f; break;
    default: break;
  }
  if (desc.biome == B_DESERT && desc.life > .03f) {   // редкие сухие пучки в пустыне
    grassModel[0] = assets::model("grass_a"); grassModel[1] = assets::model("grass_b");
    for (int k = 0; k < 2; k++) { grassVars[k].clear(); if (grassModel[k]) for (size_t v = 0; v < grassModel[k]->vars.size(); v++) { const AABB& b = grassModel[k]->vars[v].box; if (b.hi.y > .09f && b.hi.x - b.lo.x > .11f) grassVars[k].push_back((uint8_t)v); } }
    grassStep = .7f; grassSize = 1.7f; flowers = 0; grassTint[0] = {2.1f, 1.55f, .75f}; grassTint[1] = {1.7f, 1.3f, .7f}; grassTint[2] = {2.4f, 1.9f, 1.1f};
  }
  if (desc.biome == B_ICE && desc.life > .1f) {   // сухие пучки, торчащие из снега
    grassModel[0] = assets::model("grass_a"); grassModel[1] = assets::model("grass_b");
    for (int k = 0; k < 2; k++) { grassVars[k].clear(); if (grassModel[k]) for (size_t v = 0; v < grassModel[k]->vars.size(); v++) { const AABB& b = grassModel[k]->vars[v].box; if (b.hi.y > .09f && b.hi.x - b.lo.x > .11f) grassVars[k].push_back((uint8_t)v); } }
    grassStep = .62f; grassSize = 1.5f; flowers = 0; grassTint[0] = {1.5f, 1.25f, .85f}; grassTint[1] = {1.1f, 1.0f, .8f}; grassTint[2] = {1.9f, 1.7f, 1.3f};
  }
  if (grassStep > 0) { grassSize *= std::max(.65f, sy); if (desc.biome != B_ICE && desc.biome != B_DESERT) for (vec3& t : grassTint) t = t * lerp(vec3(1), adapt, .6f); }
  if (grassStep <= 0 && litter > 0) grassStep = -1;
  // кристаллы месторождений
  for (int v = 0; v < 3; v++) {
    MeshData solid, glow; float hh; alienPlant(2, desc.seed + 900 + v, {1, 1, 1}, {1, 1, 1}, solid, glow, hh);
    mg::append(solid, glow, mat4()); for (auto& vv : solid.v) { vv.col[0] = vv.col[1] = vv.col[2] = vv.col[3] = 255; }
    crystal[v] = upload(solid);
  }
}

void Planet::scatterChunk(Chunk& c) const {
  c.scatter.clear();
  const float cs = SPAN, x0 = c.cx * cs, z0 = c.cz * cs;
  // вдали от начала леса сменяются полянами
  float thick = lerpf(1.f, clampf(1 + fbm2((x0 + 64) / 520, (z0 + 64) / 520, 2, desc.seed + 45) * 1.6f, .15f, 1.8f), sstep(400.f, 1200.f, std::sqrt(x0 * x0 + z0 * z0)));
  for (size_t s = 0; s < species.size(); s++) {
    const Rule& q = rules[s]; if (q.density <= 0) continue;
    Rng r(mix(desc.seed + (uint32_t)s * 131u, c.cx, c.cz));
    float want = q.density * cs * cs / 10000.f * (species[s].trunk > 0 ? thick : 1.f); int n = (int)want + (r.f() < want - (int)want ? 1 : 0);
    for (int k = 0; k < n; k++) {
      float x = x0 + r.f() * cs, z = z0 + r.f() * cs;
      float yaw = r.range(0, TAU), sc = lerpf(q.sMin, q.sMax, r.f() * r.f()), var = r.f(), pick = r.f();
      float y = localHeight(c, x, z);
      if (water && y < waterLevel + .25f) continue;
      float dl = (x - landing.x) * (x - landing.x) + (z - landing.z) * (z - landing.z);
      float clear = species[s].view > 200 ? 26.f : species[s].shadow ? 12.f : 6.f; if (dl < clear * clear) continue;
      float m = nodes(c.moist, x, z, c.cx, c.cz); if (m < q.mMin || m > q.mMax) continue;
      if (q.slope < 1 && localNormal(c, x, z).y < q.slope) continue;
      // куртины: растения растут группами там, где плодороднее
      if (q.density > 6 && desc.life > .05f) { float clump = vnoise2(x / 23, z / 23, desc.seed + (uint32_t)s * 7) + nodes(c.fert, x, z, c.cx, c.cz) * .5f; if (pick > sstep(.3f, .9f, clump)) continue; }
      Inst in; in.p = {x, y, z}; in.yaw = yaw; in.scale = sc; in.tilt = 0; in.species = (uint16_t)s; in.variant = (uint16_t)(var * species[s].nvars);
      c.scatter.push_back(in);
    }
  }
}

// залежи в дальних краях: каждый кусок решает за себя, поэтому при возвращении они на тех же местах
// железо и полимер нужны чаще всего: их залежей больше и они крупнее
static bool commonRes(int res) { return res == R_IRON || res == R_POLYMER; }
static float depositAmount(int res, float ab) { return res == R_IRON ? 12.f + ab * 12 : commonRes(res) ? 9.f + ab * 10 : 5.f + ab * 7; }

void Planet::depositsChunk(Chunk& c) const {
  c.found.clear();
  float mx_ = (c.cx + .5f) * SPAN, mz = (c.cz + .5f) * SPAN;
  if ((mx_ - landing.x) * (mx_ - landing.x) + (mz - landing.z) * (mz - landing.z) < 560.f * 560.f) return;
  if (std::abs(c.cx) >= 2048 || std::abs(c.cz) >= 2048) return;
  for (int res = 0; res < R_COUNT; res++) {
    float ab = desc.res[res]; if (ab <= 0) continue;
    Rng r(mix(desc.seed + 77u + (uint32_t)res * 911u, c.cx, c.cz));
    if (r.f() > (res == R_IRON ? .75f + ab * .25f : commonRes(res) ? .45f + ab * .35f : .12f + ab * .22f)) continue;
    float x = (c.cx + r.range(.1f, .9f)) * SPAN, z = (c.cz + r.range(.1f, .9f)) * SPAN, y = localHeight(c, x, z);
    if ((water && y < waterLevel + .5f) || localNormal(c, x, z).y < .72f) continue;
    int id = FAR_ID | (c.cx + 2048) << 17 | (c.cz + 2048) << 5 | res;
    c.found.push_back({{x, y, z}, res, depositAmount(res, ab), r.range(0, TAU), r.range(.8f, 1.3f), id});
  }
}

void Planet::placeDeposits() {
  deposits.clear(); Rng r(desc.seed ^ 0xD0D0);
  for (int res = 0; res < R_COUNT; res++) {
    float ab = desc.res[res]; if (ab <= 0) continue;
    int n = (3 + (int)(ab * 9)) * (res == R_IRON ? 12 : commonRes(res) ? 8 : 4) / 2, placed = 0, close = res == R_IRON ? 14 : commonRes(res) ? 9 : 4;
    for (int it = 0; it < 500 && placed < n; it++) {
      // первые — в нескольких десятках метров от корабля, остальные дальше
      float d = placed < close ? r.range(18, 75) : r.range(50, 480), a = r.range(0, TAU);
      float x = landing.x + std::cos(a) * d, z = landing.z + std::sin(a) * d;
      float y = height(x, z); if (water && y < waterLevel + .5f) continue; if (normal(x, z).y < .72f) continue;
      deposits.push_back({{x, y, z}, res, depositAmount(res, ab), r.range(0, TAU), r.range(.8f, 1.3f), 4096 + res * 128 + placed}); placed++;
    }
  }
}

// ---------------- трава ----------------
void Planet::drawGrass(Frame& f) {
  bool grass = grassStep > 0 && !grassVars[0].empty() && !grassVars[1].empty();
  if (!grass && litter <= 0) return;
  if (litter > 0 && (grassVars[6].empty() || grassVars[7].empty())) return;
  vec3 eye = f.cam.pos; const float CELLG = 12;
  float radius = 20 + 18 * detail, step = (grass ? grassStep : 1.f) / std::sqrt(std::max(detail, .3f));
  if (eye.y - height(eye.x, eye.z) > radius) return;
  if (tufts.size() > 400) tufts.clear();
  int n = (int)std::ceil(radius / CELLG), cx = (int)std::floor(eye.x / CELLG), cz = (int)std::floor(eye.z / CELLG);
  int per = (int)std::ceil(CELLG / step);
  for (int j = cz - n; j <= cz + n; j++) for (int i = cx - n; i <= cx + n; i++) {
    float x0 = i * CELLG, z0 = j * CELLG;
    float dx = std::max(0.f, std::max(x0 - eye.x, eye.x - x0 - CELLG)), dz = std::max(0.f, std::max(z0 - eye.z, eye.z - z0 - CELLG));
    if (dx * dx + dz * dz > radius * radius) continue;
      uint64_t id = key(i, j);
    auto it = tufts.find(id);
    if (it == tufts.end()) {
      it = tufts.emplace(id, std::vector<Tuft>()).first; auto& t = it->second; Rng r((uint64_t)desc.seed * 977u + id);
      if (litter > 0) {
        Rng q((uint64_t)desc.seed * 613u + id); int lp = 11;
        for (int b = 0; b < lp; b++) for (int a = 0; a < lp; a++) {
          float x = x0 + (a + q.f()) * CELLG / lp, z = z0 + (b + q.f()) * CELLG / lp, yaw = q.range(0, TAU), pick = q.f(), s1 = q.f(), var = q.f(), rank = q.f();
          float clump = vnoise2(x / 5.5f, z / 5.5f, desc.seed + 90);
          if (pick > litter * sstep(.2f, .75f, clump) * 1.6f) continue;
          float y = height(x, z); if (water && y < waterLevel + .1f) continue;
          vec3 nn = normal(x, z); if (nn.y < .8f) continue;
          Tuft u; u.set = rank < litterTwigs ? 7 : 6; u.tone = 0; u.variant = grassVars[u.set][std::min((size_t)(var * grassVars[u.set].size()), grassVars[u.set].size() - 1)];
          u.size = u.set == 7 ? .25f + .35f * s1 : .7f + 3.6f * s1 * s1 * s1;
          u.p = {x, y - .008f * u.size, z}; u.M = translate(u.p) * rotY(yaw); u.rank = q.f();
          t.push_back(u);
        }
      }
      if (grass) for (int b = 0; b < per; b++) for (int a = 0; a < per; a++) {
        float x = x0 + (a + r.f()) * CELLG / per, z = z0 + (b + r.f()) * CELLG / per;
        float yaw = r.range(0, TAU), sc = r.range(.75f, 1.35f), pick = r.f(), var = r.f(), tone = r.f();
        float y = height(x, z); if (water && y < waterLevel + .35f) continue;
        vec3 nn = normal(x, z); if (nn.y < .84f) continue;
        float m = moisture(x, z), thr = desc.biome == B_STEPPE ? .06f : desc.biome == B_DESERT || desc.biome == B_ICE ? -1.f : .2f;
        if (m < thr + (pick - .5f) * .2f) continue;
        if ((desc.biome == B_DESERT || desc.biome == B_ICE) && vnoise2(x / 9, z / 9, desc.seed + 61) < .62f) continue;
        float patch = fbm2(x / 13, z / 13, 3, desc.seed + 60); if (patch < -.3f + (pick - .5f) * .2f) continue;
        float dl = (x - ship.x) * (x - ship.x) + (z - ship.z) * (z - ship.z); if (dl < 62) continue;   // под кораблём трава примята
        Tuft u; u.set = vnoise2(x / 6, z / 6, desc.seed + 71) > .56f ? 1 : 0;
        u.tone = vnoise2(x / 17, z / 17, desc.seed + 72) > .62f ? 2 : vnoise2(x / 5, z / 5, desc.seed + 73) > .55f ? 1 : 0;
        float bloom = vnoise2(x / 8, z / 8, desc.seed + 80) * .7f + vnoise2(x / 2.6f, z / 2.6f, desc.seed + 81) * .3f;
        bool flower = bloom > .58f && r.f() < flowers * sstep(.58f, .7f, bloom) + .04f;
        if (flower) { int kind = 2 + std::min(3, (int)(vnoise2(x / 19, z / 19, desc.seed + 82) * 5.2f) % 4); if (grassVars[kind].empty()) flower = false; else u.set = (uint8_t)kind; }
        u.variant = grassVars[u.set][std::min((size_t)(var * grassVars[u.set].size()), grassVars[u.set].size() - 1)];
        u.p = {x, y - .015f, z};
        u.size = flower ? sc * (u.set == 5 || u.set == 3 ? 1.3f : u.set == 4 ? 2.2f : 2.4f) : sc * grassSize * (.75f + .45f * saturate(patch + m * .5f)) * (u.set ? .85f : 1.f) * (.9f + .2f * tone);
        // кустик наклоняется по склону
        vec3 ax = cross(vec3(0, 1, 0), nn); float len = length(ax);
        mat4 tilt;
        if (len > 1e-3f) {
          ax = ax * (1 / len); float cs = std::max(-1.f, std::min(1.f, nn.y)), sn = len, k = 1 - cs;
          tilt.m[0] = cs + ax.x * ax.x * k; tilt.m[1] = ax.y * ax.x * k + ax.z * sn; tilt.m[2] = ax.z * ax.x * k - ax.y * sn;
          tilt.m[4] = ax.x * ax.y * k - ax.z * sn; tilt.m[5] = cs + ax.y * ax.y * k; tilt.m[6] = ax.z * ax.y * k + ax.x * sn;
          tilt.m[8] = ax.x * ax.z * k + ax.y * sn; tilt.m[9] = ax.y * ax.z * k - ax.x * sn; tilt.m[10] = cs + ax.z * ax.z * k;
        }
        u.M = translate(u.p) * tilt * rotY(yaw); u.rank = r.f();
        t.push_back(u);
      }
    }
    for (const Tuft& u : it->second) {
      float ddx = u.p.x - eye.x, ddz = u.p.z - eye.z, d2 = ddx * ddx + ddz * ddz; if (d2 > radius * radius) continue;
      float d = std::sqrt(d2), keep = clampf(1 - (d - 9) / 22, .2f, 1); if (u.rank > keep) continue;   // чем дальше, тем реже и крупнее
      float fade = sstep(radius, radius * .72f, d) * sstep(0.f, .12f, keep - u.rank + (keep >= 1 ? 1.f : 0.f)); if (fade <= .03f) continue;
      f.addModel(grassModel[u.set], u.variant, u.M * scale(vec3(u.size * fade * (1 + (1 - keep) * .55f))), u.set >= 6 ? litterTint : u.set >= 2 ? flowerTint : grassTint[u.tone] * seasonTint(), u.set >= 6 ? 6.f : 3.2f, false);
    }
  }
}

// ковёр: латки 1.1 м из изогнутых травинок; вдали травинок меньше, но они шире
static MeshData swardPatch(int lod, uint32_t seed) {
  static const int count[] = {300, 95, 34}; static const float wide[] = {.0052f, .0125f, .030f}; static const int segs[] = {3, 2, 1};
  MeshData m; Rng r(seed); int sg = segs[lod];
  for (int k = 0; k < count[lod]; k++) {
    float x = r.range(-.62f, .62f), z = r.range(-.62f, .62f), a = r.range(0, TAU), h = .05f + .15f * std::pow(r.f(), 1.4f) + .10f * vnoise2(x * 3 + seed, z * 3, 5), lean = r.range(.15f, .8f) * h, w = wide[lod] * r.range(.7f, 1.35f), tone = r.range(.72f, 1.12f), dry = r.chance(.12f) ? r.range(.3f, 1.f) : 0;
    vec3 d{std::cos(a), 0, std::sin(a)}, sd{-d.z, 0, d.x}; uint32_t base = (uint32_t)m.v.size(); vec3 nn = normalize(vec3(d.x * -.35f, 1.f, d.z * -.35f));
    for (int j = 0; j <= sg; j++) {
      float u = (float)j / sg; vec3 c = vec3(x, 0, z) + d * (lean * u * u) + vec3(0, h * (u - .18f * u * u), 0); float ww = w * (j == sg ? .06f : 1 - .45f * u), sh = (.34f + .72f * u) * tone;
      for (int s = -1; s <= 1; s += 2) { Vertex v; v.px = c.x + sd.x * ww * s; v.py = c.y; v.pz = c.z + sd.z * ww * s; v.nx = nn.x + sd.x * .25f * s; v.ny = nn.y; v.nz = nn.z + sd.z * .25f * s; v.col[0] = (uint8_t)(255 * saturate(sh * (.86f + .3f * dry))); v.col[1] = (uint8_t)(255 * saturate(sh * (.92f - .16f * dry))); v.col[2] = (uint8_t)(255 * saturate(sh * (.8f - .1f * dry))); v.col[3] = (uint8_t)(255 * u * u); m.v.push_back(v); }
    }
    for (uint32_t j = 0; j < (uint32_t)sg; j++) { uint32_t q = base + j * 2; m.i.insert(m.i.end(), {q, q + 1, q + 3, q, q + 3, q + 2}); }
  }
  mg::finish(m); return m;
}
void Planet::drawSward(Frame& f) {
  bool lawn = desc.life > .05f && (desc.biome == B_FOREST || desc.biome == B_OCEAN || desc.biome == B_STEPPE || desc.biome == B_TOXIC); if (!lawn) return;
  vec3 eye = f.cam.pos, camDir{-f.cam.view(2, 0), -f.cam.view(2, 1), -f.cam.view(2, 2)}; const float CELLG = 11; const int per = 11; float radius = 16 + 30 * detail; if (eye.y - height(eye.x, eye.z) > radius) return;
  if (!swardMesh[0][0]) for (int l = 0; l < 3; l++) for (int v = 0; v < 3; v++) { MeshData m = swardPatch(l, (uint32_t)(v * 7 + 3)); swardMesh[l][v] = upload(m); }
  if (swards.size() > 260) swards.clear();
  int n = (int)std::ceil(radius / CELLG), cx = (int)std::floor(eye.x / CELLG), cz = (int)std::floor(eye.z / CELLG);
  float thr = desc.biome == B_STEPPE ? .04f : .16f; vec3 st = seasonTint(); float swardH = desc.biome == B_STEPPE ? 1.5f : 1.15f;
  rnd::Material mat; mat.flags = 8 | 32 | 64; mat.wind = .07f; mat.rough = .62f; mat.doubleSided = true; if (f.snow) mat.flags |= 512;
  for (int j = cz - n; j <= cz + n; j++) for (int i = cx - n; i <= cx + n; i++) {
    float x0 = i * CELLG, z0 = j * CELLG, dx = std::max(0.f, std::max(x0 - eye.x, eye.x - x0 - CELLG)), dz = std::max(0.f, std::max(z0 - eye.z, eye.z - z0 - CELLG));
    if (dx * dx + dz * dz > radius * radius) continue;
    uint64_t id = key(i, j); auto it = swards.find(id);
    if (it == swards.end()) {
      it = swards.emplace(id, std::vector<Sward>()).first; Rng r((uint64_t)desc.seed * 1319u + id);
      for (int b = 0; b < per; b++) for (int a = 0; a < per; a++) {
        float x = x0 + (a + r.range(.3f, .7f)) * CELLG / per, z = z0 + (b + r.range(.3f, .7f)) * CELLG / per, yaw = r.range(0, TAU), rank = r.f(), jit = r.range(.8f, 1.2f); uint8_t var = (uint8_t)r.irange(0, 2);
        float y = height(x, z); if (water && y < waterLevel + .3f) continue;
        vec3 nn = normal(x, z); float m = moisture(x, z), fit = sstep(.80f, .90f, nn.y) * sstep(thr - .05f, thr + .10f, m) * sstep(-.55f, -.1f, fbm2(x / 13, z / 13, 3, desc.seed + 60)); if (fit < .15f) continue;
        float dl = (x - ship.x) * (x - ship.x) + (z - ship.z) * (z - ship.z); if (dl < 62) continue;
        // стоит по склону
        vec3 ex = normalize(cross(nn, vec3(std::sin(yaw), 0, std::cos(yaw)))), ez = cross(ex, nn); mat4 M; for (int k = 0; k < 3; k++) { M(k, 0) = ex[k]; M(k, 1) = nn[k]; M(k, 2) = ez[k]; } M(0, 3) = x; M(1, 3) = y - .02f; M(2, 3) = z;
        float tone = vnoise2(x / 17, z / 17, desc.seed + 72), pale = vnoise2(x / 5, z / 5, desc.seed + 73); vec3 t = lerp(vec3(.82f, .95f, .85f), vec3(1.35f, 1.12f, .75f), sstep(.45f, .8f, tone)) * (.86f + .3f * pale);
        it->second.push_back({vec3(x, y, z), M, rank, (.45f + .75f * fit) * jit * (.8f + .5f * vnoise2(x / 7, z / 7, desc.seed + 75)), var, t});
      }
    }
    for (const Sward& u : it->second) {
      float ddx = u.p.x - eye.x, ddz = u.p.z - eye.z, d2 = ddx * ddx + ddz * ddz; if (d2 > radius * radius) continue;
      vec3 to = u.p - eye; if (d2 > 9 && dot(to, camDir) < -1.5f) continue;
      float d = std::sqrt(d2), fade = sstep(radius, radius * .7f, d); if (fade < .05f) continue;
      int l = d < 7 ? 0 : d < 20 ? 1 : 2; mat.albedo = vec4(swardCol * u.tint * st, 1);
      f.add(swardMesh[l][u.var].get(), u.M * scale(vec3(1, u.size * swardH * fade, 1)), mat, false);
    }
  }
}

// ---------------- рисование ----------------
void Planet::draw(Frame& f, float time) {
  vec3 eye = f.cam.pos; float cs = SPAN;
  stream(eye);
  f.snow = tempNow() < -5;
  if (desc.biome == B_FOREST || desc.biome == B_OCEAN || desc.biome == B_STEPPE) {   // земля тоже живёт по временам года
    auto pk = [](vec3 c) { return (float)((int)(saturate(c.x) * 255 + .5f) + 256 * (int)(saturate(c.y) * 255 + .5f) + 65536 * (int)(saturate(c.z) * 255 + .5f)); };
    vec3 st = seasonTint();
    for (rnd::Material* m : {&terrainMat, &farMat}) { m->emission.x = pk(tintA * st); m->normalScale = pk(tintD * st); }
  }
  for (int cj = drawZ - VIEW; cj <= drawZ + VIEW; cj++) for (int ci = drawX - VIEW; ci <= drawX + VIEW; ci++) {
    const Chunk* found = chunkAt(ci, cj); if (!found || !found->lod[0]) continue;
    const Chunk& ch = *found;
    float x0 = ci * cs, z0 = cj * cs;
    float dx = std::max(0.f, std::max(x0 - eye.x, eye.x - x0 - cs)), dz = std::max(0.f, std::max(z0 - eye.z, eye.z - z0 - cs));
    float d = std::sqrt(dx * dx + dz * dz);
    int l = d < 110 ? 0 : d < 300 ? 1 : d < 700 ? 2 : 3;
    f.add(ch.lod[l].get(), mat4(), terrainMat, d < 420);
    // растения и камни
    for (const Inst& in : ch.scatter) {
      Species& s = species[in.species];
      float view = s.view * (in.scale > 1.6f && s.kind == 0 ? in.scale * .7f : 1.f);
      if (d > view) continue;
      vec3 to = in.p - eye; float dist2 = dot(to, to); if (dist2 > view * view) continue;
      float dist = std::sqrt(dist2);
      mat4 M = instMatrix(in);
      if (s.kind == 0) f.addModel(s.model, in.variant, M, s.living ? s.tint * seasonTint() : s.tint, 1, s.shadow, nullptr, s.leafTint);
      else for (int part = 0; part < 2; part++) if (s.mesh[in.variant][part]) f.add(s.mesh[in.variant][part].get(), M, s.mat[part], dist < 90);
    }
  }
  // срубленные деревья: валятся от удара и исчезают
  for (size_t k = 0; k < falling.size();) {
    Falling& q = falling[k]; if (q.start < 0) q.start = time;
    float t = time - q.start; if (t > 2.6f) { falling.erase(falling.begin() + (long)k); continue; }
    const Species& s = species[q.in.species];
    float a = 1.5f * std::min(1.f, t * t / 2.2f);
    mat4 M = translate(q.in.p) * rotY(q.dir) * rotX(a) * rotY(-q.dir) * translate(q.in.p * -1.f) * instMatrix(q.in);
    if (s.kind == 0 && s.model) f.addModel(s.model, q.in.variant, M, s.living ? s.tint * seasonTint() : s.tint, 1, s.shadow, nullptr, s.leafTint);
    k++;
  }
  drawSward(f); drawGrass(f);
  f.snow = false;
  drawMarks(f, time);
  if (farRing) f.add(farRing.get(), mat4(), farMat, false);
  if (plane) {
    rnd::Material m = waterMat;
    if (lava) m.uv = {1, 1, std::fmod(time * .006f, 1.f), std::fmod(time * .004f, 1.f)};
    // водная гладь переезжает за игроком шагом, кратным плиткам текстур
    mat4 W = translate(vec3(std::floor(eye.x / 192) * 192, 0, std::floor(eye.z / 192) * 192));
    rnd::Draw& d = f.add(plane.get(), W, m, false); d.prevM = W;
  }
  if (lava) {   // зарево над ближними озёрами лавы
    int n = 0;
    for (int j = -3; j <= 3 && n < 12; j++) for (int i = -3; i <= 3 && n < 12; i++) {
      float x = std::floor(eye.x / 26) * 26 + i * 26.f, z = std::floor(eye.z / 26) * 26 + j * 26.f;
      if (height(x, z) < waterLevel - .4f) { f.light({x, waterLevel + 2.5f, z}, {1.f, .34f, .06f}, 40 * (.8f + .2f * std::sin(time * 1.7f + x)), 30, false, 700 + (uint64_t)((i + 3) * 7 + j + 3)); n++; }
    }
  }
  // месторождения
  const assets::Model* rock = assets::model("moon_rock_b");
  const assets::Model* stump = assets::model("stump");
  for (const Deposit& dp : deposits) {
    if (dp.amount <= 0) continue;
    vec3 to = dp.pos - eye; float dist = length(to); if (dist > 260) continue;
    float sc = dp.scale * (.45f + .55f * std::min(dp.amount / 3.f, 1.f));
    mat4 M = translate(dp.pos) * rotY(dp.yaw) * scale(vec3(sc));
    if (dp.res == R_CARBON) { f.addModel(stump, 0, M, {.12f, .1f, .09f}); continue; }
    vec3 col = srgbToLin(resColor(dp.res));
    bool crystals = dp.res == R_ICE || dp.res == R_DEUTERIUM || dp.res == R_SILICON || dp.res == R_URANIUM || dp.res == R_POLYMER;
    if (crystals) {
      rnd::Material m; m.flags = 8; m.albedo = vec4(col, 1); m.rough = dp.res == R_POLYMER ? .3f : .08f; m.metal = dp.res == R_SILICON ? .6f : .1f;
      float glow = dp.res == R_DEUTERIUM ? 1.6f : dp.res == R_URANIUM ? 1.4f : dp.res == R_ICE ? .12f : .06f;
      m.emission = col * glow;
      f.add(crystal[dp.id % 3].get(), translate(dp.pos) * rotY(dp.yaw) * scale(vec3(sc * .75f)), m);
    } else {
      rnd::Material m; m.flags = 8; m.albedo = vec4(col * 1.3f, 1); m.metal = .85f; m.rough = .34f;
      if (rock && !rock->vars.empty()) for (int k = 0; k < 3; k++) {
        float a = dp.yaw + k * 2.1f;
        mat4 K = translate(dp.pos + vec3(std::cos(a) * .38f * k * .7f, -.03f, std::sin(a) * .38f * k * .7f)) * rotY(a) * scale(vec3(sc * (7.f - k * 1.8f)));
        const rnd::Material base = rock->vars[0].parts[0].mat; rnd::Material mm = base; mm.albedo = vec4(col * 2.2f, 1); mm.metal = .7f; mm.rough = .5f; mm.tORM = 0;
        f.addModel(rock, 0, K, {1, 1, 1}, 1, true, &mm);
      }
    }
    if (dist < 40) f.light(dp.pos + vec3(0, .9f, 0), col, dp.res == R_DEUTERIUM || dp.res == R_URANIUM ? 2.2f : .5f, 4);
  }
}

void Planet::collide(vec3& p, float radius) const {
  collideMarks(p, radius);
  int cx = (int)std::floor(p.x / SPAN), cz = (int)std::floor(p.z / SPAN);
  for (int j = cz - 1; j <= cz + 1; j++) for (int i = cx - 1; i <= cx + 1; i++) {
    const Chunk* c = chunkAt(i, j); if (!c) continue;
    for (const Inst& in : c->scatter) {
      const Species& s = species[in.species]; float r = 0;
      if (s.trunk > 0) r = s.trunk * in.scale;
      else if (s.kind == 0 && s.shadow && s.model && !s.model->vars.empty()) {
        const AABB& b = s.model->vars[in.variant % s.model->vars.size()].box;
        float hx = (b.hi.x - b.lo.x) * in.scale, hz = (b.hi.z - b.lo.z) * in.scale, hh = (b.hi.y - b.lo.y) * in.scale;
        if (hh > .9f && std::max(hx, hz) > .5f) r = std::min(hx, hz) * (hh > 3 && hx < 2 ? .15f : .38f);
      }
      if (r <= 0) continue;
      float dx = p.x - in.p.x, dz = p.z - in.p.z, d = std::sqrt(dx * dx + dz * dz), m = r + radius;
      if (d < m && d > 1e-3f) { p.x += dx / d * (m - d); p.z += dz / d * (m - d); }
    }
  }
}

// ---------------- небо ----------------
void Planet::sky(Frame& f, float dayT, float time, float altitude) {
  rnd::Env& e = f.env; rnd::Sun& sun = f.sun;
  float a = (dayT - .25f) * TAU;   // 0.25 — восход
  vec3 sd = normalize(vec3(std::cos(a) * .9f, std::sin(a) * .82f, std::cos(a) * .25f - .42f));
  float day = sstep(-.12f, .22f, sd.y), low = 1 - sstep(.02f, .42f, sd.y);
  float thick = sstep(.01f, .3f, desc.pressure);
  if (desc.biome == B_VOLCANIC) thick = std::max(thick, .6f);   // пепел в воздухе
  float air = 1 - .85f * sstep(250.f, 620.f, altitude);   // набирая высоту, выходим из воздуха: небо темнеет, проступают звёзды
  float clouded = thick; thick *= air;
  vec3 zen{.24f, .44f, .76f}, hor{.70f, .80f, .92f}, sunset{1.f, .50f, .24f};
  if (desc.co2 > .3f) { zen = {.42f, .33f, .30f}; hor = {.84f, .64f, .44f}; sunset = {.38f, .50f, .72f}; }
  else if (desc.ch4 > .08f) { zen = {.14f, .30f, .33f}; hor = {.72f, .60f, .38f}; sunset = {.90f, .42f, .18f}; }
  if (desc.biome == B_TOXIC) { zen = {.24f, .22f, .36f}; hor = {.72f, .72f, .30f}; sunset = {.90f, .36f, .42f}; }
  if (desc.biome == B_VOLCANIC) { zen = {.14f, .08f, .08f}; hor = {.56f, .24f, .12f}; sunset = {.95f, .28f, .08f}; }
  if (desc.biome == B_ICE) { zen = {.20f, .36f, .62f}; hor = {.76f, .84f, .93f}; sunset = {.95f, .62f, .55f}; }
  if (sys.distLy >= .01f) {   // у каждой атмосферы свой оттенок: примеси и пыль
    Rng v(desc.seed ^ 0x5C1E5u); vec3 h = hsv(v.f(), v.range(.45f, .8f), 1.f); float k = v.range(.15f, .65f);
    auto tint = [&](vec3 c) { vec3 t = c * h; float l = dot(c, vec3(.3f, .59f, .11f)), lt = dot(t, vec3(.3f, .59f, .11f)); return lerp(c, t * (l / std::max(lt, .05f)), k); };
    zen = tint(zen); hor = tint(hor); sunset = tint(sunset);
  }
  vec3 night{.010f, .014f, .030f};
  vec3 h2 = lerp(hor, sunset, low * sstep(-.18f, .1f, sd.y) * .85f);
  e.bg = 1;
  e.skyTop = lerp({.0015f, .002f, .004f}, lerp(night, zen, day), thick);
  e.skyHor = lerp({.006f, .007f, .012f}, lerp(night * 2.2f, h2, day), thick);
  e.groundHor = e.skyHor * .8f; e.groundBot = e.skyHor * .22f; e.skyCurve = .12f; e.skyEnergy = 1;
  e.stars = 1.1f * saturate(1 - day * thick * 1.3f) * (1 - .9f * day * sstep(.15f, .5f, thick)); e.nebula = sys.nebula * .5f * (1 - thick * .5f); e.nebulaColor = sys.nebulaColor; e.nebulaSeed = (float)(sys.seed % 97); e.galaxyRot = sys.galaxyRot;
  vec3 sc = sys.starColor;
  vec3 warm = lerp(sc, sc * (desc.co2 > .3f ? vec3(.85f, .85f, 1.f) : vec3(1.f, .56f, .28f)), low * thick);
  sun.on = sd.y > -.06f; sun.dir = sd; sun.color = warm;
  float flux = clampf(std::pow(sys.lum / (desc.orbitAU * desc.orbitAU), .22f), .55f, 1.6f);
  sun.energy = 3.1f * flux * sstep(-.06f, .16f, sd.y) * (desc.biome == B_TOXIC ? .75f : desc.biome == B_VOLCANIC ? .6f : 1.f);
  sun.shadows = true; sun.maxDist = 220;
  e.ambEnergy = 1.75f; e.reflEnergy = 1;
  e.tonemap = 4; e.exposure = 1.0f + .2f * low; e.white = 6; e.autoExposure = false;
  e.glow = true; e.glowIntensity = .8f; e.ssao = true; e.ssaoRadius = 1.0f; e.ssaoIntensity = 1.5f; e.ssr = false;
  e.adjust = true; e.contrast = 1.05f; e.satur = 1.06f;
  e.ssil = false; e.contactShadows = true; e.vignette = .10f; e.sharpen = .4f; e.chromatic = .04f;
  float haze = desc.humidity * .00022f + (desc.biome == B_TOXIC ? .0022f : 0) + (desc.biome == B_DESERT ? .00045f : 0) + (desc.biome == B_VOLCANIC ? .0011f : 0) + (desc.biome == B_ICE ? .0005f : 0);
  e.fog = thick > .05f; e.fogDensity = (haze * .7f + .00009f) * thick * air;
  e.fogColor = lerp(e.skyHor, e.skyTop, .12f); e.fogHeight = water ? waterLevel : landing.y - 5; e.fogHeightDensity = desc.biome == B_TOXIC ? .08f : .045f; e.fogSunScatter = .35f * day;
  e.volumetric = thick > .3f && (desc.biome == B_FOREST || desc.biome == B_TOXIC || desc.biome == B_OCEAN);
  e.volDensity = desc.biome == B_TOXIC ? .014f : .0022f; e.volAnisotropy = .65f; e.volLength = 90; e.volIntensity = 1;
  e.clouds = clouded > .4f && desc.humidity > .08f && desc.biome != B_VOLCANIC;
  e.cloudCover = clampf(.26f + desc.humidity * .42f + fbm2(time / 900, 0, 2, desc.seed) * .12f, .1f, .8f);
  if (desc.biome == B_TOXIC) e.cloudCover = .62f;
  e.cloudDensity = .9f; e.cloudHeight = 1300; e.cloudThick = 1500; e.cloudWind = desc.wind * 2; e.cloudWindDir = desc.windDir; e.cloudShadows = true;
  e.windDir = desc.windDir; e.windStrength = clampf(desc.wind * .22f, 0, 2); e.windSpeed = clampf(.6f + desc.wind * .1f, .2f, 2.5f);
  // солнце крупнее и мельче — по звезде и расстоянию; у двойной звезды свет чуть окрашен вторым солнцем
  sun.angular = clampf(1.2f * sys.starSize / std::max(desc.orbitAU, .25f), .45f, 6.f);
  if (sys.compSize > 0) sun.color = lerp(sun.color, sun.color * sys.compColor * 1.25f, .16f);
  space::surfaceSky(e, sys, index, sd, time);
  // закат: лучи сквозь воздух и мягкое свечение
  float golden = low * sstep(-.06f, .06f, sd.y) * thick;
  e.fogSunScatter += .5f * golden; e.glowIntensity += .25f * golden; e.satur += .08f * golden;
  if (golden > .4f && desc.humidity > .2f && !e.volumetric) { e.volumetric = true; e.volDensity = .003f; }
  // погода
  float over = wx.overcast() * air;
  if (over > 0 || wx.cloud > 0) {
    auto grey = [&](vec3 c, vec3 to, float k) { float l = dot(c, vec3(.3f, .59f, .11f)); return lerp(c, to * (l * .85f), k); };
    vec3 dust = srgbToLin(desc.colA); dust = dust * (1.f / std::max(dot(dust, vec3(.3f, .59f, .11f)), .05f));
    float ds = wx.sand * air;
    e.skyTop = grey(grey(e.skyTop, {.9f, .95f, 1.05f}, over * .85f), dust, ds); e.skyHor = grey(grey(e.skyHor, {.92f, .96f, 1.04f}, over * .85f), dust, ds);
    e.groundHor = e.skyHor * .8f; e.groundBot = e.skyHor * .22f;
    e.fog = e.fog || over > .05f;
    e.fogDensity += wx.rain * .0016f + wx.snow * (desc.wind > 2 ? .012f : .004f) + wx.sand * .016f + wx.ash * .003f;
    e.fogColor = lerp(e.fogColor, e.skyHor, saturate(over * 1.5f)); e.fogHeightDensity *= 1 - .8f * saturate(over * 2);
    sun.energy *= 1 - .72f * over - .12f * wx.cloud; e.ambEnergy *= 1 - .18f * over;
    e.stars *= 1 - wx.cloud; e.aurora *= 1 - wx.cloud;
    if (desc.biome != B_VOLCANIC && wx.sand <= 0) { e.clouds = e.clouds || (wx.cloud > .25f && thick > .3f); e.cloudCover = lerpf(e.cloudCover, .88f, wx.cloud); e.cloudDensity += .6f * wx.cloud; }
    e.windStrength = clampf(e.windStrength + wx.storm + wx.sand * 1.2f + wx.snow * .5f, 0, 2.5f);
    e.volumetric = e.volumetric && over < .5f;
    e.contrast -= .03f * over; e.satur -= .12f * over;
  }
  if (wx.flash > 0) { e.ambEnergy *= 1 + 3.5f * wx.flash; e.skyEnergy *= 1 + 2.2f * wx.flash; e.exposure += .15f * wx.flash; }
  // низкое солнце: рассвет и закат не должны оставлять землю чёрной
  float lowSun = (1 - sstep(.08f, .45f, sd.y)) * sstep(-.1f, .08f, sd.y);
  e.ambEnergy *= 1 + 1.3f * lowSun; e.exposure += .35f * lowSun;
  // ночь не чёрная: землю подсвечивают луны и звёзды
  float dusk = 1 - sstep(-.16f, .12f, sd.y);
  if (dusk > 0) {
    vec3 shine{.10f, .14f, .26f}; float moon = .35f;
    for (int i = 0; i < e.nBodies; i++) { const rnd::Env::Body& b = e.bodies[i]; if (b.kind == 3 || b.dir.y < 0) continue; float k = std::min(b.radius * 9, 1.f); moon += k * .8f; shine = lerp(shine, b.colA * .3f + vec3(.04f, .07f, .14f), k * .5f); }
    moon = std::min(moon, 1.5f) * dusk;
    e.skyHor = lerp(e.skyHor, vec3(std::max(e.skyHor.x, shine.x * .3f), std::max(e.skyHor.y, shine.y * .3f), std::max(e.skyHor.z, shine.z * .3f)), thick);
    e.skyTop = lerp(e.skyTop, vec3(std::max(e.skyTop.x, shine.x * .07f), std::max(e.skyTop.y, shine.y * .08f), std::max(e.skyTop.z, shine.z * .11f)), thick);
    if (dusk > .6f) { e.ambSource = 1; e.ambColor = shine * (1.9f + moon * 1.0f); e.ambEnergy = .55f; }   // рассеянный свет неба
    else e.ambEnergy *= 1 + 2.5f * moon + 3.5f * dusk;
    e.exposure += .32f * dusk + .5f * dusk * (1 - dusk) * 2;   // сумерки: солнца уже нет, луна ещё не светит
    if (dusk > .1f) e.volumetric = false;   // иначе луч фонаря превращает ночь в белое молоко
    if (sd.y < -.06f) {   // луна: холодный направленный свет с тенями, чтобы читались холмы и звери
      sun.on = true; sun.dir = normalize(vec3(-sd.x * .5f + .25f, .75f, -sd.z * .5f + .3f)); sun.color = {.55f, .68f, 1.f}; sun.angular = .7f;
      sun.energy = (.42f + .2f * moon) * sstep(.06f, .2f, -sd.y) * (1 - .6f * wx.overcast()) * (desc.biome == B_VOLCANIC || desc.biome == B_TOXIC ? .7f : 1.f);
    }
    e.fogColor = lerp(e.fogColor, shine * .22f, dusk * .6f);
  }
}

void Planet::weather(Frame& f, float dt, vec3 eye) {
  float wa = desc.windDir * PI / 180; vec3 wind{std::cos(wa) * desc.wind, 0, std::sin(wa) * desc.wind};
  float floor = std::max(height(eye.x, eye.z), water ? waterLevel : -1000.f);
  auto box = [&](Particles& p, int amount, float life, float yoff, vec3 size) {
    p.e.amount = amount; p.e.lifetime = life; p.e.shape = 2; p.e.box = size; p.e.collide = true; p.e.floorY = floor; p.e.bounce = 0; p.e.friction = 1;
    return translate(eye + vec3(0, yoff, 0) - wind * (life * .3f));
  };
  if (wx.rain > .03f) {
    mat4 M = box(rain, 6500, .9f, 11, {36, 3, 36});
    rain.e.dir = {0, -1, 0}; rain.e.spread = .03f; rain.e.vmin = 13; rain.e.vmax = 17; rain.e.gravity = vec3(wind.x * (2 + 2 * wx.storm), -6, wind.z * (2 + 2 * wx.storm));
    float al = .15f + .25f * wx.rain; vec3 col = desc.biome == B_TOXIC ? vec3(.7f, .92f, .35f) : vec3(.75f, .82f, .92f);
    rain.e.mode = 1; rain.e.scale0 = rain.e.scale1 = .012f; rain.e.stretch = .035f; rain.e.col0 = vec4(col, al); rain.e.col1 = vec4(col, al * .7f); rain.e.emission = .25f; rain.e.lit = true; rain.e.softness = .1f;
    rain.tick(f, dt, M);
  } else rain.time += dt;
  if (wx.snow > .03f) {
    mat4 M = box(dust, 7000, 6, 7, {40, 6, 40});
    float gust = .25f + .9f * wx.snow * sstep(1.5f, 6.f, desc.wind);
    dust.e.dir = {0, -1, 0}; dust.e.spread = .6f; dust.e.vmin = .6f; dust.e.vmax = 1.4f; dust.e.gravity = vec3(wind.x * gust, -.2f, wind.z * gust); dust.e.turbulence = .8f + wx.snow; dust.e.turbScale = 2;
    dust.e.mode = 1; dust.e.scale0 = dust.e.scale1 = .016f; dust.e.sizeRand = .5f; dust.e.col0 = dust.e.col1 = {1, 1, 1, .35f + .5f * wx.snow}; dust.e.emission = .3f; dust.e.softness = .2f;
    dust.tick(f, dt, M);
  } else if (wx.sand > .03f) {
    mat4 M = box(dust, 2600, 4, 2.2f, {40, 5, 40});
    float sp = 6 + desc.wind + 8 * wx.sand;
    dust.e.dir = normalize(wind + vec3(.01f, 0, 0)); dust.e.spread = .25f; dust.e.vmin = sp * .7f; dust.e.vmax = sp * 1.3f; dust.e.gravity = {0, -.05f, 0}; dust.e.turbulence = 1.8f; dust.e.turbScale = 3;
    dust.e.mode = 1; dust.e.scale0 = .15f; dust.e.scale1 = 1.f; dust.e.col0 = vec4(srgbToLin(desc.colA), .06f + .14f * wx.sand); dust.e.col1 = vec4(srgbToLin(desc.colA), 0); dust.e.emission = 0; dust.e.softness = .8f;
    dust.tick(f, dt, M);
  }
  if (desc.biome == B_VOLCANIC) {
    mat4 M = box(ash, 1800, 7, 5, {44, 8, 44});
    ash.e.dir = {0, 1, 0}; ash.e.spread = 2.8f; ash.e.vmin = .1f; ash.e.vmax = .8f; ash.e.gravity = {0, .12f, 0}; ash.e.turbulence = 1.4f; ash.e.turbScale = 2.5f;
    ash.e.mode = 0; ash.e.scale0 = .018f; ash.e.scale1 = .006f; ash.e.col0 = {1.f, .42f, .08f, 1}; ash.e.col1 = {.8f, .1f, 0, 0}; ash.e.emission = 5; ash.e.collide = false;
    ash.tick(f, dt, M);
  }
  if ((desc.biome == B_TOXIC || desc.biome == B_FOREST) && desc.life > .5f) {
    mat4 M = box(fireflies, desc.biome == B_TOXIC ? 500 : 140, 8, 1.2f - eye.y + floor + 1, {30, 3, 30});
    fireflies.e.dir = {0, 1, 0}; fireflies.e.spread = 3.1f; fireflies.e.vmin = .05f; fireflies.e.vmax = .35f; fireflies.e.gravity = {0, 0, 0}; fireflies.e.turbulence = .6f; fireflies.e.turbScale = 1.5f;
    fireflies.e.mode = 0; fireflies.e.scale0 = .018f; fireflies.e.scale1 = .012f;
    vec4 c = desc.biome == B_TOXIC ? vec4{.7f, 1.f, .2f, .9f} : vec4{1.f, .9f, .5f, .6f};
    fireflies.e.col0 = c; fireflies.e.col1 = {c.x, c.y, c.z, 0}; fireflies.e.emission = desc.biome == B_TOXIC ? 3 : 1.2f; fireflies.e.collide = false;
    fireflies.tick(f, dt, M);
  }
}
