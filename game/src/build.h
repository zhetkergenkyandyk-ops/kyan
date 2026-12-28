// Стройка: модули баз на сетке 4×3×4 м — на планетах и в открытом космосе.
// База держит энергию, отсеки дают воздух и укрытие, устройства — воду, еду, кислород и свет.
#pragma once
#include "assets.h"
#include "systems.h"
#include <memory>

enum Module { MD_FOUNDATION, MD_ROOM, MD_WALL, MD_SOLAR, MD_O2GEN, MD_WATER, MD_GARDEN, MD_LIGHT,
              MD_CAMPFIRE, MD_BED, MD_PLOT, MD_HUT, MD_FENCE, MD_SPIKES, MD_WELL, MD_TOTEM, MD_BASE_COUNT };   // деревянное: без железа и без энергии
constexpr int MD_EXTRA = 100, MD_COUNT = MD_BASE_COUNT + MD_EXTRA;   // остальные — таблицей в build_extra.cpp
bool edgeModule(int t);      // стоят на краю клетки
bool floorModule(int t);     // пол: на него ставятся другие
inline bool roomModule(int t) { return t == MD_ROOM || t == MD_HUT; }     // в них можно войти
struct ModuleDef { const char *name, *info; Cost need[3]; float power; };   // power: + даёт, − берёт (ед./с)
const ModuleDef& moduleDef(int t);

bool hangModule(int t);      // навеска на стену: место не занимает
bool roofModule(int t);      // крыша со скатом: ставится клеткой выше стен
bool looseModule(int t);     // мебель и мелкие устройства: ставятся куда угодно внутри клетки
struct Piece {
  int type = 0, gx = 0, gy = 0, gz = 0, rot = 0; float stored = 0;   // stored у двери — открыта ли
  float aim = 0;             // куда смотрит турель; у двери — насколько открыта
  float ox = 0, oz = 0;      // сдвиг мебели от середины клетки
  float born = 1;            // 0..1 — собирается на глазах
};

struct Base {
  int sx = 0, sy = 0, planet = -1;   // система; planet −1 — станция в открытом космосе
  vec3 anchor{0};                    // пол клетки (0,0,0): в мире планеты или в системе
  float charge = 40;
  std::vector<Piece> pieces;
  float gen = 0, use = 0; bool powered = true;   // посчитано за кадр
  float capacity() const;
};

// куда поставить модуль: всё нужное, чтобы нарисовать призрак и построить
struct Spot { bool ok = false, fresh = false; int base = -1; vec3 anchor{0}; Piece p; const char* why = ""; };

struct Builder {
  static constexpr float CELL = 4, FLOOR = 3, REACH_NEW = 60;
  bool fire = true;   // в здешнем воздухе есть чему гореть
  mutable bool inHut = false;   // последнее inside(): это деревянная хижина или свой дом
  mutable bool sealedHouse = false;   // свой дом без открытых проёмов: с кислородной станцией держит воздух
  std::vector<Base> bases;

  // база в этой системе и на этом месте (planet −1 — космос)
  static bool here(const Base& b, int sx, int sy, int planet) { return b.sx == sx && b.sy == sy && b.planet == planet; }
  static vec3 cellPos(const vec3& origin, const Piece& p) { return origin + vec3(p.gx * CELL + p.ox, p.gy * FLOOR, p.gz * CELL + p.oz); }
  int find(const Base& b, int gx, int gy, int gz) const;       // не стена
  bool isRoom(const Base& b, int gx, int gy, int gz) const;
  bool has(const Base& b, const Piece& at, int type) const;     // есть ли в той же клетке модуль этого вида

  // прицел: куда встанет модуль. origin(i) — мировое положение якоря базы i в текущей системе отсчёта.
  // ground — высота земли (nullptr в космосе), liquid — уровень воды или −1e9
  struct Query {
    vec3 eye, look; int sx, sy, planet, type, rot;
    float (*ground)(const void*, float, float) = nullptr; const void* ctx = nullptr; float liquid = -1e9f;
    vec3 spaceShift{0};   // космос: мир = место в системе − spaceShift
  };
  Spot aim(const Query& q) const;
  void place(const Spot& s, const Query& q);
  // луч по модулям: какой ближайший под взглядом (база, модуль, нормаль грани); false — никакой
  bool pick(int sx, int sy, int planet, vec3 eye, vec3 look, float reach, vec3 spaceShift, int& base, int& piece, vec3* normal = nullptr, float* dist = nullptr) const;
  void remove(int base, int piece);

  vec3 origin(const Base& b, vec3 spaceShift) const { return b.planet < 0 ? b.anchor - spaceShift : b.anchor; }
  // пол под точкой (самый высокий не выше y+0.6); −1e9 — под ногами ничего построенного
  float floorAt(int sx, int sy, int planet, vec3 p, vec3 spaceShift) const;
  // выталкивает шар (ноги p, высота h) из стен, полов и устройств
  void collide(int sx, int sy, int planet, vec3& p, float radius, float height, vec3 spaceShift, vec3* vel = nullptr) const;
  // внутри жилого отсека? возвращает базу или −1
  int inside(int sx, int sy, int planet, vec3 eye, vec3 spaceShift) const;
  float nearestDist(int sx, int sy, int planet, vec3 p, vec3 spaceShift) const;

  // свой дом: стены, двери и крыша вокруг клетки замкнуты; closed — ещё и без открытых проёмов
  bool house(const Base& b, int gx, int gy, int gz, bool& closed) const;
  bool doorAt(const Piece& p) const;
  // энергия, вода, теплицы
  void tick(float dt, float sun, float humidity, int sx, int sy, int planet, float wind = 3);

  void init(); void release();
  void draw(Frame& f, const Base& b, vec3 origin, float time, float (*ground)(const void*, float, float) = nullptr, const void* ctx = nullptr, float night = 0);
  void effects(Frame& f, float time, vec3 shift);
  void ghost(Frame& f, const Spot& s, vec3 origin, float time);

  std::string save() const;
  bool loadLine(const std::string& key, std::istream& r);
  Builder(); ~Builder();

private:
  struct Meshes; std::unique_ptr<Meshes> m;
  void boxes(const Base& b, const Piece& p, vec3 origin, std::vector<AABB>& out) const;
  int openMask(const Base& b, const Piece& p) const;            // где продолжается такая же крыша или отсек
  int hangShift(const Base& b, const Piece& p) const;           // навеска снаружи чужой стены
  float lastT = -1; float puffT = 0; vec3 puffAt{0}; bool puffWood = true;   // пыль и искры только что построенного
};
