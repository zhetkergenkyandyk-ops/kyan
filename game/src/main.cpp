// «Дрейф» — точка входа: окно, цикл кадра, ввод и режимы проверки (снимки экрана и тест логики).
#include "core/util.h"
#include "editor/ui.h"
#include "game.h"
#include "build_extra.h"
#include "space.h"
#include "gfx/res.h"
#include "gfx/vk.h"
#include "platform/app.h"
#include "stb_image_write.h"
#include <cstdio>
#include <cstring>
#include <ctime>
#ifdef _WIN32
#include <windows.h>
extern "C" { __declspec(dllexport) DWORD NvOptimusEnablement = 1; __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1; }
#else
#include <unistd.h>
#endif

int simTest();

static std::string exeDirectory(const char* argv0) {
  char buf[4096] = {};
#ifdef _WIN32
  wchar_t w[2048]; DWORD n = GetModuleFileNameW(nullptr, w, 2048); WideCharToMultiByte(CP_UTF8, 0, w, (int)n, buf, sizeof buf - 1, nullptr, nullptr);
#else
  ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1); if (n <= 0) snprintf(buf, sizeof buf, "%s", argv0);
#endif
  std::string s = buf; size_t k = s.find_last_of("/\\"); return k == std::string::npos ? "." : s.substr(0, k);
}

static vec3 aheadOf(float yaw) { return {-std::sin(yaw), 0, -std::cos(yaw)}; }
static void aimAt(Game& g, vec3 to) { vec3 d = to - g.eyeWorld(); g.yaw = std::atan2(-d.x, -d.z); g.pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)); }
static vec3 centreOf(const Game& g, const Beast& b) {
  const BeastKind& k = g.fauna.kinds[b.kind]; mat4 M = g.fauna.drawMatrix(b); if (b.bones.size() > 1) M = M * b.bones[1];
  return (M * vec4((k.bones[1].a + k.bones[1].b) * .5f, 1)).xyz();
}
// ставит человека на сухое ровное место поодаль от корабля, лицом от него
static void openSpot(Game& g, float r) {
  const Planet& P = *g.planet;
  for (int k = 0; k < 144; k++) {   // сперва ищем место без деревьев, перебирая и расстояния
    float a = g.shipYaw + k * TAU / 24; if (k % 24 == 0 && k) r += k < 96 ? 9.f : -12.f; vec3 d = aheadOf(a), p = P.landing + d * r, q = p + d * 8.f;
    float h = P.height(p.x, p.z), h2 = P.height(q.x, q.z);
    if ((P.water && std::min(h, h2) < P.waterLevel + .3f) || P.normal(p.x, p.z).y < .93f || std::fabs(h2 - h) > 1.5f) continue;
    vec3 side{d.z, 0, -d.x}; bool wood = false;
    for (float u = -3; u <= 15 && !wood; u += 3) for (float v = -9; v <= 9 && !wood; v += 4.5f) { vec3 c = p + d * u + side * v; c.y = P.height(c.x, c.z); vec3 was = c; P.collide(c, 3.5f); wood = length(c - was) > .01f; }
    if (wood && k < 120) continue;
    g.pos = {p.x, h, p.z}; g.yaw = a; g.pitch = -.08f; g.vel = vec3(0); return;
  }
}
// ставит зверя в dist метрах перед человеком; turn — разворот от «лицом к человеку»
static void putAhead(Game& g, Beast& b, float dist, float turn, float side = 0) {
  vec3 f = aheadOf(g.yaw), r{std::cos(g.yaw), 0, -std::sin(g.yaw)}, p = g.pos + f * dist + r * side;
  p.y = g.planet->height(p.x, p.z);
  b.pos = b.home = b.goal = p; b.yaw = std::atan2(-f.x, -f.z) + turn; b.fresh = b.snap = true; b.state = BS_IDLE; b.timer = 1e6f; b.think = 1e9f; b.target = -2; b.lie = b.crouch = b.head = 0;
}
static Beast* pickBeast(Game& g, int tactic, const Beast* skip = nullptr) {
  for (Beast& b : g.fauna.beasts) if (&b != skip && b.alive() && g.fauna.kinds[b.kind].tactic == tactic) return &b;
  for (Beast& b : g.fauna.beasts) if (&b != skip && b.alive() && g.fauna.kinds[b.kind].diet != 2) return &b;
  return nullptr;
}

// пилот сквозного прогона: долететь до точки над поверхностью и сесть — только штурвалом, тягой и Ctrl
static Controls pilotTo(Game& g, vec3 target) {
  Controls c; vec3 d = target - g.shipAt; d.y = 0; float l = length(d);
  float alt = g.shipAt.y - target.y;
  if (l > 6) { g.aimYaw = std::atan2(-d.x, -d.z); if (std::fabs(std::remainder(g.aimYaw - g.shipYaw, TAU)) < .5f) c.move = clampf(l / 160, .06f, 1.f); }
  g.aimPitch = 0;
  c.vert = l < 14 ? -1.f : alt > 90 ? -1.f : alt < 60 ? 1.f : 0.f;
  return c;
}
// в пустоте: нос на цель и тяга
static Controls steerTo(Game& g, vec3 to, bool boost) {
  vec3 d = normalize(to); g.aimYaw = std::atan2(-d.x, -d.z); g.aimPitch = std::asin(clampf(d.y, -1.f, 1.f));
  Controls c; if (dot(g.shipForward(), d) > .97f) { c.move = 1; c.run = boost; }
  return c;
}

// повернуться к точке (в скафандре в пустоте взгляд отсчитывается от осей корабля)
static void faceTo(Game& g, vec3 to) {
  vec3 d = to - g.eyeWorld(); if (g.who == EVA) d = (inverse(g.shipRot()) * vec4(d, 0)).xyz();
  g.yaw = std::atan2(-d.x, -d.z); g.pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
}
static size_t pieceCount(const Game& g) { size_t n = 0; for (const Base& b : g.base.bases) n += b.pieces.size(); return n; }

