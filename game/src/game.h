// Состояние игры: где корабль, где человек, перелёты, взаимодействие, сохранение.
#pragma once
#include <set>
#include "arms.h"
#include "audio.h"
#include "build.h"
#include "gore.h"
#include "life.h"
#include "planet.h"
#include "ship.h"
#include "systems.h"
#include <map>

enum Screen { SCR_MENU, SCR_PLAY, SCR_DEAD };
// корабль: стоит на земле, в открытом космосе, летит над поверхностью, прыгает между звёздами (первые три пишутся в сохранение)
enum Loc { LOC_SURFACE, LOC_SPACE, LOC_FLIGHT, LOC_JUMP };
enum Who { IN_SHIP, ON_FOOT, EVA };
enum PanelId { P_NONE, P_NAV, P_MAP, P_BENCH, P_O2, P_ENGINE, P_POWER, P_STATUS, P_PAUSE, P_HELP, P_CRAFT };

struct Controls {   // ввод одного кадра (в тестовых снимках — пустой)
  float mx = 0, my = 0, move = 0, strafe = 0, vert = 0, wheel = 0;
  bool run = false, jump = false, use = false, usePressed = false, fire = false, firePressed = false;
  bool scan = false, tab = false, esc = false, lamp = false;
  bool crouch = false, flare = false;
  bool look = false, jumpDrive = false, stand = false, view = false;   // ПКМ — осмотреться из кресла, J — прыжок, Q — встать, V — вид снаружи
  bool eat = false, drink = false, heal = false;   // R — поесть, T — попить, H — аптечка
  bool craft = false;                                             // I — крафт и припасы
  bool map = false, build = false, rotate = false, dismantle = false, pick = false, undo = false;   // СКМ — взять такую же постройку, Z — отменить; M — карта, B — стройка, ПКМ — повернуть, X — разобрать
  int slot = 0;                        // 1..5 — выбрать инструмент
};

// что сейчас на экране сканера
struct ScanInfo {
  int beast = -1; uint32_t life = 0;
  float progress = 0, linger = 0, dist = 0;
  std::string other;                   // не зверь: месторождение
};

