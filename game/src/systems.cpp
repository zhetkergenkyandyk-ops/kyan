#include "systems.h"
#include <sstream>

const FaultDef& faultDef(int f) {
  static const FaultDef d[F_COUNT] = {
    {"Перегорела лампа", "потолок кабины", "Вольфрамовая нить", "в кабине темно", {{R_TUNGSTEN, 1}, {R_COPPER, 1}, {0, 0}}, false},
    {"Встал воздушный насос", "кислородный блок", "Мембрана насоса", "воздух в кабине не обновляется", {{R_COPPER, 1}, {R_IRON, 2}, {0, 0}}, false},
    {"Забит кислородный фильтр", "кислородный блок", "Фильтрующий картридж", "кислород почти не вырабатывается", {{R_CARBON, 2}, {R_POLYMER, 1}, {0, 0}}, false},
    {"Треснула солнечная панель", "крыло снаружи", "Солнечная ячейка", "панели не дают тока", {{R_SILICON, 2}, {R_COPPER, 1}, {0, 0}}, true},
    {"Течь охлаждения", "трубы двигателя", "Патрубок", "двигатель не остывает", {{R_POLYMER, 1}, {R_COPPER, 1}, {0, 0}}, false},
    {"Прогорело сопло", "корма снаружи", "Вставка сопла", "тяга вдвое меньше", {{R_TITANIUM, 2}, {R_TUNGSTEN, 1}, {0, 0}}, true},
    {"Пробоина в обшивке", "борт снаружи", "Заплата", "из кабины уходит воздух", {{R_IRON, 3}, {0, 0}, {0, 0}}, true},
    {"Выгорела проводка", "силовой щит", "Жгут проводов", "батарея быстро садится", {{R_COPPER, 2}, {0, 0}, {0, 0}}, false},
    {"Отказал регулятор реактора", "силовой щит", "Регулирующий стержень", "реактор молчит", {{R_TUNGSTEN, 1}, {R_LEAD, 2}, {0, 0}}, false},
  };
  return d[f];
}
const UpgradeDef& upgradeDef(int u) {
  static const UpgradeDef d[U_COUNT] = {
    {"Бак топлива", "+60 к запасу топлива", "корабль тяжелее: расход выше", {{R_IRON, 4}, {R_TITANIUM, 1}, {0, 0}}, 2},
    {"Форсаж двигателя", "перелёты быстрее на треть", "двигатель греется сильнее", {{R_TITANIUM, 2}, {R_TUNGSTEN, 2}, {0, 0}}, 2},
    {"Радиатор", "остывание быстрее в полтора раза", "корабль тяжелее", {{R_COPPER, 4}, {R_IRON, 2}, {0, 0}}, 2},
    {"Панели", "+60% тока от звезды", "панели чаще ловят метеориты", {{R_SILICON, 4}, {R_COPPER, 2}, {0, 0}}, 2},
    {"Броня корпуса", "вдвое меньше урона", "корабль заметно тяжелее", {{R_TITANIUM, 3}, {R_LEAD, 2}, {0, 0}}, 1},
    {"Фильтр скафандра", "ядовитый воздух разъедает фильтр вчетверо медленнее", "фильтр требует углерод для чистки", {{R_CARBON, 2}, {R_POLYMER, 2}, {R_SILICON, 1}}, 1},
    {"Утепление скафандра", "жара и холод почти не вредят", "кислород уходит чуть быстрее", {{R_POLYMER, 3}, {R_COPPER, 2}, {0, 0}}, 1},
    {"Баллон", "+60% кислорода в скафандре", "шаг чуть медленнее", {{R_TITANIUM, 2}, {R_IRON, 2}, {0, 0}}, 1},
    {"Катушки прыжка", "дальность прыжка +3 св. лет", "прыжки греют сильнее", {{R_DEUTERIUM, 3}, {R_TUNGSTEN, 2}, {R_URANIUM, 1}}, 2},
  };
  return d[u];
}

