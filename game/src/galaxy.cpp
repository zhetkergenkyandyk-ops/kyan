#include "galaxy.h"
#include <cstdio>

const char* resName(int r) {
  static const char* n[] = {"Железо", "Медь", "Кремний", "Вольфрам", "Титан", "Лёд", "Дейтерий", "Углерод", "Полимер", "Свинец", "Уран", "Мясо", "Дерево", "Волокно", "Плоды", "Травы", "Шкуры", "Кость", "Железы"};
  return r >= 0 && r < R_COUNT ? n[r] : "?";
}
vec3 resColor(int r) {
  static const vec3 c[] = {{.55f, .36f, .28f}, {.85f, .45f, .25f}, {.62f, .66f, .72f}, {.42f, .45f, .52f}, {.75f, .76f, .80f}, {.65f, .85f, 1.f}, {.35f, .65f, 1.f}, {.12f, .11f, .10f}, {.55f, .80f, .35f}, {.36f, .38f, .46f}, {.45f, .95f, .25f}, {.8f, .25f, .2f}, {.55f, .38f, .2f}, {.75f, .72f, .45f}, {.85f, .2f, .45f}, {.3f, .75f, .35f}, {.66f, .48f, .3f}, {.9f, .86f, .74f}, {.7f, .9f, .3f}};
  return r >= 0 && r < R_COUNT ? c[r] : vec3(1);
}
const char* reliefName(int r) { static const char* n[] = {"", "каньоны", "столовые горы", "каменные столбы", "котловины и озёра", "кратерные поля", "гряды"}; return n[clampi(r, 0, 6)]; }
const char* themeName(int t) { static const char* n[] = {"", "грибные чащи", "кристальные поля", "исполинские деревья", "чужие краски", "каменные сады"}; return n[clampi(t, 0, 5)]; }
const char* biomeName(int b) {
  static const char* n[] = {"Лесной мир", "Пустыня", "Ледяной мир", "Вулканический мир", "Токсичные топи", "Безвоздушный камень", "Океанический мир", "Степь", "Газовый гигант"};
  return n[clampi(b, 0, 8)];
}

namespace galaxy {
uint32_t seed = 7;

static constexpr float CELL = 1.5f;   // св. лет на клетку галактики: соседние звёзды рядом
static uint32_t cellSeed(int gx, int gy) { return hashU(hashU((uint32_t)gx + 0x8000u) ^ (hashU((uint32_t)gy + 0x9000u) * 31u) ^ seed); }
bool hasStar(int gx, int gy) { return (cellSeed(gx, gy) & 0xFF) < 150; }
vec2 starPos(int gx, int gy) { uint32_t s = cellSeed(gx, gy); return {(gx + .15f + .7f * hash2(gx, gy, s)) * CELL, (gy + .15f + .7f * hash2(gy, gx, s ^ 77u)) * CELL}; }
float distance(int ax, int ay, int bx, int by) { vec2 a = starPos(ax, ay), b = starPos(bx, by); return length(a - b); }
std::vector<std::pair<int, int>> neighbours(int gx, int gy, float range) {
  std::vector<std::pair<int, int>> out; int r = (int)(range / CELL) + 2;
  for (int y = gy - r; y <= gy + r; y++) for (int x = gx - r; x <= gx + r; x++)
    if ((x != gx || y != gy) && hasStar(x, y) && distance(gx, gy, x, y) <= range) out.push_back({x, y});
  return out;
}
static int s_sx = 0, s_sy = 0;
void findStart(int& gx, int& gy) {
  for (int r = 0; r < 20; r++) for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) if (hasStar(x, y)) { gx = s_sx = x; gy = s_sy = y; return; }
  gx = gy = 0;
}

static std::string makeName(Rng& r) {
  static const char* a[] = {"Кер", "Вел", "Тар", "Ос", "Мир", "Дан", "Эл", "Сай", "Нор", "Ар", "Зен", "Кай", "Лум", "Ур", "Хал", "Орт"};
  static const char* b[] = {"а", "о", "и", "у", "е", "ан", "ор", "ис", "ум", "эт"};
  static const char* c[] = {"нис", "ра", "тон", "вия", "дор", "кс", "лла", "мед", "нта", "рион", "гард", "сет"};
  std::string s = a[r.irange(0, 15)]; if (r.chance(.6f)) s += b[r.irange(0, 9)]; s += c[r.irange(0, 11)]; return s;
}

