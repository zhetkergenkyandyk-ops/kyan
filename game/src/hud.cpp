// Интерфейс: меню, шлем, подсказки, панели корабля и карта галактики.
#include "editor/ui.h"
#include "game.h"
#include "build_extra.h"
#include "space.h"
#include "uikit.h"
#include <algorithm>

namespace kit {
float S = 1;

ImU32 rgba(float r, float g, float b, float a) { return ImGui::ColorConvertFloat4ToU32({r, g, b, a}); }
void text(ImDrawList* d, ImVec2 p, float size, ImU32 col, const std::string& t, int align, float wrap, bool bold) {
  ImFont* f = bold ? ui::fontHud : ui::fontMain; size *= S;
  if (align) { ImVec2 sz = f->CalcTextSizeA(size, 1e6f, wrap * S, t.c_str()); p.x -= align == 1 ? sz.x * .5f : sz.x; }
  d->AddText(f, size, {p.x + 1.5f * S, p.y + 1.5f * S}, rgba(0, 0, 0, .65f * ((col >> 24) / 255.f)), t.c_str(), nullptr, wrap * S);
  d->AddText(f, size, p, col, t.c_str(), nullptr, wrap * S);
}
ImVec2 textSize(float size, const std::string& t, float wrap) { return ui::fontHud->CalcTextSizeA(size * S, 1e6f, wrap * S, t.c_str()); }

bool button(const char* label, float w, bool enabled) {
  ImGui::BeginDisabled(!enabled); bool r = ImGui::Button(label, {w * S, 34 * S}); ImGui::EndDisabled();
  if (r) audio::play(SFX_CLICK, .6f);
  return r;
}
bool beginPanel(const char* title, float w, float h) {
  ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos({io.DisplaySize.x * .5f, io.DisplaySize.y * .5f}, ImGuiCond_Always, {.5f, .5f});
  ImGui::SetNextWindowSize({std::min(w * S, io.DisplaySize.x - 20), std::min(h * S, io.DisplaySize.y - 20)});
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(.02f, .05f, .08f, .93f));
  ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(.25f, .7f, .9f, .55f));
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.07f, .22f, .32f, 1));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.12f, .42f, .56f, 1));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(.9f, .45f, .1f, 1));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {22 * S, 18 * S});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8 * S);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4 * S);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {10 * S, 9 * S});
  ImGui::PushFont(ui::fontHud);
  bool open = ImGui::Begin(title, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
  ImGui::SetWindowFontScale(17 * S / 48);
  if (title[0] != '#') { ImGui::TextColored({.45f, .85f, 1, 1}, "%s", title); ImGui::Separator(); }
  return open;
}
void endPanel() { ImGui::End(); ImGui::PopFont(); ImGui::PopStyleVar(5); ImGui::PopStyleColor(5); }
}
using namespace kit;

void Game::uiMenu() {
  ImGuiIO& io = ImGui::GetIO(); ImDrawList* d = ImGui::GetBackgroundDrawList(); ImVec2 sz = io.DisplaySize;
  d->AddRectFilledMultiColor({0, 0}, {sz.x * .55f, sz.y}, rgba(0, 0, 0, .75f), rgba(0, 0, 0, 0), rgba(0, 0, 0, 0), rgba(0, 0, 0, .75f));
  float x = 70 * S, y = sz.y * .2f;
  text(d, {x, y}, 96, rgba(.92f, .97f, 1.f), "ДРЕЙФ");
  text(d, {x + 4 * S, y + 100 * S}, 18, rgba(.5f, .8f, 1.f), "Корабль. Неизвестная система. Что-то только что сломалось.", 0, 0, false);
  ImGui::SetNextWindowPos({x, y + 160 * S});
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.05f, .16f, .24f, .85f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.12f, .42f, .56f, 1));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8 * S, 10 * S});
  ImGui::PushFont(ui::fontHud);
  ImGui::Begin("##menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
  ImGui::SetWindowFontScale(19 * S / 48);
  if (hasSave && button("Продолжить", 300)) pendingAction = 2;
  if (button("Новая игра", 300)) pendingAction = 1;
  if (button("Управление", 300)) panel = panel == P_HELP ? P_NONE : P_HELP;
  if (button("Выход", 300)) quit = true;
  ImGui::Dummy({1, 12 * S});
  const char* q[] = {"Графика: низкая", "Графика: средняя", "Графика: высокая", "Графика: ультра", "Графика: лучи (RT)", "Графика: кино"};
  if (button(q[quality], 300)) quality = (quality + 1) % 6;
  ImGui::End(); ImGui::PopFont(); ImGui::PopStyleVar(2); ImGui::PopStyleColor(3);
  text(d, {x, sz.y - 34 * S}, 12, rgba(.6f, .65f, .7f, .8f), "Движок Quanta · модели и текстуры: Poly Haven (CC0)", 0, 0, false);
}

static const char* HELP =
  "WASD — ходить          Мышь — смотреть\n"
  "Shift — бежать           Пробел — прыжок / вверх в космосе\n"
  "Корабль: из кресла Пробел — взлёт, мышь — штурвал, W/S — тяга,\n"
  "A/D — вбок, Пробел/Ctrl — вверх/вниз (Ctrl у земли — посадка),\n"
  "Shift — суперскорость, ПКМ — осмотреться, V — вид снаружи,\n"
  "J — прыжок, Q — встать из кресла\n"
  "Ctrl / C — присесть (тише) / нырнуть / вниз в космосе\n"
  "M — карта миров · B — стройка (снаружи): колесо, ПКМ, ЛКМ, X\n"
  "В открытом космосе: трос 90 м, E — заварить пробоину, строить станцию\n"
  "E — действие (удерживать: чинить, разделывать тушу)\n"
  "1 бур · 2 копьё · 3 гвоздемёт · 4 картечница · 5 топор\n"
  "I — крафт и припасы (растения, шкуры, кость, железы); E у травоядного — угостить\n"
  "ЛКМ — удар / выстрел       G — сигнальный огонь\n"
  "F — сканер (в нём ЛКМ — анализ планеты)\n"
  "R — съесть мясо   T — попить   H — аптечка   E у воды — набрать флягу\n"
  "L — фонарь (ночью сам)  Tab — состояние корабля\n"
  "Esc — пауза            F11 — полный экран\n\n"
  "Что-то сломалось: подойдите, удерживайте E для диагностики,\n"
  "добудьте сырьё, соберите деталь на верстаке, установите.\n"
  "Топливо: лёд, дейтерий, уран, углерод — или мясо из туш.\n"
  "Следите за водой и сытостью: без них здоровье тает. Мясо на корабле\n"
  "жарится само и сытнее сырого. Ночью хищники смелее.\n"
  "Хищники не подходят к самому кораблю и боятся сигнального огня.";

