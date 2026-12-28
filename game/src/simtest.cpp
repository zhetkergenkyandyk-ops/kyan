// --simtest: проверка логики без видеокарты — стартовая система проходима, ремонт работает, долгая игра не ломает числа.
#include "eco.h"
#include "build_extra.h"
#include <set>
#include <sstream>
#include "gait.h"
#include "galaxy.h"
#include "ragdoll.h"
#include "systems.h"
#include <cmath>
#include <cstdio>

static const float GAIT_NET[gait::NW] = {
#include "gait_weights.inc"
};

static float flatLen(vec3 v) { return std::sqrt(v.x * v.x + v.z * v.z); }
static int fails = 0;
#define CHECK(c, what) do { if (!(c)) { printf("ОШИБКА: %s\n", what); fails++; } } while (0)

// цепочка: шум зовёт хищников, подранок истекает кровью, тушу находят по запаху
static void chainTest(const SystemDesc& sys, int idx) {
  Planet P; P.generate(sys, idx);
  Ecosystem e; e.spawn(P);
  // сухое ровное место с сухой дорогой в одну из сторон — там и проверяем
  auto dry = [&](vec3 a, vec3 b) { for (int i = 0; i <= 20; i++) { vec3 q = lerp(a, b, i / 20.f); if ((P.water && P.height(q.x, q.z) < P.waterLevel + .3f) || P.normal(q.x, q.z).y < .85f) return false; } return true; };
  Prey me; me.outside = false; vec3 way(0, 0, 0);
  for (int k = 0; k < 400 && length(way) < 1; k++) {
    float a = k * 2.4f, r = 25 + (k % 40) * 4.f; vec3 at = P.landing + vec3(std::cos(a) * r, 0, std::sin(a) * r), d(std::cos(a * 1.7f), 0, std::sin(a * 1.7f));
    if (dry(at, at + d * 75)) { me.pos = at; way = d; }
  }
  me.pos.y = P.height(me.pos.x, me.pos.z);
  for (int i = 0; i < 40; i++) e.update(P, .05f, me, false);
  int hunter = -1, grazer = -1;
  for (int i = 0; i < (int)e.beasts.size(); i++) { const Beast& b = e.beasts[i]; if (!b.alive()) continue; int diet = e.kinds[b.kind].diet; if (diet == 1 && hunter < 0) hunter = i; if (diet == 0 && grazer < 0) grazer = i; }
  if (hunter < 0 || grazer < 0) return;
  for (int i = 0; i < (int)e.beasts.size(); i++) if (i != hunter && i != grazer) e.beasts[i].gone = true;   // проверяем цепочку без посторонних: травоядные теперь отгоняют хищников
  auto apart = [&](int a, vec3 at) { return flatLen(e.beasts[a].pos - at); };
  Beast& h = e.beasts[hunter]; h.pos = me.pos + way * 55; h.pos.y = P.height(h.pos.x, h.pos.z); h.state = BS_IDLE; h.hunger = .9f; h.snap = h.fresh = true;
  int heard = 0; float before = apart(hunter, me.pos);
  for (int k = 0; k < 8 && !heard; k++) { e.noise(me.pos, 110); heard = e.beasts[hunter].curious > 0; }
  for (int i = 0; i < 20 * 8; i++) e.update(P, .05f, me, false);
  CHECK(e.chain.heard > 0 && heard && apart(hunter, me.pos) < before - 6, "на выстрел идут хищники");
  Beast& g = e.beasts[grazer]; g.pos = me.pos + way * 5; g.pos.y = P.height(g.pos.x, g.pos.z); g.snap = g.fresh = true; g.hp = 1; g.bleed = 2; g.marked = true;
  for (int i = 0; i < 20 * 10; i++) e.update(P, .05f, me, false);
  CHECK(!e.beasts[grazer].alive() && e.chain.bledOut == 1, "подранок истекает кровью");
  vec3 carcass = e.beasts[grazer].pos; float meat = e.beasts[grazer].meat; bool came = false;
  Beast& s = e.beasts[hunter]; s.pos = carcass + way * 60; s.pos.y = P.height(s.pos.x, s.pos.z); s.state = BS_IDLE; s.curious = 0; s.hunger = .9f; s.cool = 99; s.snap = s.fresh = true; s.hp = 1e4f; s.bleed = 0;   // травоядные теперь дают сдачи: хищник мог не пережить прошлые проверки
  if (!s.alive()) { s.state = BS_IDLE; s.rag.reset(); }
  for (int i = 0; i < 20 * 70; i++) { e.update(P, .05f, me, false); if (e.beasts[grazer].gone || e.beasts[grazer].meat < meat - .1f) came = true; e.blood.clear(); e.calls.clear(); }
  CHECK(came, "к туше приходят падальщики");
  printf("Цепочка: на шум идут %d, истёк кровью %d, по запаху к туше %d\n", e.chain.heard, e.chain.bledOut, e.chain.scented);
}

// долгая жизнь планеты: человек бродит вокруг корабля, звери живут своей жизнью
// смелые травоядные сами нападают на подошедшего и прыгают на него
static void braveTest(const SystemDesc& sys, int idx) {
  Planet P; P.generate(sys, idx); Ecosystem e; e.spawn(P); e.grace = 0;
  int pick = -1; for (int i = 0; i < (int)e.beasts.size(); i++) { const Beast& b = e.beasts[i]; if (b.alive() && e.kinds[b.kind].diet == 0 && b.age >= 1 && flatLen(b.pos - P.ship) > 40) { pick = i; break; } }
  if (pick < 0) return;
  for (int i = 0; i < (int)e.beasts.size(); i++) if (i != pick) e.beasts[i].gone = true;
  Beast& b = e.beasts[pick]; e.kinds[b.kind].aggression = .9f; b.gene.bold = 1; b.cool = 0; b.state = BS_IDLE;
  Prey me; me.outside = true; me.health = 100; me.pos = b.pos + vec3(6, 0, 0); me.pos.y = P.height(me.pos.x, me.pos.z); b.yaw = std::atan2(1.f, 0.f);
  float damage = 0; bool leapt = false;
  for (int i = 0; i < 20 * 14; i++) { Ecosystem::Events ev = e.update(P, .05f, me, false); damage += ev.damage; leapt |= e.beasts[pick].leap >= 0; }
  printf("     смелый %s: урон %.0f, прыгал %s\n", e.kinds[e.beasts[pick].kind].name.c_str(), damage, leapt ? "да" : "нет");
  CHECK(damage > 0 && leapt, "смелое травоядное нападает и прыгает");
}

