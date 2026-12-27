// Ещё по пятьдесят рецептов в каждую вкладку. Всё задаётся таблицей: название, цена, эффекты.
// Описание на экране строится из тех же эффектов, так что обещанное и сделанное не расходятся.
#include "systems.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
// коротко: ресурсы
constexpr int Fe = R_IRON, Cu = R_COPPER, Si = R_SILICON, W = R_TUNGSTEN, Ti = R_TITANIUM, Ic = R_ICE, De = R_DEUTERIUM, C = R_CARBON, Po = R_POLYMER,
  Pb = R_LEAD, U = R_URANIUM, Me = R_BIOMASS, Wd = R_WOOD, Fi = R_FIBER, Be = R_BERRY, He = R_HERB, Hi = R_HIDE, Bo = R_BONE, Gl = R_GLAND;
Fx food(float v) { return {EF_FOOD, v}; }  Fx water(float v) { return {EF_WATER, v}; }  Fx hp(float v) { return {EF_HEALTH, v}; }
Fx sta(float v) { return {EF_STAMINA, v}; } Fx o2(float v) { return {EF_O2, v}; }      Fx filt(float v) { return {EF_FILTER, v}; }
Fx flask(float v) { return {EF_CANTEEN, v}; } Fx buf(int b, float sec) { return {EF_BUFF, sec, b}; }
Fx warm(float s) { return buf(BF_WARM, s); } Fx cool(float s) { return buf(BF_COOL, s); } Fx tough(float s) { return buf(BF_STAMINA, s); }
Fx anti(float s) { return buf(BF_ANTIDOTE, s); } Fx repel(float s) { return buf(BF_REPEL, s); } Fx power(float s) { return buf(BF_POWER, s); }
Fx guard(float s) { return buf(BF_GUARD, s); } Fx sneak(float s) { return buf(BF_STEALTH, s); } Fx swift(float s) { return buf(BF_SPEED, s); } Fx regen(float s) { return buf(BF_REGEN, s); }
Fx nails(int n) { return {EF_NAILS, (float)n}; } Fx shells(int n) { return {EF_SHELLS, (float)n}; } Fx flares(int n) { return {EF_FLARES, (float)n}; } Fx meds(int n) { return {EF_MEDKIT, (float)n}; }
Fx lure(float m) { return {EF_LURE, m}; } Fx scare(float m) { return {EF_SCARE, m}; } Fx bomb(float d) { return {EF_BOMB, d}; } Fx stun(float s) { return {EF_STUN, s}; }
Fx res(int r, int n) { return {EF_RES, (float)n, r}; }
Fx fuel(float v) { return {EF_FUEL, v}; } Fx hull(float v) { return {EF_HULL, v}; } Fx pwr(float v) { return {EF_POWER, v}; } Fx air(float v) { return {EF_SHIPO2, v}; }
Fx chill(float v) { return {EF_HEAT, v}; } Fx part(int f) { return {EF_PART, 1, f}; }

