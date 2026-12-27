// Экосистема: виды, строение тела, повадки, охота, стада, раны и туши. Только расчёты, без графики —
// поэтому её можно часами гонять в --simtest на настоящих планетах.
#pragma once
#include "gait.h"
#include "planet.h"
#include <memory>
#include <map>
#include <unordered_map>

struct Bone { vec3 a, b; float ra = .1f, rb = .1f; };

enum Tactic { TC_HERD, TC_PACK, TC_STALKER, TC_APEX, TC_NIGHT, TC_DIVER, TC_FLOCK, TC_SOARER, TC_SHOAL, TC_SHARK, TC_LEVIATHAN, TC_JELLY, TC_COUNT };
enum BState { BS_IDLE, BS_WALK, BS_GRAZE, BS_DRINK, BS_SLEEP, BS_FLEE, BS_DEFEND, BS_STALK, BS_ROAR, BS_CHASE, BS_CIRCLE, BS_WINDUP, BS_POUNCE, BS_EAT, BS_DEAD, BS_COUNT };
enum CallKind { CALL_VOICE, CALL_GROWL, CALL_ROAR, CALL_DEATH };
const char* stateName(int s);
const char* tacticName(int t);

// телосложение: по нему видно, чего от зверя ждать. Травоядные — копыта и глаза по бокам, хищники — когти, клыки и взгляд вперёд
enum Form { FM_GRAZER, FM_ANTLER, FM_SHELL, FM_LONGNECK, FM_TUSKER, FM_SPINY, FM_RUNNER, FM_CRESTED,   // травоядные
            FM_CAT, FM_WOLF, FM_BEAR, FM_RAPTOR, FM_CRAWLER, FM_SABRE,                                   // хищники
            FM_OTHER,
            FM_HOPPER, FM_MAMMOTH, FM_FRILL, FM_CAMEL, FM_STILT,   // ещё травоядные
            FM_CROC, FM_SCORPION, FM_HYENA, FM_GORILLA,            // ещё хищники
            FM_COUNT };
const char* formName(int f);
// чем травоядное отвечает
enum Defense { DF_FLEE, DF_CHARGE, DF_KICK, DF_ARMOR, DF_SPINES, DF_MOB };

// что вид понял о человеке по его поступкам (всё 0..1); переживает перелёты и сохраняется
struct Memory {
  float fear = 0;    // человек убивает и ранит
  float anger = 0;   // пора давать отпор
  float trust = 0;   // спокойно стоит рядом и кормит
  float guns = 0;    // знает, что такое выстрел: уклоняется и заходит со спины
  float fire = 0;    // сигнальные огни не так уж страшны
  float chase = 0;   // человек убегает — значит, добыча
  int told = 0;      // о чём человеку уже сообщили (биты)
};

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
  int form = FM_OTHER, defense = DF_FLEE;
  float aggression = .5f, caution = .5f;    // нрав вида: как охотно нападает и как легко отступает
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
// редкие рецессивные мутации: проявляются, только если достались от обоих родителей
enum Mutation { MR_ALBINO, MR_MELANIN, MR_GIANT, MR_DWARF, MR_WOOLLY, MR_COUNT };
const char* mutationName(int m);
struct Gamete { Genes g; uint8_t rec = 0; };
// двойной набор: по одному от матери и отца
struct Dna {
  Genes a, b; uint8_t ra = 0, rb = 0;
  Gamete gamete(Rng& r, float mutation = .035f) const;   // признаки расходятся по Менделю, каждый раз по-своему
  Genes express() const;                                  // что видно в самом звере
  int shown() const { return ra & rb; }
  int hidden() const { return ra ^ rb; }                  // носитель
};
enum DeathCause { DIE_HUNTED, DIE_HUMAN, DIE_STARVE, DIE_THIRST, DIE_WEATHER, DIE_AGE, DIE_EXHAUST, DIE_SICK, DIE_COUNT };
const char* deathName(int c);