static void ecoTest(const SystemDesc& sys, int idx, int& deaths) {
  Planet P; P.generate(sys, idx);
  Ecosystem e; e.spawn(P);
  const PlanetDesc& d = P.desc;
  int tactics[TC_COUNT] = {}; for (const BeastKind& k : e.kinds) tactics[k.tactic]++;
  int predators = e.alive(1), herbs = e.alive(0), atStart = (int)e.beasts.size();
  Prey me; me.outside = true; me.health = 100; vec3 goal = P.landing; Rng r(31);
  const float dt = 1 / 20.f; float minutes = 30, damage = 0, huntedTime = 0, firstHit = -1; int attacks = 0, maxAlive = 0; bool bad = false;
  float lastHit = -100; int encounters = 0, biggest = 0;
  me.pos = P.landing + vec3(30, 0, 0);
  for (int i = 0; i < (int)(minutes * 60 / dt); i++) {
    float t = i * dt;
    // человек: идёт к случайной точке в 40–220 м от корабля; раненый и преследуемый — бежит домой
    bool hurt = me.health < 45;
    if (flatLen(goal - me.pos) < 3 || (i % 900) == 0) { float a = r.range(0, TAU), q = r.range(40, 220); goal = P.landing + vec3(std::cos(a) * q, 0, std::sin(a) * q); }
    vec3 to = (hurt ? P.landing : goal) - me.pos; to.y = 0; float l = length(to);
    float speed = hurt ? 5.6f : 2.2f;
    if (l > .5f) { vec3 dir = to * (1 / l); vec3 n = me.pos + dir * (speed * dt); if (!(P.water && P.height(n.x, n.z) < P.waterLevel - .8f)) me.pos = n; else goal = me.pos; me.look = dir; }
    me.pos.y = P.height(me.pos.x, me.pos.z); me.noise = hurt ? 18.f : 8.f;
    bool night = std::fmod(t, 600.f) > 390;
    Ecosystem::Events ev = e.update(P, dt, me, night);
    if (ev.damage > 0) { damage += ev.damage; me.health -= ev.damage; attacks++; if (firstHit < 0) firstHit = t; if (t - lastHit > 30) encounters++; lastHit = t; }
    if (ev.hunters) huntedTime += dt;
    biggest = std::max(biggest, ev.hunters);
    if (me.health <= 0) { deaths++; me.health = 100; me.pos = P.landing + vec3(20, 0, 0); }
    if (flatLen(me.pos - P.landing) < 16) me.health = std::min(100.f, me.health + 3 * dt);
    else if (!ev.hunters) me.health = std::min(100.f, me.health + .2f * dt);
    e.calls.clear(); e.blood.clear();
    if (i % 400 == 0) { maxAlive = std::max(maxAlive, e.alive(0) + e.alive(1)); for (const Beast& b : e.beasts) if (!b.gone && !std::isfinite(b.pos.x + b.pos.y + b.pos.z + b.hp + b.M.m[12])) bad = true; }
  }
  printf("  %-14s %-12s видов %zu (стая %d, засада %d, гигант %d, ночные %d, пикирующие %d), хищников %d, травоядных %d\n", d.name.c_str(), biomeName(d.biome), e.kinds.size(), tactics[TC_PACK], tactics[TC_STALKER], tactics[TC_APEX], tactics[TC_NIGHT], tactics[TC_DIVER], predators, herbs);
  printf("     %.0f мин: нападений %d (укусов %d, урон %.0f), первый укус на %.0f-й с, под охотой %.0f%% времени, разом до %d; охот %d, смертей зверей %d, рождений %d, особей %d→%zu\n",
         minutes, encounters, attacks, damage, firstHit, huntedTime / (minutes * 60) * 100, biggest, e.statHunts, e.statKills, e.statBirths, atStart, e.beasts.size());
  CHECK(!bad, "числа экосистемы остаются конечными");
  {   // времена года
    float lo = 1e9f, hi = -1e9f, glo = 9, ghi = -9; for (int i = 0; i < 40; i++) { P.setSeason(P.yearLen * i / 40.f); lo = std::min(lo, P.tempNow()); hi = std::max(hi, P.tempNow()); glo = std::min(glo, P.growth()); ghi = std::max(ghi, P.growth()); }
    CHECK(P.swing < .5f || (hi - lo > P.swing && ghi >= glo), "за год теплеет и холодает");
  }
  {   // болезнь: вспыхивает, расходится по стаду, переболевшие не заражаются снова
    int kind = -1; for (size_t k = 0; k < e.kinds.size() && kind < 0; k++) if (e.kinds[k].diet == 0) { int n = 0; for (const Beast& b : e.beasts) n += b.alive() && b.kind == (int)k; if (n >= 5) kind = (int)k; }
    if (kind >= 0) {
      vec3 at = e.beasts[0].pos; for (const Beast& b : e.beasts) if (b.alive() && b.kind == kind) { at = b.pos; break; }
      for (Beast& b : e.beasts) if (b.alive() && b.kind == kind) { b.immune = false; b.sick = 0; b.hp = 1e4f; b.pos = at + vec3(r.range(-2, 2), 0, r.range(-2, 2)); }
      e.outbreak(kind); int most = 0; Prey far; far.pos = at + vec3(300, 0, 0);
      for (int i = 0; i < 20 * 150; i++) { e.update(P, .05f, far, false); int ill = 0; for (const Beast& b : e.beasts) ill += b.alive() && b.kind == kind && b.sick > 0; most = std::max(most, ill); }
      int immune = 0; for (const Beast& b : e.beasts) immune += b.alive() && b.kind == kind && b.immune;
      printf("     болезнь: разом до %d, переболело %d\n", most, immune);
      CHECK(most >= 2 && immune >= 1, "болезнь расходится по стаду, выжившие получают иммунитет");
    }
  }
  {   // вид делает выводы из поступков человека и по-разному мёрзнет
    int g = -1; for (int i = 0; i < (int)e.beasts.size() && g < 0; i++) if (e.beasts[i].alive() && e.kinds[e.beasts[i].kind].diet == 0) g = i;
    if (g >= 0) {
      Ecosystem::Hit h; h.beast = g; h.bone = 1; h.dist = 10; Prey gun; gun.ranged = true; gun.outside = true;
      h.point = (e.drawMatrix(e.beasts[g]) * vec4(0, 1, 0, 1)).xyz();
      int kind = e.beasts[g].kind; e.memory.clear(); for (int n = 0; n < 8; n++) { e.beasts[g].hp = 1e4f; e.wound(h, vec3(0, 0, 1), 5, 0, true, gun); }
      CHECK(e.mind(kind).fear > .3f && e.mind(kind).guns > .35f, "вид запомнил выстрелы");
      Beast cold = e.beasts[g]; cold.gene.coat = 0; float was = e.exposure(cold); cold.gene.coat = 1; CHECK(std::fabs(e.exposure(cold) - was) > .1f, "мех решает, кто мёрзнет");
    }
  }
  CHECK(predators >= 1, "на живой планете есть хищники");
  CHECK(encounters >= 3, "хищники иногда нападают");
  CHECK(huntedTime < minutes * 60 * .4f, "но не травят без передышки");
  CHECK(firstHit < 0 || firstHit > 20, "после посадки есть время осмотреться");
  CHECK(e.statKills > 0, "хищники охотятся");
  CHECK(maxAlive <= atStart * 2 && (int)e.beasts.size() <= atStart * 2, "поголовье не растёт без конца");
}

