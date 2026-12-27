// Системы корабля и скафандра, поломки, сборка деталей, улучшения. Чистая логика без графики — проверяется --simtest.
#pragma once
#include "galaxy.h"
#include <functional>
#include <set>
#include <bitset>
#include <string>
#include <vector>

enum Fault { F_LAMP, F_PUMP, F_FILTER, F_PANEL, F_COOLANT, F_NOZZLE, F_BREACH, F_WIRING, F_REGULATOR, F_COUNT };
enum Upgrade { U_TANK, U_ENGINE, U_RADIATOR, U_PANELS, U_ARMOR, U_SUITFILTER, U_SUITTHERMO, U_BOTTLE, U_WARP, U_COUNT };

struct Cost { int res, n; };
// снаряжение, которое собирают на верстаке
enum Gear { G_SPEAR, G_NAILER, G_SHOTGUN, G_NAILS, G_SHELLS, G_FLARES, G_MEDKIT, G_COUNT };
struct GearDef { const char *name, *info; Cost need[3]; int amount; };
const GearDef& gearDef(int g);
// то, что мастерят руками где угодно (клавиша I)
enum HandCraft { HC_FLARES, HC_BANDAGE, HC_BREW, HC_RATION, HC_CHARCOAL, HC_POLYMER, HC_FILTER, HC_DARTS, HC_SPEAR, HC_BIOFUEL,
  // еда и снадобья
  HC_JERKY, HC_STEW, HC_TONIC, HC_WARMTEA, HC_COOLDRINK, HC_ANTIDOTE, HC_AIRCANDLE,
  // охота и защита
  HC_LURE, HC_REPEL, HC_SMOKE, HC_BONEDARTS,
  // материалы и корабль
  HC_SINEW, HC_LEATHER, HC_GLUE, HC_BONEMEAL, HC_OIL, HC_PATCH, HC_CHARGE,
  // снаряжение (один раз и насовсем) — в том же порядке, что и Kit
  HC_FUR, HC_SHADE, HC_PLATES, HC_BOOTS, HC_CLOAK, HC_TIP, HC_HATCHET, HC_KNIFE, HC_FLASK, HC_SPONGE, HC_BASKET, HC_HARDDARTS, HC_VENOM, HC_BASE_COUNT };
// кроме них — по 50 рецептов в каждой вкладке (craft_extra.cpp): номера идут следом
constexpr int HC_PER_TAB = 50, HC_COUNT = HC_BASE_COUNT + 4 * HC_PER_TAB;
enum Kit { KT_FUR, KT_SHADE, KT_PLATES, KT_BOOTS, KT_CLOAK, KT_TIP, KT_HATCHET, KT_KNIFE, KT_FLASK, KT_SPONGE, KT_BASKET, KT_HARDDARTS, KT_VENOM, KT_COUNT };
enum Buff { BF_STAMINA, BF_WARM, BF_COOL, BF_ANTIDOTE, BF_REPEL, BF_POWER, BF_GUARD, BF_STEALTH, BF_SPEED, BF_REGEN, BF_COUNT };
// постоянные прибавки от снаряжения (складываются; у каждой свой потолок)
enum Stat { SK_ARMOR, SK_WARM, SK_COOL, SK_ENDURE, SK_STEALTH, SK_SPEED, SK_MELEE, SK_RANGED, SK_HARVEST, SK_MINE, SK_AIR, SK_FILTER, SK_HUNGER, SK_THIRST, SK_REGEN, SK_CANTEEN, SK_RAD, SK_BLEED, SK_JUMP, SK_BUTCHER, SK_COUNT };
// что делает расходный рецепт
enum Effect { EF_NONE, EF_FOOD, EF_WATER, EF_HEALTH, EF_STAMINA, EF_O2, EF_FILTER, EF_CANTEEN, EF_BUFF, EF_NAILS, EF_SHELLS, EF_FLARES, EF_MEDKIT,
              EF_LURE, EF_SCARE, EF_BOMB, EF_STUN, EF_RES, EF_FUEL, EF_HULL, EF_POWER, EF_SHIPO2, EF_HEAT, EF_PART };
struct Fx { int kind = EF_NONE; float v = 0; int arg = 0; };
// то же, что и HandDef, плюс эффекты (для добавленных рецептов)
struct ExtraDef { const char* name; Cost need[3]; Fx fx[3]; int stat = -1; float statV = 0; };
const ExtraDef& extraDef(int i);                 // i = 0 .. 4*HC_PER_TAB-1
std::string extraInfo(const ExtraDef& d);        // описание строится из самих эффектов
enum HandCategory { CAT_FOOD, CAT_HUNT, CAT_STUFF, CAT_KIT, CAT_COUNT };
int handCategory(int i);
struct HandDef { const char *name, *info; Cost need[3]; };
const HandDef& handDef(int i);
struct FaultDef { const char *name, *where, *part, *symptom; Cost need[3]; bool outside; };
struct UpgradeDef { const char *name, *gain, *price; Cost need[3]; int max; };
const FaultDef& faultDef(int f);
const UpgradeDef& upgradeDef(int u);

