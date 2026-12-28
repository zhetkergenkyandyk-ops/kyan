// Добавленные постройки: всё задано таблицей — из чего сложены, что делают и сколько стоят.
#pragma once
#include "build.h"

enum Fn { FN_NONE, FN_MAKE, FN_WATER, FN_AMMO, FN_SOLAR, FN_WIND, FN_STEADY, FN_BATTERY, FN_LIGHT, FN_WARD, FN_THORN, FN_TURRET,
          FN_HEAL, FN_REST, FN_COOK, FN_O2, FN_REPAIR, FN_FUEL, FN_COMFORT, FN_HEAT, FN_COOL };
enum Shape { SH_SOLID, SH_EDGE, SH_FLOOR, SH_OPEN, SH_ROOF, SH_HANG };   // устройство, стена на краю, пол, украшение без столкновений, крыша (клеткой выше стен), навеска на стену
enum AmmoKind { AM_NAILS, AM_SHELLS, AM_FLARES, AM_MEDKIT };
enum Mat { M_HULL, M_FRAME, M_WOOD, M_WOODDARK, M_STONE, M_METAL, M_GLASS, M_SOIL, M_LEAF, M_STRAW, M_CLOTH, M_BLANKET, M_SOLAR, M_ACCENT,
           M_LAMP, M_FIRE, M_WATER, M_BERRY, M_COPPER, M_DARK,
           M_BLOCK, M_FLAG, M_BRICK, M_CONCRETE, M_PLASTER, M_DECK, M_SHINGLE, M_TILE, M_THATCH, M_SHEET, M_TERRA, M_BONE, M_COUNT };
// сложный вид: рисует arch.cpp, а куски таблицы остаются только для столкновений
enum Look { LK_NONE, LK_GABLE_SHINGLE, LK_GABLE_TILE, LK_GABLE_THATCH, LK_SHED_SHINGLE, LK_SHED_SHEET, LK_SHED_TILE, LK_FLATROOF, LK_LOGS, LK_TIMBER, LK_TIMBER_WIN,
            LK_STAIR_WOOD, LK_STAIR_STONE, LK_HEARTH, LK_SHELF, LK_CHANDELIER, LK_CHAIR, LK_CHEST, LK_LANTERN, LK_STREETLAMP, LK_POTPLANT, LK_CRATES };
// кусок: 'b' брус, 'c' столб (цилиндр по высоте), 'n' конус, 's' шар, 'r' ротор (крутится), 'g' турель (водит стволом), 'd' дверное полотно
struct PartDef { char kind; int mat; vec3 at, size; float tilt = 0; };   // tilt — наклон вокруг X
struct BuildExtra {
  const char* name; Cost need[3]; float power; int cat, shape, fn, arg; float value;
  std::vector<PartDef> parts; int look = LK_NONE;
};
const BuildExtra& buildExtra(int i);             // i = 0 .. MD_EXTRA-1
const BuildExtra* extraOf(int type);             // nullptr — старый модуль
int moduleFn(int type, int* arg = nullptr, float* value = nullptr);
constexpr int BUILD_CATS = 6;
const char* buildCatName(int c);
int moduleCat(int type);
std::vector<int> modulesIn(int cat);