const ExtraDef TABLE[4 * HC_PER_TAB] = {
  // ================= еда и снадобья =================
  {"Ягодный мусс", {{Be, 3}}, {food(20), water(10)}},
  {"Печёные плоды", {{Be, 3}, {Wd, 1}}, {food(34)}},
  {"Сушёные плоды", {{Be, 5}}, {food(40), sta(30)}},
  {"Плодовый сок", {{Be, 3}}, {water(36)}},
  {"Травяной чай", {{He, 1}, {Wd, 1}}, {water(30), warm(90)}},
  {"Ледяная вода с травой", {{Ic, 1}, {He, 1}}, {water(45), cool(120)}},
  {"Талая вода", {{Ic, 2}}, {flask(3)}},
  {"Родниковый настой", {{Ic, 1}, {Be, 2}}, {water(55), hp(5)}},
  {"Жаркое", {{Me, 1}, {Wd, 1}}, {food(45)}},
  {"Шашлык из дичи", {{Me, 2}, {Wd, 2}}, {food(70), hp(8)}},
  {"Мясной бульон", {{Me, 1}, {Ic, 1}}, {food(30), water(35), warm(100)}},
  {"Костный бульон", {{Bo, 2}, {Ic, 1}}, {water(30), food(15), regen(60)}},
  {"Колбаса с травами", {{Me, 2}, {He, 2}}, {food(65), tough(60)}},
  {"Копчёное мясо", {{Me, 2}, {Wd, 3}}, {food(80)}},
  {"Пеммикан", {{Me, 2}, {Be, 3}}, {food(75), sta(100)}},
  {"Охотничий пирог", {{Me, 1}, {Be, 2}, {Fi, 1}}, {food(55), hp(12)}},
  {"Салат из трав", {{He, 3}, {Be, 1}}, {food(18), water(12), hp(10)}},
  {"Корневая каша", {{Fi, 3}, {He, 1}}, {food(32)}},
  {"Лепёшка из волокна", {{Fi, 4}, {Wd, 1}}, {food(38)}},
  {"Сытная запеканка", {{Me, 1}, {Fi, 2}, {Be, 2}}, {food(68)}},
  {"Целебный отвар", {{He, 3}, {Ic, 1}}, {hp(30), water(20)}},
  {"Крепкий целебный отвар", {{He, 5}, {Gl, 1}}, {hp(60), regen(60)}},
  {"Мазь от ран", {{He, 2}, {Hi, 1}}, {meds(1), hp(10)}},
  {"Полевая аптечка", {{He, 4}, {Fi, 3}}, {meds(2)}},
  {"Набор хирурга", {{He, 4}, {Bo, 2}, {Po, 1}}, {meds(3)}},
  {"Настой живучести", {{He, 3}, {Me, 1}}, {regen(150)}},
  {"Сироп выносливости", {{Be, 4}, {He, 2}}, {sta(100), tough(120)}},
  {"Горький корень", {{He, 2}, {Fi, 2}}, {sta(100), guard(60)}},
  {"Желчный эликсир", {{Gl, 2}}, {power(150)}},
  {"Настойка ярости", {{Gl, 1}, {Be, 2}, {He, 1}}, {power(90), sta(100)}},
  {"Костяной отвар", {{Bo, 3}, {He, 1}}, {guard(150)}},
  {"Каменная кожа", {{Bo, 2}, {Si, 1}, {He, 1}}, {guard(240)}},
  {"Заячья настойка", {{He, 2}, {Be, 3}}, {swift(150)}},
  {"Быстрые ноги", {{Gl, 1}, {He, 3}}, {swift(240), tough(60)}},
  {"Тихий настой", {{He, 3}, {Fi, 1}}, {sneak(120)}},
  {"Ночной отвар", {{He, 3}, {Gl, 1}}, {sneak(200), sta(50)}},
  {"Огненный перец", {{Be, 4}, {He, 1}}, {warm(300)}},
  {"Жировая похлёбка", {{Me, 2}, {Ic, 1}}, {food(55), warm(360)}},
  {"Мятный лёд", {{Ic, 2}, {He, 1}}, {cool(360), water(20)}},
  {"Солевой раствор", {{Ic, 1}, {Si, 1}}, {water(40), cool(180)}},
  {"Большое противоядие", {{Gl, 2}, {He, 3}}, {anti(360), filt(100)}},
  {"Угольные таблетки", {{C, 2}}, {anti(90), hp(6)}},
  {"Угольный фильтр", {{C, 2}, {Fi, 2}}, {filt(100)}},
  {"Кислородные водоросли", {{Ic, 2}, {He, 2}}, {o2(45)}},
  {"Кислородный патрон", {{Ic, 3}, {Fe, 1}}, {o2(80)}},
  {"Жевательная смола", {{Wd, 2}, {He, 1}}, {sta(60), water(8)}},
  {"Медовые соты", {{Be, 6}, {Wd, 1}}, {food(45), hp(15), sta(100)}},
  {"Походный набор", {{Me, 1}, {Be, 2}, {Ic, 1}}, {food(45), water(45), sta(100)}},
  {"Праздничный стол", {{Me, 3}, {Be, 4}, {He, 2}}, {food(100), water(40), regen(180)}},
  {"Эликсир первопроходца", {{Gl, 2}, {He, 4}, {Be, 4}}, {guard(180), power(180), swift(180)}},
  // ================= охота и защита =================
  {"Горсть гвоздей", {{Fe, 1}}, {nails(30)}},
  {"Ящик гвоздей", {{Fe, 3}}, {nails(110)}},
  {"Медные дротики", {{Cu, 1}}, {nails(35)}},
  {"Кремнёвые дротики", {{Si, 1}, {Wd, 1}}, {nails(30)}},
  {"Титановые иглы", {{Ti, 1}}, {nails(60)}},
  {"Шипы из плавника", {{Bo, 1}}, {nails(14)}},
  {"Деревянные колышки", {{Wd, 3}}, {nails(28)}},
  {"Самодельная картечь", {{Fe, 1}, {C, 1}}, {shells(8)}},
  {"Свинцовая картечь", {{Pb, 1}, {C, 1}}, {shells(14)}},
  {"Костяная картечь", {{Bo, 2}, {C, 1}}, {shells(6)}},
  {"Тяжёлые патроны", {{Fe, 2}, {Cu, 1}, {C, 2}}, {shells(24)}},
  {"Смоляные факелы", {{Wd, 2}}, {flares(2)}},
  {"Жировые факелы", {{Hi, 1}, {Wd, 1}}, {flares(3)}},
  {"Сигнальные шашки", {{C, 2}, {Cu, 1}}, {flares(6)}},
  {"Кровяная приманка", {{Me, 1}}, {lure(80)}},
  {"Пахучая приманка", {{Me, 2}, {Gl, 1}}, {lure(220)}},
  {"Костяная трещотка", {{Bo, 2}, {Fi, 1}}, {lure(140)}},
  {"Манок", {{Wd, 2}, {Hi, 1}}, {lure(180), sneak(60)}},
  {"Дымовая шашка", {{C, 1}, {Fi, 2}}, {scare(4)}},
  {"Огненный круг", {{Wd, 4}, {He, 1}}, {scare(6)}},
  {"Большая дымовая завеса", {{C, 2}, {Wd, 3}, {He, 2}}, {scare(9), sneak(60)}},
  {"Репеллент", {{He, 4}}, {repel(120)}},
  {"Мускусная мазь", {{Gl, 1}, {Hi, 1}}, {repel(240)}},
  {"Дух хищника", {{Gl, 2}, {Me, 1}, {He, 2}}, {repel(420)}},
  {"Грязевая маскировка", {{Ic, 1}, {Fi, 2}}, {sneak(120)}},
  {"Охотничий грим", {{C, 1}, {He, 2}}, {sneak(200)}},
  {"Листвяной покров", {{Fi, 6}, {Wd, 1}}, {sneak(320)}},
  {"Шумовая бомба", {{C, 1}, {Fe, 1}}, {stun(3)}},
  {"Световая бомба", {{Cu, 1}, {Si, 1}, {C, 1}}, {stun(6)}},
  {"Ошеломляющая пыльца", {{He, 3}, {Gl, 1}}, {stun(5)}},
  {"Костяная мина", {{Bo, 3}, {C, 1}}, {bomb(45)}},
  {"Пороховая граната", {{C, 3}, {Fe, 1}}, {bomb(70)}},
  {"Осколочная граната", {{C, 2}, {Fe, 3}}, {bomb(100)}},
  {"Желчная бомба", {{Gl, 3}, {Hi, 1}}, {bomb(80), stun(3)}},
  {"Шахтёрский заряд", {{C, 3}, {Cu, 2}, {Fe, 2}}, {bomb(140)}},
  {"Урановый заряд", {{U, 1}, {Pb, 1}, {C, 2}}, {bomb(260)}},
  {"Оселок", {{Si, 2}}, {power(180)}},
  {"Закалка клинка", {{Fe, 2}, {C, 2}}, {power(300)}},
  {"Ядовитая смазка наконечников", {{Gl, 2}, {He, 1}}, {power(260), stun(1)}},
  {"Обмотка рукояти", {{Hi, 1}, {Fi, 2}}, {power(120), sta(60)}},
  {"Щит из коры", {{Wd, 5}, {Fi, 2}}, {guard(120)}},
  {"Шкурный щит", {{Hi, 3}, {Wd, 2}}, {guard(210)}},
  {"Железный щиток", {{Fe, 3}, {Fi, 2}}, {guard(300)}},
  {"Набор загонщика", {{Wd, 3}, {Bo, 2}}, {nails(20), flares(2)}},
  {"Набор стрелка", {{Fe, 3}, {Cu, 1}, {C, 2}}, {nails(60), shells(10)}},
  {"Набор егеря", {{He, 3}, {Gl, 1}, {Wd, 2}}, {repel(120), flares(3), meds(1)}},
  {"Набор следопыта", {{Hi, 2}, {He, 2}}, {sneak(180), swift(180)}},
  {"Ловчая сеть", {{Fi, 6}, {Bo, 1}}, {stun(8)}},
  {"Колокольца на верёвке", {{Fe, 1}, {Fi, 2}}, {scare(5)}},
  {"Последний довод", {{Gl, 2}, {Fe, 4}, {C, 4}}, {bomb(180), scare(7), guard(120)}},
  // ================= материалы и корабль =================
  {"Обжиг угля", {{Wd, 5}}, {res(C, 2)}},
  {"Переплавка лома", {{Po, 1}, {C, 2}}, {res(Fe, 2)}},
  {"Железо из костей", {{Bo, 2}, {C, 1}}, {res(Fe, 2)}},
  {"Выпаривание меди", {{Fe, 2}, {Ic, 1}}, {res(Cu, 2)}},
  {"Медная проволока из руды", {{Fe, 3}, {C, 1}}, {res(Cu, 2)}},
  {"Варка стекла", {{Fe, 1}, {Wd, 2}}, {res(Si, 2)}},
  {"Кремний из золы", {{Wd, 3}, {C, 1}}, {res(Si, 2)}},
  {"Железо из песка", {{Si, 2}, {C, 1}}, {res(Fe, 3)}},
  {"Углерод из волокна", {{Fi, 3}}, {res(C, 2)}},
  {"Полимер из смолы", {{Wd, 2}, {C, 2}}, {res(Po, 2)}},
  {"Полимер из желёз", {{Gl, 1}}, {res(Po, 2)}},
  {"Волокно из дерева", {{Wd, 3}}, {res(Fi, 3)}},
  {"Прессованное дерево", {{Fi, 4}}, {res(Wd, 3)}},
  {"Шкура из волокна", {{Fi, 6}, {He, 1}}, {res(Hi, 2)}},
  {"Литая кость", {{Ic, 1}, {Me, 1}}, {res(Bo, 1)}},
  {"Титан из железа", {{Fe, 6}, {C, 2}}, {res(Ti, 2)}},
  {"Вольфрамовая крошка", {{Ti, 2}, {C, 2}}, {res(W, 1)}},
  {"Свинцовая плавка", {{Fe, 3}, {Cu, 1}}, {res(Pb, 2)}},
  {"Дейтерий из льда", {{Ic, 5}, {Cu, 1}}, {res(De, 1)}},
  {"Урановый концентрат", {{Pb, 3}, {De, 1}}, {res(U, 1)}},
  {"Синтез мяса", {{Be, 3}, {He, 2}}, {res(Me, 2)}},
  {"Проращивание трав", {{Be, 2}, {Ic, 1}}, {res(He, 2)}},
  {"Угольное топливо", {{C, 3}}, {fuel(30)}},
  {"Дровяное топливо", {{Wd, 6}}, {fuel(22)}},
  {"Жировое топливо", {{Me, 2}}, {fuel(34)}},
  {"Ягодный спирт", {{Be, 6}}, {fuel(28)}},
  {"Ледяное топливо", {{Ic, 3}}, {fuel(45)}},
  {"Полимерное топливо", {{Po, 3}}, {fuel(40)}},
  {"Дейтериевая капсула", {{De, 1}, {Fe, 1}}, {fuel(80)}},
  {"Урановый стержень", {{U, 1}, {Pb, 1}}, {fuel(150), pwr(40)}},
  {"Железная заплата", {{Fe, 4}}, {hull(20)}},
  {"Титановая заплата", {{Ti, 2}, {Po, 1}}, {hull(40)}},
  {"Полимерная пломба", {{Po, 3}}, {hull(15), air(10)}},
  {"Костяные рёбра жёсткости", {{Bo, 4}, {Fi, 2}}, {hull(14)}},
  {"Капитальный ремонт", {{Fe, 8}, {Ti, 2}, {Po, 4}}, {hull(100)}},
  {"Медный аккумулятор", {{Cu, 3}}, {pwr(35)}},
  {"Свинцовый аккумулятор", {{Pb, 2}, {Fe, 1}}, {pwr(55)}},
  {"Зарядка от кристаллов", {{Si, 3}, {Cu, 1}}, {pwr(45)}},
  {"Электролиз льда", {{Ic, 2}, {Cu, 1}}, {air(40)}},
  {"Зелёный регенератор", {{He, 4}, {Ic, 1}}, {air(35)}},
  {"Ледяной радиатор", {{Ic, 3}}, {chill(50)}},
  {"Медный теплоотвод", {{Cu, 2}, {Fe, 1}}, {chill(35)}},
  {"Деталь: нить накала", {{Cu, 2}, {C, 2}}, {part(F_LAMP)}},
  {"Деталь: уплотнитель", {{Po, 2}, {Hi, 1}}, {part(F_PUMP)}},
  {"Деталь: картридж фильтра", {{C, 3}, {Fi, 3}}, {part(F_FILTER)}},
  {"Деталь: ячейка панели", {{Si, 4}, {Cu, 1}}, {part(F_PANEL)}},
  {"Деталь: трубка охлаждения", {{Cu, 3}, {Po, 1}}, {part(F_COOLANT)}},
  {"Деталь: насадка сопла", {{Ti, 2}, {Fe, 4}}, {part(F_NOZZLE)}},
  {"Деталь: пластырь корпуса", {{Fe, 4}, {Po, 2}}, {part(F_BREACH)}},
  {"Деталь: жгут проводки", {{Cu, 3}, {Fi, 2}}, {part(F_WIRING)}},
  // ================= снаряжение (насовсем) =================
  {"Кожаный нагрудник", {{Hi, 4}, {Fi, 2}}, {}, SK_ARMOR, .06f},
  {"Костяные наручи", {{Bo, 4}, {Hi, 1}}, {}, SK_ARMOR, .05f},
  {"Железные поножи", {{Fe, 6}, {Hi, 2}}, {}, SK_ARMOR, .08f},
  {"Титановая кираса", {{Ti, 4}, {Po, 2}}, {}, SK_ARMOR, .12f},
  {"Шерстяная шапка", {{Hi, 2}, {Fi, 2}}, {}, SK_WARM, .15f},
  {"Меховые рукавицы", {{Hi, 3}}, {}, SK_WARM, .15f},
  {"Утеплённая подкладка", {{Hi, 4}, {Fi, 4}}, {}, SK_WARM, .25f},
  {"Широкополая шляпа", {{Fi, 6}}, {}, SK_COOL, .15f},
  {"Дышащая рубаха", {{Fi, 8}, {He, 1}}, {}, SK_COOL, .2f},
  {"Отражающая плёнка", {{Po, 3}, {Cu, 1}}, {}, SK_COOL, .25f},
  {"Наколенники", {{Hi, 2}, {Bo, 2}}, {}, SK_ENDURE, .1f},
  {"Лямки рюкзака", {{Hi, 3}, {Fi, 3}}, {}, SK_ENDURE, .1f},
  {"Экзокаркас", {{Ti, 3}, {Cu, 3}}, {}, SK_ENDURE, .25f},
  {"Мягкие подошвы", {{Hi, 2}, {Fi, 1}}, {}, SK_STEALTH, .08f},
  {"Маскхалат", {{Fi, 9}, {He, 3}}, {}, SK_STEALTH, .14f},
  {"Глушитель шагов", {{Po, 3}, {Hi, 2}}, {}, SK_STEALTH, .1f},
  {"Беговые сапоги", {{Hi, 4}, {Po, 1}}, {}, SK_SPEED, .07f},
  {"Пружинные подошвы", {{Fe, 4}, {Po, 2}}, {}, SK_SPEED, .07f},
  {"Сервоприводы ног", {{Ti, 3}, {Cu, 4}, {Si, 2}}, {}, SK_SPEED, .12f},
  {"Прыжковые пружины", {{Fe, 4}, {Po, 2}}, {}, SK_JUMP, .2f},
  {"Реактивный ранец", {{Ti, 4}, {De, 1}, {Cu, 3}}, {}, SK_JUMP, .6f},
  {"Утяжелитель рукояти", {{Fe, 3}, {Wd, 2}}, {}, SK_MELEE, .15f},
  {"Перчатки с шипами", {{Hi, 2}, {Bo, 4}}, {}, SK_MELEE, .12f},
  {"Титановый клинок", {{Ti, 3}, {C, 2}}, {}, SK_MELEE, .3f},
  {"Коллиматор", {{Si, 2}, {Cu, 2}}, {}, SK_RANGED, .12f},
  {"Нарезной ствол", {{Fe, 5}, {C, 2}}, {}, SK_RANGED, .15f},
  {"Усиленная пружина затвора", {{Ti, 2}, {Fe, 2}}, {}, SK_RANGED, .2f},
  {"Пояс сборщика", {{Hi, 3}, {Fi, 4}}, {}, SK_HARVEST, .2f},
  {"Садовые перчатки", {{Fi, 5}, {Hi, 1}}, {}, SK_HARVEST, .2f},
  {"Большой заплечный короб", {{Wd, 6}, {Fi, 6}}, {}, SK_HARVEST, .3f},
  {"Твердосплавная коронка бура", {{W, 1}, {Fe, 2}}, {}, SK_MINE, .35f},
  {"Вибробур", {{Ti, 2}, {Cu, 3}}, {}, SK_MINE, .35f},
  {"Анализатор породы", {{Si, 4}, {Cu, 2}}, {}, SK_MINE, .3f},
  {"Нож мясника", {{Fe, 3}, {Hi, 1}}, {}, SK_BUTCHER, .25f},
  {"Костяные крючья", {{Bo, 5}, {Fi, 2}}, {}, SK_BUTCHER, .2f},
  {"Второй баллончик", {{Fe, 5}, {Po, 2}}, {}, SK_AIR, 30},
  {"Сжатый баллон", {{Ti, 3}, {Po, 3}}, {}, SK_AIR, 60},
  {"Двойная мембрана фильтра", {{Po, 3}, {C, 3}}, {}, SK_FILTER, .25f},
  {"Свинцовая прокладка фильтра", {{Pb, 2}, {Fi, 3}}, {}, SK_FILTER, .2f},
  {"Свинцовый жилет", {{Pb, 5}, {Hi, 2}}, {}, SK_RAD, .4f},
  {"Антирадиационный шлем", {{Pb, 3}, {Si, 3}}, {}, SK_RAD, .35f},
  {"Термоконтейнер с пайками", {{Po, 2}, {Fe, 2}}, {}, SK_HUNGER, .15f},
  {"Приправы в кармане", {{He, 6}, {Fi, 2}}, {}, SK_HUNGER, .12f},
  {"Влагоулавливающий воротник", {{Po, 2}, {Fi, 4}}, {}, SK_THIRST, .18f},
  {"Трубка для питья", {{Po, 2}, {Hi, 1}}, {}, SK_THIRST, .12f},
  {"Походные фляги", {{Hi, 4}, {Bo, 2}}, {}, SK_CANTEEN, 4},
  {"Канистра для воды", {{Po, 4}, {Fe, 2}}, {}, SK_CANTEEN, 6},
  {"Жгут и бинты в поясе", {{Fi, 6}, {He, 4}}, {}, SK_BLEED, .5f},
  {"Браслет жизнеобеспечения", {{Si, 4}, {Cu, 4}, {Gl, 1}}, {}, SK_REGEN, .15f},
  {"Талисман охотника", {{Bo, 4}, {Gl, 2}, {Hi, 2}}, {}, SK_REGEN, .1f},
};