const GearDef& gearDef(int g) {
  static const GearDef d[G_COUNT] = {
    {"Копьё", "ближний бой, 3 метра: тихо и без патронов", {{R_IRON, 2}, {R_CARBON, 1}, {0, 0}}, 1},
    {"Гвоздемёт", "стреляет на 60 м, очередью", {{R_IRON, 2}, {R_COPPER, 2}, {R_POLYMER, 1}}, 1},
    {"Картечница", "в упор валит и отбрасывает", {{R_TITANIUM, 2}, {R_IRON, 2}, {R_COPPER, 1}}, 1},
    {"Гвозди ×20", "заряд для гвоздемёта", {{R_IRON, 1}, {0, 0}, {0, 0}}, 20},
    {"Картечь ×6", "заряд для картечницы", {{R_IRON, 1}, {R_CARBON, 1}, {0, 0}}, 6},
    {"Сигнальные огни ×2", "отпугивают хищников, клавиша G", {{R_CARBON, 1}, {0, 0}, {0, 0}}, 2},
    {"Аптечка", "+45 здоровья и останавливает кровь, клавиша H", {{R_CARBON, 1}, {R_POLYMER, 1}, {0, 0}}, 1},
  };
  return d[g];
}
bool Systems::craftGear(int g) {
  const GearDef& d = gearDef(g);
  if (g < 3 && gear[g]) return false;
  if (!canPay(d.need)) return false;
  pay(d.need);
  if (g < 3) { gear[g] = true; if (g == G_NAILER) nails += 12; if (g == G_SHOTGUN) shells += 4; }
  else if (g == G_NAILS) nails += d.amount;
  else if (g == G_SHELLS) shells += d.amount;
  else if (g == G_MEDKIT) medkits += d.amount;
  else flares += d.amount;
  say(std::string("Собрано: ") + d.name); return true;
}

