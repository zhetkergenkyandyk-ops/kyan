// Quanta: простая физика в духе Godot — StaticBody3D, CharacterBody3D (move_and_slide), RigidBody3D, Area3D, лучи
#pragma once
#include "../scene/node.h"
#include <vector>
#include <map>
#include <set>
#include <unordered_map>
#include <memory>
#include <functional>

namespace phys {
struct TriMesh;
struct Shape {
  int type = 0;            // 0 коробка, 1 сфера, 2 капсула (ось Y), 3 цилиндр (как капсула), 4 треугольники
  mat4 R;                  // мировое положение и поворот (без масштаба)
  vec3 half{.5f, .5f, .5f}; float r = .5f, h = 2;   // размеры с учётом масштаба
  AABB box; std::shared_ptr<TriMesh> tm;
  Node* node = nullptr;    // CollisionShape3D
};
struct Body {
  Node* n = nullptr; int kind = 0;   // 0 статическое, 1 персонаж, 2 твёрдое, 3 область; -1 — узел удалён (тело ждёт sync)
  std::vector<Shape> shapes; AABB box;
  std::vector<uint64_t> stamp;       // из чего собрано: узлы, их id и версии (ver/tver) — совпало, и sync тело не пересобирает
  bool dirty = false;                // формы сдвинуты шагом — при sync пересобрать
  // свойства тела на время одного step (скрипты внутри шага не работают, поэтому читаются один раз, а не на каждый контакт)
  float mass = 1, bounce = 0, friction = 1, gscale = 1, damp = 0; bool freeze = false; uint32_t pstep = 0;
  uint32_t layer = 1, mask = 1;      // слой и маска столкновений (обновляются в sync)
  vec3 cv, cw;                       // StaticBody3D: скорость и вращение поверхности (конвейер, карусель)
};
// столкновение: слой одного входит в маску другого
inline bool layersHit(const Body& a, const Body& b) { return (a.layer & b.mask) || (b.layer & a.mask); }
// точные настройки решателя (Проект → Настройки → Физика)
struct Config {
  int substeps = 4;              // подшагов на шаг физики
  int iterations = 1;            // проходов решателя контактов на подшаг
  int relaxIterations = 1;       // проходов «расслабления» (без выталкивания) на подшаг
  float contactHz = 30;          // жёсткость контактов между подвижными телами, Гц (с неподвижными — вдвое выше)
  float contactDamping = 10;     // затухание контактов (безразмерное, 1 — критическое)
  float maxPush = 3;             // наибольшая скорость выталкивания из проникновения, м/с
  float restitutionThreshold = 1;// упругость действует при скорости удара выше этой, м/с
  float speculativeMargin = .02f;// запас поиска контактов, м
  bool sleeping = true;          // засыпание покоящихся тел
  float sleepTime = .5f;         // сколько секунд тело должно почти не двигаться, чтобы заснуть
  float sleepLinear = .06f, sleepAngular = .08f;   // пороги скорости для сна, м/с и рад/с
  float jointHz = 60;            // жёсткость суставов (шарниров, ползунов, сварки), Гц — выше: твёрже, нужно больше подшагов
  float jointDamping = 2;        // затухание суставов (безразмерное, 1 — критическое)
  bool jointWarmStart = true;    // накопленные импульсы суставов переносятся в следующий шаг (цепи и мосты не провисают)
  float maxLinearVelocity = 1000;// общий предел скорости тел, м/с (защита от «взрывов» симуляции)
};
// сустав: соединяет два тела (или тело и мир) — шарнир, ось, ползун, конус, сварка, пружина, 6 степеней свободы
struct JointAxis {               // одна степень свободы сустава в его осях
  uint8_t mode = 1;              // 0 свободно, 1 закреплено, 2 в пределах (lo..hi)
  float lo = 0, hi = 0;
  bool spring = false; float springHz = 2, springZeta = .5f, rest = 0;   // пружина к положению rest
  bool motor = false; float motorV = 0, motorMax = 0;                    // мотор: целевая скорость и наибольшая сила/момент
  float P = 0, Plo = 0, Phi = 0, Ps = 0, Pm = 0;                         // накопленные импульсы
};
struct JointRT {                 // постоянное состояние сустава между шагами
  uint64_t a = 0, b = 0; uint32_t tver = 0; bool valid = false, broken = false;
  vec3 la, lb; quat qa, qb;      // точка и оси сустава в системах тел A и B (B = 0 — мир)
  JointAxis lin[3], ang[3];      // накопленные импульсы (тёплый старт)
  float Pd = 0, Pdl = 0, Pdh = 0;// пружина-расстояние (SpringJoint3D)
  float force = 0, torque = 0;   // нагрузка за прошлый шаг (Н, Н·м) — для разрушения и для Lua
  float len0 = 0;                // SpringJoint3D: расстояние между точками в момент соединения
};
struct WheelRT { bool init = false; vec3 restPos, restRot, restScale; float spin = 0, steer = 0, comp = 0; bool contact = false; float rpm = 0, skid = 0; Node* ground = nullptr; };
struct State {               // состояние тела между шагами
  bool onFloor = false, onWall = false, onCeil = false; vec3 floorN{0, 1, 0}, wallN; int sleep = 0; uint64_t floorId = 0;   // на чём стоит (движущаяся платформа везёт)
  std::vector<uint64_t> overlaps, touching; vec3 angVel;   // id тел, по возрастанию
};
struct Hit { vec3 pos, normal; Node* collider = nullptr; float t = 0; };
struct BoxTree {             // BVH по коробкам статических тел: отбор кандидатов без перебора всех тел
  struct N { AABB b; float m = 0; int l = -1, r = -1, first = 0, count = 0; };   // m — наибольший запас на округление среди тел узла (для лучей)
  std::vector<N> nodes; std::vector<int> idx;
};

struct World {
  vec3 gravity{0, -9.8f, 0}; Config cfg;
  std::vector<Body> bodies; std::map<uint64_t, State> state;
  std::function<void(Node* who, const char* signal, Node* other)> emit;   // body_entered / body_exited
  void sync(Node* root);                       // собрать тела и формы из дерева (неизменившиеся тела берутся готовыми)
  void step(float dt);                         // твёрдые тела и области
  bool moveAndSlide(Node* n, float dt);        // CharacterBody3D: velocity → движение со скольжением
  bool raycast(vec3 from, vec3 to, Hit& h, const std::vector<uint64_t>& exclude = {}, uint32_t mask = 0xFFFFFFFFu) const;
  void refreshParams();                        // слои, маски, скорость поверхностей — из свойств узлов
  std::vector<Node*> overlapping(Node* area) const;
  State& st(Node* n) { return state[n->id]; }
  Body* body(Node* n);
  void clear();                                // забыть все тела и состояния (смена сцены, остановка): узлы сцены уже удалены
  void forgetFreed();                          // убрать тела узлов с флагом freed — вызывать до того, как узлы уничтожены
  // движущиеся тела (AnimatableBody3D): положение в конце прошлого шага — персонаж на таком теле едет вместе с ним
  std::unordered_map<uint64_t, mat4> platG; void notePlatforms();