const char* buffText(int b) {
  static const char* t[BF_COUNT] = {"силы не убывают", "мороз не страшен", "жара не страшна", "фильтр не забивается", "никто не нападёт первым",
                                    "удары и выстрелы +35%", "урон по вам −40%", "звери вас почти не видят", "бег на четверть быстрее", "раны затягиваются"};
  return t[b];
}
}

const ExtraDef& extraDef(int i) { return TABLE[std::max(0, std::min(i, 4 * HC_PER_TAB - 1))]; }

std::string extraInfo(const ExtraDef& d) {
  std::string out; char b[96];
  auto add = [&](const char* s) { if (!out.empty()) out += ", "; out += s; };
  if (d.stat >= 0) {
    static const char* t[SK_COUNT] = {"урон по вам", "защита от холода", "защита от жары", "расход сил", "заметность", "скорость", "урон вблизи", "урон выстрелов",
      "сбор растений", "шанс лишней руды", "кислород скафандра", "износ фильтра", "голод", "жажда", "лечение в секунду", "мест во фляге", "защита от радиации",
      "урон от кровотечения", "высота прыжка", "шкуры и кость"};
    bool minus = d.stat == SK_ARMOR || d.stat == SK_ENDURE || d.stat == SK_STEALTH || d.stat == SK_FILTER || d.stat == SK_HUNGER || d.stat == SK_THIRST || d.stat == SK_BLEED;
    if (d.stat == SK_AIR || d.stat == SK_CANTEEN) snprintf(b, sizeof b, "насовсем: %s +%.0f", t[d.stat], d.statV);
    else if (d.stat == SK_REGEN) snprintf(b, sizeof b, "насовсем: %s +%.2f", t[d.stat], d.statV);
    else snprintf(b, sizeof b, "насовсем: %s %s%.0f%%", t[d.stat], minus ? "−" : "+", d.statV * 100);
    add(b);
  }
  for (const Fx& f : d.fx) {
    switch (f.kind) {
      case EF_FOOD: snprintf(b, sizeof b, "+%.0f сытости", f.v); break;
      case EF_WATER: snprintf(b, sizeof b, "+%.0f воды", f.v); break;
      case EF_HEALTH: snprintf(b, sizeof b, "+%.0f здоровья", f.v); break;
      case EF_STAMINA: snprintf(b, sizeof b, "+%.0f сил", f.v); break;
      case EF_O2: snprintf(b, sizeof b, "+%.0f кислорода в скафандр", f.v); break;
      case EF_FILTER: snprintf(b, sizeof b, "фильтр как новый"); break;
      case EF_CANTEEN: snprintf(b, sizeof b, "+%.0f порции во флягу", f.v); break;
      case EF_BUFF: snprintf(b, sizeof b, "%.1f мин: %s", f.v / 60, buffText(f.arg)); break;
      case EF_NAILS: snprintf(b, sizeof b, "гвозди и дротики ×%.0f", f.v); break;
      case EF_SHELLS: snprintf(b, sizeof b, "картечь ×%.0f", f.v); break;
      case EF_FLARES: snprintf(b, sizeof b, "сигнальные огни ×%.0f", f.v); break;
      case EF_MEDKIT: snprintf(b, sizeof b, "аптечки ×%.0f", f.v); break;
      case EF_LURE: snprintf(b, sizeof b, "приманивает хищников за %.0f м", f.v); break;
      case EF_SCARE: snprintf(b, sizeof b, "кольцо огня %.0f м: звери разбегаются", f.v); break;
      case EF_BOMB: snprintf(b, sizeof b, "взрыв перед вами: урон %.0f", f.v); break;
      case EF_STUN: snprintf(b, sizeof b, "оглушает зверей вокруг на %.0f с", f.v); break;
      case EF_RES: snprintf(b, sizeof b, "%s +%.0f", resName(f.arg), f.v); break;
      case EF_FUEL: snprintf(b, sizeof b, "+%.0f топлива кораблю", f.v); break;
      case EF_HULL: snprintf(b, sizeof b, "+%.0f прочности корпуса", f.v); break;
      case EF_POWER: snprintf(b, sizeof b, "+%.0f энергии корабля", f.v); break;
      case EF_SHIPO2: snprintf(b, sizeof b, "+%.0f кислорода в баки", f.v); break;
      case EF_HEAT: snprintf(b, sizeof b, "нагрев двигателя −%.0f", f.v); break;
      case EF_PART: snprintf(b, sizeof b, "запасная деталь «%s»", faultDef(f.arg).part); break;
      default: continue;
    }
    add(b);
  }
  return out;
}