// --scene flow: сквозной прогон без игрока — перелёт, посадка, выход, добыча, взлёт, прыжок, сохранение
struct Flow {
  float legStart = -1;
  int step = 0, frames = 0; float wait = 0; int errors = 0, iron = 0, other = -1; bool done = false; uint32_t wantSeed = 0; size_t built = 0;
  void check(bool ok, const char* what) { printf("  %s: %s\n", ok ? "да " : "НЕТ", what); if (!ok) errors++; }
  void run(Game& g) {
    Controls none; const float dt = .25f;
    auto tick = [&](const Controls& c) { g.sys.health = 100; g.sys.heat = std::min(g.sys.heat, 40.f); g.update(dt, c); };
    auto next = [&] { step++; frames = 0; };
    frames++;
    if (frames > 60 && step != 200) { check(false, "шаг не завершился"); printf("     шаг %d, loc %d, высота %.0f, топливо %.0f\n", step, (int)g.loc, g.shipAt.y, g.sys.fuel); step = 200; }
    switch (step) {
      case 0: g.newGame(); check(g.loc == LOC_SPACE, "начали в открытом космосе"); g.seated = true; g.pos = {0, 0, -3.3f}; next(); break;
      case 1: {   // сами летим к планете: нос на неё и тяга
        for (int i = 0; i < 8 && !g.pendingLand && g.loc == LOC_SPACE; i++) { g.sys.fuel = 90; tick(steerTo(g, space::planetPos(g.system, g.pidx) - g.spacePos, false)); }
        if (g.loc == LOC_FLIGHT) { check(g.planet != nullptr, "вошли в атмосферу, поверхность построена"); next(); }
      } break;
      case 2: {   // и сами садимся
        for (int i = 0; i < 12 && g.loc == LOC_FLIGHT; i++) { g.sys.fuel = 90; tick(pilotTo(g, g.planet->landing)); }
        if (g.loc == LOC_SURFACE) { check(length(g.shipAt - g.planet->landing) < 60, "сели своими руками"); next(); }
      } break;
      case 3: g.seated = false; g.exitShip(); for (int i = 0; i < 8; i++) tick(none); check(g.who == ON_FOOT && g.grounded, "вышли и стоим на земле"); printf("     зверей %zu, видов %zu, месторождений %zu\n", g.fauna.beasts.size(), g.fauna.kinds.size(), g.planet->deposits.size()); next(); break;
      case 4: {
        Deposit* d = nullptr; for (auto& k : g.planet->deposits) if (k.amount >= 1) { d = &k; break; }
        check(d != nullptr, "на планете есть месторождение"); if (!d) { next(); break; }
        int res = d->res; int before = g.sys.inv[res];
        g.pos = d->pos + vec3(0, 0, 1.6f); g.pos.y = g.planet->height(g.pos.x, g.pos.z); g.vel = vec3(0);
        for (int i = 0; i < 24; i++) { vec3 to = d->pos + vec3(0, .35f, 0) - g.eyeWorld(); g.yaw = std::atan2(-to.x, -to.z); g.pitch = std::atan2(to.y, std::sqrt(to.x * to.x + to.z * to.z)); Controls c; c.fire = true; tick(c); }
        check(g.sys.inv[res] > before, "добыли ресурс буром");
        { int id = d->id; float left = d->amount; g.buildSurface(); float now = -1; for (auto& k : g.planet->deposits) if (k.id == id) now = k.amount; check(now == left, "выработанное месторождение помнится"); }
        {   // мир без краёв: уходим на 2 км и возвращаемся
          vec3 home = g.planet->landing; g.planet->stream(home + vec3(2000, 0, 700)); bool there = g.planet->built(home + vec3(2000, 0, 700)) && !g.planet->built(home);
          g.planet->stream(home); check(there && g.planet->built(home) && g.planet->loadedChunks() < 320, "мир достраивается вдали и снова у корабля");
        }
        step = 100; frames = 0; } break;
      case 100: {
        for (int i = 0; i < R_COUNT; i++) g.sys.inv[i] += 10;
        for (int i = 0; i < G_COUNT; i++) g.sys.craftGear(i);
        check(g.sys.gear[0] && g.sys.gear[1] && g.sys.gear[2] && g.sys.nails > 0 && g.sys.shells > 0, "собрали копьё, гвоздемёт и картечницу");
        Beast* b = pickBeast(g, TC_HERD); check(b != nullptr, "на планете есть травоядное"); if (!b) { step = 5; frames = 0; break; }
        openSpot(g, 45); putAhead(g, *b, 6, 1.4f); tick(none);
        { Controls c; c.slot = 4; tick(c); } tick(none);
        check(g.held == H_SHOTGUN, "взяли картечницу");
        for (int i = 0; i < 80 && b->state != BS_DEAD; i++) {
          if (length(b->pos - g.pos) > 12) putAhead(g, *b, 6, 1.4f);
          aimAt(g, centreOf(g, *b)); Controls c; c.fire = c.firePressed = i % 5 == 0; tick(c);
        }
        check(b->state == BS_DEAD, "картечница убивает зверя"); for (int i = 0; i < 8; i++) tick(none); check(g.gore.splatCount() > 10, "на земле осталась кровь");
        int before = g.sys.inv[R_BIOMASS];
        { vec3 to = b->pos - g.pos; to.y = 0; g.pos = b->pos - normalize(to) * 1.7f; g.pos.y = g.planet->height(g.pos.x, g.pos.z); }
        for (int i = 0; i < 40; i++) { if (b->gone) break; aimAt(g, centreOf(g, *b)); Controls c; c.use = true; tick(c); }
        check(g.sys.inv[R_BIOMASS] > before, "разделали тушу на мясо");
        { g.sys.food = 40; g.sys.water = 40; g.sys.canteen = 2; g.sys.inv[R_BERRY] = 0; int meat = g.sys.inv[R_BIOMASS]; { Controls c; c.eat = true; tick(c); } { Controls c; c.drink = true; tick(c); }
          check(g.sys.food > 55 && g.sys.inv[R_BIOMASS] == meat - 1 && g.sys.water > 70 && g.sys.canteen == 1, "поели (R) и попили (T)"); g.sys.inv[R_BIOMASS] += 2; g.sys.health = 40; g.sys.bleed = 20; { Controls c; c.heal = true; tick(c); } check(g.sys.health > 80 && g.sys.bleed == 0, "аптечка (H) лечит и останавливает кровь"); }
        float fuel = g.sys.fuel = 40; check(g.sys.refine(R_BIOMASS) && g.sys.fuel > fuel, "мясо стало топливом");
        Beast* p = pickBeast(g, TC_STALKER);
        if (p) {
          openSpot(g, 45); putAhead(g, *p, 8, 1.2f); size_t known = g.sys.bestiary.size();
          { Controls c; c.scan = true; tick(c); }
          for (int i = 0; i < 12; i++) { aimAt(g, centreOf(g, *p)); tick(none); }
          check(g.held == H_SCANNER && g.sys.bestiary.size() > known && g.scan.progress >= 1, "сканер опознал зверя");
          { Controls c; c.scan = true; tick(c); } check(g.held == H_SHOTGUN, "сканер убран, оружие вернулось");
          { Controls c; c.slot = 3; tick(c); } tick(none); int nails = g.sys.nails; float hp = p->hp;
          for (int i = 0; i < 20 && p->alive(); i++) { aimAt(g, centreOf(g, *p)); Controls c; c.fire = true; tick(c); }
          check(g.sys.nails < nails && p->hp < hp, "гвоздемёт ранит");
          { Controls c; c.flare = true; tick(c); } check(!g.fauna.flares.empty(), "сигнальный огонь брошен");
          // нападение: хищник рядом и охотится на человека
          Beast* a = pickBeast(g, TC_PACK, p);
          if (a) {
            g.fauna.flares.clear(); openSpot(g, 45); for (Beast& o : g.fauna.beasts) if (!o.alive()) o.gone = true;   // сытный запах туши отвлёк бы хищника
            g.fauna.grace = 0; putAhead(g, *a, 5, 0); a->think = 0; a->target = -1; a->state = BS_CHASE; a->hunger = 1; a->cool = 0; a->stamina = 1; g.fauna.calm = 0;
            float low = 100; bool warned = false;
            for (int i = 0; i < 80; i++) { g.sys.health = 100; g.update(.1f, none); low = std::min(low, g.sys.health); warned |= g.hunters > 0; }
            check(warned && low < 100, "хищник нападает и кусает");
          }
        }
        step = 101; frames = 0; } break;
      case 101: {   // карта, стройка и сварка обшивки на планете
        g.fauna.beasts.clear();
        { Controls c; c.map = true; tick(c); } check(g.panel == P_MAP, "карта миров открывается (M)"); { Controls c; c.map = true; tick(c); } check(g.panel == P_NONE, "и закрывается");
        for (int i = 0; i < R_COUNT; i++) g.sys.inv[i] += 10;
        openSpot(g, 70); g.vel = vec3(0); g.pitch = -.5f; { Controls c; c.build = true; tick(c); } check(g.buildMode, "режим стройки (B)");
        for (int k = 0; k < 24 && !g.spot.ok; k++) { g.yaw += TAU / 24; tick(none); }
        check(g.spot.ok, "есть куда поставить платформу"); if (!g.spot.ok) printf("     %s\n", g.spot.why);
        size_t n = pieceCount(g); int fe = g.sys.inv[R_IRON];
        for (int i = 0; i < 6; i++) { Controls c; c.fire = true; c.firePressed = i == 0; tick(c); if (pieceCount(g) > n) break; }
        check(pieceCount(g) == n + 1 && g.sys.inv[R_IRON] < fe, "поставили платформу, сырьё потрачено");
        for (int i = 0; i < 8; i++) { Controls c; c.dismantle = true; tick(c); if (pieceCount(g) == n) break; }
        check(pieceCount(g) == n && g.sys.inv[R_IRON] == fe, "разобрали (X) — сырьё вернулось");
        for (int i = 0; i < 6; i++) { Controls c; c.fire = true; c.firePressed = i == 0; tick(c); if (pieceCount(g) > n) break; }
        { Controls c; c.build = true; tick(c); } check(!g.buildMode, "вышли из стройки");
        g.sys.hull = 60; mat4 W = g.shipMatrix(); bool reach = false; vec3 at;
        for (int i = 0; i < Ship::dentCount(g.sys.hull) && !reach; i++) {
          vec3 c = (W * vec4(Ship::dent(i).pos, 1)).xyz(), nn = (W * vec4(Ship::dent(i).n, 0)).xyz(); nn.y = 0; nn = normalize(nn);
          vec3 p = c + nn * 1.5f; p.y = g.planet->height(p.x, p.z);
          if (length(c - (p + vec3(0, 1.66f, 0))) < 3.4f) { reach = true; at = c; g.pos = p; }
        }
        check(reach, "до пробоины можно дотянуться с земли");
        if (reach) { g.vel = vec3(0); fe = g.sys.inv[R_IRON]; for (int i = 0; i < 12; i++) { faceTo(g, at); Controls c; c.use = true; c.usePressed = i == 0; tick(c); if (g.sys.hull > 68) break; } check(g.sys.hull > 68 && g.sys.inv[R_IRON] < fe, "заварили пробоину снаружи"); }
        step = 5; frames = 0; } break;
      case 5: {   // взлёт с Пробела из кресла
        g.enterShip(); g.sys.fuel = 90; g.sys.fault[F_NOZZLE] = false; g.seated = true; g.pos = {0, 0, -3.3f};
        Controls c; c.jump = true; tick(c); check(g.loc == LOC_FLIGHT, "взлёт"); next(); } break;
      case 6: {   // вверх — и в открытый космос
        if (legStart < 0) legStart = g.playTime;
        for (int i = 0; i < 24 && g.loc == LOC_FLIGHT; i++) { g.sys.fuel = 90; g.aimPitch = .5f; Controls c; c.vert = 1; c.move = .3f; tick(c); }
        if (g.loc == LOC_SPACE) { check(true, "поднялись в открытый космос"); printf("     от взлёта до космоса: %.0f с\n", g.playTime - legStart); next(); }
      } break;
      case 7: {   // другая планета той же системы
        for (int k = 1; k < (int)g.system.planets.size() && other < 0; k++) { int i = (g.pidx + k) % (int)g.system.planets.size(); if (g.system.planets[i].landable()) other = i; }
        check(other >= 0, "в системе есть ещё одна твёрдая планета"); g.navTarget = other; legStart = g.playTime; next(); } break;
      case 8: {
        for (int i = 0; i < 40 && !g.pendingLand && g.loc == LOC_SPACE; i++) { g.sys.fuel = 90; tick(steerTo(g, space::planetPos(g.system, other) - g.spacePos, true)); }
        if (g.loc == LOC_FLIGHT) { check(g.pidx == other && g.planet && g.planet->index == other, "долетели на суперскорости: мир перестроен"); printf("     перелёт с орбиты до атмосферы: %.0f с игрового времени\n", g.playTime - legStart); check(g.playTime - legStart < 30, "до планеты лететь недолго"); next(); }
      } break;
      case 9: {
        for (int i = 0; i < 12 && g.loc == LOC_FLIGHT; i++) { g.sys.fuel = 90; tick(pilotTo(g, g.planet->landing)); }
        if (g.loc == LOC_SURFACE) { check(true, "вторая посадка"); next(); }
      } break;
      case 10: {   // сесть не там, где взлетали: отлетаем на 500 м и ищем ровное место
        Controls c; c.jump = true; g.sys.fuel = 90; tick(c);
        vec3 from = g.shipAt, spot = from; float best = 1e9f;
        for (int k = 0; k < 400; k++) { float a = k * 2.39996f, r = 250 + k * .9f; vec3 p = from + vec3(std::cos(a) * r, 0, std::sin(a) * r); vec3 was = g.shipAt; g.shipAt = p; float y; bool ok = g.padHeight(y); g.shipAt = was; if (ok && r < best) { best = r; spot = {p.x, y, p.z}; } }
        check(best < 1e8f, "есть другое ровное место"); wait = spot.x; iron = (int)spot.z; next(); } break;
      case 11: {
        vec3 spot{wait, 0, (float)iron}; spot.y = g.planet->height(spot.x, spot.z);
        for (int i = 0; i < 16 && g.loc == LOC_FLIGHT; i++) { g.sys.fuel = 90; tick(pilotTo(g, spot)); }
        if (g.loc == LOC_SURFACE) {
          check(length(g.shipAt - g.planet->landing) > 150 && length(g.planet->ship - g.shipAt) < .1f, "сели в новом месте"); printf("     в %.0f м от первой площадки\n", length(g.shipAt - g.planet->landing));
          vec3 at = g.shipAt; float yw = g.shipYaw; bool ok = g.save(); g.dropWorld(); g.shipAt = vec3(0); ok = ok && g.load();
          check(ok && g.loc == LOC_SURFACE && length(g.shipAt - at) < 1 && std::fabs(g.shipYaw - yw) < .01f, "после загрузки корабль стоит там же");
          next(); }
      } break;
      case 12: {   // прыжок: курс, взлёт, космос, нос на метку, J
        auto n = galaxy::neighbours(g.gx, g.gy, g.sys.warpRange()); check(!n.empty(), "есть звёзды в радиусе прыжка");
        const auto& list = g.unexplored(); check(list.size() >= 8, "список неизведанных миров полон");
        if (!list.empty()) { Game::World w = list[0]; g.plotCourse(w.x, w.y, w.planet); wantSeed = w.desc.seed; }
        g.leaveAtmosphere(); g.seated = true; g.pos = {0, 0, -3.3f}; next(); } break;
      case 13: {
        for (int i = 0; i < 40 && g.loc == LOC_SPACE; i++) { g.sys.fuel = 100; g.sys.heat = 10; Controls c = steerTo(g, g.courseDir(), false); c.move = 0; c.jumpDrive = dot(g.shipForward(), g.courseDir()) > .98f; tick(c); }
        if (g.loc == LOC_JUMP) { check(true, "прыжок начат с кнопки J"); next(); }
      } break;
      case 14: for (int i = 0; i < 8 && g.loc == LOC_JUMP; i++) tick(none); if (g.loc == LOC_SPACE) { check(true, "прибыли в новую систему"); check(g.here().seed == wantSeed, "прыжок привёл к выбранной планете"); { bool again = false; for (const auto& w : g.unexplored()) again |= w.desc.seed == wantSeed; check(!again && !g.unexplored().empty(), "список пополнился, посещённое из него ушло"); } printf("     %s, планет %zu\n", g.system.name.c_str(), g.system.planets.size()); next(); } break;
      case 15: {
        g.exitShip(); for (int i = 0; i < 4; i++) { Controls c; c.move = 1; tick(c); } check(g.who == EVA, "выход в открытый космос");
        for (int i = 0; i < R_COUNT; i++) g.sys.inv[i] += 10;
        for (int i = 0; i < 60; i++) { Controls c; c.move = 1; c.run = true; tick(c); } check(length(g.pos) <= 100, "трос не отпускает дальше 90 м от шлюза"); printf("     до корабля %.0f м\n", length(g.pos));
        { Controls c; c.build = true; tick(c); } g.vel = vec3(0); tick(none);
        size_t n = pieceCount(g);
        for (int k = 0; k < 12 && !g.spot.ok; k++) { g.yaw += TAU / 12; tick(none); }
        for (int i = 0; i < 6; i++) { Controls c; c.fire = true; c.firePressed = i == 0; tick(c); if (pieceCount(g) > n) break; }
        check(pieceCount(g) == n + 1, "построили платформу прямо в космосе");
        { Controls c; c.build = true; tick(c); }
        g.sys.hull = 60; mat4 W = g.shipMatrix(); vec3 at = (W * vec4(Ship::dent(0).pos, 1)).xyz(), nn = (W * vec4(Ship::dent(0).n, 0)).xyz();
        g.pos = at + nn * 1.9f; g.vel = vec3(0); int fe = g.sys.inv[R_IRON];
        for (int i = 0; i < 24; i++) { g.vel = vec3(0); faceTo(g, at); Controls c; c.use = true; c.usePressed = i == 0; tick(c); if (g.sys.hull > 68) break; }
        check(g.sys.hull > 68 && g.sys.inv[R_IRON] < fe, "заварили пробоину в открытом космосе");
        built = pieceCount(g); g.enterShip(); next(); } break;
      case 16: { int x = g.gx, y = g.gy, p = g.pidx; int fe = g.sys.inv[R_IRON]; vec3 at = g.spacePos; check(g.save(), "сохранение"); g.sys = Systems(); g.gx += 99; g.spacePos = vec3(0); check(g.load(), "загрузка"); check(g.gx == x && g.gy == y && g.pidx == p && g.sys.inv[R_IRON] == fe && length(g.spacePos - at) < 1, "состояние восстановлено");
        check(pieceCount(g) == built && built >= 2, "постройки на планете и станция сохраняются");
        { std::string t; fs::readText(Game::savePath(), t); size_t a = t.find("\nneeds "); if (a != std::string::npos) t.erase(a, t.find('\n', a + 1) - a); size_t s = t.find("\nship "); if (s != std::string::npos) t.replace(s, t.find('\n', s + 1) - s, "\nship 90000 0 90000 0 0"); fs::writeText(Game::savePath(), t);
          check(g.load() && length(g.spacePos - space::planetPos(g.system, g.pidx)) < space::planetRadius(g.here()) * 3, "старое сохранение: корабль оказывается у планеты"); } next(); } break;
      case 17: g.sys.health = -5; g.update(dt, none); check(g.screen == SCR_DEAD, "смерть ведёт на экран конца"); next(); break;
      case 18: g.pendingAction = 1; next(); break;
      default: check(g.screen == SCR_PLAY, "новая игра после конца"); { g.enterAtmosphere(); g.touchdown(g.planet->height(g.shipAt.x, g.shipAt.z));
        { // лагерь: топор, травы, крафт, костёр, сон
          g.exitShip(); g.fauna.grace = 1e6f; Planet::Plant pl;
          auto stand = [&](int kind) { if (!g.planet->nearestPlant(g.pos, kind, pl)) return false; vec3 q = pl.p + vec3(0, 0, pl.radius + 1.1f); q.y = g.planet->height(q.x, q.z); g.pos = q; g.vel = vec3(0); g.yaw = 0; g.pitch = -std::atan2(q.y + 1.66f - (pl.p.y + std::min(pl.height * .5f, .9f)), pl.radius + 1.1f); return true; };
          check(stand(Planet::PY_TREE), "на лесной планете есть деревья");
          g.select(H_AXE); int wood = g.sys.inv[R_WOOD];
          for (int i = 0; i < 90 && g.sys.inv[R_WOOD] == wood; i++) { g.sys.stamina = 100; Controls c; c.fire = true; tick(c); }
          check(g.sys.inv[R_WOOD] > wood, "срубили дерево топором"); printf("     дерева %d, волокна %d\n", g.sys.inv[R_WOOD], g.sys.inv[R_FIBER]);
          Planet::Plant again; check(!g.planet->findPlant(g.eyeWorld(), normalize(aheadOf(g.yaw) + vec3(0, std::tan(g.pitch), 0)), 3.2f, again) || again.id != pl.id, "срубленное дерево исчезло"); tick(none);
          g.select(H_DRILL); check(stand(Planet::PY_HERB), "есть трава"); int herb = g.sys.inv[R_HERB];
          for (int i = 0; i < 30 && g.sys.inv[R_HERB] == herb; i++) { Controls c; c.use = true; c.usePressed = i == 0; tick(c); }
          check(g.sys.inv[R_HERB] > herb, "нарвали траву руками");
          { g.sys.inv[R_HIDE] += 6; g.sys.inv[R_FIBER] += 8; g.sys.inv[R_GLAND] += 2; g.sys.inv[R_HERB] += 6; g.sys.inv[R_BIOMASS] += 4; tick(none);
            check(g.sys.handCraft(HC_CLOAK) && g.prey().stealth < 1, "сшит маскировочный плащ");
            check(g.sys.handCraft(HC_REPEL) && g.prey().repel, "отпугивающая мазь действует");
            check(g.sys.handCraft(HC_LURE), "приманка брошена"); tick(none); check(g.sys.act < 0, "и сработала в мире");
            g.sys.buff[BF_REPEL] = 0; }
          g.sys.inv[R_WOOD] += 20; g.sys.inv[R_FIBER] += 20; g.sys.inv[R_HERB] += 5; g.sys.inv[R_BERRY] += 5;
          int med = g.sys.medkits; check(g.sys.handCraft(HC_BANDAGE) && g.sys.medkits == med + 1, "смастерили повязку из трав");
          for (int t : {(int)MD_CAMPFIRE, (int)MD_BED, (int)MD_PLOT, (int)MD_HUT, (int)MD_FENCE}) check(g.sys.canPay(moduleDef(t).need), "на лагерь хватает дерева");
          Base b; b.sx = g.gx; b.sy = g.gy; b.planet = g.pidx; vec3 at = g.pos; at.y = g.planet->height(at.x, at.z) + .1f; b.anchor = at;
          b.pieces = {{MD_CAMPFIRE, 0, 0, 0, 0, 0}, {MD_BED, 1, 0, 0, 0, 0}, {MD_PLOT, -1, 0, 0, 0, 3}}; g.base.bases.push_back(b); g.pos = at + vec3(0, 0, 2.2f); tick(none);
          check(g.nearFire, "у костра тепло");
          g.sys.health = 50; g.sleep(); check(g.sys.health > 80 && std::fabs(g.dayT() - .29f) < .03f, "поспали до утра");
        }
        g.enterShip(); g.seated = true; g.sys.fuel = 100; g.sys.heat = 0; check(g.loc == LOC_SURFACE && !g.unexplored().empty(), "корабль стоит на грунте"); if (!g.unexplored().empty()) { Game::World w = g.unexplored()[0]; g.jumpTo(w.x, w.y, w.planet); check(g.loc == LOC_JUMP && g.sys.fuel < 100, "прыжок из навигации прямо с грунта"); for (int i = 0; i < 80 && g.loc == LOC_JUMP; i++) tick(none); check(g.loc == LOC_SPACE && g.here().seed == w.desc.seed, "прыжок с грунта привёл к соседней звезде"); } } printf("СКВОЗНОЙ ПРОГОН: %s (ошибок %d)\n", errors ? "есть ошибки" : "всё прошло", errors); done = true; break;
    }
  }
};

