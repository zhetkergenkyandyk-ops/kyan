// Растительность: трава плитками (одна сетка на много мест — инстансинг, прореживание вдаль)
// и процедурные деревья (лиственное, ель, берёза) с тремя уровнями детализации.
// Текстуры листвы и коры рисуются здесь же, в коде (без файлов), мипы листвы сохраняют плотность.
#pragma once
#include "../render/mesh.h"

namespace veg {
constexpr float TILE = 2.f;        // сторона плитки травы, м
constexpr uint32_t BLADE_IDX = 15; // индексов на травинку (5 треугольников); головка цветка — столько же

struct GrassParams {
  float density = 60, height = .35f, heightRand = .4f, width = .045f, dryAmount = .2f, colorRand = .18f, flowers = 0;
  vec3 base{.05f, .12f, .02f}, tip{.25f, .42f, .08f}, dry{.45f, .38f, .16f}, flower{.9f, .85f, .95f};   // линейные цвета
  int seed = 1;
};
// плитка TILE×TILE с центром в нуле; травинки в случайном порядке: первые k·BLADE_IDX индексов — равномерно прореженная трава
MeshData grassTile(const GrassParams& p, int variant);

enum TreeType { DECIDUOUS = 0, CONIFER = 1, BIRCH = 2 };
struct TreeParams {
  int type = DECIDUOUS, seed = 1;
  float height = 7, trunk = .2f, crown = 1, leafSize = 1, leafDensity = 1;
  vec3 bark{.32f, .25f, .19f}, leaf{.16f, .32f, .06f}, leaf2{.3f, .42f, .08f};   // линейные цвета
};
// lod 0..2: дальше — меньше веток и граней, листва — реже, но карточки крупнее (силуэт тот же)
void tree(const TreeParams& p, int lod, MeshData& wood, MeshData& leaves);

uint32_t leafTexture(int type);    // кисть листьев / лапа ели (альфа), создаётся один раз
uint32_t barkTexture(int type);    // кора (повторяющаяся), белая у берёзы
uint32_t barkNormal(int type);     // карта нормалей коры
}