void Systems::recount() {
  for (float& v : stats) v = 0;
  for (int k = 0; k < HC_PER_TAB; k++) if (extra[(size_t)k]) { const ExtraDef& d = extraDef(3 * HC_PER_TAB + k); if (d.stat >= 0) stats[d.stat] += d.statV; }
  // потолки: неуязвимым и невидимым стать нельзя
  static const float cap[SK_COUNT] = {.55f, .75f, .75f, .6f, .5f, .3f, .9f, .8f, 1.2f, 1.f, 200, .7f, .5f, .5f, .5f, 20, .85f, .8f, 1.f, .8f};
  for (int i = 0; i < SK_COUNT; i++) stats[i] = std::min(stats[i], cap[i]);
}

bool Systems::canExtra(int k) const {
  const ExtraDef& d = extraDef(k);
  if (d.stat >= 0) return !extra[(size_t)(k - 3 * HC_PER_TAB)];
  bool useful = false;
  for (const Fx& f : d.fx) switch (f.kind) {
    case EF_NONE: break;
    case EF_FOOD: useful |= food <= 92; break;
    case EF_WATER: useful |= water <= 92; break;
    case EF_HEALTH: useful |= health < 99; break;
    case EF_STAMINA: useful |= stamina < 90; break;
    case EF_O2: useful |= suitO2 < suitCap() - 5; break;
    case EF_FILTER: useful |= filter < 95; break;
    case EF_CANTEEN: useful |= canteen < canteenCap(); break;
    case EF_LURE: case EF_SCARE: case EF_BOMB: case EF_STUN: if (!outdoors) return false; useful = true; break;
    case EF_FUEL: useful |= fuel < fuelCap() - 1; break;
    case EF_HULL: useful |= hull < 99; break;
    case EF_POWER: useful |= power < 99; break;
    case EF_SHIPO2: useful |= o2 < 99; break;
    case EF_HEAT: useful |= heat > 15; break;
    default: useful = true;
  }
  return useful;
}

