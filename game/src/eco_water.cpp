// Водная живность: косяки, подводный хищник, левиафан и медузы. Живут там, где есть открытая вода; мир бесконечный,
// поэтому стаи, оставшиеся далеко позади, переселяются в водоём рядом с человеком.
#include "eco.h"
#include <algorithm>
#include <cmath>

static float flatDist(vec3 a, vec3 b) { float x = a.x - b.x, z = a.z - b.z; return std::sqrt(x * x + z * z); }
static float angDiff(float a, float b) { float d = std::fmod(a - b + PI, TAU); if (d < 0) d += TAU; return d - PI; }

bool liquidWater(const PlanetDesc& d) { return d.tempC >= -6 && d.biome != B_VOLCANIC; }
float waterDepthFor(int tactic) { return tactic == TC_LEVIATHAN ? 7.f : tactic == TC_SHARK ? 1.3f : tactic == TC_JELLY ? 1.4f : .8f; }

BeastKind planWater(const PlanetDesc& d, int tactic, uint32_t seed) {
  Rng r(seed); BeastKind k; k.diet = 3; k.tactic = tactic; k.seed = seed; k.uid = (seed * 2654435761u) ^ (uint32_t)(tactic * 7919); k.legs = 0; k.hipY = 0;
  float g = d.gravity / 9.81f; bool cold = d.tempC < 5, toxic = d.toxin > .005f || d.biome == B_TOXIC, irr = d.radiation > .35f;
  float size = r.range(.8f, 1.25f) * (cold ? 1.15f : 1) * clampf(1.1f - .2f * g, .7f, 1.1f);
  auto bone = [&](vec3 a, vec3 b, float ra, float rb) { k.bones.push_back({a, b, ra, rb}); };
  if (tactic == TC_JELLY) {
    k.size = size; float R = .26f * size; k.bodyR = R; k.headR = R; k.bodyLen = R * 2;
    bone({0, -R * .15f, 0}, {0, R * .35f, 0}, R, R * .55f);
    for (int i = 0; i < 6; i++) { float a = i * TAU / 6; vec3 top{std::cos(a) * R * .55f, -R * .1f, std::sin(a) * R * .55f}; bone(top, top + vec3(std::cos(a) * R * .2f, -R * 3.2f, std::sin(a) * R * .2f), R * .07f, R * .015f); }
    k.speed = .35f; k.run = .5f; k.hp = 8; k.bite = 5 * (1 + d.danger * .4f); k.meat = 1; k.sight = 4;
    k.role = "медуза"; k.advice = "Не трогайте щупальца — жжётся. Ночью светится.";
  } else {
    float len = tactic == TC_SHOAL ? .42f * size : tactic == TC_SHARK ? 2.7f * size : 11.f * size;
    float R = len * (tactic == TC_SHOAL ? .15f : tactic == TC_SHARK ? .12f : .15f);
    k.size = len * (tactic == TC_LEVIATHAN ? .3f : .5f); k.bodyR = R; k.headR = R * .7f; k.bodyLen = len;
    bone({0, 0, 0}, {0, 0, len * .22f}, R, R * .92f);                                            // 0 грудь
    bone({0, 0, len * .22f}, {0, -R * .08f, len * .46f}, R * .92f, R * (tactic == TC_SHARK ? .22f : .45f));   // 1 голова
    bone({0, 0, 0}, {0, 0, -len * .2f}, R, R * .66f);                                             // 2..4 хвост
    bone({0, 0, -len * .2f}, {0, 0, -len * .36f}, R * .66f, R * .34f);
    bone({0, 0, -len * .36f}, {0, 0, -len * .48f}, R * .34f, R * .13f);
    if (tactic == TC_SHOAL) { k.speed = 1.3f; k.run = 4.2f; k.hp = 6; k.bite = 0; k.meat = 1; k.sight = 6; k.role = "стайная рыба"; k.advice = "Безобидна. Ловится копьём — это топливо."; }
    else if (tactic == TC_SHARK) { k.speed = 2.0f; k.run = 5.6f; k.hp = 90 * size * size; k.bite = 17 * (1 + d.danger * .5f); k.meat = 6; k.sight = 45; k.role = "водный хищник"; k.advice = "Нападает только в воде. Увидели плавник — выходите на берег."; }
    else { k.speed = 2.2f; k.run = 4; k.hp = 600 * size; k.bite = 0; k.meat = 9; k.sight = 20; k.role = "левиафан"; k.advice = "Мирный исполин глубин. Иногда выпрыгивает из воды."; }
  }
  k.stride = 1; k.legR = 0; k.legLen = 0;
  k.voice = tactic == TC_LEVIATHAN ? .28f : .8f;
  static const char* a[] = {"ил", "на", "ую", "мор", "ла", "ри", "ос", "фе"};
  static const char* b[] = {"вер", "рыл", "пёр", "глаз", "хвост", "дук", "лиск", "мус"};
  k.name = std::string(a[r.irange(0, 7)]) + a[r.irange(0, 7)] + b[r.irange(0, 7)];
  std::string& s = k.name; unsigned char c0 = s[0], c1 = s[1];   // первая буква — прописная (кириллица в UTF-8)
  if (c0 == 0xD0 && c1 >= 0xB0) s[1] = (char)(c1 - 0x20);
  else if (c0 == 0xD1 && c1 >= 0x80 && c1 <= 0x8F) { s[0] = (char)0xD0; s[1] = (char)(c1 + 0x20); }
  auto add = [&](const std::string& t) { k.traits += "• " + t + "\n"; };
  add(tactic == TC_JELLY ? "купол толчками гонит воду" : tactic == TC_LEVIATHAN ? "плоский хвостовой плавник, толстый слой жира" : "обтекаемое тело и хвост-весло — живёт в воде");
  if (cold) add("крупнее обычного и жирнее — в холодной воде так теплее");
  if (d.pressure > 1.4f) add("плотный воздух и вода — сильные мышцы плавников");
  if (toxic) add("жаберные гребни фильтруют ядовитую воду");
  if (irr) add("светящиеся пятна — сильная радиация");
  return k;
}

