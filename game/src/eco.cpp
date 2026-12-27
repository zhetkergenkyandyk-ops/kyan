#include "eco.h"
#include "ragdoll.h"
#include <algorithm>
#include <cmath>

// веса нейросети походки (обучает tools/train_gait.cpp)
static const float GAIT_NET[gait::NW] = {
#include "gait_weights.inc"
};

static constexpr float SAFE = 16.f;   // к кораблю хищники не подходят: свет и гул реактора

const char* stateName(int s) {
  static const char* n[BS_COUNT] = {"отдыхает", "бродит", "пасётся", "пьёт", "спит", "убегает", "отбивается", "крадётся", "рычит", "гонится", "кружит вокруг", "готовится прыгнуть", "прыгает", "ест", "мёртв"};
  return s >= 0 && s < BS_COUNT ? n[s] : "?";
}
const char* tacticName(int t) {
  static const char* n[TC_COUNT] = {"травоядное", "стайный хищник", "хищник из засады", "гигант-хищник", "ночной хищник", "крылатый хищник", "летающее", "небесный исполин", "стайная рыба", "водный хищник", "левиафан", "медуза"};
  return t >= 0 && t < TC_COUNT ? n[t] : "?";
}
float BeastKind::threat() const {
  if (diet == 0) return defends ? .25f : .04f;
  if (diet == 3) return tactic == TC_SHARK ? .8f : tactic == TC_JELLY ? .25f : 0;
  if (diet == 2) return tactic == TC_DIVER ? .45f : 0;
  return clampf(bite / 28.f + (tactic == TC_PACK ? .3f : 0) + (tactic == TC_APEX ? .2f : 0), .3f, 1);
}

static float angDiff(float a, float b) { float d = std::fmod(a - b + PI, TAU); if (d < 0) d += TAU; return d - PI; }
static vec3 flat(vec3 v) { v.y = 0; return v; }
static float flatDist(vec3 a, vec3 b) { float x = a.x - b.x, z = a.z - b.z; return std::sqrt(x * x + z * z); }
static vec3 fwdOf(float yaw) { return {std::sin(yaw), 0, std::cos(yaw)}; }
static vec3 dirTo(vec3 from, vec3 to) { vec3 d = flat(to - from); float l = length(d); return l > 1e-4f ? d * (1 / l) : vec3(0, 0, 1); }
static bool hunting(int s) { return s == BS_STALK || s == BS_ROAR || s == BS_CHASE || s == BS_CIRCLE || s == BS_WINDUP || s == BS_POUNCE; }
static float reachOf(const BeastKind& k, const Beast& b) { return (k.bodyLen * .5f + .75f * k.size) * b.scale(); }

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

const char* formName(int f) {
  static const char* n[FM_COUNT] = {"пасущийся", "рогач", "панцирник", "долгошей", "клыкач", "иглоспин", "бегунец", "гребенчатый",
                                    "кошачий", "волчий", "медвежий", "ящер-двуног", "ползун", "саблезуб", "", "прыгун", "мохнач", "трёхрог", "горбач", "ходуля", "пастезуб", "жалохвост", "падальщик", "громила"};
  return f >= 0 && f < FM_COUNT ? n[f] : "";
}