void Systems::useExtra(int k) {
  const ExtraDef& d = extraDef(k);
  if (d.stat >= 0) { extra[(size_t)(k - 3 * HC_PER_TAB)] = true; recount(); return; }
  auto up100 = [](float& v, float add) { v = std::min(100.f, v + add); };
  for (const Fx& f : d.fx) switch (f.kind) {
    case EF_FOOD: up100(food, f.v); break;
    case EF_WATER: up100(water, f.v); break;
    case EF_HEALTH: up100(health, f.v); break;
    case EF_STAMINA: up100(stamina, f.v); break;
    case EF_O2: suitO2 = std::min(suitCap(), suitO2 + f.v); break;
    case EF_FILTER: filter = 100; break;
    case EF_CANTEEN: canteen = std::min(canteenCap(), canteen + (int)f.v); break;
    case EF_BUFF: buff[f.arg] = std::max(buff[f.arg], f.v); break;
    case EF_NAILS: nails += (int)f.v; break;
    case EF_SHELLS: shells += (int)f.v; break;
    case EF_FLARES: flares += (int)f.v; break;
    case EF_MEDKIT: medkits += (int)f.v; break;
    case EF_LURE: case EF_SCARE: case EF_BOMB: case EF_STUN: act = HC_BASE_COUNT + k; break;
    case EF_RES: inv[f.arg] += (int)f.v; break;
    case EF_FUEL: fuel = std::min(fuelCap(), fuel + f.v); break;
    case EF_HULL: up100(hull, f.v); break;
    case EF_POWER: up100(power, f.v); break;
    case EF_SHIPO2: up100(o2, f.v); break;
    case EF_HEAT: heat = std::max(5.f, heat - f.v); break;
    case EF_PART: parts[f.arg]++; break;
    default: break;
  }
}
