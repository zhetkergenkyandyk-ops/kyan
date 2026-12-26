#include "space.h"
#include <algorithm>
#include <vector>
#include "base.h"

namespace space {

float planetRadius(const PlanetDesc& p) { return 450.f * std::sqrt(std::max(p.radiusE, .2f)); }
float starRadius(const SystemDesc& s) { return 320.f * s.starSize; }
int bodyKind(const PlanetDesc& p) { return p.biome == B_GAS ? 1 : p.biome == B_FOREST || p.biome == B_OCEAN ? 2 : 0; }

int moonCount(const PlanetDesc& p) {   // повторяет начало surfaceSky: там луны и расставляются
  Rng r(p.seed ^ 0x5CF7u); r.f(); r.f(); float roll = r.f();
  return roll < .12f ? 0 : roll < .48f ? 1 : roll < .80f ? 2 : 3;
}

vec3 planetPos(const SystemDesc& s, int i) {
  const PlanetDesc& p = s.planets[(size_t)i];
  Rng r(p.seed ^ 0x0B17u);
  float a = r.range(0, TAU), h = r.range(-.05f, .05f);
  // орбиты отсчитываются не от центра, а от края звезды (и второго солнца): иначе ближние миры оказались бы внутри них
  float d = std::max(p.orbitAU, .18f) * AU + starRadius(s) * 2 + (s.compSize > 0 ? .2f * AU : 0.f);
  return {std::cos(a) * d, h * d, std::sin(a) * d};
}

vec3 companionPos(const SystemDesc& s) {
  Rng r(s.seed ^ 0xC0AF5u);
  float a = r.range(0, TAU);
  return vec3(std::cos(a), r.range(.03f, .12f), std::sin(a)) * (starRadius(s) * 1.5f + .08f * AU);
}

int nearest(const SystemDesc& s, vec3 from, float& height) {
  int best = -1; height = 1e30f;
  for (size_t i = 0; i < s.planets.size(); i++) {
    float h = length(planetPos(s, (int)i) - from) - planetRadius(s.planets[i]);
    if (h < height) { height = h; best = (int)i; }
  }
  return best;
}

static float angle(float radius, float dist) { return std::asin(std::min(.999f, radius / std::max(dist, 1.f))); }

// дальние тела рисуются раньше ближних — ближние их заслоняют
struct Far { float dist; rnd::Env::Body body; };
static void put(rnd::Env& e, std::vector<Far>& list) {
  std::sort(list.begin(), list.end(), [](const Far& a, const Far& b) { return a.body.radius > b.body.radius; });
  if (list.size() > (size_t)rnd::Env::BODIES) list.resize(rnd::Env::BODIES);   // мелочь, не влезшая в небо, отбрасывается
  std::sort(list.begin(), list.end(), [](const Far& a, const Far& b) { return a.dist > b.dist; });
  e.nBodies = 0;
  for (const Far& f : list) e.bodies[e.nBodies++] = f.body;
}

static rnd::Env::Body planetBody(const PlanetDesc& q, vec3 dir, float radius) {
  rnd::Env::Body b; b.dir = normalize(dir); b.radius = radius; b.colA = q.colA; b.colB = q.colB; b.kind = bodyKind(q); b.ring = q.rings ? .85f : 0;
  return b;
}

void sky(rnd::Env& e, const SystemDesc& s, vec3 from) {
  std::vector<Far> list;
  for (size_t i = 0; i < s.planets.size(); i++) {
    const PlanetDesc& q = s.planets[i]; vec3 at = planetPos(s, (int)i), d = at - from; float dist = length(d);
    float ang = std::max(angle(planetRadius(q), dist), .0035f);
    auto b = planetBody(q, d, ang); b.light = -at;   // освещена своей звездой, а не нашим углом зрения
    list.push_back({dist, b});
  }
  if (s.compSize > 0) {
    vec3 d = companionPos(s) - from; float dist = length(d);
    rnd::Env::Body b; b.dir = normalize(d); b.radius = std::max(angle(320.f * s.compSize, dist), .004f); b.colA = s.compColor; b.kind = 3; b.ring = 14;
    list.push_back({dist, b});
  }
  put(e, list);
}

void sun(rnd::Sun& sun, const SystemDesc& s, vec3 from, float& shade) {
  float dist = std::max(length(from), 1.f);
  sun.on = true; sun.dir = from * (-1 / dist); sun.color = s.starColor;
  sun.angular = clampf(2 * angle(starRadius(s), dist) * 180 / PI, .4f, 14.f);
  shade = 0;
  for (size_t i = 0; i < s.planets.size(); i++) {
    vec3 to = planetPos(s, (int)i) - from; float along = dot(to, sun.dir);
    if (along <= 0 || along > dist) continue;
    float off = length(to - sun.dir * along), r = planetRadius(s.planets[i]);
    shade = std::max(shade, sstep(r * 1.05f, r * .9f, off));
  }
}

void surfaceSky(rnd::Env& e, const SystemDesc& s, int planet, vec3 sunDir, float time) {
  const PlanetDesc& p = s.planets[(size_t)planet];
  Rng r(p.seed ^ 0x5CF7u);
  std::vector<Far> list;
  // плоскость, по которой ходят соседи: через солнце, наклон — свой у каждого мира
  vec3 pole = normalize(vec3(r.range(-.3f, .3f), r.range(-.2f, .5f), 1.f));
  vec3 ax = normalize(cross(pole, sunDir)), ay = normalize(cross(sunDir, ax));
  auto around = [&](float a) { return normalize(sunDir * std::cos(a) + ax * std::sin(a)); };
  auto placed = [&](float az, float el) { return vec3(std::cos(az) * std::cos(el), std::sin(el), std::sin(az) * std::cos(el)); };

  // свои луны: у каждого мира своё число, размер, цвет и место
  static const vec3 palette[][2] = {
    {{.62f, .60f, .57f}, {.30f, .29f, .28f}},   // серая, как Луна
    {{.72f, .40f, .24f}, {.36f, .17f, .10f}},   // ржавая
    {{.86f, .91f, .95f}, {.55f, .66f, .78f}},   // ледяная
    {{.86f, .72f, .30f}, {.52f, .28f, .10f}},   // серная
    {{.30f, .28f, .30f}, {.14f, .12f, .14f}},   // тёмный базальт
    {{.52f, .62f, .48f}, {.24f, .34f, .30f}},   // зеленоватая
    {{.70f, .52f, .66f}, {.34f, .24f, .42f}},   // сиреневая
    {{.90f, .82f, .70f}, {.60f, .42f, .30f}},   // кремовая
  };
  float roll = r.f();
  int moons = roll < .12f ? 0 : roll < .48f ? 1 : roll < .80f ? 2 : 3;
  float az0 = r.range(0, TAU);
  for (int i = 0; i < moons; i++) {
    int c = r.irange(0, 7);
    float az = az0 + (float)i * TAU / 3 + r.range(-.6f, .6f) + time * (.0012f + .0008f * (float)i), el = r.range(.14f, .95f);
    float size = i == 0 ? std::exp(r.range(std::log(.035f), std::log(.13f))) : std::exp(r.range(std::log(.012f), std::log(.045f)));
    rnd::Env::Body b; b.dir = placed(az, el); b.radius = size; b.colA = palette[c][0]; b.colB = palette[c][1];
    b.kind = i == 0 && size > .05f && r.chance(.18f) ? 2 : 0;
    if (b.kind == 2) { b.colA = {.34f, .52f, .26f}; b.colB = {.07f, .22f, .40f}; }
    list.push_back({2.f + (float)i, b});
  }
  // некоторые миры — спутники газового гиганта: он занимает полнеба
  bool hosted = p.orbitAU > .8f && r.chance(.22f);
  if (hosted) {
    static const vec3 bands[][2] = {
      {{.86f, .68f, .46f}, {.52f, .30f, .18f}}, {{.40f, .62f, .86f}, {.16f, .30f, .62f}}, {{.64f, .84f, .74f}, {.22f, .48f, .52f}},
      {{.84f, .50f, .44f}, {.40f, .16f, .24f}}, {{.74f, .66f, .90f}, {.32f, .24f, .56f}}};
    int c = r.irange(0, 4);
    rnd::Env::Body b; b.dir = placed(r.range(0, TAU), r.range(.18f, .55f)); b.radius = r.range(.17f, .36f); b.colA = bands[c][0]; b.colB = bands[c][1]; b.kind = 1; b.ring = r.chance(.6f) ? .8f : 0;
    list.push_back({40.f, b});
  }
  // соседи по системе: там же, где они стоят на самом деле относительно солнца
  vec3 here = planetPos(s, planet), toStar = normalize(-here);
  for (size_t i = 0; i < s.planets.size(); i++) {
    if ((int)i == planet) continue;
    const PlanetDesc& q = s.planets[i]; vec3 d = planetPos(s, (int)i) - here; float dist = length(d);
    float el = std::acos(clampf(dot(normalize(d), toStar), -1.f, 1.f));
    float side = cross(toStar, d).y < 0 ? 1.f : -1.f;
    float ang = clampf(1.45f * planetRadius(q) / dist, .004f, q.biome == B_GAS ? .03f : .016f);
    auto b = planetBody(q, around(el * side), ang);
    // свет на соседе — как из его положения: фаза видна правильно
    vec3 starFromThem = normalize(around(el * side) * -dist + sunDir * length(here));
    b.light = starFromThem;
    list.push_back({100.f + dist, b});
  }
  if (s.compSize > 0) {   // второе солнце ходит вместе с первым, на своём расстоянии от него
    Rng c(s.seed ^ p.seed ^ 0xB1A5u);
    rnd::Env::Body b; b.dir = normalize(around(c.range(.25f, .7f) * (c.chance(.5f) ? 1.f : -1.f)) + ay * c.range(-.12f, .2f));
    b.radius = clampf(.022f * s.compSize / std::max(std::sqrt(p.orbitAU), .4f), .01f, .045f); b.colA = s.compColor; b.kind = 3; b.ring = 16;
    list.push_back({1e6f, b});
  }
  put(e, list);

  // собственное кольцо — дугой через небо
  if (p.rings || r.chance(.1f)) {
    float lat = r.range(.22f, .62f), a = r.range(0, TAU);
    e.ringNormal = normalize(vec3(std::cos(a) * std::cos(lat), std::sin(lat), std::sin(a) * std::cos(lat)));
    e.ringColor = lerp(vec3(.78f, .72f, .62f), p.colA, .45f); e.ringArc = r.range(.55f, 1.f);
  } else e.ringArc = 0;
  // полярное сияние: холодные миры и миры под жёсткой радиацией, если есть воздух
  bool glow = p.pressure > .08f && (p.tempC < -15 || p.radiation > .5f || r.chance(.12f));
  e.aurora = glow ? clampf(.6f + p.radiation * .4f, .6f, 1.6f) : 0;
  if (glow) {
    static const vec3 cols[] = {{.15f, 1.f, .5f}, {.2f, .75f, 1.f}, {.85f, .25f, .9f}, {1.f, .35f, .3f}};
    e.auroraColor = cols[r.irange(0, 3)];
  }
}

}  // namespace space