// ---------------- строение тела ----------------
BeastKind planKind(const PlanetDesc& d, int diet, int tactic, uint32_t seed, bool big, int form) {
  if (diet == 3) return planWater(d, tactic, seed);
  Rng r(seed); BeastKind k; k.diet = diet; k.tactic = tactic; k.seed = seed; k.uid = hashU(seed * 2654435761u + (uint32_t)tactic); k.name = beastName(r);
  float g = d.gravity / 9.81f;
  bool cold = d.tempC < -5, hot = d.tempC > 30, wet = d.humidity > .55f, dry = d.humidity < .28f, toxic = d.toxin > .005f, irr = d.radiation > .35f;
  bool apex = tactic == TC_APEX, pack = tactic == TC_PACK, stalker = tactic == TC_STALKER, night = tactic == TC_NIGHT;
  float stocky = clampf(std::pow(g, .9f), .6f, 1.6f);
  if (cold) stocky *= 1.22f;
  if (hot) stocky *= .86f;
  if (apex) stocky *= 1.15f;
  float size = r.range(.75f, 1.25f) * clampf(1.05f / std::pow(g, .6f), .7f, 1.45f) * (diet == 1 ? 1.0f : diet == 2 ? .55f : 1.f);
  if (cold) size *= 1.12f;
  if (pack) size *= .74f;
  if (apex) size *= 1.7f;
  if (tactic == TC_DIVER) size *= 2.1f;
  if (tactic == TC_SOARER) size *= 8.5f;
  if (big) size *= 1.4f;
  // телосложение и пропорции к нему
  if (diet == 0) { static const int herb[13] = {0, 1, 2, 3, 4, 5, 6, 7, FM_HOPPER, FM_MAMMOTH, FM_FRILL, FM_CAMEL, FM_STILT}; k.form = form >= 0 ? form : herb[hashU(seed * 7u + 3u) % 13u]; }
  else if (diet == 1) {
    static const int by[4][5] = {{FM_CAT, FM_SABRE, FM_CRAWLER, FM_CROC, FM_SCORPION}, {FM_WOLF, FM_RAPTOR, FM_HYENA, FM_WOLF, FM_HYENA},
                                 {FM_CAT, FM_CRAWLER, FM_RAPTOR, FM_SCORPION, FM_HYENA}, {FM_BEAR, FM_RAPTOR, FM_SABRE, FM_GORILLA, FM_CROC}};
    int row = pack ? 1 : night ? 2 : apex ? 3 : 0;
    k.form = form >= 0 ? form : by[row][hashU(seed * 7u + 5u) % 5u];
  }
  float fSnout = 1, fFront = 1, fSize = 1, fLeg = 1, fNeck = 1, fTail = 1, fBody = 1, fLen = 1, fHead = 1, fRun = 1, fHp = 1, fBite = 1;
  switch (k.form) {
    case FM_ANTLER: fLeg = 1.25f; fBody = .85f; fTail = .45f; fRun = 1.12f; break;
    case FM_SHELL: fLeg = .62f; fBody = 1.4f; fLen = 1.1f; fNeck = .55f; fRun = .72f; fHp = 1.5f; break;
    case FM_LONGNECK: fSize = 1.35f; fLeg = 1.3f; fNeck = 2.6f; fHead = .68f; fTail = 1.4f; fRun = .9f; break;
    case FM_TUSKER: fSize = 1.2f; fBody = 1.3f; fLeg = .85f; fNeck = .5f; fHead = 1.25f; fHp = 1.35f; break;
    case FM_SPINY: fSize = .7f; fLeg = .7f; fBody = 1.15f; fNeck = .5f; fRun = .8f; break;
    case FM_RUNNER: fSize = .68f; fLeg = 1.3f; fBody = .8f; fNeck = 1.3f; fTail = 1.3f; fRun = 1.28f; fHp = .7f; break;
    case FM_CRESTED: fLeg = 1.05f; fNeck = 1.25f; fHead = .95f; break;
    case FM_CAT: fBody = .9f; fTail = 1.5f; fNeck = .8f; fRun = 1.1f; break;
    case FM_WOLF: fLeg = 1.15f; fBody = .9f; break;
    case FM_BEAR: fBody = 1.35f; fLeg = .8f; fTail = .25f; fHead = 1.15f; fHp = 1.4f; fRun = .9f; fBite = 1.15f; break;
    case FM_RAPTOR: fLeg = 1.2f; fBody = .85f; fTail = 1.7f; fNeck = 1.4f; fRun = 1.12f; fHp = .9f; break;
    case FM_CRAWLER: fLeg = .7f; fBody = .95f; fLen = 1.35f; fNeck = .6f; fTail = .7f; break;
    case FM_SABRE: fSize = 1.1f; fBody = 1.1f; fHead = 1.2f; fBite = 1.3f; fRun = .95f; break;
    case FM_HOPPER: fSize = .85f; fLeg = 1.2f; fBody = .9f; fTail = 1.7f; fNeck = .8f; fRun = 1.15f; break;
    case FM_MAMMOTH: fSize = 1.6f; fBody = 1.45f; fLeg = .95f; fNeck = .4f; fHead = 1.3f; fTail = .4f; fRun = .8f; fHp = 1.6f; break;
    case FM_FRILL: fSize = 1.25f; fBody = 1.3f; fLeg = .8f; fNeck = .5f; fHead = 1.35f; fHp = 1.4f; fRun = .9f; break;
    case FM_CAMEL: fSize = 1.2f; fBody = .95f; fLeg = 1.35f; fNeck = 1.8f; fHead = .85f; fTail = .5f; break;
    case FM_STILT: fSize = .9f; fLeg = 1.9f; fBody = .65f; fNeck = 1.5f; fHead = .8f; fRun = 1.1f; fHp = .75f; break;
    case FM_CROC: fSize = 1.1f; fLeg = .52f; fBody = .95f; fLen = 1.5f; fNeck = .4f; fTail = 1.9f; fSnout = 2.2f; fRun = .92f; fBite = 1.25f; fHp = 1.2f; break;
    case FM_SCORPION: fLeg = .75f; fBody = .9f; fLen = 1.15f; fNeck = .3f; fTail = .3f; fBite = 1.1f; break;
    case FM_HYENA: fBody = 1.0f; fLeg = 1.05f; fTail = .55f; fHead = 1.2f; fFront = 1.15f; break;
    case FM_GORILLA: fSize = 1.3f; fBody = 1.2f; fLeg = .9f; fNeck = .35f; fTail = .1f; fFront = 1.45f; fHp = 1.6f; fBite = 1.2f; break;
    default: break;
  }
  size *= fSize;
  k.size = size;
  k.legs = diet == 2 ? 0 : apex ? (g > 1.15f || r.chance(.3f) ? 6 : 4) : pack || stalker ? (toxic && r.chance(.3f) ? 6 : 4) : (g > 1.15f ? (r.chance(.6f) ? 6 : 4) : toxic && r.chance(.45f) ? 6 : r.chance(.22f) ? 2 : 4);
  if (k.form == FM_RUNNER || k.form == FM_RAPTOR || k.form == FM_HOPPER) k.legs = 2;
  else if (k.form == FM_CRAWLER || k.form == FM_SCORPION) k.legs = 6;
  else if (k.form > FM_OTHER) k.legs = 4;
  else if (k.form == FM_SHELL || k.form == FM_TUSKER || k.form == FM_ANTLER || k.form == FM_LONGNECK || k.form == FM_CAT || k.form == FM_WOLF || k.form == FM_BEAR || k.form == FM_SABRE) k.legs = g > 1.25f && k.form == FM_SHELL ? 6 : 4;
  float bodyR = .24f * size * std::sqrt(stocky) * r.range(.85f, 1.15f) * (pack ? .86f : 1) * (big ? 1.1f : 1);
  float L = size * (k.legs == 6 ? r.range(1.0f, 1.35f) : k.legs == 2 ? r.range(.45f, .6f) : r.range(.6f, 1.0f)) * (cold ? .85f : 1) * (stalker ? 1.18f : 1);
  float legLen = size * r.range(.55f, .85f) / std::pow(g, .55f) * (hot ? 1.12f : cold ? .8f : 1) * (diet == 1 ? 1.08f : 1) * (k.legs == 6 ? .8f : 1) * (pack ? 1.1f : stalker ? .82f : apex ? .9f : 1);
  bodyR *= fBody; L *= fLen; legLen *= fLeg;
  float legR = .062f * size * stocky * (fBody > 1.2f ? 1.25f : 1) * (k.legs == 2 ? 1.3f : 1) * (apex ? 1.15f : pack ? .9f : 1);
  float hipY = legLen * .93f + bodyR * .25f;
  float cy = hipY + bodyR * .35f;
  k.hipY = cy; k.bodyLen = L;
  float headR = bodyR * r.range(.55f, .72f) * (diet == 1 ? 1.14f : 1) * (apex ? 1.18f : 1) * fHead / std::sqrt(fBody);
  float neckL = size * r.range(.18f, diet == 0 ? .6f : .32f) * (g > 1.2f ? .7f : 1) * (apex ? .7f : 1);
  float neckUp = r.range(.35f, 1.0f) * (diet == 1 ? .6f : 1);
  neckL *= fNeck; if (k.form == FM_LONGNECK) neckUp = 2.2f;
  float tailL = size * r.range(.25f, .95f) * (cold ? .6f : 1) * (k.legs == 2 ? 1.4f : 1) * (stalker ? 1.45f : 1) * fTail;
  auto bone = [&](vec3 a, vec3 b, float ra, float rb) { k.bones.push_back({a, b, ra, rb}); return (int)k.bones.size() - 1; };

  if (diet == 2) {
    // летун: тело, голова, хвост; крылья — отдельно
    bodyR = .11f * size; L = .42f * size; cy = 0; k.hipY = 0; k.bodyLen = L * 2;
    bone({0, 0, -L * .5f}, {0, 0, 0}, bodyR * .8f, bodyR);
    bone({0, 0, 0}, {0, .01f, L * .35f}, bodyR, bodyR * .75f);
    bone({0, .01f, L * .35f}, {0, .05f, L * .55f}, bodyR * .5f, bodyR * .42f);
    bone({0, .05f, L * .55f}, {0, .03f, L * .82f}, bodyR * .55f, bodyR * .16f);
    bone({0, .03f, L * .7f}, {0, .0f, L * .85f}, bodyR * .18f, bodyR * .08f);
    bone({0, 0, -L * .5f}, {0, 0, -L * .9f}, bodyR * .5f, bodyR * .22f);
    bone({0, 0, -L * .9f}, {0, 0, -L * 1.3f}, bodyR * .22f, bodyR * .08f);
    bone({0, 0, -L * 1.3f}, {0, 0, -L * 1.6f}, bodyR * .08f, bodyR * .03f);
    headR = bodyR * .55f;
    // крылья: по две кости на сторону (номера 8..11), перепонку строит life.cpp
    float span = .85f * size * clampf(1.5f / std::sqrt(std::max(d.pressure, .2f)), .8f, 1.6f);
    for (int s = -1; s <= 1; s += 2) {
      vec3 root{s * bodyR * .6f, .02f, L * .18f}, mid = root + vec3(s * span * .45f, 0, L * .12f), tip = mid + vec3(s * span * .55f, 0, -L * .45f);
      bone(root, mid, .02f * size, .014f * size); bone(mid, tip, .014f * size, .003f);
    }
  } else {
    float z0 = -L * .5f, z1 = L * .5f, hump = r.range(-.04f, .1f) * size;
    bone({0, cy - bodyR * .06f, z0}, {0, cy + hump, 0}, bodyR * r.range(.8f, 1.0f), bodyR * r.range(.95f, 1.15f) * (pack || stalker ? .9f : 1));        // таз
    bone({0, cy + hump, 0}, {0, cy + (k.legs == 2 ? .12f * size : 0), z1}, bodyR * r.range(.95f, 1.15f), bodyR * r.range(.85f, 1.05f) * (apex ? 1.15f : 1));   // грудь
    vec3 n0 = k.bones[1].b, n1 = n0 + normalize(vec3(0, neckUp, 1)) * neckL;
    bone(n0, n1, bodyR * .55f, headR * .72f);
    vec3 h1 = n1 + normalize(vec3(0, -.25f / fSnout, 1)) * (headR * r.range(1.7f, 2.5f) * fSnout);
    bone(n1, h1, headR, headR * r.range(.34f, .55f));
    bone(n1 + vec3(0, -headR * .5f, headR * .2f), h1 + vec3(0, -headR * .48f, -headR * .15f), headR * .42f, headR * .16f);   // челюсть
    vec3 t0 = k.bones[0].a, t1 = t0 + vec3(0, -.05f, -1) * (tailL * .4f), t2 = t1 + vec3(0, -.22f, -1) * (tailL * .33f), t3 = t2 + vec3(0, -.2f, -1) * (tailL * .3f);
    bone(t0, t1, bodyR * .55f, bodyR * .3f);
    bone(t1, t2, bodyR * .3f, bodyR * .16f);
    bone(t2, t3, bodyR * .16f, bodyR * .05f);
    if (fFront != 1) { k.bones[1].rb *= fFront; k.bones[1].ra *= (1 + fFront) * .5f; k.bones[0].ra /= fFront; }
    if (dry && diet == 0) { k.bones[0].rb *= 1.18f; k.bones[1].ra *= 1.3f; }   // горб с запасом воды и жира
    if (d.pressure < .6f) k.bones[1].rb *= 1.25f;                              // бочкообразная грудь: большие лёгкие
    // ноги
    int pairs = k.legs / 2;
    for (int p = 0; p < pairs; p++) for (int s = -1; s <= 1; s += 2) {
      float z = pairs == 1 ? 0 : lerpf(z0 + bodyR * .2f, z1 - bodyR * .15f, (float)p / (pairs - 1));
      BeastKind::Leg lg;
      lg.hip = {s * bodyR * .72f, cy - bodyR * .3f, z};
      lg.foot = {s * (bodyR * (k.legs == 4 ? 1.05f : .9f) + (k.legs == 6 ? legLen * .45f : legR * (k.legs == 4 ? 1.5f : 1.f))), legR * .55f, z + (k.legs == 2 ? legR : 0) + (k.legs == 6 ? (p - 1) * legLen * .22f : 0)};
      bool hind = pairs == 1 || p == 0;
      // у четвероногих передние суставы смотрят вперёд, задние — назад (запястье и скакательный): лапы не пересекаются
      lg.pole = k.legs == 6 ? normalize(vec3((float)s, 1.1f, 0)) : normalize(vec3(s * .12f, 0, k.legs == 2 ? 1.f : hind ? -1.f : 1.f));
      float dist = length(lg.foot - lg.hip), tot = std::max(dist * (k.legs == 4 ? 1.1f : 1.24f), legLen * (k.legs == 6 ? 1.3f : 1.f));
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
  k.bodyR = bodyR; k.headR = headR; k.legR = legR; k.legLen = legLen;

  // ходовые качества
  float legL = std::max(legLen, .2f);
  k.speed = (diet == 1 ? 1.4f : 1.0f) * std::sqrt(legL) * 1.1f;
  k.run = (diet == 1 ? 6.6f : 5.4f) * std::sqrt(legL) / std::pow(g, .25f) * (pack ? 1.06f : stalker ? 1.12f : apex ? .82f : night ? 1.04f : 1);
  k.run = std::min(k.run, diet == 1 ? 7.4f : 6.6f);   // человек бежит 5.6 м/с — шанс уйти должен быть
  k.run = std::min(k.run * fRun, diet == 1 ? 7.8f : 7.0f);
  k.stride = std::max(.35f, legLen * (k.legs == 6 ? .7f : .95f));
  k.hp = 26 * size * size * stocky * (apex ? 1.5f : big ? 1.2f : 1) + (diet == 1 ? 14 : 4);
  if (tactic == TC_SOARER) k.hp = 160;
  k.hp *= fHp;
  float danger = 1 + d.danger * .5f;
  k.bite = danger * (pack ? 6.f : stalker ? 13.f : apex ? 22.f : night ? 10.f : tactic == TC_DIVER ? 8.f : big ? 9.f : 4.f);
  k.bite *= fBite;
  if (diet == 0) {
    static const int def[8] = {DF_FLEE, DF_CHARGE, DF_ARMOR, DF_KICK, DF_CHARGE, DF_SPINES, DF_FLEE, DF_MOB};
    static const int more[5] = {DF_KICK, DF_CHARGE, DF_CHARGE, DF_KICK, DF_FLEE};
    k.defense = k.form < FM_OTHER ? def[k.form] : more[clampi(k.form - FM_HOPPER, 0, 4)];
    k.bite = danger * (k.form == FM_TUSKER ? 13.f : k.form == FM_LONGNECK || k.form == FM_MAMMOTH ? 14.f : k.form == FM_FRILL ? 12.f : k.form == FM_ANTLER ? 10.f : k.form == FM_HOPPER || k.form == FM_CAMEL || k.form == FM_SHELL ? 8.f : 6.f);
  }
  k.aggression = r.range(.2f, .9f); k.caution = r.range(.15f, .85f);
  k.voice = clampf(1.3f / size * (d.pressure > 1.3f ? .8f : d.pressure < .5f ? 1.35f : 1), .3f, 3.f);
  k.sight = (diet == 1 ? 46.f : 34.f) * (stalker ? 1.15f : apex ? 1.2f : 1) * (d.humidity > .7f ? .85f : 1);
  k.meat = diet == 2 ? (tactic == TC_DIVER ? 2 : tactic == TC_SOARER ? 7 : 1) : std::max(1, (int)std::lround(size * size * stocky * 1.8f) + (cold ? 1 : 0));
  k.meat = std::min(k.meat, 9);
  k.nocturnal = night; k.defends = diet == 0 && k.defense != DF_FLEE;
  k.role = big && diet == 0 ? "крупное травоядное" : tacticName(tactic);
  if (k.form != FM_OTHER) k.role += std::string(" · ") + formName(k.form);
  k.advice = tactic == TC_PACK ? "Нападают по очереди, окружая. Огонь и дробь разгоняют стаю."
    : tactic == TC_STALKER ? "Крадётся, пока вы не смотрите. Оборачивайтесь."
    : tactic == TC_APEX ? "Перед броском ревёт. Не связывайтесь без дробовика — уходите к кораблю."
    : tactic == TC_NIGHT ? "Охотится ночью. Сигнальный огонь отгоняет."
    : tactic == TC_DIVER ? "Пикирует сверху. Бейте на выходе из пике."
    : k.defense == DF_CHARGE && diet == 0 ? "Мирное, но за себя бодается. Не стойте на пути."
    : k.defense == DF_KICK && diet == 0 ? "Бьёт ногами. Вблизи опасен."
    : k.defense == DF_ARMOR && diet == 0 ? "Панцирь гасит удары. Цельтесь в голову."
    : k.defense == DF_SPINES && diet == 0 ? "Колется: ближним оружием бить себе дороже."
    : k.defense == DF_MOB && diet == 0 ? "Стадо защищается всем скопом."
    : big ? "Крупное и мирное. Много мяса."
    : tactic == TC_SOARER ? "Безобидный исполин неба. Подбить трудно, мяса много."
    : diet == 2 ? "Безобидно." : "Мирное. Туша — это топливо.";

  std::string t;
  auto add = [&](const std::string& s) { t += "• " + s + "\n"; };
  bool dim = d.orbitAU > 1.8f;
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

// ---------------- наследственность ----------------
const char* Genes::name(int i) { static const char* n[] = {"рост", "скорость", "чутьё", "обмен веществ", "плодовитость", "густота меха", "светлота окраса", "смелость"}; return n[i]; }
const char* deathName(int c) { static const char* n[] = {"хищники", "человек", "голод", "жажда", "холод и жара", "старость", "изнеможение", "болезнь"}; return n[c]; }
const char* mutationName(int m) { static const char* n[] = {"альбинизм", "меланизм", "гигантизм", "карликовость", "длинная шерсть"}; return n[m]; }
Gamete Dna::gamete(Rng& r, float mutation) const {
  Gamete out;
  for (int i = 0; i < Genes::N; i++) out.g.at(i) = (r.chance(.5f) ? a.at(i) : b.at(i)) + (r.f() + r.f() + r.f() + r.f() - 2.f) * 1.732f * mutation * (i < 5 ? 1.f : 1.3f);
  out.g.clamp();
  for (int m = 0; m < MR_COUNT; m++) out.rec |= (r.chance(.5f) ? ra : rb) & (1 << m);
  if (r.chance(.012f)) out.rec |= (uint8_t)(1 << r.irange(0, MR_COUNT - 1));
  return out;
}
Genes Dna::express() const {
  Genes g; for (int i = 0; i < Genes::N; i++) g.at(i) = (a.at(i) + b.at(i)) * .5f;
  int s = shown();
  if (s & (1 << MR_ALBINO)) g.shade = 1;
  if (s & (1 << MR_MELANIN)) g.shade = 0;
  if (s & (1 << MR_GIANT)) g.size *= 1.3f;
  if (s & (1 << MR_DWARF)) g.size *= .72f;
  if (s & (1 << MR_WOOLLY)) g.coat = std::min(1.f, g.coat + .35f);
  return g;
}
void Genes::clamp() {
  size = clampf(size, .7f, 1.35f); speed = clampf(speed, .75f, 1.35f); sense = clampf(sense, .7f, 1.4f); metab = clampf(metab, .65f, 1.4f); fert = clampf(fert, .6f, 1.5f);
  coat = saturate(coat); shade = saturate(shade); bold = saturate(bold);
}
static float gauss(Rng& r) { return (r.f() + r.f() + r.f() + r.f() - 2.f) * 1.732f; }
Genes Genes::mix(const Genes& a, const Genes& b, Rng& r, float mutation) {
  Genes c;
  for (int i = 0; i < N; i++) {
    float t = r.chance(.5f) ? r.range(0, .25f) : r.range(.75f, 1);   // каждый признак в основном от одного из родителей
    c.at(i) = lerpf(a.at(i), b.at(i), t) + gauss(r) * mutation * (i < 5 ? 1.f : 1.3f);
    if (r.chance(.02f)) c.at(i) += gauss(r) * mutation * 4;   // редкая крупная мутация
  }
  c.clamp(); return c;
}

float Ecosystem::thermalStress(const Beast& b) const { return std::fabs(b.gene.coat - lines[(size_t)b.kind].idealCoat); }
float Ecosystem::exposure(const Beast& b) const {
  // нужный мех — по воздуху сейчас: ночь, снегопад и буря холоднее дня; лёжа и в стаде теплее
  float need = saturate((20 - airT) / 55), d = std::min(1.f, b.gene.coat + molt) - need;
  if (d < 0 && b.state == BS_SLEEP) d *= .7f;
  return std::fabs(d);
}
const char* Ecosystem::ailment(const Beast& b) const {
  if (!b.alive() || kinds[(size_t)b.kind].diet >= 2) return nullptr;
  float need = saturate((20 - airT) / 55);
  if (b.sick > 0) return "болен, заразен";
  if (b.hunger >= .96f) return "умирает от голода";
  if (b.thirst >= .96f) return "умирает от жажды";
  if (exposure(b) > .4f) return b.gene.coat < need ? "замерзает" : "перегревается";
  if (b.fatigue > .85f) return "выбился из сил";
  if (b.hunger > .8f) return "истощён голодом";
  return nullptr;
}
float Ecosystem::visibility(const Beast& b) const { return 1 + std::fabs(b.gene.shade - lines[(size_t)b.kind].idealShade) * 1.3f + (b.gene.size - 1) * .5f; }
float Ecosystem::mobility(const Beast& b) const {
  float m = b.gene.speed / std::pow(b.gene.size, .2f);
  m *= 1 - std::max(0.f, b.gene.size - 1) * std::max(0.f, gravity - .9f) * .7f;   // крупным тяжело при большой тяжести
  if (b.hunger > .85f) m *= .8f;
  if (b.fatigue > .7f) m *= 1 - (b.fatigue - .7f) * 1.3f;   // уставший еле тащится
  if (b.pregnant >= 0) m *= .88f;
  if (b.sick > 0) m *= .72f;
  if (b.years > b.lifespan * .8f) m *= .85f;   // старики отстают
  return m * (1 - std::max(0.f, thermalStress(b) - .3f) * .35f);
}

// чем живёт этот мир и что в нём выгодно; предки были «средними», дальше — поколения отбора до нашей посадки
void Ecosystem::preadapt(const PlanetDesc& d, int kind) {
  const BeastKind& k = kinds[(size_t)kind]; Lineage& L = lines[(size_t)kind];
  static const float ground[] = {.30f, .70f, .92f, .10f, .40f, .55f, .40f, .66f, .5f};   // светлота местности по типам миров
  L.idealShade = k.diet == 3 ? .35f : clampf(ground[d.biome] + (hash2((int)d.seed, kind, 17) - .5f) * .12f, 0, 1);
  L.idealCoat = saturate((20 - d.tempC) / 55);
  float g = d.gravity / 9.81f, cold = saturate(-d.tempC / 40);
  L.idealSize = clampf(1 - .2f * (g - 1) + .12f * cold, .82f, 1.22f);
  float predation = k.diet == 0 ? clampf(.35f + d.predators * .12f, 0, 1) : .25f, scarcity = 1 - clampf(d.vegetation * 1.2f + d.life * .3f, 0, 1);
  float idealSense = d.orbitAU > 1.8f ? 1.15f : 1, idealMetab = 1 - .25f * scarcity, idealFert = 1 + .25f * predation - .15f * scarcity;

  Genes founder; founder.coat = .5f; founder.shade = .5f;
  L.founder = founder;
  std::vector<Genes> pop(64), next(64); std::vector<float> fit(64);
  for (Genes& x : pop) x = Genes::mix(founder, founder, rng, .1f);
  L.adapted = 24 + (int)(rng.f() * 16);
  for (int gen = 0; gen < L.adapted; gen++) {
    float total = 0;
    for (size_t i = 0; i < pop.size(); i++) {
      const Genes& x = pop[i]; auto sq = [](float v) { return v * v; };
      float f = sq(x.coat - L.idealCoat) * 5 + sq(x.shade - L.idealShade) * 4 * (predation + .2f) + sq(x.size - L.idealSize) * 12 +
                sq(x.sense - idealSense) * 5 + sq(x.metab - idealMetab) * 7 + sq(x.fert - idealFert) * 4 + sq(x.speed - 1) * (4 + 4 * scarcity) - (x.speed - 1) * 1.6f * predation +
                sq(x.bold - (1 - predation)) * 1.5f;
      fit[i] = std::exp(-f * 1.4f); total += fit[i];
    }
    auto pick = [&]() { float r = rng.f() * total; for (size_t i = 0; i < pop.size(); i++) if ((r -= fit[i]) <= 0) return pop[i]; return pop.back(); };
    for (Genes& x : next) { Genes a = pick(), b = pick(); x = Genes::mix(a, b, rng, .035f); }
    pop.swap(next);
  }
  L.pool = pop; L.generation = L.adapted; L.now = Genes();
  for (int i = 0; i < Genes::N; i++) { float sum = 0; for (const Genes& x : pop) sum += x.at(i); L.now.at(i) = sum / (float)pop.size(); }
}

Genes Ecosystem::sample(int kind) {
  const Lineage& L = lines[(size_t)kind];
  if (L.pool.empty()) return Genes();
  return Genes::mix(L.pool[rng.next() % L.pool.size()], L.pool[rng.next() % L.pool.size()], rng, .02f);
}

void Ecosystem::meanGenes() {
  for (size_t k = 0; k < lines.size(); k++) {
    Genes sum; for (int i = 0; i < Genes::N; i++) sum.at(i) = 0; int n = 0;
    for (const Beast& b : beasts) if (b.kind == (int)k && b.alive()) { for (int i = 0; i < Genes::N; i++) sum.at(i) += b.gene.at(i); n++; }
    if (n) { for (int i = 0; i < Genes::N; i++) sum.at(i) /= (float)n; lines[k].now = sum; }
  }
}

std::string evolvedText(const Lineage& L) {
  static const char* more[] = {"крупнее", "быстрее", "зорче", "прожорливее", "плодовитее", "мех гуще", "окрас светлее", "смелее"};
  static const char* less[] = {"мельче", "медленнее", "хуже видят", "экономнее", "реже потомство", "мех реже", "окрас темнее", "осторожнее"};
  std::vector<std::pair<float, int>> d;
  for (int i = 0; i < Genes::N; i++) { float v = L.now.at(i) - L.founder.at(i); if (std::fabs(v) > (i < 5 ? .045f : .09f)) d.push_back({-std::fabs(v) * (i < 5 ? 2.2f : 1), v > 0 ? i + 1 : -i - 1}); }
  std::sort(d.begin(), d.end());
  std::string out;
  for (size_t k = 0; k < d.size() && k < 3; k++) { int i = d[k].second; if (!out.empty()) out += ", "; out += i > 0 ? more[i - 1] : less[-i - 1]; }
  return out.empty() ? "почти как предки" : out;
}

// ---------------- трава: участки выедаются и отрастают ----------------
static uint64_t grassKey(vec3 p) { return (uint64_t)(uint32_t)(int)std::floor(p.x / 16) << 32 | (uint32_t)(int)std::floor(p.z / 16); }
float Ecosystem::grassAt(vec3 p) const {
  auto it = grass.find(grassKey(p)); if (it == grass.end()) return .3f + .7f * season01;
  return std::min(.3f + .7f * season01, it->second.first + (growClock - it->second.second) / 420.f);
}
void Ecosystem::graze(vec3 at, float amount) { float left = std::max(0.f, grassAt(at) - amount); grass[grassKey(at)] = {left, growClock}; }

// ---------------- пары, беременность, роды ----------------
void Ecosystem::breed(const Planet& p) {
  std::vector<int> count(kinds.size(), 0);
  for (const Beast& b : beasts) if (b.alive()) count[(size_t)b.kind]++;
  int n0 = (int)beasts.size();
  for (int i = 0; i < n0; i++) {
    if (!beasts[(size_t)i].alive()) continue;
    const BeastKind& k = kinds[(size_t)beasts[(size_t)i].kind]; if (k.diet >= 2) continue;
    int kind = beasts[(size_t)i].kind, cap = k.count + std::max(1, k.count / (k.diet == 0 ? 2 : 3));
    if (beasts[(size_t)i].pregnant == 0) {   // роды
      int litter = 1 + (k.diet == 0 && rng.chance(beasts[(size_t)i].gene.fert - .85f) ? 1 : 0);
      for (int n = 0; n < litter && count[(size_t)kind] < cap + 1; n++) {
        Beast m = beasts[(size_t)i];
        Dna child; { Gamete x = m.dna.gamete(rng), y = m.sire.gamete(rng); child.a = x.g; child.ra = x.rec; child.b = y.g; child.rb = y.rec; }
        addBeast(p, kind, m.pos, .6f, 2.f, 0);
        for (Beast& c : beasts) if (c.kind == kind && c.alive() && c.age == 0 && c.years == 0 && c.mother < 0) {
          c.dna = child; c.gene = child.express(); c.immune = m.immune && rng.chance(.6f); c.generation = m.generation + 1; c.mother = i; c.motherLife = m.life; c.hp = maxHp(c) * .5f; c.hunger = .2f; c.thirst = .2f; c.breedCool = 60;
          lines[(size_t)kind].generation = std::max(lines[(size_t)kind].generation, lines[(size_t)kind].adapted + c.generation);
          break;
        }
        count[(size_t)kind]++; statBirths++; lines[(size_t)kind].born++;
      }
      beasts[(size_t)i].pregnant = -1; continue;
    }
    Beast& f = beasts[(size_t)i];
    if (!f.female || f.pregnant >= 0 || f.age < 1 || f.breedCool > 0 || f.hunger > .6f || f.thirst > .7f || f.hp < maxHp(f) * .6f || hunting(f.state) || f.state == BS_FLEE || f.sick > 0 || count[(size_t)kind] >= cap) continue;
    // потомство заводят там, где его можно прокормить: травоядные — на траве и не зимой, хищники — после удачной охоты
    if (k.diet == 0 && (season01 < .3f || grassAt(f.pos) < .3f)) continue;
    if (k.diet == 1 && f.fed < .5f) continue;
    int mate = -1; float best = -1;
    for (int j = 0; j < n0; j++) {   // самка выбирает крепкого и заметного себе по силам
      const Beast& o = beasts[(size_t)j]; if (!o.alive() || o.kind != kind || o.female || o.age < 1 || flatDist(o.pos, f.pos) > 45) continue;
      float s = o.hp / maxHp(o) + o.gene.size * .6f + o.gene.speed * .5f - o.hunger * .5f + rng.f() * .4f;
      if (s > best) { best = s; mate = j; }
    }
    if (mate < 0) continue;
    f.sire = beasts[(size_t)mate].dna; f.fed = 0; f.pregnant = rng.range(30, 50); f.breedCool = rng.range(150, 260) / f.gene.fert; f.hunger = std::min(1.f, f.hunger + .12f);
  }
}

// ---------------- заселение ----------------
void Ecosystem::clear() { lessons.clear(); thorns = 0; kinds.clear(); beasts.clear(); calls.clear(); flares.clear(); lamps.clear(); blood.clear(); shore.clear(); lines.clear(); grass.clear(); chain = Chain(); statKills = statBirths = statAttacks = statHunts = 0; }

void Ecosystem::place(const Planet& p, Beast& b, vec3 around, float r0, float r1) {
  vec3 at = around;
  for (int it = 0; it < 40; it++) {
    float a = rng.range(0, TAU), d = rng.range(r0, r1); float x = around.x + std::cos(a) * d, z = around.z + std::sin(a) * d;
    float y = p.height(x, z);
    if ((p.water && y < p.waterLevel + .2f) || p.normal(x, z).y < .8f) continue;
    at = {x, y, z}; break;
  }
  at.y = p.height(at.x, at.z);
  b.pos = b.goal = b.home = at; b.yaw = rng.range(0, TAU); b.fresh = b.snap = true;
}

void Ecosystem::revive(const Planet& p, Beast& b, vec3 around, float r0, float r1, float age) {
  const BeastKind& k = kinds[b.kind]; int kind = b.kind; uint32_t life = b.life + 1;
  b = Beast(); b.kind = kind; b.life = life; b.age = age;
  { Genes g = sample(kind);   // два аллеля вокруг среднего: скрытое разнообразие
    for (int i = 0; i < Genes::N; i++) { float d = (rng.f() - rng.f()) * .08f; b.dna.a.at(i) = g.at(i) + d; b.dna.b.at(i) = g.at(i) - d; }
    for (int m = 0; m < MR_COUNT; m++) { if (rng.chance(.07f)) b.dna.ra |= (uint8_t)(1 << m); if (rng.chance(.07f)) b.dna.rb |= (uint8_t)(1 << m); }
    b.gene = b.dna.express(); }
  b.female = rng.chance(.55f); b.lifespan = rng.range(700, 1300) / b.gene.metab; b.years = age > 0 ? rng.range(0, b.lifespan * .55f) : 0; b.breedCool = rng.range(20, 120);
  b.hp = k.hp * b.gene.size * b.gene.size * (.5f + .5f * age);
  b.t = rng.range(0, 100); b.phase = rng.f(); b.call = rng.range(2, 14); b.hunger = rng.range(.15f, .6f); b.thirst = rng.range(.1f, .6f); b.think = rng.f() * .3f;
  if (rng.chance(.04f)) { b.hunger = rng.range(.82f, .95f); b.fatigue = rng.range(.3f, .6f); }
  b.bones.assign(k.bones.size() * 2, mat4());
  if (k.diet == 2) { b.home = around + vec3(rng.range(-90, 90), rng.range(16, 45), rng.range(-90, 90)); b.home.y = std::max(b.home.y, p.height(b.home.x, b.home.z) + 18); b.pos = b.home + vec3(rng.range(-9, 9), rng.range(-3, 3), rng.range(-9, 9)); b.speed = rng.range(6, 10); b.phase = rng.range(0, TAU); b.timer = rng.range(8, 30); b.cool = rng.range(10, 30); }
  else if (k.diet == 3) {   // только в воде; нет водоёма рядом — ждёт, пока человек к нему не выйдет
    vec3 at; b.yaw = rng.range(0, TAU);
    b.cool = rng.range(6, 16);
    if (findWater(p, around, r0, std::max(r1, r0 + .5f), waterDepthFor(k.tactic), at)) { b.pos = b.goal = b.home = at; b.M = translate(at) * rotY(b.yaw); }
    else { b.pos = b.goal = b.home = around + vec3(1e5f, 0, 0); b.gone = true; }
  } else place(p, b, around, r0, r1);
}

void Ecosystem::addBeast(const Planet& p, int kind, vec3 around, float r0, float r1, float age) {
  // свободное место или новое
  for (Beast& b : beasts) if (b.gone && b.kind == kind) { revive(p, b, around, r0, r1, age); return; }
  Beast b; b.kind = kind; beasts.push_back(b); revive(p, beasts.back(), around, r0, r1, age);
}

void Ecosystem::spawn(const Planet& p) {
  clear();
  const PlanetDesc& d = p.desc; rng = Rng(d.seed ^ 0xFA0A);
  gravity = d.gravity / 9.81f; temperature = d.tempC; breedT = 0;
  time = 0; grace = 30; calm = 0; nextHunt = rng.range(25, 50); birthTimer = 30; respawnTimer = 30; packTurn = 0; hadHunters = false;
  if (d.life <= .05f) return;
  if (p.water && !p.lava) for (int it = 0; it < 9000 && shore.size() < 160; it++) {   // водопои вокруг места посадки
    float a = rng.range(0, TAU), r = std::sqrt(rng.f()) * 380; float x = p.landing.x + std::cos(a) * r, z = p.landing.z + std::sin(a) * r, y = p.height(x, z);
    if (y > p.waterLevel + .18f && y < p.waterLevel + .9f && p.normal(x, z).y > .85f) shore.push_back({x, y, z});
  }
  bool herbs = d.herbivores > .05f;
  auto addKind = [&](int diet, int tactic, int count, uint32_t seed, bool big = false, int form = -1) {
    BeastKind k = planKind(d, diet, tactic, seed, big, form); k.count = count; kinds.push_back(std::move(k)); lines.emplace_back(); preadapt(d, (int)kinds.size() - 1); return (int)kinds.size() - 1;
  };
  auto herd = [&](int k, float r0, float r1) {
    Beast lead; lead.kind = k; place(p, lead, p.landing, r0, r1); vec3 at = lead.pos;
    for (int i = 0; i < kinds[k].count; i++) addBeast(p, k, at, 1, kinds[k].diet == 1 ? 9 : 15, 1);
  };
  if (herbs) {   // по нескольку стад каждого вида: у корабля, поодаль и далеко
    auto herds = [&](int k, std::initializer_list<std::pair<float, float>> rings) {
      int total = kinds[(size_t)k].count, n = (int)rings.size(), i = 0;
      for (auto& ring : rings) { kinds[(size_t)k].count = (total + n - 1 - i) / n; herd(k, ring.first, ring.second); i++; }
      kinds[(size_t)k].count = total;
    };
    // пять-шесть разных пород: телосложения на одной планете не повторяются
    int order[13] = {0, 1, 2, 3, 4, 5, 6, 7, FM_HOPPER, FM_MAMMOTH, FM_FRILL, FM_CAMEL, FM_STILT}; Rng fr(d.seed ^ 0x51F0);
    for (int i = 12; i > 0; i--) std::swap(order[i], order[fr.irange(0, i)]);
    herds(addKind(0, TC_HERD, clampi((int)d.herbivores + 9, 9, 16), d.seed * 13u, false, order[0]), {{25, 60}, {90, 190}});
    herds(addKind(0, TC_HERD, clampi((int)d.herbivores + 7, 7, 13), d.seed * 13u + 2, false, order[1]), {{35, 90}, {150, 280}});
    herd(addKind(0, TC_HERD, clampi((int)(d.herbivores * .5f) + 5, 5, 9), d.seed * 13u + 3, false, order[2]), 50, 120);
    if (d.life > .25f) {
      herd(addKind(0, TC_HERD, clampi((int)(d.herbivores * .5f) + 5, 5, 9), d.seed * 13u + 4, false, order[3]), 70, 160);
      herd(addKind(0, TC_HERD, clampi((int)(d.herbivores * .6f) + 4, 4, 8), d.seed * 13u + 1, true, order[4]), 100, 230);
      if (d.life > .5f) herd(addKind(0, TC_HERD, 5, d.seed * 13u + 5, false, order[5]), 120, 270);
      if (d.life > .35f) herd(addKind(0, TC_HERD, 4, d.seed * 13u + 6, false, order[6]), 45, 140);
      if (d.life > .45f) herd(addKind(0, TC_HERD, 4, d.seed * 13u + 7, false, order[7]), 80, 210);
    }
  }
  // хищники: чем богаче жизнь, тем разнообразнее
  if (herbs || d.predators > .02f) {
    herd(addKind(1, TC_STALKER, d.life > .5f ? 3 : 2, d.seed * 17u + 5), 90, 200);
    if (d.life > .2f) herd(addKind(1, TC_PACK, clampi((int)d.predators + 4, 4, 6), d.seed * 17u + 6), 130, 260);
    if (d.life > .25f) herd(addKind(1, TC_NIGHT, 3, d.seed * 17u + 7), 120, 250);
    if (d.life > .45f) herd(addKind(1, TC_APEX, 1, d.seed * 17u + 8), 190, 300);
  }
  if (d.pressure > .25f && d.life > .12f) {
    int k = addKind(2, TC_FLOCK, clampi((int)(d.life * d.pressure * 34), 14, 30), d.seed * 19u + 9);
    for (int i = 0; i < kinds[k].count; i++) addBeast(p, k, p.landing, 40, 90, 1);
    if (d.pressure > .75f && d.life > .25f) { int s = addKind(2, TC_SOARER, 3, d.seed * 29u + 4); for (int i = 0; i < 3; i++) addBeast(p, s, p.landing + vec3(rng.range(-250, 250), 0, rng.range(-250, 250)), 0, 1, 1); }
    if (d.pressure > .7f && d.life > .35f) { int v = addKind(2, TC_DIVER, 3, d.seed * 23u + 3); for (int i = 0; i < 3; i++) addBeast(p, v, p.landing + vec3(rng.range(-180, 180), 0, rng.range(-180, 180)), 0, 1, 1); }
  }
  for (Beast& b : beasts) if (b.female && b.age >= 1 && kinds[(size_t)b.kind].diet < 2 && rng.chance(.2f)) { b.pregnant = rng.range(15, 140); b.sire.a = sample(b.kind); b.sire.b = sample(b.kind); }
  if (p.water && liquidWater(d) && d.life > .05f) {   // водная живность: чем богаче жизнь, тем разнообразнее
    auto school = [&](int tactic, int count, uint32_t seed, float spread) {
      BeastKind k = planWater(d, tactic, seed); k.count = count; kinds.push_back(std::move(k)); int kind = (int)kinds.size() - 1; lines.emplace_back(); preadapt(d, kind);
      vec3 at; bool ok = findWater(p, p.landing, 10, 420, waterDepthFor(tactic), at);
      for (int i = 0; i < count; i++) addBeast(p, kind, ok ? at : p.landing, 0, ok ? spread : 420, 1);
    };
    school(TC_SHOAL, clampi((int)(d.life * 45), 18, 34), d.seed * 31u + 1, 5);
    if (d.life > .25f) school(TC_SHOAL, 18, d.seed * 31u + 2, 4);
    if (d.life > .15f) school(TC_JELLY, clampi((int)(d.life * 16), 7, 14), d.seed * 37u + 1, 16);
    if (d.life > .2f) school(TC_SHARK, d.life > .5f ? 2 : 1, d.seed * 41u + 1, 25);
    if (d.life > .25f && d.water > .25f) school(TC_LEVIATHAN, 2, d.seed * 43u + 1, 60);
  }
}

int Ecosystem::alive(int diet) const { int n = 0; for (const Beast& b : beasts) if (b.alive() && kinds[b.kind].diet == diet) n++; return n; }

// ---------------- восприятие ----------------
static bool lineOfSight(const Planet& p, vec3 a, vec3 b) {
  for (int i = 1; i < 6; i++) { vec3 q = lerp(a, b, i / 6.f); if (p.height(q.x, q.z) > q.y) return false; }
  return true;
}

// ---------------- память о человеке ----------------
std::string Ecosystem::memoryText(int kind) const {
  const BeastKind& k = kinds[(size_t)kind]; auto it = memory.find(k.uid);
  if (it == memory.end()) return "вас ещё не знает";
  const Memory& m = it->second; std::string s;
  auto add = [&](const char* t) { if (!s.empty()) s += ", "; s += t; };
  if (m.trust > .5f) add("доверяет вам");
  if (m.fear > .5f) add("очень боится вас"); else if (m.fear > .2f) add("опасается вас");
  if (m.anger > .5f && k.defends) add("озлоблено");
  if (m.guns > .35f) add(k.diet == 1 ? "уклоняется от выстрелов" : "пугается оружия");
  if (m.fire > .4f) add("привыкло к огню");
  if (m.chase > .4f && k.diet == 1) add("считает вас добычей");
  return s.empty() ? "присматривается" : s;
}
bool Ecosystem::feed(int i) {
  if (i < 0 || i >= (int)beasts.size() || !beasts[(size_t)i].alive()) return false;
  Beast& b = beasts[(size_t)i]; if (kinds[(size_t)b.kind].diet != 0) return false;
  Memory& m = mind(b.kind); m.trust = std::min(1.f, m.trust + .3f); m.fear = std::max(0.f, m.fear - .2f); m.anger = std::max(0.f, m.anger - .3f);
  b.hunger = std::max(0.f, b.hunger - .4f); b.state = BS_GRAZE; b.timer = 5;
  calls.push_back({b.pos, kinds[(size_t)b.kind].voice * 1.1f, CALL_VOICE});
  return true;
}
void Ecosystem::lure(vec3 at, float range) {
  for (Beast& b : beasts) {
    const BeastKind& k = kinds[b.kind]; if (!b.alive() || k.diet != 1 || flatDist(b.pos, at) > range) continue;
    b.state = BS_WALK; b.goal = at + vec3(rng.range(-2, 2), 0, rng.range(-2, 2)); b.timer = b.curious = 25; b.target = -2; b.cool = std::max(b.cool, 12.f);
  }
}

void Ecosystem::prick(vec3 mid, vec3 half, float dt) {
  for (int i = 0; i < (int)beasts.size(); i++) {
    Beast& b = beasts[(size_t)i]; const BeastKind& k = kinds[b.kind]; if (!b.alive() || k.diet != 1) continue;
    vec3 d = b.pos - mid; d.y = 0; float l2 = dot(half, half), t = l2 > 0 ? clampf(dot(d, half) / l2, -1, 1) : 0;
    if (length(d - half * t) > k.bodyR * b.scale() + .7f) continue;
    b.hp -= 14 * dt; b.bleed = std::min(2.f, b.bleed + .25f * dt); b.cause = DIE_HUMAN;
    if (b.hp <= 0) { kill(i, DIE_HUMAN); continue; }
    if (b.state != BS_FLEE) { b.state = BS_FLEE; b.timer = 5; b.target = -2; b.cool = 15; b.goal = b.pos + dirTo(mid, b.pos) * 20.f; calls.push_back({b.pos, k.voice * 1.3f, CALL_GROWL}); }
  }
}

void Ecosystem::outbreak(int kind) {
  std::vector<int> ok; for (int i = 0; i < (int)beasts.size(); i++) if (beasts[(size_t)i].alive() && beasts[(size_t)i].kind == kind && !beasts[(size_t)i].immune && beasts[(size_t)i].sick <= 0) ok.push_back(i);
  if (ok.empty()) return;
  beasts[(size_t)ok[rng.next() % ok.size()]].sick = rng.range(40, 75);
  lessons.push_back("В стаде вида " + kinds[(size_t)kind].name + " началась болезнь");
}
void Ecosystem::census() {
  for (Lineage& L : lines) L.alive = L.sickNow = L.mutants = 0;
  for (const Beast& b : beasts) if (b.alive()) { Lineage& L = lines[(size_t)b.kind]; L.alive++; L.sickNow += b.sick > 0; L.mutants += b.dna.shown() != 0; }
  for (Lineage& L : lines) { L.peak = std::max(L.peak, L.alive); L.history.push_back((uint8_t)std::min(255, L.alive)); if (L.history.size() > 30) L.history.erase(L.history.begin()); }
}

void Ecosystem::blast(vec3 at, float radius, float damage, const Prey& me) {
  for (int i = 0; i < (int)beasts.size(); i++) {
    const Beast& b = beasts[(size_t)i]; if (!b.alive()) continue;
    vec3 mid = b.pos + vec3(0, kinds[(size_t)b.kind].hipY * b.scale(), 0); float d = length(mid - at); if (d > radius) continue;
    Hit h; h.beast = i; h.bone = 0; h.point = mid; h.dist = 10;
    wound(h, dirTo(at, mid), damage * (1 - .6f * d / radius), 2.5f, true, me);
  }
  noise(at, 90);
}
void Ecosystem::stunAround(vec3 at, float radius, float seconds) {
  for (Beast& b : beasts) if (b.alive() && flatDist(b.pos, at) < radius) { b.stun = std::max(b.stun, seconds); b.leap = -1; }
}
bool Ecosystem::turretShot(vec3 from, float range, float damage, const Prey& me, vec3& hit) {
  int best = -1; float bd = range;
  for (int i = 0; i < (int)beasts.size(); i++) {
    const Beast& b = beasts[(size_t)i]; if (!b.alive()) continue;
    const BeastKind& k = kinds[(size_t)b.kind]; if (!(k.diet == 1 || (b.state == BS_DEFEND && b.target == -1))) continue;
    float d = flatDist(b.pos, from); if (d < bd) { bd = d; best = i; }
  }
  if (best < 0) return false;
  const Beast& b = beasts[(size_t)best]; hit = b.pos + vec3(0, kinds[(size_t)b.kind].hipY * b.scale(), 0);
  Hit h; h.beast = best; h.bone = 0; h.point = hit; h.dist = bd;
  wound(h, dirTo(from, hit), damage, .2f, false, me);
  return true;
}

// ---------------- шум ----------------
void Ecosystem::noise(vec3 at, float loud) {
  for (Beast& b : beasts) {
    const BeastKind& k = kinds[b.kind]; if (!b.alive() || k.diet >= 2) continue;
    float d = flatDist(b.pos, at); if (d > loud) continue;
    if (k.diet == 0) { if (d < loud * .5f && b.state != BS_FLEE && b.state != BS_DEFEND) { b.state = BS_FLEE; b.timer = rng.range(3, 6); b.goal = b.pos + dirTo(at, b.pos) * 20.f; } continue; }
    if (hunting(b.state) || b.state == BS_FLEE || b.state == BS_EAT || b.hp < maxHp(b) * .5f || b.curious > 0) continue;
    if ((b.state == BS_SLEEP && d > loud * .5f) || !rng.chance(.7f)) continue;
    b.state = BS_WALK; b.goal = at + vec3(rng.range(-5, 5), 0, rng.range(-5, 5)); b.timer = b.curious = d / std::max(k.speed, .5f) + 10; b.target = -2; chain.heard++;
  }
}

// ---------------- решения (несколько раз в секунду) ----------------
void Ecosystem::think(const Planet& p, int i, const Prey& me, bool night) {
  Beast& b = beasts[i]; const BeastKind& k = kinds[b.kind];
  if (b.stun > 0) return;
  float dP = flatDist(b.pos, me.pos);
  float eyeY = k.hipY * b.scale() * 1.15f;
  float view = k.sight * b.gene.sense * vision * (night && !k.nocturnal ? .65f : 1) * (me.crouch ? .55f : 1);
  auto sees = [&](float range, float fovCos) { return me.outside && dP < range && dot(fwdOf(b.yaw), dirTo(b.pos, me.pos)) > fovCos && lineOfSight(p, b.pos + vec3(0, eyeY, 0), me.pos + vec3(0, me.crouch ? .9f : 1.6f, 0)); };
  if (k.diet == 1 && !lamps.empty()) for (const vec3& l : lamps) if (flatDist(l, b.pos) < 13) {
    b.state = BS_FLEE; b.timer = 3; b.target = -2; b.goal = b.pos + dirTo(l, b.pos) * 16.f; b.cool = std::max(b.cool, 4.f); return;
  }
  // сигнальный огонь пугает всех
  Memory& mem = mind(b.kind);
  float fear = (k.tactic == TC_APEX ? 7.f : 15.f) * (1 - .7f * mem.fire);
  for (const Flare& f : flares) if (flatDist(f.pos, b.pos) < fear) {
    if (k.diet == 1 && b.state != BS_FLEE) mem.fire = std::min(1.f, mem.fire + .045f);   // каждый раз чуть менее страшно
    b.state = BS_FLEE; b.timer = 4; b.target = -2; b.goal = b.pos + dirTo(f.pos, b.pos) * 22.f; b.cool = std::max(b.cool, 6.f); return;
  }

  // детёныш держится около матери
  if (b.age < .75f && b.mother >= 0 && b.mother < (int)beasts.size() && b.state != BS_FLEE && b.state != BS_DEFEND && !hunting(b.state)) {
    const Beast& m = beasts[(size_t)b.mother];
    if (m.alive() && m.life == b.motherLife) { float dm = flatDist(m.pos, b.pos); if (dm > 5 && dm < 120) { b.state = BS_WALK; b.goal = m.pos + vec3(rng.range(-2, 2), 0, rng.range(-2, 2)); b.timer = 4; } }
  }
  if (k.diet == 0) {
    bool scared = false; vec3 from;
    if (me.outside) {
      // кого били — шарахаются издалека; кого кормили — подпускают вплотную
      float wary = clampf(1 + mem.fear * 1.3f + (me.ranged ? mem.guns * .7f : 0) - mem.trust * .85f, .12f, 2.6f);
      float r = (me.crouch ? 3.5f : me.noise > 14 ? 19.f : 9.f) * b.gene.sense * (1.3f - b.gene.bold * .6f) * wary * me.stealth;
      if (mem.anger > .55f && k.defends && dP < 9 * me.stealth && b.age >= 1 && grace <= 0) {   // хватит: нападаем сами
        if (b.state != BS_DEFEND) calls.push_back({b.pos, k.voice, CALL_GROWL});
        b.state = BS_DEFEND; b.target = -1; b.timer = 5; return;
      }
      // смелые не бегут, а гонят чужака со своей земли; загнанные в угол бьют все
      if (b.age >= 1 && grace <= 0 && !me.repel && b.cool <= 0 && b.state != BS_DEFEND && flatDist(me.pos, p.ship) >= SAFE && b.hp > maxHp(b) * .35f) {
        float brave = k.aggression * .55f + b.gene.bold * .6f + mem.anger * .5f - mem.trust * .9f - mem.fear * .25f - (k.defense == DF_FLEE ? .2f : 0);
        bool territory = brave > .62f && dP < (6.f + k.aggression * 9.f) * me.stealth * (me.crouch ? .5f : 1.f);
        bool cornered = dP < 3.0f && b.state == BS_FLEE && brave > .25f;
        if (territory || cornered) {
          int busy = 0; for (const Beast& o : beasts) if (o.alive() && o.state == BS_DEFEND && o.target == -1) busy++;
          if (busy < 2) { b.state = BS_DEFEND; b.target = -1; b.timer = 7; calls.push_back({b.pos, k.voice, CALL_GROWL}); return; }
        }
      }
      if (b.state == BS_DEFEND && b.target == -1 && b.timer > 0) return;
      if (dP < r * .6f || sees(r, -.5f)) { scared = true; from = me.pos; }
    }
    int threat = -1; float near_ = 1e9f;
    for (int j = 0; j < (int)beasts.size(); j++) {
      const Beast& o = beasts[(size_t)j]; if (!o.alive() || kinds[o.kind].diet != 1) continue;
      float r = o.state == BS_STALK ? 8.f : hunting(o.state) ? 28.f : o.state == BS_SLEEP ? 6.f : 14.f;
      float od = flatDist(o.pos, b.pos);
      if (od < r * b.gene.sense / visibility(o)) { scared = true; from = o.pos; if (od < near_) { near_ = od; threat = j; } }
    }
    // есть чем ответить и хищник уже рядом — встречаем, а не бежим
    if (threat >= 0 && k.defends && b.age >= 1 && b.hp > maxHp(b) * .4f && near_ < (k.defense == DF_MOB ? 16.f : 7.f) && b.gene.bold > .3f && kinds[beasts[(size_t)threat].kind].tactic != TC_APEX) {
      if (b.state != BS_DEFEND) { b.state = BS_DEFEND; b.target = threat; b.timer = 5; calls.push_back({b.pos, k.voice, CALL_GROWL}); }
      if (k.defense == DF_MOB) for (Beast& o : beasts) if (&o != &b && o.alive() && o.kind == b.kind && o.age >= 1 && o.state != BS_DEFEND && flatDist(o.pos, b.pos) < 22) { o.state = BS_DEFEND; o.target = threat; o.timer = 5; }
      return;
    }
    if (b.state == BS_DEFEND && b.timer > 0) return;
    if (scared) {
      if (b.state != BS_FLEE) {   // тревога: за одним срывается всё стадо
        b.state = BS_FLEE; b.timer = rng.range(4, 7); calls.push_back({b.pos, k.voice * 1.3f, CALL_VOICE});
        for (Beast& o : beasts) if (&o != &b && o.alive() && o.kind == b.kind && o.state != BS_FLEE && o.state != BS_DEFEND && flatDist(o.pos, b.pos) < 30) { o.state = BS_FLEE; o.timer = rng.range(3, 6); o.goal = o.pos + dirTo(from, o.pos) * 20.f; }
      }
      b.goal = b.pos + dirTo(from, b.pos) * 20.f; b.timer = std::max(b.timer, 2.f); return;
    }
    if (b.state == BS_FLEE) { if (b.timer > 0) return; b.state = BS_IDLE; b.timer = 1; }
    if ((b.state == BS_DRINK || b.state == BS_GRAZE || b.state == BS_SLEEP) && b.timer > 0) return;
    if (b.state == BS_WALK && b.timer > 0 && flatDist(b.pos, b.goal) > 1.2f) return;
    if (b.thirst > .65f && shore.empty()) b.thirst = .45f;   // водоёмов нет — пьют росу и сок
    if (b.thirst > .55f && !shore.empty()) {
      vec3 best = shore[0]; for (const vec3& s : shore) if (flatDist(s, b.pos) < flatDist(best, b.pos)) best = s;
      if (flatDist(best, b.pos) < 2.5f) { b.state = BS_DRINK; b.timer = rng.range(5, 9); return; }
      if (flatDist(best, b.pos) < 220) { b.state = BS_WALK; b.goal = best; b.timer = 40; return; }
      b.thirst = .2f;   // вода слишком далеко — хватает росы
    }
    if (night && rng.chance(.75f)) { b.state = BS_SLEEP; b.timer = rng.range(12, 28); return; }
    vec3 centre(0); int n = 0; for (const Beast& o : beasts) if (o.alive() && o.kind == b.kind) { centre += o.pos; n++; }
    if (n) centre = centre * (1.f / n);
    if (n > 1 && flatDist(centre, b.pos) > 22) { b.state = BS_WALK; b.goal = centre + vec3(rng.range(-7, 7), 0, rng.range(-7, 7)); b.timer = 18; return; }
    if (b.hunger > .2f && grassAt(b.pos) < .35f) {   // здесь всё выедено — искать, где гуще
      vec3 best = b.pos; float most = grassAt(b.pos);
      for (int t = 0; t < 10; t++) {
        float a = rng.range(0, TAU), r = rng.range(16, 60); vec3 q = b.pos + vec3(std::cos(a) * r, 0, std::sin(a) * r);
        if (p.water && p.height(q.x, q.z) < p.waterLevel + .2f) continue;
        float g = grassAt(q) + rng.f() * .1f; if (g > most) { most = g; best = q; }
      }
      if (flatDist(best, b.pos) > 1) { b.state = BS_WALK; b.goal = best; b.timer = 25; return; }
    }
    if (b.hunger > .2f && b.state != BS_GRAZE) { b.state = BS_GRAZE; b.timer = rng.range(5, 13); return; }
    b.state = rng.chance(.7f) ? BS_WALK : BS_IDLE; b.timer = rng.range(4, 10);
    float a = rng.range(0, TAU), r = rng.range(3, 14); b.goal = b.pos + vec3(std::cos(a) * r, 0, std::sin(a) * r);
    return;
  }

  // ---- хищник ----
  bool safe = flatDist(me.pos, p.ship) < SAFE;
  if (b.hp < maxHp(b) * clampf(.45f - .3f * b.gene.bold + (k.caution - .5f) * .2f + mem.fear * .3f, .1f, .8f) && b.state != BS_FLEE) { b.state = BS_FLEE; b.timer = 9; b.goal = b.pos + dirTo(me.pos, b.pos) * 30.f; b.target = -2; b.cool = 15; return; }
  if (b.state == BS_FLEE) { if (b.timer > 0) return; b.state = BS_IDLE; b.timer = 2; }
  if (hunting(b.state)) {
    if (b.target == -1) {
      if (!me.outside || safe || dP > k.sight * 1.7f) { b.state = BS_IDLE; b.timer = 6; b.target = -2; b.cool = 8; b.leap = -1; }
    } else if (b.target >= 0 && b.target < (int)beasts.size()) {
      const Beast& o = beasts[b.target];
      if (o.state == BS_DEAD && !o.gone) { b.state = BS_EAT; b.timer = 25; }
      else if (!o.alive() || flatDist(o.pos, b.pos) > k.sight * 1.6f) { b.state = BS_IDLE; b.timer = 4; b.target = -2; }
    } else { b.state = BS_IDLE; b.target = -2; }
    return;
  }
  // одновременно охотится на человека только один вид
  bool engaged = false; for (const Beast& o : beasts) if (o.alive() && o.target == -1 && hunting(o.state) && o.kind != b.kind) engaged = true;
  // пришедший на шум увидел человека; или человек подошёл к чужой еде
  bool eating = b.state == BS_EAT && b.timer > 0 && b.target >= 0 && !beasts[b.target].gone && beasts[b.target].state == BS_DEAD;
  bool provoked = (b.curious > 0 && dP < 30 && sees(30, -.2f)) || (b.state == BS_EAT && me.outside && dP < 9);

  bool sleeper = k.nocturnal ? !night : night;
  bool awake = b.state != BS_SLEEP;
  auto startHunt = [&](int target) {
    b.target = target; b.stamina = 1; b.watched = 0; b.lie = std::min(b.lie, .3f);
    if (k.tactic == TC_STALKER || k.tactic == TC_NIGHT) b.state = BS_STALK;
    else if (k.tactic == TC_APEX) { b.state = BS_ROAR; b.timer = 1.8f; calls.push_back({b.pos, k.voice, CALL_ROAR}); }
    else { b.state = BS_CHASE; calls.push_back({b.pos, k.voice, CALL_GROWL}); }
    if (target == -1) statHunts++;
    if (k.tactic == TC_PACK) for (Beast& o : beasts) if (&o != &b && o.alive() && o.kind == b.kind && !hunting(o.state) && o.hp > maxHp(o) * .4f && flatDist(o.pos, b.pos) < 90) { o.target = target; o.state = BS_CHASE; o.stamina = 1; o.cool = rng.range(.5f, 2.5f); }
  };
  // человек: сначала заметить
  if (me.outside && !safe && (!eating || provoked)) {
    bool intrude = dP < (me.crouch ? 3.5f : 9.f) * (awake ? 1.f : .5f) * (.6f + k.aggression * .8f) * me.stealth;
    if (provoked && !engaged && grace <= 0) { b.curious = 0; startHunt(-1); return; }
    bool allowed = grace <= 0 && !engaged && !me.repel && (calm <= 0 || (intrude && dP < 6));
    bool hungry = b.hunger > (k.nocturnal && night ? .2f : .45f) - mem.chase * .2f + mem.fear * .25f;
    if (allowed && (intrude || (!sleeper && awake && hungry && sees(view * me.stealth, .1f) && rng.chance((me.health < 50 ? .25f : .1f) * (.4f + 1.2f * b.gene.bold) * (.4f + k.aggression * 1.2f) * clampf(1 + mem.chase - mem.fear * .8f, .15f, 2.f))))) { startHunt(-1); return; }
  }
  if (eating) return;
  if (b.curious > 0 && b.state == BS_WALK && flatDist(b.pos, b.goal) > 1.5f) return;   // идёт на шум
  if (sleeper && b.hunger < .8f) { if (b.state != BS_SLEEP || b.timer <= 0) { b.state = BS_SLEEP; b.timer = rng.range(8, 20); } return; }
  if (b.thirst > .85f && !shore.empty() && !hunting(b.state) && b.state != BS_EAT && blood.empty()) {
    vec3 best = shore[0]; for (const vec3& s : shore) if (flatDist(s, b.pos) < flatDist(best, b.pos)) best = s;
    if (flatDist(best, b.pos) < 2.5f) { b.state = BS_DRINK; b.timer = rng.range(5, 9); return; }
    if (flatDist(best, b.pos) < 220) { b.state = BS_WALK; b.goal = best; b.timer = 40; return; }
    b.thirst = .2f;
  }
  if (b.thirst > .85f && shore.empty()) b.thirst = .5f;   // на сухих мирах хватает росы
  if (b.hunger > .3f) {
    int carcass = -1; float cd = 1e9f;
    for (int j = 0; j < (int)beasts.size(); j++) {
      const Beast& o = beasts[j]; if (o.gone || o.state != BS_DEAD) continue;
      float d = flatDist(o.pos, b.pos);   // запах расходится не сразу
      if (d < (o.deadFor > 12 ? 110.f : 30.f) * b.gene.sense && d < cd) { cd = d; carcass = j; }
    }
    if (carcass >= 0) {
      if (cd > 40 && beasts[carcass].marked && b.target != carcass) chain.scented++;
      b.state = BS_EAT; b.target = carcass; b.timer = 30 + cd * .5f; return;
    }
  }
  if (b.hunger > .5f && b.cool <= 0) {
    int best = -1; float score = k.sight * b.gene.sense * vision;
    for (int j = 0; j < (int)beasts.size(); j++) {
      const Beast& o = beasts[j]; if (!o.alive() || kinds[o.kind].diet != 0 || flatDist(o.pos, p.ship) < SAFE) continue;
      // легче взять того, кто заметен, медлителен, молод или ранен
      float s = flatDist(o.pos, b.pos) / visibility(o) * mobility(o) * mobility(o) * (o.hp < maxHp(o) * .6f ? (o.marked ? .35f : .55f) : 1) * (o.age < .8f ? .65f : 1) * (kinds[o.kind].defends && k.tactic != TC_APEX && k.tactic != TC_PACK ? 2.2f : 1);
      if (s < score) { score = s; best = j; }
    }
    if (best >= 0) { startHunt(best); return; }
  }
  if (b.timer <= 0 || (b.state == BS_WALK && flatDist(b.pos, b.goal) < 1.5f)) {
    if (b.state != BS_WALK) {
      b.state = BS_WALK; b.timer = rng.range(8, 18); float a = rng.range(0, TAU), r = rng.range(6, 30);
      if (rng.chance(.25f)) b.home += vec3(rng.range(-40, 40), 0, rng.range(-40, 40));
      b.goal = b.home + vec3(std::cos(a) * r, 0, std::sin(a) * r);
    } else { b.state = BS_IDLE; b.timer = rng.range(2, 7); }
  }
}

// ---------------- укусы, раны, смерть ----------------
void Ecosystem::kill(int i, int cause) {
  Beast& b = beasts[i]; const BeastKind& k = kinds[b.kind];
  b.cause = (uint8_t)cause; b.pregnant = -1; lines[(size_t)b.kind].died[cause]++;
  b.state = BS_DEAD; b.hp = 0; b.deadFor = 0; b.meat = std::max(1.f, std::round(k.meat * (.4f + .6f * b.age))); b.target = -2; b.leap = -1; b.speed = 0; b.lie = 0; b.crouch = 0; b.bleed = 1;
  // с этого мгновения телом управляет физика: что было на ходу, то и несёт дальше, плюс подкос набок
  if (k.diet == 3) { b.rag.reset(); calls.push_back({b.pos, k.voice * .7f, CALL_DEATH}); statKills++; return; }   // всплывает брюхом вверх
  b.rag = makeRagdoll(k, b, b.M, fwdOf(b.yaw) * (k.diet == 2 ? b.speed * .6f : b.speed));
  vec3 across{std::cos(b.yaw), 0, -std::sin(b.yaw)};
  pushRagdoll(*b.rag, b.pos + vec3(0, (k.hipY + k.bodyR) * b.scale(), 0), across * (-b.roll * (1.1f + k.size * .4f)), (k.bodyR * 3 + k.hipY * .7f) * b.scale());
  vec3 origin = vec3(b.pos.x, b.pos.y, b.pos.z);
  if (b.bones.size() == k.bones.size() * 2) ragdollBones(k, *b.rag, b.scale(), origin, b.bones.data());
  calls.push_back({b.pos, k.voice * .7f, CALL_DEATH}); statKills++;
}

// точку попадания прижимаем к поверхности тела вокруг кости (в позе привязки)
static vec3 onSkin(const Bone& bn, vec3 p) {
  vec3 ab = bn.b - bn.a; float l2 = dot(ab, ab), t = l2 > 1e-8f ? saturate(dot(p - bn.a, ab) / l2) : 0;
  vec3 c = bn.a + ab * t, d = p - c; float l = length(d);
  return l > 1e-4f ? c + d * (lerpf(bn.ra, bn.rb, t) / l) : p;
}

void Ecosystem::bite(int attacker, int victim, float damage) {
  Beast& a = beasts[attacker]; Beast& v = beasts[victim]; const BeastKind& k = kinds[v.kind];
  vec3 point = v.pos + vec3(0, k.hipY * v.scale(), 0) + dirTo(v.pos, a.pos) * (k.bodyR * v.scale());
  if (k.defense == DF_ARMOR) damage *= .45f;
  if (k.defense == DF_SPINES && a.alive()) { a.hp -= 7; a.bleed = std::min(2.f, a.bleed + .25f); if (a.hp <= 0) kill(attacker, DIE_HUNTED); }
  v.hp -= damage; v.bleed = std::min(2.f, v.bleed + damage / 30);
  if (v.wounds.size() < 10) {
    mat4 M = drawMatrix(v) * v.bones[1]; vec3 at = (inverse(M) * vec4(point, 1)).xyz() + rng.onSphere() * (k.bodyR * .6f);
    at = onSkin(k.bones[1], at); v.roll = at.x > 0 ? 1.f : -1.f; v.wounds.push_back({1, at, rng.range(.08f, .15f) * k.size}); v.woundRev++;
  }
  blood.push_back({point, dirTo(a.pos, v.pos), 1});
  if (v.hp <= 0) { kill(victim, DIE_HUNTED); return; }
  v.cause = DIE_HUNTED;
  if ((k.defends || v.gene.bold > .55f) && v.hp > maxHp(v) * .4f && rng.chance(.3f + .5f * v.gene.bold)) { v.state = BS_DEFEND; v.target = attacker; v.timer = 4; }
  else { v.state = BS_FLEE; v.timer = 5; v.goal = v.pos + dirTo(a.pos, v.pos) * 20.f; }
}

mat4 Ecosystem::drawMatrix(const Beast& b) const { return b.state == BS_DEAD ? translate(b.pos) : b.M; }

bool Ecosystem::raycast(vec3 eye, vec3 dir, float range, Hit& out, float fatten) const {
  float best = range; bool found = false;
  for (int i = 0; i < (int)beasts.size(); i++) {
    const Beast& b = beasts[i]; if (b.gone) continue;
    const BeastKind& k = kinds[b.kind]; float s = b.scale();
    mat4 M = drawMatrix(b); vec3 c = (M * vec4(0, k.hipY, 0, 1)).xyz();
    float R = (k.bodyLen + k.hipY + k.size) * s + fatten, tc = dot(c - eye, dir);
    if (tc < -R || tc - R > best || length(eye + dir * tc - c) > R) continue;
    for (int j = 0; j < (int)k.bones.size(); j++) {
      mat4 W = j < (int)b.bones.size() ? M * b.bones[j] : M;
      vec3 a = (W * vec4(k.bones[j].a, 1)).xyz(), e = (W * vec4(k.bones[j].b, 1)).xyz();
      float rad = std::max(k.bones[j].ra, k.bones[j].rb) * s * .95f + fatten;
      // ближайшие точки луча и отрезка кости
      vec3 u = e - a, w = eye - a; float uu = dot(u, u), ud = dot(u, dir), uw = dot(u, w), dw = dot(dir, w);
      float den = uu - ud * ud, q = den > 1e-6f ? clampf((uw - ud * dw) / den, 0, 1) : 0;
      float t = std::max(0.f, dot(a + u * q - eye, dir)); float dist = length(eye + dir * t - (a + u * q));
      if (dist > rad) continue;
      float enter = std::max(0.f, t - std::sqrt(rad * rad - dist * dist));
      if (enter < best) { best = enter; out.beast = i; out.bone = j; out.dist = enter; out.point = eye + dir * enter; found = true; }
    }
  }
  return found;
}

bool Ecosystem::wound(const Hit& h, vec3 dir, float damage, float stun, bool fromPlayer, const Prey& me) {
  if (h.beast < 0 || h.beast >= (int)beasts.size()) return false;
  Beast& b = beasts[h.beast]; const BeastKind& k = kinds[b.kind]; if (b.gone) return false;
  bool head = k.diet < 2 && (h.bone == 3 || h.bone == 4);
  if (head) damage *= 1.8f;
  else if (k.defense == DF_ARMOR && b.state != BS_DEAD) damage *= .45f;
  if (fromPlayer && k.defense == DF_SPINES && b.state != BS_DEAD && !me.ranged && h.dist < 4) thorns += 5;
  float r = clampf(.055f + damage * .003f, .07f, .2f) * clampf(k.size, .7f, 1.4f);
  int bone = h.bone < (int)b.bones.size() / 2 ? h.bone : 1;
  mat4 W = drawMatrix(b) * b.bones[bone]; vec3 at = onSkin(k.bones[bone], (inverse(W) * vec4(h.point, 1)).xyz());
  if (b.state != BS_DEAD && std::fabs(at.x) > k.bodyR * .3f) b.roll = at.x > 0 ? 1.f : -1.f;
  if (b.wounds.size() < 14) b.wounds.push_back({bone, at, r}); else b.wounds[rng.next() % b.wounds.size()] = {bone, at, r};
  b.woundRev++;
  if (fromPlayer) b.marked = true;
  if (b.state != BS_DEAD) b.cause = fromPlayer ? DIE_HUMAN : DIE_HUNTED;
  blood.push_back({h.point, dir, clampf(damage / 18, .35f, 2.2f)});
  float punch = clampf(damage * .11f / (k.size * k.size), .3f, 4.5f);
  if (b.state == BS_DEAD) { if (b.rag) pushRagdoll(*b.rag, h.point, dir * punch + vec3(0, punch * .25f, 0), .35f + k.size * .25f); return false; }
  b.hp -= damage; b.bleed = std::min(2.f, b.bleed + damage / 28);
  if (fromPlayer && k.diet < 2) {   // вид делает выводы
    Memory& m = mind(b.kind); bool fatal = b.hp <= 0;
    m.fear = std::min(1.f, m.fear + (fatal ? .18f : .06f)); m.anger = std::min(1.f, m.anger + (fatal ? .16f : .09f)); m.trust = std::max(0.f, m.trust - .45f);
    if (me.ranged) m.guns = std::min(1.f, m.guns + (fatal ? .2f : .07f));
    m.chase = std::max(0.f, m.chase - (fatal ? .25f : .05f));
    if (m.fear > .5f && !(m.told & 1)) { m.told |= 1; lessons.push_back(k.name + ": вид понял, что вы опасны"); }
    if (m.guns > .35f && !(m.told & 2)) { m.told |= 2; lessons.push_back(k.name + (k.diet == 1 ? ": научились уклоняться от выстрелов" : ": теперь шарахаются от оружия")); }
    if (m.anger > .55f && k.defends && !(m.told & 4)) { m.told |= 4; lessons.push_back(k.name + ": стадо озлобилось и нападёт первым"); }
    if (fatal && k.tactic == TC_PACK && m.fear > .45f) for (Beast& o : beasts) if (&o != &b && o.alive() && o.kind == b.kind && hunting(o.state)) { o.state = BS_FLEE; o.timer = 8; o.target = -2; o.cool = 25; o.goal = o.pos + dirTo(me.pos, o.pos) * 30.f; }
  }
  b.stun = std::max(b.stun, stun * (k.tactic == TC_APEX ? .3f : 1));
  if (k.diet < 2) b.pos += flat(dir) * clampf(damage * .004f / k.size, 0, .35f);
  if (b.hp <= 0) { kill(h.beast, b.cause); if (b.rag) pushRagdoll(*b.rag, h.point, dir * punch + vec3(0, punch * .25f, 0), .4f + k.size * .35f); return true; }
  if (!fromPlayer) return false;
  if (b.stun > 0) b.leap = -1;
  const float full = maxHp(b);
  if (b.hp < full * .6f && !(k.diet == 0 && k.defends && b.hp > full * .35f)) chain.fled++;
  if (k.diet == 0) {
    if ((k.defends || (k.diet == 0 && b.gene.bold > .45f)) && b.hp > full * .35f) { b.state = BS_DEFEND; b.target = -1; b.timer = 6; calls.push_back({b.pos, k.voice, CALL_GROWL}); }
    else { b.state = BS_FLEE; b.timer = 7; b.goal = b.pos + dirTo(me.pos, b.pos) * 25.f; }
    for (Beast& o : beasts) if (&o != &b && o.alive() && o.kind == b.kind && flatDist(o.pos, b.pos) < 30 && o.state != BS_DEFEND) { o.state = BS_FLEE; o.timer = 5; o.goal = o.pos + dirTo(me.pos, o.pos) * 22.f; }
  } else if (k.diet == 1) {
    if (b.hp < full * .3f) { b.state = BS_FLEE; b.timer = 9; b.target = -2; b.goal = b.pos + dirTo(me.pos, b.pos) * 30.f; b.cool = 15; }
    else { if (!hunting(b.state) || b.target != -1) { b.state = BS_CHASE; calls.push_back({b.pos, k.voice, CALL_GROWL}); } b.target = -1; b.stamina = std::max(b.stamina, .6f); b.cool = std::max(b.cool, .6f); if (b.state == BS_WINDUP || b.state == BS_POUNCE) b.state = BS_CHASE; }
  } else if (k.tactic == TC_SHARK && b.hp > full * .45f) { b.target = -1; b.state = BS_CHASE; b.cool = std::min(b.cool, 1.f); }
  else { b.state = BS_FLEE; b.timer = 8; b.target = -2; b.cool = 20; if (k.tactic == TC_SHOAL) for (Beast& o : beasts) if (o.alive() && o.kind == b.kind) { o.state = BS_FLEE; o.timer = 5; } }
  return false;
}

bool Ecosystem::harvest(int i) {
  if (i < 0 || i >= (int)beasts.size()) return false;
  Beast& b = beasts[i]; if (b.gone || b.state != BS_DEAD || b.meat < .5f) return false;
  b.meat -= 1; if (b.meat < .5f) b.gone = true;
  return true;
}

// ---------------- движение: тело на ногах, нейросеть переставляет лапы ----------------
void Ecosystem::move(const Planet& p, Beast& b, const BeastKind& k, float dt, float want, const Prey& me) {
  float sc = b.scale(), L = std::max(k.hipY * sc, .1f), g = std::max(p.desc.gravity, 1.f), unitT = std::sqrt(L / g), unitV = std::sqrt(g * L);
  if (b.fresh) { gait::reset(k.body, b.gait); b.gait.phase = rng.f(); b.acc = 0; b.speed = 0; b.fresh = false; }
  float yaw0 = b.yaw;
  vec3 dir{b.goal.x - b.pos.x, 0, b.goal.z - b.pos.z};
  bool urgent = hunting(b.state) || b.state == BS_FLEE || b.state == BS_DEFEND;
  if (length(dir) > .2f && (want > 0 || urgent || b.state == BS_EAT)) {
    float rate = (b.state == BS_WINDUP || b.state == BS_ROAR ? 6.f : urgent ? 3.6f : 1.6f) * dt;
    b.yaw += clampf(angDiff(std::atan2(dir.x, dir.z), b.yaw), -rate, rate);
  }
  float dyaw = angDiff(b.yaw, yaw0);
  // ускорение, торможение и крен на повороте получаются из физики
  gait::Cmd cmd; cmd.v = clampf(want / unitV, 0.f, 2.0f);
  if (flatDist(me.pos, b.pos) < 150) {
    cmd.turn = dt > 0 ? clampf(b.speed * dyaw / dt / g, -.25f, .25f) : 0.f;
    gait::State& s = b.gait;
    for (int i = 0; i < k.legs; i++) {
      const auto& lg = k.leg[(size_t)i];
      if (s.stance[i]) s.fx[i] += dyaw * lg.foot.x / std::max(k.hipY, .1f);   // опорная стопа стоит на месте, пока тело поворачивается
      vec4 local(lg.foot.x, 0, lg.foot.z + (s.fx[i] - k.body.hipX(i)) * k.hipY, 1);
      vec3 w = (b.M * local).xyz();
      cmd.gz[i] = clampf((p.height(w.x, w.z) - w.y) / L, -.22f, .22f);
    }
    b.acc += std::min(dt, .2f) / unitT;
    for (int n = 0; n < 48 && b.acc >= gait::STEP; n++, b.acc -= gait::STEP) gait::step(k.body, s, cmd, GAIT_NET);
    b.acc = std::min(b.acc, gait::STEP);   // при очень низком FPS не копить долг
    if (!(std::fabs(s.pitch) < .7f && std::fabs(s.roll) < .7f && s.z > .45f && s.z < 1.45f)) { float v = s.v, ph = s.phase; gait::reset(k.body, s); s.v = v; s.phase = ph; }
  } else b.gait.v += clampf(cmd.v - b.gait.v, -dt / unitT * .4f, dt / unitT * .4f);   // далеко — без физики
  b.speed = b.gait.v * unitV;
  float speed = b.leap >= 0 ? std::max(want, b.speed) : b.speed;   // в прыжке несёт инерция
  vec3 fwd = fwdOf(b.yaw);
  vec3 next = b.pos + fwd * (speed * dt);
  p.collide(next, std::max(.2f, k.bodyR * sc));   // не сквозь деревья и камни
  float ny = p.height(next.x, next.z);
  bool blocked = (p.water && ny < p.waterLevel + .15f) || p.normal(next.x, next.z).y < .68f;
  if (blocked) { b.yaw += 2.2f * dt + .15f; b.gait.v *= .5f; b.speed *= .5f; b.goal = b.home; if (b.state == BS_FLEE) b.goal = b.pos - fwd * 12.f; }
  else b.pos = {next.x, ny, next.z};
  if (k.diet == 1) { float d = flatDist(b.pos, p.ship); if (d < SAFE) { vec3 out = dirTo(p.ship, b.pos); b.pos += out * (SAFE - d); b.pos.y = p.height(b.pos.x, b.pos.z); } }
  // не проходить сквозь человека
  if (me.outside) { vec3 d = flat(b.pos - me.pos); float l = length(d), minD = k.bodyLen * .5f * sc + .45f; if (l < minD && l > .01f) b.pos += d * ((minD - l) / l); }
  float half = k.bodyLen * .5f * sc;
  float yf = p.height(b.pos.x + fwd.x * half, b.pos.z + fwd.z * half), yb = p.height(b.pos.x - fwd.x * half, b.pos.z - fwd.z * half);
  float arc = b.leap >= 0 ? std::sin(PI * saturate(b.leap)) * k.size * .65f : 0;
  float pitch = clampf(std::atan2(yf - yb, k.bodyLen * sc + .01f), -.45f, .45f) + (b.leap >= 0 ? std::cos(PI * saturate(b.leap)) * .35f : 0);
  b.pitch = lerpf(b.pitch, pitch, std::min(1.f, dt * (b.leap >= 0 ? 14 : 6)));
  b.M = translate(b.pos + vec3(0, arc, 0)) * rotY(b.yaw) * rotX(-b.pitch) * scale(vec3(sc));
}

// ---------------- действия (каждый кадр) ----------------
void Ecosystem::act(const Planet& p, int i, float dt, const Prey& me, Events& ev) {
  Beast& b = beasts[i]; const BeastKind& k = kinds[b.kind];
  b.timer -= dt; b.cool -= dt; b.stun = std::max(0.f, b.stun - dt); b.bite = std::max(0.f, b.bite - dt * 2.5f);
  const Genes& g = b.gene; float stress = thermalStress(b);
  float burn = g.metab * std::pow(g.size, .8f) * std::max(.6f, 1 + (g.speed - 1) * .6f + (g.sense - 1) * .3f) * (1 + stress * .7f) * (b.pregnant >= 0 ? 1.35f : 1);
  b.hunger = std::min(1.f, b.hunger + dt / (k.diet == 1 ? 260.f : 200.f) * burn * (b.state == BS_SLEEP ? .3f : 1));
  b.thirst = std::min(1.f, b.thirst + dt / (320.f + rain * 600) * (1 + std::max(0.f, g.coat - lines[(size_t)b.kind].idealCoat) * 1.2f));
  b.age = std::min(1.f, b.age + dt / 260.f);
  // усталость копится на бегу и проходит на отдыхе
  if (b.speed > k.speed * 1.7f) b.fatigue = std::min(1.f, b.fatigue + dt / (55.f * g.metab) * (1 + exposure(b) + std::max(0.f, b.hunger - .6f) * 2));
  else b.fatigue = std::max(0.f, b.fatigue - dt / (b.state == BS_SLEEP ? 25.f : b.speed < .2f ? 45.f : 110.f) * (b.hunger > .9f ? .4f : 1.f));
  float full = maxHp(b) * (.5f + .5f * b.age);
  if (b.hp < full && b.bleed < .2f && b.hunger < .92f && b.thirst < .92f && stress < .35f) b.hp = std::min(full, b.hp + dt * full * .006f * g.metab);

  bool human = b.target == -1;
  int tgt = b.target >= 0 && b.target < (int)beasts.size() && !beasts[b.target].gone ? b.target : -1;
  vec3 tp = human ? me.pos : tgt >= 0 ? beasts[tgt].pos : b.goal;
  float d = flatDist(b.pos, tp);
  float reach = reachOf(k, b) + (human ? .35f : tgt >= 0 ? kinds[beasts[tgt].kind].bodyR * beasts[tgt].scale() : 0);
  auto strike = [&](float mult) {
    b.bite = 1;
    if (human) {
      ev.damage += k.bite * mult; ev.attacker = b.kind; statAttacks++;
      blood.push_back({me.pos + vec3(0, 1.05f, 0) + dirTo(me.pos, b.pos) * .3f, dirTo(b.pos, me.pos), clampf(k.bite / 14, .4f, 1.5f)});
    } else if (tgt >= 0 && beasts[tgt].alive()) bite(i, tgt, k.bite * mult * 2.4f);
  };
  auto giveUp = [&]() { b.state = BS_IDLE; b.timer = rng.range(3, 6); b.cool = rng.range(10, 20); b.target = -2; b.leap = -1; b.hunger = std::max(0.f, b.hunger - .15f); };

  float want = 0;
  switch (b.state) {
    case BS_WALK: want = k.speed; if (flatDist(b.pos, b.goal) < 1) { b.state = BS_IDLE; b.timer = rng.range(2, 6); want = 0; } break;
    case BS_GRAZE: { float grass_ = grassAt(b.pos); b.hunger = std::max(0.f, b.hunger - dt * .06f * grass_); graze(b.pos, dt * .009f * g.size); if (grass_ < .12f) b.timer = 0; } break;
    case BS_DRINK: b.thirst = std::max(0.f, b.thirst - dt * .16f); break;
    case BS_FLEE: want = k.run * .85f; break;
    case BS_DEFEND:
      if (b.target == -2 || (!human && tgt < 0) || (human && !me.outside)) { b.state = BS_IDLE; break; }
      b.goal = tp; want = k.run * .8f;
      if (b.leap >= 0) {   // прыжок на обидчика
        b.leap += dt / .55f; want = k.run * 1.5f;
        if (!b.struck && d < reach + .5f) { b.struck = true; strike(1.2f); }
        if (b.leap >= 1) { b.leap = -1; b.cool = 1.8f; }
      } else if (d > reach + .9f && d < reach + 4.5f && b.cool <= 0 && std::fabs(angDiff(std::atan2(tp.x - b.pos.x, tp.z - b.pos.z), b.yaw)) < .6f) {
        b.leap = 0; b.struck = false; calls.push_back({b.pos, k.voice * 1.2f, CALL_GROWL});
      } else if (d < reach + (k.defense == DF_KICK ? .5f : 0)) {
        want = 0;
        if (b.cool <= 0) {
          strike(1); b.cool = 1.6f;
          if (tgt >= 0 && beasts[(size_t)tgt].alive()) { Beast& o = beasts[(size_t)tgt]; o.stun = std::max(o.stun, k.defense == DF_CHARGE || k.defense == DF_KICK ? 1.2f : .4f); o.pos += dirTo(b.pos, o.pos) * (k.defense == DF_CHARGE ? .8f : .3f); if (o.hp < maxHp(o) * .55f && o.alive()) { o.state = BS_FLEE; o.timer = 6; o.target = -2; o.cool = 14; o.goal = o.pos + dirTo(b.pos, o.pos) * 25.f; b.state = BS_IDLE; b.target = -2; b.timer = 2; } }
        }
      }
      if (b.timer <= 0 && b.leap < 0) { b.state = BS_FLEE; b.timer = 4; b.target = -2; b.cool = 9; b.goal = b.pos + dirTo(tp, b.pos) * 20.f; }
      break;
    case BS_STALK:
      b.goal = tp; want = k.speed * .7f;
      if (human) {   // замирает, пока на него смотрят
        vec3 to = b.pos + vec3(0, k.hipY * .6f, 0) - (me.pos + vec3(0, 1.6f, 0));
        bool looked = d < 30 && dot(me.look, normalize(to)) > .9f;
        b.watched = looked ? b.watched + dt : std::max(0.f, b.watched - dt);
        if (looked) want = 0;
        if (mind(b.kind).guns > .35f && me.ranged && d > 12) b.goal = me.pos - flat(me.look) * 9.f;   // заходит со спины
      }
      if (d < 10.5f || b.watched > 2.4f) { b.state = BS_CHASE; b.stamina = 1; calls.push_back({b.pos, k.voice, CALL_GROWL}); }
      break;
    case BS_ROAR: b.goal = tp; if (b.timer <= 0) b.state = BS_CHASE; break;
    case BS_CHASE: {
      b.goal = tp; want = k.run;
      b.stamina -= dt / (k.tactic == TC_APEX ? 10.f : 15.f) / (human ? 1 + mind(b.kind).chase * .8f : 1.f);
      if (human && me.ranged && mind(b.kind).guns > .35f && d > 5) {   // под прицелом мечется из стороны в сторону
        vec3 to = dirTo(me.pos, b.pos);
        if (dot(me.look, to) > .96f) b.goal = tp + vec3(-to.z, 0, to.x) * (std::sin(b.t * 2.6f + i) * (4 + 5 * mind(b.kind).guns));
      }
      bool turn = k.tactic != TC_PACK || packTurn <= 0;
      if (d < reach + 2.0f + k.size * 1.6f && b.cool <= 0 && turn && std::fabs(angDiff(std::atan2(tp.x - b.pos.x, tp.z - b.pos.z), b.yaw)) < .7f) {
        b.state = BS_WINDUP; b.timer = k.tactic == TC_APEX ? .6f : .4f; if (k.tactic == TC_PACK) packTurn = 1.3f; calls.push_back({b.pos, k.voice * 1.15f, CALL_GROWL});
      } else if (d < reach + 1.2f) want = k.speed * .5f;
      if (b.stamina <= 0) giveUp();
    } break;
    case BS_CIRCLE: {
      b.orbit += dt * clampf(k.run * .45f / 6.f, .3f, .9f) * ((i & 1) ? 1.f : -1.f);
      float R = 4.5f + k.size * 2;
      b.goal = tp + vec3(std::cos(b.orbit), 0, std::sin(b.orbit)) * R; want = k.run * .62f;
      b.stamina -= dt / 30.f;
      if (b.timer <= 0 && b.cool <= 0 && (k.tactic != TC_PACK || packTurn <= 0)) b.state = BS_CHASE;
      if (b.stamina <= 0) giveUp();
    } break;
    case BS_WINDUP:
      b.goal = tp;
      if (b.timer <= 0) { b.state = BS_POUNCE; b.timer = .52f; b.leap = 0; b.struck = false; b.goal = tp + dirTo(b.pos, tp) * 1.2f; }
      break;
    case BS_POUNCE:
      b.leap = saturate(1 - b.timer / .52f);
      want = clampf(flatDist(b.pos, b.goal) / std::max(b.timer, .1f), k.run, k.run * 1.6f);
      if (!b.struck && d < reach + .15f) { b.struck = true; strike(k.tactic == TC_STALKER ? 1.25f : 1); }
      if (b.timer <= 0) {
        b.leap = -1; b.cool = rng.range(1.8f, 3.4f);
        if (k.tactic == TC_PACK || k.tactic == TC_STALKER || k.tactic == TC_NIGHT) { b.state = BS_CIRCLE; b.timer = b.cool; b.orbit = std::atan2(b.pos.z - tp.z, b.pos.x - tp.x); }
        else b.state = BS_CHASE;
      }
      break;
    case BS_EAT:
      if (tgt < 0 || beasts[tgt].state != BS_DEAD) { b.state = BS_IDLE; b.target = -2; break; }
      b.goal = tp;
      if (d > reach * .85f) want = k.speed * 1.2f;
      else {
        b.hunger = std::max(0.f, b.hunger - dt * .06f); b.fed = std::min(2.f, b.fed + dt * .07f); beasts[tgt].meat -= dt * .05f;
        if (beasts[tgt].sick > 0 && !b.immune && rng.chance(dt * .02f)) b.sick = rng.range(30, 60);   // заразился от падали b.bite = .35f + .3f * std::sin(b.t * 6);
        if (beasts[tgt].rag && rng.chance(dt * 1.2f)) { vec3 at = beasts[tgt].rag->p[rng.chance(.5f) ? 1 : 2]; pushRagdoll(*beasts[tgt].rag, at, dirTo(at, b.pos) * 1.3f + vec3(0, .8f, 0), .5f); }   // рвёт тушу
        if (beasts[tgt].meat < .5f) { beasts[tgt].gone = true; b.state = BS_IDLE; }
        if (b.hunger < .05f) { b.state = BS_IDLE; b.timer = 8; b.target = -2; }
      }
      break;
    default: break;
  }
  want *= mobility(b);
  if (b.stun > 0) want = 0;
  if (b.state != BS_DEFEND && b.state != BS_POUNCE) b.leap = -1;
  if (k.form == FM_HOPPER && b.leap < 0 && want > k.speed * .5f && b.stun <= 0 && b.state != BS_DEFEND) b.leap = std::fmod(b.t * 1.5f + i * .13f, 1.f);   // скачет
  b.crouch += clampf((b.state == BS_STALK ? .8f : b.state == BS_WINDUP ? 1.f : b.stun > 0 ? .35f : 0.f) - b.crouch, -dt * 4, dt * 4);
  b.lie += clampf((b.state == BS_SLEEP ? 1.f : 0.f) - b.lie, -dt * 1.4f, dt * .6f);
  bool headDown = b.state == BS_GRAZE || b.state == BS_DRINK || (b.state == BS_EAT && want == 0);
  b.head += clampf((headDown ? 1.f : 0.f) - b.head, -dt * 1.6f, dt * .9f);
  if (b.lie > .25f) want = 0;
  move(p, b, k, dt, want, me);
  if (human && hunting(b.state)) {
    if (me.running && dot(flat(me.look), dirTo(b.pos, me.pos)) > .3f) { Memory& m = mind(b.kind); m.chase = std::min(1.f, m.chase + dt * .03f); }
    ev.hunters++;
    float l = flatDist(b.pos, me.pos);   // крадущегося датчик ловит только вблизи
    if (l < ev.nearest && (b.state != BS_STALK || l < 14)) { ev.nearest = l; ev.nearestPos = b.pos; ev.nearestKind = b.kind; }
  }
}

// ---------------- летуны ----------------
void Ecosystem::flock(const Planet& p, int i, float dt, const Prey& me, Events& ev) {
  Beast& b = beasts[i]; const BeastKind& k = kinds[b.kind];
  b.timer -= dt; b.cool -= dt; b.bite = std::max(0.f, b.bite - dt * 2.5f); b.stun = std::max(0.f, b.stun - dt);
  b.phase += dt * (k.tactic == TC_SOARER ? 1.5f : 6.5f / std::max(.4f, k.size * .9f)) * (b.state == BS_CHASE ? .35f : 1);
  bool diver = k.tactic == TC_DIVER;
  float ground = std::max(p.height(b.pos.x, b.pos.z), p.water ? p.waterLevel : -1000.f);
  vec3 target; float speed = diver ? 9.f : b.speed;
  if (!diver) speed = 7 + (i % 3);
  bool safe = flatDist(me.pos, p.ship) < SAFE;
  for (const Flare& f : flares) if (length(f.pos - b.pos) < 18) { b.state = BS_FLEE; b.timer = 4; b.target = -2; b.cool = 15; }
  if (diver && b.state == BS_CHASE) {   // пике
    if (!me.outside || safe) { b.state = BS_IDLE; b.target = -2; b.cool = 10; }
    target = me.pos + vec3(0, 1.4f, 0); speed = 17;
    if (length(target - b.pos) < .9f + k.size * .3f) {
      ev.damage += k.bite; ev.attacker = b.kind; statAttacks++; b.bite = 1;
      blood.push_back({me.pos + vec3(0, 1.5f, 0), dirTo(b.pos, me.pos), .5f});
      b.state = BS_FLEE; b.timer = 4; b.cool = rng.range(14, 30); b.target = -2;
    } else if (b.timer <= 0) { b.state = BS_FLEE; b.timer = 3; b.cool = 12; b.target = -2; }
  } else if (b.state == BS_FLEE) {
    target = b.pos + dirTo(me.pos, b.pos) * 20.f + vec3(0, 12, 0); speed *= 1.3f;
    if (b.timer <= 0) b.state = BS_IDLE;
  } else if (diver) {
    float rad = 18.f + 10 * std::sin(b.t * .13f + (float)i);
    bool stalking = b.target == -1 && me.outside && !safe;
    vec3 centre = stalking ? me.pos + vec3(0, 24, 0) : b.home;
    float ang = b.t * speed / rad + (float)i * 1.3f;
    target = centre + vec3(std::cos(ang) * rad, std::sin(b.t * .31f + (float)i) * 5, std::sin(ang) * rad);
    target.y = std::max(target.y, std::max(p.height(target.x, target.z), p.water ? p.waterLevel : -1000.f) + 9);
    if (stalking) { if (b.timer <= 0 && flatDist(b.pos, me.pos) < 45) { b.state = BS_CHASE; b.timer = 5; calls.push_back({b.pos, k.voice, CALL_GROWL}); } }
    else if (b.target == -1) b.target = -2;
    else if (b.cool <= 0 && grace <= 0 && calm <= 0 && me.outside && !safe && flatDist(b.pos, me.pos) < 90) { b.target = -1; b.timer = rng.range(5, 9); statHunts++; calls.push_back({b.pos, k.voice, CALL_VOICE}); }
  } else {
    // стая и исполины: общая точка медленно ходит по кругу, каждый держится на своём месте около неё
    bool giant = k.tactic == TC_SOARER;
    int lead = i; if (!giant) for (int j = 0; j < i; j++) if (beasts[j].kind == b.kind && beasts[j].alive()) { lead = j; break; }
    if (lead != i) b.home = beasts[lead].home;
    else if (b.timer <= 0) { b.timer = rng.range(30, 80); b.home = me.pos + vec3(rng.range(-110, 110), 0, rng.range(-110, 110)); }
    float R = giant ? 110.f : 35.f, w = giant ? .045f : .17f, c = time * w + (float)b.kind + (giant ? i * 3.1f : 0);
    vec3 centre = b.home + vec3(std::cos(c) * R, 0, std::sin(c) * R);
    centre.y = std::max(p.height(centre.x, centre.z), p.water ? p.waterLevel : -1000.f) + (giant ? 48 + 8 * std::sin(b.t * .1f) : 15 + 5 * std::sin(time * .23f));
    float ang = (float)i * 2.4f + b.t * .35f, rad = giant ? 0 : 2 + (i % 6) * 1.6f;
    target = centre + vec3(std::cos(ang) * rad, std::sin(b.t * .8f + (float)i) * (giant ? 1.f : 2.f), std::sin(ang) * rad);
    speed = giant ? 6.5f : 7.5f + std::min(8.f, length(target - b.pos) * .2f);
    b.state = BS_IDLE;
  }
  speed *= mobility(b);
  vec3 v = target - b.pos; float l = length(v);
  vec3 step = l > .01f ? v * (std::min(speed * dt, l) / l) : vec3(0); b.pos += step;
  b.pos.y = std::max(b.pos.y, ground + .8f);
  if (length(step) > 1e-4f) {
    float wantYaw = std::atan2(step.x, step.z); b.yaw += clampf(angDiff(wantYaw, b.yaw), -3 * dt, 3 * dt);
    b.pitch = lerpf(b.pitch, clampf(step.y / length(step), -.9f, .7f), std::min(1.f, dt * 4));
  }
  b.M = translate(b.pos) * rotY(b.yaw) * rotX(-b.pitch);
  if (b.target == -1) { ev.hunters++; float fd = length(b.pos - me.pos); if (fd < ev.nearest) { ev.nearest = fd; ev.nearestPos = b.pos; ev.nearestKind = b.kind; } }
}

// ---------------- шаг мира ----------------
Ecosystem::Events Ecosystem::update(const Planet& p, float dt, const Prey& me, bool night) {
  Events ev;
  for (Flare& f : flares) {   // сигнальные огни горят и на мёртвой планете
    f.left -= dt;
    if (!f.landed) { f.vel.y -= p.desc.gravity * dt; f.pos += f.vel * dt; float h = p.height(f.pos.x, f.pos.z) + .06f; if (f.pos.y <= h) { f.pos.y = h; f.landed = true; } }
  }
  flares.erase(std::remove_if(flares.begin(), flares.end(), [](const Flare& f) { return f.left <= 0; }), flares.end());
  if (kinds.empty()) return ev;
  time += dt; calm -= dt * (night ? 1.5f : 1.f); packTurn -= dt;   // ночью передышки короче
  waterT -= dt; if (waterT <= 0) { waterT = 2; waterTick(p, me); }
  if (me.outside) grace -= dt;
  season01 = p.growth(); molt = clampf(-p.seasonTemp / 60.f, 0.f, .25f);
  airT = p.tempNow() - (night ? 7.f : 0.f) - p.wx.snow * 11 - p.wx.rain * 3 - p.wx.storm * 4;
  deathNewsT -= dt;
  // спокойный человек рядом — к нему привыкают; обиды понемногу забываются
  learnT -= dt;
  if (learnT <= 0) {
    learnT = 1;
    for (auto& it : memory) { Memory& m = it.second; m.anger = std::max(0.f, m.anger - .0015f); m.fear = std::max(0.f, m.fear - .0006f); }
    std::vector<char> seen(kinds.size(), 0);
    if (me.outside && me.noise <= 10 && !me.ranged) for (const Beast& b : beasts) if (b.alive() && kinds[b.kind].diet == 0 && b.state != BS_FLEE && b.state != BS_DEFEND && flatDist(b.pos, me.pos) < 18) seen[(size_t)b.kind] = 1;
    for (size_t kind = 0; kind < kinds.size(); kind++) if (seen[kind]) {
      Memory& m = mind((int)kind); if (m.anger > .3f) continue;
      m.trust = std::min(1.f, m.trust + (me.crouch ? .022f : .011f));
      if (m.trust > .5f && !(m.told & 8)) { m.told |= 8; lessons.push_back(kinds[kind].name + ": привыкли к вам и подпускают близко"); }
    }
  }

  healthT -= dt;
  if (healthT <= 0) {   // зараза идёт по тесноте: чем плотнее стадо, тем вернее
    healthT = 1;
    for (int i = 0; i < (int)beasts.size(); i++) {
      Beast& b = beasts[(size_t)i]; if (!b.alive() || kinds[b.kind].diet >= 2) continue;
      if (b.sick > 0) {
        for (Beast& o : beasts) if (&o != &b && o.alive() && o.kind == b.kind && o.sick <= 0 && !o.immune && flatDist(o.pos, b.pos) < 7 && rng.chance(.05f)) o.sick = rng.range(35, 70);
      } else if (!b.immune && b.age >= 1 && rng.chance(.00002f * (1 + b.hunger * 2))) {
        int close = 0; for (const Beast& o : beasts) if (&o != &b && o.alive() && o.kind == b.kind && flatDist(o.pos, b.pos) < 9) close++;
        if (close >= 3) outbreak(b.kind);
      }
    }
  }
  censusT -= dt; if (censusT <= 0) { censusT = 20; census(); }

  for (int i = 0; i < (int)beasts.size(); i++) {
    Beast& b = beasts[i]; if (b.gone) continue;
    const BeastKind& k = kinds[b.kind];
    b.t += dt; b.prevM = drawMatrix(b);
    if (b.state == BS_DEAD) {
      b.deadFor += dt; b.bleed = std::max(0.f, b.bleed - dt * .04f);
      size_t n = k.bones.size();
      if (k.diet == 3) {   // мёртвая всплывает и переворачивается
        b.pos.y = std::min(p.waterLevel - k.bodyR * b.scale() * .25f, b.pos.y + dt * .5f); b.phase = std::min(1.f, b.deadFor * .7f);
        b.M = translate(b.pos) * rotY(b.yaw) * scale(vec3(b.scale()));
        if (b.bones.size() == n * 2) { std::copy(b.bones.begin(), b.bones.begin() + n, b.bones.begin() + n); mat4 roll = rotY(b.yaw) * rotZ(sstep(0.f, 1.f, b.phase) * PI) * scale(vec3(b.scale())); for (size_t j = 0; j < n; j++) b.bones[j] = roll; }
        b.prevM = translate(b.pos);
      }
      if (b.rag && b.bones.size() == n * 2) {
        std::copy(b.bones.begin(), b.bones.begin() + n, b.bones.begin() + n);   // прошлый кадр — для размытия движения
        vec3 was = b.pos;
        if (stepRagdoll(p, *b.rag, dt)) {
          vec3 c = b.rag->p[1]; b.pos = {c.x, p.height(c.x, c.z), c.z};
          if (p.water && !p.lava) b.pos.y = std::max(b.pos.y, p.waterLevel - .12f);
          ragdollBones(k, *b.rag, b.scale(), b.pos, b.bones.data());
          vec3 moved = was - b.pos; mat4 shift = translate(moved);   // прошлые матрицы — относительно старого начала
          for (size_t j = 0; j < n; j++) b.bones[n + j] = shift * b.bones[n + j];
          b.prevM = translate(b.pos);
        }
      }
      // в тепле туша сгнивает быстро, в мороз лежит долго; перегной поднимает траву
      if (b.deadFor > clampf(230.f - airT * 3.f, 90.f, 340.f)) {
        b.gone = true;
        for (int j = -1; j <= 1; j++) for (int q = -1; q <= 1; q++) grass[grassKey(b.pos + vec3(j * 3.f, 0, q * 3.f))] = {1.f, growClock};
      }
    } else {
      // жизнь идёт: возраст, срок беременности, голод, жажда и погода
      b.years += dt; b.breedCool -= dt; if (b.pregnant > 0) b.pregnant = std::max(0.f, b.pregnant - dt);
      if (b.years > b.lifespan && !hunting(b.state) && b.state != BS_FLEE && !b.marked) { kill(i, DIE_AGE); continue; }
      if (k.diet < 2) {
        float full = maxHp(b), stress = exposure(b);
        int why = -1;
        if (b.hunger >= .96f) { b.hp -= full * .006f * dt; why = DIE_STARVE; }
        if (b.thirst >= .96f) { b.hp -= full * .007f * dt; why = DIE_THIRST; }
        if (stress > .35f) { b.hp -= full * (stress - .35f) * .012f * dt; if (why < 0) why = DIE_WEATHER; }
        if (b.fatigue >= .98f && b.speed > k.speed * 1.5f) { b.hp -= full * .03f * dt; why = DIE_EXHAUST; }
        if (b.sick > 0) {
          b.sick -= dt; b.hp -= full * .007f * dt / std::max(.6f, b.gene.metab); b.hunger = std::min(1.f, b.hunger + dt / 600); why = DIE_SICK;
          if (b.sick <= 0) { b.sick = 0; b.immune = true; }
        }
        if (why >= 0 && b.hp <= 0) {
          kill(i, why);
          if (deathNewsT <= 0 && flatDist(b.pos, me.pos) < 70) { deathNewsT = 25; lessons.push_back(k.name + " погиб рядом: " + deathName(why)); }
          continue;
        }
      }
      float dP = flatDist(b.pos, me.pos);
      if (dP > 420 && !hunting(b.state) && k.diet != 3) { if (k.diet == 2) { b.home = me.pos + vec3(rng.range(-60, 60), 30, rng.range(-60, 60)); b.pos = b.home + vec3(150, 0, 0); } else place(p, b, me.pos, 170, 260); }
      b.call -= dt;
      if (b.call < 0) { b.call = rng.range(8, 28); if (dP < 90 && b.state != BS_SLEEP && b.state != BS_STALK) calls.push_back({b.pos, k.voice * rng.range(.9f, 1.1f), CALL_VOICE}); }
      if (k.diet == 2) flock(p, i, dt, me, ev);
      else if (k.diet == 3) swim(p, i, dt, me, ev);
      else {
        b.think -= dt;
        if (b.think <= 0) { b.think = rng.range(.18f, .3f); think(p, i, me, night); }
        act(p, i, dt, me, ev);
      }
    }
    // кровь капает из ран
    Beast& c = beasts[i];
    if (c.state != BS_DEAD) c.curious = std::max(0.f, c.curious - dt);
    if (c.state != BS_DEAD && c.bleed > 0) {
      c.hp -= c.bleed * dt * maxHp(c) * .012f;   // тяжелораненый может истечь кровью по дороге
      if (c.hp <= 0 && !c.gone) { if (c.marked) chain.bledOut++; kill(i, c.cause); continue; }
      c.bleed = std::max(0.f, c.bleed - dt * .035f); c.drip += c.bleed * dt * (1 + c.speed * .4f);
      if (c.drip > .45f) { c.drip = 0; blood.push_back({c.pos + vec3(0, k.hipY * c.scale() * .65f, 0), vec3(0, -1, 0), .12f}); }
    }
  }

  // ---- когда нападать ----
  if (hadHunters && ev.hunters == 0) calm = rng.range(45, 90);   // после нападения — передышка
  hadHunters = ev.hunters > 0;
  if (me.outside && grace <= 0 && ev.hunters == 0 && calm <= 0 && flatDist(me.pos, p.ship) > SAFE) {
    nextHunt -= dt;
    if (nextHunt <= 0) {   // кто-то приходит проверить чужака
      std::vector<int> who; for (int i = 0; i < (int)beasts.size(); i++) { const Beast& b = beasts[i]; const BeastKind& k = kinds[b.kind]; if (b.alive() && k.diet == 1 && k.tactic != TC_APEX && b.hp > k.hp * .5f) who.push_back(i); }
      if (!who.empty()) {
        Beast& b = beasts[who[rng.next() % who.size()]]; int kind = b.kind;
        float back = std::atan2(-me.look.z, -me.look.x);   // выходят из-за спины
        auto come = [&](Beast& o) {
          if (flatDist(o.pos, me.pos) > 45) {
            for (int it = 0; it < 12; it++) {
              float a = back + rng.range(-.9f, .9f), r = rng.range(34, 55); float x = me.pos.x + std::cos(a) * r, z = me.pos.z + std::sin(a) * r, y = p.height(x, z);
              if ((p.water && y < p.waterLevel + .2f) || p.normal(x, z).y < .8f || flatDist({x, y, z}, p.ship) < SAFE + 4) continue;
              o.pos = o.home = {x, y, z}; o.yaw = std::atan2(me.pos.x - x, me.pos.z - z); o.fresh = o.snap = true; break;
            }
          }
          o.target = -1; o.stamina = 1.4f; o.watched = 0; o.lie = 0; o.hunger = std::max(o.hunger, .6f);
          o.state = kinds[o.kind].tactic == TC_PACK ? BS_CHASE : BS_STALK; o.goal = me.pos;
        };
        if (kinds[kind].tactic == TC_PACK) { for (Beast& o : beasts) if (o.alive() && o.kind == kind) come(o); }
        else come(b);
        statHunts++;
      }
      nextHunt = rng.range(45, 100);
    }
  }
  // ---- потомство и пришлые ----
  growClock += dt * (1 + 2 * rain) * season01 * 1.3f;
  breedT -= dt;
  if (breedT <= 0) { breedT = 2; breed(p); }
  birthTimer -= dt;
  if (birthTimer <= 0) {   // генофонд вида — это гены тех, кто сумел дожить; из него же приходят пришлые
    birthTimer = 30; meanGenes();
    for (size_t k = 0; k < lines.size(); k++) {
      std::vector<Genes> living; for (const Beast& b : beasts) if (b.kind == (int)k && b.alive()) living.push_back(b.gene);
      if (living.size() >= 4) lines[k].pool = std::move(living);
    }
  }
  respawnTimer -= dt;
  if (respawnTimer <= 0) {
    respawnTimer = rng.range(35, 70);
    for (int kind = 0; kind < (int)kinds.size(); kind++) {
      const BeastKind& k = kinds[kind];
      int n = 0; for (const Beast& b : beasts) if (b.kind == kind && b.alive()) n++;
      if (k.diet == 3 && k.tactic == TC_SHOAL && n < k.count) for (Beast& b : beasts) if (b.kind == kind && b.gone) revive(p, b, me.pos, 40, 170, 1);
      int low = k.diet == 0 ? (k.count + 1) / 2 : k.count;
      if (n >= low) continue;
      for (int i = 0; i < (int)beasts.size(); i++) if (beasts[i].kind == kind && beasts[i].gone) {   // только когда туша уже исчезла
        revive(p, beasts[i], me.pos, 170, 260, 1); break;
      }
    }
  }
  return ev;
}