  // внутреннее: прошлый список тел (для повторного использования), поиск по id и по узлу, BVH статики
  std::vector<Body> prev; std::vector<uint64_t> scratch; size_t stateSeen = 0;
  struct SyncItem { Node* n = nullptr; int kind = 0, src = -1, wasKind = -2; bool wasEmpty = true; uint8_t mode = 2; std::vector<uint64_t> stamp; Body fresh; };   // mode: 0 взять готовое, 1 собрано в потоке, 2 собрать в sync
  std::vector<SyncItem> items;
  std::unordered_map<uint64_t, int> index; std::unordered_map<const Node*, int> where; bool dupIds = false;
  BoxTree statics; std::vector<int> dyn; bool staticMoved = false;
  // широкая фаза подвижных тел: равномерная сетка по коробкам с запасом. Тело, вышедшее за свою коробку, попадает в loose
  // (их перебирают всегда) — поэтому кандидаты те же, что у полного перебора, а сетка перестраивается лениво (после sync).
  struct DynGrid {
    float inv = .5f; bool built = false;
    std::vector<std::pair<uint64_t, int>> ent;   // (ключ ячейки, тело), по ключу
    std::vector<AABB> reg; std::vector<uint8_t> st;   // по индексу тела: коробка в сетке; 0 — не в сетке, 1 — в сетке, 2 — loose
    std::vector<int> loose; std::vector<uint32_t> mark; uint32_t stamp = 0;
  };
  mutable DynGrid grid; uint32_t stepNo = 0;
  void buildGrid() const;
  void noteMoved(int bi);                      // формы тела сдвинуты шагом: если вышло из своей коробки — в loose
  void reindex();
  void buildTree();
  void candidates(const AABB& q, int skip, std::vector<int>& out) const;   // тела (не области), чья коробка пересекает q, по возрастанию индекса
  template <class F> void eachById(uint64_t id, F&& f) const;