const HandDef& handDef(int i) {
  static const HandDef d[HC_BASE_COUNT] = {
    {"Факелы ×2", "сигнальные огни, отпугивают зверей (G)", {{R_WOOD, 1}, {R_FIBER, 1}, {0, 0}}},
    {"Травяная повязка", "аптечка: +45 здоровья, останавливает кровь (H)", {{R_HERB, 3}, {R_FIBER, 1}, {0, 0}}},
    {"Травяной отвар", "выпить сразу: +25 здоровья и воды, силы восстановлены", {{R_HERB, 2}, {R_BERRY, 2}, {0, 0}}},
    {"Плодовый паёк", "съесть сразу: +45 сытости", {{R_BERRY, 4}, {0, 0}, {0, 0}}},
    {"Древесный уголь", "1 углерод: для деталей и топлива", {{R_WOOD, 3}, {0, 0}, {0, 0}}},
    {"Растительный полимер", "1 полимер из волокна", {{R_FIBER, 4}, {0, 0}, {0, 0}}},
    {"Чистый фильтр", "фильтр скафандра как новый", {{R_FIBER, 3}, {R_WOOD, 1}, {0, 0}}},
    {"Деревянные дротики ×20", "заряд для гвоздемёта", {{R_WOOD, 2}, {0, 0}, {0, 0}}},
    {"Деревянное копьё", "копьё без единого куска железа", {{R_WOOD, 4}, {R_FIBER, 3}, {0, 0}}},
    {"Биотопливо", "+25 топлива кораблю", {{R_WOOD, 4}, {R_FIBER, 2}, {0, 0}}},
    {"Вяленое мясо", "съесть сразу: +65 сытости без риска", {{R_BIOMASS, 2}, {R_WOOD, 1}, {0, 0}}},
    {"Походная похлёбка", "+50 сытости, +30 воды, +10 здоровья", {{R_BIOMASS, 1}, {R_HERB, 1}, {R_BERRY, 2}}},
    {"Бодрящая настойка", "3 минуты силы не убывают", {{R_HERB, 2}, {R_GLAND, 1}, {0, 0}}},
    {"Согревающий отвар", "4 минуты мороз не страшен", {{R_HERB, 2}, {R_WOOD, 1}, {0, 0}}},
    {"Прохладный морс", "4 минуты жара не страшна", {{R_BERRY, 3}, {R_HERB, 1}, {0, 0}}},
    {"Противоядие", "фильтр чист и 3 минуты не забивается", {{R_GLAND, 1}, {R_HERB, 2}, {0, 0}}},
    {"Кислородная свеча", "+35 кислорода в скафандре", {{R_WOOD, 2}, {R_HERB, 2}, {0, 0}}},
    {"Приманка", "бросить перед собой: хищники идут на запах", {{R_BIOMASS, 2}, {R_HERB, 1}, {0, 0}}},
    {"Отпугивающая мазь", "2,5 минуты никто не нападёт первым", {{R_HERB, 3}, {R_GLAND, 1}, {0, 0}}},
    {"Дымовая завеса", "круг огня и дыма: звери вокруг разбегаются", {{R_WOOD, 2}, {R_FIBER, 2}, {R_HERB, 1}}},
    {"Костяные дротики ×30", "заряд для гвоздемёта", {{R_BONE, 2}, {0, 0}, {0, 0}}},
    {"Жилы", "3 волокна из шкуры", {{R_HIDE, 1}, {0, 0}, {0, 0}}},
    {"Дублёная кожа", "2 полимера", {{R_HIDE, 2}, {R_WOOD, 1}, {0, 0}}},
    {"Костяной клей", "1 полимер", {{R_BONE, 2}, {0, 0}, {0, 0}}},
    {"Костная мука", "2 углерода", {{R_BONE, 3}, {0, 0}, {0, 0}}},
    {"Топливо из желёз", "+40 топлива кораблю", {{R_GLAND, 2}, {0, 0}, {0, 0}}},
    {"Заплата из шкур", "+12 прочности корпуса", {{R_HIDE, 3}, {R_BONE, 2}, {0, 0}}},
    {"Живая батарея", "+25 энергии кораблю", {{R_GLAND, 1}, {R_COPPER, 1}, {0, 0}}},
    {"Меховая накидка", "мороз почти не берёт и не будит голод", {{R_HIDE, 4}, {R_FIBER, 3}, {0, 0}}},
    {"Теневая накидка", "жара почти не берёт и не будит жажду", {{R_FIBER, 8}, {R_HIDE, 1}, {0, 0}}},
    {"Костяные пластины", "укусы и удары на треть слабее", {{R_BONE, 6}, {R_HIDE, 3}, {0, 0}}},
    {"Кожаные сапоги", "бег отнимает меньше сил", {{R_HIDE, 3}, {R_FIBER, 2}, {0, 0}}},
    {"Маскировочный плащ", "звери замечают вас гораздо позже", {{R_FIBER, 10}, {R_HIDE, 2}, {R_HERB, 2}}},
    {"Костяной наконечник", "копьё бьёт в полтора раза сильнее", {{R_BONE, 4}, {R_FIBER, 2}, {0, 0}}},
    {"Кремнёвое лезвие топора", "дерева с деревьев в полтора раза больше", {{R_SILICON, 2}, {R_WOOD, 3}, {0, 0}}},
    {"Разделочный нож", "разделка быстрее, шкур и костей больше", {{R_BONE, 2}, {R_WOOD, 1}, {0, 0}}},
    {"Бурдюк", "фляга вдвое вместительнее", {{R_HIDE, 3}, {R_FIBER, 2}, {0, 0}}},
    {"Губчатый фильтр", "фильтр скафандра забивается вдвое медленнее", {{R_FIBER, 6}, {R_WOOD, 2}, {R_HERB, 2}}},
    {"Плетёная корзина", "при сборе +1 ко всему", {{R_FIBER, 8}, {R_WOOD, 2}, {0, 0}}},
    {"Калёные наконечники", "дротики и гвозди бьют сильнее", {{R_BONE, 4}, {R_CARBON, 2}, {0, 0}}},
    {"Ядовитая обмазка", "удар копьём надолго оглушает", {{R_GLAND, 3}, {R_HERB, 2}, {0, 0}}},
  };
  if (i < HC_BASE_COUNT) return d[std::max(i, 0)];
  static std::vector<HandDef> more; static std::vector<std::string> text;
  if (more.empty()) {
    for (int k = 0; k < HC_COUNT - HC_BASE_COUNT; k++) text.push_back(extraInfo(extraDef(k)));
    for (int k = 0; k < HC_COUNT - HC_BASE_COUNT; k++) { const ExtraDef& e = extraDef(k); more.push_back({e.name, text[(size_t)k].c_str(), {e.need[0], e.need[1], e.need[2]}}); }
  }
  return more[(size_t)clampi(i - HC_BASE_COUNT, 0, HC_COUNT - HC_BASE_COUNT - 1)];
}
int handCategory(int i) {
  if (i >= HC_BASE_COUNT) return (i - HC_BASE_COUNT) / HC_PER_TAB;   // порядок вкладок: еда, охота, материалы, снаряжение
  if (i >= HC_FUR || i == HC_SPEAR) return CAT_KIT;
  if (i == HC_FLARES || i == HC_DARTS || (i >= HC_LURE && i <= HC_BONEDARTS)) return CAT_HUNT;
  if (i == HC_CHARCOAL || i == HC_POLYMER || i == HC_BIOFUEL || i >= HC_SINEW) return CAT_STUFF;
  return CAT_FOOD;
}
bool Systems::canHandCraft(int i) const {
  if (!canPay(handDef(i).need)) return false;
  if (i >= HC_BASE_COUNT) return canExtra(i - HC_BASE_COUNT);
  if (i >= HC_FUR) return !has(i - HC_FUR);
  if (i == HC_JERKY) return food <= 92;
  if (i == HC_STEW) return food <= 92 || water <= 92;
  if (i == HC_AIRCANDLE) return suitO2 < suitCap() - 5;
  if (i == HC_LURE || i == HC_SMOKE) return outdoors;
  if (i == HC_OIL) return fuel < fuelCap() - 1;
  if (i == HC_PATCH) return hull < 99;
  if (i == HC_CHARGE) return power < 99;
  if (i == HC_SPEAR) return !gear[G_SPEAR];
  if (i == HC_BREW) return health < 99 || water < 96 || stamina < 90;
  if (i == HC_RATION) return food <= 92;
  if (i == HC_FILTER) return filter < 95;
  if (i == HC_BIOFUEL) return fuel < fuelCap() - 1;
  return true;
}
bool Systems::handCraft(int i) {
  if (i < 0 || i >= HC_COUNT || !canHandCraft(i)) return false;
  pay(handDef(i).need);
  if (i >= HC_BASE_COUNT) { useExtra(i - HC_BASE_COUNT); say(std::string("Готово: ") + handDef(i).name); return true; }
  if (i >= HC_FUR) kit |= 1u << (i - HC_FUR);
  switch (i) {
    case HC_JERKY: food = std::min(100.f, food + 65); break;
    case HC_STEW: food = std::min(100.f, food + 50); water = std::min(100.f, water + 30); health = std::min(100.f, health + 10); break;
    case HC_TONIC: buff[BF_STAMINA] = 180; stamina = 100; break;
    case HC_WARMTEA: buff[BF_WARM] = 240; break;
    case HC_COOLDRINK: buff[BF_COOL] = 240; water = std::min(100.f, water + 10); break;
    case HC_ANTIDOTE: buff[BF_ANTIDOTE] = 180; filter = 100; break;
    case HC_AIRCANDLE: suitO2 = std::min(suitCap(), suitO2 + 35); break;
    case HC_LURE: case HC_SMOKE: act = i; break;
    case HC_REPEL: buff[BF_REPEL] = 150; break;
    case HC_BONEDARTS: nails += 30; break;
    case HC_SINEW: inv[R_FIBER] += 3; break;
    case HC_LEATHER: inv[R_POLYMER] += 2; break;
    case HC_GLUE: inv[R_POLYMER]++; break;
    case HC_BONEMEAL: inv[R_CARBON] += 2; break;
    case HC_OIL: fuel = std::min(fuelCap(), fuel + 40); break;
    case HC_PATCH: hull = std::min(100.f, hull + 12); break;
    case HC_CHARGE: power = std::min(100.f, power + 25); break;
    case HC_FLARES: flares += 2; break;
    case HC_BANDAGE: medkits++; break;
    case HC_BREW: health = std::min(100.f, health + 25); water = std::min(100.f, water + 25); stamina = 100; break;
    case HC_RATION: food = std::min(100.f, food + 45); break;
    case HC_CHARCOAL: inv[R_CARBON]++; break;
    case HC_POLYMER: inv[R_POLYMER]++; break;
    case HC_FILTER: filter = 100; break;
    case HC_DARTS: nails += 20; break;
    case HC_SPEAR: gear[G_SPEAR] = true; break;
    case HC_BIOFUEL: fuel = std::min(fuelCap(), fuel + 25); break;
  }
  say(std::string("Готово: ") + handDef(i).name); return true;
}