static void saveShot(gpu::Image& img, const std::string& path) {
  std::vector<uint8_t> px; gpu::readback(img, px);
  for (size_t i = 3; i < px.size(); i += 4) px[i] = 255;
  stbi_write_png(path.c_str(), img.w, img.h, 4, px.data(), img.w * 4);
  printf("снимок: %s\n", path.c_str());
}

struct Shot {
  std::string file, scene = "menu"; int frames = 12, planet = -1, w = 1600, h = 900;
  float yaw = 1e9f, pitch = 1e9f, tod = -1, dist = 6; bool noUi = false; int biome = -1, diet = 0, walk = -1; float run = 0;
  int tactic = -1, held = H_DRILL; float sim = -1; bool record = false; float roam = 0; int world = -1, body = -1; bool chase = false;
  float weather = -1;
};

// проверка походки: зверь идёт (или бежит при --run) N кадров по 1/60; считаем, скользят ли опорные лапы и касаются ли земли
static const Beast* walkTest(Game& g, Beast& b, const Shot& s) {
  const BeastKind& k = g.fauna.kinds[b.kind];
  std::vector<vec3> prev(k.leg.size()); std::vector<uint8_t> was(k.leg.size(), 0);
  double slip = 0, gap = 0, speed = 0, tilt = 0, roll = 0; int ns = 0, n = 0;
  for (int f = 0; f < s.walk; f++) {
    vec3 fwd{std::sin(b.yaw), 0, std::cos(b.yaw)};
    b.state = s.run <= 0 ? BS_WALK : k.diet == 0 ? BS_FLEE : BS_CHASE; b.timer = 100; b.think = 1e9f; b.stamina = 1; b.target = -2; b.goal = b.pos + fwd * 30.f; b.home = b.pos;
    Prey me; me.pos = b.pos; g.fauna.update(*g.planet, 1 / 60.f, me, false);
    bool measure = f > s.walk / 3;
    for (size_t i = 0; i < k.leg.size(); i++) {
      const auto& lg = k.leg[i]; vec3 w = (b.M * (b.bones[(size_t)lg.bone + 1] * vec4(lg.foot, 1))).xyz();
      bool st = b.gait.stance[i] && b.gait.lift[i] == 0;
      if (measure && st && was[i]) { vec3 d = w - prev[i]; slip += std::sqrt(d.x * d.x + d.z * d.z) * 60; gap += std::fabs(w.y - g.planet->height(w.x, w.z) - lg.foot.y); ns++; }
      prev[i] = w; was[i] = st;
    }
    if (measure) { speed += b.speed; tilt += std::fabs(b.gait.pitch); roll += std::fabs(b.gait.roll); n++; }
  }
  if (ns) printf("походка: ног %d, скорость %.2f м/с, скольжение опорной лапы %.3f м/с, отрыв от земли %.3f м (бедро %.2f м), тангаж %.3f, крен %.3f рад\n", k.legs, speed / n, slip / ns, gap / ns, k.hipY, tilt / n, roll / n);
  return &b;
}

