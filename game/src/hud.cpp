// Интерфейс: меню, шлем, подсказки, панели корабля и карта галактики.
#include "editor/ui.h"
#include "game.h"
#include <algorithm>

static float S = 1;   // масштаб под высоту окна

static ImU32 rgba(float r, float g, float b, float a = 1) { return ImGui::ColorConvertFloat4ToU32({r, g, b, a}); }
static void text(ImDrawList* d, ImVec2 p, float size, ImU32 col, const std::string& t, int align = 0, float wrap = 0, bool bold = true) {
  ImFont* f = bold ? ui::fontHud : ui::fontMain; size *= S;
  if (align) { ImVec2 sz = f->CalcTextSizeA(size, 1e6f, wrap * S, t.c_str()); p.x -= align == 1 ? sz.x * .5f : sz.x; }
  d->AddText(f, size, {p.x + 1.5f * S, p.y + 1.5f * S}, rgba(0, 0, 0, .65f * ((col >> 24) / 255.f)), t.c_str(), nullptr, wrap * S);
  d->AddText(f, size, p, col, t.c_str(), nullptr, wrap * S);
}
static ImVec2 textSize(float size, const std::string& t, float wrap = 0) { return ui::fontHud->CalcTextSizeA(size * S, 1e6f, wrap * S, t.c_str()); }

static void bar(ImDrawList* d, ImVec2 p, float w, const char* label, float v, float vmax, ImU32 col) {
  float k = saturate(v / vmax); if (k < .2f) col = rgba(1.f, .25f, .18f);
  text(d, p, 14, rgba(.8f, .9f, 1.f, .9f), label);
  char b[16]; snprintf(b, sizeof b, "%d", (int)std::ceil(v)); text(d, {p.x + w * S, p.y}, 14, col, b, 2);
  float y = p.y + 19 * S; d->AddRectFilled({p.x, y}, {p.x + w * S, y + 5 * S}, rgba(0, 0, 0, .5f), 3 * S);
  d->AddRectFilled({p.x, y}, {p.x + w * S * k, y + 5 * S}, col, 3 * S);
}