void Systems::breakPart(int f) {
  if (fault[f]) return;
  fault[f] = true; known[f] = false;
  say(std::string("Что-то сломалось: ") + faultDef(f).symptom);
}
bool Systems::canPay(const Cost* c) const { for (int i = 0; i < 3; i++) if (c[i].n > 0 && inv[c[i].res] < c[i].n) return false; return true; }
void Systems::pay(const Cost* c) { for (int i = 0; i < 3; i++) if (c[i].n > 0) inv[c[i].res] -= c[i].n; }
bool Systems::craft(int f) {
  if (!canPay(faultDef(f).need)) return false;
  pay(faultDef(f).need); parts[f]++; say(std::string("Собрано: ") + faultDef(f).part); return true;
}
bool Systems::install(int f) {
  if (!fault[f] || parts[f] <= 0) return false;
  parts[f]--; fault[f] = false; known[f] = false;
  if (f == F_BREACH) hull = std::min(100.f, hull + 30);
  say(std::string("Исправлено: ") + faultDef(f).name); return true;
}
bool Systems::upgrade(int u) {
  const UpgradeDef& d = upgradeDef(u);
  if (up[u] >= d.max || !canPay(d.need)) return false;
  pay(d.need); up[u]++; say(std::string("Улучшено: ") + d.name); return true;
}
bool Systems::refine(int res) {
  float yield = res == R_DEUTERIUM ? 60 : res == R_ICE ? 30 : res == R_CARBON ? 15 : res == R_URANIUM ? 90 : res == R_BIOMASS ? 22 : 0;
  if (yield == 0 || inv[res] <= 0 || fuel >= fuelCap() - 1) return false;
  inv[res]--; fuel = std::min(fuelCap(), fuel + yield); heat = std::min(100.f, heat + 3); say(std::string("Переработано в топливо: ") + resName(res)); return true;
}
bool Systems::electrolyze() {
  if (inv[R_ICE] <= 0 || o2 >= 99 || power < 8) return false;
  inv[R_ICE]--; power -= 8; o2 = std::min(100.f, o2 + 30); say("Лёд разложен на кислород"); return true;
}
bool Systems::drink() {
  if (canteen <= 0 || water > 96) return false;
  canteen--; water = std::min(100.f, water + 36); return true;
}
bool Systems::eat(bool cooked, Rng& r) {
  if (food > 96) return false;
  if (inv[R_BERRY] > 0 && (inv[R_BIOMASS] <= 0 || !cooked)) {   // плоды безопаснее сырого мяса
    inv[R_BERRY]--; food = std::min(100.f, food + 12); water = std::min(100.f, water + 7); say("Горсть плодов"); return true;
  }
  if (inv[R_BIOMASS] <= 0) return false;
  inv[R_BIOMASS]--; food = std::min(100.f, food + (cooked ? 40.f : 20.f)); water = std::min(100.f, water + 3);
  if (cooked) say("Жареное мясо: сытно");
  else if (r.chance(.3f)) { health = std::max(1.f, health - 12); say("Отравление сырым мясом. Жарьте его на корабле"); }
  else say("Сырое мясо: немного сытости");
  return true;
}
bool Systems::useMedkit() {
  if (medkits <= 0 || (health > 99 && bleed <= 0)) return false;
  medkits--; bleed = 0; health = std::min(100.f, health + 45); say("Раны перевязаны"); return true;
}
bool Systems::meltIce() {
  if (inv[R_ICE] <= 0 || canteen >= canteenCap()) return false;
  inv[R_ICE]--; canteen = std::min(canteenCap(), canteen + 2); say("Лёд растоплен: вода во фляге"); return true;
}