// --scene fight --record: «игрок» отбивается картечницей от стаи — для ролика и проверки глазами
static void autoFight(Game& g, int frame) {
  const Beast* target = nullptr; float best = 1e9f;
  for (const Beast& b : g.fauna.beasts) if (b.alive() && b.target == -1) { float d = length(b.pos - g.pos); if (d < best) { best = d; target = &b; } }
  static const Beast* last = nullptr; if (target) last = target;
  Controls c; g.sys.health = 85;
  if (last) {
    vec3 d = centreOf(g, *last) - g.eyeWorld(); float yaw = std::atan2(-d.x, -d.z), pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
    float dy = std::fmod(yaw - g.yaw + 3 * PI, TAU) - PI; g.yaw += dy * .3f; g.pitch += (pitch - g.pitch) * .3f;
    if (target && best < 7.5f && std::fabs(dy) < .12f && frame > 10) c.fire = c.firePressed = true;
  }
  g.update(1 / 20.f, c);
}

// готовая база для снимков: два отсека, панели, устройства, прожектор и ограда
static void showBase(Game& g, vec3 anchor) {
  Base b; b.sx = g.gx; b.sy = g.gy; b.planet = g.baseWorld(); b.anchor = anchor; b.charge = 120;
  auto put = [&](int type, int x, int y, int z, int rot = 0, float stored = 0) { b.pieces.push_back({type, x, y, z, rot, stored}); };
  put(MD_ROOM, 0, 0, 0, 1); put(MD_ROOM, 1, 0, 0, 1); put(MD_SOLAR, 0, 1, 0); put(MD_SOLAR, 1, 1, 0);
  put(MD_FOUNDATION, 0, 0, 1); put(MD_FOUNDATION, 1, 0, 1); put(MD_FOUNDATION, -1, 0, 0); put(MD_FOUNDATION, -1, 0, 1); put(MD_FOUNDATION, 2, 0, 0);
  put(MD_O2GEN, -1, 0, 0); put(MD_WATER, -1, 0, 1, 0, 3); put(MD_GARDEN, 2, 0, 0, 0, 3); put(MD_LIGHT, 1, 0, 1); put(MD_WALL, -1, 0, 0, 2); put(MD_WALL, -1, 0, 1, 2);
  g.base.bases.push_back(b);
}

