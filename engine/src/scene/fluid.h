// Quanta: жидкость и газ частицами (узел Fluid3D).
// Жидкость — несжимаемые частицы (Position Based Fluids: плотность держится ограничением, вязкость — XSPH),
// поверхность воды — сетка по полю частиц (surface nets) с материалом воды. Газ — те же частицы, но лёгкие:
// всплывают, пока горячие, остывают, расходятся (давление только расталкивает), их несёт ветер и вихри.
// Частицы сталкиваются с телами физики и толкают их (давление по глубине — плавучесть, удары струи, увлечение потоком).
#pragma once
#include "world.h"

namespace fluid {
// твёрдые тела для частиц: в игре — тела физики (game/physics.cpp), в редакторе — нет (частицы стоят в начальном объёме)
struct Solids {
  virtual ~Solids() {}
  virtual void begin(const AABB& q) = 0;                                       // тела рядом с жидкостью — один раз за шаг
  virtual bool push(vec3 p, float r, vec3& n, float& depth, int& body) = 0;    // сфера в теле: наружная нормаль, глубина (>0)
  virtual vec3 velocity(int body, vec3 p) = 0;                                 // скорость точки тела
  virtual bool movable(int body) = 0;                                          // тело можно толкать (твёрдое или персонаж)
  virtual void impulse(int body, vec3 J, vec3 at) = 0;                         // накопить импульс в точке (мир)
  virtual void end() = 0;                                                      // приложить накопленное
};
void step(Node* root, float dt, Solids* s);              // все Fluid3D (в игре — после шага физики, тем же шагом); без тел (редактор) — только газ
void draws(Node* n, const mat4& G, world::Frame& F);     // поверхность или капли; газ — спрайты
void restart(Node* n);                                   // заново: начальный объём, источник с нуля
int count(Node* n);                                      // частиц сейчас
int pour(Node* n, vec3 pos, vec3 vel, int amount, float radius);   // добавить частицы (вода из ведра, выброс газа); сколько добавлено
void forgetAll();                                        // смена сцены: всё забыть
}
