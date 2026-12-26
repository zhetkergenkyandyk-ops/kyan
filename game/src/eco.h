// Экосистема: виды, строение тела, повадки, охота, стада, раны и туши. Только расчёты, без графики —
// поэтому её можно часами гонять в --simtest на настоящих планетах.
#pragma once
#include "gait.h"
#include "planet.h"
#include <memory>
#include <unordered_map>

struct Bone { vec3 a, b; float ra = .1f, rb = .1f; };

enum Tactic { TC_HERD, TC_PACK, TC_STALKER, TC_APEX, TC_NIGHT, TC_DIVER, TC_FLOCK, TC_SOARER, TC_SHOAL, TC_SHARK, TC_LEVIATHAN, TC_JELLY, TC_COUNT };
enum BState { BS_IDLE, BS_WALK, BS_GRAZE, BS_DRINK, BS_SLEEP, BS_FLEE, BS_DEFEND, BS_STALK, BS_ROAR, BS_CHASE, BS_CIRCLE, BS_WINDUP, BS_POUNCE, BS_EAT, BS_DEAD, BS_COUNT };
enum CallKind { CALL_VOICE, CALL_GROWL, CALL_ROAR, CALL_DEATH };
const char* stateName(int s);
const char* tacticName(int t);

struct BeastKind {
  std::string name, role, traits, advice;   // для сканера
  int diet = 0;                             // 0 травоядное, 1 хищник, 2 летун, 3 водное
  int tactic = TC_HERD;
  uint32_t seed = 0, uid = 0;               // uid — для базы сканера
  int legs = 4; float size = 1, speed = 2, run = 5, stride = 1, hipY = 1, bodyLen = 1, hp = 30, bite = 8;
  float bodyR = .2f, headR = .1f, legR = .05f, legLen = .7f;
  std::vector<Bone> bones;                  // в позе привязки; смотрит в +Z
  struct Leg { int bone; vec3 hip, foot, pole; float l1, l2, phase; };
  std::vector<Leg> leg;
  float voice = 1;                          // высота голоса
  gait::Body body;                          // пропорции для походки
  float sight = 40;                         // дальность зрения, м
  int meat = 2;                             // порций биомассы в туше
  bool nocturnal = false, defends = false;  // ночной; отбивается, когда ранен
  int count = 6;                            // сколько особей держится в округе
  float threat() const;                     // 0..1 — насколько опасен
};

struct Ragdoll;

// Наследуемые признаки. Множители — 1 как у вида в среднем; остальное — 0..1.
// Отбор никем не задан: кто не замёрз, не голодал и не попался хищнику, тот и оставляет потомство.
struct Genes {
  float size = 1, speed = 1, sense = 1, metab = 1, fert = 1;
  float coat = .5f;    // густота меха и жира
  float shade = .5f;   // светлота окраса: от него зависит, заметен ли зверь на этой земле
  float bold = .5f;    // смелость: подпускает ближе и дольше дерётся
  static constexpr int N = 8;
  float& at(int i) { return (&size)[i]; }
  float at(int i) const { return (&size)[i]; }
  static const char* name(int i);
  static Genes mix(const Genes& a, const Genes& b, Rng& r, float mutation = .05f);   // потомок: от каждого из родителей + мутации
  void clamp();
};
enum DeathCause { DIE_HUNTED, DIE_HUMAN, DIE_STARVE, DIE_THIRST, DIE_WEATHER, DIE_AGE, DIE_COUNT };
const char* deathName(int c);

struct Lineage {   // летопись вида на этой планете
  Genes founder, now;                     // предки и живущие сейчас (средние)
  float idealCoat = .5f, idealShade = .5f, idealSize = 1;   // что выгодно на этой планете
  int adapted = 0;                        // поколений отбора до нашей посадки
  int generation = 0, born = 0, died[DIE_COUNT] = {};
  std::vector<Genes> pool;                // генофонд: отсюда берутся пришлые
};

struct Wound { int bone = 0; vec3 at; float r = .08f; };   // в пространстве позы привязки

struct Beast {
  int kind = 0; vec3 pos, goal, home; float yaw = 0, pitch = 0, speed = 0, phase = 0, timer = 0, head = 0, call = 5, bite = 0, hp = 30, t = 0;
  int state = BS_IDLE;
  std::vector<mat4> bones; mat4 M, prevM; bool fresh = true;
  gait::State gait; float acc = 0;          // физика походки под управлением нейросети
  float hunger = .4f, thirst = .3f, stamina = 1, age = 1, think = 0, crouch = 0, leap = -1, cool = 0, stun = 0;
  float meat = 0, deadFor = 0, bleed = 0, watched = 0, lie = 0, drip = 0;
  float orbit = 0;                          // угол при кружении вокруг жертвы
  float roll = 1;                           // на какой бок падает туша: раны остаются сверху
  int target = -2;                          // -1 — человек, -2 — никто, иначе номер особи
  float curious = 0;                        // идёт на шум: сколько ещё проверяет
  bool marked = false;                      // ранен человеком
  bool gone = false, struck = false, snap = true;   // туша убрана (место свободно); удар в этом прыжке уже был; поза без сглаживания
  Genes gene, sire;                         // свои признаки и признаки отца будущих детёнышей
  bool female = false;
  int generation = 0, mother = -1; uint32_t motherLife = 0;
  float years = 0, lifespan = 800, pregnant = -1, breedCool = 60;   // секунды: прожито, отпущено, до родов, до новой пары
  uint8_t cause = DIE_HUNTED;               // отчего умер (или умрёт от нынешней раны)
  std::shared_ptr<Ragdoll> rag;             // тело мёртвого зверя
  std::vector<Wound> wounds; uint32_t woundRev = 0, life = 1;   // life растёт при каждом новом рождении на этом месте
  float scale() const { return (.5f + .5f * age) * gene.size; }
  bool alive() const { return !gone && state != BS_DEAD; }
};