// усадьба для снимков: фахверковый дом с мебелью, мастерская, двор и огород
static int moduleNamed(const char* name) { for (int t = 0; t < MD_COUNT; t++) if (!strcmp(moduleDef(t).name, name)) return t; printf("нет постройки %s\n", name); return 0; }
static void showHome(Game& g, vec3 anchor) {
  Base b; b.sx = g.gx; b.sy = g.gy; b.planet = g.baseWorld(); b.anchor = anchor; b.charge = 300;
  auto put = [&](const char* name, int x, int y, int z, int rot = 0, float ox = 0, float oz = 0, float stored = 0) { Piece p{moduleNamed(name), x, y, z, rot, stored}; p.ox = ox; p.oz = oz; b.pieces.push_back(p); };
  for (int x = 0; x < 2; x++) for (int z = -1; z < 1; z++) put("Лакированный пол", x, 0, z);
  put("Фахверк с окном", 0, 0, 0, 1); put("Деревянная дверь", 1, 0, 0, 1, 0, 0, 1); put("Фахверк с окном", 0, 0, 0, 2); put("Фахверк", 0, 0, -1, 2); put("Фахверк с окном", 0, 0, -1, 3); put("Фахверк", 1, 0, -1, 3); put("Фахверк с окном", 1, 0, 0, 0); put("Фахверк", 1, 0, -1, 0);
  for (int z = -1; z < 1; z++) { put("Черепичный скат", 0, 1, z, 0); put("Черепичный скат", 1, 1, z, 2); }
  put("Камин", 0, 0, -1, 0, 0, -1.25f); put("Книжный шкаф", 1, 0, -1, 0, .5f, -1.5f); put("Стол со скамьями", 1, 0, -1, 0, 0, .5f); put("Люстра", 1, 0, -1); put("Ковёр", 0, 0, -1, 0, 0, .75f); put("Стул", 0, 0, -1, 2, .75f, .75f); put("Растение в горшке", 0, 0, 0, 0, -1.25f, 1.25f); put("Сундук", 0, 0, 0, 1, -1.25f, 0); put("Кровать", 0, 0, 0, 0, .75f, -.25f); put("Настенный фонарь", 1, 0, 1, 3);
  put("Каменный пол", 0, 0, 1); put("Каменный пол", 1, 0, 1); put("Уличный фонарь", 0, 0, 1, 0, -1.5f, 1.5f); put("Скамья", 0, 0, 1, 0, .25f, -1.25f); put("Растение в горшке", 1, 0, 1, 0, 1.25f, -1.25f); put("Ящики и бочка", 0, 0, 1, 1, -1.25f, -.75f);
  put("Дощатый пол", 3, 0, -1); put("Сруб", 3, 0, -1, 0); put("Сруб", 3, 0, -1, 2); put("Сруб", 3, 0, -1, 3); put("Дверной проём", 3, 0, -1, 1); put("Соломенная крыша", 3, 1, -1);
  put("Грядка", -2, 0, 0, 0, 0, 0, 4); put("Частокол", -2, 0, 0, 2); put("Частокол", -2, 0, -1, 2); put("Колодец", 3, 0, 1); put("Костёр", 1, 0, 2, 0, 1, .5f); put("Ветряк", -2, 0, -2);
  g.base.bases.push_back(b);
}