bool Ecosystem::findWater(const Planet& p, vec3 around, float r0, float r1, float minDepth, vec3& out) {
  if (!p.water || p.lava) return false;
  for (int it = 0; it < 90; it++) {
    float a = rng.range(0, TAU), d = rng.range(r0, r1); float x = around.x + std::cos(a) * d, z = around.z + std::sin(a) * d;
    float depth = p.waterLevel - p.height(x, z);
    if (depth < minDepth) continue;
    out = {x, p.waterLevel - std::min(depth * .5f, 2.5f), z}; return true;
  }
  return false;
}

// стаи, от которых человек ушёл далеко, переезжают в ближайший к нему водоём
void Ecosystem::waterTick(const Planet& p, const Prey& me) {
  for (int kind = 0; kind < (int)kinds.size(); kind++) {
    if (kinds[kind].diet != 3) continue;
    float nearest = 1e9f; for (const Beast& b : beasts) if (b.kind == kind && !b.gone) nearest = std::min(nearest, flatDist(b.pos, me.pos));
    if (nearest < 230) continue;
    vec3 at; if (!findWater(p, me.pos, 30, 170, waterDepthFor(kinds[kind].tactic), at)) continue;
    for (Beast& b : beasts) if (b.kind == kind) revive(p, b, at, 0, kinds[kind].tactic == TC_SHOAL ? 4.f : 14.f, 1);
  }
}