void Game::uiHud() {
  ImGuiIO& io = ImGui::GetIO(); ImDrawList* d = ImGui::GetBackgroundDrawList(); ImVec2 sz = io.DisplaySize; ImVec2 c{sz.x * .5f, sz.y * .5f};
  bool outside = who != IN_SHIP, scanning = who == ON_FOOT && held == H_SCANNER;
  if (outside) {
    // стекло шлема: едва заметное затемнение по самым краям
    for (int i = 0; i < 2; i++) {
      float ex = sz.x * (.03f + i * .04f), ey = sz.y * (.04f + i * .05f); ImU32 k = rgba(0, 0, 0, .07f), o = rgba(0, 0, 0, 0);
      d->AddRectFilledMultiColor({0, 0}, {ex, sz.y}, k, o, o, k); d->AddRectFilledMultiColor({sz.x - ex, 0}, sz, o, k, k, o);
      d->AddRectFilledMultiColor({0, 0}, {sz.x, ey}, k, k, o, o); d->AddRectFilledMultiColor({0, sz.y - ey}, sz, o, o, k, k);
    }
    char b[200];
    if (who == ON_FOOT && planet) {
      const PlanetDesc& p = here();
      if (infoT > 0 && panel == P_NONE) {   // сведения о планете — только что вышли
        float a = saturate(infoT), t = planet->airTemp(pos.x, pos.z, dayT());
        snprintf(b, sizeof b, "%s · %.0f °C · %.2f g · %s · %s%s%s", p.name.c_str(), t, p.gravity / 9.81f, p.breathable() ? "воздух пригоден" : p.toxin > .004f ? "воздух ядовит" : "дышать нельзя", planet->wx.name, planet->swing > 4 ? " · " : "", planet->seasonName());
        text(d, {40 * S, 34 * S}, 14, rgba(.82f, .92f, 1.f, .9f * a), b);
      }
      vec3 to = shipAt - pos; float dist = std::sqrt(to.x * to.x + to.z * to.z);
      if (dist > 45) {   // метка корабля: стрелка в сторону дома
        float ang = std::atan2(-to.x, -to.z) - yaw; while (ang > PI) ang -= TAU; while (ang < -PI) ang += TAU;
        ImVec2 q{c.x, 40 * S}; float a = -ang, ux = std::sin(a), uy = -std::cos(a);
        d->AddTriangleFilled({q.x + ux * 9 * S, q.y + uy * 9 * S}, {q.x - ux * 5 * S - uy * 6 * S, q.y - uy * 5 * S + ux * 6 * S}, {q.x - ux * 5 * S + uy * 6 * S, q.y - uy * 5 * S - ux * 6 * S}, rgba(.5f, .75f, 1.f, .85f));
        snprintf(b, sizeof b, "%d м", (int)dist); text(d, {c.x, 52 * S}, 12, rgba(.7f, .85f, 1.f, .8f), b, 1);
      }
    } else {
      float tether = length(pos - (shipMatrix() * vec4(0, 1.2f, 5.4f, 1)).xyz()); bool station = base.nearestDist(gx, gy, -1, pos, spacePos) < 25;
      if (station && tether > 90) snprintf(b, sizeof b, "У станции · до корабля %.0f м", tether); else snprintf(b, sizeof b, "Трос %.0f / 90 м", tether);
      text(d, {c.x, 40 * S}, 13, rgba(.75f, .9f, 1.f, .85f), b, 1);
    }
    // метки своих баз и станций
    for (const Base& bs : base.bases) {
      if (!Builder::here(bs, gx, gy, baseWorld()) || bs.pieces.empty()) continue;
      vec3 to = Builder::cellPos(base.origin(bs, baseShift()), bs.pieces[0]) + vec3(0, 2, 0) - eyeWorld(); float dist = length(to); if (dist < 25) continue;
      float z = dot(to, camF); if (z <= 0) continue;
      float t = std::tan(fov * PI / 360), x = dot(to, camR) / (z * t), y = dot(to, camU) / (z * t);
      ImVec2 q{c.x + x * sz.y * .5f, c.y - y * sz.y * .5f}; if (q.x < 0 || q.x > sz.x || q.y < 0 || q.y > sz.y) continue;
      d->AddQuad({q.x, q.y - 7 * S}, {q.x + 7 * S, q.y}, {q.x, q.y + 7 * S}, {q.x - 7 * S, q.y}, rgba(1.f, .72f, .25f, .95f), 2 * S);
      char m[64]; snprintf(m, sizeof m, "%s · %d м", loc == LOC_SPACE ? "станция" : "база", (int)dist); text(d, {q.x, q.y + 11 * S}, 12, rgba(1.f, .82f, .45f, .95f), m, 1);
    }
  }
  if (panel == P_NONE && (loc == LOC_FLIGHT || loc == LOC_SPACE) && who != EVA) flightHud();
  if (panel == P_NONE) {   // выживание: тело и припасы — всегда перед глазами
    bool suit = outside && (who == EVA || !here().breathable());
    float x = 34 * S, y = sz.y - 56 * S;
    auto gauge = [&](const char* label, float v, float vmax, ImU32 col) {
      float k = saturate(v / vmax); if (k < .25f) col = rgba(1.f, .25f, .18f, .75f + .25f * std::sin(time * 7));
      text(d, {x, y - 8 * S}, 12, k < .25f ? col : rgba(.82f, .9f, 1.f, .85f), label);
      d->AddRectFilled({x + 68 * S, y - 2 * S}, {x + 188 * S, y + 3 * S}, rgba(0, 0, 0, .5f), 3 * S);
      d->AddRectFilled({x + 68 * S, y - 2 * S}, {x + 68 * S + 120 * S * k, y + 3 * S}, col, 3 * S);
      y -= 19 * S;
    };
    if (suit && (sys.filter < 99 || here().toxin > .004f)) gauge("Фильтр", sys.filter, 100, rgba(.8f, .8f, .8f, .9f));
    if (suit || sys.suitO2 < sys.suitCap() - 1) gauge("Кислород", sys.suitO2, sys.suitCap(), rgba(.55f, .9f, 1.f, .9f));
    if (sys.stamina < 99) gauge("Силы", sys.stamina, 100, winded ? rgba(1.f, .5f, .2f, .9f) : rgba(.9f, .9f, .6f, .9f));
    gauge("Вода", sys.water, 100, rgba(.3f, .65f, 1.f, .9f));
    gauge("Сытость", sys.food, 100, rgba(1.f, .68f, .3f, .9f));
    gauge("Здоровье", sys.health, 100, rgba(.45f, 1.f, .55f, .9f));
    std::string bag = "R мясо " + std::to_string(sys.inv[R_BIOMASS]) + "   T фляга " + std::to_string(sys.canteen) + "   H аптечки " + std::to_string(sys.medkits);
    for (int r : {(int)R_BERRY, (int)R_WOOD, (int)R_FIBER, (int)R_HERB}) if (sys.inv[r]) bag += std::string("   ") + resName(r) + " " + std::to_string(sys.inv[r]);
    bag += "   ·   I крафт";
    text(d, {x, sz.y - 36 * S}, 12, rgba(.75f, .85f, .95f, .8f), bag, 0, 0, false);
    const char* warn = sys.bleed > 0 ? "КРОВОТЕЧЕНИЕ" : sys.water <= 0 ? "ОБЕЗВОЖИВАНИЕ" : sys.food <= 0 ? "ГОЛОД" : sys.water < 25 ? "Хочется пить" : sys.food < 25 ? "Хочется есть" : nullptr;
    if (warn) text(d, {c.x, sz.y - 112 * S}, 17, rgba(1.f, .42f, .28f, .75f + .25f * std::sin(time * 4)), warn, 1);
  }
  if (panel == P_NONE && who != IN_SHIP && (shelter >= 0 || buildMode)) {   // энергия базы
    int bi = shelter >= 0 ? shelter : spot.base;
    if (bi >= 0 && bi < (int)base.bases.size()) {
      const Base& bs = base.bases[(size_t)bi]; char m[160];
      snprintf(m, sizeof m, "%sЭнергия базы %.0f / %.0f · приход %.1f · расход %.1f%s", shelter >= 0 ? (base.inHut ? "Дом: тепло и безопасно · " : bs.powered ? "Воздух и тепло · " : "Отсек обесточен · ") : "", bs.charge, bs.capacity(), bs.gen, bs.use, bs.powered ? "" : " — поставьте панели");
      text(d, {sz.x - 40 * S, 34 * S}, 13, bs.powered ? rgba(.6f, 1.f, .75f, .9f) : rgba(1.f, .55f, .35f, .95f), m, 2);
    }
  }
  if (panel == P_NONE && buildMode) {   // набор модулей
    const std::vector<int> list = modulesIn(moduleCat(buildSel));
    const int n = (int)list.size(), per = std::min(9, n), at = (int)(std::find(list.begin(), list.end(), buildSel) - list.begin()); float w = std::min(136 * S, (sz.x - 110 * S) / per), y = sz.y - 158 * S, top = y;
    const int from = clampi(at - per / 2, 0, n - per);   // лента: выбранное посередине
    for (int k = 0; k < per; k++) {
      int i = from + k; float x = c.x - w * per * .5f + w * k, edge = (k == 0 && from > 0) || (k == per - 1 && from + per < n) ? .45f : 1.f;
      const ModuleDef& md = moduleDef(list[(size_t)i]); bool on = i == at, can = sys.canPay(md.need);
      d->AddRectFilled({x + 2 * S, y}, {x + w - 2 * S, y + 40 * S}, on ? rgba(.12f, .36f, .5f, .92f) : rgba(.02f, .07f, .11f, .66f * edge), 6 * S);
      if (on) d->AddRect({x + 2 * S, y}, {x + w - 2 * S, y + 40 * S}, rgba(.45f, .9f, 1.f), 6 * S, 0, 1.5f * S);
      d->AddRectFilled({x + 8 * S, y + 35 * S}, {x + w - 8 * S, y + 37 * S}, can ? rgba(.4f, .95f, .6f, .8f * edge) : rgba(.9f, .45f, .3f, .45f * edge), S);   // хватает ли сырья
      text(d, {x + w * .5f, y + 11 * S}, on ? 13 : 12, can ? rgba(.92f, .97f, 1.f, edge) : rgba(.66f, .71f, .77f, .85f * edge), md.name, 1);
    }
    if (from > 0) text(d, {c.x - w * per * .5f - 14 * S, y + 9 * S}, 16, rgba(.8f, .9f, 1.f, .8f), "‹", 1);
    if (from + per < n) text(d, {c.x + w * per * .5f + 14 * S, y + 9 * S}, 16, rgba(.8f, .9f, 1.f, .8f), "›", 1);
    text(d, {c.x + w * per * .5f, y - 26 * S}, 11, rgba(.7f, .8f, .9f, .7f), std::to_string(at + 1) + " / " + std::to_string(n), 2, 0, false);
    for (int i = 0; i < BUILD_CATS; i++) {   // разделы: клавиши 1–6
      float tw = 118 * S, x = c.x - tw * BUILD_CATS * .5f + tw * i; bool on = i == moduleCat(buildSel);
      d->AddRectFilled({x + 2 * S, top - 30 * S}, {x + tw - 2 * S, top - 6 * S}, on ? rgba(.2f, .45f, .3f, .92f) : rgba(.02f, .07f, .11f, .6f), 4 * S);
      text(d, {x + tw * .5f, top - 26 * S}, 12, on ? rgba(1, 1, 1) : rgba(.7f, .8f, .9f, .85f), std::to_string(i + 1) + "  " + buildCatName(i), 1);
    }
    const ModuleDef& md = moduleDef(buildSel); std::string cost;
    for (const Cost& k : md.need) if (k.n > 0) { if (!cost.empty()) cost += ",  "; cost += std::string(resName(k.res)) + " " + std::to_string(sys.inv[k.res]) + "/" + std::to_string(k.n); }
    text(d, {c.x, y + 48 * S}, 14, sys.canPay(md.need) ? rgba(.65f, 1.f, .75f) : rgba(1.f, .62f, .4f), std::string(md.info) + "  ·  " + cost, 1);
    text(d, {c.x, y + 68 * S}, 12, rgba(.75f, .85f, .95f, .85f), spot.ok ? "1–6 — раздел · колесо — модуль · ПКМ — повернуть · ЛКМ (держать) — построить · СКМ — взять такую же · Z — отменить · X (держать) — разобрать · B — выйти" : (std::string(spot.why) + " · B — выйти").c_str(), 1, 0, false);
  }
  if (panel == P_NONE && stepT > 0 && !step.empty()) text(d, {40 * S, 58 * S}, 14, rgba(1.f, .82f, .5f, .95f * saturate(stepT)), ("Дальше: " + step).c_str());
  if (who == ON_FOOT && planet && panel == P_NONE) {
    // что в руках и сколько зарядов — одной строкой в углу
    const char* names[] = {"Бур", "Копьё", "Гвоздемёт", "Картечница", "Сканер", "Топор"};
    std::string now = names[held];
    if (held == H_NAILER) now += "  " + std::to_string(sys.nails);
    if (held == H_SHOTGUN) now += "  " + std::to_string(sys.shells);
    text(d, {sz.x - 40 * S, sz.y - 56 * S}, 17, rgba(.93f, .97f, 1.f, .92f), now, 2);
    text(d, {sz.x - 40 * S, sz.y - 34 * S}, 12, rgba(1.f, .66f, .4f, .8f), "G · огни " + std::to_string(sys.flares), 2);
    if (slotT > 0) {   // ряд инструментов появляется при смене и гаснет
      float a = saturate(slotT), w = 96 * S, x = c.x - w * 3, y = sz.y - 48 * S;
      for (int n = 0; n < 6; n++) {
        int i = n < 4 ? n : n == 4 ? (int)H_AXE : (int)H_SCANNER;
        bool have = i == H_DRILL || i == H_SCANNER || i == H_AXE || sys.gear[i - 1], on = held == i;
        std::string label = (i == H_SCANNER ? std::string("F") : std::to_string(n + 1)) + "  " + (i == 3 ? "Картечь" : names[i]);
        text(d, {x + w * .5f, y}, 12, on ? rgba(1.f, .72f, .3f, a) : rgba(.85f, .92f, 1.f, (have ? .75f : .28f) * a), label, 1);
        if (on) d->AddRectFilled({x + 14 * S, y + 19 * S}, {x + w - 14 * S, y + 21 * S}, rgba(1.f, .65f, .2f, a), 1 * S);
        x += w;
      }
    }
    // угроза: дуга со стороны хищника и расстояние
    if (hunters && threatDist < 60) {
      vec3 fw{-std::sin(yaw), 0, -std::cos(yaw)}, rt{std::cos(yaw), 0, -std::sin(yaw)}, v = threatPos - pos;
      float ang = std::atan2(dot(v, rt), dot(v, fw)), a = ang - PI * .5f, near_ = saturate(1 - threatDist / 60), pulse = .8f + .2f * std::sin(time * (5 + near_ * 9)), R = sz.y * .24f;
      ImU32 red = rgba(1.f, .2f, .1f, (.4f + .55f * near_) * pulse);
      d->PathArcTo(c, R, a - .16f, a + .16f, 20); d->PathStroke(red, 0, (3 + near_ * 5) * S);
      char b[32]; snprintf(b, sizeof b, "%d м", (int)threatDist);
      text(d, {c.x + std::cos(a) * (R + 26 * S), c.y + std::sin(a) * (R + 26 * S) - 9 * S}, 16, red, b, 1);
    }
  }
  if (hitT > 0) {
    float a = saturate(hitT / .2f), r0 = 6 * S, r1 = (hitKill ? 15 : 11) * S; ImU32 col = hitKill ? rgba(1.f, .2f, .15f, a) : rgba(1.f, 1.f, 1.f, a);
    for (int i = 0; i < 4; i++) { float sx = i & 1 ? 1.f : -1.f, sy = i & 2 ? 1.f : -1.f; d->AddLine({c.x + sx * r0, c.y + sy * r0}, {c.x + sx * r1, c.y + sy * r1}, col, 2 * S); }
  }
  // сканер: короткая карточка у края
  if (scanning && panel == P_NONE && planet && scanT <= 0) {
    float w = 280 * S, x = sz.x - 40 * S - w, y = sz.y * .16f;
    bool target = scan.beast >= 0 && scan.beast < (int)fauna.beasts.size() && fauna.beasts[scan.beast].life == scan.life && !fauna.beasts[scan.beast].gone;
    if (target) {
      const Beast& b = fauna.beasts[scan.beast]; const BeastKind& k = fauna.kinds[b.kind];
      bool done = scan.progress >= 1; float thr = k.threat();
      float ah = done ? textSize(14, k.advice, 252).y : 0, h = done ? 362 * S + ah : 56 * S;
      d->AddRectFilled({x, y}, {x + w, y + h}, rgba(.008f, .045f, .075f, .72f), 8 * S);
      d->AddRectFilled({x, y}, {x + 3 * S, y + h}, done && thr >= .3f ? rgba(1.f, .35f, .25f) : rgba(.3f, .85f, 1.f), 2 * S);
      float cx = x + 14 * S, cy = y + 8 * S;
      text(d, {cx, cy}, 18, rgba(.94f, .98f, 1.f), done ? k.name : "Анализ…");
      if (!done) {
        d->AddRectFilled({cx, y + 40 * S}, {x + w - 14 * S, y + 44 * S}, rgba(0, 0, 0, .5f), 2 * S);
        d->AddRectFilled({cx, y + 40 * S}, {cx + (w - 28 * S) * scan.progress, y + 44 * S}, rgba(.3f, .85f, 1.f), 2 * S);
        d->AddCircle(c, (30 - 14 * scan.progress) * S, rgba(.4f, .9f, 1.f, .8f), 4, 1.5f * S);
      } else {
        for (int i = 0; i < 5; i++) d->AddCircleFilled({x + w - (62 - i * 11) * S, cy + 12 * S}, 3.5f * S, i < (int)std::ceil(thr * 5) ? rgba(1.f, .7f - i * .12f, .15f) : rgba(.3f, .36f, .42f, .8f));
        cy += 24 * S;
        text(d, {cx, cy}, 14, thr >= .3f ? rgba(1.f, .55f, .4f) : rgba(.55f, 1.f, .65f), k.role); cy += 21 * S;
        float hp = saturate(b.hp / (k.hp * (.5f + .5f * b.age)));
        d->AddRectFilled({cx, cy}, {x + w - 14 * S, cy + 3 * S}, rgba(0, 0, 0, .55f), 2 * S);
        d->AddRectFilled({cx, cy}, {cx + (w - 28 * S) * hp, cy + 3 * S}, hp < .35f ? rgba(1.f, .3f, .2f) : rgba(.4f, 1.f, .55f), 2 * S); cy += 9 * S;
        std::string line = (b.state == BS_DEAD ? std::string("мёртв: ") + deathName(b.cause) : std::string(fauna.ailment(b) ? fauna.ailment(b) : b.stun > 0 ? "оглушён" : stateName(b.state))) + " · " + std::to_string((int)scan.dist) + " м · мясо " + std::to_string(b.state == BS_DEAD ? (int)std::round(b.meat) : k.meat);
        text(d, {cx, cy}, 14, rgba(.84f, .92f, 1.f), line); cy += 22 * S;
        text(d, {cx, cy}, 14, rgba(1.f, .82f, .5f), k.advice, 0, 252); cy += ah + 8 * S;
        if (k.diet < 2) { text(d, {cx, cy}, 13, rgba(.8f, 1.f, .7f), "Память: " + fauna.memoryText(b.kind), 0, 252); cy += 36 * S; }
        // наследственность этой особи: отметка посередине — каким был предок вида
        const Lineage& L = fauna.lines[(size_t)b.kind]; char m[160];
        if (b.dna.shown() || b.dna.hidden() || b.immune) {
          std::string dn; for (int i = 0; i < MR_COUNT; i++) { if (b.dna.shown() >> i & 1) dn += std::string(dn.empty() ? "" : ", ") + mutationName(i); }
          std::string hd; for (int i = 0; i < MR_COUNT; i++) { if (b.dna.hidden() >> i & 1) hd += std::string(hd.empty() ? "" : ", ") + mutationName(i); }
          std::string line2 = !dn.empty() ? "Мутация: " + dn : !hd.empty() ? "Скрытый ген: " + hd : std::string();
          if (b.immune) line2 += std::string(line2.empty() ? "" : " · ") + "переболел";
          text(d, {cx, cy}, 13, rgba(.95f, .8f, 1.f), line2, 0, 252); cy += 34 * S;
        }
        snprintf(m, sizeof m, "%s · поколение %d · %s%s", b.female ? "самка" : "самец", L.adapted + b.generation, b.age < 1 ? "детёныш" : b.years > b.lifespan * .75f ? "старый" : "взрослый", b.pregnant >= 0 ? " · ждёт потомство" : "");
        text(d, {cx, cy}, 13, rgba(.55f, .88f, 1.f), m); cy += 19 * S;
        for (int i = 0; i < Genes::N; i++) {
          float v = b.gene.at(i) - L.founder.at(i), k_ = clampf(v / (i < 5 ? .35f : .5f), -1, 1), bw = w - 28 * S - 112 * S, mid = cx + 112 * S + bw * .5f;
          text(d, {cx, cy - 2 * S}, 11, rgba(.75f, .85f, .95f, .9f), Genes::name(i), 0, 0, false);
          d->AddRectFilled({cx + 112 * S, cy + 3 * S}, {cx + 112 * S + bw, cy + 7 * S}, rgba(0, 0, 0, .5f), 2 * S);
          d->AddRectFilled({std::min(mid, mid + bw * .5f * k_), cy + 3 * S}, {std::max(mid, mid + bw * .5f * k_) + 1, cy + 7 * S}, k_ > 0 ? rgba(.45f, 1.f, .65f) : rgba(1.f, .7f, .35f), 2 * S);
          d->AddLine({mid, cy + 1 * S}, {mid, cy + 9 * S}, rgba(1, 1, 1, .6f), 1);
          cy += 14 * S;
        }
        cy += 6 * S;
        text(d, {cx, cy}, 12, rgba(1.f, .86f, .55f), "Вид: " + evolvedText(L), 0, 252, false);
      }
    } else text(d, {sz.x - 40 * S, y}, 13, rgba(.75f, .9f, 1.f, .8f), scan.other.empty() ? "ЛКМ — анализ планеты" : scan.other, 2);
  }
  // прицел и подсказка
  if (panel == P_NONE && !(who == IN_SHIP && seated)) d->AddCircleFilled(c, 2.2f * S, rgba(1, 1, 1, .7f));
  if (!prompt.empty() && panel == P_NONE) {
    ImVec2 ts = textSize(15, prompt, 620); ImVec2 p{c.x - ts.x * .5f, sz.y * .62f};
    d->AddRectFilled({p.x - 11 * S, p.y - 6 * S}, {p.x + ts.x + 11 * S, p.y + ts.y + 6 * S}, rgba(.01f, .04f, .07f, .6f), 5 * S);
    text(d, p, 15, rgba(.92f, .97f, 1.f), prompt, 0, 620);
  }
  if (hold > .01f) {
    d->PathArcTo(c, 20 * S, -PI * .5f, -PI * .5f + TAU * saturate(hold), 48); d->PathStroke(rgba(1.f, .6f, .15f), 0, 4 * S);
  }
  if (noticeT > 0 && !notice.empty()) {
    float a = saturate(noticeT); ImVec2 ts = textSize(14, notice, 800); ImVec2 p{c.x - ts.x * .5f, outside ? 80 * S : 34 * S};
    text(d, p, 14, rgba(1.f, .88f, .65f, a), notice, 0, 800);
  }
  if (scanT > 0 && !scanText.empty()) {
    float a = saturate(scanT); ImVec2 ts = textSize(15, scanText, 430); float x = sz.x - ts.x - (outside ? sz.x * .09f : 40 * S), y = sz.y * .2f;
    d->AddRectFilled({x - 16 * S, y - 34 * S}, {x + ts.x + 16 * S, y + ts.y + 14 * S}, rgba(.01f, .05f, .08f, .8f * a), 8 * S);
    d->AddRect({x - 16 * S, y - 34 * S}, {x + ts.x + 16 * S, y + ts.y + 14 * S}, rgba(.3f, .8f, 1.f, .5f * a), 8 * S);
    text(d, {x, y - 26 * S}, 13, rgba(.4f, .85f, 1.f, a), "СКАНЕР");
    text(d, {x, y}, 15, rgba(.9f, .97f, 1.f, a), scanText, 0, 430);
  }
  if (loc == LOC_JUMP) text(d, {c.x, sz.y - 70 * S}, 17, rgba(.6f, .85f, 1.f, .95f), "Прыжок между звёздами…", 1);
  if (hurtT > 0) { ImU32 k = rgba(.75f, .02f, 0, saturate(hurtT) * .55f), o = rgba(.75f, 0, 0, 0); float e = sz.y * .3f;
    d->AddRectFilledMultiColor({0, 0}, {e, sz.y}, k, o, o, k); d->AddRectFilledMultiColor({sz.x - e, 0}, sz, o, k, k, o); d->AddRectFilledMultiColor({0, 0}, {sz.x, e}, k, k, o, o); d->AddRectFilledMultiColor({0, sz.y - e}, sz, o, o, k, k); }
  if (sys.health < 35) d->AddRectFilled({0, 0}, sz, rgba(.3f, 0, 0, (35 - sys.health) / 35 * .25f * (.7f + .3f * std::sin(time * 5))));
}