  // многопоточный шаг: пространство режется на полосы вдоль самой длинной оси, ширина полосы не меньше коробки тела
  // с запасом на движение за шаг. Тело целиком в полосе k — «нутро» k, на границе k и k+1 — «стык» k. Тела нутра
  // достают только до своей полосы и соседних стыков, стыки — до двух полос и соседних стыков. Поэтому за пять
  // проходов (нутро чётных полос, нечётных, стыки k mod 3 = 0, 1, 2) все задачи одного прохода не пересекаются
  // и считаются в разных потоках. Порядок тел задан полосами, а не числом потоков: на 2 и на 16 ядрах — тот же итог.
  struct Lane { std::vector<int> cand, loose; std::vector<uint32_t> mark; uint32_t stamp = 0; };
  std::vector<Lane> lanesMT; std::vector<int> reg, regOrder, regStart; std::vector<AABB> ebox; std::vector<uint8_t> esc, done;
  std::vector<State*> stp; std::vector<std::vector<uint64_t>> touchMT; std::vector<std::vector<std::pair<uint64_t, Node*>>> areaMT;
  float mtMargin = 1;                          // растёт, если тело вышло за свою коробку с запасом
  int lastRegions = 0, lastLanes = 1;          // для диагностики: сколько полос и потоков было в прошлом шаге
  void candidatesMT(const AABB& q, int skip, int my, Lane& L, std::vector<int>& out) const;
  // твёрдые тела: 6 степеней свободы (центр масс, поворот, инерция), многоточечные контакты, мягкий шаг с подшагами,
  // трение с конусом, упругость, сопротивление качению, тёплый старт, острова и сон
  struct Rigid; struct RigidDel { void operator()(Rigid* r) const; };
  std::unique_ptr<Rigid, RigidDel> rg;
  void stepRigid(float dt);
  // импульс J в точке at (смещение от начала тела, в мировых осях) и угловой импульс — меняют линейную и угловую скорость
  void applyImpulse(Node* n, vec3 J, vec3 at = {}, vec3 angular = {});
  // суставы (Joint3D) и колёса машин: собираются при sync, решаются вместе с контактами
  std::vector<Node*> jointNodes; std::unordered_map<uint64_t, JointRT> joints; std::unordered_map<uint64_t, WheelRT> wheels;
  // взрыв: импульс твёрдым телам в радиусе (спадает к краю), персонажи получают скорость; возвращает число задетых тел
  int explode(vec3 center, float radius, float impulse, float upBias = .3f, uint32_t mask = 0xFFFFFFFFu, bool characters = true);
  // фигура-зонд: какие тела пересекает сфера / коробка в точке (без сдвига) — для «ShapeCast», ближнего боя, проверок места
  std::vector<Node*> overlapSphere(vec3 c, float r, uint32_t mask = 0xFFFFFFFFu) const;
  std::vector<Node*> overlapBox(const mat4& xf, vec3 half, uint32_t mask = 0xFFFFFFFFu) const;
  // луч-«толстый»: сфера радиуса r летит от from к to; первое касание
  bool sphereCast(vec3 from, vec3 to, float r, Hit& h, const std::vector<uint64_t>& exclude = {}, uint32_t mask = 0xFFFFFFFFu) const;
  // жидкость и газ (Fluid3D): шаг частиц тем же шагом, что и физика; частицы обтекают тела и толкают их
  void stepFluids(Node* root, float dt);
};
// формы для отрисовки в редакторе (каркас): точки отрезков в мировых координатах
void shapeLines(const Node* shape, std::vector<vec3>& lines);
}