enum Forced { F_NONE, F_FOREST, F_TOXIC, F_DESERT, F_ICE, F_GAS };

static void climate(PlanetDesc& p, const SystemDesc& s, Rng& r, int forced) {
  float Teq = 278.f * std::pow(s.lum, .25f) / std::sqrt(p.orbitAU);
  p.gravity = 9.81f * p.massE / (p.radiusE * p.radiusE);
  float atm = p.massE < .15f ? 0.f : std::pow(p.massE, 1.4f) * std::pow(10.f, r.range(-.9f, .45f));
  if (r.chance(.16f)) atm = 0;
  p.pressure = atm;
  p.volcanism = std::pow(r.f(), 2.2f) + (p.orbitAU < .5f * std::sqrt(s.lum) ? .25f : 0.f);
  float greenhouse = 30.f * std::sqrt(std::min(p.pressure, 4.f));
  p.tempC = Teq - 273.f + greenhouse - 12.f + r.range(-14, 14);
  p.water = (p.pressure > .08f && p.tempC > -60 && p.tempC < 75) ? std::pow(r.f(), 1.3f) * .85f : (r.chance(.4f) ? r.range(0, .3f) : 0.f);
  p.toxin = r.chance(.3f) ? r.range(.008f, .08f) : 0.f;
  if (forced == F_FOREST) { p.massE = 1; p.radiusE = 1; p.gravity = 9.4f; p.pressure = 1.02f; p.tempC = 17; p.water = .34f; p.toxin = 0; p.volcanism = .08f; }
  if (forced == F_TOXIC) { p.massE = .9f; p.radiusE = .98f; p.gravity = 9.0f; p.pressure = 1.7f; p.tempC = 34; p.water = .26f; p.toxin = .06f; p.volcanism = .35f; }
  if (forced == F_DESERT) { p.massE = .6f; p.radiusE = .86f; p.gravity = 8.0f; p.pressure = .55f; p.tempC = 41; p.water = .02f; p.toxin = 0; p.volcanism = .15f; }
  if (forced == F_ICE) { p.massE = .35f; p.radiusE = .72f; p.gravity = 6.1f; p.pressure = .25f; p.tempC = -64; p.water = .25f; p.toxin = 0; p.volcanism = .05f; }
  p.humidity = saturate(p.water * 1.35f * sstep(-10, 30, p.tempC) * std::min(p.pressure, 1.4f) + (p.water > .02f ? .05f : 0.f));
  if (p.water > .3f && p.tempC > -8 && p.tempC < 75) p.humidity = std::max(p.humidity, p.water * .6f);   // над большой водой воздух не бывает сухим
  p.radiation = clampf(s.lum / (p.orbitAU * p.orbitAU) * .12f / (.25f + p.pressure) / (.4f + p.massE) + p.volcanism * .1f, .02f, 6.f);
  p.wind = p.pressure > .01f ? r.range(1, 6) * (1 + (p.tempC > 30 ? .5f : 0.f)) / std::max(.6f, std::sqrt(p.pressure)) : 0.f;
  p.windDir = r.range(0, 360); p.dayHours = r.range(9, 60);

  bool liquid = p.water > .02f && p.tempC > -12 && p.tempC < 65;
  float lifeT = 1.f - saturate(std::fabs(p.tempC - 20) / 48.f);
  p.life = 0;
  if ((liquid || p.humidity > .1f) && p.radiation < 1.6f && p.pressure > .15f)
    p.life = saturate(lifeT * (.35f + p.humidity) * r.range(.7f, 1.4f) - p.radiation * .1f);
  if (p.life < .08f && p.pressure > .1f && r.chance(.2f)) p.life = r.range(.05f, .18f);   // экстремофилы
  if (forced == F_FOREST) p.life = .95f;
  if (forced == F_TOXIC) p.life = .7f;
  if (forced == F_DESERT) p.life = .14f;
  if (forced == F_ICE) p.life = .06f;

  // состав воздуха
  p.o2 = p.co2 = p.n2 = p.ch4 = 0;
  if (p.pressure > .005f) {
    if (p.life > .45f && p.toxin < .02f) { p.o2 = r.range(.16f, .26f); p.co2 = r.range(.0004f, .012f); }
    else if (p.life > .3f) { p.o2 = r.range(.04f, .14f); p.co2 = r.range(.02f, .2f); p.ch4 = r.range(0, .06f); }
    else if (p.tempC < -40) { p.ch4 = r.range(.02f, .2f); p.co2 = r.range(.05f, .3f); }
    else p.co2 = r.range(.4f, .96f);
    if (forced == F_FOREST) { p.o2 = .212f; p.co2 = .0006f; p.ch4 = 0; }
    if (forced == F_TOXIC) { p.o2 = .08f; p.co2 = .14f; p.ch4 = .05f; }
    p.n2 = std::max(0.f, 1 - p.o2 - p.co2 - p.ch4 - p.toxin);
  }

  // приспособившаяся жизнь: есть воздух и радиация не убивает — кто-то выживет и в мороз, и в жару
  if (p.pressure > .1f && p.radiation < 1.6f && p.tempC > -95 && p.tempC < 90) {
    Rng a(p.seed ^ 0xADA97); float least = a.range(.18f, .34f);
    if (forced == F_ICE) least = .32f;
    if (forced == F_DESERT) least = .24f;
    p.life = std::max(p.life, least);
  }

  // биом — следствие климата
  if (p.pressure < .03f) p.biome = B_BARREN;
  else if (p.volcanism > .72f && p.tempC > 25) p.biome = B_VOLCANIC;
  else if (p.tempC < -22) p.biome = B_ICE;
  else if (p.water > .58f && p.tempC < 60) p.biome = B_OCEAN;
  else if (p.toxin > .015f && p.humidity > .2f) p.biome = B_TOXIC;
  else if (p.humidity > .3f && p.tempC > 0 && p.tempC < 38 && p.life > .35f) p.biome = B_FOREST;
  else if (p.humidity < .14f) p.biome = B_DESERT;
  else p.biome = B_STEPPE;

  // почва
  Soil& so = p.soil;
  so.moisture = p.humidity; so.organic = saturate(p.life * p.humidity * 1.6f);
  so.ph = clampf(7.f + (p.biome == B_TOXIC ? -2.6f : p.biome == B_DESERT ? 1.3f : p.biome == B_VOLCANIC ? -1.4f : p.biome == B_FOREST ? -.6f : 0.f) + r.range(-.4f, .4f), 2.5f, 10.f);
  so.minerals = saturate(.35f + p.volcanism * .5f + r.range(-.15f, .25f));
  switch (p.biome) {
    case B_FOREST: so.name = so.organic > .5f ? "чернозём" : "бурая лесная"; break;
    case B_DESERT: so.name = p.tempC > 0 ? "песчаная, солонцеватая" : "сухой песок"; break;
    case B_ICE: so.name = "мерзлота"; break;
    case B_VOLCANIC: so.name = "вулканический пепел"; break;
    case B_TOXIC: so.name = "кислый торф"; break;
    case B_BARREN: so.name = "реголит"; so.ph = 7; break;
    case B_OCEAN: so.name = "песчаная, засоленная"; break;
    default: so.name = "суглинок"; break;
  }
}

