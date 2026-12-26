// Галактика: звёзды по клеткам, системы и физика планет (температура, воздух, вода, почва, ресурсы, жизнь).
#pragma once
#include "base.h"
#include <array>

enum Res { R_IRON, R_COPPER, R_SILICON, R_TUNGSTEN, R_TITANIUM, R_ICE, R_DEUTERIUM, R_CARBON, R_POLYMER, R_LEAD, R_URANIUM, R_BIOMASS, R_WOOD, R_FIBER, R_BERRY, R_HERB, R_HIDE, R_BONE, R_GLAND, R_COUNT };
const char* resName(int r);
vec3 resColor(int r);

enum Biome { B_FOREST, B_DESERT, B_ICE, B_VOLCANIC, B_TOXIC, B_BARREN, B_OCEAN, B_STEPPE, B_GAS };
const char* biomeName(int b);
struct PlanetDesc;
const char* reliefName(int r);
const char* themeName(int t);

struct Soil { std::string name; float ph = 7, organic = 0, minerals = .5f, moisture = 0; };

struct PlanetDesc {
  uint32_t seed = 1; std::string name; int biome = B_BARREN;
  float orbitAU = 1, radiusE = 1, massE = 1, gravity = 9.81f;
  float tempC = 0, pressure = 0;                       // бар
  float o2 = 0, co2 = 0, n2 = 0, ch4 = 0, toxin = 0;   // доли
  float humidity = 0, water = 0, volcanism = 0, radiation = .1f, wind = 3, windDir = 0, dayHours = 24;
  Soil soil;
  float life = 0;                                      // 0 — мёртвая, 1 — буйная
  float vegetation = 0, herbivores = 0, predators = 0; // биомасса по модели экосистемы
  std::array<float, R_COUNT> res{};                    // обилие 0..1
  bool rings = false;
  int relief = 0, theme = 0;                           // особый рельеф и особый растительный мир поверх биома
  vec3 colA{.5f, .45f, .4f}, colB{.25f, .22f, .2f};    // для вида из космоса
  float danger = 0;
  bool landable() const { return biome != B_GAS; }
  bool breathable() const { return o2 > .12f && toxin < .005f && pressure > .5f && pressure < 2.5f && co2 < .03f; }
};

struct SystemDesc {
  int gx = 0, gy = 0; uint32_t seed = 1; std::string name, starClass;
  vec3 starColor{1, .95f, .88f}; float lum = 1;
  float starSize = 1;                                   // видимый размер: у гиганта большой, у белого карлика крошечный
  vec3 compColor{1, .5f, .3f}; float compSize = 0;      // второе солнце (0 — звезда одиночная)
  std::vector<PlanetDesc> planets;
  float distLy = 0, danger = 0;
  float nebula = 0; vec3 nebulaColor{.4f, .2f, .6f}; float galaxyRot = 0;
};

namespace galaxy {
extern uint32_t seed;
bool hasStar(int gx, int gy);
vec2 starPos(int gx, int gy);                 // световые годы
SystemDesc system(int gx, int gy);
float distance(int ax, int ay, int bx, int by);
std::vector<std::pair<int, int>> neighbours(int gx, int gy, float range);
void findStart(int& gx, int& gy);
}