struct Game {
  Screen screen = SCR_MENU; Loc loc = LOC_SPACE; Who who = IN_SHIP; PanelId panel = P_NONE;
  Systems sys; Ship ship; Fauna fauna;
  std::unique_ptr<Planet> planet; SystemDesc system;
  int gx = 0, gy = 0, pidx = 0, destGx = 0, destGy = 0;
  vec3 pos{0, 0, -1.5f}, vel{0}; float yaw = 0, pitch = 0; bool seated = false, grounded = true, lampOn = false, wasDark = false;
  float time = 0, playTime = 0, dayBase = .34f, shipYaw = 0, bestYaw = 0, door = 0, thrust = 0, fade = 0, bob = 0, stepAcc = 0, shake = 0;
  float transT = 0, transDur = 1, drill = 0, hold = 0, noticeT = 0, scanT = 0, hurtT = 0, alarmT = 0, saveT = 0;
  bool pendingLand = false, quit = false, hasSave = false, quickstart = false;
  int pendingAction = 0;                // 1 — новая игра, 2 — продолжить: выполняется между кадрами (меняет меши)
  int quality = 3; float sens = 1, volume = .8f;
  std::string notice, scanText, prompt, deathReason;
  uint32_t seenEvent = 0; int navSel = 0; bool haveStar = false; int starX = 0, starY = 0;
  // карта миров: 0 — своя система, 1 — соседние звёзды; приближение и сдвиг мышью
  int mapLevel = 0, mapSel = -1; float mapZoom = 1; vec2 mapPan{0, 0};
  void openMap(int level) { panel = P_MAP; mapLevel = level; haveStar = false; mapSel = loc == LOC_JUMP ? -1 : pidx; mapZoom = level ? 1.4f : 1; mapPan = {0, 0}; }
  Rng rng{12};
  std::map<uint64_t, float> mined;     // остаток в разработанных месторождениях
  Gore gore; Arms arms;
  // сбор растений: что уже срублено (и когда — через четверть часа отрастает)
  std::map<uint64_t, float> cut;
  uint64_t plantKey(uint64_t id) const { return id ^ ((uint64_t)system.seed * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)pidx << 56); }
  uint64_t chopId = 0; int chopHits = 0; float gatherT = 0; bool nearFire = false;
  void chop();                                  // удар топором
  void butcher(int beast);                      // разделал порцию туши
  void gather(const Planet::Plant& plant);      // срублено или сорвано: добыча в трюм
  static int chopsNeeded(const Planet::Plant& p);
  void sleep();
  // стройка: модули баз на планетах и в космосе
  Builder base; bool buildMode = false; int buildSel = 0, buildRot = 0, shelter = -1; float buildHold = 0, unbuildHold = 0; std::vector<std::pair<vec3, Piece>> undo;   // undo — что построено последним
  Spot spot; vec3 aimPiece{0}; bool hintBuild = false;
  int baseWorld() const { return onPlanet() ? pidx : loc == LOC_SPACE ? -1 : -2; }
  vec3 baseShift() const { return loc == LOC_SPACE ? spacePos : vec3(0); }
  Builder::Query buildQuery() const;
  int held = H_DRILL, weapon = H_DRILL;           // что в руках; weapon — к чему вернуться после сканера
  float attackCool = 0, strikeIn = 0, swing = 0, kick = 0, flash = 0, raise = 1, crouchK = 0, noise = 3, beepT = 0, harvestT = 0, hitT = 0, safeT = 0;
  bool hitKill = false, working = false, crouch = false, swimming = false, hintSwim = false;
  bool winded = false; float work = 0;      // выдохся; насколько тяжело сейчас работает (для голода и сил)
  float infoT = 0, slotT = 0;                    // сколько ещё показывать сведения о планете и ряд инструментов
  std::string step; float stepT = 0;             // следующее звено цепочки ремонта: показывается, когда меняется
  float chainT = 0, lureT = 0;                   // паузы между сообщениями о последствиях и между шумом инструмента
  std::string nextStep() const;
  ScanInfo scan;
  struct World { int x, y, planet; PlanetDesc desc; std::string star; float ly; };
  int hunters = 0, threatKind = -1; float threatDist = 1e9f; vec3 threatPos;
  Particles streaks, thrustDust;
  float fov = 72;
  // корабль в пространстве: над планетой — место в её мире, в космосе — в системе (звезда в начале координат)
  vec3 shipAt{0}, spacePos{0}, shipVel{0};
  float shipPitch = 0, shipRoll = 0, aimYaw = 0, aimPitch = 0, hitCool = 0, boostK = 0;
  bool boost = false, overheated = false, chase = false;
  int navTarget = -1;                    // планета, отмеченная меткой
  vec3 camF{0, 0, -1}, camR{1, 0, 0}, camU{0, 1, 0};   // оси камеры: для меток на экране

  void init(uint32_t seed);
  void newGame();
  void runPending() { int a = pendingAction; pendingAction = 0; if (a == 2 && !load()) { hasSave = false; a = 1; } if (a == 1) newGame(); }
  void update(float dt, const Controls& in);
  void compose(Frame& f, float dt);     // камера, сцена, свет, небо
  void drawUi();                        // ImGui
  bool wantsCursor() const { return screen != SCR_PLAY || panel != P_NONE; }

  // действия (используются интерфейсом и тестами)
  void enterAtmosphere();               // генерирует поверхность: корабль оказывается в небе планеты
  void leaveAtmosphere();
  void touchdown(float y);              // поставить корабль здесь
  void parkNear(int planet, float radii);   // в пустоте рядом с планетой, носом на неё
  void heading(float yaw, float pitch); void faceTo(vec3 dir, float lift = 0);
  vec3 shipForward() const;
  bool onPlanet() const { return loc == LOC_SURFACE || loc == LOC_FLIGHT; }
  bool padHeight(float& y, const char** why = nullptr) const;   // можно ли сесть под кораблём
  float groundUnderShip() const;
  void buildSurface();                  // мир под текущей планетой
  void dropWorld();                     // убрать поверхность и всё, что на ней
  Prey prey() const;
  void select(int item);
  void takeoff();
  void jump(int x, int y, int planet = -1);
  void openNav() { panel = P_NAV; navSel = (int)system.planets.size(); }   // сразу на соседней звезде: кнопка прыжка на виду
  void jumpTo(int x, int y, int planet = -1);       // прыжок из кресла откуда угодно: с грунта корабль сперва сам взлетит
  void plotCourse(int x, int y, int planet = -1);   // проложить курс к звезде; сам прыжок — J, нос на метке
  vec3 courseDir() const;
  const std::vector<World>& unexplored();   // ближайшие миры, где человек ещё не был; список не кончается
  World course{}; bool courseSet = false;
  std::set<uint64_t> visited;               // где уже был
  void markVisited();
  int destP = -1;
  std::vector<World> found; int foundX = 1 << 30, foundY = 0; size_t foundSeen = 0;
  void exitShip(); void enterShip();
  void say(const std::string& s) { notice = s; noticeT = 5; }

  bool save() const; bool load();
  static std::string savePath();
  mat4 shipMatrix() const;
  mat4 shipRot() const;
  vec3 eyeWorld() const;
  float dayT() const;
  const PlanetDesc& here() const { return system.planets[pidx]; }

private:
  void fly(float dt, const Controls& in);
  void walk(float dt, const Controls& in);
  void interact(float dt, const Controls& in);
  void combat(float dt, const Controls& in, bool drillFree);
  void construct(float dt, const Controls& in);
  void strike(float range, float damage, float stun, vec3 dir, float fatten);
  Arms::Pose pose() const;
  std::vector<Arms::Blip> blips(float range) const;
  void arrive(int planet);
  void die(const std::string& why);
  uint64_t depKey(int id) const;
  std::string planetReport() const;
  void uiMenu(); void uiHud(); void uiPanels(); void uiMap(); void uiNav(); void flightHud();
};