struct Prey {                               // человек, как его видят звери
  vec3 pos, look{0, 0, -1}; bool outside = false, crouch = false; float noise = 8, health = 100;
};
struct Flare { vec3 pos, vel; float left = 25; bool landed = false; };

struct Ecosystem {
  struct Call { vec3 pos; float pitch; int kind; };
  struct Events {
    float damage = 0; int attacker = -1;    // урон человеку за шаг и вид напавшего
    int hunters = 0; float nearest = 1e9f; vec3 nearestPos; int nearestKind = -1;   // кто охотится на человека
  };
  std::vector<BeastKind> kinds;
  std::vector<Beast> beasts;
  std::vector<Call> calls;                  // крики за последний шаг — для звука
  std::vector<Flare> flares;
  std::vector<vec3> lamps;             // прожекторы базы: к свету хищники не подходят
  struct Blood { vec3 pos, dir; float amount; };   // звуки и кровь копятся до тех пор, пока их не заберут
  std::vector<Blood> blood;                 // где за шаг пролилась кровь (укусы, капли из ран)
  std::vector<vec3> shore;                  // водопои
  float grace = 60;                         // столько секунд после высадки никто не нападает первым
  float calm = 0, nextHunt = 60;            // передышка между нападениями; когда кто-то придёт проверить человека
  int statKills = 0, statBirths = 0, statAttacks = 0, statHunts = 0;
  std::vector<Lineage> lines;               // по одной на вид
  float gravity = 1, temperature = 15;      // мир, к которому приспосабливаются
  float vision = 1, rain = 0, growClock = 0;   // погода: дальность чутья и дождь, от которого отрастает трава
  float maxHp(const Beast& b) const { return kinds[b.kind].hp * b.gene.size * b.gene.size; }
  float mobility(const Beast& b) const;     // насколько быстрее или медленнее среднего
  float visibility(const Beast& b) const;   // насколько заметен на этой земле (1 — сливается)
  float thermalStress(const Beast& b) const;   // 0 — мех по погоде
  float grassAt(vec3 p) const;              // сколько травы осталось в этом месте, 0..1
  void meanGenes();

  void spawn(const Planet& p);
  void clear();
  // цепочка событий: что случилось из-за человека (копится, пока не заберут)
  struct Chain { int heard = 0, scented = 0, fled = 0, bledOut = 0; } chain;
  void noise(vec3 at, float loud);          // выстрел или бур: травоядные бегут, хищники идут посмотреть
  Events update(const Planet& p, float dt, const Prey& me, bool night);

  struct Hit { int beast = -1, bone = 0; vec3 point; float dist = 0; };
  mat4 drawMatrix(const Beast& b) const;    // с учётом лежащей туши и прыжка
  bool raycast(vec3 eye, vec3 dir, float range, Hit& out, float fatten = 0) const;
  // ранить; fromPlayer — человек (звери отвечают или бегут). Возвращает true, если убил
  bool wound(const Hit& h, vec3 dir, float damage, float stun, bool fromPlayer, const Prey& me);
  bool harvest(int i);                      // срезать порцию биомассы с туши
  int alive(int diet) const;

  Rng rng{1};
private:
  float time = 0, birthTimer = 30, respawnTimer = 30, packTurn = 0;
  bool hadHunters = false;
  void place(const Planet& p, Beast& b, vec3 around, float r0, float r1);
  void addBeast(const Planet& p, int kind, vec3 around, float r0, float r1, float age);
  void revive(const Planet& p, Beast& b, vec3 around, float r0, float r1, float age);
  void think(const Planet& p, int i, const Prey& me, bool night);
  void act(const Planet& p, int i, float dt, const Prey& me, Events& ev);
  void move(const Planet& p, Beast& b, const BeastKind& k, float dt, float want, const Prey& me);
  void kill(int i, int cause);
  std::unordered_map<uint64_t, std::pair<float, float>> grass;   // выеденные участки: остаток и когда считали
  void graze(vec3 at, float amount);
  void breed(const Planet& p);
  void preadapt(const PlanetDesc& d, int kind);
  Genes sample(int kind);
  float breedT = 0;
  void bite(int attacker, int victim, float damage);
  void flock(const Planet& p, int i, float dt, const Prey& me, Events& ev);
  void swim(const Planet& p, int i, float dt, const Prey& me, Events& ev);
  bool findWater(const Planet& p, vec3 around, float r0, float r1, float minDepth, vec3& out);
  void waterTick(const Planet& p, const Prey& me);
  float waterT = 0;
};

BeastKind planKind(const PlanetDesc& d, int diet, int tactic, uint32_t seed, bool big = false);
BeastKind planWater(const PlanetDesc& d, int tactic, uint32_t seed);
bool liquidWater(const PlanetDesc& d);      // вода не замёрзла и это не лава
float waterDepthFor(int tactic);
std::string evolvedText(const Lineage& L);   // чем нынешние отличаются от предков
