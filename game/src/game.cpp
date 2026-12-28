#include "game.h"
#include "build_extra.h"
#include <algorithm>
#include <cstdio>
#include "core/util.h"
#include "space.h"
#include <filesystem>
#include <sstream>

static vec3 fwdOf(float yaw, float pitch) { return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)}; }
static vec3 rightOf(float yaw) { return {std::cos(yaw), 0, -std::sin(yaw)}; }
static const vec3 DOOR_LOCAL{0, 1.2f, 5.4f};
static const float TETHER = 90;   // длина троса в открытом космосе

float Game::dayT() const { float len = (planet ? planet->desc.dayHours : 24) * 30; float t = dayBase + playTime / std::max(len, 200.f); return t - std::floor(t); }
uint64_t Game::depKey(int id) const {
  if (id < Planet::FAR_ID) return ((uint64_t)system.seed << 24) ^ ((uint64_t)pidx << 16) ^ (uint64_t)id;
  return ((uint64_t)system.seed << 34) ^ ((uint64_t)pidx << 30) ^ (uint64_t)id;   // дальние: номер несёт координаты куска
}

void Game::init(uint32_t seed) {
  galaxy::seed = seed;
  galaxy::findStart(gx, gy);
  system = galaxy::system(gx, gy);
  ship.build();
  gore.init(); arms.init();
  hasSave = fs::exists(savePath());
}

void Game::newGame() {
  galaxy::findStart(gx, gy); system = galaxy::system(gx, gy);
  sys = Systems(); dropWorld(); mined.clear(); cut.clear(); visited.clear(); base.bases.clear(); undo.clear(); buildMode = false; shelter = -1; foundX = 1 << 30;
  held = weapon = H_DRILL;
  pidx = 0; for (size_t i = 0; i < system.planets.size(); i++) if (system.planets[i].biome == B_FOREST) pidx = (int)i;
  loc = LOC_SPACE; who = IN_SHIP; panel = P_NONE; screen = SCR_PLAY;
  parkNear(pidx, 2.4f); navTarget = -1; courseSet = false; boost = overheated = false; pendingLand = false;
  pos = {0, 0, 1.2f}; yaw = 0; pitch = -.05f; seated = false; lampOn = false; wasDark = false;
  playTime = 0; fade = 2.5f; door = 0;
  // первая цепочка: лампа сгорела, вольфрам — только на ядовитой планете
  sys.breakPart(F_LAMP); sys.breakPart(F_FILTER);
  sys.inv[R_IRON] = 2; sys.inv[R_COPPER] = 1; sys.inv[R_CARBON] = 1;
  sys.lastEvent.clear(); seenEvent = sys.eventNo;
  markVisited();
  say("Щелчок. Свет погас. Корабль в пустоте, где-то в незнакомой системе.");
  audio::play(SFX_LAMP, 1);
}

// ---------------- переходы ----------------
static float planetGround(const void* p, float x, float z) { return ((const Planet*)p)->height(x, z); }

Builder::Query Game::buildQuery() const {
  Builder::Query q; q.eye = eyeWorld(); q.sx = gx; q.sy = gy; q.planet = baseWorld(); q.type = buildSel; q.rot = buildRot; q.spaceShift = baseShift();
  q.look = who == EVA ? (shipRot() * vec4(fwdOf(yaw, pitch), 0)).xyz() : fwdOf(yaw, pitch);
  if (onPlanet() && planet) { q.ground = planetGround; q.ctx = planet.get(); if (planet->water) q.liquid = planet->waterLevel; }
  return q;
}

// строить и разбирать — только в скафандре
void Game::construct(float dt, const Controls& in) {
  spot = Spot();
  if (in.slot >= 1 && in.slot <= BUILD_CATS) { buildSel = modulesIn(in.slot - 1).front(); audio::play(SFX_CLICK, .4f, 1.1f); }
  if (in.wheel != 0) {
    std::vector<int> v = modulesIn(moduleCat(buildSel)); int at = (int)(std::find(v.begin(), v.end(), buildSel) - v.begin()), n = (int)v.size();
    buildSel = v[(size_t)((at + (in.wheel > 0 ? n - 1 : 1)) % n)]; audio::play(SFX_CLICK, .4f, 1.3f);
  }
  if (in.rotate) { buildRot = (buildRot + 1) % 4; audio::play(SFX_CLICK, .4f, .8f); }
  Builder::Query q = buildQuery();
  int bi = -1, pi = -1;
  if (in.pick && base.pick(gx, gy, q.planet, q.eye, q.look, 9, q.spaceShift, bi, pi)) {   // пипетка: взять такую же
    const Piece& p = base.bases[(size_t)bi].pieces[(size_t)pi]; buildSel = p.type; buildRot = p.rot & 3; audio::play(SFX_CLICK, .5f, 1.5f); say(std::string("Выбрано: ") + moduleDef(p.type).name);
  }
  if (in.undo && !undo.empty()) {   // отменить последнее построенное
    Piece last = undo.back().second; vec3 anchor = undo.back().first; undo.pop_back(); bool done = false;
    for (size_t i = 0; i < base.bases.size() && !done; i++) { Base& b = base.bases[i]; if (!Builder::here(b, gx, gy, q.planet) || length(b.anchor - anchor) > .01f) continue;
      for (size_t k = b.pieces.size(); k-- > 0;) { const Piece& p = b.pieces[k]; if (p.type != last.type || p.gx != last.gx || p.gy != last.gy || p.gz != last.gz || p.rot != last.rot || p.ox != last.ox || p.oz != last.oz) continue;
        for (const Cost& c : moduleDef(p.type).need) if (c.n > 0) sys.inv[c.res] += c.n;
        say(std::string("Отменено: ") + moduleDef(p.type).name); audio::play(SFX_PICK, .6f, .7f); base.remove((int)i, (int)k); done = true; break; } }
  }
  bi = pi = -1;
  if (in.dismantle && base.pick(gx, gy, q.planet, q.eye, q.look, 7, q.spaceShift, bi, pi)) {
    unbuildHold += dt / .7f; buildHold = 0; hold = unbuildHold; working = true;
    if (rng.chance(dt * 6)) audio::play(SFX_CRAFT, .3f, rng.range(.6f, .8f));
    if (unbuildHold >= 1) {
      unbuildHold = 0; hold = 0; const ModuleDef& d = moduleDef(base.bases[(size_t)bi].pieces[(size_t)pi].type);
      for (const Cost& c : d.need) if (c.n > 0) sys.inv[c.res] += c.n;
      say(std::string("Разобрано: ") + d.name + " — сырьё вернулось в трюм"); base.remove(bi, pi); audio::play(SFX_PICK);
    }
    return;
  }
  unbuildHold = 0;
  spot = base.aim(q);
  const ModuleDef& d = moduleDef(buildSel);
  if (spot.ok) {   // не строить в корабле и в себе
    vec3 c = Builder::cellPos(spot.anchor - (spot.p.type >= 0 && loc == LOC_SPACE ? spacePos : vec3(0)), spot.p) + vec3(0, 1.4f, 0);
    vec3 l = (inverse(shipMatrix()) * vec4(c, 1)).xyz();
    if (std::fabs(l.x) < 5.4f && l.y > -3 && l.y < 5.6f && l.z > -9.6f && l.z < 8) { spot.ok = false; spot.why = "Мешает корабль"; }
  }
  if (in.fire && !in.dismantle) {
    if (!spot.ok) { if (in.firePressed) { say(spot.why); audio::play(SFX_ERROR, .5f); } buildHold = 0; }
    else if (!sys.canPay(d.need)) { if (in.firePressed) { say(std::string("Не хватает сырья на «") + d.name + "»"); audio::play(SFX_ERROR, .5f); } buildHold = 0; }
    else {
      buildHold += dt / .5f; hold = buildHold; working = true; work = std::max(work, .3f); noise = std::max(noise, 14.f);
      if (rng.chance(dt * 7)) audio::play(SFX_CRAFT, .3f, rng.range(.9f, 1.4f));
      if (buildHold >= 1) { buildHold = 0; hold = 0; sys.pay(d.need); base.place(spot, q); undo.push_back({spot.anchor, spot.p}); if (undo.size() > 40) undo.erase(undo.begin()); audio::play(SFX_IMPACT, .25f, rng.range(1.5f, 1.9f)); audio::play(SFX_PICK, .6f); say(std::string("Построено: ") + d.name); }
    }
  } else buildHold = 0;
}

void Game::dropWorld() {
  fauna.clear(); planet.reset(); gore.clear(); arms.clear();
  scan = ScanInfo(); hunters = 0; threatDist = 1e9f; threatKind = -1;
}
void Game::buildSurface() {
  if (planet && planet->sys.seed == system.seed && planet->index == pidx) return;
  dropWorld(); meshes::collect();
  planet = std::make_unique<Planet>();
  planet->generate(system, pidx);
  planet->detail = quality <= 0 ? .4f : quality == 1 ? .6f : quality == 2 ? .8f : 1.f;
  planet->felled = [this](uint64_t id) { auto it = cut.find(plantKey(id)); return it != cut.end() && playTime - it->second < 900; };
  planet->onDeposit = [this](Deposit& d) { auto it = mined.find(depKey(d.id)); if (it != mined.end()) d.amount = it->second; };
  planet->buildMeshes();
  fauna.spawn(*planet);
  // корабль разворачивается носом на самый интересный вид: вода, горы, месторождения; трап — на сушу
  float best = -1e9f; vec3 L = planet->landing;
  for (int k = 0; k < 32; k++) {
    float a = k * TAU / 32; vec3 f = fwdOf(a, 0); float score = 0, maxEl = -1;
    for (float d = 30; d < 1500; d *= 1.18f) { vec3 p = L + f * d; float h = planet->height(p.x, p.z); if (planet->water && h < planet->waterLevel) { score += (d < 300 ? .17f : .07f) * (planet->lava || planet->desc.biome == B_OCEAN ? 1.6f : 1.f); h = planet->waterLevel; } maxEl = std::max(maxEl, (h - L.y - 3) / d); }
    score += std::min(maxEl, .2f) * 6 - std::max(0.f, maxEl - .32f) * 9;
    float back = planet->height(L.x - f.x * 9, L.z - f.z * 9); score -= std::fabs(back - L.y) * .15f;
    if (planet->water && back < planet->waterLevel + .3f) score -= 6;
    if (score > best) { best = score; bestYaw = a; }
  }
  shipYaw = aimYaw = bestYaw; shipPitch = shipRoll = aimPitch = 0;
  shipAt = planet->landing + vec3(0, -Ship::GROUND, 0);
}

static uint64_t worldKey(const SystemDesc& s, int planet) { return (uint64_t)s.seed << 8 | (uint32_t)planet; }
void Game::markVisited() { visited.insert(worldKey(system, pidx)); }

const std::vector<Game::World>& Game::unexplored() {
  if (foundX == gx && foundY == gy && foundSeen == visited.size()) return found;
  foundX = gx; foundY = gy; foundSeen = visited.size(); found.clear();
  // ближние звёзды по очереди, пока не наберётся достаточно миров; галактика без краёв, так что они найдутся всегда
  for (float range = sys.warpRange(); found.size() < 8 && range < 100; range *= 1.6f) {
    found.clear();
    auto near = galaxy::neighbours(gx, gy, range);
    std::sort(near.begin(), near.end(), [&](const std::pair<int, int>& a, const std::pair<int, int>& b) { return galaxy::distance(gx, gy, a.first, a.second) < galaxy::distance(gx, gy, b.first, b.second); });
    for (auto& [x, y] : near) {
      if (found.size() >= 14) break;
      SystemDesc n = galaxy::system(x, y); int taken = 0;
      for (int i = 0; i < (int)n.planets.size() && taken < 3; i++) if (n.planets[i].landable() && !visited.count(worldKey(n, i))) { found.push_back({x, y, i, n.planets[i], n.name, galaxy::distance(gx, gy, x, y)}); taken++; }
    }
  }
  return found;
}

void Game::jumpTo(int x, int y, int planet) {
  if (loc == LOC_JUMP || (x == gx && y == gy)) return;
  if (who != IN_SHIP) { plotCourse(x, y, planet); say("Курс проложен. Сядьте за штурвал и нажмите J"); return; }
  float ly = galaxy::distance(gx, gy, x, y), need = sys.jumpFuel(ly) + (loc == LOC_SURFACE ? sys.takeoffFuel(this->planet->desc.gravity) : 0);
  const char* why = ly > sys.warpRange() ? "Слишком далеко для катушек." : sys.fuel < need ? "Не хватает топлива для прыжка: переработайте сырьё у двигателя." : sys.heat > 80 ? "Перед прыжком двигатель должен остыть." : nullptr;
  if (why) { say(why); audio::play(SFX_ERROR); return; }
  plotCourse(x, y, planet);
  if (loc != LOC_SPACE) { if (loc == LOC_SURFACE) sys.fuel -= sys.takeoffFuel(this->planet->desc.gravity); door = 0; seated = true; leaveAtmosphere(); }
  jump(x, y, planet);
}

