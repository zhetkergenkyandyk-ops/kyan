// Quanta: «Авто-персонаж» (узел AutoCharacter3D). Нейросеть AutoAnim смотрит на модель (или плоский рисунок),
// сама определяет, кто это, и ставит кости; дальше анимация строится на лету по тому, что объект делает в игре:
// стоит — дышит, идёт — шагает в такт своей скорости, бежит, прыгает, поворачивается по ходу движения.
// Кости уходят на видеокарту тем же путём, что и у скелетных моделей.
#pragma once
#include "world.h"
#include "poses.h"
#include <string>
#include <vector>

namespace autochar {
void draw(Node* n, const mat4& G, double now, world::Frame& out, uint32_t userTex);   // из world::collect; userTex — своя текстура (0 — нет)
void say(Node* n, const std::string& phrase);      // фраза AutoAnim («машет рукой», «танцует») — один раз
// анимация по частям тела: своя (define) или готовая. false — такой нет
bool play(Node* n, const std::string& name, int repeat = 1);
void walkWith(Node* n, const std::string& what, bool isPhrase);   // на ходу: жест руками или «крадётся», «грустно»; "" — ничего
void stopAll(Node* n);                             // прервать жесты, позы и свои анимации
bool busy(Node* n);                                // ещё выполняет say() или play()
void define(Node* n, const std::string& name, std::shared_ptr<const poses::Anim> a);   // n == nullptr — для всех персонажей
std::vector<std::string> animNames(Node* n);       // свои анимации этого персонажа и общие
void setPose(Node* n, poses::Pose p);              // держать позу (пустая — отпустить)
void forgetDefinitions();                          // конец игры: забыть общие анимации
float facing(Node* n);                             // куда смотрит, радианы: направление (sin, 0, cos)
void face(Node* n, float yaw, float hold);         // повернуться; hold секунд не смотреть по ходу движения (прыжок назад)
float heightOf(Node* n);                           // рост в метрах
std::string doing(Node* n);                        // что делает сейчас (для надписей и отладки)
std::string kindName(Node* n);                     // кем себя считает: гуманоид, четвероногое, …
void lookTo(Node* n, vec3 dir);                    // стоя, повернуться в эту сторону
const AABB* bounds(const Node* n);                 // границы для выбора мышью (nullptr — ещё не построен)
void clear();                                      // другой проект или выход: освободить сетки
}