// расставляет игру в нужное для снимка положение
static void stage(Game& g, const Shot& s) {
  if (s.scene == "menu") return;
  g.quickstart = true; g.newGame(); g.fade = 0; g.noticeT = 0;
  if (s.planet >= 0) g.pidx = std::min(s.planet, (int)g.system.planets.size() - 1);
  if (s.biome >= 0) {   // ближайшая система с планетой такого биома
    float best = 1e9f;
    for (auto& [x, y] : galaxy::neighbours(g.gx, g.gy, 150)) {
      SystemDesc n = galaxy::system(x, y); float d = galaxy::distance(g.gx, g.gy, x, y);
      if (d < best) for (size_t i = 0; i < n.planets.size(); i++) if (n.planets[i].biome == s.biome) { best = d; g.system = n; g.pidx = (int)i; break; }
    }
    printf("планета: %s (%s)\n", g.here().name.c_str(), biomeName(g.here().biome));
  }
  if (s.world >= 0) {   // N-й мир из списка неизведанных
    const auto& list = g.unexplored();
    if (!list.empty()) { Game::World w = list[(size_t)s.world % list.size()]; g.gx = w.x; g.gy = w.y; g.system = galaxy::system(w.x, w.y); g.pidx = w.planet; printf("планета: %s (%s), %.0f °C, %.2f g\n", w.desc.name.c_str(), biomeName(w.desc.biome), w.desc.tempC, w.desc.gravity / 9.81f); }
  }
  if (s.scene == "cockpit") { g.pos = {0, 0, -1.2f}; g.pitch = -.14f; g.sys.fault[F_LAMP] = false; }
  else if (s.scene == "dark") { g.pos = {0, 0, -1.2f}; g.pitch = -.14f; }
  else if (s.scene == "cabin") { g.pos = {0, 0, -2.6f}; g.yaw = PI; g.pitch = -.18f; g.sys.fault[F_LAMP] = false; }
  else if (s.scene == "camp") {
    g.enterAtmosphere(); g.touchdown(g.planet->height(g.shipAt.x, g.shipAt.z)); g.exitShip(); openSpot(g, 34);
    g.yaw = 0;   // постройки стоят по сторонам света: смотрим на них с юга
    Base b; b.sx = g.gx; b.sy = g.gy; b.planet = g.pidx; vec3 at = g.pos + vec3(0, 0, -7); at.y = g.planet->height(at.x, at.z) + .25f; b.anchor = at;
    if (s.tod >= 0) g.dayBase = s.tod;
    b.pieces = {{MD_CAMPFIRE, 0, 0, 0, 0, 0}, {MD_BED, -1, 0, 0, 0, 0}, {MD_PLOT, 1, 0, 0, 0, 4}, {MD_HUT, 0, 0, -1, 1, 0}, {MD_FENCE, -2, 0, 0, 2, 0}};
    g.base.bases.push_back(b); g.planet->park(at + vec3(0, 0, -1)); g.pos.y = g.planet->height(g.pos.x, g.pos.z); g.select(H_AXE); g.pitch = -.16f; g.fauna.grace = 1e6f; if (s.walk > 0) { g.pos.z -= s.walk; g.pos.y = g.planet->height(g.pos.x, g.pos.z); g.pitch = -.35f; }
  }
  else if (s.scene == "home" || s.scene == "homein" || s.scene == "ghost" || s.scene == "kit") {   // усадьба снаружи и изнутри; все постройки одного раздела
    g.enterAtmosphere(); if (s.tod >= 0) g.dayBase = s.tod; g.touchdown(g.planet->height(g.shipAt.x, g.shipAt.z)); g.exitShip(); openSpot(g, 40); g.yaw = 0; Controls none;
    vec3 at = g.pos + vec3(-1, 0, -12); float top = -1e9f; for (int i = -3; i <= 4; i++) for (int j = -3; j <= 3; j++) top = std::max(top, g.planet->height(at.x + i * 4.f, at.z + j * 4.f));
    at.y = top + .1f;
    if (s.scene == "kit") {
      Base b; b.sx = g.gx; b.sy = g.gy; b.planet = g.pidx; at = g.pos + vec3(0, 40, 0); b.anchor = at; b.charge = 300; int cat = s.diet, n = 0, from = std::max(0, s.tactic) * 15;   // --diet — раздел, --tactic — страница
      for (int t : modulesIn(cat)) { if (n >= from && n < from + 15) { int i = n - from; Piece p{t, (i % 5 - 2) * 2, 0, -(i / 5) * 2, edgeModule(t) ? 1 : 0, 3}; p.aim = .4f; if (!floorModule(t)) b.pieces.push_back({(int)MD_FOUNDATION, p.gx, 0, p.gz, 0, 0}); b.pieces.push_back(p); } n++; }
      b.pieces.push_back({(int)MD_FOUNDATION, 0, 0, 3, 0, 0}); g.base.bases.push_back(b); g.pos = at + vec3(0, 3.2f, 11.5f); g.pitch = -.2f; g.sys.gear[0] = true; g.yaw = 0;
    } else {
      showHome(g, at); if (s.scene == "homein") { g.pos = at + vec3(4.6f, .05f, .9f); g.yaw = .72f; g.pitch = -.12f; } else { g.pos = at + vec3(9.f, 0, 13.f); g.pos.y = g.planet->height(g.pos.x, g.pos.z); }
      g.planet->park(at); for (int i = 0; i < 20; i++) { g.sys.health = 100; g.update(1 / 30.f, none); } if (s.scene == "home") aimAt(g, at + vec3(3, 1.6f, 0));
      if (s.scene == "ghost") { for (int& v : g.sys.inv) v = 40; g.base.bases.back().pieces.resize(12); g.pos = at + vec3(6.5f, .05f, 6.5f); aimAt(g, at + vec3(4, 2.5f, 1.9f)); Controls c; c.build = true; g.update(1 / 30.f, c); g.buildSel = moduleNamed("Черепичная крыша"); }
      printf("укрытие: %d, свой дом: %d, замкнут: %d\n", g.shelter, g.base.inHut, g.base.sealedHouse);
    }
    g.fauna.grace = 1e6f; g.fauna.beasts.clear();
  }
  else if (s.scene == "craft") { g.pos = {0, 0, -2.4f}; g.panel = P_CRAFT; for (int r : {(int)R_WOOD, (int)R_FIBER, (int)R_BERRY, (int)R_HERB}) g.sys.inv[r] = 9; g.sys.food = 50; }
  else if (s.scene == "nav") { g.pos = {0, 0, -2.4f}; g.seated = true; g.openNav(); }
  else if (s.scene == "bench") { g.pos = {0, 0, 2.5f}; g.yaw = -PI * .5f; g.panel = P_BENCH; }
  else if (s.scene == "map") { g.openMap(0); }
  else if (s.scene == "stars") { g.openMap(1); }
  else if (s.scene == "eva") { g.exitShip(); g.pos = {-9, 4, 9}; g.yaw = -.85f; g.pitch = -.18f; }
  else if (s.scene == "warp") { g.pos = {0, 0, -1.6f}; g.sys.fault[F_LAMP] = false; g.parkNear(g.pidx, 6); g.boost = true; g.boostK = 1; g.pitch = -.08f; }
  else if (s.scene == "space") {   // из кресла на свою планету; --dist — в скольких радиусах от неё
    g.seated = true; g.pos = {0, 0, -3.3f}; g.pitch = -.1f; g.sys.fault[F_LAMP] = false; g.parkNear(g.pidx, s.dist > 6 || s.dist < 6 ? s.dist : 2.4f); g.navTarget = (g.pidx + 1) % (int)g.system.planets.size();
  }
  else if (s.scene == "jump") {   // прыжок между звёздами; --sim — на какой его секунде
    g.seated = true; g.pos = {0, 0, -3.3f}; g.sys.fault[F_LAMP] = false; g.sys.fuel = 100; g.sys.heat = 5;
    const auto& list = g.unexplored(); if (!list.empty()) { Game::World w = list[0]; g.jump(w.x, w.y, w.planet); }
    float at = s.sim >= 0 ? s.sim : 4.f; Controls none; while (g.loc == LOC_JUMP && g.transT + .1f <= at) g.update(.1f, none);
  }
  else if (s.scene == "giant") {   // у газового гиганта
    for (size_t i = 0; i < g.system.planets.size(); i++) if (g.system.planets[i].biome == B_GAS) g.pidx = (int)i;
    g.seated = true; g.pos = {0, 0, -3.3f}; g.parkNear(g.pidx, 1.5f);
  }
  else if (s.scene == "flight") {   // в небе планеты; --dist — высота над площадкой, --tod — время суток
    g.seated = true; g.pos = {0, 0, -3.3f}; g.sys.fault[F_LAMP] = false; g.enterAtmosphere(); g.pitch = -.1f;
    if (s.tod >= 0) g.dayBase = s.tod;
    if (s.dist != 6) g.shipAt.y = g.planet->landing.y + s.dist;
    g.heading(g.shipYaw, -.2f);
  }
  else if (s.scene == "arms" || s.scene == "scan" || s.scene == "gore" || s.scene == "hunt" || s.scene == "fight") {
    g.buildSurface(); g.loc = LOC_SURFACE; g.sys.fault[F_LAMP] = false; if (s.tod >= 0) g.dayBase = s.tod;
    g.exitShip(); openSpot(g, s.dist > 20 ? s.dist : 34);
    Controls none; for (int i = 0; i < 6; i++) g.update(1 / 30.f, none);
    g.sys.gear[0] = g.sys.gear[1] = g.sys.gear[2] = true; g.sys.nails = 40; g.sys.shells = 12;
    int tactic = s.tactic >= 0 ? s.tactic : s.scene == "gore" ? TC_HERD : TC_PACK;
    float dist = s.dist > 20 || s.dist == 6 ? 5 : s.dist;
    Beast* b = pickBeast(g, tactic);
    if (s.scene == "arms") { Controls c; c.slot = s.held + 1; if (s.held == H_SCANNER) c.scan = true, c.slot = 0; g.update(1 / 30.f, c); if (b) putAhead(g, *b, dist + 3, 1.3f, .6f); for (int i = 0; i < 20; i++) g.update(1 / 30.f, none); }
    if (b && s.scene == "scan") {
      putAhead(g, *b, dist, 1.25f, -.8f); { Controls c; c.scan = true; g.update(1 / 30.f, c); }
      for (int i = 0; i < 70; i++) { aimAt(g, centreOf(g, *b)); g.update(1 / 30.f, none); }
      g.yaw -= .14f;
    }
    if (b && s.scene == "gore") {
      putAhead(g, *b, dist, 1.3f); { Controls c; c.slot = s.held == H_DRILL ? 4 : s.held + 1; g.update(1 / 30.f, c); }
      for (int i = 0; i < 20; i++) g.update(1 / 30.f, none);
      for (int shot = 0; shot < 12 && b->state != BS_DEAD; shot++) {
        aimAt(g, centreOf(g, *b)); Controls c; c.fire = c.firePressed = true; g.update(1 / 30.f, c);
        for (int i = 0; i < 34 && b->state != BS_DEAD; i++) g.update(1 / 30.f, none);
      }
      int wait = s.sim >= 0 ? (int)(s.sim * 30) : 150;
      for (int i = 0; i < wait; i++) { aimAt(g, centreOf(g, *b) + vec3(0, .1f, 0)); g.update(1 / 30.f, none); }
    }
    if (b && s.scene == "fight") {
      Controls c; c.slot = 4; g.update(1 / 30.f, c); for (int i = 0; i < 20; i++) g.update(1 / 30.f, none);
      int n = 0;
      for (Beast& o : g.fauna.beasts) if (o.alive() && o.kind == b->kind && n < 3) {
        putAhead(g, o, 10.f + n * 3.5f, 0, (n == 0 ? .5f : n == 1 ? -3.f : 3.2f)); o.think = 0; o.target = -1; o.state = BS_CHASE; o.hunger = 1; o.cool = n * .7f; n++;
      }
      aimAt(g, centreOf(g, *b));
    }
    if (b && s.scene == "hunt") {
      int n = 0;
      for (Beast& o : g.fauna.beasts) if (o.alive() && o.kind == b->kind && n < 3) {
        putAhead(g, o, 7.f + n * 2.2f, 0, (n == 0 ? 0 : n == 1 ? -3.4f : 3.6f)); o.think = 0; o.target = -1; o.state = BS_CHASE; o.hunger = 1; o.cool = n * .5f; n++;
      }
      int steps = (int)((s.sim >= 0 ? s.sim : .7f) * 30);
      for (int i = 0; i < steps; i++) { g.sys.health = 80; aimAt(g, centreOf(g, *b)); g.update(1 / 30.f, none); }
      printf("охотников: %d, ближайший %.1f м\n", g.hunters, g.threatDist);
    }
    if (b) printf("зверь: %s (%s), состояние: %s\n", g.fauna.kinds[b->kind].name.c_str(), g.fauna.kinds[b->kind].role.c_str(), stateName(b->state));
  }
  else if (s.scene == "water" || s.scene == "sky") {
    g.buildSurface(); g.loc = LOC_SURFACE; g.sys.fault[F_LAMP] = false; if (s.tod >= 0) g.dayBase = s.tod;
    g.exitShip(); Controls none;
    int tactic = s.tactic >= 0 ? s.tactic : s.scene == "sky" ? TC_SOARER : TC_SHOAL;
    Beast* b = pickBeast(g, tactic);
    if (b && g.fauna.kinds[b->kind].tactic == tactic) {
      for (int i = 0; i < 120; i++) g.update(1 / 30.f, none);
      vec3 at = b->pos; const Planet& P = *g.planet; float d = s.dist > 20 ? s.dist : s.scene == "sky" ? 45.f : 7.f;
      for (int k = 0; k < 48; k++) {   // встать рядом: в воде — вплавь, иначе на берегу
        float a = k * TAU / 48 * 5; float r = d + (k / 16) * 3.f; vec3 q = at + vec3(std::cos(a) * r, 0, std::sin(a) * r); float h = P.height(q.x, q.z), depth = P.water ? P.waterLevel - h : -1;
        if (s.scene == "water" && depth < -.1f && k < 40) { g.pos = {q.x, h, q.z}; break; }
        if (s.scene == "water" && depth > 1.4f) { g.pos = {q.x, P.waterLevel - 1.45f, q.z}; break; }
        if (s.scene == "sky" && depth < 0) { g.pos = {q.x, h, q.z}; break; }
      }
      if (s.sim >= 0 && s.scene == "water") {   // под водой: глаза на sim метров ниже глади
        g.pos.y = P.waterLevel - s.sim - 1.66f;
        vec3 o = b->pos - g.pos; o.y = 0; float l = length(o); if (l > 3.5f) { g.pos.x += o.x * (1 - 3.5f / l); g.pos.z += o.z * (1 - 3.5f / l); }
        g.pos.y = std::max(g.pos.y, P.height(g.pos.x, g.pos.z));
      }
      g.vel = vec3(0); g.sys.health = 100;
      for (int i = 0; i < 6; i++) { g.sys.health = 100; g.update(1 / 30.f, none); }
      aimAt(g, b->pos);
      printf("зверь: %s (%s), до него %.0f м, высота над водой %.1f м, человек %s\n%s", g.fauna.kinds[b->kind].name.c_str(), g.fauna.kinds[b->kind].role.c_str(), length(b->pos - g.pos), b->pos.y - P.waterLevel, P.water && P.waterLevel - P.height(g.pos.x, g.pos.z) > 1.35f ? "плывёт" : "на берегу", g.fauna.kinds[b->kind].traits.c_str());
    } else printf("такого зверя здесь нет\n");
  }
  else if (s.scene == "base" || s.scene == "room" || s.scene == "weld") {   // база на планете, отсек изнутри, пробоины на корабле
    g.buildSurface(); g.loc = LOC_SURFACE; g.sys.fault[F_LAMP] = false; if (s.tod >= 0) g.dayBase = s.tod;
    g.exitShip(); Controls none;
    vec3 at = (g.shipMatrix() * vec4(-15, 0, -8, 1)).xyz(); float top = -1e9f; for (int i = -2; i <= 3; i++) for (int j = -1; j <= 2; j++) top = std::max(top, g.planet->height(at.x + i * 4.f, at.z + j * 4.f));
    at.y = std::max(top, g.planet->water ? g.planet->waterLevel : -1e9f) + .12f;
    if (s.scene == "weld") { g.sys.hull = 45; g.pos = (g.shipMatrix() * vec4(-9, 0, 2, 1)).xyz(); g.pos.y = g.planet->height(g.pos.x, g.pos.z); }
    else {
      showBase(g, at);
      if (s.scene == "room") { g.pos = at + vec3(1.2f, 0, -.9f); }
      else { g.pos = at + vec3(9.f, 0, 15.f); g.pos.y = g.planet->height(g.pos.x, g.pos.z); }
    }
    for (int i = 0; i < 20; i++) { g.sys.health = 100; g.update(1 / 30.f, none); }
    aimAt(g, s.scene == "weld" ? (g.shipMatrix() * vec4(-3.4f, 1.3f, -.5f, 1)).xyz() : s.scene == "room" ? at + vec3(-2, 1.4f, 1.6f) : at + vec3(1.5f, 1.4f, 1));
    if (s.scene == "room") printf("отсек: %d\n", g.shelter);
  }
  else if (s.scene == "station" || s.scene == "build") {   // открытый космос: станция у корабля
    g.seated = true; g.pos = {0, 0, -3.3f}; g.parkNear(g.pidx, 2.4f); g.sys.fault[F_LAMP] = false;
    g.seated = false; g.exitShip(); Controls none;
    vec3 anchor = g.spacePos + (g.shipMatrix() * vec4(-13, -1, 9, 1)).xyz();
    showBase(g, anchor);
    g.pos = (g.shipMatrix() * vec4(-2, 6, 25, 1)).xyz();
    mat4 inv = inverse(g.shipRot()); vec3 to = (inv * vec4(anchor - g.spacePos + vec3(1, 1, 0) - g.pos, 0)).xyz();
    g.yaw = std::atan2(-to.x, -to.z); g.pitch = std::atan2(to.y, std::sqrt(to.x * to.x + to.z * to.z));
    g.vel = vec3(0);
    if (s.scene == "build") { g.sys.inv[R_IRON] = 9; g.sys.inv[R_SILICON] = 9; g.sys.inv[R_COPPER] = 9; g.sys.inv[R_CARBON] = 9; Controls c; c.build = true; g.update(1 / 30.f, c); c = Controls(); c.wheel = -1; g.update(1 / 30.f, c); }
    for (int i = 0; i < 6; i++) g.update(1 / 30.f, none);
  }
  else if (s.scene == "surface" || s.scene == "window" || s.scene == "ship" || s.scene == "creature") {
    g.buildSurface(); g.loc = LOC_SURFACE; g.sys.fault[F_LAMP] = false;
    if (s.tod >= 0) g.dayBase = s.tod;
    if (s.scene == "window") { g.pos = {0, 0, -3.4f}; g.pitch = -.08f; }
    else {
      g.exitShip();
      if (s.scene == "surface") { g.pos = (g.shipMatrix() * vec4(0, 0, -11, 1)).xyz(); g.pos.y = g.planet->height(g.pos.x, g.pos.z); g.yaw = g.shipYaw; g.pitch = .02f; }
      if (s.scene == "ship") { g.pos = (g.shipMatrix() * vec4(-13, 0, -11, 1)).xyz(); g.pos.y = g.planet->height(g.pos.x, g.pos.z) + .2f; g.yaw = g.shipYaw - 2.27f; g.pitch = .04f; }
      if (s.scene == "creature") {
        Prey me; me.pos = g.planet->landing;
        for (int i = 0; i < 30; i++) g.fauna.update(*g.planet, .1f, me, false);
        const Beast* b = nullptr; for (const Beast& k : g.fauna.beasts) if (s.tactic >= 0 ? g.fauna.kinds[k.kind].tactic == s.tactic : g.fauna.kinds[k.kind].diet == s.diet) { b = &k; break; }
        if (!b && !g.fauna.beasts.empty()) b = &g.fauna.beasts[0];
        if (b && s.walk >= 0) b = walkTest(g, const_cast<Beast&>(*b), s);
        if (b) {
          const BeastKind& kd = g.fauna.kinds[b->kind]; vec3 side{std::cos(b->yaw), 0, -std::sin(b->yaw)}, fw{std::sin(b->yaw), 0, std::cos(b->yaw)};
          vec3 p = b->pos + (s.walk >= 0 ? side * 1.1f : side * .9f + fw * .55f) * s.dist * .5f * kd.size; p.y = std::max(g.planet->height(p.x, p.z), b->pos.y - .3f);
          g.pos = p; vec3 d = b->pos + vec3(0, kd.hipY * .9f, 0) - (p + vec3(0, 1.66f, 0)); g.yaw = std::atan2(-d.x, -d.z); g.pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
          printf("зверь: %s (%s)\n%s", kd.name.c_str(), kd.role.c_str(), kd.traits.c_str());
        }
      }
    }
  }
  if (s.roam > 0 && g.planet) {   // уйти далеко от корабля, шагая, — мир достраивается по пути
    vec3 way = aheadOf(g.shipYaw); vec3 start = g.pos; size_t maxChunks = 0; double t0 = app::time(); Controls none;
    for (float d = 6; d <= s.roam; d += 6) {
      g.pos = start + way * d; g.pos.y = g.planet->height(g.pos.x, g.pos.z); if (g.planet->water) g.pos.y = std::max(g.pos.y, g.planet->waterLevel - 1.45f);
      g.planet->stream(g.pos); if ((int)d % 60 == 0) { g.sys.health = 100; g.update(1 / 30.f, none); }
      std::this_thread::sleep_for(std::chrono::milliseconds(25));   // бегом это 6 м примерно за секунду
      maxChunks = std::max(maxChunks, (size_t)g.planet->loadedChunks());
    }
    int missing = 0; for (int j = -6; j <= 6; j++) for (int i = -6; i <= 6; i++) missing += !g.planet->built(g.pos + vec3(i * Planet::SPAN, 0, j * Planet::SPAN));
    printf("ушли на %.0f м за %.0f с: кусков не больше %zu, сейчас %d, не достроено рядом %d, месторождений %zu, зверей рядом %d\n", s.roam, app::time() - t0, maxChunks, g.planet->loadedChunks(), missing, g.planet->deposits.size(),
           (int)std::count_if(g.fauna.beasts.begin(), g.fauna.beasts.end(), [&](const Beast& b) { return !b.gone && length(b.pos - g.pos) < 300; }));
    g.yaw = g.shipYaw; g.pitch = -.03f; g.vel = vec3(0);
  }
  if (s.scene == "vista" && !g.planet) {   // исполины мира: встать напротив (--tactic — какого вида)
    g.buildSurface(); g.loc = LOC_SURFACE; g.sys.fault[F_LAMP] = false; if (s.tod >= 0) g.dayBase = s.tod;
    g.exitShip(); Controls none; const Planet& P = *g.planet;
    const Planet::Landmark* best = nullptr; float bd = 1e18f;
    int lx = (int)std::floor(P.landing.x / Planet::REGION), lz = (int)std::floor(P.landing.z / Planet::REGION);
    for (int j = lz - 4; j <= lz + 4; j++) for (int i = lx - 4; i <= lx + 4; i++) {
      const Planet::Landmark& m = P.landmark(i, j); if (m.type < 0 || (s.tactic >= 0 && m.type != s.tactic)) continue;
      float d = length(m.p - P.landing); if (d < bd) { bd = d; best = &m; }
    }
    if (best) {
      Planet::Landmark m = *best; float away = m.size * (s.dist > 6.5f ? s.dist : 3.2f); vec3 p = m.p;
      for (int k = 0; k < 32; k++) { float a = m.yaw + k * TAU / 32 * 5; vec3 q = m.p + vec3(std::sin(a), 0, std::cos(a)) * away; float h = P.height(q.x, q.z); if (!P.water || h > P.waterLevel + .5f) { p = {q.x, h, q.z}; if (h > m.p.y - 6) break; } }
      g.planet->stream(p); g.pos = p; g.vel = vec3(0);
      for (int i = 0; i < 4; i++) { g.sys.health = 100; g.update(1 / 30.f, none); }
      aimAt(g, m.p + vec3(0, m.type == Planet::LM_FLOAT ? 0 : m.size * .55f, 0));
      printf("исполин: %s, размер %.0f м, до него %.0f м (%s)\n", Planet::landmarkName(m.type), m.size, length(m.p - g.pos), P.desc.name.c_str());
    } else printf("здесь таких нет\n");
  }
  if (s.weather >= 0 && g.planet) {
    g.planet->forceFront = s.weather; Controls none; g.sys.health = 100; g.update(1 / 30.f, none);
    if (g.planet->wx.storm > .9f) { vec3 f = aheadOf(g.yaw); g.planet->wx.flash = 1; g.planet->wx.bolt = g.pos + f * 190.f + vec3(f.z, 0, -f.x) * 60.f; g.planet->wx.bolt.y = g.planet->height(g.planet->wx.bolt.x, g.planet->wx.bolt.z); }
  }
  g.chase = s.chase;
  if (s.yaw < 1e8f) g.yaw += s.yaw * PI / 180;
  if (s.pitch < 1e8f) g.pitch = s.pitch * PI / 180;
  g.noticeT = 0; g.fade = 0;
}