void Game::jump(int x, int y, int planet) {
  if (loc != LOC_SPACE) return;
  float ly = galaxy::distance(gx, gy, x, y), need = sys.jumpFuel(ly);
  if (ly > sys.warpRange()) { say("Слишком далеко для катушек."); audio::play(SFX_ERROR); return; }
  if (sys.fuel < need) { say("Не хватает топлива для прыжка."); audio::play(SFX_ERROR); return; }
  if (sys.heat > 80) { say("Перед прыжком двигатель должен остыть."); audio::play(SFX_ERROR); return; }
  sys.fuel -= need; destGx = x; destGy = y; destP = planet; transT = 0; transDur = 11; loc = LOC_JUMP; panel = P_NONE; boost = false;
  faceTo(courseSet && course.x == x && course.y == y ? courseDir() : shipForward()); seated = true; who = IN_SHIP; yaw = 0; pitch = -.08f;
  sys.onTravel(true, system.danger, rng);
}

void Game::arrive(int planetIdx) {
  pidx = planetIdx; loc = LOC_SPACE;
  markVisited(); courseSet = false; navTarget = -1;
  say("Выход из прыжка: " + here().name + " — " + biomeName(here().biome));
  save();
}

void Game::exitShip() {
  if (loc == LOC_SURFACE) {
    who = ON_FOOT; mat4 W = shipMatrix(); pos = (W * vec4(0, -.2f, 5.9f, 1)).xyz(); yaw = shipYaw + PI; pitch = -.05f; vel = vec3(0); grounded = false;
  } else if (loc == LOC_SPACE) {
    who = EVA; pos = {0, 1.3f, 6.6f}; vel = {0, 0, .3f}; yaw = PI; pitch = 0; shipVel = vec3(0);
  } else { say("Шлюз заблокирован: корабль в полёте"); return; }
  door = 1; panel = P_NONE; infoT = 6; slotT = 4; audio::play(SFX_DOOR);
  if (!hintBuild) { hintBuild = true; say(who == EVA ? "B — стройка станции. Пробоины на обшивке — E" : "B — стройка базы. M — карта миров"); }
}
void Game::enterShip() {
  buildMode = false; shelter = -1; who = IN_SHIP; pos = {0, 0, 3.9f}; vel = vec3(0); yaw = 0; pitch = 0; door = 1; audio::play(SFX_DOOR);
}

void Game::die(const std::string& why) { screen = SCR_DEAD; deathReason = why; panel = P_NONE; audio::play(SFX_HURT); fs::remove(savePath()); hasSave = false; }

// ---------------- ходьба ----------------
void Game::walk(float dt, const Controls& in) {
  if (sys.stamina <= 0) winded = true; else if (sys.stamina > 30) winded = false;
  bool moving = std::fabs(in.move) + std::fabs(in.strafe) > .1f, run = in.run && !winded;
  float speed = (run ? 5.6f : 3.0f) * (sys.up[U_BOTTLE] ? .93f : 1) * (winded ? .8f : 1) * (1 + sys.stat(SK_SPEED) + (sys.buff[BF_SPEED] > 0 ? .25f : 0));
  if (who == ON_FOOT && run && moving && !in.crouch) work = 1;
  crouch = who == ON_FOOT && in.crouch;
  crouchK = clampf(crouchK + (crouch ? dt : -dt) * 5, 0, 1);
  if (crouch) speed = 1.5f;
  vec3 wish = fwdOf(yaw, 0) * in.move + rightOf(yaw) * in.strafe;
  if (length(wish) > 1) wish = normalize(wish);

  if (who == IN_SHIP) {
    if (seated) {   // на земле встают любым шагом; в полёте WASD — это штурвал, встают на Q
      if (panel == P_NONE && loc != LOC_JUMP && (in.stand || (loc == LOC_SURFACE && std::fabs(in.move) + std::fabs(in.strafe) > .5f))) { seated = false; pos = {0, 0, -2.4f}; }
      return;
    }
    vec3 before = pos; pos += wish * (std::min(speed, 3.6f) * dt); pos.y = 0; ship.collideInside(pos, .28f);
    stepAcc += length(pos - before);
    if (stepAcc > .75f) { stepAcc = 0; audio::play(SFX_STEP_METAL, .25f, rng.range(.85f, 1.15f)); }
    return;
  }
  if (who == EVA) {   // ранцевые сопла: летим туда, куда смотрим; корабль и постройки твёрдые
    mat4 W = shipMatrix(), inv = inverse(W), R = shipRot();
    vec3 look = fwdOf(yaw, pitch);
    vec3 a = look * in.move + rightOf(yaw) * in.strafe + vec3(0, in.vert, 0);
    if (length(a) > 1) a = normalize(a);
    a = (R * vec4(a, 0)).xyz();
    float top = in.run ? 7.f : 4.f;
    vel += a * ((in.run ? 5.f : 3.2f) * dt); vel *= std::exp(-dt * (length(a) < .1f ? 1.1f : .4f));
    float l = length(vel); if (l > top) vel *= top / l;
    pos += vel * dt;
    vec3 door3 = (W * vec4(DOOR_LOCAL, 1)).xyz(); vec3 t = pos - door3; float d = length(t);
    // трос 90 м; у своей станции держаться можно и за неё
    if (d > TETHER && base.nearestDist(gx, gy, -1, pos, spacePos) > 25) { pos = door3 + t * (TETHER / d); vel -= t * (std::max(0.f, dot(vel, t)) / (d * d)); }
    const vec3 lo{-4.1f, -.7f, -8.0f}, hi{4.1f, 4.1f, 5.6f};
    vec3 lp = (inv * vec4(pos, 1)).xyz();
    if (lp.x > lo.x && lp.x < hi.x && lp.y > lo.y && lp.y < hi.y && lp.z > lo.z && lp.z < hi.z) {
      float e[6] = {lp.x - lo.x, hi.x - lp.x, lp.y - lo.y, hi.y - lp.y, lp.z - lo.z, hi.z - lp.z}; int m = 0; for (int i = 1; i < 6; i++) if (e[i] < e[m]) m = i;
      vec3 n(0); int ax = m / 2; lp[ax] = (m & 1) ? hi[ax] : lo[ax]; n[ax] = (m & 1) ? 1.f : -1.f;
      pos = (W * vec4(lp, 1)).xyz(); n = (R * vec4(n, 0)).xyz(); vel -= n * std::min(0.f, dot(vel, n));
    }
    vec3 feet = pos - vec3(0, .7f, 0); base.collide(gx, gy, -1, feet, .35f, 1.05f, spacePos, &vel); pos = feet + vec3(0, .7f, 0);
    if (length(a) > .1f && rng.chance(dt * 3)) audio::play(SFX_SUIT, .25f, rng.range(.8f, 1.2f));
    return;
  }
  // на поверхности
  const Planet& P = *planet; float g = P.desc.gravity;
  vec3 before = pos;
  bool liquid = P.water && !P.lava && liquidWater(P.desc), ice = P.water && !P.lava && !liquid;
  float depth = P.water ? P.waterLevel - P.height(pos.x, pos.z) : 0;
  const float FLOAT = 1.18f;   // так глубоко под водой ступни, когда человек держится на плаву (глаза и руки над гладью)
  bool was = swimming;
  swimming = liquid && depth > 1.3f && pos.y < P.waterLevel - .85f;
  if (swimming && !was) audio::play(SFX_STEP, .9f, .5f);
  if (swimming) { crouch = false; if (!was && vel.y < -1) vel.y *= .35f; if (!hintSwim) { hintSwim = true; say("Плывёте. Пробел — всплыть, Ctrl — нырнуть; глядя вниз и вперёд — тоже нырок"); } }
  if (!ice && depth > .2f) speed *= swimming ? (run ? .62f : .75f) : .55f;
  if (swimming) work = std::max(work, moving ? .6f : .25f);
  float control = grounded ? 1.f : .25f;
  vec3 hv{vel.x, 0, vel.z}; hv += (wish * speed - hv) * std::min(1.f, dt * 10 * control);
  vel.x = hv.x; vel.z = hv.z;
  if (swimming) {   // вода держит: сам собой человек всплывает к поверхности
    float floatY = P.waterLevel - FLOAT; bool under = pos.y < floatY - .25f;
    float want = in.crouch ? -2.f : in.jump ? 2.2f : clampf((floatY - pos.y) * 1.6f, -1.5f, .6f);
    if (!in.jump && std::fabs(in.move) > .1f && (under || pitch < -.45f)) want = std::sin(pitch) * in.move * 2.6f;
    vel.y += (want - vel.y) * std::min(1.f, dt * 5);
    grounded = false;
  } else {
    vel.y -= g * dt;
    if (in.jump && grounded && !winded) { vel.y = 3.4f * std::sqrt(1 + sys.stat(SK_JUMP)); grounded = false; sys.stamina = std::max(0.f, sys.stamina - 8); audio::play(SFX_STEP, .5f, .8f); }
  }
  pos += vel * dt;
  if (swimming) pos.y = std::min(pos.y, P.waterLevel - FLOAT + .12f);
  P.collide(pos, .32f);
  base.collide(gx, gy, pidx, pos, .32f, 1.75f, vec3(0), &vel);
  mat4 W = shipMatrix(), inv = inverse(W);
  vec3 lp = (inv * vec4(pos, 1)).xyz(); ship.collideOutside(lp, .32f); pos = (W * vec4(lp, 1)).xyz();
  float ground = P.height(pos.x, pos.z);
  if (ice) ground = std::max(ground, P.waterLevel);   // по замёрзшему морю идут пешком
  lp = (inv * vec4(pos, 1)).xyz(); float rh = ship.rampHeight(lp);
  if (rh > -1e8f && lp.y > rh - .6f) ground = std::max(ground, (W * vec4(lp.x, rh, lp.z, 1)).xyz().y);
  float built = base.floorAt(gx, gy, pidx, pos + vec3(0, grounded ? .15f : 0.f, 0), vec3(0));
  if (built > ground) ground = built;
  if (pos.y <= ground + (grounded && vel.y <= 0 ? .35f : 0)) {
    if (vel.y < -6.5f) { sys.health -= (-vel.y - 6.5f) * 6; audio::play(SFX_HURT); }
    if (!grounded && vel.y < -2) audio::play(SFX_STEP, .8f, .7f);
    pos.y = ground; vel.y = 0; grounded = true;
  } else grounded = false;
  if (P.lava && ground < P.waterLevel + .15f) { sys.health -= 25 * dt; hurtT = .5f; }
  if (swimming) { float d = length(vec3(pos.x - before.x, 0, pos.z - before.z)); stepAcc += d; if (stepAcc > 1.7f) { stepAcc = 0; audio::play(SFX_STEP, .3f, rng.range(.45f, .6f)); } }
  if (grounded) { float d = length(vec3(pos.x - before.x, 0, pos.z - before.z)); stepAcc += d; bob += d * 2.2f; if (stepAcc > 1.4f) { stepAcc = 0; audio::play(rh > -1e8f ? SFX_STEP_METAL : SFX_STEP, crouch ? .12f : .35f, rng.range(.8f, 1.2f)); } }
  float loud = length(vec3(pos.x - before.x, 0, pos.z - before.z)) / std::max(dt, 1e-4f);
  noise = std::max(noise - dt * 30, crouch ? 3.f : loud > 4 ? 18.f : loud > .5f ? 8.f : 4.f);
}

// ---------------- взаимодействие ----------------
static std::vector<int> stationFaults(int type) {
  switch (type) {
    case ST_POWER: return {F_WIRING, F_REGULATOR};
    case ST_O2: return {F_PUMP, F_FILTER};
    case ST_ENGINE: return {F_COOLANT};
    case ST_LAMP: return {F_LAMP};
    case ST_PANEL: return {F_PANEL};
    case ST_NOZZLE: return {F_NOZZLE};
    case ST_BREACH: return {F_BREACH};
    default: return {};
  }
}
static std::string needText(const Cost* c, const int* inv) {
  std::string s; for (int i = 0; i < 3; i++) if (c[i].n > 0) { if (!s.empty()) s += ", "; s += std::string(resName(c[i].res)) + " " + std::to_string(inv[c[i].res]) + "/" + std::to_string(c[i].n); }
  return s;
}