void Ecosystem::swim(const Planet& p, int i, float dt, const Prey& me, Events& ev) {
  Beast& b = beasts[i]; const BeastKind& k = kinds[b.kind];
  b.timer -= dt; b.cool -= dt; b.stun = std::max(0.f, b.stun - dt); b.bite = std::max(0.f, b.bite - dt * 2.5f);
  float surface = p.waterLevel, margin = std::max(.12f, k.bodyR * b.scale());
  float meDepth = surface - p.height(me.pos.x, me.pos.z);
  bool wet = me.outside && meDepth > .55f && me.pos.y < surface - .35f, safe = flatDist(me.pos, p.ship) < 16;
  float minDepth = waterDepthFor(k.tactic);
  vec3 target = b.goal; float speed = k.speed;

  if (k.tactic == TC_JELLY) {
    target = b.home + vec3(std::sin(b.t * .11f + b.phase) * 4, 0, std::cos(b.t * .09f + b.phase) * 4);
    target.y = surface - .35f - .5f * (1 + std::sin(b.t * .4f + b.phase));
    if (wet && b.cool <= 0 && length(me.pos + vec3(0, .8f, 0) - b.pos) < .8f + k.bodyR) { ev.damage += k.bite; ev.attacker = b.kind; statAttacks++; b.cool = 3; }
  } else if (k.tactic == TC_SHOAL) {
    // косяк держится вокруг общей точки, которую ведёт первая рыба
    int lead = i; for (int j = 0; j < i; j++) if (beasts[j].kind == b.kind && beasts[j].alive()) { lead = j; break; }
    if (lead != i) { b.home = beasts[lead].home; b.goal = beasts[lead].goal; }
    else if (b.timer <= 0 || flatDist(b.home, b.goal) < 2) {
      b.timer = rng.range(5, 12); vec3 to; if (findWater(p, b.home, 4, 22, minDepth, to)) b.goal = to;
    } else { vec3 d = b.goal - b.home; float l = length(d); if (l > .1f) b.home += d * (std::min(l, k.speed * .8f * dt) / l); }
    float ang = b.t * .7f + i * 2.4f, rad = .5f + (i % 7) * .28f;
    target = b.home + vec3(std::cos(ang) * rad, std::sin(b.t * .9f + i) * .35f, std::sin(ang) * rad);
    speed = k.speed * 1.5f;
    bool scare = (wet && length(me.pos + vec3(0, 1, 0) - b.pos) < 4) || b.state == BS_FLEE;
    for (const Flare& f : flares) if (length(f.pos - b.pos) < 8) scare = true;
    if (b.state == BS_FLEE && b.timer <= 0 && lead != i) b.state = BS_IDLE;
    if (scare) { vec3 away = b.pos - me.pos; away.y = 0; target = b.pos + normalize(away + vec3(.01f, 0, 0)) * 6.f; speed = k.run; }
    if (b.state == BS_POUNCE) {   // выпрыгнула из воды
      b.leap += dt * 1.6f; if (b.leap >= 1) { b.leap = -1; b.state = BS_IDLE; }
    } else if (b.state == BS_IDLE && rng.chance(dt * .02f)) { b.state = BS_POUNCE; b.leap = 0; }
  } else if (k.tactic == TC_SHARK) {
    bool fleeing = b.state == BS_FLEE;
    if (fleeing && b.timer <= 0) { b.state = BS_IDLE; fleeing = false; }
    if (b.target == -1) {
      if (!wet || safe || flatDist(b.pos, me.pos) > 70) { b.target = -2; b.state = BS_IDLE; b.cool = 8; }
    } else if (!fleeing && b.cool <= 0 && grace <= 0 && calm <= 0 && wet && !safe && flatDist(b.pos, me.pos) < k.sight) {
      b.target = -1; b.state = BS_CHASE; b.cool = 2.5f; statHunts++;   // сперва подплывает — плавник успеваешь увидеть
      calls.push_back({b.pos, k.voice, CALL_GROWL});
    }
    if (b.target == -1) {
      target = me.pos + vec3(0, .7f, 0); target.y = std::min(target.y, surface - .25f); speed = k.run;
      if (b.cool <= 0 && length(target - b.pos) < k.bodyLen * .5f * b.scale() + .7f && b.stun <= 0) {
        ev.damage += k.bite; ev.attacker = b.kind; statAttacks++; b.bite = 1; b.cool = rng.range(5, 9);
        blood.push_back({me.pos + vec3(0, .9f, 0), normalize(me.pos - b.pos), .8f});
        b.target = -2; b.state = BS_CIRCLE; b.timer = b.cool;
      }
    } else if (fleeing) { vec3 away = b.pos - me.pos; away.y = 0; target = b.pos + normalize(away + vec3(.01f, 0, 0)) * 15.f; speed = k.run; }
    else if (b.state == BS_CIRCLE) {
      float a = b.t * .6f; target = me.pos + vec3(std::cos(a) * 9, 0, std::sin(a) * 9); target.y = surface - margin * .9f; speed = k.run * .6f;
      if (b.timer <= 0 || !wet) b.state = BS_IDLE;
    } else {   // патруль у самой поверхности: спинной плавник режет воду
      if (b.timer <= 0 || flatDist(b.pos, b.goal) < 3) { b.timer = rng.range(8, 20); vec3 to; if (findWater(p, b.home, 6, 40, minDepth, to)) b.goal = to; }
      target = b.goal; target.y = surface - margin * .9f;
    }
    if (b.target == -1) { ev.hunters++; float fd = length(b.pos - me.pos); if (fd < ev.nearest) { ev.nearest = fd; ev.nearestPos = b.pos; ev.nearestKind = b.kind; } }
  } else {   // левиафан: неторопливые круги, вдохи у поверхности и прыжки
    float rad = 45 + 6 * (float)(i % 3), a = b.t * k.speed / rad + i * 2.1f;
    target = b.home + vec3(std::cos(a) * rad, 0, std::sin(a) * rad);
    float breathe = sstep(.55f, .95f, std::sin(b.t * .21f + i));
    target.y = surface - margin * lerpf(2.6f, .55f, breathe);
    if (b.state == BS_POUNCE) { b.leap += dt * .33f; if (b.leap >= 1) { b.leap = -1; b.state = BS_IDLE; b.timer = rng.range(25, 60); calls.push_back({b.pos, k.voice, CALL_VOICE}); } speed = k.run; }
    else if (b.timer <= 0 && surface - p.height(b.pos.x, b.pos.z) > minDepth) { b.state = BS_POUNCE; b.leap = 0; calls.push_back({b.pos, k.voice, CALL_VOICE}); }
  }

  speed *= mobility(b);
  if (b.stun > 0) speed *= .15f;
  vec3 to = target - b.pos; float dist = length(to);
  if (dist > .05f) {
    float wantYaw = std::atan2(to.x, to.z), rate = k.tactic == TC_LEVIATHAN ? .35f : k.tactic == TC_SHOAL ? 7.f : 2.6f;
    if (std::fabs(to.x) + std::fabs(to.z) > .05f) b.yaw += clampf(angDiff(wantYaw, b.yaw), -rate * dt, rate * dt);
    float v = std::min(speed, dist * 2);
    b.speed += clampf(v - b.speed, -6 * dt, 6 * dt);
    vec3 step = k.tactic == TC_JELLY ? to * (std::min(b.speed * dt, dist) / dist) : vec3(std::sin(b.yaw), 0, std::cos(b.yaw)) * (b.speed * dt);
    step.y = clampf(to.y, -b.speed * dt * .7f - .2f * dt, b.speed * dt * .7f + .2f * dt);
    vec3 next = b.pos + step;
    if (surface - p.height(next.x, next.z) < minDepth * .75f) { b.yaw += 3.2f * dt; b.goal = b.home; b.speed *= .9f; }
    else b.pos = next;
  }
  float floor_ = p.height(b.pos.x, b.pos.z);
  b.pos.y = clampf(b.pos.y, std::min(floor_ + margin * .7f, surface - .1f), surface - (k.tactic == TC_LEVIATHAN ? margin * .5f : .1f));
  float arc = 0, pitch = clampf(std::atan2(to.y, std::max(1.f, dist)), -.5f, .5f);
  if (b.state == BS_POUNCE && b.leap >= 0) {
    arc = std::sin(PI * saturate(b.leap)) * (k.tactic == TC_LEVIATHAN ? k.bodyLen * .55f : .9f);
    pitch = std::cos(PI * saturate(b.leap)) * (k.tactic == TC_LEVIATHAN ? .75f : 1.0f);
  }
  b.pitch = lerpf(b.pitch, pitch, std::min(1.f, dt * 4));
  b.phase += dt * (1.6f + b.speed * 2.2f / std::max(.5f, std::sqrt(k.bodyLen)));
  b.M = translate(b.pos + vec3(0, arc, 0)) * rotY(b.yaw) * rotX(-b.pitch) * scale(vec3(b.scale()));
}
