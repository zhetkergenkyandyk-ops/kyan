// Каменщик и плотник: из простой детали («доска 4×2.7», «бочка», «скат») собирает настоящую —
// отдельные доски с гвоздями, кладку, клёпаные панели, черепицу со стропилами, листву.
#pragma once
#include "assets.h"
#include "build_extra.h"

namespace arch {
struct Kit { MeshData d[M_COUNT]; };                       // сетка по материалам
void part(Kit& k, const PartDef& q, const mat4& M, uint32_t seed);   // деталь из таблицы (b, c, n, s)
void box(Kit& k, int mat, const mat4& M, vec3 size, uint32_t seed);
void cylinder(Kit& k, int mat, const mat4& M, float d, float h, uint32_t seed);
// постройки сложной формы; open — биты сторон, где продолжается такая же (торец не нужен)
void look(Kit& k, int id, int open, uint32_t seed);
void leaf(Kit& k, bool steel, vec3 size);                  // дверное полотно: петля в начале координат, вдоль +X
void blade(MeshData& d, float len);                        // лопасть ветряка вдоль +X
rnd::Material material(int mat);
}
namespace arch {
extern bool fine;                                          // мелочь (гвозди, заклёпки) — только вблизи
// модули первого набора; mask: биты 0–3 — за стороной s такой же отсек, 4 — отсек сверху
void module(Kit& k, int type, int rot, int mask, uint32_t seed);
mat4 side(int s);                                          // стена стороны s: местная ось z — наружу
void sprout(MeshData& d);                                  // росток на грядке
}