void Game::interact(float dt, const Controls& in) {
  prompt.clear();
  working = false;
  vec3 eyeL = (inverse(shipMatrix()) * vec4(eyeWorld(), 1)).xyz();
  vec3 look = fwdOf(yaw, pitch);
  vec3 dirL = who == ON_FOOT ? fwdOf(yaw - shipYaw, pitch) : look;
  if (who == EVA) look = (shipRot() * vec4(look, 0)).xyz();
  if (buildMode) { if (who != IN_SHIP) { construct(dt, in); if (who == ON_FOOT) combat(dt, in, false); return; } buildMode = false; }
  spot = Spot();

  if (who == IN_SHIP && seated) {
    if (loc == LOC_SURFACE) prompt = "[Пробел] Взлёт · [E] Навигация и прыжок · WASD — встать";
    if (loc != LOC_JUMP && in.jumpDrive) { if (courseSet) jumpTo(course.x, course.y, course.planet); else openNav(); }
    if (loc != LOC_JUMP && in.usePressed) openNav();
    if (loc == LOC_SURFACE && in.jump) takeoff();
    hold = 0; return;
  }
  // ближайшее место под взглядом
  const Station* st = nullptr; float bestA = 1e9f;
  for (const Station& s : ship.stations) {
    if (s.outside == (who == IN_SHIP)) continue;
    vec3 d = s.pos - eyeL; float dist = length(d); float reach = who == IN_SHIP ? 2.4f : s.type == ST_PANEL ? 5.5f : 3.4f;
    if (dist > reach) continue;
    float t = dot(d, dirL); if (t < 0) continue;
    float off = length(d - dirL * t) / s.r; if (off < 1 && off < bestA) { bestA = off; st = &s; }
  }
  bool stationBusy = st != nullptr;
  if (st) {
    int active = -1; for (int f : stationFaults(st->type)) if (sys.fault[f] && active < 0) active = f;
    if (st->type == ST_BREACH && active >= 0 && sys.known[active] && !sys.parts[active]) stationBusy = false;   // заплаты нет — остаётся варить вмятины
    if (active >= 0) {
      const FaultDef& fd = faultDef(active);
      if (!sys.known[active]) {
        prompt = std::string(st->name) + " — [E, удерживать] диагностика";
        if (in.use) { working = true; hold += dt / 1.6f; if (hold >= 1) { sys.known[active] = true; hold = 0; audio::play(SFX_PICK); say(std::string(fd.name) + ". Нужна деталь: " + fd.part + " (" + needText(fd.need, sys.inv) + ")"); } }
      } else if (sys.parts[active] > 0) {
        prompt = std::string(fd.name) + " — [E, удерживать] установить: " + fd.part;
        if (in.use) { working = true; hold += dt / 2.8f; if (rng.chance(dt * 4)) audio::play(SFX_CRAFT, .35f, rng.range(.8f, 1.3f)); if (hold >= 1) { sys.install(active); hold = 0; audio::play(active == F_LAMP ? SFX_LAMP : SFX_PICK); } }
      } else {
        prompt = std::string(fd.name) + " — нет детали «" + fd.part + "» (соберите на верстаке: " + needText(fd.need, sys.inv) + ")";
      }
    }
    if (active < 0 || (sys.known[active] && sys.parts[active] == 0)) {
      std::string open;
      switch (st->type) {
        case ST_SEAT: open = "[E] Сесть за штурвал"; break;
        case ST_POWER: open = "[E] Силовой щит"; break;
        case ST_O2: open = "[E] Кислородный блок"; break;
        case ST_ENGINE: open = "[E] Переработка топлива"; break;
        case ST_BENCH: open = "[E] Верстак"; break;
        case ST_DOOR: open = loc == LOC_SURFACE ? "[E] Выйти наружу" : loc == LOC_SPACE ? "[E] Выход в открытый космос (на тросе)" : "Шлюз заблокирован в полёте"; break;
        case ST_DOOR_OUT: open = "[E] Вернуться на корабль"; break;
        case ST_BREACH: if (active < 0 && sys.hull < 99) { open = std::string("[E, удерживать] Залатать корпус (Железо ") + std::to_string(sys.inv[R_IRON]) + "/2)"; if (in.use && sys.inv[R_IRON] >= 2) { working = true; hold += dt / 2.5f; if (hold >= 1) { hold = 0; sys.inv[R_IRON] -= 2; sys.hull = std::min(100.f, sys.hull + 18); audio::play(SFX_CRAFT); } } } break;
        default: if (active < 0) open = std::string(st->name) + " — в порядке"; break;
      }
      if (!open.empty()) prompt = prompt.empty() ? open : prompt + "\n" + open;
      if (in.usePressed) switch (st->type) {
        case ST_SEAT: seated = true; yaw = 0; pitch = -.12f; pos = {0, 0, -3.3f}; aimYaw = shipYaw; aimPitch = shipPitch; break;
        case ST_POWER: panel = P_POWER; break;
        case ST_O2: panel = P_O2; break;
        case ST_ENGINE: panel = P_ENGINE; break;
        case ST_BENCH: panel = P_BENCH; break;
        case ST_DOOR: exitShip(); break;
        case ST_DOOR_OUT: enterShip(); break;
        default: break;
      }
    }
  }
  // пробоины на обшивке: заваривать снаружи, стоя или паря рядом
  bool atDent = false;
  if (who != IN_SHIP && !stationBusy) {
    mat4 W = shipMatrix(); vec3 eye = eyeWorld(); int n = Ship::dentCount(sys.hull);
    for (int i = 0; i < n && !atDent; i++) {
      vec3 c = (W * vec4(Ship::dent(i).pos, 1)).xyz(); float t = dot(c - eye, look);
      if (t > 0 && t < 3.6f && length(eye + look * t - c) < .8f) {
        atDent = true; prompt = "[E, удерживать] Заварить пробоину (Железо " + std::to_string(sys.inv[R_IRON]) + "/1)";
        if (in.use && sys.inv[R_IRON] >= 1) {
          working = true; hold += dt / 1.5f; if (rng.chance(dt * 9)) audio::play(SFX_DRILL_HIT, .25f, rng.range(1.3f, 1.8f));
          if (hold >= 1) { hold = 0; sys.inv[R_IRON]--; sys.hull = std::min(100.f, sys.hull + 10); if (sys.fault[F_BREACH] && sys.hull > 92) { sys.fault[F_BREACH] = false; say("Обшивка герметична"); } audio::play(SFX_CRAFT); }
        }
      }
    }
  }
  // вода и зелень с базы
  if (who != IN_SHIP && !st && !atDent) {
    int bi, pi; vec3 n;
    if (base.pick(gx, gy, baseWorld(), eyeWorld(), look, 3.5f, baseShift(), bi, pi, &n)) {
      Piece& p = base.bases[(size_t)bi].pieces[(size_t)pi]; const Base& b = base.bases[(size_t)bi];
      if (p.type == MD_WATER || p.type == MD_WELL) {
        prompt = p.stored >= 1 ? "E — набрать во флягу (порций: " + std::to_string((int)p.stored) + ")" : p.type == MD_WELL ? "Колодец наполняется…" : b.powered ? "Водосборник копит воду…" : "Водосборнику нужна энергия";
        if (in.usePressed && p.stored >= 1) { if (sys.canteen >= sys.canteenCap()) say("Фляга полна"); else { int take = std::min((int)p.stored, sys.canteenCap() - sys.canteen); sys.canteen += take; p.stored -= (float)take; audio::play(SFX_SUIT, .7f, .7f); say("Вода из водосборника"); } }
        atDent = true;
      } else if (p.type == MD_GARDEN) {
        prompt = p.stored >= 1 ? "E — сорвать и съесть зелень (+20 к сытости)" : b.powered ? "Зелень растёт…" : "Теплице нужна энергия";
        if (in.usePressed && p.stored >= 1) { if (sys.food > 90) say("Вы сыты"); else { p.stored -= 1; sys.food = std::min(100.f, sys.food + 20); sys.water = std::min(100.f, sys.water + 6); audio::play(SFX_FLESH, .4f, 1.7f); say("Свежая зелень"); } }
        atDent = true;
      } else if (p.type == MD_PLOT) {
        prompt = p.stored >= 1 ? "E — собрать урожай (плодов: " + std::to_string((int)p.stored) + ")" : "Грядка: плоды зреют…";
        if (in.usePressed && p.stored >= 1) { int n_ = (int)p.stored; sys.inv[R_BERRY] += n_; p.stored -= (float)n_; audio::play(SFX_PICK, .7f, 1.2f); say("+" + std::to_string(n_) + " плодов"); }
        atDent = true;
      } else if (p.type == MD_BED) {
        prompt = "E — поспать до утра";
        if (in.usePressed) sleep();
        atDent = true;
      } else if (p.type == MD_CAMPFIRE) {
        if (!base.fire) prompt = "Костёр не горит: в здешнем воздухе нет кислорода";
        else {
          prompt = sys.inv[R_BIOMASS] > 0 ? "E — зажарить и съесть мясо (" + std::to_string(sys.inv[R_BIOMASS]) + ")" : "Костёр: тепло и свет. Мясо жарится тут же";
          if (in.usePressed && sys.inv[R_BIOMASS] > 0) { if (sys.food > 96) say("Вы сыты"); else { sys.eat(true, rng); audio::play(SFX_FLESH, .5f, 1.5f); } }
        }
        atDent = true;
      } else if (p.type == MD_O2GEN) { prompt = b.powered ? "Кислородная станция заправляет скафандр" : "Кислородной станции нужна энергия"; atDent = true; }
      else if (extraOf(p.type)) {
        int arg = 0; float val = 0; int fn = moduleFn(p.type, &arg, &val), n_ = (int)p.stored; const char* name = moduleDef(p.type).name;
        bool on = moduleDef(p.type).power >= 0 || b.powered;
        std::string off = std::string(name) + ": нужна энергия";
        if (fn == FN_MAKE) {
          prompt = n_ >= 1 ? "E — забрать: " + std::string(resName(arg)) + " ×" + std::to_string(n_) : on ? std::string(name) + " работает…" : off;
          if (in.usePressed && n_ >= 1) { sys.inv[arg] += n_; p.stored -= (float)n_; audio::play(SFX_PICK, .7f, 1.1f); say("+" + std::to_string(n_) + " " + resName(arg)); }
          atDent = true;
        } else if (fn == FN_WATER) {
          prompt = n_ >= 1 ? "E — набрать во флягу (порций: " + std::to_string(n_) + ")" : on ? "Вода копится…" : off;
          if (in.usePressed && n_ >= 1) { if (sys.canteen >= sys.canteenCap()) say("Фляга полна"); else { int take = std::min(n_, sys.canteenCap() - sys.canteen); sys.canteen += take; p.stored -= (float)take; audio::play(SFX_SUIT, .7f, .7f); say("Набрана вода"); } }
          atDent = true;
        } else if (fn == FN_AMMO) {
          static const char* what[] = {"гвозди", "картечь", "огни", "аптечки"};
          prompt = n_ >= 1 ? std::string("E — забрать: ") + what[arg] + " ×" + std::to_string(n_) : on ? std::string(name) + " работает…" : off;
          if (in.usePressed && n_ >= 1) { (arg == AM_NAILS ? sys.nails : arg == AM_SHELLS ? sys.shells : arg == AM_FLARES ? sys.flares : sys.medkits) += n_; p.stored -= (float)n_; audio::play(SFX_PICK, .7f, .9f); say(std::string("+") + std::to_string(n_) + " " + what[arg]); }
          atDent = true;
        } else if (fn == FN_HEAL) {
          prompt = !on ? off : p.stored >= 1 ? "E — лечиться" : "Медпункт готовит лекарства…";
          if (in.usePressed && on && p.stored >= 1) { if (sys.health > 99 && sys.bleed <= 0) say("Вы здоровы"); else { sys.health = std::min(100.f, sys.health + val); sys.bleed = 0; p.stored = 0; audio::play(SFX_SUIT, .8f, 1.3f); say("Раны обработаны"); } }
          atDent = true;
        } else if (fn == FN_REST) { prompt = "E — поспать до утра"; if (in.usePressed) sleep(); atDent = true; }
        else if (fn == FN_COOK) {
          prompt = !on ? off : sys.inv[R_BIOMASS] > 0 ? "E — приготовить и съесть мясо (" + std::to_string(sys.inv[R_BIOMASS]) + ")" : "Плита: нужно мясо";
          if (in.usePressed && on && sys.inv[R_BIOMASS] > 0) { if (sys.food > 96) say("Вы сыты"); else { sys.eat(true, rng); audio::play(SFX_FLESH, .5f, 1.5f); } }
          atDent = true;
        } else if (base.doorAt(p)) {
          prompt = p.stored > .5f ? "E — закрыть дверь" : "E — открыть дверь";
          if (in.usePressed) { p.stored = p.stored > .5f ? 0.f : 1.f; audio::play(SFX_DOOR, .5f, moduleDef(p.type).need[0].res == R_WOOD ? 1.5f : 1.1f); }
          atDent = true;
        } else { prompt = on ? std::string(name) + " — " + moduleDef(p.type).info : off; }
      }
    }
  }
  // разделка туши, добыча, оружие
  bool drillBusy = false, drilling = false;
  if (who == ON_FOOT && !st && !atDent) {
    vec3 eye = eyeWorld();
    Ecosystem::Hit h; int carcass = -1;
    if (fauna.raycast(eye, look, 3.2f, h, .2f) && fauna.beasts[h.beast].state == BS_DEAD) carcass = h.beast;
    Deposit* dep = nullptr; float bt = 3.6f;
    for (Deposit& d : planet->deposits) {
      if (d.amount <= 0) continue;
      vec3 c = d.pos + vec3(0, .35f, 0); float t = dot(c - eye, look);
      if (t > 0 && t < bt && length(eye + look * t - c) < .8f) { bt = t; dep = &d; }
    }
    int tame = -1;
    if (carcass < 0 && sys.inv[R_BERRY] > 0 && fauna.raycast(eye, look, 3.0f, h, .25f)) { const Beast& b = fauna.beasts[h.beast]; if (b.alive() && fauna.kinds[b.kind].diet == 0 && b.state != BS_FLEE && b.state != BS_DEFEND && held != H_SCANNER) tame = h.beast; }
    if (tame >= 0) {
      prompt = "E — угостить плодами (" + std::to_string(sys.inv[R_BERRY]) + ")";
      if (in.usePressed && fauna.feed(tame)) { sys.inv[R_BERRY]--; audio::play(SFX_PICK, .5f, 1.4f); say(fauna.kinds[fauna.beasts[(size_t)tame].kind].name + " берёт плод из рук"); }
    } else if (carcass >= 0 && fauna.beasts[carcass].meat >= .5f) {
      const Beast& b = fauna.beasts[carcass];
      prompt = "E — разделать · мясо ×" + std::to_string((int)std::round(b.meat));
      if (in.use || (in.fire && held == H_DRILL)) {
        working = drillBusy = true; harvestT += dt / (sys.has(KT_KNIFE) ? .65f : 1.1f);
        if (rng.chance(dt * 6)) { audio::play(SFX_FLESH, .5f, rng.range(.8f, 1.2f)); fauna.blood.push_back({h.point, vec3(0, 1, 0) - look * .5f, .25f}); }
        if (harvestT >= 1 && fauna.harvest(carcass)) { harvestT = 0; butcher(carcass); }
        hold = harvestT;
      }
    } else if (dep) {
      prompt = std::string("E — добыть: ") + resName(dep->res) + " · " + std::to_string((int)std::ceil(dep->amount));
      if (in.use || (in.fire && held == H_DRILL)) {
        if (held != H_DRILL) select(H_DRILL);
        drilling = drillBusy = true; drill += dt; work = std::max(work, .35f);
        if (rng.chance(dt * 5)) audio::play(SFX_DRILL_HIT, .4f, rng.range(.7f, 1.3f));
        if (drill >= .8f) {
          drill = 0; int got_ = std::min(3, std::max(1, (int)std::ceil(dep->amount))); if (sys.stat(SK_MINE) > 0 && rng.chance(sys.stat(SK_MINE))) got_++;
          sys.inv[dep->res] += got_; dep->amount -= 3; mined[depKey(dep->id)] = dep->amount; audio::play(SFX_PICK, .7f); say("+" + std::to_string(got_) + " " + resName(dep->res));
        }
        hold = drill / 1.1f;
      }
    } else if (Planet::Plant pl; held != H_SCANNER && planet->findPlant(eye, look, 3.2f, pl)) {
      bool tree = pl.kind == Planet::PY_TREE;
      if (held == H_AXE) {
        int left = chopsNeeded(pl) - (chopId == pl.id ? chopHits : 0);
        prompt = std::string(tree ? "ЛКМ — рубить дерево" : "ЛКМ — срубить") + " · ударов: " + std::to_string(left);
      } else if (tree) prompt = "Дерево: рубить топором (клавиша 5)";
      else {
        prompt = pl.kind == Planet::PY_LOG ? "E (держать) — собрать дрова" : pl.kind == Planet::PY_BUSH ? "E (держать) — обобрать куст" : "E (держать) — нарвать травы";
        if (in.use) { working = drillBusy = true; gatherT += dt / (pl.kind == Planet::PY_HERB ? .5f : 1.1f); hold = gatherT; if (gatherT >= 1) { gatherT = 0; gather(pl); } }
      }
    } else {   // набрать воды: смотрим на открытую воду рядом или стоим в ней
      const Planet& P = *planet; vec3 eye2 = eyeWorld(); bool near_ = false;
      if (P.water && !P.lava && liquidWater(P.desc)) for (float t = .8f; t <= 3.4f && !near_; t += .35f) { vec3 q = eye2 + look * t; near_ = q.y < P.waterLevel && P.height(q.x, q.z) < P.waterLevel - .05f; }
      near_ |= swimming;
      if (near_) {
        prompt = sys.canteen >= sys.canteenCap() ? "Фляга полна" : "E — набрать воды во флягу (" + std::to_string(sys.canteen) + "/" + std::to_string(sys.canteenCap()) + ")";
        if (in.usePressed && sys.canteen < sys.canteenCap()) {
          float cost = P.desc.biome == B_TOXIC ? 12.f : P.desc.biome == B_OCEAN ? 7.f : 3.f;   // фильтр чистит, но забивается
          if (sys.filter < cost) { say("Фильтр забит: вычистите его на корабле"); audio::play(SFX_ERROR, .6f); }
          else { sys.filter -= cost; sys.canteen++; audio::play(SFX_SUIT, .7f, .7f); say(P.desc.biome == B_TOXIC ? "Вода набрана. Яд осел на фильтре" : P.desc.biome == B_OCEAN ? "Морская вода опреснена фильтром" : "Фляга пополнена"); }
        }
      }
    }
  }
  if (!drillBusy) harvestT = 0;
  if (!drillBusy || !in.use) gatherT = 0;
  if (!drilling) drill = std::max(0.f, drill - dt);
  if (!working && !drillBusy) hold = 0;
  if (who == ON_FOOT) combat(dt, in, !drillBusy);
  else if (in.scan) { scanText = planetReport(); scanT = 9; audio::play(SFX_PICK, .4f, 1.4f); }
  if (who == ON_FOOT && drillBusy) working = true;
}