// приборы и метки в полёте: куда смотреть, с какой скоростью и что под нами
void Game::flightHud() {
  ImDrawList* d = ImGui::GetBackgroundDrawList(); ImVec2 sz = ImGui::GetIO().DisplaySize; ImVec2 c{sz.x * .5f, sz.y * .5f};
  float t = std::tan(fov * PI / 360), aspect = sz.x / std::max(sz.y, 1.f);
  // метка по направлению в мире: на стекле — значок с подписью, за спиной — стрелка у края
  auto mark = [&](vec3 to, ImU32 col, const std::string& label, bool always, bool ring) {
    vec3 n = normalize(to); float z = dot(n, camF), x = dot(n, camR), y = dot(n, camU);
    float nx = x / (std::max(z, .001f) * t * aspect), ny = y / (std::max(z, .001f) * t);
    if (z > 0 && std::fabs(nx) < .92f && std::fabs(ny) < .86f) {
      ImVec2 p{c.x + nx * c.x, c.y - ny * c.y};
      if (ring) { d->AddCircle(p, 13 * S, col, 24, 1.8f * S); d->AddCircleFilled(p, 2.5f * S, col); }
      else d->AddQuad({p.x, p.y - 6 * S}, {p.x + 6 * S, p.y}, {p.x, p.y + 6 * S}, {p.x - 6 * S, p.y}, col, 1.5f * S);
      text(d, {p.x, p.y + 16 * S}, 13, col, label, 1);
    } else if (always) {
      float l = std::max(std::sqrt(x * x + y * y), 1e-4f), ux = x / l, uy = -y / l;
      ImVec2 q{c.x + ux * sz.y * .34f, c.y + uy * sz.y * .34f};
      d->AddTriangleFilled({q.x + ux * 12 * S, q.y + uy * 12 * S}, {q.x - ux * 6 * S - uy * 8 * S, q.y - uy * 6 * S + ux * 8 * S}, {q.x - ux * 6 * S + uy * 8 * S, q.y - uy * 6 * S - ux * 8 * S}, col);
      text(d, {q.x - ux * 26 * S, q.y - uy * 26 * S - 8 * S}, 13, col, label, 1);
    }
  };
  auto km = [](float u) { char b[32]; if (u < 1000) snprintf(b, sizeof b, "%d км", (int)u); else snprintf(b, sizeof b, "%.1f тыс. км", u / 1000); return std::string(b); };
  char b[200];
  float speed = length(shipVel);
  if (loc == LOC_SPACE) {
    for (size_t i = 0; i < system.planets.size(); i++) {
      const PlanetDesc& p = system.planets[i]; vec3 to = space::planetPos(system, (int)i) - spacePos;
      float h = std::max(length(to) - space::planetRadius(p), 0.f); bool marked = (int)i == navTarget;
      if (!marked && h < space::planetRadius(p) * 1.2f) continue;
      mark(to, marked ? rgba(1.f, .8f, .3f, .95f) : rgba(.6f, .82f, 1.f, .65f), p.name + " · " + km(h), marked, false);
    }
    if (courseSet) mark(courseDir(), rgba(1.f, .55f, .25f, .95f), "прыжок: " + course.star + " · J", true, true);
    snprintf(b, sizeof b, "СКОРОСТЬ %.0f км/с", speed);
  } else {
    float alt = std::max(0.f, shipAt.y + Ship::GROUND - std::max(planet->height(shipAt.x, shipAt.z), planet->water ? planet->waterLevel : -1e9f));
    snprintf(b, sizeof b, "СКОРОСТЬ %.0f м/с   ·   ВЫСОТА %.0f м", speed, alt);
    if (alt < 45) {
      float y; const char* why = nullptr; bool ok = padHeight(y, &why);
      text(d, {c.x, sz.y - 96 * S}, 14, ok ? rgba(.55f, 1.f, .65f, .95f) : rgba(1.f, .6f, .35f, .95f), ok ? "Площадка ровная: держите Ctrl, чтобы сесть" : why, 1);
    }
  }
  text(d, {c.x, sz.y - 74 * S}, 16, rgba(.8f, .93f, 1.f, .95f), b, 1);
  snprintf(b, sizeof b, "топливо %.0f   ·   нагрев %.0f%%   ·   корпус %.0f%%%s", sys.fuel, sys.heat, sys.hull, boost ? "   ·   СУПЕРСКОРОСТЬ" : overheated ? "   ·   ПЕРЕГРЕВ" : "");
  text(d, {c.x, sz.y - 52 * S}, 13, boost ? rgba(.6f, .8f, 1.f, .95f) : overheated ? rgba(1.f, .5f, .35f, .95f) : rgba(.75f, .84f, .92f, .8f), b, 1);
  if (seated && who == IN_SHIP) text(d, {c.x, sz.y - 30 * S}, 12, rgba(.65f, .75f, .85f, .65f), "Мышь — штурвал · W/S тяга · A/D вбок · Пробел/Ctrl вверх и вниз · Shift суперскорость · ПКМ осмотреться · V вид снаружи · E навигация и прыжок · Q встать", 1, 0, false);
}

