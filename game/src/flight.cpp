// Ручное управление кораблём: над поверхностью, в открытом космосе, посадка, взлёт и прыжок. Никаких заданных путей.
#include <algorithm>
#include <cstdio>
#include "game.h"
#include "space.h"

static constexpr float CEILING = 600;   // выше этого над местом первой посадки — открытый космос
static vec3 fwdOf(float yaw, float pitch) { return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)}; }
static vec3 turned(const mat4& m, vec3 v) { return (m * vec4(v, 0)).xyz(); }

mat4 Game::shipRot() const { return rotY(shipYaw) * rotX(shipPitch) * rotZ(shipRoll); }
mat4 Game::shipMatrix() const { return onPlanet() && planet ? translate(shipAt) * shipRot() : shipRot(); }
vec3 Game::shipForward() const { return turned(shipRot(), {0, 0, -1}); }

void Game::heading(float y, float p) { shipYaw = aimYaw = y; shipPitch = aimPitch = p; shipRoll = 0; }
void Game::faceTo(vec3 dir, float lift) {
  dir = normalize(dir);
  heading(std::atan2(-dir.x, -dir.z), clampf(std::asin(clampf(dir.y, -1.f, 1.f)) + lift, -1.4f, 1.4f));
}

// корабль в пустоте рядом с планетой, носом чуть выше неё — планета видна внизу за стеклом
void Game::parkNear(int i, float radii) {
  vec3 P = space::planetPos(system, i); float R = space::planetRadius(system.planets[(size_t)i]);
  vec3 toStar = normalize(-P);
  vec3 n = normalize(toStar + vec3(-toStar.z, .55f, toStar.x) * .8f);   // со стороны солнца и сбоку: шар освещён
  spacePos = P + n * (R * radii);
  faceTo(P - spacePos, .2f);
  shipVel = vec3(0);
}

// высота опоры под точкой: земля, лёд или гладь воды
static float floorAt(const Planet& P, float x, float z) { float h = P.height(x, z); return P.water ? std::max(h, P.waterLevel) : h; }

float Game::groundUnderShip() const {
  // на сколько высоко должен быть центр корабля, чтобы ни одна точка днища не ушла в землю
  static const vec3 pts[] = {{-2.3f, Ship::GROUND, -2.8f}, {2.3f, Ship::GROUND, -2.8f}, {-2.3f, Ship::GROUND, 2.8f}, {2.3f, Ship::GROUND, 2.8f}, {0, -1.f, 0}, {0, -.4f, -5.3f}, {0, -.2f, 5.4f}};
  mat4 R = shipRot(); float need = -1e9f;
  for (const vec3& l : pts) { vec3 o = turned(R, l); need = std::max(need, floorAt(*planet, shipAt.x + o.x, shipAt.z + o.z) - o.y); }
  return need;
}

// можно ли поставить корабль здесь: под всеми опорами суша и не слишком криво
bool Game::padHeight(float& y, const char** why) const {
  mat4 R = rotY(shipYaw); float hi = -1e9f, lo = 1e9f, sum = 0; bool wet = false;
  for (float lx : {-2.3f, 0.f, 2.3f}) for (float lz : {-2.8f, 0.f, 2.8f}) {
    vec3 o = turned(R, {lx, 0, lz}); float x = shipAt.x + o.x, z = shipAt.z + o.z, h = planet->height(x, z);
    wet |= planet->water && h < planet->waterLevel - .2f;
    h = floorAt(*planet, x, z); hi = std::max(hi, h); lo = std::min(lo, h); sum += h / 9;
  }
  if (wet && planet->lava) { if (why) *why = "Под нами лава: садиться нельзя"; return false; }
  if (wet && liquidWater(planet->desc)) { if (why) *why = "Под нами вода: ищите берег"; return false; }
  if (planet->nearLandmark(shipAt, 6.5f)) { if (why) *why = "Здесь скалы: отойдите в сторону"; return false; }
  if (hi - lo > 2.2f) { if (why) *why = "Слишком неровно для посадки: ищите площадку поровнее"; return false; }
  y = lerpf(sum, hi, .6f) - Ship::GROUND - .08f;
  return true;
}