struct Systems {
  float fuel = 55, o2 = 70, power = 75, heat = 12, hull = 86, air = 100;   // запасы корабля, %; топливо — единицы
  float suitO2 = 100, health = 100, filter = 100;
  // выживание: сытость, вода, силы (всё в %) и сколько ещё секунд кровоточит рана
  float food = 70, water = 62, stamina = 100, bleed = 0, condense = 0;
  int canteen = 1, medkits = 1;       // порции во фляге и аптечки
  static constexpr int CANTEEN = 5;
  int inv[R_COUNT] = {};
  int parts[F_COUNT] = {};
  bool fault[F_COUNT] = {}, known[F_COUNT] = {};
  int up[U_COUNT] = {};
  bool gear[3] = {};                  // копьё, гвоздемёт, картечница
  int nails = 0, shells = 0, flares = 3;
  std::set<uint32_t> bestiary;        // виды, уже отсканированные
  uint32_t kit = 0;                   // сшитое и выточенное снаряжение (биты Kit)
  std::bitset<HC_PER_TAB> extra;      // добавленное снаряжение, которое уже сделано
  float stats[SK_COUNT] = {};         // сумма его прибавок
  float stat(int s) const { return stats[s]; }
  void recount();
  float actV = 0;                     // сила действия, переданного в мир
  float buff[BF_COUNT] = {};          // сколько секунд ещё действует
  bool outdoors = false;              // человек на поверхности своими ногами
  int act = -1;                       // ремесло, которое должно сработать в мире (забирает игра)
  bool has(int k) const { return (kit >> k) & 1; }
  int canteenCap() const { return CANTEEN * (has(KT_FLASK) ? 2 : 1) + (int)stats[SK_CANTEEN]; }
  std::string lastEvent;      // короткое сообщение для экрана
  uint32_t eventNo = 0;

  float fuelCap() const { return 100 + up[U_TANK] * 60.f; }
  float suitCap() const { return 100 + up[U_BOTTLE] * 60.f + stats[SK_AIR]; }
  float mass() const { return 1 + up[U_TANK] * .15f + up[U_RADIATOR] * .08f + up[U_ARMOR] * .18f + up[U_BOTTLE] * .03f; }
  float warpRange() const { return 6 + up[U_WARP] * 3.f; }
  float engineSpeed() const { return (1 + up[U_ENGINE] * .35f) * (fault[F_NOZZLE] ? .5f : 1); }

  void say(const std::string& s) { lastEvent = s; eventNo++; }
  void breakPart(int f);
  bool canPay(const Cost* c) const;
  void pay(const Cost* c);
  bool craft(int f);          // деталь на верстаке
  bool craftGear(int g);      // оружие и боеприпасы
  bool canHandCraft(int i) const;
  bool handCraft(int i);      // из того, что выросло вокруг
  bool canExtra(int k) const; void useExtra(int k);
  bool install(int f);        // установить деталь на место
  bool upgrade(int u);
  bool refine(int res);       // сырьё → топливо
  bool electrolyze();         // лёд → кислород в баки
  bool drink();                       // порция из фляги
  bool eat(bool cooked, Rng& r);      // мясо: жареное на блоке двигателя сытнее, сырым можно отравиться
  bool useMedkit();
  bool meltIce();                     // лёд → вода во флягу

  // условия снаружи
  struct World {
    float sun = 1;            // свет на панелях (поток звезды × день)
    bool space = false;       // вакуум за бортом
    bool inside = true;       // человек в корабле
    bool breathable = false;  // за бортом можно дышать
    float toxin = 0, tempC = 20, radiation = .1f;
    bool moving = false;      // перелёт
    float work = 0;           // 0 — отдых, 1 — бег или тяжёлая работа
    bool shelter = false;     // в жилом отсеке своей базы, с воздухом
  };
  void tick(float dt, const World& w, Rng& r);
  // перелёты и посадки
  float jumpFuel(float ly) const;
  float takeoffFuel(float gravity) const;
  void onLanding(float gravity, float wind, Rng& r);
  void onTravel(bool warp, float danger, Rng& r);
  // ручной полёт: расход на пройденный путь (а.е.) и нагрев на суперскорости
  float flightFuel(float au, bool boost) const;
  void onBoost(float dt, float danger, Rng& r);
  bool dead() const { return health <= 0; }

  std::string save() const;
  bool load(const std::string& text);
};
