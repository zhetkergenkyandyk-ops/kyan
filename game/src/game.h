// Состояние игры: где корабль, где человек, перелёты, взаимодействие, сохранение.
#pragma once
#include <set>
#include "arms.h"
#include "audio.h"
#include "gore.h"
#include "life.h"
#include "planet.h"
#include "ship.h"
#include "systems.h"
#include <map>

enum Screen { SCR_MENU, SCR_PLAY, SCR_DEAD };
enum Loc { LOC_SURFACE, LOC_ORBIT, LOC_TRANSIT, LOC_JUMP, LOC_TAKEOFF, LOC_LANDING };
enum Who { IN_SHIP, ON_FOOT, EVA };
enum PanelId { P_NONE, P_NAV, P_GALAXY, P_BENCH, P_O2, P_ENGINE, P_POWER, P_STATUS, P_PAUSE, P_HELP };

struct Controls {   // ввод одного кадра (в тестовых снимках — пустой)
  float mx = 0, my = 0, move = 0, strafe = 0, vert = 0, wheel = 0;
  bool run = false, jump = false, use = false, usePressed = false, fire = false, firePressed = false;
  bool scan = false, tab = false, esc = false, lamp = false;
  bool crouch = false, flare = false;
  int slot = 0;                        // 1..4 — выбрать инструмент
};

// что сейчас на экране сканера
struct ScanInfo {
  int beast = -1; uint32_t life = 0;
  float progress = 0, linger = 0, dist = 0;
  std::string other;                   // не зверь: месторождение
};

struct Game {
  Screen screen = SCR_MENU; Loc loc = LOC_ORBIT; Who who = IN_SHIP; PanelId panel = P_NONE;
  Systems sys; Ship ship; Fauna fauna;
  std::unique_ptr<Planet> planet; SystemDesc system;
  int gx = 0, gy = 0, pidx = 0, dest = 0, destGx = 0, destGy = 0;
  vec3 pos{0, 0, -1.5f}, vel{0}; float yaw = 0, pitch = 0; bool seated = false, grounded = true, lampOn = false;
  float time = 0, playTime = 0, dayBase = .34f, shipYaw = 0, door = 0, thrust = 0, fade = 0, bob = 0, stepAcc = 0, shake = 0;
  float transT = 0, transDur = 1, drill = 0, hold = 0, noticeT = 0, scanT = 0, hurtT = 0, alarmT = 0, saveT = 0;
  bool warp = false, pendingLand = false, quit = false, hasSave = false, quickstart = false;
  int pendingAction = 0;                // 1 — новая игра, 2 — продолжить: выполняется между кадрами (меняет меши)
  int quality = 3; float sens = 1, volume = .8f;
  std::string notice, scanText, prompt, deathReason;
  uint32_t seenEvent = 0; int navSel = 0; bool haveStar = false; int starX = 0, starY = 0;
  Rng rng{12};
  std::map<uint64_t, float> mined;     // остаток в разработанных месторождениях
  Gore gore; Arms arms;
  int held = H_DRILL, weapon = H_DRILL;           // что в руках; weapon — к чему вернуться после сканера
  float attackCool = 0, strikeIn = 0, swing = 0, kick = 0, flash = 0, raise = 1, crouchK = 0, noise = 3, beepT = 0, harvestT = 0, hitT = 0, safeT = 0;
  bool hitKill = false, working = false, crouch = false, swimming = false, hintSwim = false;
  float infoT = 0, slotT = 0;                    // сколько ещё показывать сведения о планете и ряд инструментов
  std::string step; float stepT = 0;             // следующее звено цепочки ремонта: показывается, когда меняется
  float chainT = 0, lureT = 0;                   // паузы между сообщениями о последствиях и между шумом инструмента
  std::string nextStep() const;
  ScanInfo scan;
  int hunters = 0, threatKind = -1; float threatDist = 1e9f; vec3 threatPos;
  Particles streaks, thrustDust;
  float fov = 72;

  void init(uint32_t seed);
  void newGame();
  void runPending() { int a = pendingAction; pendingAction = 0; if (a == 2 && !load()) { hasSave = false; a = 1; } if (a == 1) newGame(); }
  void update(float dt, const Controls& in);
  void compose(Frame& f, float dt);     // камера, сцена, свет, небо
  void drawUi();                        // ImGui
  bool wantsCursor() const { return screen != SCR_PLAY || panel != P_NONE; }

  // действия (используются интерфейсом и тестами)
  void land();                          // генерирует поверхность и начинает спуск
  void buildSurface();                  // мир под текущей планетой
  void dropWorld();                     // убрать поверхность и всё, что на ней
  Prey prey() const;
  void select(int item);
  void takeoff();
  void travel(int planet, bool warpDrive);
  void jump(int x, int y, int planet = -1);
  struct World { int x, y, planet; PlanetDesc desc; std::string star; float ly; };
  const std::vector<World>& unexplored();   // ближайшие миры, где человек ещё не был; список не кончается
  std::set<uint64_t> visited;               // где уже был
  void markVisited();
  int destP = -1;
  std::vector<World> found; int foundX = 1 << 30, foundY = 0; size_t foundSeen = 0;
  void exitShip(); void enterShip();
  void say(const std::string& s) { notice = s; noticeT = 5; }

  bool save() const; bool load();
  static std::string savePath();
  mat4 shipMatrix() const;
  vec3 eyeWorld() const;
  float dayT() const;
  const PlanetDesc& here() const { return system.planets[pidx]; }

private:
  void walk(float dt, const Controls& in);
  void interact(float dt, const Controls& in);
  void combat(float dt, const Controls& in, bool drillFree);
  void strike(float range, float damage, float stun, vec3 dir, float fatten);
  Arms::Pose pose() const;
  std::vector<Arms::Blip> blips(float range) const;
  void arrive(int planet);
  void die(const std::string& why);
  uint64_t depKey(int id) const;
  std::string planetReport() const;
  void uiMenu(); void uiHud(); void uiPanels(); void uiGalaxy(); void uiNav();
};