static void resources(PlanetDesc& p, Rng& r, float rich) {
  auto set = [&](int i, float chance, float lo, float hi) { if (r.chance(chance)) p.res[i] = saturate(r.range(lo, hi) * rich); };
  p.res = {};
  set(R_IRON, .97f, .65f, 1.f); set(R_SILICON, .65f, .3f, .9f); set(R_COPPER, .5f, .25f, .7f);
  set(R_TITANIUM, p.biome == B_DESERT || p.biome == B_BARREN ? .65f : .2f, .2f, .6f);
  set(R_TUNGSTEN, p.biome == B_TOXIC || p.biome == B_VOLCANIC ? .8f : .06f, .2f, .55f);
  if (p.tempC < 2 || p.water > .05f) set(R_ICE, p.tempC < 0 ? .95f : .7f, .4f, 1.f);
  if (p.tempC < -20 || p.water > .5f) set(R_DEUTERIUM, .65f, .3f, .8f);
  if (p.life > .05f) { set(R_CARBON, .95f, .4f + p.life * .4f, 1.f); set(R_POLYMER, .95f, .6f, .7f + p.life * .5f); }
  else { set(R_CARBON, .25f, .15f, .4f); set(R_POLYMER, .35f, .3f, .55f); }
  set(R_LEAD, p.biome == B_BARREN || p.biome == B_VOLCANIC ? .5f : .15f, .2f, .5f);
  set(R_URANIUM, p.radiation > .7f || p.biome == B_VOLCANIC ? .5f : .06f, .15f, .45f);
  // руды везде с запасом: на любой твёрдой планете есть из чего строить
  auto least = [&](int i, float v) { p.res[i] = std::max(p.res[i], v); };
  least(R_IRON, .85f); least(R_SILICON, .45f); least(R_COPPER, .4f); least(R_TITANIUM, .18f); least(R_CARBON, .25f);
}

