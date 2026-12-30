// Quanta: частицы CPUParticles3D — считаются на процессоре, рисуются маленькими сетками (видны и в редакторе)
#pragma once
#include "world.h"

namespace particles {
extern float amountScale;                             // множитель числа частиц (настройка проекта)
void step(Node* root, float dt);                       // все CPUParticles3D в дереве (и часы GPUParticles3D)
void advance(Node* n, double dt);                      // один испускатель: обычный шаг или сразу много секунд (ленивый мир)
void tick();                                          // раз в кадр игры: убрать часы удалённых испускателей
void draws(Node* n, const mat4& G, world::Frame& F);   // добавить отрисовку частиц узла
void restart(Node* n);
int alive(Node* n);
// GPUParticles3D: частицы считает видеокарта (rnd::Emitter), здесь — только часы испускателя и описание для рендера
void emitter(Node* n, const mat4& G, world::Frame& F);
}