void Game::uiNav() {
  if (beginPanel("НАВИГАЦИЯ И ПРЫЖОК", 900, 640)) {
    ImGui::Text("Звезда %s · класс %s · планет: %d · %.1f св. лет от начала · открыто миров: %d", system.name.c_str(), system.starClass.c_str(), (int)system.planets.size(), system.distLy, (int)visited.size());
    char b[200]; snprintf(b, sizeof b, "Топливо %.0f / %.0f   ·   нагрев %.0f%%   ·   корпус %.0f%%", sys.fuel, sys.fuelCap(), sys.heat, sys.hull); ImGui::TextColored({1, .8f, .45f, 1}, "%s", b);
    const std::vector<World>& far_ = unexplored();
    int here_ = (int)system.planets.size(), total = here_ + (int)far_.size();
    navSel = clampi(navSel, 0, total - 1);
    ImGui::BeginChild("list", {340 * S, -48 * S}, true);
    ImGui::TextColored({.55f, 1.f, .7f, 1}, "Соседние звёзды — прыжок");
    for (int i = 0; i < (int)far_.size(); i++) {
      const World& w = far_[(size_t)i];
      std::string label = w.desc.name + " — " + biomeName(w.desc.biome) + "  " + (std::snprintf(b, sizeof b, "%.1f", w.ly), std::string(b)) + " св. л.##f" + std::to_string(i);
      if (ImGui::Selectable(label.c_str(), navSel == here_ + i, 0, {0, 26 * S})) { navSel = here_ + i; audio::play(SFX_CLICK, .4f); }
    }
    ImGui::Separator();
    ImGui::TextColored({.6f, .75f, .85f, 1}, "Эта система");
    for (int i = 0; i < here_; i++) {
      const PlanetDesc& p = system.planets[i];
      std::string label = p.name + " — " + biomeName(p.biome) + (i == pidx ? "  (мы здесь)" : "") + "##" + std::to_string(i);
      if (ImGui::Selectable(label.c_str(), navSel == i, 0, {0, 26 * S})) { navSel = i; audio::play(SFX_CLICK, .4f); }
    }
    ImGui::EndChild(); ImGui::SameLine();
    bool away = navSel >= here_;
    const PlanetDesc p = away ? far_[(size_t)(navSel - here_)].desc : system.planets[(size_t)navSel];
    ImGui::BeginChild("info", {0, -48 * S}, true);
    ImGui::TextColored({.45f, .85f, 1, 1}, "%s — %s", p.name.c_str(), biomeName(p.biome));
    if (p.relief || p.theme) ImGui::TextColored({1, .82f, .5f, 1}, "%s%s%s", reliefName(p.relief), p.relief && p.theme ? " · " : "", themeName(p.theme));
    if (away) ImGui::Text("Звезда %s · %.1f св. лет · орбита %.2f а.е.", far_[(size_t)(navSel - here_)].star.c_str(), far_[(size_t)(navSel - here_)].ly, p.orbitAU);
    else if (loc == LOC_SPACE) ImGui::Text("Орбита %.2f а.е. · до неё %.2f а.е.", p.orbitAU, length(space::planetPos(system, navSel) - spacePos) / space::AU);
    else ImGui::Text("Орбита %.2f а.е.", p.orbitAU);
    if (p.landable()) {
      ImGui::Text("Тяжесть %.2f g · %.0f °C · %.2f атм", p.gravity / 9.81f, p.tempC, p.pressure);
      ImGui::Text("Влажность %.0f%% · вода %.0f%% · радиация %.0f%%", p.humidity * 100, p.water * 100, p.radiation * 100);
      ImGui::Text("Почва: %s", p.soil.name.c_str());
      ImGui::TextColored(p.breathable() ? ImVec4{.5f, 1, .6f, 1} : ImVec4{1, .65f, .4f, 1}, "%s", p.breathable() ? "Воздух пригоден" : p.toxin > .004f ? "Ядовитая атмосфера" : "Воздух непригоден");
      std::string res; for (int i = 0; i < R_COUNT; i++) if (p.res[i] > 0) { if (!res.empty()) res += ", "; res += resName(i); }
      ImGui::TextWrapped("Ресурсы: %s", res.empty() ? "нет" : res.c_str());
      ImGui::Text("Жизнь: %s", p.life <= .02f ? "нет сигналов" : p.life < .25f ? "слабые сигналы" : "есть");
    } else ImGui::TextWrapped("Газовый гигант. Садиться некуда, но с орбиты можно зачерпнуть топливо — ценой нагрева и износа корпуса.");
    ImGui::Separator();
    if (loc == LOC_SURFACE) {
      snprintf(b, sizeof b, "Взлёт (топливо %.0f)", sys.takeoffFuel(planet->desc.gravity));
      if (button(b, 300)) takeoff();
    }
    if (away) {
      const World w = far_[(size_t)(navSel - here_)];
      float need = sys.jumpFuel(w.ly) + (loc == LOC_SURFACE ? sys.takeoffFuel(planet->desc.gravity) : 0);
      snprintf(b, sizeof b, "ПРЫЖОК (топливо %.0f)##j", need);
      ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.75f, .36f, .06f, 1));
      if (button(b, 440, w.ly <= sys.warpRange())) jumpTo(w.x, w.y, w.planet);
      ImGui::PopStyleColor();
      if (w.ly > sys.warpRange()) ImGui::TextWrapped("Слишком далеко для катушек: сначала прыгните поближе или усильте их.");
      else if (sys.fuel < need) ImGui::TextWrapped("Не хватает топлива: переработайте мясо, лёд или углерод у двигателя.");
      else if (sys.heat > 80) ImGui::TextWrapped("Двигатель перегрет: подождите, пока остынет.");
      else ImGui::TextWrapped(loc == LOC_SURFACE ? "Корабль сам взлетит и прыгнет." : "Корабль сам развернётся и прыгнет.");
    } else if (!(navSel == pidx && onPlanet())) {
      snprintf(b, sizeof b, navTarget == navSel ? "Снять метку" : "Отметить меткой##m");
      if (button(b, 300)) { navTarget = navTarget == navSel ? -1 : navSel; panel = P_NONE; }
      if (loc == LOC_SPACE && !p.landable() && navSel == pidx && length(space::planetPos(system, navSel) - spacePos) < space::planetRadius(p) * 1.8f &&
          button("Зачерпнуть топливо", 300, sys.fuel < sys.fuelCap() - 1)) { sys.fuel = std::min(sys.fuelCap(), sys.fuel + 30); sys.heat = std::min(100.f, sys.heat + 26); sys.hull = std::max(0.f, sys.hull - (sys.up[U_ARMOR] ? 3 : 7)); audio::play(SFX_IMPACT, .5f); shake = .8f; say("Атмосфера гиганта бьёт по корпусу. Топливо набрано."); }
      ImGui::TextWrapped(loc == LOC_SPACE ? "Летите сами: наведите нос на метку и жмите W (Shift — суперскорость). Подлетите вплотную, чтобы войти в атмосферу." : "Взлетайте и поднимайтесь выше 600 м — окажетесь в открытом космосе.");
    }
    ImGui::EndChild();
    if (button("Карта миров (M)", 220, loc != LOC_JUMP)) openMap(0);
    ImGui::SameLine(); if (button("Встать из кресла", 220)) { panel = P_NONE; seated = false; pos = {0, 0, -2.4f}; }
    ImGui::SameLine(); if (button("Закрыть", 160)) panel = P_NONE;
  }
  endPanel();
}

