// Quanta: поведения — узлы, которые сами что-то делают с родителем (как компоненты в Unity), без строчки кода:
// вращение, качание (двери, лифты, платформы), движение по пути, следование и преследование, поворот к цели,
// штанга камеры, копирование положения, постоянная сила, время жизни, спавнер, мерцание света, датчик видимости,
// реакция на клавишу; а ещё развёртывание повторов (Array3D) и разбросов (Scatter3D) в настоящие объекты при запуске
#pragma once
#include "../scene/node.h"
#include "../scene/animation.h"
#include <unordered_map>
#include <vector>
#include <memory>
#include <functional>
#include <string>

struct ImDrawList;
struct ImVec2;
namespace game { struct Runtime; }
namespace beh {
struct St {
  bool init = false, playing = false, done = false, visible = false; double t = 0, wait = 0; int dir = 1;
  vec3 basePos, baseRot, baseScale{1, 1, 1}; float base = 0;   // качание: исходное положение родителя; мерцание: исходная яркость
  std::vector<uint64_t> alive; int spawned = 0;                // спавнер: живые копии, всего создано
  uint64_t target = 0;                                         // найденная цель (по пути или группе)
  bool reached = false; double phase = 0;
  // 1.1: управление персонажем (прыжки, запас после края, обзор), компоненты зон (кто внутри, перезарядка по телам), здоровье
  float coyote = 0, buffer = 0; int jumps = 0; bool wasFloor = true; float yaw = 0, pitch = 0; bool lookInit = false;
  std::vector<uint64_t> inside; std::unordered_map<uint64_t, double> cool; double cd = 0;
  // 1.2: проигрыватель анимаций (имя, разобранные анимации и их исходный текст), действие при входе (ждущее действие и тело)
  std::string anim, animSrc; std::vector<anim::Anim> anims; int pending = 0; uint64_t body = 0;
};
struct Data {
  std::unordered_map<uint64_t, St> st; std::vector<uint64_t> ids;        // узлы-поведения в порядке входа в дерево
  std::unordered_map<uint64_t, std::unique_ptr<Node>> templates;          // образцы спавнеров (первый ребёнок, убранный из дерева)
  std::unordered_map<std::string, std::unique_ptr<Node>> scenes;          // сцены спавнеров (.tscn), загруженные один раз
  bool hasCheckpoint = false; vec3 checkpoint;                          // последняя контрольная точка
  void clear() { st.clear(); ids.clear(); templates.clear(); scenes.clear(); hasCheckpoint = false; }
};
bool isBehavior(const Node* n);
void prepare(game::Runtime& R, Node* top);    // перед входом ветки в дерево: развернуть повторы и разбросы, забрать образцы спавнеров
void enter(game::Runtime& R, Node* n);        // узел вошёл в дерево
void forget(game::Runtime& R, uint64_t id);
void physicsMove(game::Runtime& R, float h);  // шаг физики, до сборки тел: вращение, качание, путь, постоянная сила
void physicsLate(game::Runtime& R, float h);  // шаг физики, после скриптов: следование, поворот к цели, штанга, копирование
void process(game::Runtime& R, float dt);     // кадр: время жизни, спавнер, мерцание, датчик видимости, клавиши
// для скриптов и подключённых сигналов
void play(game::Runtime& R, Node* n, int dir);   // 1 — вперёд, -1 — назад, 0 — в другую сторону (дверь: открыть/закрыть)
void stop(game::Runtime& R, Node* n);
bool isPlaying(game::Runtime& R, Node* n);
Node* spawn(game::Runtime& R, Node* spawner);
Node* findTarget(game::Runtime& R, Node* from, const std::string& path);
// здоровье: урон (минус — лечение) объекту со «Здоровьем» (сам узел Health или объект, внутри которого он лежит); false — здоровья нет
bool damage(game::Runtime& R, Node* target, float amount, Node* source = nullptr);
Node* healthOf(Node* n);
int fireImpulse(game::Runtime& R, Node* n);         // взрывная волна: толкнуть тела, нанести урон; число задетых тел
void trigger(game::Runtime& R, Node* n);            // переход на сцену: начать (с задержкой)
// анимации (AnimationPlayer): dir 1 — вперёд, −1 — назад; false — нет такой анимации
bool animPlay(game::Runtime& R, Node* n, const std::string& name, int dir = 1);
void animStop(game::Runtime& R, Node* n, bool reset);   // reset — в начало (stop), иначе пауза
void animSeek(game::Runtime& R, Node* n, float t);
bool animPlaying(game::Runtime& R, Node* n);
float animPosition(game::Runtime& R, Node* n);
std::vector<std::string> animList(game::Runtime& R, Node* n);
void shake(game::Runtime& R, Node* n, float amount);       // CameraShake: добавить тряски (0..1)
mat4 cameraShake(game::Runtime& R, const Node* camera);     // сдвиг камеры от её CameraShake (единичная — нет тряски)
float popScale(game::Runtime& R, const Node* label);        // VarLabel: масштаб «подпрыгивания»
void respawn(game::Runtime& R, Node* n);                    // Respawn: вернуть объект сейчас
void fireAction(game::Runtime& R, Node* n);                 // TriggerAction: выполнить действие, как при входе
// надписи в 3D (Label3D) поверх кадра: toScreen — точка мира в пиксели экрана и пикселей на метр на её расстоянии (false — за камерой)
void drawLabels3D(ImDrawList* dl, Node* root, float uiScale, const std::function<bool(vec3, ImVec2&, float&, float&)>& toScreen,
                  const std::function<bool(vec3)>& occluded);
}