static void look(PlanetDesc& p, Rng& r) {
  switch (p.biome) {
    case B_FOREST: p.colA = {.20f, .36f, .14f}; p.colB = {.05f, .16f, .33f}; break;
    case B_OCEAN: p.colA = {.34f, .40f, .22f}; p.colB = {.03f, .13f, .36f}; break;
    case B_DESERT: p.colA = {.72f, .50f, .30f}; p.colB = {.45f, .24f, .14f}; break;
    case B_ICE: p.colA = {.86f, .91f, .96f}; p.colB = {.44f, .58f, .72f}; break;
    case B_VOLCANIC: p.colA = {.32f, .13f, .07f}; p.colB = {.08f, .06f, .06f}; break;
    case B_TOXIC: p.colA = {.52f, .55f, .16f}; p.colB = {.22f, .16f, .28f}; break;
    case B_STEPPE: p.colA = {.56f, .47f, .24f}; p.colB = {.22f, .28f, .18f}; break;
    case B_BARREN: p.colA = {.52f, .50f, .48f}; p.colB = {.24f, .23f, .23f}; break;
    default: {
      static const vec3 g[][2] = {{{.82f, .66f, .46f}, {.55f, .32f, .20f}}, {{.40f, .55f, .85f}, {.18f, .28f, .55f}}, {{.75f, .80f, .70f}, {.45f, .55f, .50f}}, {{.85f, .55f, .60f}, {.40f, .22f, .40f}}};
      int k = r.irange(0, 3); p.colA = g[k][0]; p.colB = g[k][1];
    }
  }
}

// упрощённая экосистема: растения растут по свету, влаге и почве, травоядные — по растениям, хищники — по травоядным
static void ecology(PlanetDesc& p) {
  float K = saturate(p.life * (.35f + p.soil.organic + p.humidity * .6f)) * 100.f;
  float V = K * .5f, H = K * .05f, P = K * .01f;
  if (p.life <= 0) { p.vegetation = p.herbivores = p.predators = 0; return; }
  for (int i = 0; i < 4000; i++) {
    float dt = .05f;
    float dV = .9f * V * (1 - V / std::max(K, .1f)) - .06f * V * H / (1 + V * .03f);
    float dH = .02f * V * H / (1 + V * .03f) - .18f * H - .08f * H * P / (1 + H * .05f);
    float dP = .022f * H * P / (1 + H * .05f) - .12f * P;
    V = std::max(.01f, V + dV * dt); H = std::max(.01f, H + dH * dt); P = std::max(.005f, P + dP * dt);
  }
  H = std::max(H, V * .14f); P = clampf(P, H * .08f, H * .22f);   // пирамида: хищников всегда меньше, чем добычи
  p.vegetation = V; p.herbivores = p.life > .1f ? H : 0; p.predators = p.life > .3f ? P : 0;
}