void Systems::tick(float dt, const World& w, Rng& r) {
  // электричество: панели + реактор на топливе − жизнеобеспечение
  float gain = fault[F_PANEL] ? 0 : .55f * w.sun * (1 + up[U_PANELS] * .6f);
  if (!fault[F_REGULATOR] && fuel > 0 && power < 60) { gain += .35f; fuel = std::max(0.f, fuel - .0015f * dt); }
  float drain = .22f + (fault[F_WIRING] ? .45f : 0);
  power = clampf(power + (gain - drain) * dt, 0, 100);
  bool live = power > 1;
  // охлаждение
  float cool = (fault[F_COOLANT] ? .7f : 3.8f) * (1 + up[U_RADIATOR] * .5f);
  if (!w.moving) heat = std::max(w.space ? 5.f : clampf(w.tempC * .35f, 5, 60), heat - cool * dt);
  if (heat > 92) { hull = std::max(0.f, hull - .5f * dt); if (r.chance(dt * .005f)) breakPart(r.chance(.5f) ? F_COOLANT : F_WIRING); }
  // кислород корабля и воздух кабины
  if (live && !fault[F_FILTER]) o2 = std::min(100.f, o2 + .06f * dt);
  bool pumpOk = !fault[F_PUMP] && live;
  float airD = 0;
  if (w.inside) airD -= .22f;
  if (pumpOk && o2 > 0 && air < 100) { float add = std::min(1.2f * dt, 100 - air); air += add; o2 = std::max(0.f, o2 - add * .12f); }
  if (pumpOk && w.inside && o2 > 0) { airD += .22f; o2 = std::max(0.f, o2 - .035f * dt); }
  if (fault[F_BREACH] && (w.space || !w.breathable)) airD -= .7f;
  if (!w.space && w.breathable && fault[F_BREACH]) airD = 0;
  air = clampf(air + airD * dt, 0, 100);
  // скафандр и человек
  if (w.inside) {
    float take = std::min((suitCap() - suitO2), 14 * dt);
    if (take > 0 && o2 > 0) { suitO2 += take; o2 = std::max(0.f, o2 - take * .06f); }
    filter = std::min(100.f, filter + 2 * dt);
    if (air < 12) health -= 3.2f * dt;
    else if (food > 35 && water > 35 && bleed <= 0) health = std::min(100.f, health + .22f * dt);
  } else {
    float use = w.breathable ? 0 : (.42f + .2f * w.work) * (up[U_SUITTHERMO] ? 1.1f : 1);
    suitO2 = std::max(0.f, suitO2 - use * dt);
    if (w.breathable) suitO2 = std::min(suitCap(), suitO2 + 1.5f * dt);
    if (suitO2 <= 0) health -= 6 * dt;
    if (w.toxin > .004f && buff[BF_ANTIDOTE] <= 0) { filter = std::max(0.f, filter - (.4f + w.toxin * 9) * (up[U_SUITFILTER] ? .25f : 1) * (has(KT_SPONGE) ? .5f : 1) * (1 - stats[SK_FILTER]) * dt); if (filter <= 0) health -= (1 + w.toxin * 30) * dt; }
    float prot = up[U_SUITTHERMO] ? .12f : 1;
    if (w.tempC > 48 && buff[BF_COOL] <= 0) health -= std::min(2.5f, (w.tempC - 48) * .03f) * prot * (has(KT_SHADE) ? .25f : 1) * (1 - stats[SK_COOL]) * dt;
    if (w.tempC < -45 && buff[BF_WARM] <= 0) health -= std::min(2.5f, (-45 - w.tempC) * .025f) * prot * (has(KT_FUR) ? .25f : 1) * (1 - stats[SK_WARM]) * dt;
    if (w.radiation > .55f) health -= (w.radiation - .55f) * .8f * (1 - stats[SK_RAD]) * dt;
  }
  if (!w.inside && w.shelter) {   // в отсеке базы: скафандр заправляется, раны затягиваются
    suitO2 = std::min(suitCap(), suitO2 + 9 * dt); filter = std::min(100.f, filter + 1.5f * dt);
    if (food > 35 && water > 35 && bleed <= 0) health = std::min(100.f, health + .22f * dt);
  }
  // голод, жажда, силы и кровь
  float hot = !w.inside && !has(KT_SHADE) && buff[BF_COOL] <= 0 ? saturate((w.tempC - 28) / 40) : 0, cold = !w.inside && !has(KT_FUR) && buff[BF_WARM] <= 0 ? saturate(-w.tempC / 50) : 0;
  water = std::max(0.f, water - (.11f + .09f * hot + .1f * w.work) * (1 - stats[SK_THIRST]) * dt);
  food = std::max(0.f, food - (.075f + .06f * cold + .07f * w.work) * (1 - stats[SK_HUNGER]) * dt);
  if (food > 20 && water > 20 && bleed <= 0) health = std::min(100.f, health + (stats[SK_REGEN] + (buff[BF_REGEN] > 0 ? .7f : 0)) * dt);
  if (water <= 0) health -= 1.1f * dt;
  if (food <= 0) health -= .6f * dt;
  if (bleed > 0) { bleed = std::max(0.f, bleed - dt); health -= .7f * (1 - stats[SK_BLEED]) * dt; }
  float fit = food < 25 || water < 25 ? .4f : 1.f;   // голодный и жаждущий восстанавливается плохо
  stamina = clampf(stamina + (w.work > 0 ? -7.f * w.work * (buff[BF_STAMINA] > 0 ? 0.f : has(KT_BOOTS) ? .6f : 1.f) * (1 - stats[SK_ENDURE]) : 15.f * fit) * dt, 0, 100);
  for (float& v : buff) v = std::max(0.f, v - dt);
  if (live && canteen < canteenCap()) { condense += dt / 360; if (condense >= 1) { condense = 0; canteen++; } }   // конденсат системы жизнеобеспечения
  health = clampf(health, 0, 100);
  if (hull <= 0) { breakPart(F_BREACH); }
  // износ со временем
  if (r.chance(dt / 2700.f)) {   // примерно раз в 45 минут
    static const int age[] = {F_LAMP, F_FILTER, F_PUMP, F_WIRING, F_COOLANT}; breakPart(age[r.irange(0, 4)]); }
  if (w.space && r.chance(dt / 2200.f * (1 + up[U_PANELS] * .3f))) {   // метеорит
    hull = std::max(0.f, hull - r.range(6, 16) * (up[U_ARMOR] ? .5f : 1)); say("Удар по корпусу");
    if (r.chance(.25f * (up[U_ARMOR] ? .5f : 1))) breakPart(r.chance(.5f) ? F_PANEL : F_BREACH);
  }
}

