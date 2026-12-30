// Quanta: «Ленивый мир». Чего не видит камера, то не обновляется каждый кадр, а хранится как формула от времени: вращение, качание,
// поездка по пути, рост и угасание, анимации, частицы, прогулки персонажей. Как только объект может попасть в кадр (или его
// положение спросил скрипт), состояние вычисляется сразу на нынешний момент — будто он жил всё это время.
//
// Засыпает не узел, а группа: самый внешний движущийся объект со всем содержимым. Группа спит, когда вся область, где она может
// оказаться (с дальностью её света и тенью), вне кадра и дальше cfg.lazy.near. Не спят: физические тела, звук, камера, всё, что
// зависит от других объектов. Видимое, но крошечное на экране (cfg.lazy.tiny точек), тоже спит, просыпаясь cfg.lazy.rate раз в секунду. Сигналы («доехал», «закончилось») приходят вовремя: сон прерывается на время события
#pragma once
#include "../scene/node.h"
#include <memory>
#include <vector>

namespace game { struct Runtime; }
namespace beh { struct St; enum Kind : uint8_t; }
namespace lazy {
struct Config { bool on = true, particles = true, characters = true, lights = true, scripts = true, animations = true; float near = 30, delay = .5f, margin = 2, shadow = 40, ahead = 4; float tiny = 6, rate = 15; int perFrame = 256; };
struct Part { uint64_t id; Node* n; beh::St* s; beh::Kind kind; double at; };                       // at — время, на которое состояние верно
struct Group { uint64_t id; Node* n; std::vector<Part> parts; bool roams = false, busy = false, script = false, tiny = false;   // tiny — виден, но в несколько точек: обновляется реже
  float body = 0; };
struct Spot { vec3 c; float r; double due; const Node* anchor; uint64_t sig; };                      // область группы; когда её пора пересчитать; от чего она отсчитана
struct State { std::vector<std::unique_ptr<Group>> groups; std::vector<Spot> spots; std::vector<uint64_t> cams; int units = 0, asleep = 0, woken = 0; };
void enter(game::Runtime& R, Node* n, beh::Kind k);
void forget(game::Runtime& R, Node* n);
void frame(game::Runtime& R);                 // раз в кадр, когда всё уже подвинулось: кого усыпить, кого разбудить
void touch(game::Runtime& R, Node* n);        // состояние спящего — на нынешний момент (спать он продолжает)
void wake(game::Runtime& R, Node* n);         // разбудить группу, в которой узел
void wakeAll(game::Runtime& R, Node* top);    // и все группы внутри ветки
Node* camera(game::Runtime& R);               // камера, через которую будет нарисован этот кадр
}