Prey Game::prey() const {
  Prey p; p.outside = who == ON_FOOT && screen == SCR_PLAY && shelter < 0;
  p.pos = who == ON_FOOT || !planet ? pos : vec3(shipAt.x, planet->height(shipAt.x, shipAt.z) + 1.6f, shipAt.z);
  p.look = fwdOf(yaw, pitch); p.crouch = crouch; p.noise = noise; p.health = sys.health;
  p.ranged = held == H_NAILER || held == H_SHOTGUN; p.armed = p.ranged || held == H_SPEAR || held == H_AXE;
  p.running = sys.stamina > 0 && std::sqrt(vel.x * vel.x + vel.z * vel.z) > 4.5f;
  p.stealth = (sys.has(KT_CLOAK) ? .62f : 1.f) * (1 - sys.stat(SK_STEALTH)) * (sys.buff[BF_STEALTH] > 0 ? .5f : 1.f); p.repel = sys.buff[BF_REPEL] > 0;
  return p;
}

void Game::select(int item) {
  if (item >= H_SPEAR && item <= H_SHOTGUN && !sys.gear[item - 1]) { say(std::string(gearDef(item - 1).name) + " не собран" + (item == H_SPEAR ? "о" : item == H_SHOTGUN ? "а" : "") + ". Соберите на верстаке."); audio::play(SFX_ERROR, .6f); return; }
  if (item == held) return;
  held = item; if (item != H_SCANNER) weapon = item;
  slotT = 2.2f;
  raise = 0; strikeIn = 0; swing = 0; attackCool = std::max(attackCool, .3f); scan = ScanInfo();
  audio::play(SFX_CLICK, .5f, .7f);
}

Arms::Pose Game::pose() const {
  Arms::Pose p; p.item = buildMode ? (int)H_DRILL : held; p.eye = eyeWorld(); p.dir = fwdOf(yaw, pitch); p.raise = raise; p.swing = swing; p.kick = kick; p.bob = bob; p.time = time; p.flash = flash; p.working = working || drill > 0;
  return p;
}

// отметки живности вокруг, повёрнутые по взгляду: вверх — вперёд
std::vector<Arms::Blip> Game::blips(float range) const {
  std::vector<Arms::Blip> out; if (!planet) return out;
  vec3 f = fwdOf(yaw, 0), r = rightOf(yaw);
  for (const Beast& b : fauna.beasts) {
    if (b.gone) continue;
    vec3 d = b.pos - pos; float x = dot(d, r) / range, y = dot(d, f) / range;
    if (x * x + y * y > 1) continue;
    out.push_back({x, y, b.state == BS_DEAD ? 2 : fauna.kinds[b.kind].diet == 1 || fauna.kinds[b.kind].tactic == TC_SHARK || (b.target == -1 && b.state != BS_IDLE) ? 1 : 0});
  }
  return out;
}

void Game::strike(float range, float damage, float stun, vec3 dir, float fatten) {
  Ecosystem::Hit h; vec3 eye = eyeWorld();
  if (!fauna.raycast(eye, dir, range, h, fatten) || planet->height(h.point.x, h.point.z) > h.point.y + .1f) return;
  bool wasDead = fauna.beasts[h.beast].state == BS_DEAD;
  bool killed = fauna.wound(h, dir, damage, stun, true, prey());
  audio::play(SFX_FLESH, .8f, rng.range(.8f, 1.15f));
  if (!wasDead) { hitT = .25f; hitKill = killed; }
}

void Game::combat(float dt, const Controls& in, bool free) {
  vec3 eye = eyeWorld(), look = fwdOf(yaw, pitch);
  attackCool -= dt; raise = std::min(1.f, raise + dt * 4); swing = std::max(0.f, swing - dt / .34f); kick *= std::exp(-dt * 11); flash = std::max(0.f, flash - dt);
  if (in.slot >= 1 && in.slot <= 4) select(in.slot - 1);
  if (in.slot == 5) select(H_AXE);
  if (in.scan) select(held == H_SCANNER ? weapon : H_SCANNER);
  if (in.flare) {
    if (sys.flares > 0) {
      sys.flares--; fauna.flares.push_back({eye + look * .5f, look * 9.f + vec3(0, 2.5f, 0), 28, false});
      audio::play(SFX_SWISH, .8f, .8f); audio::play(SFX_SUIT, .7f, 1.6f); slotT = 2.2f;
    } else { say("Сигнальные огни кончились. Соберите на верстаке."); audio::play(SFX_ERROR, .6f); }
  }
  if (held == H_SCANNER) {   // сканер: держать прицел на существе
    Ecosystem::Hit h; scan.other.clear();
    if (fauna.raycast(eye, look, 60, h, .35f) && planet->height(h.point.x, h.point.z) < h.point.y + .6f) {
      const Beast& b = fauna.beasts[h.beast]; const BeastKind& k = fauna.kinds[b.kind];
      bool known = sys.bestiary.count(k.uid) > 0;
      if (scan.beast != h.beast || scan.life != b.life) { scan.beast = h.beast; scan.life = b.life; scan.progress = 0; }
      scan.dist = h.dist; scan.linger = 2.5f;
      if (scan.progress < 1) {
        scan.progress = std::min(1.f, scan.progress + dt / (known ? .35f : 1.6f));
        if (!known && rng.chance(dt * 9)) audio::play(SFX_BEEP, .18f, 1.2f + scan.progress);
        if (scan.progress >= 1) { if (!known) { sys.bestiary.insert(k.uid); audio::play(SFX_PICK, .7f, 1.3f); } else audio::play(SFX_BEEP, .25f, 2.f); }
      }
    } else {
      scan.linger -= dt; if (scan.linger <= 0 || scan.progress < 1) scan = ScanInfo();
      for (const Deposit& d : planet->deposits) { vec3 c = d.pos + vec3(0, .35f, 0); float t = dot(c - eye, look); if (d.amount > 0 && t > 0 && t < 90 && length(eye + look * t - c) < 1.2f) { scan.other = std::string("Месторождение: ") + resName(d.res) + " · " + std::to_string((int)t) + " м · запас " + std::to_string((int)std::ceil(d.amount)); break; } }
    }
    if (in.firePressed) { scanText = planetReport(); scanT = 9; audio::play(SFX_PICK, .4f, 1.4f); }
    return;
  }
  scan = ScanInfo();
  if (strikeIn > 0) { strikeIn -= dt; if (strikeIn <= 0) { if (held == H_AXE) chop(); else strike(3.3f, 32 * (sys.has(KT_TIP) ? 1.5f : 1.f) * (1 + sys.stat(SK_MELEE) + (sys.buff[BF_POWER] > 0 ? .35f : 0)), sys.has(KT_VENOM) ? 2.6f : .35f, look, .12f); } }
  if (!free) return;
  if (held == H_DRILL && in.fire) {
    noise = std::max(noise, 25.f); working = true; work = std::max(work, .35f);
    if (lureT <= 0) { lureT = 2; fauna.noise(pos, 30); }
    if (attackCool <= 0) { attackCool = .3f; swing = std::max(swing, .5f); strike(2.4f, 7, 0, look, .1f); if (rng.chance(.5f)) audio::play(SFX_DRILL_HIT, .25f, rng.range(.7f, 1.3f)); }
  } else if (held == H_AXE && in.fire && attackCool <= 0 && sys.stamina > 3) {
    sys.stamina = std::max(0.f, sys.stamina - 4); attackCool = .62f; swing = 1; strikeIn = .22f; noise = std::max(noise, 18.f); work = std::max(work, .35f); audio::play(SFX_SWISH, .6f, rng.range(.7f, .85f));
  } else if (held == H_SPEAR && (in.firePressed || in.fire) && attackCool <= 0 && sys.stamina > 4) {
    sys.stamina = std::max(0.f, sys.stamina - 9); attackCool = .7f; swing = 1; strikeIn = .15f; noise = std::max(noise, 10.f); audio::play(SFX_SWISH, .7f, rng.range(.9f, 1.1f));
  } else if (held == H_NAILER && in.fire && attackCool <= 0) {
    if (sys.nails <= 0) { if (in.firePressed) { say("Нет гвоздей. Соберите на верстаке."); audio::play(SFX_ERROR, .5f); } }
    else {
      attackCool = .24f; sys.nails--; kick = .55f; noise = std::max(noise, 22.f); audio::play(SFX_SHOT, .7f, rng.range(.92f, 1.08f));
      if (lureT <= 0) { lureT = 2; fauna.noise(pos, 45); }
      Ecosystem::Hit h; vec3 at = eye + look * (fauna.raycast(eye, look, 60, h, .02f) ? h.dist : 30.f);
      vec3 m = eye + look * .45f + rightOf(yaw) * .13f + vec3(0, -.11f, 0); float speed = 75, t = length(at - m) / speed;
      vec3 v = normalize(at - m) * speed + vec3(0, planet->desc.gravity * .15f * t * .5f, 0);
      arms.power = (sys.has(KT_HARDDARTS) ? 1.45f : 1.f) * (1 + sys.stat(SK_RANGED) + (sys.buff[BF_POWER] > 0 ? .35f : 0)); arms.shoot(m, v);
    }
  } else if (held == H_SHOTGUN && in.firePressed && attackCool <= 0) {
    if (sys.shells <= 0) { say("Нет картечи. Соберите на верстаке."); audio::play(SFX_ERROR, .5f); }
    else {
      attackCool = 1.05f; sys.shells--; kick = 1; flash = .07f; shake = std::max(shake, .45f); noise = 60; audio::play(SFX_BOOM, 1, rng.range(.92f, 1.05f));
      fauna.noise(pos, 110);
      vec3 side = rightOf(yaw), up = cross(side, look);
      for (int i = 0; i < 10; i++) {
        float a = rng.range(0, TAU), r = std::sqrt(rng.f()) * .065f;
        vec3 dir = normalize(look + side * (std::cos(a) * r) + up * (std::sin(a) * r));
        Ecosystem::Hit h; if (!fauna.raycast(eye, dir, 35, h, .04f)) continue;
        strike(35, 10.f * (1 - sstep(8.f, 35.f, h.dist) * .8f), h.dist < 12 ? .5f : .1f, dir, .04f);
      }
    }
  }
}