float Systems::flightFuel(float au, bool warp) const { return au * 1.2f * mass() * (warp ? 2.2f : 1) * (fault[F_NOZZLE] ? 1.4f : 1); }
float Systems::jumpFuel(float ly) const { return (2 + ly * .8f) * mass() * (fault[F_NOZZLE] ? 1.4f : 1); }
float Systems::takeoffFuel(float gravity) const { return (.8f + gravity * .15f) * mass() * (fault[F_NOZZLE] ? 1.3f : 1); }
void Systems::onLanding(float gravity, float wind, Rng& r) {
  float hit = std::max(0.f, gravity / 9.81f * 3.5f + wind * .3f - 2) * r.range(.5f, 1.5f) * (up[U_ARMOR] ? .5f : 1);
  hull = std::max(0.f, hull - hit);
  if (r.chance(.015f + hit * .004f)) { static const int f[] = {F_PANEL, F_NOZZLE, F_BREACH, F_LAMP}; breakPart(f[r.irange(0, 3)]); }
}
void Systems::onTravel(bool warp, float danger, Rng& r) {
  if (!warp) return;
  heat = std::min(100.f, heat + 26 * (1 + up[U_ENGINE] * .3f + up[U_WARP] * .1f));
  if (r.chance(.012f + danger * .025f)) { static const int f[] = {F_COOLANT, F_NOZZLE, F_WIRING, F_REGULATOR, F_PUMP}; breakPart(f[r.irange(0, 4)]); }
}