// эволюция: до посадки виды уже приспособились по-разному, а при нас отбор продолжается
static void evolutionTest(const SystemDesc& sys) {
  float coat[2] = {0, 0};
  int pick[2] = {-1, -1}; float hot = -1e9f, cold = 1e9f;
  for (int i = 0; i < (int)sys.planets.size(); i++) { const PlanetDesc& d = sys.planets[(size_t)i]; if (!d.landable() || d.herbivores <= .05f || d.life <= .05f) continue; if (d.tempC > hot) { hot = d.tempC; pick[0] = i; } if (d.tempC < cold) { cold = d.tempC; pick[1] = i; } }
  printf("Эволюция:\n");
  for (int k = 0; k < 2 && pick[k] >= 0; k++) {
    Planet P; P.generate(sys, pick[k]); Ecosystem e; e.spawn(P);
    const Lineage& L = e.lines[0]; coat[k] = L.now.coat;
    printf("  %s (%.0f °C), %s: %d поколений до нас: мех %.2f→%.2f (по погоде %.2f), окрас %.2f→%.2f (земля %.2f), рост %.2f (выгодно %.2f)\n",
           P.desc.name.c_str(), P.desc.tempC, e.kinds[0].name.c_str(), L.adapted, L.founder.coat, L.now.coat, L.idealCoat, L.founder.shade, L.now.shade, L.idealShade, L.now.size, L.idealSize);
  }
  if (pick[0] >= 0 && pick[1] >= 0) CHECK(coat[1] > coat[0] + .15f, "в холоде отобрался густой мех");
  if (pick[1] < 0) return;
  // живой отбор: в стаде на холодной планете половина голых, половина мохнатых — кто останется?
  Planet P; P.generate(sys, pick[1]); Ecosystem e; e.spawn(P);
  Prey me; me.pos = P.landing; me.outside = false;
  auto mean = [&]() { float s = 0; int n = 0; for (const Beast& b : e.beasts) if (b.alive() && e.kinds[b.kind].diet == 0) { s += b.gene.coat; n++; } return n ? s / n : 0.f; };
  int i = 0; for (Beast& b : e.beasts) if (e.kinds[b.kind].diet == 0) { Genes g_ = b.gene; g_.coat = (i++ & 1) ? .9f : .15f; b.setGenes(g_); b.sire.a = b.sire.b = g_; }
  for (auto& L : e.lines) L.pool.clear();
  float before = mean(); const float dt = 1 / 10.f;
  for (int t = 0; t < 25 * 600; t++) { e.update(P, dt, me, false); e.calls.clear(); e.blood.clear(); if (t % 100 == 0) me.pos = P.landing; }
  float after = mean();
  int born = 0, died[DIE_COUNT] = {}, gens = 0;
  for (size_t k = 0; k < e.lines.size(); k++) if (e.kinds[k].diet == 0) { born += e.lines[k].born; for (int c = 0; c < DIE_COUNT; c++) died[c] += e.lines[k].died[c]; gens = std::max(gens, e.lines[k].generation - e.lines[k].adapted); }
  printf("  25 мин при нас на %s: мех травоядных %.2f→%.2f, родилось %d (поколений %d), погибло:", P.desc.name.c_str(), before, after, born, gens);
  for (int c = 0; c < DIE_COUNT; c++) printf(" %s %d%s", deathName(c), died[c], c + 1 < DIE_COUNT ? "," : "\n");
  CHECK(after > before + .08f, "отбор идёт и при нас: мохнатых становится больше");
  CHECK(born >= 4, "звери размножаются");
  CHECK(e.alive(0) >= 3, "вид не вымер");
}