void Game::takeoff() {
  if (loc != LOC_SURFACE || who != IN_SHIP) return;
  float need = sys.takeoffFuel(planet->desc.gravity);
  if (sys.fuel < need) { say("Не хватает топлива на взлёт. Переработайте лёд, дейтерий или углерод у двигателя."); audio::play(SFX_ERROR); return; }
  sys.fuel -= need; sys.heat = std::min(100.f, sys.heat + 4);
  loc = LOC_FLIGHT; seated = true; panel = P_NONE; door = 0; heading(shipYaw, 0); shipVel = {0, 9, 0}; yaw = 0; pitch = -.12f; shake = .5f;
  say("Корабль ваш. Мышь — штурвал, W/S — тяга, Пробел/Ctrl — вверх и вниз");
  audio::play(SFX_IMPACT, .4f, .7f);
}

void Game::touchdown(float y) {
  float fall = std::max(0.f, -shipVel.y);
  loc = LOC_SURFACE; shipAt.y = y; heading(shipYaw, 0); shipVel = vec3(0); boost = false;
  planet->park(shipAt);
  sys.onLanding(planet->desc.gravity, planet->desc.wind, rng);
  if (fall > 6) { sys.hull = std::max(0.f, sys.hull - (fall - 6) * 2.5f); }
  audio::play(SFX_IMPACT, .7f); shake = clampf(.35f + fall * .08f, .35f, 1.f);
  say("Посадка: " + here().name + (here().breathable() ? ". Воздух пригоден для дыхания." : ". Воздух непригоден — только в скафандре."));
  save();
}

// из пустоты — в небо планеты: корабль высоко над местом, где ровно
void Game::enterAtmosphere() {
  if (loc != LOC_SPACE || !here().landable()) return;
  buildSurface();
  loc = LOC_FLIGHT; boost = false; fade = 1.4f; shake = .8f;
  vec3 f = fwdOf(bestYaw, 0);
  shipAt = planet->landing - f * 220 + vec3(0, 210, 0);
  for (int i = 0; i <= 8; i++) { vec3 q = lerp(shipAt, planet->landing, i / 8.f); shipAt.y = std::max(shipAt.y, planet->height(q.x, q.z) + 70); }   // не в склон горы
  heading(bestYaw, -.38f);
  shipVel = f * 55 - vec3(0, 18, 0);
  dayBase = .33f - playTime / std::max(planet->desc.dayHours * 30, 200.f);
  say("Атмосфера: " + here().name + ". Садитесь где хотите — снижайтесь на Ctrl");
  audio::play(SFX_IMPACT, .5f, .5f);
}

// поднялись выше неба — снова открытый космос
void Game::leaveAtmosphere() {
  loc = LOC_SPACE; fade = 1.4f; boost = false;
  vec3 P = space::planetPos(system, pidx); float R = space::planetRadius(here());
  vec3 toStar = normalize(-P), n = normalize(vec3(toStar.x * .55f, .83f, toStar.z * .55f));
  spacePos = P + n * (R * 1.75f);
  heading(std::atan2(n.x, n.z), -.3f);   // планета внизу-впереди, но курс проходит над ней: с зажатым W не нырнуть обратно
  shipVel = shipForward() * 110;
  say("Орбита: " + here().name + ". Открытый космос — летите куда угодно");
  save();
}

void Game::plotCourse(int x, int y, int planetIdx) {
  if (x == gx && y == gy) return;
  course = {x, y, planetIdx, {}, galaxy::system(x, y).name, galaxy::distance(gx, gy, x, y)};
  courseSet = true; navTarget = -1;
  say("Курс проложен: " + course.star + ". Наведите нос на метку и нажмите J");
}

vec3 Game::courseDir() const {
  vec2 a = galaxy::starPos(gx, gy), b = galaxy::starPos(course.x, course.y);
  Rng r(galaxy::system(course.x, course.y).seed ^ 0x71u);
  vec2 d = b - a; float l = std::max(std::sqrt(d.x * d.x + d.y * d.y), 1e-3f);
  return normalize(vec3(d.x / l, r.range(-.3f, .3f), d.y / l));
}

