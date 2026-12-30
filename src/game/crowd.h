// Quanta: «Общий мозг толпы». Персонажи в похожих ситуациях не думают каждый сам — решение считается одно на всех:
//  • карта проходимости: клетку под ногами проверяет один персонаж, остальные, кто здесь ходит, пользуются готовым ответом;
//  • поле путей: все, кто идёт к одной цели, смотрят в одну таблицу «куда отсюда шагать» — обход стен считается один раз на толпу;
//  • brain() в Lua: функция решения вызывается один раз на группу («стражники у ворот, цель видна»), остальные получают её ответ.
// Чтобы толпа не двигалась как один организм, различия добавляются дёшево: у каждого свой характер (Soul) — задержка реакции,
// темп, шаг в сторону — и личное пространство: соседи расступаются
#pragma once
#include "../core/math.h"
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

struct Node;
namespace game { struct Runtime; }
namespace crowd {
struct Config {
  bool on = true, push = true; float cell = .5f, reach = 60, fresh = 2.5f, every = .35f, space = .6f, variety = 1, reaction = .35f, think = .12f; int minGroup = 3, probes = 600, steps = 5000;
  float posePx = 70; int poses = 8;   // общие позы: персонажи мельче posePx точек на экране делят poses фаз одного шага
};
struct Soul { float delay = 0, pace = 1, side = 0, phase = 0, nerve = .5f; };    // задержка реакции (с), темп, привычка держаться левее/правее, фаза, смелость
Soul soulOf(uint64_t id, const Config& c);

struct Cell { float y = 0; float at = -1e9f; bool ok = false, low = false; };    // пол; когда проверена; свободно; низкое препятствие (можно перепрыгнуть)
struct Chunk { Cell c[32 * 32]; };
struct Grid {                                                                    // поле путей: из каждой клетки — следующая
  vec3 target; int ox = 0, oz = 0, w = 0; float cost = 0; std::vector<float> d, y; std::vector<uint8_t> next, flag;    // flag: 1 — достигнута, 2 — шаг через прыжок
  int at(vec3 p, float s) const { const int x = (int)std::floor(p.x / s) - ox, z = (int)std::floor(p.z / s) - oz; return x < 0 || z < 0 || x >= w || z >= w ? -1 : z * w + x; }
};
struct Field { Grid front, back; std::vector<std::vector<int>> q; size_t level = 0; bool ready = false, building = false; float jump = 0, need = 0, want = 0; vec3 goal; int asked = 0, members = 0; double countAt = 0; double builtAt = -1e9, usedAt = 0; };
struct Body { vec3 p; uint64_t id; int next; bool still; };
struct State {
  std::unordered_map<uint64_t, std::unique_ptr<Chunk>> chunks; std::unordered_map<uint64_t, Field> fields; struct Near { uint64_t k = 0; Chunk* c = nullptr; }; std::vector<Near> near;   // near — быстрый путь к куску карты
  std::vector<int> heads; std::vector<Body> bodies; uint64_t hashedAt = ~0ull; int probesLeft = 0; double now = 0;
  int agents = 0, thoughts = 0, rays = 0; float perSecond = 0; double statAt = 0;   // персонажей в толпе; решений и лучей за секунду
};
void begin(game::Runtime& R, float h);                                           // начало шага физики: бюджет, достройка полей
// направление к цели в обход стен. key — чья это цель (один на всех, кто идёт туда же); alone — построить и для одиночки (заблудился).
// 0 — поля нет, идите прямо; 1 — dir готов; hop — впереди низкое препятствие, прыгайте
int steer(game::Runtime& R, uint64_t key, vec3 target, vec3 feet, float jump, bool alone, vec3& dir, bool& hop);
bool open(game::Runtime& R, vec3 feet, vec3 dir, float dist);                    // впереди заведомо свободно (по карте, без лучей); false — неизвестно или занято
void slide(game::Runtime& R, vec3 feet, vec3& walk);                              // не войти в стену: гасит скорость поперёк занятой клетки
bool flat(game::Runtime& R, vec3 p, float& y);                                   // пол вокруг ровный — высота без луча
vec3 push(game::Runtime& R, const Node* n, vec3 feet, vec3 dir, bool& queue);    // расступиться; queue — впереди стоит тот, кто уже дошёл
std::vector<vec3> reach(game::Runtime& R, vec3 from, float radius);               // куда отсюда можно дойти ногами (точки на полу через 2 м)
uint64_t keyOf(vec3 p);                                                          // одна цель для тех, кто идёт почти в одно место
}
