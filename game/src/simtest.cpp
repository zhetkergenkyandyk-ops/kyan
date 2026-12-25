// --simtest: проверка логики без видеокарты — стартовая система проходима, ремонт работает, долгая игра не ломает числа.
#include "gait.h"
#include "galaxy.h"
#include "systems.h"
#include <cmath>
#include <cstdio>

static const float GAIT_NET[gait::NW] = {
#include "gait_weights.inc"
};

static int fails = 0;
#define CHECK(c, what) do { if (!(c)) { printf("ОШИБКА: %s\n", what); fails++; } } while (0)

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
  float worst = 0; for (const PlanetDesc& a : s.planets) for (const PlanetDesc& b : s.planets) worst = std::max(worst, y.travelFuel(std::fabs(a.orbitAU - b.orbitAU), false));
  printf("Самый дорогой перелёт без суперскорости: %.0f топлива (на старте 55, бак 100)\n", worst);
  CHECK(worst < 55, "на старте должно хватать на любой обычный перелёт");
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
  printf(fails ? "ИТОГ: ошибок %d\n" : "ИТОГ: всё в порядке\n", fails);
  return fails ? 1 : 0;
}
