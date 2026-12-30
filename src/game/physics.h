// Quanta: физика — тела, персонажи, суставы, машины, зоны, жидкости, лучи.
// Столкновения форм — collide.h, решатель контактов и суставов — solver.cpp, остальное — physics.cpp.
#pragma once
#include "../scene/node.h"
#include "collide.h"
#include <functional>
#include <unordered_map>
#include <unordered_set>

namespace phys {
// состояние тела между шагами; тела обозначаются ключом (место в списке и его поколение): удалённое тело по ключу не находится
struct State {
  bool onFloor = false, onWall = false, onCeil = false; vec3 floorN{0, 1, 0}, wallN; int sleep = 0; uint64_t floorId = 0;   // sleep — шагов в покое; 0 будит тело
  std::vector<uint64_t> overlaps, areas, touching;   // по возрастанию
};
struct Body {
  Node* n = nullptr; int kind = -1;    // 0 неподвижное, 1 персонаж, 2 твёрдое, 3 область; −1 — место свободно
  uint32_t gen = 1, epoch = 0, ver = 0; int leaf = -1; uint64_t sig = 0, gsig = 0;   // ver, sig, gsig — из чего собрано: не изменилось — тело не трогаем
  std::vector<int> near;               // у твёрдого тела — тела, чьи коробки в дереве пересекаются с его коробкой (меняется, только когда коробки переставляются)
  std::vector<Node*> src; std::vector<Shape> shapes; AABB box; mat4 R, R0; vec3 scale{1, 1, 1};   // R — положение и поворот, R0 — в конце прошлого шага
  State s; bool asleep = false, moved = false, alone = false;   // alone — собирать только в главном потоке
  uint32_t layer = 1, mask = 1; vec3 cv, cw; float friction = 1, bounce = 0;         // cv, cw — скорость поверхности (конвейер, карусель)
  // твёрдое тело
  bool freeze = false, ccd = true, canSleep = true, locked = false, vehicle = false, lockRot = false;
  float mass = 1, im = 0, gscale = 1, ld = 0, ad = 0, roll = 0, maxV = 500, maxW = 120, iscale = 1; vec3 comOff, com, F, T, lockL{1, 1, 1}, lockA{1, 1, 1}; m3 Il, iIl, iI; bool gyro = false;   // Il — инерция в осях тела; gyro — тело вытянуто или сплюснуто
  vec3 v, w, x; quat q;                // скорости, центр масс и поворот
  int sv = 0; vec3 g, sF, sT; float sld = 0, sad = 0; uint64_t touchSum = 0;   // на время шага: место в решателе, тяжесть, силы, затухание
  bool dynamic() const { return kind == 2 && !freeze && !shapes.empty(); }
};
inline bool layersHit(const Body& a, const Body& b) { return (a.layer & b.mask) || (b.layer & a.mask); }   // слой одного входит в маску другого
// точные настройки (Проект → Настройки → Физика)
struct Config {
  int substeps = 4, iterations = 1, relaxIterations = 1;       // подшаги; проходы решателя и «расслабления» (без выталкивания) на подшаг
  float contactHz = 30, contactDamping = 10, maxPush = 3;      // жёсткость контактов (с неподвижными — вдвое выше), затухание, предел скорости выталкивания, м/с
  float restitutionThreshold = 1, speculativeMargin = .02f;    // упругость — при ударе быстрее этого, м/с; запас поиска контактов, м
  bool sleeping = true; float sleepTime = .5f, sleepLinear = .06f, sleepAngular = .08f;   // засыпание: сколько секунд и при каких скоростях
  float jointHz = 60, jointDamping = 2; bool jointWarmStart = true;   // суставы: жёсткость, затухание, перенос импульсов между шагами
  float maxLinearVelocity = 1000, maxAngularVelocity = 1000;   // общие пределы скорости
  float frictionScale = 1, bounceScale = 1, massScale = 1, linearDamp = 0, angularDamp = 0;   // общие множители и добавка к затуханию всех тел
  bool gyroscopic = true, contactWarmStart = true, continuous = true, threads = true;         // гироскопический момент; тёплый старт; быстрые тела не пролетают; потоки
  float characterPush = 1, characterSkin = .0005f;             // сила толчков персонажей; зазор персонажа до стен, м
};
struct JointAxis {               // одна степень свободы сустава
  uint8_t mode = 1; float lo = 0, hi = 0;                                                    // 0 свободно, 1 закреплено, 2 в пределах lo..hi
  bool spring = false, motor = false; float hz = 2, zeta = .5f, rest = 0, motorV = 0, motorMax = 0;   // пружина к rest; мотор: скорость и наибольшая сила
  float P = 0, Plo = 0, Phi = 0, Ps = 0, Pm = 0;                                             // накопленные импульсы
  bool idle() const { return !mode && !spring && !motor; }
  float sum() const { return P + Plo - Phi + Ps + Pm; }
};
struct JointRT {                 // сустав: собирается один раз, пока не изменились его свойства или тела
  Node* n = nullptr; uint64_t a = 0, b = 0; uint32_t ver = 0, tver = 0, epoch = 0, wired = 0; bool valid = false, active = false, motorOn = false, noCollide = false;
  vec3 la, lb; quat qa, qb; float len0 = 0;   // точка и оси сустава в системах тел (без тела B — в мире)
  JointAxis lin[3], ang[3], dist; bool useDist = false; int twist = 0, free = 3; float hz = 60, zeta = 2, breakF = 0, breakT = 0;
  float force = 0, torque = 0;   // нагрузка за прошлый шаг (Н, Н·м)
};
struct WheelRT { bool init = false; vec3 restPos, restRot; float spin = 0, steer = 0, comp = 0; bool contact = false; float rpm = 0, skid = 0; Node* ground = nullptr; };
struct Hit { vec3 pos, normal; Node* collider = nullptr; float t = 0; };   // t — расстояние от начала

struct BoxTree {                 // дерево коробок всех тел: вставка по наименьшему приросту поверхности, повороты держат его ровным
  struct N { AABB b; int p = -1, l = -1, r = -1, id = -1; };
  std::vector<N> n; int root = -1, spare = -1;
  int insert(const AABB& b, int id); void remove(int leaf);
  template <class F> void query(const AABB& q, F&& f) const {   // f(номер тела)
    int st[256], sp = 0; if (root >= 0) st[sp++] = root;
    while (sp) { const N& x = n[st[--sp]]; if (!boxHit(x.b, q)) continue; if (x.l < 0) f(x.id); else if (sp < 254) { st[sp++] = x.l; st[sp++] = x.r; } } }
 private: int alloc(); void refit(int i);
};
struct Solver;
struct Near { AABB box; uint32_t layer = 1, mask = 1; int sv = 0; bool dyn = false; };   // то, что нужно для отбора пар, — отдельно и плотно: соседи проверяются без промахов кэша
struct World {
  vec3 gravity{0, -9.8f, 0}; Config cfg;
  std::vector<Body> bodies; std::unordered_map<uint64_t, JointRT> joints; std::unordered_map<uint64_t, WheelRT> wheels;
  std::function<void(Node* who, const char* signal, Node* other)> emit;   // body_entered / body_exited / area_entered / area_exited / broken
  void sync(Node* root);                       // привести тела в соответствие с деревом сцены (трогает только изменившиеся)
  void step(float dt);
  bool moveAndSlide(Node* n, float dt);        // CharacterBody3D: velocity → движение со скольжением, ступеньками и платформами
  void clear();                                // забыть всё (смена сцены): узлы уже могут быть удалены
  void forgetFreed();                          // убрать тела узлов с флагом freed — до уничтожения узлов
  void stepFluids(Node* root, float dt);       // жидкость и газ (Fluid3D): частицы обтекают тела и толкают их
  Body* body(const Node* n); State& st(const Node* n);
  std::vector<Node*> overlapping(Node* area) const;
  // импульс J в точке at (смещение от начала тела, в мировых осях) и угловой импульс
  void applyImpulse(Node* n, vec3 J, vec3 at = {}, vec3 angular = {});
  int explode(vec3 center, float radius, float impulse, float upBias = .3f, uint32_t mask = ~0u, bool characters = true);   // сколько тел задето
  bool ghosts = false;   // лучи и пробные фигуры проходят сквозь персонажей (карта толпы)
  bool raycast(vec3 from, vec3 to, Hit& h, const std::vector<uint64_t>& exclude = {}, uint32_t mask = ~0u) const;
  bool sphereCast(vec3 from, vec3 to, float r, Hit& h, const std::vector<uint64_t>& exclude = {}, uint32_t mask = ~0u) const;
  bool cast(const Shape& s, vec3 d, Hit& h, const std::vector<uint64_t>& exclude = {}, uint32_t mask = ~0u) const;          // любая форма летит на d
  std::vector<Node*> overlap(Shape s, uint32_t mask = ~0u) const;
  std::vector<Node*> overlapSphere(vec3 c, float r, uint32_t mask = ~0u) const;
  std::vector<Node*> overlapBox(const mat4& xf, vec3 half, uint32_t mask = ~0u) const;
  int awake = 0, contacts = 0, colors = 0, lastLanes = 1;   // для диагностики: сколько тел и контактов считалось, цветов и потоков

  // внутреннее
  BoxTree tree; std::vector<Near> hot; std::vector<int> spare; const Node* root = nullptr; uint64_t seen = 0; uint32_t epoch = 0;
  World(); ~World(); World(World&&); World& operator=(World&&); std::unique_ptr<Solver> sv;
  uint64_t key(int i) const { return (uint64_t)bodies[i].gen << 32 | (uint32_t)i; }
  Body* at(uint64_t k) { uint32_t i = (uint32_t)k; return k && i < bodies.size() && bodies[i].gen == k >> 32 && bodies[i].n ? &bodies[i] : nullptr; }
  void gather(Node* root); bool refresh(Body& b); void build(Body& b); void place(Body& b); void readProps(Body& b); void release(int i);
  void link(int i, float margin); void unlink(int i); void wake(const AABB& q); void areas(); void solveRigid(float dt); void zones(float dt); bool wire(JointRT& J); void vehicle(Body& b, float dt);
};
mat4 unscaled(const mat4& G, vec3& scale);                          // положение и поворот без масштаба
void shapeLines(const Node* shape, std::vector<vec3>& lines);       // каркас формы для редактора: точки отрезков в мире
}