// погода приходит фронтами: бывает и ясно, и буря
static void weatherTest(const SystemDesc& sys) {
  printf("Погода за час:\n");
  for (int i = 0; i < (int)sys.planets.size(); i++) {
    if (!sys.planets[(size_t)i].landable()) continue;
    Planet P; P.generate(sys, i); int clear = 0, bad = 0, strikes = 0, n = 3600 * 2;
    for (int k = 0; k < n; k++) { P.tickWeather(k * .5f, .5f, P.landing); clear += P.wx.overcast() < .05f; bad += P.wx.overcast() > .6f; strikes += P.wx.struck; P.wx.struck = false; }
    printf("  %-14s ясно %2d%%, сильная непогода %2d%%, молний %d, днём %+.0f °C, ночью %+.0f °C\n", P.desc.name.c_str(), clear * 100 / n, bad * 100 / n, strikes, P.airTemp(P.landing.x, P.landing.z, .5f), P.airTemp(P.landing.x, P.landing.z, 0));
    CHECK(clear > n / 5, "большую часть времени можно выйти");
  }
}

// регдолл: убитый зверь падает, укладывается на землю и замирает, не разваливаясь
static void ragdollTest(const SystemDesc& sys, int idx) {
  Planet P; P.generate(sys, idx);
  Ecosystem e; e.spawn(P);
  Prey me; me.pos = P.landing; int n = 0, slept = 0; float worst = 0, height = 0; bool bad = false;
  for (int i = 0; i < 20; i++) e.update(P, .05f, me, false);
  for (int i = 0; i < (int)e.beasts.size(); i++) {
    if (!e.beasts[i].alive() || e.kinds[e.beasts[i].kind].diet == 3) continue;   // водным регдолл не нужен
    Ecosystem::Hit h; h.beast = i; h.bone = 1;
    h.point = (e.drawMatrix(e.beasts[i]) * e.beasts[i].bones[1] * vec4(e.kinds[e.beasts[i].kind].bones[1].a, 1)).xyz();
    e.wound(h, vec3(1, 0, 0), 9999, 0, true, me); n++;
  }
  for (int i = 0; i < 20 * 14; i++) { e.update(P, .05f, me, false); e.blood.clear(); e.calls.clear(); }
  for (const Beast& b : e.beasts) {
    if (b.gone || b.state != BS_DEAD || !b.rag) continue;
    const Ragdoll& g = *b.rag; slept += g.asleep;
    for (const vec3& q : g.p) { if (!std::isfinite(q.x + q.y + q.z)) bad = true; else height = std::max(height, q.y - std::max(P.height(q.x, q.z), P.water ? P.waterLevel : -1e9f) - (e.kinds[b.kind].bodyR + e.kinds[b.kind].legLen) * b.scale() * 1.6f); }
    for (const Ragdoll::Link& c : g.links) if (c.k >= .9f) { float l = length(g.p[c.a] - g.p[c.b]); worst = std::max(worst, std::fabs(l - clampf(l, c.lo, c.hi)) / std::max(c.hi, .1f)); }
  }
  printf("Регдолл: туш %d, улеглись %d, наибольшее растяжение связей %.0f%%, выше своего роста над землёй %.2f м\n", n, slept, worst * 100, std::max(0.f, height));
  CHECK(!bad, "регдолл не взрывается");
  CHECK(n > 0 && slept >= n * 9 / 10, "туши укладываются и замирают");
  CHECK(worst < .25f, "тело не растягивается");
  CHECK(height < .3f, "мёртвые не висят в воздухе");
}

// мир без краёв: куда ни уйди, земля есть, она та же самая при каждом заходе и без разрывов
static void worldTest(const SystemDesc& sys, int idx) {
  Planet P, Q; P.generate(sys, idx); Q.generate(sys, idx);
  bool same = true, finite = true, smooth = true; float lo = 1e9f, hi = -1e9f, wet = 0, dry = 1; int water = 0, n = 0;
  Rng r(77);
  for (int i = 0; i < 1500; i++) {
    float d = i < 500 ? r.range(0, 900) : i < 1000 ? r.range(900, 9000) : r.range(9000, 120000), a = r.range(0, TAU);
    float x = std::cos(a) * d, z = std::sin(a) * d, y = P.height(x, z), m = P.moisture(x, z); vec3 nn = P.normal(x, z);
    same &= y == Q.height(x, z) && m == Q.moisture(x, z);
    finite &= std::isfinite(y + m + nn.y + P.fertility(x, z) + P.temperature(x, z)) && nn.y > 0 && m >= 0 && m <= 1;
    if (i >= 500) { lo = std::min(lo, y); hi = std::max(hi, y); wet = std::max(wet, m); dry = std::min(dry, m); water += P.water && y < P.waterLevel; n++; }
  }
  for (float x = -2200; x < 2200; x += 1.9f) if (std::fabs(P.height(x + .05f, 333.3f) - P.height(x, 333.3f)) > .6f) smooth = false;   // швы кусков и край построенной округи
  printf("Бесконечный мир (%s): вдали высоты %.0f…%.0f м, влажность %.0f…%.0f%%, под водой %.0f%% точек; кусков в памяти %d\n", P.desc.name.c_str(), lo, hi, dry * 100, wet * 100, n ? water * 100.f / n : 0, P.loadedChunks());
  CHECK(same, "одно и то же место всегда выглядит одинаково");
  CHECK(finite, "вдали числа остаются разумными");
  CHECK(smooth, "на стыках кусков нет ступенек");
  CHECK(hi - lo > 40, "вдали есть рельеф, а не ровное поле");
  CHECK(!P.water || (water > 0 && water < n), "вдали есть и суша, и вода");
}