static std::string costText(const Cost* c, const int* inv) {
  std::string s; for (int i = 0; i < 3; i++) if (c[i].n > 0) { if (!s.empty()) s += ",  "; s += std::string(resName(c[i].res)) + " " + std::to_string(inv[c[i].res]) + "/" + std::to_string(c[i].n); }
  return s;
}
static void cargo(const int* inv) {
  std::string s; for (int i = 0; i < R_COUNT; i++) if (inv[i] > 0) { if (!s.empty()) s += "  ·  "; s += std::string(resName(i)) + " " + std::to_string(inv[i]); }
  ImGui::TextColored({1, .8f, .45f, 1}, "Трюм:"); ImGui::SameLine(); ImGui::TextWrapped("%s", s.empty() ? "пусто" : s.c_str());
}

void Game::uiPanels() {
  if (panel == P_NAV) { uiNav(); return; }
  if (panel == P_MAP) { uiMap(); return; }
  char b[240];
  if (panel == P_CRAFT) {
    if (beginPanel("КРАФТ И ПРИПАСЫ", 920, 680)) {
      cargo(sys.inv);
      ImGui::Text("Здоровье %.0f · сытость %.0f · вода %.0f · аптечек %d · фляга %d/%d", sys.health, sys.food, sys.water, sys.medkits, sys.canteen, sys.canteenCap());
      ImGui::TextDisabled("Растения: топор (5) или руками (E). Шкуры, кость и железы — из туш. Плодами можно кормить травоядных.");
      static const char* tabs[CAT_COUNT] = {"Еда и снадобья", "Охота и защита", "Материалы и корабль", "Снаряжение"};
      if (ImGui::BeginTabBar("hand")) {
        for (int cat = 0; cat < CAT_COUNT; cat++) {
          if (!ImGui::BeginTabItem(tabs[cat])) continue;
          ImGui::BeginChild("list", {0, -44 * S});
          for (int i = 0; i < HC_COUNT; i++) {
            if (handCategory(i) != cat) continue;
            const HandDef& h = handDef(i); ImGui::PushID(300 + i);
            bool have = i >= HC_FUR && sys.has(i - HC_FUR);
            if (button(have ? "Есть" : "Сделать", 110, sys.canHandCraft(i))) { if (sys.handCraft(i)) audio::play(SFX_CRAFT, .9f, 1.2f); }
            ImGui::SameLine(); ImGui::BeginGroup();
            ImGui::TextWrapped("%s — %s", h.name, h.info); ImGui::TextDisabled("%s", costText(h.need, sys.inv).c_str());
            ImGui::EndGroup(); ImGui::PopID();
          }
          ImGui::EndChild(); ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
      }
      if (button("Закрыть (I)", 200)) panel = P_NONE;
    }
    endPanel();
  } else if (panel == P_BENCH) {
    if (beginPanel("ВЕРСТАК", 920, 640)) {
      cargo(sys.inv);
      if (ImGui::BeginTabBar("bench")) {
        if (ImGui::BeginTabItem("Детали")) {
          ImGui::BeginChild("parts", {0, -44 * S});
          for (int f = 0; f < F_COUNT; f++) {
            const FaultDef& fd = faultDef(f); ImGui::PushID(f);
            if (button("Собрать", 110, sys.canPay(fd.need))) { if (sys.craft(f)) audio::play(SFX_CRAFT); }
            ImGui::SameLine(); ImGui::BeginGroup();
            if (sys.fault[f] && sys.known[f]) ImGui::TextColored({1, .45f, .3f, 1}, "%s  (на борту: %d) — нужна сейчас: %s", fd.part, sys.parts[f], fd.where);
            else ImGui::Text("%s  (на борту: %d)", fd.part, sys.parts[f]);
            ImGui::TextDisabled("%s", costText(fd.need, sys.inv).c_str());
            ImGui::EndGroup(); ImGui::PopID();
          }
          ImGui::EndChild(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Улучшения")) {
          ImGui::BeginChild("ups", {0, -44 * S});
          for (int u = 0; u < U_COUNT; u++) {
            const UpgradeDef& ud = upgradeDef(u); ImGui::PushID(100 + u);
            if (button(sys.up[u] >= ud.max ? "Готово" : "Сделать", 110, sys.up[u] < ud.max && sys.canPay(ud.need))) { if (sys.upgrade(u)) audio::play(SFX_CRAFT, 1, .8f); }
            ImGui::SameLine(); ImGui::BeginGroup();
            ImGui::Text("%s  %d/%d — %s", ud.name, sys.up[u], ud.max, ud.gain);
            ImGui::TextColored({1, .6f, .45f, .9f}, "Цена: %s", ud.price); ImGui::SameLine(); ImGui::TextDisabled("· %s", costText(ud.need, sys.inv).c_str());
            ImGui::EndGroup(); ImGui::PopID();
          }
          ImGui::EndChild(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Снаряжение")) {
          ImGui::BeginChild("gear", {0, -44 * S});
          for (int g = 0; g < G_COUNT; g++) {
            const GearDef& gd = gearDef(g); ImGui::PushID(200 + g);
            bool have = g < 3 && sys.gear[g];
            if (button(have ? "Готово" : "Собрать", 110, !have && sys.canPay(gd.need))) { if (sys.craftGear(g)) audio::play(SFX_CRAFT, 1, g < 3 ? .8f : 1.2f); }
            ImGui::SameLine(); ImGui::BeginGroup();
            int has = g == G_NAILS ? sys.nails : g == G_SHELLS ? sys.shells : g == G_FLARES ? sys.flares : g == G_MEDKIT ? sys.medkits : -1;
            if (has >= 0) ImGui::Text("%s  (есть: %d) — %s", gd.name, has, gd.info); else ImGui::Text("%s — %s", gd.name, gd.info);
            ImGui::TextDisabled("%s", costText(gd.need, sys.inv).c_str());
            ImGui::EndGroup(); ImGui::PopID();
          }
          ImGui::EndChild(); ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Припасы")) {
          ImGui::Text("Здоровье %.0f%% · сытость %.0f%% · вода %.0f%%", sys.health, sys.food, sys.water);
          snprintf(b, sizeof b, "Поесть жареного мяса (есть %d)", sys.inv[R_BIOMASS]);
          if (button(b, 420, sys.inv[R_BIOMASS] > 0 && sys.food <= 96)) { sys.eat(sys.power > 1, rng); audio::play(SFX_FLESH, .5f, 1.5f); }
          snprintf(b, sizeof b, "Попить из фляги (порций %d)", sys.canteen);
          if (button(b, 420, sys.canteen > 0 && sys.water <= 96)) { sys.drink(); audio::play(SFX_SUIT, .6f, .9f); }
          snprintf(b, sizeof b, "Растопить лёд во флягу (лёд %d)", sys.inv[R_ICE]);
          if (button(b, 420, sys.inv[R_ICE] > 0 && sys.canteen < sys.canteenCap())) { sys.meltIce(); audio::play(SFX_SUIT); }
          snprintf(b, sizeof b, "Перевязать раны (аптечек %d)", sys.medkits);
          if (button(b, 420, sys.medkits > 0 && (sys.health <= 99 || sys.bleed > 0))) { sys.useMedkit(); audio::play(SFX_CRAFT, .7f, 1.4f); }
          ImGui::TextDisabled("Аптечки собираются на вкладке «Снаряжение».");
          ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
      }
      if (button("Закрыть", 160)) panel = P_NONE;
    }
    endPanel();
  } else if (panel == P_O2 || panel == P_ENGINE || panel == P_POWER) {
    const char* title = panel == P_O2 ? "КИСЛОРОДНЫЙ БЛОК" : panel == P_ENGINE ? "ПЕРЕРАБОТКА ТОПЛИВА" : "СИЛОВОЙ ЩИТ";
    if (beginPanel(title, 660, 480)) {
      if (panel == P_O2) {
        ImGui::Text("Кислород в баках: %.0f%%", sys.o2); ImGui::Text("Воздух в кабине: %.0f%%", sys.air); ImGui::Text("Кислород скафандра: %.0f / %.0f", sys.suitO2, sys.suitCap());
        ImGui::Text("Фильтр: %s · насос: %s", sys.fault[F_FILTER] ? "забит" : "работает", sys.fault[F_PUMP] ? "стоит" : "работает");
        ImGui::Separator(); cargo(sys.inv);
        if (button("Разложить лёд на кислород (лёд 1, энергия 8)", 460, sys.inv[R_ICE] > 0 && sys.o2 < 99 && sys.power >= 8)) { sys.electrolyze(); audio::play(SFX_SUIT); }
        snprintf(b, sizeof b, "Растопить лёд в воду (лёд 1 → 2 порции, во фляге %d)", sys.canteen);
        if (button(b, 460, sys.inv[R_ICE] > 0 && sys.canteen < sys.canteenCap())) { sys.meltIce(); audio::play(SFX_SUIT); }
      } else if (panel == P_ENGINE) {
        ImGui::Text("Топливо: %.0f / %.0f · нагрев %.0f%%", sys.fuel, sys.fuelCap(), sys.heat);
        ImGui::Separator(); cargo(sys.inv);
        const int fr[] = {R_BIOMASS, R_DEUTERIUM, R_ICE, R_CARBON, R_URANIUM}; const int gain[] = {22, 60, 30, 15, 90};
        for (int i = 0; i < 5; i++) { snprintf(b, sizeof b, "%s → топливо +%d", resName(fr[i]), gain[i]); if (button(b, 420, sys.inv[fr[i]] > 0 && sys.fuel < sys.fuelCap() - 1)) { sys.refine(fr[i]); audio::play(SFX_CRAFT, .7f, .6f); } }
      } else {
        ImGui::Text("Батарея: %.0f%%", sys.power);
        ImGui::Text("Солнечные панели: %s", sys.fault[F_PANEL] ? "повреждены" : "работают");
        ImGui::Text("Реактор: %s", sys.fault[F_REGULATOR] ? "регулятор отказал" : sys.fuel <= 0 ? "нет топлива" : sys.power < 60 ? "подзаряжает" : "в резерве");
        ImGui::Text("Проводка: %s", sys.fault[F_WIRING] ? "замыкание, утечка тока" : "в порядке");
      }
      ImGui::Separator(); if (button("Закрыть", 160)) panel = P_NONE;
    }
    endPanel();
  } else if (panel == P_STATUS) {
    if (beginPanel("СОСТОЯНИЕ", 720, 680)) {
      auto row = [&](const char* n, float v, float m) { snprintf(b, sizeof b, "%.0f / %.0f", v, m); ImGui::Text("%s", n); ImGui::SameLine(210 * S); ImGui::PushStyleColor(ImGuiCol_PlotHistogram, v / m < .2f ? ImVec4(.9f, .25f, .2f, 1) : ImVec4(.2f, .6f, .8f, 1)); ImGui::ProgressBar(saturate(v / m), {-1, 20 * S}, b); ImGui::PopStyleColor(); };
      row("Топливо", sys.fuel, sys.fuelCap()); row("Кислород (баки)", sys.o2, 100); row("Воздух кабины", sys.air, 100); row("Электричество", sys.power, 100); row("Нагрев", sys.heat, 100); row("Корпус", sys.hull, 100); row("Здоровье", sys.health, 100); row("Сытость", sys.food, 100); row("Вода", sys.water, 100); row("Скафандр: O2", sys.suitO2, sys.suitCap());
      ImGui::Separator(); cargo(sys.inv); ImGui::Separator();
      bool any = false;
      for (int f = 0; f < F_COUNT; f++) if (sys.fault[f]) { any = true; const FaultDef& fd = faultDef(f); if (sys.known[f]) ImGui::TextColored({1, .5f, .35f, 1}, "%s (%s) — %s: %s", fd.name, fd.where, fd.part, costText(fd.need, sys.inv).c_str()); else ImGui::TextColored({1, .7f, .3f, 1}, "Неизвестная неисправность: %s", fd.symptom); }
      if (!any) ImGui::TextColored({.5f, 1, .6f, 1}, "Все системы в порядке. Пока.");
      if (!step.empty()) ImGui::TextColored({1, .82f, .5f, 1}, "Дальше: %s", step.c_str());
      if (button("Закрыть", 160)) panel = P_NONE;
    }
    endPanel();
  } else if (panel == P_PAUSE) {
    if (beginPanel("ПАУЗА", 420, 470)) {
      if (button("Продолжить", 370)) panel = P_NONE;
      if (button("Управление", 370)) panel = P_HELP;
      const char* q[] = {"Графика: низкая", "Графика: средняя", "Графика: высокая", "Графика: ультра", "Графика: лучи (RT)", "Графика: кино"};
      if (button(q[quality], 370)) quality = (quality + 1) % 6;
      ImGui::SliderFloat("мышь", &sens, .3f, 2.5f, "%.1f");
      if (ImGui::SliderFloat("звук", &volume, 0, 1, "%.1f")) audio::volume(volume);
      if (button("Сохранить и в меню", 370)) { save(); screen = SCR_MENU; panel = P_NONE; hasSave = true; }
      if (button("Сдаться (конец дрейфа)", 370)) die("Вы перестали чинить корабль.");
      if (button("Сохранить и выйти", 370)) { save(); quit = true; }
    }
    endPanel();
  }
}

void Game::drawUi() {
  ImGuiIO& io = ImGui::GetIO(); S = std::max(.6f, std::min(io.DisplaySize.y / 900.f, io.DisplaySize.x / 1400.f));
  ImDrawList* d = ImGui::GetBackgroundDrawList(); ImVec2 sz = io.DisplaySize; ImVec2 c{sz.x * .5f, sz.y * .5f};
  if (screen == SCR_MENU) {
    uiMenu();
    if (panel == P_HELP) { if (beginPanel("УПРАВЛЕНИЕ", 660, 640)) { ImGui::TextUnformatted(HELP); if (button("Закрыть", 160)) panel = P_NONE; } endPanel(); }
    return;
  }
  if (screen == SCR_DEAD) {
    d->AddRectFilled({0, 0}, sz, rgba(0, 0, 0, .7f));
    text(d, {c.x, c.y - 120 * S}, 56, rgba(.9f, .93f, .97f), "Корабль замолчал", 1);
    text(d, {c.x, c.y - 40 * S}, 20, rgba(1.f, .6f, .45f), deathReason, 1);
    char b[120]; snprintf(b, sizeof b, "Дрейф длился %d мин", (int)(playTime / 60)); text(d, {c.x, c.y - 8 * S}, 16, rgba(.6f, .7f, .8f), b, 1);
    if (beginPanel("##dead", 340, 120)) { if (button("Новая игра", 296)) pendingAction = 1; if (button("В меню", 296)) { screen = SCR_MENU; panel = P_NONE; } } endPanel();
    return;
  }
  uiHud();
  if (panel == P_HELP) { if (beginPanel("УПРАВЛЕНИЕ", 660, 640)) { ImGui::TextUnformatted(HELP); if (button("Назад", 160)) panel = P_PAUSE; } endPanel(); }
  else uiPanels();
  if (pendingLand) { d = ImGui::GetForegroundDrawList(); d->AddRectFilled({0, 0}, sz, rgba(.01f, .02f, .035f, .92f)); text(d, {c.x, c.y - 30 * S}, 28, rgba(.8f, .92f, 1.f), "Вход в атмосферу…", 1); text(d, {c.x, c.y + 14 * S}, 16, rgba(.5f, .7f, .85f), "Расчёт рельефа, влаги, почвы и жизни на " + here().name, 1); }
  if (fade > 0) ImGui::GetForegroundDrawList()->AddRectFilled({0, 0}, sz, rgba(0, 0, 0, saturate(fade / 1.6f)));
}
