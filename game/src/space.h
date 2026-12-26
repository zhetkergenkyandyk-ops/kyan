// Открытый космос системы: где что находится и что видно в небе — из кабины в пустоте и с поверхности планет.
// Звезда в начале координат, планеты стоят на своих орбитах; единица — «космический метр» (1 а.е. = AU).
#pragma once
#include "core/math.h"
#include "galaxy.h"
#include "render/renderer.h"

namespace space {

constexpr float AU = 12000;

float planetRadius(const PlanetDesc& p);
vec3 planetPos(const SystemDesc& s, int i);
float starRadius(const SystemDesc& s);
vec3 companionPos(const SystemDesc& s);                 // второе солнце (только если s.compSize > 0)
int bodyKind(const PlanetDesc& p);                      // как рисовать шар планеты
int moonCount(const PlanetDesc& p);                     // сколько у мира своих лун (те же, что видны в его небе)

// ближайшая планета к точке и высота над её поверхностью
int nearest(const SystemDesc& s, vec3 from, float& height);

// всё, что видно из точки в пустоте: планеты (дальние — чуть крупнее настоящего, чтобы их было видно) и второе солнце
void sky(rnd::Env& e, const SystemDesc& s, vec3 from);
// направление на звезду и её видимый угловой диаметр (градусы); shade — ушли в тень планеты (1 — в тени)
void sun(rnd::Sun& sun, const SystemDesc& s, vec3 from, float& shade);

// небо с поверхности планеты: свои луны, гигант-хозяин, соседи по системе, второе солнце, кольца, сияние.
// sunDir — где сейчас солнце, time — для медленного хода лун
void surfaceSky(rnd::Env& e, const SystemDesc& s, int planet, vec3 sunDir, float time);

}  // namespace space