SystemDesc system(int gx, int gy) {
  SystemDesc s; s.gx = gx; s.gy = gy; s.seed = cellSeed(gx, gy);
  Rng r(s.seed);
  int sx, sy; findStart(sx, sy);
  bool start = gx == sx && gy == sy;
  s.distLy = distance(sx, sy, gx, gy); s.danger = saturate(s.distLy / 17.f);
  s.name = makeName(r);
  float roll = r.f();
  if (start) roll = .6f;
  if (roll < .25f) { s.starClass = "M, красный карлик"; s.starColor = {1.f, .64f, .42f}; s.lum = .12f; }
  else if (roll < .48f) { s.starClass = "K, оранжевый"; s.starColor = {1.f, .82f, .62f}; s.lum = .45f; }
  else if (roll < .78f) { s.starClass = "G, жёлтый"; s.starColor = {1.f, .95f, .87f}; s.lum = 1.f; }
  else if (roll < .93f) { s.starClass = "F, белый"; s.starColor = {.95f, .97f, 1.f}; s.lum = 2.2f; }
  else { s.starClass = "A, голубой"; s.starColor = {.76f, .84f, 1.f}; s.lum = 6.f; }
  {   // разные солнца: необычные звёзды и двойные системы (отдельный генератор — остальное в мире не меняется)
    Rng v(s.seed ^ 0x57A2u);
    float kind = v.f();
    s.starSize = .55f + .45f * std::pow(s.lum, .3f);
    if (!start) {
      if (kind < .07f) { s.starClass = "красный гигант"; s.starColor = {1.f, .48f, .26f}; s.starSize = v.range(2.6f, 4.f); }
      else if (kind < .12f) { s.starClass = "голубой гигант"; s.starColor = {.62f, .74f, 1.f}; s.starSize = v.range(1.8f, 2.6f); }
      else if (kind < .17f) { s.starClass = "белый карлик"; s.starColor = {.88f, .93f, 1.f}; s.starSize = .3f; }
    }
    if (start || v.chance(.24f)) {
      static const vec3 cols[] = {{1.f, .46f, .22f}, {1.f, .72f, .40f}, {.66f, .78f, 1.f}, {1.f, .93f, .80f}};
      int c = start ? 0 : v.irange(0, 3); s.compColor = cols[c]; s.compSize = start ? .55f : v.range(.35f, .9f);
      s.starClass += ", двойная";
    } else s.compSize = 0;
  }
  s.nebula = start ? .5f : r.range(0, 1); s.galaxyRot = r.range(0, TAU);
  s.nebulaColor = hsv(r.f(), r.range(.55f, .85f), r.range(.5f, .9f));
  float a = std::sqrt(s.lum) * r.range(.5f, .75f);
  if (start) {
    const int forced[] = {F_DESERT, F_FOREST, F_TOXIC, F_ICE, F_GAS};
    const float au[] = {.62f, .98f, 1.3f, 2.4f, 4.6f};
    for (int i = 0; i < 5; i++) {
      PlanetDesc p; p.seed = hashU(s.seed + 101u * (i + 1)); Rng pr(p.seed);
      p.orbitAU = au[i]; p.name = makeName(pr);
      if (forced[i] == F_GAS) { p.biome = B_GAS; p.massE = 110; p.radiusE = 9.4f; p.gravity = 12; p.tempC = -150; p.pressure = 100; p.rings = true; }
      else { p.massE = 1; p.radiusE = 1; climate(p, s, pr, forced[i]); resources(p, pr, 1.1f); }
      auto need = [&](int res, float v) { p.res[res] = std::max(p.res[res], v); };
      if (forced[i] == F_FOREST) { need(R_IRON, .95f); need(R_COPPER, .5f); need(R_CARBON, .9f); need(R_POLYMER, .95f); need(R_ICE, .6f); p.res[R_TUNGSTEN] = 0; }
      if (forced[i] == F_TOXIC) { need(R_TUNGSTEN, .6f); need(R_POLYMER, .95f); need(R_IRON, .7f); need(R_LEAD, .3f); }
      if (forced[i] == F_DESERT) { need(R_IRON, .85f); need(R_POLYMER, .6f); need(R_SILICON, .9f); need(R_TITANIUM, .5f); need(R_COPPER, .6f); need(R_URANIUM, .25f); }
      if (forced[i] == F_ICE) { need(R_ICE, 1.f); need(R_DEUTERIUM, .8f); need(R_IRON, .7f); need(R_POLYMER, .5f); }
      s.planets.push_back(p);
    }
    s.planets.back().name = "Колосс";
  } else {
    int n = r.irange(2, 6);
    for (int i = 0; i < n; i++) {
      PlanetDesc p; p.seed = hashU(s.seed + 101u * (i + 1)); Rng pr(p.seed);
      p.orbitAU = a; a *= pr.range(1.35f, 1.9f);
      p.name = makeName(pr);
      if (i >= 2 && pr.chance(.3f)) { p.biome = B_GAS; p.massE = pr.range(30, 300); p.radiusE = pr.range(4, 11); p.gravity = 9.81f * p.massE / (p.radiusE * p.radiusE); p.tempC = -120; p.pressure = 100; p.rings = pr.chance(.5f); }
      else {
        p.massE = std::pow(10.f, pr.range(-1.1f, .45f)); p.radiusE = std::pow(p.massE, .29f);
        climate(p, s, pr, F_NONE); resources(p, pr, 1.f + s.danger * .5f);
      }
      s.planets.push_back(p);
    }
    // минимум для выживания: железо и топливо где-нибудь в системе
    PlanetDesc* first = nullptr; for (auto& p : s.planets) if (p.landable()) { first = &p; break; }
    if (!first) { PlanetDesc p; p.seed = hashU(s.seed + 999u); Rng pr(p.seed); p.orbitAU = a; p.name = makeName(pr); p.massE = .3f; p.radiusE = .7f; climate(p, s, pr, F_NONE); resources(p, pr, 1); s.planets.push_back(p); first = &s.planets.back(); }
    bool fe = false, fuel = false, poly = false;
    for (auto& p : s.planets) { if (p.res[R_IRON] > 0) fe = true; if (p.res[R_DEUTERIUM] > 0 || p.res[R_ICE] > 0) fuel = true; if (p.res[R_POLYMER] > 0) poly = true; }
    if (!fe) first->res[R_IRON] = .7f;
    if (!poly) first->res[R_POLYMER] = .5f;
    if (!fuel) first->res[R_ICE] = .4f;
  }
  for (size_t i = 0; i < s.planets.size(); i++) {
    PlanetDesc& p = s.planets[i]; Rng pr(p.seed ^ 0x55AA);
    look(p, pr); ecology(p);
    if (!start && p.biome != B_GAS) {   // с орбиты планеты одного типа тоже различаются
      Rng v(p.seed ^ 0xC0105u); vec3 h = hsv(v.f(), v.range(.3f, .7f), 1.f); float k = v.range(.15f, .6f);
      p.colA = lerp(p.colA, p.colA * h * 1.3f, k); p.colB = lerp(p.colB, p.colB * h * 1.3f, k * .6f);
      // два независимых лица мира поверх биома: рельеф и растительность
      p.relief = v.chance(.78f) ? v.irange(1, 6) : 0;
      p.theme = p.biome == B_BARREN ? (v.chance(.3f) ? (v.chance(.5f) ? 2 : 5) : 0) : v.chance(.7f) ? v.irange(1, 5) : 0;
      if (p.life <= .05f && p.theme != 2 && p.theme != 5) p.theme = 0;
    }
    p.danger = saturate(p.toxin * 8 + std::max(0.f, p.tempC - 40) / 60 + std::max(0.f, -30 - p.tempC) / 60 + p.radiation * .25f + p.predators * .03f + s.danger * .3f);
    static const char* roman[] = {"I", "II", "III", "IV", "V", "VI", "VII", "VIII"};
    if (p.name != "Колосс") p.name += std::string(" ") + roman[std::min<size_t>(i, 7)];
  }
  return s;
}
}