void Systems::onBoost(float dt, float danger, Rng& r) {
  heat = std::min(100.f, heat + 1.4f * (1 + up[U_ENGINE] * .15f) / (1 + up[U_RADIATOR] * .35f) * dt);
  if (r.chance((.00018f + danger * .0003f) * dt)) { static const int f[] = {F_COOLANT, F_NOZZLE, F_WIRING, F_REGULATOR, F_PUMP}; breakPart(f[r.irange(0, 4)]); }
}

std::string Systems::save() const {
  std::ostringstream o;
  o << "sys " << fuel << ' ' << o2 << ' ' << power << ' ' << heat << ' ' << hull << ' ' << air << ' ' << suitO2 << ' ' << health << ' ' << filter << '\n';
  o << "inv"; for (int v : inv) o << ' ' << v; o << '\n';
  o << "kit " << kit; for (float v : buff) o << ' ' << v; o << '\n';
  o << "extra " << extra.to_string() << '\n';
  o << "parts"; for (int v : parts) o << ' ' << v; o << '\n';
  o << "fault"; for (bool v : fault) o << ' ' << v; o << '\n';
  o << "known"; for (bool v : known) o << ' ' << v; o << '\n';
  o << "up"; for (int v : up) o << ' ' << v; o << '\n';
  o << "gear " << gear[0] << ' ' << gear[1] << ' ' << gear[2] << ' ' << nails << ' ' << shells << ' ' << flares << '\n';
  o << "needs " << food << ' ' << water << ' ' << stamina << ' ' << bleed << ' ' << canteen << ' ' << medkits << '\n';
  o << "known_species"; for (uint32_t v : bestiary) o << ' ' << v; o << '\n';
  return o.str();
}
bool Systems::load(const std::string& text) {
  std::istringstream in(text); std::string line; int got = 0;
  while (std::getline(in, line)) {
    std::istringstream s(line); std::string k; s >> k;
    if (k == "sys") { s >> fuel >> o2 >> power >> heat >> hull >> air >> suitO2 >> health >> filter; if (s) got++; }
    else if (k == "inv") for (int& v : inv) s >> v;
    else if (k == "kit") { s >> kit; for (float& v : buff) if (!(s >> v)) v = 0; }
    else if (k == "extra") { std::string b; if (s >> b && b.size() == HC_PER_TAB && b.find_first_not_of("01") == std::string::npos) extra = std::bitset<HC_PER_TAB>(b); recount(); }
    else if (k == "parts") for (int& v : parts) s >> v;
    else if (k == "fault") for (bool& v : fault) s >> v;
    else if (k == "known") for (bool& v : known) s >> v;
    else if (k == "up") for (int& v : up) s >> v;
    else if (k == "gear") s >> gear[0] >> gear[1] >> gear[2] >> nails >> shells >> flares;
    else if (k == "needs") s >> food >> water >> stamina >> bleed >> canteen >> medkits;
    else if (k == "known_species") { uint32_t v; bestiary.clear(); while (s >> v) bestiary.insert(v); }
  }
  return got > 0;
}