// водные и летающие
static void aquaTest(const SystemDesc& sys, int idx) {
  Planet P; P.generate(sys, idx);
  if (!P.water || P.lava || !liquidWater(P.desc) || P.desc.life <= .05f) return;
  Ecosystem e; e.spawn(P);
  int have[TC_COUNT] = {}; for (const Beast& b : e.beasts) if (b.alive()) have[e.kinds[b.kind].tactic]++;
  Prey me; me.outside = true; me.pos = P.landing; me.health = 100;
  const float dt = .05f; bool inWater = true, air = true; float moved = 0; std::vector<vec3> at; for (const Beast& b : e.beasts) at.push_back(b.pos);
  float landDamage = 0;
  for (int i = 0; i < 20 * 90; i++) {
    Ecosystem::Events ev = e.update(P, dt, me, false); e.calls.clear(); e.blood.clear();
    if (ev.damage > 0 && e.kinds[ev.attacker].diet == 3) landDamage += ev.damage;
    if (i % 100) continue;
    for (const Beast& b : e.beasts) {
      const BeastKind& k = e.kinds[b.kind]; if (!b.alive()) continue;
      if (k.diet == 3) inWater &= b.pos.y <= P.waterLevel + .01f && P.height(b.pos.x, b.pos.z) < P.waterLevel;
      if (k.diet == 2) air &= b.pos.y > P.height(b.pos.x, b.pos.z) + .5f && std::isfinite(b.pos.y);
    }
  }
  for (size_t i = 0; i < at.size() && i < e.beasts.size(); i++) if (e.beasts[i].alive() && e.kinds[e.beasts[i].kind].diet == 3) moved = std::max(moved, flatLen(e.beasts[i].pos - at[i]));
  // пловец рядом с хищником
  float bite = -1; int shark = -1; for (int i = 0; i < (int)e.beasts.size(); i++) if (e.beasts[i].alive() && e.kinds[e.beasts[i].kind].tactic == TC_SHARK) { shark = i; break; }
  if (shark >= 0) {
    vec3 s = e.beasts[shark].pos;
    for (int k = 0; k < 640; k++) { float a = k * TAU / 64 * 7, d = 3 + k * .06f; vec3 q = s + vec3(std::cos(a) * d, 0, std::sin(a) * d); if (P.waterLevel - P.height(q.x, q.z) > 1.3f) { me.pos = {q.x, P.waterLevel - 1.45f, q.z}; break; } }
    e.grace = 0; e.calm = 0;
    for (int i = 0; i < 20 * 90 && bite < 0; i++) { Ecosystem::Events ev = e.update(P, dt, me, false); e.calls.clear(); e.blood.clear(); if (ev.damage > 0 && ev.attacker >= 0 && e.kinds[ev.attacker].tactic == TC_SHARK) bite = i * dt; }
  }
  // убитая рыба всплывает
  bool floats = true; for (int i = 0; i < (int)e.beasts.size(); i++) if (e.beasts[i].alive() && e.kinds[e.beasts[i].kind].tactic == TC_SHOAL) {
    Ecosystem::Hit h; h.beast = i; h.bone = 0; h.point = e.beasts[i].pos; e.wound(h, vec3(1, 0, 0), 999, 0, true, me);
    for (int k = 0; k < 200; k++) e.update(P, dt, me, false);
    floats = e.beasts[i].state == BS_DEAD && e.beasts[i].pos.y > P.waterLevel - .4f; break;
  }
  printf("Вода и небо (%s): рыб %d, медуз %d, водных хищников %d, левиафанов %d, в стае %d, исполинов неба %d; %s\n", P.desc.name.c_str(), have[TC_SHOAL], have[TC_JELLY], have[TC_SHARK], have[TC_LEVIATHAN], have[TC_FLOCK], have[TC_SOARER],
         shark < 0 ? "хищника в воде нет" : bite >= 0 ? ("пловца кусают на " + std::to_string((int)bite) + "-й с").c_str() : "пловца не тронули");
  CHECK(have[TC_SHOAL] >= 8, "в водоёмах есть рыба");
  CHECK(inWater, "водные не выходят из воды");
  CHECK(air, "летающие не проваливаются в землю");
  CHECK(moved > 1, "водные плавают");
  CHECK(landDamage == 0, "на берегу водные не достают");
  CHECK(floats, "убитая рыба всплывает");
  if (shark >= 0) CHECK(bite >= 0, "водный хищник нападает на пловца");
}