static bool button(const char* label, float w, bool enabled = true) {
  ImGui::BeginDisabled(!enabled); bool r = ImGui::Button(label, {w * S, 34 * S}); ImGui::EndDisabled();
  if (r) audio::play(SFX_CLICK, .6f);
  return r;
}
static bool beginPanel(const char* title, float w, float h) {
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
static void endPanel() { ImGui::End(); ImGui::PopFont(); ImGui::PopStyleVar(5); ImGui::PopStyleColor(5); }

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
  "Ctrl — вниз в космосе    E — действие (удерживать: чинить)\n"
  "ЛКМ — бур (добыча и самозащита)\n"
  "F — сканер: что передо мной и какова планета\n"
  "L — фонарь            Tab — состояние корабля\n"
  "Esc — пауза            F11 — полный экран\n\n"
  "Что-то сломалось: подойдите, удерживайте E для диагностики,\n"
  "добудьте сырьё, соберите деталь на верстаке, установите.\n"
  "Топливо делается у двигателя из льда, дейтерия, урана или углерода.";

void Game::uiHud() {
  ImGuiIO& io = ImGui::GetIO(); ImDrawList* d = ImGui::GetBackgroundDrawList(); ImVec2 sz = io.DisplaySize; ImVec2 c{sz.x * .5f, sz.y * .5f};
  bool outside = who != IN_SHIP;
  if (outside) {
    // стекло шлема: затемнение по краям и ободок
    for (int i = 0; i < 4; i++) {   // мягкое затемнение: четыре вложенных слоя
      float ex = sz.x * (.04f + i * .045f), ey = sz.y * (.06f + i * .055f); ImU32 k = rgba(0, 0, 0, .22f), o = rgba(0, 0, 0, 0);
      d->AddRectFilledMultiColor({0, 0}, {ex, sz.y}, k, o, o, k); d->AddRectFilledMultiColor({sz.x - ex, 0}, sz, o, k, k, o);
      d->AddRectFilledMultiColor({0, 0}, {sz.x, ey}, k, k, o, o); d->AddRectFilledMultiColor({0, sz.y - ey}, sz, o, o, k, k);
    }
    float r = std::sqrt(c.x * c.x + c.y * c.y);
    d->AddCircle(c, r * .985f, rgba(.015f, .018f, .022f, 1), 160, r * .13f);
    d->AddCircle(c, r * .918f, rgba(.55f, .75f, .85f, .18f), 160, 2 * S);
    d->AddBezierCubic({sz.x * .16f, sz.y * .2f}, {sz.x * .3f, sz.y * .07f}, {sz.x * .45f, sz.y * .05f}, {sz.x * .56f, sz.y * .06f}, rgba(1, 1, 1, .09f), 7 * S);
    float bx = sz.x * .11f, by = sz.y - 190 * S;
    bar(d, {bx, by}, 210, "Кислород скафандра", sys.suitO2, sys.suitCap(), rgba(.35f, .8f, 1.f));
    bar(d, {bx, by + 36 * S}, 210, "Здоровье", sys.health, 100, rgba(.45f, 1.f, .55f));
    bar(d, {bx, by + 72 * S}, 210, "Фильтр", sys.filter, 100, rgba(1.f, .8f, .3f));
    const PlanetDesc& p = here(); char b[200];
    if (who == ON_FOOT && planet) {
      float t = planet->temperature(pos.x, pos.z) - (std::sin((dayT() - .25f) * TAU) < 0 ? 14 : 0);
      snprintf(b, sizeof b, "%s · %.0f °C · %.2f атм · %.2f g", p.name.c_str(), t, p.pressure, p.gravity / 9.81f);
      text(d, {sz.x * .11f, 70 * S}, 15, rgba(.75f, .9f, 1.f, .9f), b);
      text(d, {sz.x * .11f, 92 * S}, 13, p.breathable() ? rgba(.5f, 1.f, .6f, .9f) : p.toxin > .004f ? rgba(1.f, .85f, .25f, .95f) : rgba(1.f, .6f, .4f, .9f),
           p.breathable() ? "Воздух пригоден" : p.toxin > .004f ? "Атмосфера ядовита" : "Дышать нельзя");
      vec3 to = planet->landing - pos; float dist = std::sqrt(to.x * to.x + to.z * to.z);
      if (dist > 25) { float ang = std::atan2(-to.x, -to.z) - yaw; while (ang > PI) ang -= TAU; while (ang < -PI) ang += TAU;
        snprintf(b, sizeof b, "Корабль: %d м, %s", (int)dist, std::fabs(ang) < .35f ? "прямо" : std::fabs(ang) > 2.6f ? "позади" : ang > 0 ? "слева" : "справа"); text(d, {c.x, 62 * S}, 16, rgba(1.f, .75f, .35f, .95f), b, 1); }
    } else {
      float tether = length(pos - vec3(0, 1.2f, 5.4f)); snprintf(b, sizeof b, "Трос %.0f / 25 м", tether); text(d, {c.x, 62 * S}, 16, rgba(.75f, .9f, 1.f, .9f), b, 1);
    }
  } else if (panel == P_NONE) {
    text(d, {24 * S, sz.y - 34 * S}, 12, rgba(.65f, .75f, .85f, .55f), "Tab — состояние · F — сканер · Esc — пауза", 0, 0, false);
  }
  // прицел и подсказка
  if (panel == P_NONE && !(who == IN_SHIP && seated)) d->AddCircleFilled(c, 2.2f * S, rgba(1, 1, 1, .7f));
  if (!prompt.empty() && panel == P_NONE) {
    ImVec2 ts = textSize(17, prompt, 620); ImVec2 p{c.x - ts.x * .5f, sz.y * .68f};
    d->AddRectFilled({p.x - 14 * S, p.y - 9 * S}, {p.x + ts.x + 14 * S, p.y + ts.y + 9 * S}, rgba(.01f, .04f, .07f, .72f), 6 * S);
    text(d, p, 17, rgba(.92f, .97f, 1.f), prompt, 0, 620);
  }
  if (hold > .01f) {
    d->PathArcTo(c, 20 * S, -PI * .5f, -PI * .5f + TAU * saturate(hold), 48); d->PathStroke(rgba(1.f, .6f, .15f), 0, 4 * S);
  }
  if (noticeT > 0 && !notice.empty()) {
    float a = saturate(noticeT); ImVec2 ts = textSize(17, notice, 800); ImVec2 p{c.x - ts.x * .5f, outside ? 100 * S : 34 * S};
    d->AddRectFilled({p.x - 16 * S, p.y - 8 * S}, {p.x + ts.x + 16 * S, p.y + ts.y + 8 * S}, rgba(.01f, .03f, .05f, .6f * a), 6 * S);
    text(d, p, 17, rgba(1.f, .88f, .65f, a), notice, 0, 800);
  }
  if (scanT > 0 && !scanText.empty()) {
    float a = saturate(scanT); ImVec2 ts = textSize(15, scanText, 430); float x = sz.x - ts.x - (outside ? sz.x * .09f : 40 * S), y = sz.y * .2f;
    d->AddRectFilled({x - 16 * S, y - 34 * S}, {x + ts.x + 16 * S, y + ts.y + 14 * S}, rgba(.01f, .05f, .08f, .8f * a), 8 * S);
    d->AddRect({x - 16 * S, y - 34 * S}, {x + ts.x + 16 * S, y + ts.y + 14 * S}, rgba(.3f, .8f, 1.f, .5f * a), 8 * S);
    text(d, {x, y - 26 * S}, 13, rgba(.4f, .85f, 1.f, a), "СКАНЕР");
    text(d, {x, y}, 15, rgba(.9f, .97f, 1.f, a), scanText, 0, 430);
  }
  if (loc == LOC_TRANSIT || loc == LOC_JUMP) {
    char b[160];
    if (loc == LOC_TRANSIT) snprintf(b, sizeof b, "%s к планете %s · %d с", warp ? "Суперскорость" : "Перелёт", system.planets[dest].name.c_str(), (int)std::ceil(transDur - transT));
    else snprintf(b, sizeof b, "Прыжок между звёздами…");
    text(d, {c.x, sz.y - 70 * S}, 17, rgba(.6f, .85f, 1.f, .95f), b, 1);
  }
  if (hurtT > 0) { ImU32 k = rgba(.75f, .02f, 0, saturate(hurtT) * .55f), o = rgba(.75f, 0, 0, 0); float e = sz.y * .3f;
    d->AddRectFilledMultiColor({0, 0}, {e, sz.y}, k, o, o, k); d->AddRectFilledMultiColor({sz.x - e, 0}, sz, o, k, k, o); d->AddRectFilledMultiColor({0, 0}, {sz.x, e}, k, k, o, o); d->AddRectFilledMultiColor({0, sz.y - e}, sz, o, o, k, k); }
  if (sys.health < 35) d->AddRectFilled({0, 0}, sz, rgba(.3f, 0, 0, (35 - sys.health) / 35 * .25f * (.7f + .3f * std::sin(time * 5))));
}

void Game::uiNav() {
  if (beginPanel("НАВИГАЦИЯ", 860, 620)) {
    ImGui::Text("Звезда %s · класс %s · планет: %d · %.0f св. лет от начала", system.name.c_str(), system.starClass.c_str(), (int)system.planets.size(), system.distLy);
    char b[200]; snprintf(b, sizeof b, "Топливо %.0f / %.0f   ·   нагрев %.0f%%   ·   корпус %.0f%%", sys.fuel, sys.fuelCap(), sys.heat, sys.hull); ImGui::TextColored({1, .8f, .45f, 1}, "%s", b);
    ImGui::BeginChild("list", {300 * S, -48 * S}, true);
    for (int i = 0; i < (int)system.planets.size(); i++) {
      const PlanetDesc& p = system.planets[i];
      std::string label = p.name + " — " + biomeName(p.biome) + (i == pidx ? "  (мы здесь)" : "") + "##" + std::to_string(i);
      if (ImGui::Selectable(label.c_str(), navSel == i, 0, {0, 30 * S})) { navSel = i; audio::play(SFX_CLICK, .4f); }
    }
    ImGui::EndChild(); ImGui::SameLine();
    navSel = clampi(navSel, 0, (int)system.planets.size() - 1);
    const PlanetDesc& p = system.planets[navSel];
    ImGui::BeginChild("info", {0, -48 * S}, true);
    ImGui::TextColored({.45f, .85f, 1, 1}, "%s — %s", p.name.c_str(), biomeName(p.biome));
    ImGui::Text("Орбита %.2f а.е.", p.orbitAU);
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
    } else if (loc == LOC_ORBIT) {
      if (navSel == pidx) {
        if (p.landable()) { snprintf(b, sizeof b, "Приземлиться"); if (button(b, 300)) { pendingLand = true; panel = P_NONE; } }
        else if (button("Зачерпнуть топливо", 300, sys.fuel < sys.fuelCap() - 1)) { sys.fuel = std::min(sys.fuelCap(), sys.fuel + 30); sys.heat = std::min(100.f, sys.heat + 26); sys.hull = std::max(0.f, sys.hull - (sys.up[U_ARMOR] ? 3 : 7)); audio::play(SFX_IMPACT, .5f); shake = .8f; say("Атмосфера гиганта бьёт по корпусу. Топливо набрано."); }
      } else {
        float au = std::fabs(p.orbitAU - here().orbitAU);
        snprintf(b, sizeof b, "Лететь — %.0f с, топливо %.0f##n", sys.travelTime(au, false), sys.travelFuel(au, false)); if (button(b, 420)) travel(navSel, false);
        snprintf(b, sizeof b, "Суперскорость — топливо %.0f, нагрев##w", sys.travelFuel(au, true)); if (button(b, 420)) travel(navSel, true);
      }
    }
    ImGui::EndChild();
    if (button("Карта галактики", 220, loc == LOC_ORBIT)) { panel = P_GALAXY; haveStar = false; }
    ImGui::SameLine(); if (button("Встать из кресла", 220)) { panel = P_NONE; seated = false; pos = {0, 0, -2.4f}; }
    ImGui::SameLine(); if (button("Закрыть", 160)) panel = P_NONE;
  }
  endPanel();
}

