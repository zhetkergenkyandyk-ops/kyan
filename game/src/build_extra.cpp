// Добавленные постройки. Координаты кусков — от середины клетки (4×3×4 м), y — от пола.
// У стен (SH_EDGE): x — вдоль края, z — наружу от него.
#include "build_extra.h"
#include <algorithm>

namespace {
constexpr int Fe = R_IRON, Cu = R_COPPER, Si = R_SILICON, W = R_TUNGSTEN, Ti = R_TITANIUM, Ic = R_ICE, De = R_DEUTERIUM, C = R_CARBON, Po = R_POLYMER,
  Pb = R_LEAD, U = R_URANIUM, Me = R_BIOMASS, Wd = R_WOOD, Fi = R_FIBER, Be = R_BERRY, He = R_HERB, Hi = R_HIDE, Bo = R_BONE, Gl = R_GLAND;
enum { HOUSE, ENERGY, MINE, FARM, GUARD, COMFORT };

using Parts = std::vector<PartDef>;
PartDef box(int m, float x, float y, float z, float sx, float sy, float sz, float tilt = 0) { return {'b', m, {x, y, z}, {sx, sy, sz}, tilt}; }
PartDef cyl(int m, float x, float y, float z, float d, float h) { return {'c', m, {x, y, z}, {d, h, d}, 0}; }
PartDef cone(int m, float x, float y, float z, float d, float h) { return {'n', m, {x, y, z}, {d, h, d}, 0}; }
PartDef ball(int m, float x, float y, float z, float d) { return {'s', m, {x, y, z}, {d, d, d}, 0}; }
PartDef rotor(int m, float x, float y, float z, float len) { return {'r', m, {x, y, z}, {len, .14f, .1f}, 0}; }
PartDef leaf_(int m, float y, float w, float h) { return {'d', m, {0, y, 0}, {w, h, .09f}, 0}; }   // дверь: петля слева
PartDef gun(int m, float x, float y, float z, float len) { return {'g', m, {x, y, z}, {.16f, .16f, len}, 0}; }

Parts floorSlab(int top, int rim) { return {box(top, 0, -.12f, 0, 3.9f, .24f, 3.9f), box(rim, 0, .005f, 1.93f, 3.9f, .03f, .1f), box(rim, 0, .005f, -1.93f, 3.9f, .03f, .1f), box(rim, 1.93f, .005f, 0, .1f, .03f, 3.9f), box(rim, -1.93f, .005f, 0, .1f, .03f, 3.9f)}; }
Parts solidWall(int m, int trim, float h) { return {box(m, 0, h * .5f, 0, 4, h, .22f), box(trim, 0, h + .04f, 0, 4, .1f, .28f), box(trim, -1.9f, h * .5f, 0, .2f, h, .28f), box(trim, 1.9f, h * .5f, 0, .2f, h, .28f)}; }
Parts holeWall(int m, int trim, int fill) {   // стена с проёмом или стеклом
  Parts p = {box(m, -1.4f, 1.38f, 0, 1.2f, 2.76f, .2f), box(m, 1.4f, 1.38f, 0, 1.2f, 2.76f, .2f), box(m, 0, 2.55f, 0, 1.6f, .42f, .2f), box(trim, -.82f, 1.17f, 0, .12f, 2.34f, .28f), box(trim, .82f, 1.17f, 0, .12f, 2.34f, .28f), box(trim, 0, 2.38f, 0, 1.9f, .13f, .3f)};
  if (fill >= 0) { p.push_back(box(m, 0, .45f, 0, 1.6f, .9f, .2f)); p.push_back(box(fill, 0, 1.6f, 0, 1.54f, 1.42f, .05f)); p.push_back(box(trim, 0, .93f, 0, 1.8f, .07f, .36f)); }
  return p;
}
Parts doorWall(int m, int trim, int door) { Parts p = holeWall(m, trim, -1); p.push_back(leaf_(door, .02f, 1.5f, 2.28f)); return p; }
// ступеньки для столкновений: крыша со скатом и лестница
Parts gableHit() { Parts p; for (int i = 0; i < 6; i++) for (int s = -1; s <= 1; s += 2) { float x = .2f + i * .4f; p.push_back(box(M_WOOD, s * x, 1.45f - x * .78f - .1f, 0, .4f, .3f, 4)); } return p; }
Parts shedHit() { Parts p; for (int i = 0; i < 11; i++) { float x = -2.2f + i * .4f; p.push_back(box(M_WOOD, x, .55f + x * .45f, 0, .4f, .22f, 4)); } return p; }
Parts stairHit() { Parts p; for (int i = 0; i < 12; i++) p.push_back(box(M_WOOD, 0, (i + 1) * .125f, -2 + (i + .5f) / 3, 1.6f, (i + 1) * .25f, .34f)); return p; }
Parts drill(int body, int head) {   // буровая: ноги, бур, бункер
  return {box(M_FRAME, -.8f, .7f, -.8f, .14f, 1.4f, .14f), box(M_FRAME, .8f, .7f, -.8f, .14f, 1.4f, .14f), box(M_FRAME, -.8f, .7f, .8f, .14f, 1.4f, .14f), box(M_FRAME, .8f, .7f, .8f, .14f, 1.4f, .14f),
          box(body, 0, 1.6f, 0, 1.9f, .5f, 1.9f), cyl(M_METAL, 0, 1.0f, 0, .3f, .9f), cone(head, 0, .28f, 0, .55f, .55f), rotor(M_METAL, 0, 1.95f, 0, 1.3f), box(head, 1.15f, .35f, 0, .55f, .7f, 1.0f)};
}
Parts kiln(int body, int glow) { return {cyl(body, 0, .65f, 0, 1.5f, 1.3f), cone(body, 0, 1.55f, 0, 1.6f, .6f), cyl(M_FRAME, .35f, 2.1f, 0, .34f, .9f), box(glow, 0, .55f, .74f, .5f, .4f, .06f), box(M_FRAME, -1.0f, .3f, 0, .55f, .6f, .9f)}; }
Parts bedPlot(int crop, float h) {   // грядка с рядами растений
  Parts p = {box(M_SOIL, 0, .12f, 0, 2.8f, .24f, 2.4f), box(M_WOOD, 0, .16f, 1.24f, 2.9f, .32f, .1f), box(M_WOOD, 0, .16f, -1.24f, 2.9f, .32f, .1f)};
  for (int i = 0; i < 9; i++) p.push_back(cone(crop, -.9f + (i % 3) * .9f, .24f + h * .5f, -.7f + (i / 3) * .7f, .36f, h));
  return p;
}
Parts bench_(int top) { return {box(M_WOODDARK, -.8f, .25f, 0, .14f, .5f, .5f), box(M_WOODDARK, .8f, .25f, 0, .14f, .5f, .5f), box(top, 0, .53f, 0, 2.0f, .09f, .6f)}; }
Parts panels(int n, float h) {
  Parts p;
  for (int i = 0; i < n; i++) { float x = (i - (n - 1) * .5f) * 1.25f; p.push_back(cyl(M_FRAME, x, h * .5f, 0, .14f, h)); p.push_back(box(M_SOLAR, x, h + .06f, 0, 1.15f, .07f, 2.2f, -.45f)); }
  return p;
}
Parts turret(int body, float barrel) { return {cyl(M_FRAME, 0, .55f, 0, .5f, 1.1f), box(M_FRAME, 0, .08f, 0, 1.4f, .16f, 1.4f), box(body, 0, 1.28f, 0, .65f, .4f, .65f), gun(M_DARK, 0, 1.32f, 0, barrel), box(M_LAMP, 0, 1.54f, 0, .12f, .12f, .12f)}; }

const std::vector<BuildExtra>& table() {
  static const std::vector<BuildExtra> t = {
    // ---------------- дом ----------------
    {"Каменный пол", {{Si, 2}}, 0, HOUSE, SH_FLOOR, FN_NONE, 0, 0, floorSlab(M_STONE, M_STONE)},
    {"Дощатый пол", {{Wd, 3}}, 0, HOUSE, SH_FLOOR, FN_NONE, 0, 0, floorSlab(M_WOOD, M_WOODDARK)},
    {"Металлический пол", {{Fe, 2}}, 0, HOUSE, SH_FLOOR, FN_NONE, 0, 0, floorSlab(M_METAL, M_FRAME)},
    {"Каменная стена", {{Si, 3}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, solidWall(M_STONE, M_STONE, 2.67f)},
    {"Стальная стена", {{Fe, 3}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, solidWall(M_HULL, M_FRAME, 2.67f)},
    {"Стена с окном", {{Wd, 3}, {Si, 1}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, holeWall(M_WOOD, M_WOODDARK, M_GLASS)},
    {"Стеклянная стена", {{Si, 3}, {Fe, 1}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, {box(M_GLASS, 0, 1.3f, 0, 3.8f, 2.5f, .08f), box(M_FRAME, 0, 2.6f, 0, 4, .12f, .2f), box(M_FRAME, -1.94f, 1.3f, 0, .12f, 2.6f, .2f), box(M_FRAME, 1.94f, 1.3f, 0, .12f, 2.6f, .2f), box(M_FRAME, 0, .06f, 0, 4, .12f, .2f)}},
    {"Дверной проём", {{Wd, 2}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, holeWall(M_WOOD, M_WOODDARK, -1)},
    {"Парапет", {{Si, 1}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, solidWall(M_STONE, M_FRAME, 1.0f)},
    {"Перила", {{Fe, 1}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, {box(M_FRAME, 0, 1.05f, 0, 4, .09f, .09f), box(M_FRAME, 0, .6f, 0, 4, .06f, .06f), box(M_FRAME, -1.9f, .52f, 0, .09f, 1.05f, .09f), box(M_FRAME, 0, .52f, 0, .09f, 1.05f, .09f), box(M_FRAME, 1.9f, .52f, 0, .09f, 1.05f, .09f)}},
    {"Колонна", {{Si, 2}}, 0, HOUSE, SH_SOLID, FN_NONE, 0, 0, {box(M_STONE, 0, .15f, 0, 1.0f, .3f, 1.0f), cyl(M_STONE, 0, 1.45f, 0, .62f, 2.3f), box(M_STONE, 0, 2.75f, 0, 1.0f, .3f, 1.0f)}},
    {"Лестница", {{Wd, 6}}, 0, HOUSE, SH_SOLID, FN_NONE, 0, 0, stairHit(), LK_STAIR_WOOD},
    {"Навес", {{Wd, 6}, {Fi, 4}}, 0, HOUSE, SH_SOLID, FN_NONE, 0, 0, {cyl(M_WOODDARK, -1.7f, 1.35f, -1.7f, .2f, 2.7f), cyl(M_WOODDARK, 1.7f, 1.35f, -1.7f, .2f, 2.7f), cyl(M_WOODDARK, -1.7f, 1.35f, 1.7f, .2f, 2.7f), cyl(M_WOODDARK, 1.7f, 1.35f, 1.7f, .2f, 2.7f), box(M_STRAW, 0, 2.8f, 0, 4.1f, .2f, 4.1f)}},

    // ---------------- энергия ----------------
    {"Ветряк", {{Fe, 4}, {Cu, 2}}, 1.6f, ENERGY, SH_SOLID, FN_WIND, 0, 0, {cyl(M_HULL, 0, 2.2f, 0, .3f, 4.4f), box(M_HULL, 0, 4.5f, .15f, .5f, .45f, .9f), rotor(M_HULL, 0, 4.5f, .68f, 3.4f)}},
    {"Солнечная ферма", {{Si, 6}, {Cu, 3}}, 4.2f, ENERGY, SH_SOLID, FN_SOLAR, 0, 0, panels(3, 1.3f)},
    {"Биогенератор", {{Fe, 4}, {Cu, 2}, {Me, 3}}, 1.1f, ENERGY, SH_SOLID, FN_STEADY, 0, 0, {cyl(M_METAL, -.4f, .65f, 0, 1.2f, 1.3f), box(M_HULL, .75f, .5f, 0, .8f, 1.0f, 1.1f), cyl(M_LEAF, -.4f, 1.42f, 0, .9f, .24f), box(M_LAMP, .75f, .8f, .57f, .3f, .14f, .03f)}},
    {"Геотермальный насос", {{Fe, 8}, {Ti, 2}, {Cu, 3}}, 3.0f, ENERGY, SH_SOLID, FN_STEADY, 0, 0, {cyl(M_FRAME, 0, .3f, 0, 2.6f, .6f), cyl(M_HULL, 0, 1.3f, 0, 1.3f, 1.6f), cone(M_HULL, 0, 2.45f, 0, 1.4f, .7f), cyl(M_COPPER, 1.0f, 1.0f, 0, .24f, 2.0f), cyl(M_COPPER, -1.0f, 1.0f, 0, .24f, 2.0f), box(M_ACCENT, 0, 1.3f, .67f, .5f, .5f, .04f)}},
    {"Малый реактор", {{U, 2}, {Pb, 4}, {Ti, 3}}, 8.0f, ENERGY, SH_SOLID, FN_STEADY, 0, 0, {cyl(M_FRAME, 0, .2f, 0, 2.8f, .4f), ball(M_HULL, 0, 1.4f, 0, 2.0f), cyl(M_LAMP, 0, 1.4f, 0, 2.06f, .14f), cyl(M_METAL, 1.25f, 1.1f, 1.25f, .4f, 2.2f), cyl(M_METAL, -1.25f, 1.1f, -1.25f, .4f, 2.2f)}},
    {"Аккумуляторная", {{Cu, 4}, {Pb, 2}}, 0, ENERGY, SH_SOLID, FN_BATTERY, 0, 150, {box(M_HULL, -.7f, .6f, 0, 1.1f, 1.2f, 1.6f), box(M_HULL, .7f, .6f, 0, 1.1f, 1.2f, 1.6f), box(M_ACCENT, -.7f, 1.24f, 0, .9f, .08f, 1.4f), box(M_ACCENT, .7f, 1.24f, 0, .9f, .08f, 1.4f)}},
    {"Большой накопитель", {{Cu, 8}, {Pb, 4}, {Si, 4}}, 0, ENERGY, SH_SOLID, FN_BATTERY, 0, 420, {cyl(M_HULL, -.8f, 1.1f, -.8f, 1.2f, 2.2f), cyl(M_HULL, .8f, 1.1f, -.8f, 1.2f, 2.2f), cyl(M_HULL, -.8f, 1.1f, .8f, 1.2f, 2.2f), cyl(M_HULL, .8f, 1.1f, .8f, 1.2f, 2.2f), box(M_COPPER, 0, 2.3f, 0, 2.4f, .12f, 2.4f)}},

    // ---------------- добыча и переработка ----------------
    {"Буровая: железо", {{Fe, 6}, {Si, 2}}, -.8f, MINE, SH_SOLID, FN_MAKE, Fe, 4.0f, drill(M_HULL, M_METAL)},
    {"Буровая: медь", {{Fe, 5}, {Cu, 2}}, -.8f, MINE, SH_SOLID, FN_MAKE, Cu, 2.4f, drill(M_HULL, M_COPPER)},
    {"Песчаное сито: кремний", {{Fe, 4}, {Fi, 4}}, -.5f, MINE, SH_SOLID, FN_MAKE, Si, 2.4f, {box(M_FRAME, -1.0f, .5f, 0, .14f, 1.0f, 1.6f), box(M_FRAME, 1.0f, .5f, 0, .14f, 1.0f, 1.6f), box(M_METAL, 0, 1.05f, 0, 2.2f, .14f, 1.6f, .2f), cone(M_SOIL, 0, .35f, .2f, 1.4f, .7f), rotor(M_FRAME, 0, 1.4f, 0, 1.4f)}},
    {"Буровая: титан", {{Fe, 8}, {Ti, 2}, {Cu, 2}}, -1.3f, MINE, SH_SOLID, FN_MAKE, Ti, 1.2f, drill(M_METAL, M_HULL)},
    {"Глубинный бур: вольфрам", {{Ti, 6}, {Cu, 4}, {Si, 4}}, -2.0f, MINE, SH_SOLID, FN_MAKE, W, .7f, drill(M_DARK, M_FRAME)},
    {"Буровая: свинец", {{Fe, 7}, {Cu, 3}}, -1.0f, MINE, SH_SOLID, FN_MAKE, Pb, 1.2f, drill(M_FRAME, M_DARK)},
    {"Ледорез", {{Fe, 4}, {Cu, 2}}, -.6f, MINE, SH_SOLID, FN_MAKE, Ic, 3.0f, drill(M_HULL, M_GLASS)},
    {"Углежоговая печь", {{Si, 4}, {Fe, 2}}, 0, MINE, SH_SOLID, FN_MAKE, C, 2.5f, kiln(M_STONE, M_FIRE)},
    {"Полимерный пресс", {{Fe, 6}, {Cu, 2}, {C, 2}}, -.8f, MINE, SH_SOLID, FN_MAKE, Po, 2.0f, {box(M_FRAME, 0, .25f, 0, 2.2f, .5f, 1.6f), cyl(M_FRAME, -.9f, 1.3f, 0, .16f, 1.6f), cyl(M_FRAME, .9f, 1.3f, 0, .16f, 1.6f), box(M_HULL, 0, 1.6f, 0, 2.0f, .5f, 1.4f), cyl(M_METAL, 0, 1.0f, 0, .5f, .7f), box(M_ACCENT, 0, 1.6f, .72f, .6f, .2f, .03f)}},
    {"Сепаратор дейтерия", {{Ti, 3}, {Cu, 4}, {Ic, 5}}, -1.6f, MINE, SH_SOLID, FN_MAKE, De, .5f, {cyl(M_HULL, -.7f, 1.2f, 0, .9f, 2.4f), cyl(M_HULL, .7f, 1.2f, 0, .9f, 2.4f), box(M_COPPER, 0, 1.9f, 0, 1.0f, .18f, .18f), box(M_COPPER, 0, .7f, 0, 1.0f, .18f, .18f), ball(M_WATER, -.7f, 2.6f, 0, .8f), ball(M_WATER, .7f, 2.6f, 0, .8f)}},
    {"Урановая центрифуга", {{Ti, 6}, {Pb, 6}, {Cu, 6}}, -3.0f, MINE, SH_SOLID, FN_MAKE, U, .25f, {cyl(M_FRAME, 0, .3f, 0, 2.4f, .6f), cyl(M_DARK, 0, 1.3f, 0, 1.4f, 1.4f), cyl(M_LEAF, 0, 2.1f, 0, 1.5f, .2f), rotor(M_METAL, 0, 2.35f, 0, 2.0f)}},

    // ---------------- ферма и вода ----------------
    {"Ягодный куст в кадке", {{Wd, 3}, {Be, 3}}, 0, FARM, SH_SOLID, FN_MAKE, Be, 1.5f, {cyl(M_WOOD, 0, .35f, 0, 1.3f, .7f), ball(M_LEAF, 0, 1.05f, 0, 1.3f), ball(M_BERRY, .45f, 1.25f, .35f, .2f), ball(M_BERRY, -.4f, 1.1f, .45f, .2f), ball(M_BERRY, .1f, 1.6f, -.25f, .2f)}},
    {"Аптекарская грядка", {{Wd, 3}, {He, 3}}, 0, FARM, SH_SOLID, FN_MAKE, He, 1.5f, bedPlot(M_LEAF, .45f)},
    {"Волокнистое поле", {{Wd, 2}, {Fi, 4}}, 0, FARM, SH_SOLID, FN_MAKE, Fi, 2.5f, bedPlot(M_STRAW, 1.0f)},
    {"Питомник деревьев", {{Si, 2}, {Wd, 4}, {Ic, 2}}, 0, FARM, SH_SOLID, FN_MAKE, Wd, 2.0f, {box(M_SOIL, 0, .15f, 0, 3.0f, .3f, 3.0f), cyl(M_WOODDARK, -.8f, .9f, -.6f, .22f, 1.4f), ball(M_LEAF, -.8f, 1.9f, -.6f, 1.1f), cyl(M_WOODDARK, .9f, .7f, .5f, .18f, 1.0f), ball(M_LEAF, .9f, 1.45f, .5f, .8f), cyl(M_WOODDARK, -.2f, .5f, .9f, .12f, .6f), ball(M_LEAF, -.2f, 1.0f, .9f, .5f)}},
    {"Звероферма", {{Wd, 10}, {Fi, 6}, {Be, 4}}, 0, FARM, SH_SOLID, FN_MAKE, Me, .8f, {box(M_WOOD, 0, .55f, 1.6f, 3.4f, .12f, .12f), box(M_WOOD, 0, .55f, -1.6f, 3.4f, .12f, .12f), box(M_WOOD, 1.65f, .55f, 0, .12f, .12f, 3.2f), box(M_WOOD, -1.65f, .55f, 0, .12f, .12f, 3.2f), box(M_STRAW, -.8f, .1f, -.8f, 1.4f, .2f, 1.4f), ball(M_CLOTH, .4f, .45f, .3f, .7f), ball(M_CLOTH, .72f, .72f, .52f, .36f), ball(M_BLANKET, -.6f, .4f, .6f, .6f)}},
    {"Улей", {{Wd, 4}, {He, 2}}, 0, FARM, SH_SOLID, FN_MAKE, Be, 2.2f, {cyl(M_WOODDARK, 0, .4f, 0, .2f, .8f), box(M_STRAW, 0, 1.05f, 0, 1.0f, .5f, 1.0f), box(M_STRAW, 0, 1.55f, 0, .85f, .45f, .85f), cone(M_WOOD, 0, 2.05f, 0, 1.2f, .55f)}},
    {"Дождевая бочка", {{Wd, 5}}, 0, FARM, SH_SOLID, FN_WATER, 0, .8f, {cyl(M_WOOD, 0, .6f, 0, 1.2f, 1.2f), cyl(M_FRAME, 0, .25f, 0, 1.26f, .08f), cyl(M_FRAME, 0, .95f, 0, 1.26f, .08f), cyl(M_WATER, 0, 1.21f, 0, 1.05f, .03f)}},
    {"Водонапорная башня", {{Fe, 6}, {Po, 3}}, -.4f, FARM, SH_SOLID, FN_WATER, 0, 2.5f, {cyl(M_FRAME, -.7f, 1.2f, -.7f, .16f, 2.4f), cyl(M_FRAME, .7f, 1.2f, -.7f, .16f, 2.4f), cyl(M_FRAME, -.7f, 1.2f, .7f, .16f, 2.4f), cyl(M_FRAME, .7f, 1.2f, .7f, .16f, 2.4f), cyl(M_HULL, 0, 3.1f, 0, 2.2f, 1.4f), cone(M_HULL, 0, 4.1f, 0, 2.3f, .6f)}},
    {"Садок для улова", {{Wd, 4}, {Fi, 6}}, 0, FARM, SH_SOLID, FN_MAKE, Me, .6f, {box(M_WOOD, 0, .15f, 0, 2.4f, .3f, 1.6f), box(M_WATER, 0, .31f, 0, 2.1f, .03f, 1.3f), cyl(M_WOODDARK, -1.1f, .6f, -.7f, .1f, 1.2f), cyl(M_WOODDARK, 1.1f, .6f, -.7f, .1f, 1.2f), box(M_CLOTH, 0, 1.15f, -.7f, 2.3f, .08f, .08f)}},
    {"Чан для желёз", {{Fe, 4}, {Po, 2}, {Me, 3}}, -.7f, FARM, SH_SOLID, FN_MAKE, Gl, .35f, {cyl(M_METAL, 0, .6f, 0, 1.4f, 1.2f), cyl(M_LEAF, 0, 1.22f, 0, 1.25f, .04f), cyl(M_COPPER, .9f, .9f, 0, .18f, 1.8f), box(M_COPPER, .5f, 1.75f, 0, .9f, .16f, .16f)}},

    // ---------------- защита ----------------
    {"Каменные шипы", {{Si, 3}}, 0, GUARD, SH_EDGE, FN_THORN, 0, 0, {box(M_STONE, 0, .25f, 0, 4, .5f, .4f), cone(M_STONE, -1.5f, .9f, 0, .35f, .8f), cone(M_STONE, -.75f, .9f, 0, .35f, .8f), cone(M_STONE, 0, .9f, 0, .35f, .8f), cone(M_STONE, .75f, .9f, 0, .35f, .8f), cone(M_STONE, 1.5f, .9f, 0, .35f, .8f)}},
    {"Электроизгородь", {{Fe, 2}, {Cu, 2}}, -.25f, GUARD, SH_EDGE, FN_THORN, 0, 0, {cyl(M_FRAME, -1.9f, .9f, 0, .14f, 1.8f), cyl(M_FRAME, 0, .9f, 0, .14f, 1.8f), cyl(M_FRAME, 1.9f, .9f, 0, .14f, 1.8f), box(M_COPPER, 0, .55f, 0, 3.9f, .04f, .04f), box(M_COPPER, 0, 1.05f, 0, 3.9f, .04f, .04f), box(M_COPPER, 0, 1.55f, 0, 3.9f, .04f, .04f), box(M_LAMP, 0, 1.85f, 0, .14f, .1f, .14f)}},
    {"Баррикада", {{Wd, 4}, {Fe, 1}}, 0, GUARD, SH_EDGE, FN_NONE, 0, 0, {box(M_WOOD, -1.0f, .5f, 0, 1.8f, 1.0f, .5f), box(M_WOODDARK, 1.0f, .7f, 0, 1.8f, 1.4f, .5f), box(M_FRAME, 0, 1.1f, 0, 3.9f, .1f, .55f)}},
    {"Гвоздевая турель", {{Fe, 6}, {Cu, 3}, {Si, 2}}, -.8f, GUARD, SH_SOLID, FN_TURRET, 0, 9, turret(M_HULL, 1.1f)},
    {"Тяжёлая турель", {{Ti, 6}, {Cu, 4}, {W, 1}}, -1.8f, GUARD, SH_SOLID, FN_TURRET, 0, 28, turret(M_METAL, 1.6f)},
    {"Пугало", {{Wd, 3}, {Fi, 3}}, 0, GUARD, SH_SOLID, FN_WARD, 0, 0, {cyl(M_WOODDARK, 0, 1.0f, 0, .16f, 2.0f), box(M_WOODDARK, 0, 1.55f, 0, 1.5f, .12f, .12f), box(M_CLOTH, 0, 1.3f, 0, .6f, .8f, .3f), ball(M_STRAW, 0, 2.15f, 0, .46f), cone(M_BLANKET, 0, 2.55f, 0, .7f, .35f)}},
    {"Прожекторная мачта", {{Fe, 4}, {Cu, 3}, {Si, 3}}, -.6f, GUARD, SH_SOLID, FN_LIGHT, 0, 0, {cyl(M_FRAME, 0, 2.5f, 0, .22f, 5.0f), box(M_FRAME, 0, 5.0f, 0, 1.4f, .1f, .1f), box(M_LAMP, -.55f, 5.12f, 0, .4f, .24f, .3f), box(M_LAMP, .55f, 5.12f, 0, .4f, .24f, .3f)}},
    {"Дозорная вышка", {{Wd, 14}, {Fe, 2}}, 0, GUARD, SH_SOLID, FN_NONE, 0, 0, [] { Parts p; for (int i = 0; i < 10; i++) p.push_back(box(M_WOOD, -1.3f, (i + 1) * .15f, -1.8f + i * .36f, 1.0f, (i + 1) * .3f, .38f)); p.push_back(box(M_WOOD, .5f, 2.9f, .9f, 2.6f, .2f, 2.0f)); p.push_back(box(M_WOODDARK, .5f, 3.5f, 1.85f, 2.6f, .9f, .12f)); p.push_back(box(M_WOODDARK, 1.75f, 3.5f, .9f, .12f, .9f, 2.0f)); p.push_back(cyl(M_WOODDARK, 1.7f, 1.4f, .1f, .2f, 2.8f)); p.push_back(cyl(M_WOODDARK, 1.7f, 1.4f, 1.8f, .2f, 2.8f)); p.push_back(cyl(M_WOODDARK, -.6f, 1.4f, 1.8f, .2f, 2.8f)); return p; }()},
    {"Сторожевой колокол", {{Fe, 3}, {Wd, 3}}, 0, GUARD, SH_SOLID, FN_WARD, 0, 0, {cyl(M_WOODDARK, -.6f, 1.1f, 0, .14f, 2.2f), cyl(M_WOODDARK, .6f, 1.1f, 0, .14f, 2.2f), box(M_WOODDARK, 0, 2.2f, 0, 1.5f, .14f, .14f), cone(M_COPPER, 0, 1.75f, 0, .65f, .65f), ball(M_METAL, 0, 1.4f, 0, .14f)}},
    {"Костяная арка черепов", {{Bo, 8}, {Hi, 2}}, 0, GUARD, SH_EDGE, FN_WARD, 0, 0, {cyl(M_BONE, -1.7f, 1.4f, 0, .24f, 2.8f), cyl(M_BONE, 1.7f, 1.4f, 0, .24f, 2.8f), box(M_BONE, 0, 2.85f, 0, 3.7f, .18f, .18f), ball(M_BONE, -1.7f, 3.0f, 0, .42f), ball(M_BONE, 0, 3.1f, 0, .5f), ball(M_BONE, 1.7f, 3.0f, 0, .42f)}},

    // ---------------- быт и служба ----------------
    {"Медпункт", {{Fe, 3}, {Po, 3}, {He, 6}}, -.4f, COMFORT, SH_SOLID, FN_HEAL, 0, 60, {box(M_HULL, 0, .45f, 0, 2.0f, .9f, 1.0f), box(M_CLOTH, 0, .96f, 0, 1.8f, .12f, .85f), box(M_HULL, -1.25f, 1.0f, 0, .4f, 2.0f, .7f), box(M_BERRY, -1.03f, 1.55f, 0, .03f, .4f, .14f), box(M_BERRY, -1.03f, 1.55f, 0, .03f, .14f, .4f)}},
    {"Гамак", {{Fi, 8}, {Wd, 2}}, 0, COMFORT, SH_SOLID, FN_REST, 0, 0, {cyl(M_WOODDARK, -1.5f, .8f, 0, .18f, 1.6f), cyl(M_WOODDARK, 1.5f, .8f, 0, .18f, 1.6f), box(M_CLOTH, 0, .62f, 0, 2.4f, .12f, .9f), box(M_BLANKET, -.9f, .74f, 0, .5f, .14f, .6f)}},
    {"Кровать", {{Wd, 6}, {Fi, 6}, {Hi, 2}}, 0, COMFORT, SH_SOLID, FN_REST, 0, 0, {box(M_WOOD, 0, .25f, 0, 1.8f, .5f, 2.4f), box(M_CLOTH, 0, .56f, 0, 1.7f, .14f, 2.3f), box(M_BLANKET, 0, .66f, .4f, 1.74f, .1f, 1.4f), box(M_CLOTH, 0, .72f, -.85f, 1.2f, .18f, .45f), box(M_WOODDARK, 0, .8f, -1.24f, 1.85f, 1.0f, .12f)}},
    {"Кухонная плита", {{Fe, 5}, {Si, 2}}, -.5f, COMFORT, SH_SOLID, FN_COOK, 0, 0, {box(M_HULL, 0, .48f, 0, 1.8f, .96f, .9f), box(M_DARK, 0, .99f, 0, 1.8f, .06f, .9f), cyl(M_FIRE, -.45f, 1.04f, 0, .4f, .03f), cyl(M_FIRE, .45f, 1.04f, 0, .4f, .03f), cyl(M_METAL, -.45f, 1.2f, 0, .46f, .3f), box(M_FRAME, 0, 1.7f, -.45f, 1.8f, 1.3f, .08f)}},
    {"Гвоздильный станок", {{Fe, 6}, {Cu, 2}}, -.5f, COMFORT, SH_SOLID, FN_AMMO, AM_NAILS, 8, {box(M_FRAME, 0, .45f, 0, 2.0f, .9f, 1.0f), box(M_HULL, -.4f, 1.15f, 0, .8f, .5f, .7f), cyl(M_METAL, .5f, 1.15f, 0, .4f, .5f), rotor(M_COPPER, .5f, 1.45f, 0, .7f), box(M_METAL, .95f, .98f, 0, .2f, .16f, .6f)}},
    {"Патронный пресс", {{Fe, 6}, {Ti, 2}, {C, 3}}, -.8f, COMFORT, SH_SOLID, FN_AMMO, AM_SHELLS, 2, {box(M_FRAME, 0, .45f, 0, 1.8f, .9f, 1.0f), cyl(M_METAL, -.5f, 1.35f, 0, .14f, .9f), cyl(M_METAL, .5f, 1.35f, 0, .14f, .9f), box(M_DARK, 0, 1.8f, 0, 1.4f, .28f, .7f), cyl(M_COPPER, 0, 1.3f, 0, .3f, .7f)}},
    {"Факельная мастерская", {{Wd, 6}, {Fi, 4}}, 0, COMFORT, SH_SOLID, FN_AMMO, AM_FLARES, 1, {box(M_WOOD, 0, .45f, 0, 1.8f, .12f, 1.0f), box(M_WOODDARK, -.8f, .22f, 0, .14f, .44f, .9f), box(M_WOODDARK, .8f, .22f, 0, .14f, .44f, .9f), cyl(M_WOODDARK, -.3f, .85f, 0, .1f, .7f), ball(M_FIRE, -.3f, 1.28f, 0, .24f), cyl(M_WOODDARK, .3f, .85f, .2f, .1f, .7f), ball(M_FIRE, .3f, 1.28f, .2f, .24f)}},
    {"Аптекарский стол", {{Wd, 6}, {He, 6}, {Si, 2}}, 0, COMFORT, SH_SOLID, FN_AMMO, AM_MEDKIT, .35f, {box(M_WOOD, 0, .85f, 0, 2.0f, .12f, 1.0f), box(M_WOODDARK, -.9f, .42f, 0, .12f, .84f, .9f), box(M_WOODDARK, .9f, .42f, 0, .12f, .84f, .9f), ball(M_GLASS, -.5f, 1.12f, 0, .36f), cyl(M_GLASS, 0, 1.15f, .15f, .2f, .46f), ball(M_LEAF, .55f, 1.08f, -.1f, .34f)}},
    {"Ремонтный док", {{Ti, 4}, {Fe, 10}, {Cu, 4}}, -1.2f, COMFORT, SH_SOLID, FN_REPAIR, 0, .25f, {box(M_FRAME, 0, .15f, 0, 3.0f, .3f, 3.0f), cyl(M_ACCENT, -1.0f, 1.3f, 0, .3f, 2.0f), box(M_ACCENT, -.2f, 2.4f, 0, 1.9f, .24f, .24f), box(M_METAL, .7f, 2.05f, 0, .2f, .55f, .2f), box(M_LAMP, -1.0f, 2.45f, 0, .2f, .14f, .2f), box(M_HULL, .8f, .7f, -.9f, .9f, .8f, .7f)}},
    {"Топливный синтезатор", {{Fe, 8}, {Cu, 6}, {Si, 4}}, -1.5f, COMFORT, SH_SOLID, FN_FUEL, 0, .12f, {cyl(M_HULL, -.6f, 1.0f, 0, 1.3f, 2.0f), ball(M_HULL, -.6f, 2.05f, 0, 1.3f), cyl(M_ACCENT, -.6f, 1.2f, 0, 1.36f, .16f), box(M_COPPER, .4f, 1.6f, 0, 1.0f, .16f, .16f), box(M_METAL, 1.1f, .7f, 0, .7f, 1.4f, 1.0f)}},
    {"Кислородный сад", {{Fe, 4}, {Po, 4}, {He, 4}}, -.7f, COMFORT, SH_SOLID, FN_O2, 0, 0, {cyl(M_HULL, 0, .3f, 0, 2.2f, .6f), cyl(M_GLASS, 0, 1.5f, 0, 1.9f, 1.8f), ball(M_LEAF, 0, 1.2f, 0, 1.2f), ball(M_LEAF, .2f, 1.9f, .1f, .7f), cyl(M_FRAME, 0, 2.45f, 0, 2.0f, .14f)}},
    {"Обогреватель", {{Fe, 3}, {Cu, 2}}, -.5f, COMFORT, SH_SOLID, FN_HEAT, 0, 0, {box(M_FRAME, 0, .1f, 0, .9f, .2f, .9f), cyl(M_METAL, 0, .8f, 0, .3f, 1.2f), cyl(M_FIRE, 0, 1.0f, 0, .55f, .5f), cone(M_METAL, 0, 1.6f, 0, 1.1f, .35f)}},
    {"Охладитель", {{Fe, 3}, {Cu, 2}, {Ic, 3}}, -.5f, COMFORT, SH_SOLID, FN_COOL, 0, 0, {box(M_HULL, 0, .7f, 0, 1.1f, 1.4f, .8f), box(M_DARK, 0, .9f, .41f, .9f, .7f, .03f), rotor(M_METAL, 0, .9f, .45f, .75f), box(M_WATER, 0, 1.43f, 0, .9f, .05f, .6f)}},
    {"Фонтан", {{Si, 8}, {Cu, 2}}, -.3f, COMFORT, SH_SOLID, FN_COMFORT, 0, 0, {cyl(M_STONE, 0, .3f, 0, 2.8f, .6f), cyl(M_WATER, 0, .61f, 0, 2.5f, .04f), cyl(M_STONE, 0, 1.0f, 0, .4f, 1.4f), cyl(M_STONE, 0, 1.7f, 0, 1.2f, .16f), ball(M_WATER, 0, 2.0f, 0, .5f)}},
    {"Стол со скамьями", {{Wd, 8}}, 0, COMFORT, SH_SOLID, FN_COMFORT, 0, 0, {box(M_WOOD, 0, .8f, 0, 2.2f, .1f, 1.1f), box(M_WOODDARK, -.9f, .4f, 0, .14f, .8f, .9f), box(M_WOODDARK, .9f, .4f, 0, .14f, .8f, .9f), box(M_WOOD, 0, .45f, 1.0f, 2.0f, .09f, .4f), box(M_WOOD, 0, .45f, -1.0f, 2.0f, .09f, .4f)}},
    {"Скамья", {{Wd, 4}}, 0, COMFORT, SH_SOLID, FN_COMFORT, 0, 0, bench_(M_WOOD)},
    {"Флаг первопроходца", {{Wd, 2}, {Fi, 4}}, 0, COMFORT, SH_SOLID, FN_NONE, 0, 0, {box(M_STONE, 0, .12f, 0, .8f, .24f, .8f), cyl(M_FRAME, 0, 2.2f, 0, .12f, 4.2f), box(M_ACCENT, .7f, 3.85f, 0, 1.3f, .8f, .05f), ball(M_COPPER, 0, 4.38f, 0, .2f)}},
    {"Садовый светильник", {{Cu, 1}, {Si, 1}}, -.08f, COMFORT, SH_SOLID, FN_LIGHT, 0, 0, {cyl(M_FRAME, 0, .5f, 0, .14f, 1.0f), ball(M_LAMP, 0, 1.14f, 0, .34f), cone(M_FRAME, 0, 1.42f, 0, .56f, .2f)}},
    {"Ковёр", {{Fi, 6}, {Hi, 1}}, 0, COMFORT, SH_OPEN, FN_NONE, 0, 0, {box(M_BLANKET, 0, .02f, 0, 2.8f, .03f, 2.0f), box(M_CLOTH, 0, .035f, 0, 2.2f, .02f, 1.4f), box(M_BLANKET, 0, .048f, 0, 1.0f, .012f, .7f)}},
    // ---------------- второй набор: крыши, двери, стены, мебель ----------------
    {"Крыша из дранки", {{Wd, 6}}, 0, HOUSE, SH_ROOF, FN_NONE, 0, 0, gableHit(), LK_GABLE_SHINGLE},
    {"Черепичная крыша", {{Si, 5}, {Wd, 2}}, 0, HOUSE, SH_ROOF, FN_NONE, 0, 0, gableHit(), LK_GABLE_TILE},
    {"Соломенная крыша", {{Fi, 6}, {Wd, 2}}, 0, HOUSE, SH_ROOF, FN_NONE, 0, 0, gableHit(), LK_GABLE_THATCH},
    {"Скат из дранки", {{Wd, 5}}, 0, HOUSE, SH_ROOF, FN_NONE, 0, 0, shedHit(), LK_SHED_SHINGLE},
    {"Скат из листа", {{Fe, 4}}, 0, HOUSE, SH_ROOF, FN_NONE, 0, 0, shedHit(), LK_SHED_SHEET},
    {"Черепичный скат", {{Si, 4}, {Wd, 2}}, 0, HOUSE, SH_ROOF, FN_NONE, 0, 0, shedHit(), LK_SHED_TILE},
    {"Плоская крыша", {{Si, 4}, {Fe, 1}}, 0, HOUSE, SH_FLOOR, FN_NONE, 0, 0, {box(M_CONCRETE, 0, -.12f, 0, 4, .26f, 4)}, LK_FLATROOF},
    {"Деревянная дверь", {{Wd, 4}, {Fe, 1}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, doorWall(M_WOOD, M_WOODDARK, M_WOOD)},
    {"Дверь в камне", {{Si, 3}, {Wd, 2}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, doorWall(M_STONE, M_WOODDARK, M_WOOD)},
    {"Стальная дверь", {{Fe, 4}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, doorWall(M_HULL, M_FRAME, M_HULL)},
    {"Дощатая стена", {{Wd, 3}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, solidWall(M_WOOD, M_WOODDARK, 2.67f)},
    {"Сруб", {{Wd, 5}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, {box(M_WOOD, 0, 1.38f, 0, 4, 2.76f, .24f)}, LK_LOGS},
    {"Фахверк", {{Wd, 3}, {Si, 1}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, {box(M_PLASTER, 0, 1.38f, 0, 4, 2.76f, .22f)}, LK_TIMBER},
    {"Фахверк с окном", {{Wd, 3}, {Si, 2}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, {box(M_PLASTER, 0, 1.38f, 0, 4, 2.76f, .22f)}, LK_TIMBER_WIN},
    {"Кирпичная стена", {{Si, 3}, {C, 1}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, solidWall(M_BRICK, M_CONCRETE, 2.67f)},
    {"Кирпичная с окном", {{Si, 4}, {C, 1}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, holeWall(M_BRICK, M_CONCRETE, M_GLASS)},
    {"Каменная с окном", {{Si, 4}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, holeWall(M_STONE, M_WOODDARK, M_GLASS)},
    {"Бетонная стена", {{Si, 2}, {Fe, 1}}, 0, HOUSE, SH_EDGE, FN_NONE, 0, 0, solidWall(M_CONCRETE, M_CONCRETE, 2.67f)},
    {"Лакированный пол", {{Wd, 4}}, 0, HOUSE, SH_FLOOR, FN_NONE, 0, 0, floorSlab(M_DECK, M_WOODDARK)},
    {"Каменная лестница", {{Si, 6}}, 0, HOUSE, SH_SOLID, FN_NONE, 0, 0, stairHit(), LK_STAIR_STONE},
    {"Камин", {{Si, 6}, {Wd, 4}}, 0, COMFORT, SH_SOLID, FN_HEAT, 0, 0, {box(M_BRICK, 0, .75f, 0, 1.6f, 1.5f, .8f), box(M_BRICK, 0, 2.12f, -.08f, .95f, 1.3f, .6f)}, LK_HEARTH},
    {"Книжный шкаф", {{Wd, 6}, {Hi, 1}}, 0, COMFORT, SH_SOLID, FN_COMFORT, 0, 0, {box(M_WOOD, 0, 1, 0, 1.62f, 2, .4f)}, LK_SHELF},
    {"Люстра", {{Fe, 2}, {Fi, 2}}, 0, COMFORT, SH_OPEN, FN_LIGHT, 0, 0, {box(M_FRAME, 0, 2.2f, 0, 1, .3f, 1)}, LK_CHANDELIER},
    {"Стул", {{Wd, 2}}, 0, COMFORT, SH_SOLID, FN_COMFORT, 0, 0, {box(M_WOOD, 0, .24f, 0, .48f, .48f, .48f), box(M_WOOD, 0, .72f, -.2f, .48f, .5f, .06f)}, LK_CHAIR},
    {"Сундук", {{Wd, 4}, {Fe, 1}}, 0, COMFORT, SH_SOLID, FN_NONE, 0, 0, {box(M_WOOD, 0, .35f, 0, 1.12f, .7f, .62f)}, LK_CHEST},
    {"Настенный фонарь", {{Cu, 1}, {Si, 1}}, 0, COMFORT, SH_HANG, FN_LIGHT, 0, 0, {box(M_FRAME, 0, 1.75f, -.3f, .26f, .5f, .34f)}, LK_LANTERN},
    {"Уличный фонарь", {{Fe, 2}, {Cu, 1}}, -.1f, GUARD, SH_SOLID, FN_LIGHT, 0, 0, {box(M_FRAME, 0, .25f, 0, .4f, .5f, .4f), box(M_FRAME, 0, 1.9f, 0, .14f, 3, .14f)}, LK_STREETLAMP},
    {"Растение в горшке", {{Si, 1}, {He, 1}}, 0, COMFORT, SH_SOLID, FN_COMFORT, 0, 0, {box(M_TERRA, 0, .22f, 0, .56f, .44f, .56f)}, LK_POTPLANT},
    {"Ящики и бочка", {{Wd, 5}}, 0, COMFORT, SH_SOLID, FN_NONE, 0, 0, {box(M_WOOD, -.35f, .36f, 0, .74f, .72f, .74f), box(M_WOOD, .42f, .29f, .1f, .66f, .58f, .66f), box(M_WOOD, -.28f, .98f, 0, .58f, .5f, .58f), box(M_WOOD, .45f, .42f, -.65f, .6f, .84f, .6f)}, LK_CRATES},
    {"Мощёный пол", {{Si, 3}}, 0, HOUSE, SH_FLOOR, FN_NONE, 0, 0, floorSlab(M_FLAG, M_STONE)},
  };
  return t;
}
}

const BuildExtra& buildExtra(int i) { const auto& t = table(); return t[(size_t)std::max(0, std::min(i, (int)t.size() - 1))]; }
const BuildExtra* extraOf(int type) { return type >= MD_BASE_COUNT && type < MD_COUNT ? &buildExtra(type - MD_BASE_COUNT) : nullptr; }
int buildExtraCount() { return (int)table().size(); }

int moduleFn(int type, int* arg, float* value) {
  const BuildExtra* e = extraOf(type); if (!e) return FN_NONE;
  if (arg) *arg = e->arg; if (value) *value = e->value;
  return e->fn;
}
const char* buildCatName(int c) { static const char* n[BUILD_CATS] = {"Дом", "Энергия", "Добыча", "Ферма и вода", "Защита", "Быт"}; return n[c]; }
int moduleCat(int type) {
  if (const BuildExtra* e = extraOf(type)) return e->cat;
  switch (type) {
    case MD_FOUNDATION: case MD_ROOM: case MD_HUT: return HOUSE;
    case MD_SOLAR: return ENERGY;
    case MD_GARDEN: case MD_PLOT: case MD_WATER: case MD_WELL: return FARM;
    case MD_WALL: case MD_FENCE: case MD_SPIKES: case MD_TOTEM: case MD_LIGHT: return GUARD;
    default: return COMFORT;
  }
}
std::vector<int> modulesIn(int cat) { std::vector<int> v; for (int t = 0; t < MD_COUNT; t++) if (moduleCat(t) == cat) v.push_back(t); return v; }