int simTest() {
  galaxy::seed = 7;
  int gx, gy; galaxy::findStart(gx, gy); SystemDesc s = galaxy::system(gx, gy);
  printf("Старт: %s (%s), планет %d\n", s.name.c_str(), s.starClass.c_str(), (int)s.planets.size());
  float have[R_COUNT] = {};
  for (const PlanetDesc& p : s.planets) {
    printf("  %-14s %-18s %.2f а.е. %6.0f °C %5.2f атм %.2f g влажн %2.0f%% вода %2.0f%% O2 %2.0f%% жизнь %.2f (раст %.0f, трав %.1f, хищ %.2f) почва: %s | ", p.name.c_str(), biomeName(p.biome), p.orbitAU, p.tempC, p.pressure, p.gravity / 9.81f, p.humidity * 100, p.water * 100, p.o2 * 100, p.life, p.vegetation, p.herbivores, p.predators, p.soil.name.c_str());
    for (int i = 0; i < R_COUNT; i++) if (p.res[i] > 0) { printf("%s ", resName(i)); have[i] = 1; }
    printf("\n");
  }
  for (int f = 0; f < F_COUNT; f++) for (const Cost& c : faultDef(f).need) if (c.n > 0 && !have[c.res]) { printf("ОШИБКА: для «%s» в стартовой системе нет ресурса %s\n", faultDef(f).part, resName(c.res)); fails++; }
  CHECK(have[R_TUNGSTEN] && have[R_COPPER], "нужны вольфрам и медь для лампы");

  // ремонт лампы
  Systems y; y.breakPart(F_LAMP); CHECK(!y.craft(F_LAMP), "без сырья деталь не собирается");
  y.inv[R_TUNGSTEN] = 1; y.inv[R_COPPER] = 1; CHECK(y.craft(F_LAMP), "сборка нити"); CHECK(y.install(F_LAMP), "установка нити"); CHECK(!y.fault[F_LAMP], "лампа чинится");
  // хватает ли топлива на стартовой орбите долететь и сесть
  float far1 = 0, far2 = 0; for (const PlanetDesc& a : s.planets) { if (a.orbitAU > far1) { far2 = far1; far1 = a.orbitAU; } else far2 = std::max(far2, a.orbitAU); }
  float worst = y.flightFuel(far1 + far2, false);
  printf("Самый дальний перелёт без суперскорости: %.0f топлива (на старте 55, бак 100)\n", worst);
  CHECK(worst < 45, "на старте должно хватать долететь куда угодно и ещё взлететь");
  // сохранение
  y.inv[R_URANIUM] = 7; y.up[U_TANK] = 1; y.fault[F_PUMP] = true;
  Systems z; CHECK(z.load(y.save()), "загрузка"); CHECK(z.inv[R_URANIUM] == 7 && z.up[U_TANK] == 1 && z.fault[F_PUMP], "сохранение восстанавливает состояние");

  // долгий прогон: час в кабине без ремонта, потом скафандр снаружи
  Systems h; Rng r(5); Systems::World w; w.space = true; w.inside = true;
  float died = -1;
  for (int i = 0; i < 36000; i++) { h.tick(.1f, w, r); if (!std::isfinite(h.health + h.air + h.power + h.fuel + h.o2)) { CHECK(false, "NaN"); break; } if (h.dead() && died < 0) died = i * .1f; }
  int broken = 0; for (bool b : h.fault) broken += b;
  printf("Час без ремонта: сломано %d, корпус %.0f, воздух %.0f, здоровье %.0f%s\n", broken, h.hull, h.air, h.health, died >= 0 ? " (корабль не выдержал)" : "");
  CHECK(broken > 0, "за час что-то должно сломаться");
  Systems e; w.space = false; w.inside = false; w.toxin = .06f; float t = 0; while (!e.dead() && t < 2000) { e.tick(.1f, w, r); t += .1f; }
  printf("Без улучшенного фильтра в ядовитой атмосфере человек живёт %.0f с\n", t);
  CHECK(t > 90 && t < 900, "ядовитая планета опасна, но не мгновенно");

  // другие системы: физика даёт разные миры
  int count[9] = {}, total = 0, airy = 0, alive = 0, coldAlive = 0;
  for (auto& [x, y2] : galaxy::neighbours(gx, gy, 120)) {
    SystemDesc n = galaxy::system(x, y2); bool iron = false, fuel = false;
    for (const PlanetDesc& p : n.planets) { count[p.biome]++; total++;
      if (p.biome != B_GAS && p.pressure > .1f && p.radiation < 1.6f && p.tempC > -95 && p.tempC < 90) { airy++; if (p.herbivores > .05f && p.vegetation > 0) alive++; if (p.tempC < -22 && p.herbivores > .05f) coldAlive++; } iron |= p.res[R_IRON] > 0; fuel |= p.res[R_ICE] > 0 || p.res[R_DEUTERIUM] > 0 || p.res[R_CARBON] > 0 || p.res[R_URANIUM] > 0 || p.biome == B_GAS; CHECK(std::isfinite(p.tempC + p.gravity + p.pressure + p.humidity), "числа планеты"); }
    CHECK(iron && fuel, "в каждой системе есть железо и топливо");
  }
  printf("Соседние миры (%d):", total); for (int b = 0; b < 9; b++) printf(" %s %d;", biomeName(b), count[b]); printf("\n");
  printf("Миры с воздухом и терпимой радиацией: %d, из них с растениями и животными %d (холодных с животными %d)\n", airy, alive, coldAlive);
  CHECK(airy == alive, "на каждом пригодном мире есть приспособившаяся жизнь");
  CHECK(coldAlive > 0, "на холодных мирах тоже водятся животные");
  // походка: обученная сеть водит тела с 2, 4 и 6 ногами на любой скорости и не роняет их
  int gaitBad = 0; float gaitErr = 0; int gaitRuns = 0;
  for (int legs : {2, 4, 6}) for (float a : {.3f, .7f, 1.0f}) for (float v : {0.f, .4f, 1.0f, 1.8f}) {
    gait::Body b; b.legs = legs; b.a = legs == 2 ? a * .5f : a; b.w = .3f; gait::State st; gait::reset(b, st); gait::Cmd c; c.v = v;
    float sum = 0; bool fell = false;
    for (int i = 0; i < 3000; i++) { gait::step(b, st, c, GAIT_NET); if (!(st.z > .5f && std::fabs(st.pitch) < .7f && std::fabs(st.roll) < .7f)) fell = true; if (i >= 1000) sum += st.v; }
    float err = std::fabs(sum / 2000 - v); gaitErr += err; gaitRuns++; if (fell || err > .15f) gaitBad++;
  }
  printf("Нейросеть походки: %d прогонов, неудачных %d, средняя ошибка скорости %.3f\n", gaitRuns, gaitBad, gaitErr / gaitRuns);
  CHECK(gaitBad == 0, "звери ходят и бегают, не падая");
  // экосистема на настоящем рельефе стартовой системы
  printf("Экосистема:\n"); int deaths = 0;
  for (int i = 0; i < (int)s.planets.size(); i++) if (s.planets[i].landable() && s.planets[i].life > .05f) ecoTest(s, i, deaths);
  evolutionTest(s);
  weatherTest(s);
  printf("  погиб бы безоружный бродяга: %d раз\n", deaths);
  for (int i = 0; i < (int)s.planets.size(); i++) if (s.planets[i].biome == B_FOREST) { ragdollTest(s, i); chainTest(s, i); braveTest(s, i); }
  for (int i = 0; i < (int)s.planets.size(); i++) if (s.planets[i].landable()) { worldTest(s, i); aquaTest(s, i); }
  {   // океанический мир из соседних — там водятся левиафаны
    bool done = false;
    for (auto& [x, y2] : galaxy::neighbours(gx, gy, 120)) {
      SystemDesc n = galaxy::system(x, y2);
      for (int i = 0; i < (int)n.planets.size() && !done; i++) if (n.planets[i].biome == B_OCEAN && n.planets[i].life > .4f && n.planets[i].tempC > 0) { worldTest(n, i); aquaTest(n, i); done = true; }
      if (done) break;
    }
  }
  // выживание: без воды и еды человек умирает, но не сразу; припасы спасают
  { Systems n; Rng nr(3); Systems::World out; out.inside = false; out.breathable = true; out.tempC = 18;
    float thirst = -1, hunger = -1, dead = -1;
    for (int i = 0; i < 40000 && dead < 0; i++) { n.tick(.1f, out, nr); if (thirst < 0 && n.water <= 0) thirst = i * .1f; if (hunger < 0 && n.food <= 0) hunger = i * .1f; if (n.dead()) dead = i * .1f; }
    printf("Выживание без припасов: вода кончается на %.0f-й мин, смерть на %.0f-й%s\n", thirst / 60, dead / 60, hunger < 0 ? " (до голода не доживают)" : "");
    CHECK(thirst > 240 && thirst < 900, "жажда приходит за 4–15 минут");
    CHECK(dead > thirst + 30 && dead < 1500, "без воды умирают, но не мгновенно");
    Systems m; m.water = 20; m.food = 20; m.canteen = 1; m.inv[R_BIOMASS] = 1; m.inv[R_ICE] = 1;
    CHECK(m.drink() && m.water > 50 && m.eat(true, nr) && m.food > 55, "фляга и жареное мясо спасают");
    CHECK(m.meltIce() && m.canteen == 2, "из льда получается вода");
    m.bleed = 25; m.health = 30; CHECK(m.useMedkit() && m.bleed == 0 && m.health > 70, "аптечка останавливает кровь");
    Systems run; Systems::World fast = out; fast.work = 1; for (int i = 0; i < 200; i++) run.tick(.1f, fast, nr);
    CHECK(run.stamina <= 0, "за 20 секунд бега силы кончаются");
    for (int i = 0; i < 100; i++) run.tick(.1f, out, nr);
    CHECK(run.stamina > 90, "на отдыхе силы возвращаются");
    m.water = 44; m.canteen = 4; Systems c2; CHECK(c2.load(m.save()) && std::fabs(c2.water - 44) < .1f && c2.canteen == 4 && c2.medkits == m.medkits, "припасы сохраняются"); }
  // нагрев: суперскоростью можно лететь долго
  { Systems h2; Rng hr(9); float t2 = 0; while (h2.heat < 90 && t2 < 300) { h2.onBoost(.1f, 0, hr); t2 += .1f; }
    printf("Суперскорость до перегрева: %.0f с\n", t2); CHECK(t2 > 45, "двигатель не перегревается слишком быстро"); }
  // сохранение снаряжения и изученных видов
  {   // наследственность по Менделю: у двух носителей мутация проявляется у четверти потомков
    Dna carrier; carrier.ra = 1 << MR_ALBINO; Rng r(5); int shown = 0, hidden = 0;
    for (int i = 0; i < 4000; i++) { Gamete x = carrier.gamete(r), y = carrier.gamete(r); Dna c; c.a = x.g; c.ra = x.rec; c.b = y.g; c.rb = y.rec; shown += (c.shown() >> MR_ALBINO) & 1; hidden += (c.hidden() >> MR_ALBINO) & 1; }
    CHECK(shown > 850 && shown < 1150 && hidden > 1800 && hidden < 2200, "мутация: четверть проявляет, половина носит");
    Dna m; m.a.coat = 1; m.b.coat = 0; float lo = 1, hi = 0; for (int i = 0; i < 200; i++) { float c = m.gamete(r).g.coat; lo = std::min(lo, c); hi = std::max(hi, c); }
    CHECK(lo < .15f && hi > .85f, "признаки расходятся, а не смешиваются"); }
  {   // пятьдесят новых рецептов в каждой вкладке: все разные, каждый что-то даёт, бесконечной добычи нет
    std::set<std::string> names; int per[CAT_COUNT] = {}; bool empty = false, loop = false;
    for (int i = 0; i < HC_COUNT; i++) { names.insert(handDef(i).name); per[handCategory(i)]++; }
    static const float worth[R_COUNT] = {1, 1.5f, 1.5f, 4, 3, 1, 4, 1, 2, 2, 6, 2, 1, 1, 1, 1.5f, 3, 2, 4};
    for (int k = 0; k < 4 * HC_PER_TAB; k++) {
      const ExtraDef& e = extraDef(k); float in = 0, out = 0; for (const Cost& c : e.need) if (c.n > 0) in += worth[c.res] * c.n;
      if (extraInfo(e).empty() || in <= 0) empty = true;
      for (const Fx& f : e.fx) if (f.kind == EF_RES) out += worth[f.arg] * f.v;
      if (out > in) { loop = true; printf("     выгодный круг: %s %.1f → %.1f\n", e.name, in, out); }
    }
    printf("     крафтов по вкладкам: %d %d %d %d\n", per[0], per[1], per[2], per[3]);
    CHECK((int)names.size() == HC_COUNT && !empty, "все крафты разные и с эффектом");
    CHECK(!loop, "сырьё не делается из меньшего сырья");
    int done = 0; for (int k = 0; k < 4 * HC_PER_TAB; k++) { Systems a; for (int& v : a.inv) v = 99; a.outdoors = true; a.food = a.water = a.health = a.stamina = a.filter = 20; a.suitO2 = 10; a.canteen = 0; a.fuel = 5; a.hull = a.power = a.o2 = 20; a.heat = 80; done += a.handCraft(HC_BASE_COUNT + k); }
    CHECK(done == 4 * HC_PER_TAB, "каждый новый крафт получается");
    Systems a; for (int& v : a.inv) v = 999; for (int k = 3 * HC_PER_TAB; k < 4 * HC_PER_TAB; k++) a.handCraft(HC_BASE_COUNT + k);
    Systems b2; CHECK(b2.load(a.save()) && b2.extra.count() == (size_t)HC_PER_TAB && std::fabs(b2.stat(SK_ARMOR) - a.stat(SK_ARMOR)) < .001f && a.stat(SK_ARMOR) > 0 && a.stat(SK_ARMOR) <= .551f, "снаряжение сохраняется, прибавки с потолком");
  }
  {   // постройки
    std::set<std::string> names; for (int t = 0; t < MD_COUNT; t++) names.insert(moduleDef(t).name);
    extern int buildExtraCount();
    CHECK(buildExtraCount() == MD_EXTRA && (int)names.size() == MD_COUNT, "все постройки разные");
    Builder bl; Base b; b.sx = b.sy = 0; b.planet = 0; int drillT = -1; for (int t = MD_BASE_COUNT; t < MD_COUNT; t++) if (moduleFn(t) == FN_MAKE) { drillT = t; break; }
    int wind = -1; for (int t = MD_BASE_COUNT; t < MD_COUNT; t++) if (moduleFn(t) == FN_WIND) wind = t;
    b.pieces.push_back({drillT, 0, 0, 0, 0, 0}); b.pieces.push_back({wind, 1, 0, 0, 0, 0}); bl.bases.push_back(b);
    for (int i = 0; i < 600; i++) bl.tick(1, 0, .5f, 0, 0, 0, 5);
    CHECK(bl.bases[0].pieces[0].stored > 10, "буровая копит руду от ветряка даже ночью");
    // свой дом: пол, стены, дверь, крыша — всё ставится прицелом, как в игре
    auto named = [](const char* n) { for (int t = 0; t < MD_COUNT; t++) if (std::string(moduleDef(t).name) == n) return t; return -1; };
    Builder h; auto flat0 = [](const void*, float, float) { return 0.f; };
    auto build = [&](const char* n, vec3 eye, vec3 at, int rot = 0) { Builder::Query q; q.eye = eye; q.look = normalize(at - eye); q.sx = q.sy = q.planet = 0; q.type = named(n); q.rot = rot; q.ground = flat0; Spot sp = h.aim(q); if (sp.ok) h.place(sp, q); else printf("  не встало: %s (%s)\n", n, sp.why); return sp.ok; };
    bool ok = build("Дощатый пол", {0, 1.7f, 5}, {0, 0, 0}); vec3 o = h.bases.empty() ? vec3(0) : h.bases[0].anchor, in_ = o + vec3(0, 1.6f, 0);
    ok = ok && build("Сруб", in_, o + vec3(1.7f, 0, 0)) && build("Фахверк с окном", in_, o + vec3(-1.7f, 0, 0)) && build("Кирпичная стена", in_, o + vec3(0, 0, -1.7f)) && build("Деревянная дверь", in_, o + vec3(0, 0, 1.7f));
    CHECK(ok, "пол и стены ставятся прицелом");
    auto shelterAt = [&](vec3 p) { return h.inside(0, 0, 0, p, vec3(0)); };
    CHECK(shelterAt(in_) < 0, "без крыши — не дом");
    ok = build("Черепичная крыша", in_, o + vec3(1.9f, 2.4f, 0)); CHECK(ok && h.bases[0].pieces.back().gy == 1, "крыша ложится на стены");
    CHECK(shelterAt(in_) == 0 && h.inHut && h.sealedHouse, "закрытый дом — укрытие"); CHECK(shelterAt(o + vec3(6, 1.6f, 0)) < 0, "снаружи укрытия нет");
    CHECK(!build("Сруб", in_, o + vec3(1.7f, 0, 0)) || h.bases[0].pieces.back().gx != 0, "вторая стена на то же место не встаёт");
    while (h.bases[0].pieces.size() > 6) h.remove(0, (int)h.bases[0].pieces.size() - 1);
    ok = build("Стул", in_, o + vec3(1.0f, 0, .75f)) && build("Сундук", in_, o + vec3(-1.0f, 0, -1.0f)); CHECK(ok && h.bases[0].pieces.back().ox < -.5f && h.bases[0].pieces.back().gx == 0, "мебель ставится туда, куда смотришь");
    CHECK(!build("Стул", in_ + vec3(0, .1f, 0), o + vec3(1.0f, 0, .4f)), "мебель не встаёт сквозь мебель");
    size_t doorI = 4; CHECK(h.doorAt(h.bases[0].pieces[doorI]), "дверь на месте"); vec3 walk = o + vec3(0, .02f, 1.2f), was = walk;
    for (int i = 0; i < 40; i++) { walk.z += .05f; h.collide(0, 0, 0, walk, .32f, 1.75f, vec3(0)); } CHECK(walk.z < o.z + 1.95f, "закрытая дверь не пускает");
    h.bases[0].pieces[doorI].stored = 1; walk = was; for (int i = 0; i < 40; i++) { walk.z += .05f; h.collide(0, 0, 0, walk, .32f, 1.75f, vec3(0)); } CHECK(walk.z > o.z + 2.5f, "в открытую дверь проходишь");
    CHECK(shelterAt(in_) == 0 && !h.sealedHouse, "с открытой дверью тепло, но не герметично");
    std::istringstream sv(h.save()); Builder h2; std::string ln; while (std::getline(sv, ln)) { std::istringstream r(ln); std::string k; r >> k; h2.loadLine(k, r); }
    CHECK(h2.save() == h.save() && h2.bases[0].pieces.size() == h.bases[0].pieces.size() && h2.bases[0].pieces.back().ox != 0, "дом с мебелью сохраняется");
    h.remove(0, 1); CHECK(shelterAt(in_) < 0, "без стены дом — не укрытие");
  }
  { Systems a; a.inv[R_HIDE] = 4; a.inv[R_FIBER] = 3; a.inv[R_HERB] = 2; a.inv[R_WOOD] = 1;
    CHECK(a.handCraft(HC_FUR) && a.has(KT_FUR) && !a.canHandCraft(HC_FUR), "накидка шьётся один раз");
    CHECK(a.handCraft(HC_WARMTEA) && a.buff[BF_WARM] > 0, "отвар греет");
    Systems b; CHECK(b.load(a.save()) && b.has(KT_FUR) && b.buff[BF_WARM] > 0, "снаряжение и настои сохраняются"); }
  { Systems a; a.gear[1] = true; a.nails = 17; a.flares = 5; a.bestiary = {11u, 22u}; a.inv[R_BIOMASS] = 4;
    Systems b; CHECK(b.load(a.save()) && b.gear[1] && !b.gear[0] && b.nails == 17 && b.flares == 5 && b.bestiary.count(22u) && b.inv[R_BIOMASS] == 4, "снаряжение и бестиарий сохраняются"); }
  printf(fails ? "ИТОГ: ошибок %d\n" : "ИТОГ: всё в порядке\n", fails);
  return fails ? 1 : 0;
}
