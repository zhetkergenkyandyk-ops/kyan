// Quanta: поведения — узлы, которые сами что-то делают с родителем (как компоненты в Unity), без строчки кода:
// вращение, качание (двери, лифты, платформы), движение по пути, следование и преследование, поворот к цели,
// штанга камеры, копирование положения, постоянная сила, время жизни, спавнер, мерцание света, датчик видимости,
// реакция на клавишу; а ещё развёртывание повторов (Array3D) и разбросов (Scatter3D) в настоящие объекты при запуске
#pragma once
#include "../scene/node.h"
#include "../scene/animation.h"
#include "../scene/live_anim.h"
#include "../scene/commands.h"
#include "lazy.h"
#include <map>
#include <unordered_map>
#include <vector>
#include <memory>
#include <functional>
#include <string>

struct ImDrawList;
struct ImVec2;
namespace game { struct Runtime; }
namespace beh {
// вид поведения; до LAZY — такие, чьё состояние считается сразу на любой момент времени (см. lazy.h)
enum Kind : uint8_t { NONE, ROTATOR, OSCILLATOR, PATH, FLICKER, ANIM, CHARACTER, PARTICLES, OVERTIME, SCRIPT, LAZY,
  FOLLOW, LOOKAT, SPRINGARM, REMOTE, LIFETIME, SPAWNER, ONSCREEN, LISTENER, FORCE, CONTROLLER, VEHICLE, HEALTH, ZONE, PICKUP, CHANGER, IMPULSE, TRIGGER, RESPAWN, SHAKE, VARLABEL, LIVE, GPARTICLES };
struct Program {   // команды «Авто-персонажу» по очереди
  std::vector<cmds::Cmd> list; size_t at = 0; int phase = 0, left = 1; float t = 0, still = 0; std::string text;
  vec3 goal, dir, start, last; float vup = 0, vfwd = 0; uint64_t node = 0;
  bool active() const { return at < list.size(); }
};
struct CharStep { vec3 dir; float speed = 0, jump = 0, dist = 1e9f; bool air = false, avoid = false; uint64_t skip = 0; };   // что делать на этом шаге
struct St {
  bool init = false, playing = false, done = false, visible = false; double t = 0, wait = 0; int dir = 1;
  vec3 basePos, baseRot, baseScale{1, 1, 1}; float base = 0;   // качание: исходное положение родителя; мерцание: исходная яркость
  std::vector<uint64_t> alive; int spawned = 0;                // спавнер: живые копии, всего создано
  uint64_t target = 0;                                         // найденная цель (по пути или группе)
  bool reached = false; double phase = 0;
  std::vector<vec3> pts; double pathLen = 0; uint64_t pathSig = 0;   // движение по пути: разбитая кривая, пока метки не сдвинуты
  // 1.1: управление персонажем (прыжки, запас после края, обзор), компоненты зон (кто внутри, перезарядка по телам), здоровье
  float coyote = 0, buffer = 0; int jumps = 0; bool wasFloor = true; float yaw = 0, pitch = 0; bool lookInit = false;
  std::vector<uint64_t> inside; std::unordered_map<uint64_t, double> cool; double cd = 0;
  // 1.2: проигрыватель анимаций (имя, разобранные анимации и их исходный текст), действие при входе (ждущее действие и тело)
  std::string anim, animSrc; std::vector<anim::Anim> anims; int pending = 0; uint64_t body = 0;
  live::State live;                                             // 1.4: живая анимация
  // 1.4: «Авто-персонаж», который ходит сам
  vec3 goal, home, walk, stuckPos; bool hasGoal = false, goalRun = false, homeSet = false, moved = false; float vy = 0, avoidT = 0, avoidAng = 0, stuckT = 0, pause = 1;
  struct Traits { uint32_t ver = ~0u; int mode = 0; float walk = 0, run = 0, jump = 0, far = 0, stop = 0; bool over = false, avoid = false; } traits;   // свойства персонажа, прочитанные один раз
  vec3 steer, crush; bool queue = false; float steerT = 0, react = 0; bool led = false, hop = false, lost = false, arrived = false;   // толпа: общее направление и когда спросить снова; дошёл
  size_t at = 0; double hidden = -1;                            // место в списке; с какого времени не виден камерой
  Program prog; bool halted = false;                           // «Авто-персонаж»: команды из say(); «стой» — не ходить самому
};
struct Unit { uint64_t id; Node* n; St* s; Kind kind; bool doze; };       // doze — спит (ленивый мир)
struct Data {
  std::unordered_map<uint64_t, St> st; std::vector<Unit> units; int holes = 0;   // узлы-поведения в порядке входа в дерево (удалённые — n пуст)
  double physT = 0, frameT = 0;                                         // время мира: по шагам физики и по кадрам
  lazy::State lazy;
  std::unordered_map<uint64_t, std::unique_ptr<Node>> templates;          // образцы спавнеров (первый ребёнок, убранный из дерева)
  std::unordered_map<std::string, std::unique_ptr<Node>> scenes;          // сцены спавнеров (.tscn), загруженные один раз
  bool hasCheckpoint = false; vec3 checkpoint;                          // последняя контрольная точка
  std::map<std::string, std::string> words;                             // выученные слова «Авто-персонажей»: слово → команды
  void clear() { st.clear(); units.clear(); holes = 0; lazy = lazy::State(); templates.clear(); scenes.clear(); words.clear(); hasCheckpoint = false; }
};
Kind kindOf(const Node* n); bool isBehavior(const Node* n);
void prepare(game::Runtime& R, Node* top);    // перед входом ветки в дерево: развернуть повторы и разбросы, забрать образцы спавнеров
void enter(game::Runtime& R, Node* n);        // узел вошёл в дерево
void forget(game::Runtime& R, Node* n);
void physicsMove(game::Runtime& R, float h);  // шаг физики, до сборки тел: вращение, качание, путь, постоянная сила
void physicsLate(game::Runtime& R, float h);  // шаг физики, после скриптов: следование, поворот к цели, штанга, копирование
void process(game::Runtime& R, float dt);     // кадр: время жизни, спавнер, мерцание, датчик видимости, клавиши
// перенести состояние сразу на dt секунд вперёд — тем же кодом, что и обычный шаг (ленивый мир); время до ближайшего события (конец пути, край качания)
void advance(game::Runtime& R, Node* n, St& s, Kind k, double dt); double nextEvent(Node* n, const St& s, Kind k); bool strolls(Node* n, const St& s);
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
// живая анимация: наложить на время отрисовки; толкнуть пружину
void liveApply(game::Runtime& R, live::Layer& layer, std::unordered_map<const Node*, mat4>* interp);
bool liveKick(game::Runtime& R, Node* n, vec3 velocity);
// «Авто-персонаж»: идти в точку (сам обходит и перепрыгивает препятствия), остановиться
bool autoWalk(game::Runtime& R, Node* n, vec3 point, bool run);
void autoStop(game::Runtime& R, Node* n);
// команды словами: «подбеги к ящику и перепрыгни его». false — не понял
bool command(game::Runtime& R, Node* n, const std::string& text);
void cancelCommand(game::Runtime& R, Node* n);
void teach(game::Runtime& R, const std::string& word, const std::string& phrase);
std::string commandStatus(game::Runtime& R, Node* n);
void commandStep(game::Runtime& R, Node* n, St& s, float h, bool ground, CharStep& out);
void shake(game::Runtime& R, Node* n, float amount);       // CameraShake: добавить тряски (0..1)
mat4 cameraShake(game::Runtime& R, const Node* camera);     // сдвиг камеры от её CameraShake (единичная — нет тряски)
float popScale(game::Runtime& R, const Node* label);        // VarLabel: масштаб «подпрыгивания»
void respawn(game::Runtime& R, Node* n);                    // Respawn: вернуть объект сейчас
void fireAction(game::Runtime& R, Node* n);                 // TriggerAction: выполнить действие, как при входе
// надписи в 3D (Label3D) поверх кадра: toScreen — точка мира в пиксели экрана и пикселей на метр на её расстоянии (false — за камерой)
void drawLabels3D(ImDrawList* dl, Node* root, float uiScale, const std::function<bool(vec3, ImVec2&, float&, float&)>& toScreen,
                  const std::function<bool(vec3)>& occluded);
}
