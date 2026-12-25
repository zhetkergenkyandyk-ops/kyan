// Регдолл: тело из точек на суставах и связей между ними (метод Верле). Туша падает, складывается по склону
// и отлетает от попаданий. Считается на процессоре, без графики — проверяется --simtest.
#pragma once
#include "eco.h"

struct Ragdoll {
  struct Link { uint8_t a, b; float lo, hi, k; };          // расстояние между точками должно быть в [lo, hi]
  std::vector<vec3> p, prev;
  std::vector<float> r;                                    // толщина тела в точке
  std::vector<Link> links;
  std::vector<std::pair<uint8_t, uint8_t>> ends;           // какие точки держат какую кость
  int sideA = 0, sideB = 0;                                // пара точек «слева → справа» — ориентация туловища
  float acc = 0, still = 0; bool asleep = false;
};

std::shared_ptr<Ragdoll> makeRagdoll(const BeastKind& k, const Beast& b, const mat4& M, vec3 velocity);
void pushRagdoll(Ragdoll& g, vec3 at, vec3 velocity, float radius);    // толчок: скорость точкам рядом с at
bool stepRagdoll(const Planet& p, Ragdoll& g, float dt);                 // false — тело уже лежит неподвижно
// матрицы костей относительно origin (тогда drawMatrix туши = translate(origin))
void ragdollBones(const BeastKind& k, const Ragdoll& g, float scale, vec3 origin, mat4* out);