void Game::fly(float dt, const Controls& in) {
  bool pilot = who == IN_SHIP && seated && panel == P_NONE;
  // штурвал: корабль плавно доворачивает за мышью и кренится в повороте
  if (!pilot) { aimYaw = shipYaw; aimPitch = loc == LOC_FLIGHT ? 0 : shipPitch; }
  float k = 1 - std::exp(-dt * 3.2f), before = shipYaw;
  float turn = clampf(wrapAngle(aimYaw - shipYaw), -1.3f, 1.3f);
  aimYaw = shipYaw + turn;
  shipYaw += turn * k; shipPitch += (aimPitch - shipPitch) * k;
  float rate = dt > 0 ? wrapAngle(shipYaw - before) / dt : 0;
  shipRoll += (clampf(rate * .42f, -.5f, .5f) - shipRoll) * (1 - std::exp(-dt * 4));

  float move = pilot ? in.move : 0, strafe = pilot ? in.strafe : 0, vert = pilot ? in.vert : 0;
  bool dry = sys.fuel <= 0;
  if (sys.heat > 90) overheated = true; else if (sys.heat < 60) overheated = false;
  bool want_ = pilot && in.run && move > 0;
  if (want_ && !boost && (dry || overheated || sys.power < 5)) {
    if (noticeT <= 0) say(dry ? "Топлива нет: только маневровые" : overheated ? "Двигатель перегрет: дайте ему остыть" : "Нет электричества для суперскорости");
  }
  boost = want_ && !dry && !overheated && sys.power >= 5;
  if (boost) { sys.onBoost(dt, system.danger, rng); shake = std::max(shake, .08f); }
  mat4 R = shipRot(); vec3 fwd = turned(R, {0, 0, -1}), right = turned(R, {1, 0, 0});
  float power = sys.engineSpeed();

  if (loc == LOC_FLIGHT) {
    const Planet& P = *planet;
    float rest = 0; const char* why = nullptr; bool flat = padHeight(rest, &why);
    float alt = shipAt.y + Ship::GROUND - floorAt(P, shipAt.x, shipAt.z);
    float top = (boost ? 260.f : 100.f) * power;
    vec3 want = fwd * (move > 0 ? move * top : move * 25) + right * (strafe * 28) + vec3(0, vert * 55, 0);
    if (vert < 0) {   // у земли снижение само становится мягким, а нос выравнивается
      want.y = std::min(want.y, -clampf(alt * .6f, 2.5f, 55.f));
      if (alt < 18) { aimPitch *= std::exp(-dt * 4); want.y = std::max(want.y, -std::max(2.5f, alt * .7f)); }
    }
    if (dry) { want = vec3(fwd.x, 0, fwd.z) * (std::max(move, 0.f) * 16) + vec3(0, -7, 0); if (noticeT <= 0) say("Топливо кончилось: садитесь на остатках тяги"); }
    shipVel += (want - shipVel) * (1 - std::exp(-dt * (boost ? .8f : 1.7f)));
    shipAt += shipVel * dt;
    float speed = length(shipVel);
    if (!dry) sys.fuel = std::max(0.f, sys.fuel - dt * (.03f + speed * .0004f * (boost ? 1.6f : 1.f)) * sys.mass() * (sys.fault[F_NOZZLE] ? 1.4f : 1));
    // деревья и валуны у самой земли
    if (alt < 5) { vec3 p = shipAt; P.collide(p, 2.6f); if (length(p - shipAt) > .01f) { shipAt = p; shipVel = shipVel * .6f; } }
    float need = groundUnderShip();
    hitCool -= dt;
    if (shipAt.y < need) {
      float fall = std::max(0.f, -shipVel.y), deep = need - shipAt.y;
      float hurt = std::max(0.f, fall - 10) * 2.2f + (deep > 1.2f ? std::max(0.f, speed - 40) * .18f : 0);
      if (hurt > .5f && hitCool <= 0) { sys.hull = std::max(0.f, sys.hull - hurt * (sys.up[U_ARMOR] ? .5f : 1)); hitCool = .7f; shake = 1; audio::play(SFX_IMPACT); say("Удар о землю! Корпус повреждён"); shipVel = shipVel * .4f; }
      shipAt.y = need; shipVel.y = std::max(shipVel.y, 0.f);
    }
    if (P.lava && P.height(shipAt.x, shipAt.z) < P.waterLevel && alt < 6) { sys.hull = std::max(0.f, sys.hull - 4 * dt); sys.heat = std::min(100.f, sys.heat + 9 * dt); if (noticeT <= 0) say("Жар от лавы: уходите выше"); }
    // посадка: снижаемся на Ctrl (или без топлива) и почти стоим
    if ((vert < 0 || dry) && length(shipVel) < 16) {
      float legs = shipAt.y - rest;
      if (flat && legs < .45f) touchdown(rest);
      else if (!flat && shipAt.y - need < .35f && noticeT <= 0 && why) say(why);
    }
    if (loc == LOC_FLIGHT && shipAt.y - planet->landing.y > CEILING) leaveAtmosphere();
  } else {   // открытый космос
    float h; int n = space::nearest(system, spacePos, h);
    float starH = length(spacePos) - space::starRadius(system), near_ = std::min(h, starH);
    float sp = length(shipVel);
    float top = (boost ? 3200.f : 800.f) * power; if (dry) top = 420;
    top = std::min(top, std::max(110.f, near_ * 1.2f));   // у тел корабль сам сбавляет ход
    if (pilot) {
      if (move > 0) shipVel += fwd * ((boost ? 1800.f : 420.f) * move * dt);
      shipVel += right * (strafe * 220 * dt) + turned(R, {0, 1, 0}) * (vert * 220 * dt);
      if (move < 0) shipVel *= std::exp(-dt * 2.2f);
      // ассистент курса: скорость подтягивается к носу, чтобы не лететь боком
      sp = length(shipVel);
      if (sp > 1 && dot(shipVel, fwd) > 0 && std::fabs(strafe) + std::fabs(vert) < .1f) shipVel = normalize(lerp(shipVel * (1 / sp), fwd, 1 - std::exp(-dt * 1.6f))) * sp;
    } else shipVel *= std::exp(-dt * 1.4f);
    sp = length(shipVel); if (sp > top) shipVel *= std::max(top / sp, std::exp(-dt * 2.5f));
    spacePos += shipVel * dt;
    sp = length(shipVel);
    if (!dry && pilot && move > 0) sys.fuel = std::max(0.f, sys.fuel - sys.flightFuel(sp * dt / space::AU, boost));
    // звезда жжёт
    float sr = space::starRadius(system);
    if (starH < sr * 1.6f) { sys.heat = std::min(100.f, sys.heat + 11 * dt); if (noticeT <= 0) say("Слишком близко к звезде!"); }
    if (starH < sr * .5f) { spacePos = normalize(spacePos) * (sr * 1.5f); shipVel = vec3(0); }
    if (n < 0) return;
    const PlanetDesc& q = system.planets[(size_t)n]; float Rq = space::planetRadius(q);
    h = length(spacePos - space::planetPos(system, n)) - Rq;
    if (h < Rq * 2.2f && n != pidx) { pidx = n; markVisited(); say("Рядом " + q.name + " — " + biomeName(q.biome)); save(); }
    if (h < Rq * .22f) {
      if (q.landable()) { if (!pendingLand && pilot) { pidx = n; pendingLand = true; shipVel = vec3(0); } }
      else if (noticeT <= 0) say("Газовый гигант: садиться некуда. Топливо можно зачерпнуть из навигации");
      // глубже не пускаем
      if (h < Rq * .2f) { vec3 out = normalize(spacePos - space::planetPos(system, n)); spacePos = space::planetPos(system, n) + out * (Rq * 1.2f); shipVel -= out * std::min(0.f, dot(shipVel, out)); }
    }
    // прыжок: курс проложен, нос на метке
    if (courseSet && pilot && in.jumpDrive) {
      if (dot(fwd, courseDir()) < std::cos(.24f)) { say("Наведите нос на метку прыжка"); audio::play(SFX_ERROR, .6f); }
      else jump(course.x, course.y, course.planet);
    }
  }
}