struct Lineage {   // летопись вида на этой планете
  Genes founder, now;                     // предки и живущие сейчас (средние)
  float idealCoat = .5f, idealShade = .5f, idealSize = 1;   // что выгодно на этой планете
  int adapted = 0;                        // поколений отбора до нашей посадки
  int generation = 0, born = 0, died[DIE_COUNT] = {};
  int alive = 0, sickNow = 0, mutants = 0, peak = 0;   // перепись
  std::vector<uint8_t> history;                        // численность за последнее время (раз в 20 с)
  std::vector<Genes> pool;                // генофонд: отсюда берутся пришлые
};

struct Wound { int bone = 0; vec3 at; float r = .08f; };   // в пространстве позы привязки

struct Beast {
  int kind = 0; vec3 pos, goal, home; float yaw = 0, pitch = 0, speed = 0, phase = 0, timer = 0, head = 0, call = 5, bite = 0, hp = 30, t = 0;
  int state = BS_IDLE;
  std::vector<mat4> bones; mat4 M, prevM; bool fresh = true;
  gait::State gait; float acc = 0;          // физика походки под управлением нейросети
  float hunger = .4f, thirst = .3f, fatigue = 0, stamina = 1, age = 1, think = 0, crouch = 0, leap = -1, cool = 0, stun = 0;
  float meat = 0, deadFor = 0, bleed = 0, watched = 0, lie = 0, drip = 0;
  float orbit = 0;                          // угол при кружении вокруг жертвы
  float roll = 1;                           // на какой бок падает туша: раны остаются сверху
  int target = -2;                          // -1 — человек, -2 — никто, иначе номер особи
  float curious = 0;                        // идёт на шум: сколько ещё проверяет
  bool marked = false;                      // ранен человеком
  bool gone = false, struck = false, snap = true;   // туша убрана (место свободно); удар в этом прыжке уже был; поза без сглаживания
  Genes gene;                               // проявленные признаки
  Dna dna, sire;                            // свой набор генов и набор отца будущих детёнышей
  float sick = 0, fed = 0;                  // сколько ещё болеть; сколько добычи съедено (хищнику нужно для потомства)
  bool immune = false;                      // переболел
  void setGenes(const Genes& g) { gene = g; dna.a = dna.b = g; dna.ra = dna.rb = 0; }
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
  bool ranged = false, armed = false, running = false;   // что в руках и бежит ли
  float stealth = 1;                                     // камуфляж: во столько раз хуже заметен
  bool repel = false;                                    // пахнет отпугивающей травой: первым никто не нападёт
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
  std::map<uint32_t, Memory> memory;        // по виду (uid); не очищается при смене планеты
  std::vector<std::string> lessons;         // что звери только что поняли — сказать человеку
  float thorns = 0;                         // сколько человек укололся об иглы (забирает игра)
  void outbreak(int kind);                  // вспышка болезни в стаде
  void census();
  float season01 = 1;                       // как растёт трава (от времени года)
  float molt = 0;                           // зимняя шуба: прибавка к меху по сезону
  Memory& mind(int kind) { return memory[kinds[(size_t)kind].uid]; }
  std::string memoryText(int kind) const;
  float exposure(const Beast& b) const;     // насколько мех не по погоде: больше .35 — зверь гибнет
  const char* ailment(const Beast& b) const; // что с ним не так (nullptr — здоров)
  bool feed(int i);                         // угостить плодами: доверие растёт
  void prick(vec3 mid, vec3 half, float dt); // колья: ранят хищника, прижавшегося к отрезку mid±half
  void lure(vec3 at, float range);          // приманка: хищники идут на запах
  void blast(vec3 at, float radius, float damage, const Prey& me);   // взрыв заряда человека
  void stunAround(vec3 at, float radius, float seconds);
  bool turretShot(vec3 from, float range, float damage, const Prey& me, vec3& hit);   // турель бьёт хищника или нападающего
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
  float learnT = 0, airT = 20, deathNewsT = 0, healthT = 1, censusT = 20;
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

BeastKind planKind(const PlanetDesc& d, int diet, int tactic, uint32_t seed, bool big = false, int form = -1);
BeastKind planWater(const PlanetDesc& d, int tactic, uint32_t seed);
bool liquidWater(const PlanetDesc& d);      // вода не замёрзла и это не лава
float waterDepthFor(int tactic);
std::string evolvedText(const Lineage& L);   // чем нынешние отличаются от предков
