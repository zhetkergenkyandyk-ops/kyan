// Quanta: частицы CPUParticles3D — считаются на процессоре, рисуются маленькими сетками (видны и в редакторе)
#pragma once
#include "world.h"

namespace particles {
void step(Node* root, float dt);                       // все CPUParticles3D в дереве
void draws(Node* n, const mat4& G, world::Frame& F);   // добавить отрисовку частиц узла
void restart(Node* n);
int alive(Node* n);
}