// ---------------- разделка ----------------
void Game::butcher(int i) {
  const BeastKind& k = fauna.kinds[fauna.beasts[(size_t)i].kind];
  float more = (sys.has(KT_KNIFE) ? .25f : 0) + sys.stat(SK_BUTCHER);
  float hide = k.diet == 3 ? .15f : k.diet == 2 ? .2f : k.form == FM_CRAWLER ? .2f : .5f;
  float bone = k.form == FM_MAMMOTH || k.form == FM_FRILL || k.form == FM_CROC || k.form == FM_SHELL || k.form == FM_ANTLER || k.form == FM_TUSKER || k.form == FM_SABRE || k.form == FM_SPINY || k.diet == 3 ? .65f : .3f;
  float gland = k.form == FM_CRAWLER || k.form == FM_SPINY ? .5f : k.diet == 1 ? .35f : k.diet == 3 ? .25f : .08f;
  std::string s = "+1 мясо"; sys.inv[R_BIOMASS]++;
  auto take = [&](int res, float chance) { if (rng.chance(chance + more)) { sys.inv[res]++; s += std::string(", +1 ") + resName(res); } };
  take(R_HIDE, hide); take(R_BONE, bone); take(R_GLAND, gland);
  audio::play(SFX_PICK, .7f); say(sys.inv[R_BIOMASS] == 1 ? s + ". R — съесть, I — что из этого сделать" : s);
}

// ---------------- топор и сбор ----------------
int Game::chopsNeeded(const Planet::Plant& p) { return p.kind == Planet::PY_TREE ? clampi(2 + (int)(p.scale * 1.6f), 3, 7) : p.kind == Planet::PY_LOG ? 2 : 1; }

void Game::chop() {
  if (!planet) return;
  vec3 eye = eyeWorld(), look = fwdOf(yaw, pitch);
  Ecosystem::Hit h;
  if (fauna.raycast(eye, look, 2.7f, h, .2f)) { strike(2.7f, 24, .3f, look, .2f); return; }
  Planet::Plant pl; if (!planet->findPlant(eye, look, 3.4f, pl)) return;
  if (chopId != pl.id) { chopId = pl.id; chopHits = 0; }
  chopHits++; shake = std::max(shake, pl.kind == Planet::PY_TREE ? .16f : .06f);
  audio::play(SFX_DRILL_HIT, .8f, pl.kind == Planet::PY_TREE || pl.kind == Planet::PY_LOG ? rng.range(.5f, .65f) : rng.range(1.2f, 1.5f));
  if (lureT <= 0) { lureT = 2; fauna.noise(pos, 35); }
  if (chopHits >= chopsNeeded(pl)) { gather(pl); chopId = 0; chopHits = 0; }
  else hitT = .15f;
}

void Game::gather(const Planet::Plant& pl) {
  if (!planet || !pl.kind) return;
  int got[R_COUNT] = {};
  switch (pl.kind) {
    case Planet::PY_TREE: got[R_WOOD] = 3 + (int)(pl.scale * 1.8f); got[R_FIBER] = 2; if (rng.chance(.45f)) got[R_BERRY] = 2; audio::play(SFX_BOOM, .35f, .55f); break;
    case Planet::PY_BUSH: got[R_FIBER] = 2; got[R_WOOD] = 1; if (rng.chance(.65f)) got[R_BERRY] = 2; break;
    case Planet::PY_HERB: got[R_HERB] = 1; got[R_FIBER] = 1; if (rng.chance(.15f)) got[R_BERRY] = 1; break;
    case Planet::PY_LOG: got[R_WOOD] = 2; break;
    case Planet::PY_ALIEN: got[R_FIBER] = 2; got[R_HERB] = 1; if (rng.chance(.4f)) got[R_BERRY] = 1; break;
    default: break;
  }
  if (sys.has(KT_HATCHET)) got[R_WOOD] += got[R_WOOD] / 2;
  if (sys.has(KT_BASKET)) for (int i = 0; i < R_COUNT; i++) if (got[i]) got[i]++;
  if (sys.stat(SK_HARVEST) > 0) for (int i = 0; i < R_COUNT; i++) if (got[i]) got[i] += (int)(got[i] * sys.stat(SK_HARVEST) + rng.f());
  std::string s;
  for (int i = 0; i < R_COUNT; i++) if (got[i]) { sys.inv[i] += got[i]; if (!s.empty()) s += ", "; s += "+" + std::to_string(got[i]) + " " + resName(i); }
  cut[plantKey(pl.id)] = playTime;
  planet->fell(pl, fwdOf(yaw, 0));
  audio::play(SFX_PICK, .7f, .9f); say(s);
}

void Game::sleep() {
  if (!onPlanet()) return;
  if (hunters) { say("Не уснуть: рядом хищник"); audio::play(SFX_ERROR, .5f); return; }
  if (!here().breathable() && shelter < 0) { say("Без воздуха не уснуть: поставьте лежанку в жилом отсеке"); audio::play(SFX_ERROR, .5f); return; }
  float add = .29f - dayT(); add -= std::floor(add); dayBase += add;   // до раннего утра
  sys.health = std::min(100.f, sys.health + 40); sys.stamina = 100; sys.bleed = 0;
  sys.food = std::max(5.f, sys.food - 9); sys.water = std::max(5.f, sys.water - 11);
  fade = 2.6f; say("Вы проспали до утра"); save();
}

// поломка → диагностика → ресурсы → верстак → установка; дальше топливо
std::string Game::nextStep() const {
  static const int order[] = {F_BREACH, F_PUMP, F_FILTER, F_COOLANT, F_WIRING, F_REGULATOR, F_PANEL, F_NOZZLE, F_LAMP};
  // сначала — остаться в живых
  if (sys.bleed > 0 && sys.medkits > 0) return "перевязать рану: H";
  if (sys.water < 30) return sys.canteen > 0 ? "попить: T" : sys.inv[R_ICE] > 0 ? "растопить лёд в воду (кислородный блок)" : "набрать воды у водоёма или добыть лёд";
  if (sys.food < 30) return sys.inv[R_BERRY] > 0 ? "поесть плодов: R" : sys.inv[R_BIOMASS] > 0 ? "поесть: R (на корабле мясо жарится и сытнее)" : sys.gear[0] ? "добыть мясо: охота" : "добыть мясо: соберите копьё на верстаке";
  if (sys.health < 35 && sys.medkits > 0) return "аптечка: H";
  for (int f : order) {
    if (!sys.fault[f]) continue;
    const FaultDef& d = faultDef(f);
    if (!sys.known[f]) return std::string("найти причину: ") + d.symptom;
    if (sys.parts[f]) return std::string("установить «") + d.part + "»: " + d.where;
    if (sys.canPay(d.need)) return std::string("собрать на верстаке «") + d.part + "»";
    std::string miss; int first = -1;
    for (const Cost& c : d.need) if (c.n > sys.inv[c.res]) { if (first < 0) first = c.res; else miss += ", "; miss += std::string(resName(c.res)) + " ×" + std::to_string(c.n - sys.inv[c.res]); }
    std::string where;
    if (first >= 0 && here().res[first] > 0) where = " (есть на этой планете)";
    else for (const PlanetDesc& q : system.planets) if (first >= 0 && q.res[first] > 0) { where = " (есть на " + q.name + ")"; break; }
    return "добыть " + miss + where;
  }
  if (sys.fuel < 25) return sys.inv[R_BIOMASS] > 0 ? "переработать мясо в топливо у двигателя" : "мало топлива: добыть мясо из туш или лёд";
  return "";
}

std::string Game::planetReport() const {
  const PlanetDesc& p = here(); char b[1400];
  std::string res; for (int i = 0; i < R_COUNT; i++) if (p.res[i] > 0) { if (!res.empty()) res += ", "; res += resName(i); }
  float local = p.soil.moisture, fert = 0, temp = p.tempC;
  if (planet && loc == LOC_SURFACE) temp = planet->tempNow();
  if (loc == LOC_SURFACE && planet && who == ON_FOOT) { local = planet->moisture(pos.x, pos.z); fert = planet->fertility(pos.x, pos.z); temp = planet->temperature(pos.x, pos.z); }
  if (p.biome == B_GAS) snprintf(b, sizeof b, "%s — газовый гигант\nМожно зачерпнуть топливо с орбиты.\nРадиация %.0f%%", p.name.c_str(), p.radiation * 100);
  else snprintf(b, sizeof b,
    "%s — %s\nТяжесть %.2f g · давление %.2f атм · %.0f °C\nВоздух: O2 %.0f%% · CO2 %.1f%% · N2 %.0f%%%s%s\n%s\nВлажность воздуха %.0f%% · вода %.0f%% поверхности\nПочва: %s, pH %.1f, органика %.0f%%\nВлага почвы%s %.0f%%%s\nРадиация %.0f%% · ветер %.0f м/с\nЖизнь: %s\nРесурсы: %s",
    p.name.c_str(), (std::string(biomeName(p.biome)) + (p.relief ? std::string(" · ") + reliefName(p.relief) : std::string()) + (p.theme ? std::string(" · ") + themeName(p.theme) : std::string())).c_str(), p.gravity / 9.81f, p.pressure, temp, p.o2 * 100, p.co2 * 100, p.n2 * 100,
    p.ch4 > .01f ? " · метан" : "", p.toxin > .002f ? " · ЯД" : "", p.breathable() ? "Дышать можно." : "Дышать без скафандра нельзя.",
    p.humidity * 100, p.water * 100, p.soil.name.c_str(), p.soil.ph, p.soil.organic * 100, loc == LOC_SURFACE && who == ON_FOOT ? " здесь" : "", local * 100,
    fert > 0 ? (std::string(" · плодородие ") + std::to_string((int)(fert * 100)) + "%").c_str() : "", p.radiation * 100, p.wind,
    p.life <= .02f ? "не обнаружена" : p.life < .25f ? "скудная" : p.life < .6f ? "умеренная" : "буйная", res.empty() ? "не найдены" : res.c_str());
  std::string out = b;
  if (loc == LOC_SURFACE && planet && planet->swing > 4) out += std::string("\nСейчас ") + planet->seasonName() + " · год " + std::to_string((int)(planet->yearLen / 60)) + " мин · размах ±" + std::to_string((int)planet->swing) + " °C";
  if (loc == LOC_SURFACE && planet && !planet->floraTraits.empty()) out += "\n\nРастения:\n" + planet->floraTraits;
  if (loc == LOC_SURFACE && planet && !fauna.lines.empty()) {
    out += "\n\nОтбор (наземные виды):";
    int born = 0, died[DIE_COUNT] = {}, shown = 0;
    for (size_t i = 0; i < fauna.lines.size(); i++) {
      const Lineage& L = fauna.lines[i]; born += L.born; for (int c = 0; c < DIE_COUNT; c++) died[c] += L.died[c];
      if (fauna.kinds[i].diet == 0 || (fauna.kinds[i].diet == 1 && shown < 3)) {
        int n = 0, ill = 0, mut = 0; for (const Beast& x : fauna.beasts) if (x.alive() && x.kind == (int)i) { n++; ill += x.sick > 0; mut += x.dna.shown() != 0; }
        out += "\n• " + fauna.kinds[i].name + " — " + std::to_string(n) + " ос.";
        if (L.history.size() > 3) { int was = L.history[L.history.size() > 15 ? L.history.size() - 15 : 0]; out += n > was + 1 ? " (растёт)" : n < was - 1 ? " (убывает)" : " (ровно)"; }
        if (ill) out += ", больны " + std::to_string(ill);
        if (mut) out += ", мутантов " + std::to_string(mut);
        out += ", " + std::to_string(L.generation) + "-е пок.: " + evolvedText(L); shown++; }
    }
    out += "\nС посадки родилось " + std::to_string(born) + "; погибли:";
    for (int c = 0; c < DIE_COUNT; c++) if (died[c]) out += std::string(" ") + deathName(c) + " " + std::to_string(died[c]) + ";";
  }
  return out;
}