void Game::uiGalaxy() {
  if (beginPanel("КАРТА ГАЛАКТИКИ", 900, 660)) {
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetCursorScreenPos(); float w = 540 * S, h = ImGui::GetContentRegionAvail().y - 46 * S; h = std::max(h, 200.f);
    ImGui::InvisibleButton("map", {w, h}); bool clicked = ImGui::IsItemClicked();
    d->AddRectFilled(o, {o.x + w, o.y + h}, rgba(.005f, .012f, .025f), 6);
    d->PushClipRect(o, {o.x + w, o.y + h}, true);
    ImVec2 c{o.x + w * .5f, o.y + h * .5f}; float range = sys.warpRange(), view = std::max(range * 1.6f, 34.f), k = std::min(w, h) * .5f / view;
    vec2 me = galaxy::starPos(gx, gy);
    for (float r = 10; r < view * 1.5f; r += 10) d->AddCircle(c, r * k, rgba(.2f, .4f, .55f, .18f), 64);
    d->AddCircle(c, range * k, rgba(.35f, .85f, 1.f, .65f), 96, 1.5f * S);
    ImVec2 m = ImGui::GetIO().MousePos;
    for (auto& [x, y] : galaxy::neighbours(gx, gy, view * 1.35f)) {
      vec2 p = galaxy::starPos(x, y); ImVec2 q{c.x + (p.x - me.x) * k, c.y + (p.y - me.y) * k};
      SystemDesc sd = galaxy::system(x, y); bool in = galaxy::distance(gx, gy, x, y) <= range;
      d->AddCircleFilled(q, (3.5f + std::min(sd.lum, 3.f)) * S, rgba(sd.starColor.x, sd.starColor.y, sd.starColor.z, in ? 1.f : .4f));
      if (haveStar && x == starX && y == starY) d->AddCircle(q, 11 * S, rgba(1.f, .65f, .2f), 24, 2 * S);
      if (in) d->AddText({q.x + 8 * S, q.y - 8 * S}, rgba(.7f, .8f, .9f, .75f), sd.name.c_str());
      if (clicked && std::fabs(m.x - q.x) < 9 * S && std::fabs(m.y - q.y) < 9 * S) { haveStar = true; starX = x; starY = y; audio::play(SFX_CLICK, .5f); }
    }
    d->AddCircle(c, 7 * S, rgba(.4f, 1.f, .6f), 24, 2 * S);
    d->PopClipRect();
    ImGui::SameLine(); ImGui::BeginGroup(); ImGui::PushTextWrapPos(0);
    ImGui::Text("Дальность катушек: %.0f св. лет", range);
    ImGui::Text("Топливо: %.0f", sys.fuel);
    ImGui::Separator();
    if (haveStar) {
      SystemDesc sd = galaxy::system(starX, starY); float ly = galaxy::distance(gx, gy, starX, starY);
      ImGui::TextColored({.45f, .85f, 1, 1}, "%s (класс %s)", sd.name.c_str(), sd.starClass.c_str());
      ImGui::Text("%.1f св. лет · планет %d", ly, (int)sd.planets.size());
      ImGui::Text("Топливо на прыжок: %.0f", sys.jumpFuel(ly));
      ImGui::Text("Опасность: %s", sd.danger < .25f ? "низкая" : sd.danger < .55f ? "средняя" : "высокая");
      if (button("Прыжок", 220, ly <= range && loc == LOC_ORBIT)) jump(starX, starY);
    } else ImGui::TextUnformatted("Выберите звезду.\n\nЧем дальше от начала — тем богаче и опаснее.");
    ImGui::PopTextWrapPos(); ImGui::EndGroup();
    if (button("Назад", 160)) panel = P_NAV;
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
  if (panel == P_GALAXY) { uiGalaxy(); return; }
  char b[240];
  if (panel == P_BENCH) {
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
        if (ImGui::BeginTabItem("Медицина")) {
          ImGui::Text("Здоровье %.0f%%", sys.health);
          if (button("Обработать раны (Углерод 1, Полимеры 1)", 420, sys.inv[R_CARBON] > 0 && sys.inv[R_POLYMER] > 0 && sys.health < 99)) sys.patchHealth();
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
      } else if (panel == P_ENGINE) {
        ImGui::Text("Топливо: %.0f / %.0f · нагрев %.0f%%", sys.fuel, sys.fuelCap(), sys.heat);
        ImGui::Separator(); cargo(sys.inv);
        const int fr[] = {R_DEUTERIUM, R_ICE, R_CARBON, R_URANIUM}; const int gain[] = {30, 12, 5, 45};
        for (int i = 0; i < 4; i++) { snprintf(b, sizeof b, "%s → топливо +%d", resName(fr[i]), gain[i]); if (button(b, 420, sys.inv[fr[i]] > 0 && sys.fuel < sys.fuelCap() - 1)) { sys.refine(fr[i]); audio::play(SFX_CRAFT, .7f, .6f); } }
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
    if (beginPanel("СОСТОЯНИЕ", 720, 600)) {
      auto row = [&](const char* n, float v, float m) { snprintf(b, sizeof b, "%.0f / %.0f", v, m); ImGui::Text("%s", n); ImGui::SameLine(210 * S); ImGui::PushStyleColor(ImGuiCol_PlotHistogram, v / m < .2f ? ImVec4(.9f, .25f, .2f, 1) : ImVec4(.2f, .6f, .8f, 1)); ImGui::ProgressBar(saturate(v / m), {-1, 20 * S}, b); ImGui::PopStyleColor(); };
      row("Топливо", sys.fuel, sys.fuelCap()); row("Кислород (баки)", sys.o2, 100); row("Воздух кабины", sys.air, 100); row("Электричество", sys.power, 100); row("Нагрев", sys.heat, 100); row("Корпус", sys.hull, 100); row("Здоровье", sys.health, 100); row("Скафандр: O2", sys.suitO2, sys.suitCap());
      ImGui::Separator(); cargo(sys.inv); ImGui::Separator();
      bool any = false;
      for (int f = 0; f < F_COUNT; f++) if (sys.fault[f]) { any = true; const FaultDef& fd = faultDef(f); if (sys.known[f]) ImGui::TextColored({1, .5f, .35f, 1}, "%s (%s) — %s: %s", fd.name, fd.where, fd.part, costText(fd.need, sys.inv).c_str()); else ImGui::TextColored({1, .7f, .3f, 1}, "Неизвестная неисправность: %s", fd.symptom); }
      if (!any) ImGui::TextColored({.5f, 1, .6f, 1}, "Все системы в порядке. Пока.");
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
    if (panel == P_HELP) { if (beginPanel("УПРАВЛЕНИЕ", 640, 420)) { ImGui::TextUnformatted(HELP); if (button("Закрыть", 160)) panel = P_NONE; } endPanel(); }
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
  if (panel == P_HELP) { if (beginPanel("УПРАВЛЕНИЕ", 640, 420)) { ImGui::TextUnformatted(HELP); if (button("Назад", 160)) panel = P_PAUSE; } endPanel(); }
  else uiPanels();
  if (pendingLand) { d = ImGui::GetForegroundDrawList(); d->AddRectFilled({0, 0}, sz, rgba(.01f, .02f, .035f, .92f)); text(d, {c.x, c.y - 30 * S}, 28, rgba(.8f, .92f, 1.f), "Вход в атмосферу…", 1); text(d, {c.x, c.y + 14 * S}, 16, rgba(.5f, .7f, .85f), "Расчёт рельефа, влаги, почвы и жизни на " + here().name, 1); }
  if (fade > 0) ImGui::GetForegroundDrawList()->AddRectFilled({0, 0}, sz, rgba(0, 0, 0, saturate(fade / 1.6f)));
}