int main(int argc, char** argv) {
  Shot shot; bool fullscreen = true; int quality = -1; uint32_t seed = 0;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i]; auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (a == "--simtest") return simTest();
    else if (a == "--windowed") fullscreen = false;
    else if (a == "--quality") quality = atoi(next().c_str());
    else if (a == "--seed") seed = (uint32_t)strtoul(next().c_str(), nullptr, 10);
    else if (a == "--shot") shot.file = next();
    else if (a == "--scene") shot.scene = next();
    else if (a == "--frames") shot.frames = std::max(1, atoi(next().c_str()));
    else if (a == "--walk") shot.walk = std::max(0, atoi(next().c_str()));
    else if (a == "--world") shot.world = atoi(next().c_str());
    else if (a == "--roam") shot.roam = (float)atof(next().c_str());
    else if (a == "--run") shot.run = 1;
    else if (a == "--planet") shot.planet = atoi(next().c_str());
    else if (a == "--size") sscanf(next().c_str(), "%dx%d", &shot.w, &shot.h);
    else if (a == "--yaw") shot.yaw = (float)atof(next().c_str());
    else if (a == "--pitch") shot.pitch = (float)atof(next().c_str());
    else if (a == "--body") shot.body = atoi(next().c_str());   // смотреть на N-е небесное тело (0 — самое ближнее)
    else if (a == "--chase") shot.chase = true;
    else if (a == "--tod") shot.tod = (float)atof(next().c_str());
    else if (a == "--dist") shot.dist = (float)atof(next().c_str());
    else if (a == "--no-ui") shot.noUi = true;
    else if (a == "--biome") shot.biome = atoi(next().c_str());
    else if (a == "--diet") shot.diet = atoi(next().c_str());
    else if (a == "--tactic") shot.tactic = atoi(next().c_str());
    else if (a == "--held") shot.held = clampi(atoi(next().c_str()), 0, H_COUNT - 1);
    else if (a == "--weather") shot.weather = (float)atof(next().c_str());
    else if (a == "--sim") shot.sim = (float)atof(next().c_str());
    else if (a == "--record") shot.record = true;
  }
  bool test = !shot.file.empty();
  if (!app::create(test ? shot.w : 1600, test ? shot.h : 900, fullscreen && !test, test, "Дрейф")) { fprintf(stderr, "Не удалось открыть окно\n"); return 1; }
  if (!gpu::init(app::win, !test)) {
#ifdef _WIN32
    MessageBoxW(nullptr, L"Нужна видеокарта с поддержкой Vulkan 1.3 и свежий драйвер.", L"Дрейф", MB_ICONERROR);
#endif
    fprintf(stderr, "Нет подходящей видеокарты (Vulkan 1.3)\n"); return 2;
  }
  rnd::init();
  if (!ui::init(app::win, 1.f, "")) return 3;
  std::string dir = exeDirectory(argv[0]);
  if (!assets::init(dir)) { fprintf(stderr, "Нет папки assets рядом с программой\n");
#ifdef _WIN32
    MessageBoxW(nullptr, L"Рядом с Drift.exe нужна папка assets.", L"Дрейф", MB_ICONERROR);
#endif
    return 4; }

  // одна галактика на всех: стартовая система спроектирована так, чтобы первая цепочка ремонта проходилась
  Game g; g.init(seed ? seed : 7u);
  if (quality >= 0) g.quality = quality;
  if (!test) audio::init();
  Flow flow; bool flowing = shot.scene == "flow";
  if (flowing) g.screen = SCR_PLAY;
  else if (test) stage(g, shot);

  rnd::View* view = rnd::newView(); gpu::Image uiImg;
  Frame frame; int f = 0, curQuality = -1; double last = app::time();
  bool locked = false;
  while (!app::shouldClose() && !g.quit) {
    app::poll();
    if (app::minimized()) { app::waitEvents(.1); last = app::time(); continue; }
    double now = app::time(); float dt = (float)std::min(now - last, .05); last = now;
    if (test) dt = 1 / 30.f;
    bool wantLock = !test && !g.wantsCursor() && !g.pendingLand;
    if (wantLock != locked) { locked = wantLock; app::setCursorLocked(locked); }
    Controls c;
    if (!test) {
      const app::Input& in = app::in;
      if (in.pressed(K_F11)) app::toggleFullscreen();
      c.esc = in.pressed(K_ESC); c.tab = in.pressed(K_TAB); c.map = in.pressed(K_M); c.craft = in.pressed(K_I);
      if (locked) {
        c.mx = (float)in.dx; c.my = (float)in.dy;
        c.move = (in.down(K_W) ? 1.f : 0) - (in.down(K_S) ? 1.f : 0); c.strafe = (in.down(K_D) ? 1.f : 0) - (in.down(K_A) ? 1.f : 0);
        c.vert = (in.down(K_SPACE) ? 1.f : 0) - (in.down(K_LCTRL) ? 1.f : 0);
        c.run = in.down(K_LSHIFT); c.jump = in.pressed(K_SPACE); c.use = in.down(K_E); c.usePressed = in.pressed(K_E);
        c.fire = in.mdown(0); c.firePressed = in.mpressed(0); c.scan = in.pressed(K_F); c.lamp = in.pressed(K_L);
        c.crouch = in.down(K_LCTRL) || in.down(K_C); c.flare = in.pressed(K_G);
        c.look = in.mdown(1); c.jumpDrive = in.pressed(K_J); c.stand = in.pressed(K_Q); c.view = in.pressed(K_V);
        c.eat = in.pressed(K_R); c.drink = in.pressed(K_T); c.heal = in.pressed(K_H);
        c.build = in.pressed(K_B); c.rotate = in.mpressed(1); c.dismantle = in.down(K_X); c.pick = in.mpressed(2); c.undo = in.pressed(K_Z); c.wheel = (float)in.wheel;
        for (int i = 0; i < 6; i++) if (in.pressed(K_1 + i)) c.slot = i + 1;
      }
    }
    VkCommandBuffer cmd = gpu::beginFrame(); int sw, sh; gpu::resized(sw, sh);
    if ((int)uiImg.w != sw || (int)uiImg.h != sh) { gpu::waitIdle(); gpu::destroy(uiImg); uiImg = gpu::image(sw, sh, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT); }
    ui::newFrame();
    ImVec2 sz = ImGui::GetIO().DisplaySize;
    bool landNow = g.pendingLand && f > 0;
    if (flowing) flow.run(g);
    else if (!test) g.update(dt, c);
    else if (shot.record) { autoFight(g, f); g.noticeT = 0; g.fade = 0; }
    else if (f > 0) { Controls none; bool live = (shot.scene == "creature" && shot.walk < 0) || shot.scene == "scan" || shot.scene == "camp" || shot.scene == "home" || shot.scene == "homein" || shot.scene == "ghost"; g.update(live ? 1 / 30.f : 1e-4f, none); if (shot.scene == "warp") g.boostK = 1; g.noticeT = 0; g.fade = 0; }
    else g.update(1e-4f, Controls());
    g.compose(frame, dt);
    if (test && shot.body >= 0 && f == 1 && frame.env.nBodies > 0) {
      vec3 d = frame.env.bodies[std::max(0, frame.env.nBodies - 1 - shot.body)].dir; d = normalize(d);
      g.yaw = std::atan2(-d.x, -d.z); g.pitch = std::asin(clampf(d.y, -1.f, 1.f)) - .08f;
      printf("тел на небе %d, смотрим на вид %d, радиус %.3f\n", frame.env.nBodies, frame.env.bodies[std::max(0, frame.env.nBodies - 1 - shot.body)].kind, frame.env.bodies[std::max(0, frame.env.nBodies - 1 - shot.body)].radius);
    }
    rnd::resize(view, std::max(1, (int)sz.x), std::max(1, (int)sz.y));
    if (curQuality != g.quality) { curQuality = g.quality; rnd::setQuality(view, curQuality); }
    rnd::Overlay ov;
    rnd::render(cmd, view, 0, frame.cam, frame.draws, frame.lights, frame.sun, frame.env, g.time + (test ? f / 30.f : 0), dt, ov, &frame.emitters);
    ImGui::GetBackgroundDrawList()->AddImage(ui::tex(rnd::viewTex(view)), {0, 0}, sz);
    if (!shot.noUi) g.drawUi();
    ui::render(cmd, uiImg, {0, 0, 0, 1});
    gpu::endFrame(uiImg); meshes::nextFrame();
    // посадка — после кадра с заставкой: генерация занимает несколько секунд
    if (landNow) { g.pendingLand = false; g.enterAtmosphere(); last = app::time(); }
    if (g.pendingAction) { g.runPending(); last = app::time(); }
    f++;
    if (flowing && !flow.done && f < 900) continue;
    if (test && shot.record && f > 2) { gpu::waitIdle(); char n[32]; snprintf(n, sizeof n, "_%03d.png", f - 3); saveShot(uiImg, shot.file + n); }
    if (test && f >= (flowing ? 0 : shot.frames)) { gpu::waitIdle(); saveShot(uiImg, shot.file); break; }
  }
  if (!test && g.screen == SCR_PLAY) g.save();
  gpu::waitIdle(); gpu::savePipelineCache();
  audio::shutdown();
  return flow.errors ? 5 : 0;
}