vec3 Game::eyeWorld() const {
  if (who == ON_FOOT) return pos + vec3(0, 1.66f - .62f * crouchK + (grounded ? std::sin(bob * 2) * .022f : 0), 0);
  if (who == EVA) return pos;
  // в полёте пилот выпрямляется и подаётся к стеклу: панель не заслоняет обзор
  vec3 local = seated ? (loc == LOC_SURFACE ? vec3(0, 1.36f, -3.34f) : vec3(0, 1.66f, -3.72f)) : pos + vec3(0, 1.66f + std::sin(stepAcc / .75f * TAU) * .012f, 0);
  return (shipMatrix() * vec4(local, 1)).xyz();
}

// ---------------- шаг игры ----------------
void Game::update(float dt, const Controls& in) {
  time += dt;
  work = 0;
  noticeT -= dt; scanT -= dt; hurtT -= dt; hitT -= dt; infoT -= dt; slotT -= dt; stepT -= dt; chainT -= dt; lureT -= dt; fade = std::max(0.f, fade - dt);
  shake = std::max(0.f, shake - dt * 1.5f);
  if (screen == SCR_MENU) { audio::State a; a.hum = .5f; a.pump = .3f; audio::set(a); return; }
  if (screen == SCR_DEAD) { audio::State a; a.wind = .15f; audio::set(a); return; }

  if (in.esc) { if (panel == P_NONE) panel = P_PAUSE; else panel = P_NONE; audio::play(SFX_CLICK); }
  if (panel == P_PAUSE || panel == P_HELP) { audio::State a; a.hum = .3f; audio::set(a); return; }
  if (in.craft && (panel == P_NONE || panel == P_CRAFT)) { panel = panel == P_CRAFT ? P_NONE : P_CRAFT; audio::play(SFX_CLICK); }
  if (in.tab) { panel = panel == P_STATUS ? P_NONE : P_STATUS; audio::play(SFX_CLICK); }
  playTime += dt;

  if (in.map && loc != LOC_JUMP) { if (panel == P_MAP) panel = P_NONE; else openMap(0); audio::play(SFX_CLICK); }
  if (in.build && panel == P_NONE) {
    if (who == IN_SHIP) { say("Строить можно только снаружи, в скафандре"); audio::play(SFX_ERROR, .5f); }
    else { buildMode = !buildMode; buildHold = unbuildHold = 0; audio::play(SFX_CLICK, .6f, .7f); }
  }
  bool ui = panel != P_NONE;
  bool flying = loc == LOC_FLIGHT || loc == LOC_SPACE;
  if (!ui) {
    if (seated && who == IN_SHIP && flying && !in.look) {   // в полёте мышь — штурвал, взгляд возвращается вперёд
      aimYaw -= in.mx * .0017f * sens; aimPitch = clampf(aimPitch - in.my * .0017f * sens, -1.4f, 1.4f);
      float back = std::exp(-dt * 6); yaw *= back; pitch = lerpf(-.1f, pitch, back);
    } else {
      yaw -= in.mx * .0022f * sens; pitch = clampf(pitch - in.my * .0022f * sens, -1.5f, 1.5f);
      if (seated && who == IN_SHIP) { yaw = clampf(yaw, -1.9f, 1.9f); pitch = clampf(pitch, -.9f, .8f); }
    }
  }
  Controls c = ui ? Controls() : in;
  // еда, вода, аптечка — где угодно
  if (c.eat) {
    if (sys.eat((who == IN_SHIP && sys.power > 1) || nearFire, rng)) audio::play(SFX_FLESH, .5f, 1.5f);
    else { say(sys.inv[R_BIOMASS] <= 0 && sys.inv[R_BERRY] <= 0 ? "Есть нечего: соберите плоды или добудьте мясо" : "Вы сыты"); audio::play(SFX_ERROR, .5f); }
  }
  if (c.drink) {
    if (sys.drink()) audio::play(SFX_SUIT, .6f, .9f);
    else { say(sys.canteen <= 0 ? "Фляга пуста: наберите воды или растопите лёд" : "Пить пока не хочется"); audio::play(SFX_ERROR, .5f); }
  }
  if (c.heal) {
    if (sys.useMedkit()) audio::play(SFX_CRAFT, .7f, 1.4f);
    else { say(sys.medkits <= 0 ? "Аптечек нет: соберите на верстаке" : "Перевязывать нечего"); audio::play(SFX_ERROR, .5f); }
  }
  if (c.lamp && who != IN_SHIP) { lampOn = !lampOn; audio::play(SFX_CLICK); }
  if (planet && onPlanet()) {   // смеркается — скафандр сам зажигает фонарь, рассветает — гасит; L всегда переключает
    bool dark = std::sin((dayT() - .25f) * TAU) < .14f;
    if (dark != wasDark) { wasDark = dark; lampOn = dark; }
  }
  if (c.view && who == IN_SHIP && seated) { chase = !chase; audio::play(SFX_CLICK, .5f); }

  // полёт, посадка и прыжок
  thrust = std::max(0.f, thrust - dt);
  if (loc == LOC_JUMP) {
    float before = transT; transT += dt * 2.5f; thrust = sstep(0.f, 3.f, transT);
    shake = std::max(shake, sstep(1.f, 3.f, transT) * (1 - sstep(8.f, 11.f, transT)) * .6f);
    if (before < 6 && transT >= 6) {
      gx = destGx; gy = destGy; system = galaxy::system(gx, gy);
      pidx = 0; for (size_t i = 0; i < system.planets.size(); i++) if (system.planets[i].landable()) { pidx = (int)i; break; }
      if (destP >= 0 && destP < (int)system.planets.size()) pidx = destP;
      dropWorld(); parkNear(pidx, 4.5f); audio::play(SFX_IMPACT, .7f, .7f);
    }
    if (transT >= transDur) { arrive(pidx); shipVel = shipForward() * 260; }
  } else if (flying) {
    fly(dt, c);
    if (loc == LOC_FLIGHT || loc == LOC_SPACE) {
      float push = who == IN_SHIP && seated ? std::max(0.f, c.move) * .5f + std::fabs(c.vert) * .3f : 0;
      thrust = std::max(thrust, boost ? 1.f : loc == LOC_FLIGHT ? .3f + push : push);
    }
  }
  boostK += ((boost ? 1.f : 0.f) - boostK) * (1 - std::exp(-dt * 2.5f));

  walk(dt, c);
  shelter = who == ON_FOOT || who == EVA ? base.inside(gx, gy, baseWorld(), eyeWorld(), baseShift()) : -1;
  interact(dt, c);
  // дверь закрывается сама
  if (who == IN_SHIP) door = std::max(0.f, door - dt * .8f); else door = 1;

  // системы
  Systems::World w;
  const PlanetDesc& p = here();
  float flux = clampf(system.lum / (p.orbitAU * p.orbitAU), .08f, 2.5f);
  bool onSurface = onPlanet();
  w.space = !onSurface; w.inside = who == IN_SHIP; w.moving = loc == LOC_JUMP || boost; w.work = work;
  w.sun = std::sqrt(flux) * (onSurface ? (std::sin((dayT() - .25f) * TAU) > 0 ? .9f : 0) : 1);
  w.breathable = onSurface && p.breathable(); w.toxin = onSurface ? p.toxin : 0; w.tempC = onSurface ? (planet ? planet->tempNow() : p.tempC) : -40; w.radiation = onSurface ? p.radiation : p.radiation * .5f;
  if (onSurface && planet) {   // время суток и погода
    w.tempC = planet->airTemp(who == IN_SHIP ? shipAt.x : pos.x, who == IN_SHIP ? shipAt.z : pos.z, dayT());
    const Weather& wx = planet->wx;
    w.sun *= 1 - .75f * wx.overcast();
    if (who != IN_SHIP && shelter < 0 && wx.sand > .5f) sys.suitO2 = std::max(0.f, sys.suitO2 - dt * .12f * wx.sand);   // фильтр забивается пылью
    if (wx.sand > .6f) sys.hull = std::max(0.f, sys.hull - dt * .03f * wx.sand);   // песок точит обшивку
  }
  base.fire = onSurface && p.o2 > .1f;
  base.tick(dt, w.sun, onSurface ? p.humidity : 0, gx, gy, baseWorld(), onSurface ? p.wind : 0);
  nearFire = false;
  if (base.fire) for (const Base& b : base.bases) if (Builder::here(b, gx, gy, pidx)) for (const Piece& q : b.pieces) if (q.type == MD_CAMPFIRE && length(Builder::cellPos(b.anchor, q) - pos) < 6) nearFire = who == ON_FOOT;
  if (nearFire) w.tempC = std::max(w.tempC, 18.f);
  if (shelter >= 0 && base.inHut) { w.tempC = 20; w.radiation *= .4f; w.shelter = p.breathable(); }
  else if (shelter >= 0 && base.bases[(size_t)shelter].powered) { w.shelter = true; w.breathable = true; w.toxin = 0; w.tempC = 20; w.radiation *= .2f; }
  if (who != IN_SHIP) {   // кислородная станция рядом заправляет скафандр и баки
    for (const Base& b : base.bases) if (b.powered && Builder::here(b, gx, gy, baseWorld())) for (const Piece& q : b.pieces) if (q.type == MD_O2GEN || moduleFn(q.type) == FN_O2) {
      vec3 at = Builder::cellPos(base.origin(b, baseShift()), q);
      if (length(at - pos) < 9) sys.suitO2 = std::min(sys.suitCap(), sys.suitO2 + 6 * dt);
      if (length(at - (shipMatrix() * vec4(0, 0, 0, 1)).xyz()) < 40) sys.o2 = std::min(100.f, sys.o2 + .25f * dt);
    }
  }
  if (who != IN_SHIP || loc == LOC_SURFACE) for (const Base& b : base.bases) if (Builder::here(b, gx, gy, baseWorld())) for (const Piece& q : b.pieces) {   // что делают постройки вокруг
    float v = 0; int fn = moduleFn(q.type, nullptr, &v); if (fn == FN_NONE || (moduleDef(q.type).power < 0 && !b.powered)) continue;
    vec3 at = Builder::cellPos(base.origin(b, baseShift()), q);
    float near_ = length(at - pos), toShip = length(at - (shipMatrix() * vec4(0, 0, 0, 1)).xyz());
    if (fn == FN_REPAIR && toShip < 30) sys.hull = std::min(100.f, sys.hull + v * dt);
    if (fn == FN_FUEL && toShip < 30) sys.fuel = std::min(sys.fuelCap(), sys.fuel + v * dt);
    if (who == IN_SHIP) continue;
    if (fn == FN_COMFORT && near_ < 6) { sys.stamina = std::min(100.f, sys.stamina + 8 * dt); if (sys.food > 30 && sys.water > 30 && sys.bleed <= 0) sys.health = std::min(100.f, sys.health + .3f * dt); }
    if (fn == FN_HEAT && near_ < 9) w.tempC = std::max(w.tempC, 18.f);
    if (fn == FN_COOL && near_ < 9) w.tempC = std::min(w.tempC, 24.f);
  }
  float healthBefore = sys.health;
  sys.tick(dt, w, rng);
  sys.outdoors = who == ON_FOOT && planet && onPlanet();
  if (sys.act >= HC_BASE_COUNT) {   // добавленные рецепты, что действуют в мире
    if (sys.outdoors && planet) {
      const ExtraDef& d = extraDef(sys.act - HC_BASE_COUNT);
      vec3 ahead = pos + fwdOf(yaw, 0) * 12.f; ahead.y = planet->height(ahead.x, ahead.z);
      for (const Fx& f : d.fx) {
        if (f.kind == EF_LURE) { fauna.lure(ahead, f.v); fauna.blood.push_back({ahead + vec3(0, .3f, 0), vec3(0, 1, 0), .4f}); say("Приманка брошена"); }
        if (f.kind == EF_SCARE) { int n = 4 + (int)f.v / 2; for (int i = 0; i < n; i++) { float a = i * TAU / n; vec3 at = pos + vec3(std::cos(a) * f.v * .7f, 1, std::sin(a) * f.v * .7f); fauna.flares.push_back({at, vec3(std::cos(a) * 2, 2, std::sin(a) * 2), 22, false}); } audio::play(SFX_SWISH, .8f, .6f); say("Огненное кольцо"); }
        if (f.kind == EF_STUN) { fauna.stunAround(pos, 16, f.v); audio::play(SFX_SWISH, 1.f, 1.6f); say("Звери оглушены"); }
        if (f.kind == EF_BOMB) {
          fauna.blast(ahead + vec3(0, .6f, 0), 7, f.v, prey()); audio::play(SFX_BOOM, 1.f, .8f); shake = std::max(shake, .8f); say("Взрыв!");
          for (int i = 0; i < 3; i++) fauna.flares.push_back({ahead + vec3(0, .4f, 0), vec3(rng.range(-1.f, 1.f), rng.range(1.f, 3.f), rng.range(-1.f, 1.f)), 1.2f, false});
        }
      }
    }
    sys.act = -1;
  }
  if (sys.act >= 0) {
    if (sys.outdoors) {
      vec3 ahead = pos + fwdOf(yaw, 0) * 14.f; ahead.y = planet->height(ahead.x, ahead.z);
      if (sys.act == HC_LURE) { fauna.lure(ahead, 120); fauna.blood.push_back({ahead + vec3(0, .3f, 0), vec3(0, 1, 0), .4f}); say("Приманка брошена: хищники идут на запах"); }
      else { for (int i = 0; i < 6; i++) { float a = i * TAU / 6; vec3 at = pos + vec3(std::cos(a) * 4, 1, std::sin(a) * 4); fauna.flares.push_back({at, vec3(std::cos(a) * 2, 2, std::sin(a) * 2), 22, false}); } say("Дым и огонь: звери разбегаются"); audio::play(SFX_SWISH, .8f, .6f); }
    }
    sys.act = -1;
  }
  float dmg = 0;
  hunters = 0; threatDist = 1e9f;
  if (onSurface && planet) {
    fauna.lamps.clear();
    for (const Base& b : base.bases) if (Builder::here(b, gx, gy, pidx)) for (const Piece& q : b.pieces) if ((q.type == MD_LIGHT && b.powered) || (q.type == MD_CAMPFIRE && base.fire) || (moduleFn(q.type) == FN_LIGHT && b.powered) || moduleFn(q.type) == FN_WARD) fauna.lamps.push_back(Builder::cellPos(b.anchor, q));
    for (const Base& b : base.bases) if (Builder::here(b, gx, gy, pidx)) for (const Piece& q : b.pieces) {
      if (q.type == MD_TOTEM) fauna.lamps.push_back(Builder::cellPos(b.anchor, q));
      if (q.type != MD_SPIKES && !(moduleFn(q.type) == FN_THORN && (moduleDef(q.type).power >= 0 || b.powered))) continue;
      static const int dir[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
      vec3 at = Builder::cellPos(b.anchor, q) + vec3(dir[q.rot][0] * 1.9f, 0, dir[q.rot][1] * 1.9f);
      fauna.prick(at, {std::abs(dir[q.rot][1]) * 2.f, 0, std::abs(dir[q.rot][0]) * 2.f}, dt);
    }
    for (Base& b : base.bases) if (b.powered && Builder::here(b, gx, gy, pidx)) for (Piece& q : b.pieces) {   // турели
      float v = 0; if (moduleFn(q.type, nullptr, &v) != FN_TURRET) continue;
      q.stored -= dt; if (q.stored > 0) continue;
      vec3 at = Builder::cellPos(b.anchor, q) + vec3(0, 1.35f, 0), target;
      if (fauna.turretShot(at, 22, v, prey(), target)) { q.stored = 1.3f; q.aim = std::atan2(target.x - at.x, target.z - at.z); { float far_ = length(at - pos); if (far_ < 70) audio::play(SFX_SHOT, clampf(1 - far_ / 70, .1f, .8f), 1.3f); } }
      else q.stored = .35f;
    }
    // погода: гроза гремит, в непогоду звери хуже видят и слышат, после дождя гуще трава
    planet->tickWeather(playTime, dt, (shipAt * (who == IN_SHIP ? 1.f : 0.f)) + pos * (who == IN_SHIP ? 0.f : 1.f));
    if (planet->wx.struck) { float d = length(planet->wx.bolt - (who == IN_SHIP ? shipAt : pos)); audio::play(SFX_BOOM, clampf(1.2f - d / 500, .25f, .9f) * (who == IN_SHIP ? .5f : 1), rng.range(.35f, .55f)); planet->wx.struck = false; }
    fauna.vision = planet->wx.vision(); fauna.rain = planet->wx.rain;
    Prey me = prey();
    Ecosystem::Events ev = fauna.update(*planet, dt, me, std::sin((dayT() - .25f) * TAU) < 0);
    for (Beast& b : fauna.beasts) {   // постройки — преграда для ходячих
      const BeastKind& k = fauna.kinds[b.kind];
      if (b.gone || !b.alive() || k.diet >= 2 || base.bases.empty()) continue;
      base.collide(gx, gy, pidx, b.pos, k.bodyR * b.scale(), 1.5f, vec3(0));
    }
    bool killed = false; if (arms.update(*planet, fauna, dt, me, &killed)) { hitT = .25f; hitKill = killed; audio::play(SFX_FLESH, .5f, 1.2f); }
    gore.update(*planet, fauna, dt);
    float view = who == IN_SHIP ? yaw + shipYaw : yaw;
    auto soundAt = [&](vec3 at, Sfx s, float near_, float pitch) {
      vec3 d = at - eyeWorld(); float l = length(d); float pan = l > .1f ? dot(d * (1 / l), rightOf(view)) : 0;
      audio::play(s, clampf(near_ / (l + near_ * .5f), 0, 1) * (who == IN_SHIP ? .25f : 1), pitch, pan * .7f);
    };
    for (const Fauna::Call& call : fauna.calls)
      soundAt(call.pos, call.kind == CALL_ROAR ? SFX_ROAR : call.kind == CALL_GROWL ? SFX_GROWL : SFX_CALL, call.kind == CALL_ROAR ? 45.f : call.kind == CALL_GROWL ? 18.f : 9.f, call.kind == CALL_DEATH ? call.pitch * .7f : call.pitch);
    fauna.calls.clear(); fauna.blood.clear();
    if (!fauna.lessons.empty() && who == ON_FOOT && chainT <= 0) { say(fauna.lessons.front()); fauna.lessons.erase(fauna.lessons.begin()); chainT = 7; audio::play(SFX_BEEP, .4f, .8f); }
    if (fauna.thorns > 0) { sys.health -= fauna.thorns * (sys.has(KT_PLATES) ? .5f : 1); fauna.thorns = 0; hurtT = .5f; say("Иглы! Такого лучше бить издали"); audio::play(SFX_HURT, .6f); }
    {   // последствия: шум, кровь и туши тянут за собой следующих
      const Ecosystem::Chain& c = fauna.chain;
      const char* msg = c.bledOut ? "Подранок истёк кровью. Туша там, где кончается след" : c.scented ? "Кровь почуяли: к туше идут хищники" : c.heard ? "Выстрел услышали: кто-то идёт на шум" : c.fled ? "Подранок уходит: идите по кровавому следу" : nullptr;
      if (msg && who == ON_FOOT && chainT <= 0) { say(msg); chainT = 9; }
      fauna.chain = Ecosystem::Chain();
    }
    hunters = ev.hunters; threatDist = ev.nearest; threatPos = ev.nearestPos; threatKind = ev.attacker >= 0 ? ev.attacker : ev.nearestKind;
    if (who == ON_FOOT && ev.damage > 0) {
      if (sys.has(KT_PLATES)) ev.damage *= .65f;
      ev.damage *= (1 - sys.stat(SK_ARMOR)) * (sys.buff[BF_GUARD] > 0 ? .6f : 1.f);
      if (ev.damage >= 6) { if (sys.bleed <= 0) say("Кровотечение! Перевяжитесь: H"); sys.bleed = std::max(sys.bleed, std::min(30.f, ev.damage * 1.6f)); }
      dmg = ev.damage; sys.health -= dmg; hurtT = .9f; shake = std::max(shake, clampf(dmg / 16, .4f, 1.2f));
      audio::play(SFX_HURT); audio::play(SFX_FLESH, .9f, .8f);
    }
    if (who == ON_FOOT && hunters && threatDist < 45) {   // датчик скафандра пищит чаще, чем ближе
      beepT -= dt; if (beepT <= 0) { beepT = clampf(threatDist / 28, .2f, 1.4f); soundAt(threatPos, SFX_BEEP, 200, 1.f); }
    }
  }
  // скафандр понемногу затягивает лёгкие раны, когда никто не охотится
  safeT = hunters || dmg > 0 ? 0 : safeT + dt;
  if (who == ON_FOOT && safeT > 20 && sys.health > 0 && sys.health < 50 && sys.bleed <= 0 && sys.food > 50 && sys.water > 50) sys.health = std::min(50.f, sys.health + .2f * dt);
  if (healthBefore - sys.health > .02f) hurtT = std::max(hurtT, .25f);
  if (sys.eventNo != seenEvent) { seenEvent = sys.eventNo; say(sys.lastEvent); audio::play(sys.lastEvent.find("Удар") != std::string::npos ? SFX_IMPACT : sys.lastEvent.find("сломалось") != std::string::npos ? SFX_ALARM : SFX_CLICK, .7f); if (sys.lastEvent.find("Удар") != std::string::npos) shake = 1; }
  { std::string s = nextStep(); if (s != step) { step = s; stepT = 8; } }
  alarmT -= dt;
  if ((sys.air < 20 || (who != IN_SHIP && sys.suitO2 < 20 && !w.breathable) || sys.heat > 92) && alarmT < 0) { alarmT = 6; audio::play(SFX_ALARM, .5f); }
  if (sys.health <= 0) die(who != IN_SHIP && sys.suitO2 <= 0 ? "Кислород в скафандре закончился." : who == IN_SHIP && sys.air < 12 ? "Воздух в кабине закончился." : dmg > 0 ? (threatKind >= 0 ? "Вас загрызли. Вид: " + fauna.kinds[threatKind].name + ", " + fauna.kinds[threatKind].role + "." : "Хищник оказался быстрее.")
    : sys.water <= 0 ? "Вы умерли от жажды." : sys.food <= 0 ? "Вы умерли от голода." : sys.bleed > 0 ? "Вы истекли кровью." : "Скафандр больше не мог защищать.");

  saveT += dt; if (saveT > 30 && loc != LOC_JUMP && sys.health > 20) { saveT = 0; save(); }

  // звук
  audio::State a;
  bool in_ = who == IN_SHIP, live = sys.power > 1;
  a.hum = in_ ? (live ? .8f : .1f) : who == EVA ? .06f : .15f * saturate(1 - length(pos - shipAt) / 20);
  a.pump = in_ && live && !sys.fault[F_PUMP] ? .6f : 0;
  if (onSurface && planet) { float air = sstep(0.f, 1.f, planet->desc.pressure); a.wind = clampf(planet->desc.wind / 14, .03f, .8f) * air * (in_ ? .22f : 1); a.rain = planet->wx.rain * (in_ ? .35f : 1); a.wind = clampf(a.wind + (planet->wx.storm + planet->wx.sand) * .5f * (in_ ? .3f : 1), 0, 1); }
  a.engine = thrust * .8f; a.warp = loc == LOC_JUMP ? sstep(0.f, 5.f, transT) * (1 - sstep(8.f, 11.f, transT)) : boostK * .45f;
  a.drill = (drill > 0 || (working && held == H_DRILL)) && (c.fire || c.use) ? .7f : 0;
  a.breath = winded ? 1.f : !in_ ? .8f : sys.air < 25 ? .5f : 0; a.heart = sys.health < 45 ? 1 - sys.health / 60 : 0;
  a.muffle = who == EVA ? .9f : who == ON_FOOT && planet && planet->desc.pressure < .08f ? .85f : 0;
  audio::set(a);
}

// ---------------- картинка ----------------
static void interiorExposure(rnd::Env& e) { e.ambEnergy *= .42f; e.reflEnergy *= .4f; }

static void spaceEnv(Frame& f, const SystemDesc& s, vec3 from) {
  rnd::Env& e = f.env; e = rnd::Env(); rnd::Sun& sun = f.sun;
  e.bg = 3; e.stars = 1; e.nebula = s.nebula; e.nebulaColor = s.nebulaColor; e.nebulaSeed = (float)(s.seed % 97); e.galaxyRot = s.galaxyRot; e.skyEnergy = 1;
  float shade = 0; space::sun(sun, s, from, shade);
  float au = std::max(length(from) / space::AU, .15f);
  sun.energy = 2.6f * clampf(std::pow(s.lum / (au * au), .2f), .55f, 1.5f) * (1 - .93f * shade); sun.shadows = true; sun.maxDist = 60;
  if (s.compSize > 0) sun.color = lerp(sun.color, sun.color * s.compColor * 1.25f, .16f);
  e.ambEnergy = 1; e.reflEnergy = 1; e.ambSource = 0;
  e.tonemap = 4; e.exposure = 1.12f; e.white = 6; e.glow = true; e.glowIntensity = .9f; e.ssao = true; e.ssaoRadius = .8f; e.ssaoIntensity = 2.2f;
  e.contactShadows = true; e.vignette = .25f; e.sharpen = .35f; e.chromatic = .12f; e.grain = .012f; e.fog = false; e.clouds = false;
}

void Game::compose(Frame& f, float dt) {
  f.draws.clear(); f.lights.clear(); f.emitters.clear();
  rnd::Camera& cam = f.cam; cam.znear = .06f; cam.zfar = 30000;
  vec3 eye, dir, up{0, 1, 0};
  ShipLook look; look.sys = &sys; look.time = time; look.door = door; look.thrust = thrust;

  if (screen == SCR_MENU) {
    PlanetDesc p = system.planets[std::min<size_t>(1, system.planets.size() - 1)];
    spaceEnv(f, system, space::planetPos(system, (int)std::min<size_t>(1, system.planets.size() - 1)) * 1.02f);
    float a = .7f + time * .025f;
    eye = vec3(std::sin(a) * 17, 4.2f + std::sin(time * .05f), std::cos(a) * 17); vec3 at{0, 1.4f, 0}; dir = normalize(at - eye);
    rnd::Env::Body& b = f.env.bodies[0]; b.dir = normalize(vec3(-.55f, -.42f, -.72f)); b.radius = .5f; b.colA = p.colA; b.colB = p.colB; b.kind = p.biome == B_GAS ? 1 : p.biome == B_FOREST || p.biome == B_OCEAN ? 2 : 0;
    f.env.nBodies = 1; f.sun.dir = normalize(vec3(.7f, .35f, .5f));
    static const Systems calm; look.sys = &calm; look.inside = false; look.ramp = false; look.thrust = .25f;
    ship.draw(f, mat4(), look);
    fov = 50;
  } else {
    float yw = yaw, pt = pitch;
    if (screen == SCR_DEAD) pt = -.3f;
    bool surface = onPlanet();
    mat4 W = shipMatrix();
    eye = eyeWorld();
    dir = fwdOf(yw, pt);
    if (who != ON_FOOT) { mat4 R = shipRot(); dir = (R * vec4(dir, 0)).xyz(); up = (R * vec4(0, 1, 0, 0)).xyz(); }   // в кабине и на тросе кренимся вместе с кораблём
    bool outer = chase && who == IN_SHIP && seated && loc != LOC_JUMP && screen == SCR_PLAY;   // вид на корабль снаружи
    if (outer) {
      eye = (W * vec4(0, 4.6f, 16.5f, 1)).xyz(); dir = (shipRot() * vec4(fwdOf(yaw, pitch - .12f), 0)).xyz();
      if (surface && planet) { float floor_ = planet->height(eye.x, eye.z); if (planet->water) floor_ = std::max(floor_, planet->waterLevel); eye.y = std::max(eye.y, floor_ + 1.2f); }
    }
    look.inside = who == IN_SHIP && !outer; look.ramp = loc == LOC_SURFACE; look.dents = Ship::dentCount(sys.hull);
    if (surface && planet) {
      planet->sky(f, dayT(), time, eye.y - planet->landing.y);
      planet->draw(f, time);
      for (const Base& b : base.bases) if (Builder::here(b, gx, gy, pidx)) base.draw(f, b, b.anchor, time, planetGround, planet.get(), 1 - sstep(-.05f, .2f, std::sin((dayT() - .25f) * TAU)));   // ночью «солнце» в кадре — луна: время берём с часов
      base.effects(f, time, vec3(0));
      if (buildMode && spot.p.type >= 0 && who == ON_FOOT) base.ghost(f, spot, spot.anchor, time);
      fauna.draw(f);
      gore.draw(f, dt, eye);
      arms.drawWorld(f, fauna, dt);
      if (who != IN_SHIP && shelter < 0) planet->weather(f, dt, eye);   // под крышей не каплет
      // под водой: мгла цвета моря, ближнее видно, дальнее тонет
      if (planet->water && !planet->lava && liquidWater(planet->desc) && eye.y < planet->waterLevel && planet->height(eye.x, eye.z) < eye.y) {
        rnd::Env& e = f.env; float day = saturate(f.sun.dir.y * 2.5f + .15f), deep = std::exp(-(planet->waterLevel - eye.y) * .09f);
        vec3 c = planet->desc.biome == B_TOXIC ? vec3(.20f, .30f, .05f) : planet->desc.biome == B_OCEAN ? vec3(.03f, .26f, .42f) : vec3(.05f, .27f, .30f);
        e.fog = true; e.fogColor = c * (.1f + 1.3f * day * deep); e.fogDensity = .075f; e.fogHeightDensity = 0; e.fogSunScatter = 0;
        f.sun.color = f.sun.color * lerp(vec3(1), vec3(.35f, .85f, 1.f), .85f);   // вода съедает красный свет
        e.volumetric = false; e.clouds = false; e.vignette = .4f; f.snow = false;
        f.emitters.clear();
      }
      ship.draw(f, W, look);
      if (look.inside) { interiorExposure(f.env); f.env.volumetric = false; f.env.ssil = true; }
      if (thrust > .1f) {   // пыль из-под двигателей
        float under = planet->height(shipAt.x, shipAt.z); if (planet->water) under = std::max(under, planet->waterLevel);
        float alt = shipAt.y + Ship::GROUND - under;
        if (alt < 40) {
          thrustDust.e.amount = 1500; thrustDust.e.lifetime = 2.2f; thrustDust.e.shape = 3; thrustDust.e.radius = 4; thrustDust.e.dir = {0, 1, 0}; thrustDust.e.spread = 1.5f; thrustDust.e.vmin = 4; thrustDust.e.vmax = 12; thrustDust.e.gravity = {0, -2, 0}; thrustDust.e.damping = 2;
          thrustDust.e.mode = 1; thrustDust.e.scale0 = .4f; thrustDust.e.scale1 = 2.6f; vec3 c = srgbToLin(planet->desc.colA); thrustDust.e.col0 = vec4(c, .35f * thrust * saturate(1 - alt / 40)); thrustDust.e.col1 = vec4(c, 0); thrustDust.e.softness = 1.2f; thrustDust.e.emission = 0;
          thrustDust.tick(f, dt, translate({shipAt.x, under + .3f, shipAt.z}));
        }
      }
      if (who == ON_FOOT && screen == SCR_PLAY) arms.drawHeld(f, pose(), held == H_SCANNER && !buildMode ? blips(60) : std::vector<Arms::Blip>());
      if (lampOn && who == ON_FOOT) {
        rnd::Light l; l.type = 1; l.pos = eye + dir * 1.0f + rightOf(yw) * .12f; l.dir = dir; l.color = {1, .96f, .9f}; l.energy = 15;   // луч начинается перед руками, чтобы не слепить
         l.range = 45; l.angle = 36; l.shadow = true; l.id = 500; f.lights.push_back(l);
        f.light(eye + vec3(dir.x * 3.5f, 1.6f, dir.z * 3.5f), {.8f, .88f, 1.f}, 1.3f, 12, false, 501);   // мягкий свет вокруг: видно, что под боком
      }
    } else {
      spaceEnv(f, system, spacePos);
      space::sky(f.env, system, spacePos);
      // вспышка прыжка и звёздные струи на суперскорости
      float streak = loc == LOC_JUMP ? sstep(1.5f, 4.f, transT) * (1 - sstep(8.f, 10.f, transT)) : boostK;
      if (streak > .02f) {
        streaks.e.amount = 4200; streaks.e.lifetime = 1.3f; streaks.e.shape = 3; streaks.e.radius = 14; streaks.e.dir = {0, 1, 0};   // местная ось Y после поворота смотрит назад (+Z)
         streaks.e.spread = 0; streaks.e.vmin = 50; streaks.e.vmax = 95; streaks.e.gravity = {0, 0, 0};
        streaks.e.mode = 0; streaks.e.scale0 = streaks.e.scale1 = .07f; streaks.e.stretch = .11f; streaks.e.col0 = {.55f, .75f, 1.f, streak}; streaks.e.col1 = {.3f, .45f, 1.f, 0}; streaks.e.emission = 9; streaks.e.softness = 0;
        streaks.tick(f, dt, W * translate({0, 1.5f, -62}) * rotX(PI * .5f));
        f.light((W * vec4(0, 1.8f, -6, 1)).xyz(), {.45f, .6f, 1.f}, 7 * streak * (.8f + .2f * vnoise2(time * 14, 0, 2)), 11, false, 510);
        f.env.exposure *= 1 + .1f * streak; f.env.chromatic += .5f * streak;
      }
      if (loc == LOC_JUMP) { float flash = std::exp(-(transT - 6) * (transT - 6) * 3.f); f.env.exposure += flash * 2.5f; f.env.glowIntensity += flash * 2; }
      look.ramp = false;
      ship.draw(f, W, look);
      for (const Base& b : base.bases) if (Builder::here(b, gx, gy, -1) && length(b.anchor - spacePos) < 4000) base.draw(f, b, b.anchor - spacePos, time, nullptr, nullptr, 1);
      base.effects(f, time, spacePos);
      if (buildMode && who == EVA) base.ghost(f, spot, spot.anchor - spacePos, time);
      if (look.inside) { f.env.ambEnergy = .6f; f.env.reflEnergy = .5f; f.env.ssil = true; }
      if (who == EVA) {
        if (screen == SCR_PLAY) { Arms::Pose a = pose(); a.item = H_DRILL; a.eye = eye; a.dir = dir; a.up = up; a.bob = 0; arms.drawHeld(f, a, {}); }
        f.light(eye + (W * vec4(rightOf(yw) * .2f, 0)).xyz(), {1, .97f, .92f}, lampOn ? 6.f : 0.f, 14, false, 500);
      }
    }
    fov = 72 + (loc == LOC_JUMP ? sstep(2.f, 5.f, transT) * (1 - sstep(8.f, 11.f, transT)) * 18 : boostK * 9);
  }
  if (shake > 0) { float s = shake * .012f; eye += vec3(vnoise2(time * 37, 1, 1) - .5f, vnoise2(time * 41, 2, 2) - .5f, vnoise2(time * 29, 3, 3) - .5f) * s * 3; }
  camF = dir; camR = normalize(cross(dir, up)); camU = cross(camR, dir);
  cam.fov = fov; cam.pos = eye; cam.view = lookAt(eye, eye + dir, up);
}

// ---------------- сохранение ----------------
std::string Game::savePath() {   // пути — в UTF-8: имя пользователя Windows может быть кириллицей
#ifdef _WIN32
  const wchar_t* app = _wgetenv(L"APPDATA"); std::string dir = ".";
  if (app) { auto u = std::filesystem::path(app).u8string(); dir.assign(u.begin(), u.end()); }
  dir += "/Drift";
#else
  const char* h = getenv("HOME"); std::string dir = std::string(h ? h : ".") + "/.drift";
#endif
  return dir + "/drift.sav";
}
bool Game::save() const {
  if (screen != SCR_PLAY || quickstart) return false;
  std::ostringstream o;
  Loc l = loc == LOC_JUMP ? LOC_SPACE : loc;
  o << "drift 1\nworld " << galaxy::seed << ' ' << gx << ' ' << gy << ' ' << pidx << ' ' << (int)l << ' ' << playTime << ' ' << dayBase << '\n';
  vec3 at = l == LOC_SPACE ? spacePos : shipAt;
  o << "ship " << at.x << ' ' << at.y << ' ' << at.z << ' ' << shipYaw << ' ' << (l == LOC_SURFACE ? 0.f : shipPitch) << '\n';
  o << sys.save();
  for (auto& m : mined) o << "mined " << m.first << ' ' << m.second << '\n';
  for (uint64_t v : visited) o << "seen " << v << '\n';
  for (auto& k : cut) if (playTime - k.second < 900) o << "cut " << k.first << ' ' << k.second << '\n';
  o << base.save();
  for (auto& it : fauna.memory) { const Memory& m = it.second; o << "mind " << it.first << ' ' << m.fear << ' ' << m.anger << ' ' << m.trust << ' ' << m.guns << ' ' << m.fire << ' ' << m.chase << ' ' << m.told << '\n'; }
  return fs::writeText(savePath(), o.str());
}
bool Game::load() {
  std::string text, line; if (!fs::readText(savePath(), text)) return false;
  std::istringstream lines(text);
  Systems s; if (!s.load(text)) return false;
  uint32_t seed = 0; int x = 0, y = 0, p = 0, l = 0; float t = 0, day = .34f; cut.clear(); mined.clear(); visited.clear(); fauna.memory.clear(); foundX = 1 << 30; bool got = false;
  vec3 at{0}; float sy = 0, sp = 0; bool placed = false;
  base.bases.clear(); undo.clear(); buildMode = false; shelter = -1;
  while (std::getline(lines, line)) {
    std::istringstream r(line); std::string k; r >> k;
    if (k == "world") { r >> seed >> x >> y >> p >> l >> t >> day; got = (bool)r; }
    else if (k == "ship") { r >> at.x >> at.y >> at.z >> sy >> sp; placed = (bool)r; }
    else if (k == "mined") { uint64_t id; float v; if (r >> id >> v) mined[id] = v; }
    else if (k == "cut") { uint64_t id; float v; if (r >> id >> v) cut[id] = v; }
    else if (k == "seen") { uint64_t id; if (r >> id) visited.insert(id); }
    else if (k == "mind") { uint32_t uid; Memory m; if (r >> uid >> m.fear >> m.anger >> m.trust >> m.guns >> m.fire >> m.chase >> m.told) fauna.memory[uid] = m; }
    else base.loadLine(k, r);
  }
  if (!got) return false;
  dropWorld(); held = weapon = H_DRILL;
  galaxy::seed = seed; gx = x; gy = y; system = galaxy::system(gx, gy);
  pidx = clampi(p, 0, (int)system.planets.size() - 1); sys = s; seenEvent = sys.eventNo; playTime = t; dayBase = day;
  screen = SCR_PLAY; panel = P_NONE; who = IN_SHIP; pos = {0, 0, 1.2f}; yaw = pitch = 0; seated = false; fade = 2; winded = false;
  loc = LOC_SPACE; boost = overheated = false; pendingLand = false; courseSet = false; navTarget = -1; shipVel = vec3(0);
  if ((l == LOC_SURFACE || l == LOC_FLIGHT) && here().landable()) {
    buildSurface(); loc = (Loc)l;
    if (placed) { shipAt = at; heading(sy, sp); }
    if (loc == LOC_SURFACE) planet->park(shipAt); else seated = true;
  } else if (placed && text.find("\nneeds ") != std::string::npos) { spacePos = at; heading(sy, sp); }
  else parkNear(pidx, 2.4f);   // старое сохранение: тогда расстояния были другими — ставим у планеты
  say("Системы перезапущены.");
  return true;
}
