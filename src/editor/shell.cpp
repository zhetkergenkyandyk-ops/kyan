// Оболочка редактора Quanta: инструменты в строке меню, боковая панель рабочих областей, строка состояния,
// палитра команд и дополнительные панели (ассеты, профайлер, консоль Lua, рендер, поиск, задачи, статистика)
#include "ed.h"
#include "recorder.h"
#include "../platform/app.h"
#include "../gfx/vk.h"
#include <imgui_internal.h>
#include <GLFW/glfw3.h>
#include <algorithm>
#include <sstream>
#include <cstring>

namespace ed {
// ---------------- общее ----------------
void showToast(const std::string& t) { S.toast = t; S.toastT = S.time; }
// донаты: страница проекта на DonationAlerts
static const char* kDonateURL = "https://www.donationalerts.com/r/quanta_engine";
void openDonate() { app::openURL(kDonateURL); showToast("Открываю страницу поддержки в браузере…"); }
void openFolderExternally(const std::string& dir) {
#ifdef _WIN32
  std::string cmd = "explorer \"" + dir + "\""; for (auto& ch : cmd) if (ch == '/') ch = '\\';
#else
  std::string cmd = "xdg-open \"" + dir + "\" &";
#endif
  if (system(cmd.c_str())) {}
}
// нижний регистр для латиницы и кириллицы (UTF-8)
static std::string low(const std::string& s) {
  std::string r; r.reserve(s.size());
  for (size_t i = 0; i < s.size(); i++) {
    unsigned char c = s[i];
    if (c < 128) { r += (char)tolower(c); continue; }
    if (c == 0xD0 && i + 1 < s.size()) { unsigned char d = s[i + 1];
      if (d >= 0x90 && d <= 0x9F) { r += (char)0xD0; r += (char)(d + 0x20); i++; continue; }
      if (d >= 0xA0 && d <= 0xAF) { r += (char)0xD1; r += (char)(d - 0x20); i++; continue; }
      if (d == 0x81) { r += (char)0xD1; r += (char)0x91; i++; continue; } }
    r += (char)c;
  }
  return r;
}
static bool fuzzy(const std::string& hay, const std::string& q) {   // все слова запроса есть в строке
  std::string h = low(hay); std::stringstream ss(low(q)); std::string w;
  while (ss >> w) if (h.find(w) == std::string::npos) return false; return true;
}
bool fuzzyMatch(const std::string& hay, const std::string& q) { return fuzzy(hay, q); }
static float textW(const char* t, float size) { return ui::fontMain->CalcTextSizeA(size, FLT_MAX, 0, t).x; }
static int nodeCount(Node* r) { int n = 0; if (r) r->walk([&](Node*) { n++; }); return n; }

// окна панелей: имя, флаг видимости, значок
struct PanelDef { const char* title; const char* id; bool* open; const char* icon; const char* shortName; };
static std::vector<PanelDef>& panels() {
  static std::vector<PanelDef> p = {
    {"Ассеты", "###assets", &S.pAssets, "FileThumbnail", "Ассеты"}, {"Профайлер", "###prof", &S.pProfiler, "Ruler", "Профиль"},
    {"Консоль", "###console", &S.pConsole, "Keyboard", "Консоль"}, {"Рендер", "###render", &S.pRender, "Environment", "Рендер"},
    {"Поиск", "###search", &S.pSearch, "Search", "Поиск"}, {"Задачи", "###todo", &S.pTodo, "ListSelect", "Задачи"},
    {"Статистика", "###stats", &S.pStats, "Grid", "Стат."}, {"Проверка сцены", "###check", &S.pCheck, "StatusWarning", "Проверка"},
    {"Части", "###parts", &S.pParts, "PrimCube", "Части"}, {"Анимация", "###anim", &S.pAnim, "AnimationPlayer", "Аним."}};
  return p;
}
static std::string s_focusPanel;
static void togglePanel(PanelDef& p) { *p.open = !*p.open; if (*p.open) s_focusPanel = std::string(p.title) + p.id; }
static void focusPanel(PanelDef& p) { *p.open = true; s_focusPanel = std::string(p.title) + p.id; }
// панели, которые рисует editor.cpp: «События», «История», «Отладчик» (id окна — часть после ###)
static void toggleDock(bool& f, const char* id) { f = !f; if (f) s_focusPanel = id; }

// ---------------- команды (палитра Ctrl+Shift+P) ----------------
struct Cmd { std::string cat, name, key; const char* icon; std::function<void()> fn; std::function<bool()> on; };
static std::vector<Cmd>& cmds() {
  static std::vector<Cmd> v;
  if (!v.empty()) return v;
  auto has = []() { return tab() && tab()->root; };
  auto sel = []() { return selected() != nullptr; };
  v = {
    {"Сцена", "Новая сцена", "Ctrl+N", "New", [] { newScene(); }, nullptr},
    {"Сцена", "Открыть сцену…", "Ctrl+O", "Load", [] { resDialog(false, "Открыть сцену", ".tscn", "", [](const std::string& p) { openScene(p); }); }, nullptr},
    {"Сцена", "Быстро открыть сцену или скрипт…", "Ctrl+Shift+O", "Search", [] { S.winQuickOpen = true; }, nullptr},
    {"Сцена", "Сохранить сцену", "Ctrl+S", "Save", [] { saveTab(tab(), false); }, has},
    {"Сцена", "Сохранить сцену как…", "Ctrl+Shift+S", "Save", [] { saveTab(tab(), true); }, has},
    {"Сцена", "Сохранить всё", "Ctrl+Shift+Alt+S", "Save", [] { saveAll(); }, nullptr},
    {"Сцена", "Закрыть сцену", "Ctrl+Shift+W", "Close", [] { closeTab(S.cur); }, nullptr},
    {"Правка", "Отменить", "Ctrl+Z", "RotateLeft", [] { undo(); }, nullptr},
    {"Правка", "Повторить", "Ctrl+Shift+Z", "RotateRight", [] { redo(); }, nullptr},
    {"Правка", "Копировать объекты", "Ctrl+C", "ActionCopy", [] { copySelection(false); }, sel},
    {"Правка", "Вырезать объекты", "Ctrl+X", "ActionCut", [] { copySelection(true); }, sel},
    {"Правка", "Вставить объекты", "Ctrl+V", "ActionPaste", [] { pasteNodes(); }, has},
    {"Правка", "Дублировать объекты", "Ctrl+D", "Duplicate", [] { duplicateSelection(); }, sel},
    {"Правка", "Удалить объекты", "Del", "Remove", [] { deleteSelection(); }, sel},
    {"Объект", "Добавить дочерний объект…", "Ctrl+A", "Add", [] { openCreateDialog(0, selected()); }, has},
    {"Объект", "Создать корневой объект…", "", "NewRoot", [] { openCreateDialog(1); }, nullptr},
    {"Объект", "Сменить тип объекта…", "", "Reparent", [] { if (Node* n = selected()) openCreateDialog(2, n); }, sel},
    {"Объект", "Добавить экземпляр сцены…", "Ctrl+Shift+A", "Instance", [] { requestInstance(); }, has},
    {"Объект", "Прикрепить скрипт…", "", "ScriptCreate", [] { if (Node* n = selected()) attachScriptDialog(n); }, sel},
    {"Объект", "Снять выделение", "Esc", "Clear", [] { deselect(); }, nullptr},
    {"Запуск", "Записать движения (анимация)", "F9", "AnimationPlayer", [] { rec::toggle(); }, nullptr},
    {"Запуск", "Запустить проект", "F5", "Play", [] { play(0); }, nullptr},
    {"Запуск", "Запустить текущую сцену", "F6", "PlayScene", [] { play(1); }, nullptr},
    {"Запуск", "Пауза / продолжить", "F7", "Pause", [] { if (S.game) S.game->paused = !S.game->paused; }, [] { return S.game != nullptr; }},
    {"Запуск", "Остановить игру", "F8", "Stop", [] { stopGame(); }, [] { return S.game != nullptr; }},
    {"Вид", "Рабочая область 2D", "Ctrl+F1", "View2D", [] { S.ws = 0; }, nullptr},
    {"Вид", "Рабочая область 3D", "Ctrl+F2", "View3D", [] { S.ws = 1; }, nullptr},
    {"Вид", "Рабочая область «Скрипт»", "Ctrl+F3", "Script", [] { S.ws = 2; }, nullptr},
    {"Вид", "Рабочая область «Игра»", "Ctrl+F4", "PlayStart", [] { S.ws = 3; }, nullptr},
    {"Вид", "Сетка вьюпорта вкл/выкл", "", "Grid", [] { S.showGrid = !S.showGrid; }, nullptr},
    {"Вид", "Реалтайм вьюпорта вкл/выкл", "", "View3D", [] { S.realtime = !S.realtime; }, nullptr},
    {"Вид", "Статистика кадра во вьюпорте", "", "Ruler", [] { S.showStats = !S.showStats; }, nullptr},
    {"Вид", "Счётчик полигонов вкл/выкл", "", "Ruler", [] { S.showPolys = !S.showPolys; }, nullptr},
    {"Вид", "Полноэкранный режим", "Shift+F11", "ExternalLink", [] { app::toggleFullscreen(); }, nullptr},
    {"Вид", "Сбросить расположение панелей", "", "Panels2", [] { S.resetLayout = true; }, nullptr},
    {"Проект", "Настройки проекта…", "", "Tools", [] { S.winSettings = true; }, nullptr},
    {"Проект", "Ночной оптимизатор…", "", "Ruler", [] { S.winNight = true; }, nullptr},
    {"Проект", "Экспорт игры…", "", "ExternalLink", [] { S.winExport = true; }, nullptr},
    {"Проект", "Импортировать файлы…", "", "Load", [] { auto r = pickExternalFile("Импорт в проект", std::string(modelFilePatterns()) + " *.png *.jpg *.jpeg *.tga *.bmp *.webp *.dds *.wav *.mp3 *.flac *.lua *.tscn"); if (!r.empty()) importExternal({r}, S.fsDir); }, nullptr},
    {"Проект", "Открыть папку проекта", "", "Folder", [] { openFolderExternally(S.projDir); }, nullptr},
    {"Проект", "Выйти в менеджер проектов", "", "Back", [] { toProjectManager(); }, nullptr},
    {"Редактор", "Настройки редактора…", "", "Tools", [] { S.winEditorSettings = true; }, nullptr},
    {"Справка", "Справка по API Lua", "F1", "Help", [] { S.winDocs = true; }, nullptr},
    {"Справка", "Первые шаги", "", "Help", [] { S.winDocs = true; S.docsFocus = "Первые шаги"; }, nullptr},
    {"Справка", "О Quanta Engine", "", "Logo", [] { S.winAbout = true; }, nullptr},
    {"Справка", "Поддержать проект (DonationAlerts)", "", "ExternalLink", [] { openDonate(); }, nullptr},
  };
  v.push_back({"Панель", "Показать/скрыть: События", "", "Signals", [] { toggleDock(S.pNode, "###node"); }, nullptr});
  v.push_back({"Панель", "Показать/скрыть: История", "", "History", [] { toggleDock(S.pHistory, "###hist"); }, nullptr});
  v.push_back({"Панель", "Показать/скрыть: Отладчик", "", "Debug", [] { toggleDock(S.pDebugger, "###dbg"); }, nullptr});
  for (auto& p : panels()) { PanelDef* pp = &p; v.push_back({"Панель", std::string("Показать/скрыть: ") + p.title, "", p.icon, [pp] { togglePanel(*pp); }, nullptr}); }
  return v;
}

void commandPalette() {
  static char q[128] = ""; static int cur = 0; static bool focus = false;
  if (S.winPalette) { ImGui::OpenPopup("##palette"); S.winPalette = false; q[0] = 0; cur = 0; focus = true; }
  float s = ui::scale(); ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos({vp->Pos.x + vp->Size.x * .5f, vp->Pos.y + 70 * s}, ImGuiCond_Always, {.5f, 0});
  ImGui::SetNextWindowSize({620 * s, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10 * s, 10 * s});
  if (ImGui::BeginPopup("##palette")) {
    if (focus) { ImGui::SetKeyboardFocusHere(); focus = false; }
    ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##q", "Введите команду… (стрелки, Enter)", q, sizeof q);
    std::vector<Cmd*> list; for (auto& c : cmds()) if (fuzzy(c.cat + " " + c.name, q)) list.push_back(&c);
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) cur++; if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) cur--;
    cur = list.empty() ? 0 : clampi(cur, 0, (int)list.size() - 1);
    bool run = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
    ImGui::BeginChild("##cl", {0, std::min((float)list.size(), 12.f) * (ImGui::GetFrameHeight() + 2 * s) + 6 * s});
    Cmd* chosen = nullptr;
    for (int i = 0; i < (int)list.size(); i++) {
      Cmd* c = list[i]; bool en = !c->on || c->on(); ImGui::PushID(i);
      ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight();
      if (ImGui::InvisibleButton("##c", {w, h}) && en) chosen = c;
      bool hov = ImGui::IsItemHovered(); if (hov && ImGui::GetIO().MouseDelta.x * ImGui::GetIO().MouseDelta.y != 0) cur = i;
      ImDrawList* dl = ImGui::GetWindowDrawList();
      if (i == cur) { dl->AddRectFilled(p, {p.x + w, p.y + h}, IM_COL32(54, 214, 245, 40), 4); dl->AddRectFilled(p, {p.x + 3, p.y + h}, ui::col::accent, 2); if (ImGui::GetScrollMaxY() > 0 && !ImGui::IsItemVisible()) ImGui::SetScrollHereY(); }
      ui::Icon ic = ui::icon(c->icon); float is = 16 * s; if (ic.ok) dl->AddImage(ic.tex, {p.x + 10 * s, p.y + (h - is) * .5f}, {p.x + 10 * s + is, p.y + (h + is) * .5f}, ic.uv0, ic.uv1, en ? 0xFFFFFFFF : 0x60FFFFFF);
      float ty = p.y + (h - ImGui::GetFontSize()) * .5f;
      dl->AddText({p.x + 34 * s, ty}, ui::col::textDim, c->cat.c_str()); float cw = ImGui::CalcTextSize(c->cat.c_str()).x;
      dl->AddText({p.x + 34 * s + cw, ty}, ui::col::textDim, ": "); dl->AddText({p.x + 34 * s + cw + ImGui::CalcTextSize(": ").x, ty}, en ? ui::col::text : ui::col::textDim, c->name.c_str());
      if (!c->key.empty()) { ImVec2 ks = ImGui::CalcTextSize(c->key.c_str()); ImVec2 a{p.x + w - ks.x - 16 * s, ty - 1};
        dl->AddRectFilled({a.x - 6 * s, a.y - 1}, {a.x + ks.x + 6 * s, a.y + ks.y + 2}, IM_COL32(255, 255, 255, 14), 4); dl->AddText(a, ui::col::accent, c->key.c_str()); }
      ImGui::PopID();
    }
    if (list.empty()) ImGui::TextDisabled("Нет команд по запросу «%s»", q);
    ImGui::EndChild();
    if (run && !list.empty()) { Cmd* c = list[cur]; if (!c->on || c->on()) chosen = c; }
    if (chosen) { ImGui::CloseCurrentPopup(); chosen->fn(); }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar();
}

// ---------------- инструменты в строке меню ----------------
// Меню и панель инструментов — одна строка: слева меню и «Сохранить / Отменить / Повторить», по центру запуск игры,
// справа поиск команд. Строка меню сама раскладывает элементы по верху, поэтому координаты кнопок задаются явно.
static float s_bx = 0, s_by = 0;   // где рисовать следующую кнопку
static bool barButton(const char* id, const char* icon, const char* tip, bool active = false, bool enabled = true) {
  ImGui::SetCursorScreenPos({s_bx, s_by});
  ImGui::BeginDisabled(!enabled);
  bool r = toolButton(id, icon, tip, active);
  ImGui::EndDisabled();
  s_bx = ImGui::GetItemRectMax().x + 2 * ui::scale(); return r;
}
void menuBarTools() {
  float s = ui::scale(); ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
  // тонкая градиентная линия циан → фиолетовый снизу
  dl->AddRectFilledMultiColor({wp.x, wp.y + ws.y - 2}, {wp.x + ws.x, wp.y + ws.y}, ui::col::accent, ui::col::accent2, ui::col::accent2, ui::col::accent);
  float bh = 24 * s;   // высота кнопок (значок 16 + поля 4)
  s_by = std::floor(wp.y + (ws.y - bh) * .5f); s_bx = ImGui::GetCursorScreenPos().x + 4 * s;
  dl->AddLine({s_bx, s_by + 4 * s}, {s_bx, s_by + bh - 4 * s}, ui::col::border, 1); s_bx += 7 * s;
  // самое частое: сохранить, отменить, повторить (остальное — в меню и в панелях, где оно нужно)
  SceneTab* t = tab(); bool has = t && t->root;
  if (barButton("tsave", "Save", "Сохранить (Ctrl+S)", false, has || scriptsDirty())) { if (S.ws != 2 && has) saveTab(t, false); saveScripts(); }
  if (barButton("tundo", "RotateLeft", "Отменить (Ctrl+Z)", false, t && (!t->undo.empty() || t->pending))) undo();
  if (barButton("tredo", "RotateRight", "Повторить (Ctrl+Shift+Z)", false, t && !t->redo.empty())) redo();
  // качество рендера — видно сразу, какое; щелчок — все настройки рендера (как «Масштабируемость» в верхней панели UE5)
  { std::string lab = std::string("Рендер: ") + qualityName(S.viewQuality);
    float cw = ImGui::CalcTextSize(lab.c_str()).x + 50 * s;   // значок, текст, стрелка
    ImVec2 p{s_bx + 8 * s, s_by}; ImGui::SetCursorScreenPos(p);
    if (ImGui::InvisibleButton("##rq", {cw, bh})) ImGui::OpenPopup("##renderq");
    bool hv = ImGui::IsItemHovered() || ImGui::IsPopupOpen("##renderq"); ui::tooltip("Качество и настройки рендера вьюпорта");
    dl->AddRectFilled(p, {p.x + cw, p.y + bh}, hv ? IM_COL32(30, 46, 70, 255) : ui::col::dark1, 6 * s);
    dl->AddRect(p, {p.x + cw, p.y + bh}, hv ? ui::col::accent : ui::col::border, 6 * s);
    ui::Icon ic = ui::icon("Environment"); float is = 14 * s;
    if (ic.ok) dl->AddImage(ic.tex, {p.x + 8 * s, p.y + (bh - is) * .5f}, {p.x + 8 * s + is, p.y + (bh + is) * .5f}, ic.uv0, ic.uv1);
    dl->AddText({p.x + 28 * s, p.y + (bh - ImGui::GetFontSize()) * .5f}, S.viewQuality >= 4 ? ui::col::accent2 : ui::col::text, lab.c_str());
    float ax = p.x + cw - 12 * s, ay = p.y + bh * .5f;
    dl->AddTriangleFilled({ax - 4 * s, ay - 2 * s}, {ax + 4 * s, ay - 2 * s}, {ax, ay + 3 * s}, ui::col::textDim);
    s_bx = p.x + cw + 2 * s;
    ImGui::SetNextWindowPos({p.x, p.y + bh + 6 * s}, ImGuiCond_Appearing);
    if (ImGui::BeginPopup("##renderq")) { renderPopupBody(); ImGui::EndPopup(); } }
  float leftEnd = s_bx;
  // запуск — по центру, «капсулой» с большой кнопкой «Играть»
  bool running = S.game != nullptr;
  float playW = ImGui::CalcTextSize("Играть").x + 44 * s, groupW = playW + 6 * s + 4 * (bh + 2 * s);
  float gx = std::max(std::floor(wp.x + (ws.x - groupW) * .5f), leftEnd + 18 * s);
  { ImVec2 g0{gx, s_by}; float r = (bh + 4 * s) * .5f;
    dl->AddRectFilled({g0.x - 5 * s, g0.y - 2 * s}, {g0.x + groupW + 3 * s, g0.y + bh + 2 * s}, ui::col::dark1, r);
    dl->AddRect({g0.x - 5 * s, g0.y - 2 * s}, {g0.x + groupW + 3 * s, g0.y + bh + 2 * s}, ui::col::border, r);
    bool mainRun = running && S.gameScene == S.cfg.mainScene && !S.cfg.mainScene.empty();
    ImGui::SetCursorScreenPos(g0);
    if (ImGui::InvisibleButton("##playmain", {playW, bh})) play(0);
    bool hv = ImGui::IsItemHovered(); ui::tooltip("Запустить игру с главной сцены (F5)");
    ImU32 bg = mainRun ? IM_COL32(40, 170, 110, 255) : hv ? IM_COL32(52, 190, 128, 255) : IM_COL32(36, 150, 100, 255);
    dl->AddRectFilled(g0, {g0.x + playW, g0.y + bh}, bg, bh * .5f);
    ui::Icon ic = ui::icon("Play"); float is = 14 * s;
    if (ic.ok) dl->AddImage(ic.tex, {g0.x + 12 * s, g0.y + (bh - is) * .5f}, {g0.x + 12 * s + is, g0.y + (bh + is) * .5f}, ic.uv0, ic.uv1, IM_COL32(10, 30, 20, 255));
    ImGui::PushFont(ui::fontBold); dl->AddText({g0.x + 32 * s, g0.y + (bh - ImGui::GetFontSize()) * .5f}, IM_COL32(8, 26, 18, 255), "Играть"); ImGui::PopFont();
    s_bx = g0.x + playW + 6 * s; }
  if (barButton("pause", "Pause", "Пауза (F7)", running && S.game->paused, running)) S.game->paused = !S.game->paused;
  if (barButton("stop", "Stop", "Остановить (F8)", false, running)) stopGame();
  if (barButton("playscene", "PlayScene", "Запустить текущую сцену (F6)", running && S.gameScene != S.cfg.mainScene)) play(1);
  if (barButton("playcustom", "PlayCustom", "Запустить другую сцену…")) ImGui::OpenPopup("pick_run");
  { std::string o; if (quickPick("pick_run", ".tscn", o)) play(2, o); }
  float playEnd = s_bx;
  // справа: все команды и поиск по ним (Ctrl+Shift+P)
  float right = wp.x + ws.x - 10 * s, pw = std::min(240 * s, right - (playEnd + 18 * s)), px = right - pw;
  if (pw >= 110 * s) {
    ImVec2 p{px, s_by}; ImGui::SetCursorScreenPos(p);
    if (ImGui::InvisibleButton("##pal", {pw, bh})) S.winPalette = true;
    bool hv = ImGui::IsItemHovered(); ui::tooltip("Все команды редактора: начните вводить название");
    dl->AddRectFilled(p, {p.x + pw, p.y + bh}, hv ? IM_COL32(30, 46, 70, 255) : ui::col::dark1, 6 * s);
    dl->AddRect(p, {p.x + pw, p.y + bh}, hv ? ui::col::accent : ui::col::border, 6 * s);
    ui::Icon ic = ui::icon("Search"); float is = 14 * s; if (ic.ok) dl->AddImage(ic.tex, {p.x + 9 * s, p.y + (bh - is) * .5f}, {p.x + 9 * s + is, p.y + (bh + is) * .5f}, ic.uv0, ic.uv1, 0xB0FFFFFF);
    float ty = p.y + (bh - ImGui::GetFontSize()) * .5f;
    dl->AddText({p.x + 29 * s, ty}, ui::col::textDim, "Команды и поиск…");
    const char* k = "Ctrl+Shift+P"; float kw = ImGui::CalcTextSize(k).x;
    if (pw > ImGui::CalcTextSize("Команды и поиск…").x + kw + 50 * s) dl->AddText({p.x + pw - kw - 9 * s, ty}, IM_COL32(124, 139, 163, 160), k);
  } else if (right - playEnd > bh + 18 * s) { s_bx = right - bh; if (barButton("pal", "Search", "Команды и поиск (Ctrl+Shift+P)")) S.winPalette = true; }
}

// ---------------- боковая панель: рабочие области ----------------
static bool actItem(const char* id, const char* icon, const char* label, bool active, const char* tip, bool accent2 = false) {
  float s = ui::scale(); float w = ImGui::GetContentRegionAvail().x, h = 48 * s;
  ImVec2 p = ImGui::GetCursorScreenPos(); ImGui::PushID(id); bool r = ImGui::InvisibleButton("##a", {w, h}); bool hv = ImGui::IsItemHovered(); ImGui::PopID();
  ImDrawList* dl = ImGui::GetWindowDrawList(); ImU32 ac = accent2 ? ui::col::accent2 : ui::col::accent;
  if (active) { dl->AddRectFilled({p.x + 4 * s, p.y + 2 * s}, {p.x + w - 4 * s, p.y + h - 2 * s}, accent2 ? IM_COL32(150, 112, 255, 34) : IM_COL32(54, 214, 245, 30), 8); dl->AddRectFilled({p.x, p.y + 8 * s}, {p.x + 3 * s, p.y + h - 8 * s}, ac, 2); }
  else if (hv) dl->AddRectFilled({p.x + 4 * s, p.y + 2 * s}, {p.x + w - 4 * s, p.y + h - 2 * s}, IM_COL32(255, 255, 255, 12), 8);
  ui::Icon ic = ui::icon(icon); float is = 20 * s;
  if (ic.ok) dl->AddImage(ic.tex, {p.x + (w - is) * .5f, p.y + 6 * s}, {p.x + (w + is) * .5f, p.y + 6 * s + is}, ic.uv0, ic.uv1, active ? ac : hv ? 0xFFFFFFFF : 0xC8FFFFFF);
  float fs = 11.5f * s, tw = textW(label, fs);
  dl->AddText(ui::fontMain, fs, {p.x + (w - tw) * .5f, p.y + h - fs - 6 * s}, active ? ac : hv ? ui::col::text : ui::col::textDim, label);
  if (tip) ui::tooltip(tip);
  return r;
}
void activityBar() {
  float s = ui::scale(); ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 6 * s}); ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0); ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 2 * s});
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::v4(ui::col::dark3));
  if (ImGui::BeginViewportSideBar("##activity", vp, ImGuiDir_Left, 58 * s, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse)) {
    const char* icons[] = {"View2D", "View3D", "Script", "PlayStart"}; const char* names[] = {"2D", "3D", "Код", "Игра"};
    const char* tips[] = {"Рабочая область 2D: интерфейс игры (Ctrl+F1)", "Рабочая область 3D: сцена и вьюпорт (Ctrl+F2)", "Редактор скриптов Lua (Ctrl+F3)", "Запущенная игра (Ctrl+F4)"};
    for (int i = 0; i < 4; i++) { bool act = S.ws == i; const char* nm = names[i]; if (i == 3 && S.game) nm = S.game->paused ? "Пауза" : "Идёт";
      if (actItem(names[i], icons[i], nm, act, tips[i])) S.ws = i; }
    // снизу: панели (одна кнопка вместо восьми), настройки и справка
    float bottom = ImGui::GetWindowHeight() - 3 * 50 * s - 6 * s;
    if (ImGui::GetCursorPosY() < bottom) ImGui::SetCursorPosY(bottom);
    if (actItem("panels", "Panels2", "Панели", ImGui::IsPopupOpen("##panels"), "Показать или скрыть панели: консоль, отладчик, ассеты, профайлер, поиск…", true)) ImGui::OpenPopup("##panels");
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10 * s, 8 * s}); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {8 * s, 5 * s});
    if (ImGui::BeginPopup("##panels")) { panelsMenu(); ImGui::EndPopup(); }
    ImGui::PopStyleVar(2);
    if (actItem("set", "Tools", "Настр.", S.winEditorSettings, "Настройки редактора")) S.winEditorSettings = !S.winEditorSettings;
    if (actItem("help", "Help", "Справка", S.winDocs, "Справка по API и первые шаги (F1)")) S.winDocs = !S.winDocs;
  }
  ImGui::End();
  ImGui::PopStyleColor(); ImGui::PopStyleVar(4);
}

// ---------------- строка состояния ----------------
// только то, что нужно видеть постоянно; подробности о кадре — в подсказке над «к/с»
void statusBar() {
  float s = ui::scale(); ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8 * s, 3 * s}); ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0); ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {14 * s, 0});
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ui::v4(ui::col::dark3));
  if (ImGui::BeginViewportSideBar("##status", vp, ImGuiDir_Down, 26 * s, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings)) {
    ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    float ty = wp.y + (ws.y - ImGui::GetFontSize()) * .5f, x = wp.x + 10 * s;
    // режим — только пока идёт игра (в редакторе метка «РЕДАКТОР» ничего не сообщает)
    if (S.game) {
      const char* mode = S.game->paused ? "ПАУЗА" : "ИГРА";
      ImU32 mc = S.game->paused ? IM_COL32(255, 190, 80, 255) : IM_COL32(90, 230, 140, 255);
      float mw = ImGui::CalcTextSize(mode).x + 20 * s;
      dl->AddRectFilled(wp, {wp.x + mw, wp.y + ws.y}, (mc & 0x00FFFFFF) | 0x38000000); dl->AddRectFilled(wp, {wp.x + 3 * s, wp.y + ws.y}, mc);
      ImGui::PushFont(ui::fontBold); dl->AddText({wp.x + 10 * s, ty}, mc, mode); ImGui::PopFont();
      x = wp.x + mw + 12 * s;
    }
    auto put = [&](const std::string& t, ImU32 c) { dl->AddText({x, ty}, c, t.c_str()); x += ImGui::CalcTextSize(t.c_str()).x + 16 * s; };
    // проект: щелчок — настройки проекта
    { float w = ImGui::CalcTextSize(S.cfg.name.c_str()).x; ImGui::SetCursorScreenPos({x, wp.y});
      if (ImGui::InvisibleButton("##proj", {std::max(w, 1.f), ws.y})) S.winSettings = true;
      bool hv = ImGui::IsItemHovered(); ui::tooltip((S.projDir + "\nЩелчок — настройки проекта").c_str());
      put(S.cfg.name, hv ? ui::col::accent : ui::col::text); }
    SceneTab* t = tab();
    if (t) put((t->path.empty() ? std::string("несохранённая сцена") : t->path) + (t->dirty() && t->root ? "  ●" : ""), t->dirty() && t->root ? IM_COL32(255, 200, 110, 255) : ui::col::textDim);
    auto sel = selection(); if (!sel.empty()) put("Выделено: " + (sel.size() == 1 ? std::string(classTitle(sel[0]->type)) : std::to_string(sel.size())), ui::col::textDim);
    // уведомление
    if (S.time - S.toastT < 4 && !S.toast.empty()) { float a = (float)std::min(1.0, (4 - (S.time - S.toastT)) * 2); put("✓ " + S.toast, IM_COL32(120, 240, 170, (int)(a * 255))); }
    // справа: кадры в секунду (подробности — в подсказке, щелчок — профайлер), левее — ошибки и предупреждения
    char fps[32]; snprintf(fps, sizeof fps, "%.0f к/с", 1 / std::max(S.dt, 1e-4f));
    float fw = ImGui::CalcTextSize("000 к/с").x, fx = wp.x + ws.x - fw - 12 * s;
    ImGui::SetCursorScreenPos({fx - 4 * s, wp.y}); if (ImGui::InvisibleButton("##fps", {fw + 8 * s, ws.y})) openPanel("###prof");
    bool fhv = ImGui::IsItemHovered();
    if (fhv && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) { auto st = rnd::lastStats();
      ImGui::SetTooltip("Кадр: %.1f мс, видеокарта: %.2f мс\nВызовов отрисовки: %d, треугольников: %d\n%s%s\nЩелчок — профайлер", S.dt * 1000, gpu::gpuMs(), st.draws, st.tris,
                        gpu::deviceName.c_str(), gpu::rtSupported ? " (трассировка лучей)" : ""); }
    dl->AddText({fx + fw - ImGui::CalcTextSize(fps).x, ty}, fhv ? ui::col::text : ui::col::textDim, fps);
    std::string errs = std::to_string(S.nErr), warns = std::to_string(S.nWarn);
    ui::Icon ie = ui::icon("StatusError"), iw = ui::icon("StatusWarning"); float is = 14 * s;
    float ew = is * 2 + 22 * s + ImGui::CalcTextSize(errs.c_str()).x + ImGui::CalcTextSize(warns.c_str()).x, ex = fx - ew - 18 * s;
    ImGui::SetCursorScreenPos({ex, wp.y}); if (ImGui::InvisibleButton("##errs", {ew, ws.y})) ImGui::SetWindowFocus("Журнал###out"); ui::tooltip("Ошибки и предупреждения — открыть «Журнал»");
    if (ie.ok) dl->AddImage(ie.tex, {ex, wp.y + (ws.y - is) * .5f}, {ex + is, wp.y + (ws.y + is) * .5f}, ie.uv0, ie.uv1, S.nErr ? 0xFFFFFFFF : 0x60FFFFFF);
    dl->AddText({ex + is + 4 * s, ty}, S.nErr ? IM_COL32(255, 120, 120, 255) : ui::col::textDim, errs.c_str());
    float wx = ex + is + 14 * s + ImGui::CalcTextSize(errs.c_str()).x;
    if (iw.ok) dl->AddImage(iw.tex, {wx, wp.y + (ws.y - is) * .5f}, {wx + is, wp.y + (ws.y + is) * .5f}, iw.uv0, iw.uv1, S.nWarn ? 0xFFFFFFFF : 0x60FFFFFF);
    dl->AddText({wx + is + 4 * s, ty}, S.nWarn ? IM_COL32(255, 210, 120, 255) : ui::col::textDim, warns.c_str());
  }
  ImGui::End();
  ImGui::PopStyleColor(); ImGui::PopStyleVar(4);
}

// ---------------- Ассеты: сетка файлов с миниатюрами ----------------
static std::string s_adir = "res://"; static float s_tile = 84; static int s_atype = 0; static char s_afilter[96] = "";
static int fileKind(const std::string& f) {   // 1 сцены, 2 скрипты, 3 модели, 4 текстуры, 5 аудио, 6 прочее
  std::string e = fs::ext(f);
  if (e == ".tscn") return 1; if (e == ".lua") return 2; if (isModelFile("x" + e)) return 3;
  if (e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".tga" || e == ".bmp" || e == ".hdr") return 4;
  if (e == ".wav" || e == ".ogg" || e == ".mp3") return 5; return 6;
}
void assetsPanel() {
  float s = ui::scale();
  if (!fs::isDir(project::abs(s_adir))) s_adir = "res://";
  // хлебные крошки
  if (toolButton("aup", "Back", "Вверх", false) && s_adir != "res://") { std::string d = s_adir.substr(0, s_adir.size() - 1); s_adir = d.substr(0, d.rfind('/') + 1); }
  ImGui::SameLine();
  { std::string acc = "res://"; if (ImGui::SmallButton("res://")) s_adir = acc; std::string rest = s_adir.substr(6); size_t a = 0;
    while (a < rest.size()) { size_t b = rest.find('/', a); if (b == std::string::npos) break; std::string part = rest.substr(a, b - a); acc += part + "/";
      ImGui::SameLine(0, 2); ImGui::TextDisabled("›"); ImGui::SameLine(0, 2); ImGui::PushID(acc.c_str()); if (ImGui::SmallButton(part.c_str())) s_adir = acc; ImGui::PopID(); a = b + 1; } }
  ImGui::SameLine(); ImGui::SetNextItemWidth(170 * s); ImGui::InputTextWithHint("##af", "Фильтр", s_afilter, sizeof s_afilter);
  const char* kinds[] = {"Все", "Сцены", "Скрипты", "Модели", "Текстуры", "Аудио", "Прочее"};
  for (int i = 0; i < 7; i++) { ImGui::SameLine(0, i ? 2 : 8 * s); bool a = s_atype == i; if (a) ImGui::PushStyleColor(ImGuiCol_Button, ui::v4(IM_COL32(54, 214, 245, 70)));
    if (ImGui::SmallButton(kinds[i])) s_atype = i; if (a) ImGui::PopStyleColor(); }
  ImGui::SameLine(0, 8 * s); ImGui::SetNextItemWidth(90 * s); ImGui::SliderFloat("##ts", &s_tile, 56, 150, "%.0f"); ui::tooltip("Размер плиток");
  ImGui::Separator();
  ImGui::BeginChild("##agrid");
  float tile = s_tile * s, gap = 8 * s; float avail = ImGui::GetContentRegionAvail().x; int cols = std::max(1, (int)((avail + gap) / (tile + gap)));
  auto list = fs::list(project::abs(s_adir)); int k = 0; std::string q = s_afilter;
  std::string openDir;
  for (auto& e : list) {
    if (!e.name.empty() && e.name[0] == '.') continue;
    std::string r = s_adir + e.name + (e.dir ? "/" : "");
    if (!e.dir && s_atype && fileKind(e.name) != s_atype) continue;
    if (!q.empty() && !fuzzy(e.name, q)) continue;
    if (k % cols) ImGui::SameLine(0, gap);
    ImGui::PushID(r.c_str()); ImVec2 p = ImGui::GetCursorScreenPos(); float th = tile + ImGui::GetFontSize() * 2 + 6 * s;
    bool sel = S.fsSel == r; ImGui::InvisibleButton("##t", {tile, th}); bool hv = ImGui::IsItemHovered();
    if (ImGui::IsItemClicked()) S.fsSel = r;
    if (hv && ImGui::IsMouseDoubleClicked(0)) { if (e.dir) openDir = r; else openResFile(r); }
    if (ImGui::BeginDragDropSource()) { ImGui::SetDragDropPayload("QFILE", r.c_str(), r.size() + 1); ImGui::TextUnformatted(r.c_str()); ImGui::EndDragDropSource(); }
    if (ImGui::BeginPopupContextItem("ctx")) { S.fsSel = r; resFileMenu(r, e.dir); ImGui::EndPopup(); }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, {p.x + tile, p.y + th}, sel ? IM_COL32(54, 214, 245, 46) : hv ? IM_COL32(255, 255, 255, 14) : IM_COL32(255, 255, 255, 5), 6);
    if (sel) dl->AddRect(p, {p.x + tile, p.y + th}, ui::col::accent, 6);
    ImVec2 a{p.x + 6 * s, p.y + 6 * s}, b{p.x + tile - 6 * s, p.y + tile - 6 * s};
    int kind = e.dir ? 0 : fileKind(e.name);
    if (kind == 4) { uint32_t tx = world::texture(r, false); dl->AddRectFilled(a, b, IM_COL32(10, 14, 22, 255), 4); if (tx) dl->AddImage(ui::texAlpha(tx), a, b); }
    else { const char* icn = e.dir ? "Folder" : fileIcon(e.name); ui::Icon ic = ui::icon(icn, true); float is = (tile - 12 * s) * .55f; ImVec2 c{(a.x + b.x) * .5f, (a.y + b.y) * .5f};
      ImU32 bg = kind == 1 ? IM_COL32(54, 214, 245, 26) : kind == 2 ? IM_COL32(150, 112, 255, 30) : kind == 3 ? IM_COL32(255, 170, 80, 26) : IM_COL32(255, 255, 255, 8);
      dl->AddRectFilled(a, b, bg, 4); if (ic.ok) dl->AddImage(ic.tex, {c.x - is * .5f, c.y - is * .5f}, {c.x + is * .5f, c.y + is * .5f}, ic.uv0, ic.uv1); }
    // подпись (две строки, с обрезкой)
    std::string nm = e.name; ImVec4 clip{p.x + 4 * s, p.y + tile, p.x + tile - 4 * s, p.y + th};
    dl->AddText(ui::fontMain, ImGui::GetFontSize(), {p.x + 5 * s, p.y + tile - 2 * s}, ui::col::text, nm.c_str(), nullptr, tile - 10 * s, &clip);
    if (hv) { char tb[64] = ""; if (!e.dir) snprintf(tb, sizeof tb, "\n%.1f КБ", e.size / 1024.0); ui::tooltip((r + tb).c_str()); }
    ImGui::PopID(); k++;
  }
  if (!k) ImGui::TextDisabled(list.empty() ? "Папка пуста. Перетащите сюда модели (.glb, .fbx, .obj, .dae, .blend…), картинки и скрипты из проводника." : "Ничего не найдено.");
  if (!openDir.empty()) s_adir = openDir;
  ImGui::EndChild();
}

// ---------------- Профайлер ----------------
void profilerPanel() {
  float s = ui::scale(); auto& H = S.frameHist;
  float mx = 0, avg = 0; for (float v : H) { mx = std::max(mx, v); avg += v; } if (!H.empty()) avg /= H.size();
  char ov[96]; snprintf(ov, sizeof ov, "кадр %.2f мс  (сред. %.2f, макс. %.2f)", H.empty() ? 0 : H.back(), avg, mx);
  ImGui::PushStyleColor(ImGuiCol_FrameBg, ui::v4(ui::col::dark3));
  ImGui::PlotLines("##ft", H.data(), (int)H.size(), 0, ov, 0, std::max(33.4f, mx * 1.15f), {-1, 70 * s});
  ImGui::PopStyleColor();
  { ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); float top = std::max(33.4f, mx * 1.15f);
    for (float ms : {16.67f, 33.3f}) { float y = b.y - (b.y - a.y) * ms / top; if (y > a.y + 2 && y < b.y - ImGui::GetFontSize()) { ImGui::GetWindowDrawList()->AddLine({a.x, y}, {b.x, y}, IM_COL32(255, 255, 255, 30)); char t[16]; snprintf(t, sizeof t, "%.0f к/с", 1000 / ms); ImGui::GetWindowDrawList()->AddText({b.x - 54 * s, y + 1}, IM_COL32(255, 255, 255, 70), t); } } }
  auto st = rnd::lastStats();
  if (ImGui::BeginTable("##pt", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
    ImGui::TableSetupColumn("a", ImGuiTableColumnFlags_WidthStretch); ImGui::TableSetupColumn("b", ImGuiTableColumnFlags_WidthStretch);
    auto row = [](const char* k, const char* fmt, double v) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextDisabled("%s", k); ImGui::TableNextColumn(); ImGui::Text(fmt, v); };
    row("Кадров в секунду", "%.0f", 1 / std::max(S.dt, 1e-4f)); row("Время кадра (ЦП)", "%.2f мс", S.dt * 1000); row("Время GPU", "%.2f мс", gpu::gpuMs());
    row("Вызовов отрисовки", "%.0f", st.draws); row("Видимых объектов", "%.0f", st.objects); row("Скрыто другими (не рисуются)", "%.0f", st.occluded); row("Прозрачных", "%.0f", st.transparent); row("Теней (вызовов)", "%.0f", st.shadowDraws); row("Треугольников", "%.0f", st.tris);
    row("Каскадов теней перерисовано", "%.0f", st.cascadesDrawn); row("Ламп с тенями", "%.0f", st.lightShadows);
    if (st.vsmReq || st.vsmPages) { row("Вирт. тени: страниц нужно", "%.0f", st.vsmReq); row("Вирт. тени: готово в атласе", "%.0f", st.vsmPages); row("Вирт. тени: нарисовано за кадр", "%.0f", st.vsmDrawn);
      row("Подвижных в своей карте теней", "%.0f", st.vsmDynObjs); }
    if (st.cluObjects) { row("Кластерных объектов", "%.0f", st.cluObjects); row("Кластеров выбрано (уровень детализации)", "%.0f", st.cluCand); row("Их треугольников", "%.0f", st.cluCandTris);
      if (st.cluGPU) { row("Кластеров видно (проверка глубины)", "%.0f", st.cluDrawn); row("Кластерных треугольников нарисовано", "%.0f", st.cluTris); }
      else { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextDisabled("Проверка кластеров видеокартой"); ImGui::TableNextColumn(); ImGui::TextUnformatted("нет (рисуются все выбранные)"); } }
    row("Объектов в сцене", "%.0f", nodeCount(root()));
    ImGui::EndTable();
  }
  // время видеокарты по проходам (метки времени Vulkan)
  if (!gpu::gpuMarks().empty()) {
    sectionHeader("Видеокарта по проходам", "Timer");
    std::vector<std::pair<const char*, float>> agg;   // одноимённые проходы (несколько видов в кадре) — суммой
    for (auto& m : gpu::gpuMarks()) { bool f = false; for (auto& a2 : agg) if (!strcmp(a2.first, m.first)) { a2.second += m.second; f = true; break; } if (!f) agg.push_back(m); }
    float mxp = .001f; for (auto& a2 : agg) mxp = std::max(mxp, a2.second);
    ImDrawList* dl = ImGui::GetWindowDrawList(); float w = ImGui::GetContentRegionAvail().x;
    for (auto& a2 : agg) { ImVec2 q = ImGui::GetCursorScreenPos(); float bw = (w * .45f) * a2.second / mxp;
      dl->AddRectFilled({q.x + w * .5f, q.y + 3 * s}, {q.x + w * .5f + bw, q.y + ImGui::GetFontSize()}, ui::col::accent, 2);
      ImGui::TextDisabled("%s", a2.first); ImGui::SameLine(w * .3f); ImGui::Text("%.2f мс", a2.second); }
  }
  sectionHeader("Игра", "PlayStart");
  if (!S.game) { ImGui::TextDisabled("Запустите игру (F5), чтобы увидеть время скриптов, физики и рендера."); return; }
  game::Runtime* R = S.game.get();
  float tot = std::max(.001f, R->msScripts + R->msPhysics + R->msRender);
  ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x, h = 16 * s; ImDrawList* dl = ImGui::GetWindowDrawList();
  ImU32 cs[3] = {ui::col::accent2, IM_COL32(255, 170, 80, 255), ui::col::accent}; float v[3] = {R->msScripts, R->msPhysics, R->msRender}; const char* nm[3] = {"Скрипты Lua", "Физика", "Рендер (ЦП)"};
  float x = p.x; for (int i = 0; i < 3; i++) { float ww = w * v[i] / tot; dl->AddRectFilled({x, p.y}, {x + ww, p.y + h}, cs[i], i == 0 ? 4.f : 0.f); x += ww; }
  ImGui::Dummy({w, h + 4 * s});
  for (int i = 0; i < 3; i++) { ImVec2 q = ImGui::GetCursorScreenPos(); dl->AddRectFilled({q.x, q.y + 4 * s}, {q.x + 10 * s, q.y + 14 * s}, cs[i], 2); ImGui::Dummy({14 * s, 1}); ImGui::SameLine(); ImGui::Text("%s: %.2f мс", nm[i], v[i]); }
  ImGui::Text("Память Lua: %.1f МБ", lapi::memoryKB(R) / 1024.0); ImGui::Text("Живых объектов: %d   Кадров физики: %llu", (int)R->nodes.size(), (unsigned long long)R->physFrames);
  ImGui::Text("Время игры: %.1f с   Ошибок скриптов: %d", R->time, R->errorsTotal);
  if (R->cfg.dynamicRes) ImGui::Text("Масштаб рендера: %d%% (динамический, цель %d кадров/с)", (int)std::lround(R->dyn.scale * 100), R->cfg.targetFps);
  else ImGui::TextDisabled("Масштаб рендера: %d%%", (int)std::lround(R->cfg.renderScale * 100));
}

// ---------------- Консоль Lua ----------------
static int histCb(ImGuiInputTextCallbackData* d) {
  static int pos = -1; auto& h = S.consoleHist;
  if (d->EventFlag == ImGuiInputTextFlags_CallbackHistory && !h.empty()) {
    if (d->EventKey == ImGuiKey_UpArrow) pos = pos < 0 ? (int)h.size() - 1 : std::max(0, pos - 1);
    else pos = pos < 0 ? -1 : pos + 1;
    if (pos >= (int)h.size()) pos = -1;
    d->DeleteChars(0, d->BufTextLen); if (pos >= 0) d->InsertChars(0, h[pos].c_str());
  }
  return 0;
}
void consolePanel() {
  float s = ui::scale(); static char buf[1024] = ""; static bool refocus = false;
  float ih = ImGui::GetFrameHeightWithSpacing() + 4 * s;
  ImGui::BeginChild("##cout", {0, -ih}, ImGuiChildFlags_Borders);
  ImGui::PushFont(ui::fontMono);
  if (S.console.empty()) {
    ImGui::TextDisabled("Консоль Lua выполняет код прямо в запущенной игре.");
    ImGui::TextDisabled("  self — выделенный объект (в удалённом дереве), root — корень сцены, tree — get_tree()");
    ImGui::TextDisabled("  примеры:  root:get_node(\"Игрок\").position     tree.paused = true     Engine.time_scale = 0.5");
    ImGui::TextDisabled("  /clear — очистить, /help — справка. Стрелки вверх/вниз — история.");
  }
  for (auto& l : S.console) {
    ImU32 c = l.kind == 0 ? ui::col::accent : l.kind == 2 ? IM_COL32(255, 120, 120, 255) : l.kind == 3 ? ui::col::textDim : ui::col::text;
    ImGui::PushStyleColor(ImGuiCol_Text, c); ImGui::TextWrapped("%s%s", l.kind == 0 ? "› " : "  ", l.text.c_str()); ImGui::PopStyleColor();
  }
  if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4) ImGui::SetScrollHereY(1);
  ImGui::PopFont(); ImGui::EndChild();
  ImGui::PushFont(ui::fontMono);
  const char* who = S.game ? (S.remote && selected() ? "self" : "игра") : "нет игры";
  ImGui::AlignTextToFramePadding(); ImGui::TextColored(ui::v4(S.game ? ui::col::accent : ui::col::textDim), "[%s] ›", who); ImGui::SameLine();
  if (refocus) { ImGui::SetKeyboardFocusHere(); refocus = false; }
  ImGui::SetNextItemWidth(-80 * s);
  bool go = ImGui::InputTextWithHint("##cin", S.game ? "Lua: выражение или оператор" : "Запустите игру (F5), чтобы выполнять код", buf, sizeof buf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackHistory, histCb);
  ImGui::PopFont(); ImGui::SameLine(); go |= ImGui::Button("Выполнить", {-1, 0});
  if (go && buf[0]) {
    std::string code = buf; buf[0] = 0; refocus = true;
    if (S.consoleHist.empty() || S.consoleHist.back() != code) S.consoleHist.push_back(code);
    if (code == "/clear") S.console.clear();
    else if (code == "/help") { S.console.push_back({3, "Код выполняется в окружении скрипта выделенного объекта (если включено «Удалённое дерево») или в общем API."});
      S.console.push_back({3, "Доступно всё API: Vector3, Input, Physics, Engine, Time, get_tree(); функции вывода — print(...)."}); }
    else {
      S.console.push_back({0, code});
      if (!S.game) S.console.push_back({2, "Игра не запущена — нажмите F5."});
      else { std::string out; Node* self = S.remote ? selected() : nullptr; bool ok = lapi::exec(S.game.get(), code, self, out);
        if (!ok) S.console.push_back({2, out}); else if (!out.empty()) S.console.push_back({1, out}); }
    }
    if (S.console.size() > 500) S.console.erase(S.console.begin(), S.console.begin() + 100);
  }
}

// ---------------- Рендер ----------------
// Одно и то же — в панели «Рендер», в меню «Рендер» и под кнопкой качества в верхней строке (как «Масштабируемость» в UE5):
// сверху качество и лучи, ниже отображение, затем окружение сцены и предпросмотра, в конце — видеокарта.
static const char* const kQualityName[6] = {"Низкое", "Среднее", "Высокое", "Ультра", "Ультра (RT)", "Кино"};
static const char* const kQualityTip[6] = {
  "Без SSAO, отражений, непрямого света, лучей в тумане и облаков — для слабых видеокарт",
  "Без экранного непрямого света, мягких и виртуальных теней",
  "Как настроено в «Окружении» сцены, с виртуальными тенями солнца",
  "Карта теней 4096, детальнее виртуальные тени, вдвое больше шагов отражений",
  "Тени, отражения, непрямой свет и AO лучами: аппаратными (RTX, RX 6000 и новее) или программными на остальных видеокартах — медленнее",
  "«Ультра (RT)», но AO, непрямой свет и отражения в полном разрешении (а не в половинном) и точнее геометрия — для сильных видеокарт, тяжелее раза в полтора-два"};
const char* qualityName(int q) { return kQualityName[std::min(std::max(q, 0), 5)]; }
void renderPanel() {
  float s = ui::scale(); world::Preview& P = S.pv;
  Node* we = nullptr; Node* sun = nullptr; if (Node* r = root()) r->walk([&](Node* q) { if (!we && q->type == "WorldEnvironment") we = q; if (!sun && q->type == "DirectionalLight3D") sun = q; });
  auto lbl = [&](const char* t) { ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%s", t); ImGui::SameLine(140 * s); ImGui::SetNextItemWidth(-1); };
  // ---- качество: шесть кнопок в ряд (в узкой панели — два ряда по три, в совсем узкой — список) ----
  sectionHeader("Качество вьюпорта", "Environment");
  { float gap = 4 * s, avail = ImGui::GetContentRegionAvail().x, need = ImGui::CalcTextSize(kQualityName[4]).x + 10 * s;
    int per = (avail - gap * 5) / 6 >= need ? 6 : (avail - gap * 2) / 3 >= need ? 3 : 0; float w = per ? (avail - gap * (per - 1)) / per : 0;
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {4 * s, 5 * s});
    if (per) {
      for (int i = 0; i < 6; i++) {
        if (i % per) ImGui::SameLine(0, gap);
        bool on = S.viewQuality == i;
        if (on) { ImGui::PushStyleColor(ImGuiCol_Button, ui::v4(ui::col::accent)); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::v4(ui::col::accent)); ImGui::PushStyleColor(ImGuiCol_ButtonActive, ui::v4(ui::col::accent)); ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(.03f, .08f, .13f, 1)); }
        ImGui::PushID(i); if (ImGui::Button(kQualityName[i], {w, 0})) S.viewQuality = i; ImGui::PopID();
        if (on) ImGui::PopStyleColor(4);
        ui::tooltip(kQualityTip[i]);
      }
    } else { ImGui::SetNextItemWidth(-1); ImGui::Combo("##vq", &S.viewQuality, kQualityName, 6); }
    ImGui::PopStyleVar(); }
  ImGui::PushStyleColor(ImGuiCol_Text, ui::v4(ui::col::textDim)); ImGui::TextWrapped("%s.", kQualityTip[std::min(std::max(S.viewQuality, 0), 5)]); ImGui::PopStyleColor();
  { rnd::Stats st = rnd::lastStats(); const char* rn[] = {"выключены", "тени", "тени, отражения, непрямой свет и AO"};
    if (!rnd::rtAvailable()) ImGui::TextDisabled("Лучи выключены: в Настройках проекта → Основы выбрано «Только аппаратная», а RT-ядер нет");
    else if (!st.rtMode && S.viewQuality >= 4 && !st.objects) ImGui::Text("Лучи в кадре: ждут объектов — в сцене пока нечего трассировать");
    else ImGui::Text(st.rtMode && st.rtSoftware ? "Лучи в кадре (программные): %s" : "Лучи в кадре: %s", rn[std::min(std::max(st.rtMode, 0), 2)]);
    if (st.rtMode && st.rtSoftware) ui::tooltip("У видеокарты нет RT-ядер (или так выбрано в Настройках проекта → Основы): лучи считаются шейдерами по BVH.\nКартинка та же, но медленнее — на слабой видеокарте уменьшите масштаб рендера или выберите «Ультра» без лучей");
    if (rnd::rtAvailable() && !st.rtMode) ui::tooltip("Включите качество «Ультра (RT)» или «Кино», или «Трассировку лучей» в окружении сцены (или предпросмотра ниже)"); }
  { char al[64]; snprintf(al, sizeof al, "Авто — сейчас %d%%", (int)std::lround(rnd::viewScale(S.view3d) * 100));
    const char* rs[] = {S.viewScale <= 0 && S.view3d ? al : "Авто (запас — на чёткость)", "200% (суперсэмплинг)", "150%", "125%", "100% (родное)", "85%", "75%", "67% — «Качество»", "58% — «Баланс»", "50% — «Производительность»"};
    const float rv[] = {0, 2, 1.5f, 1.25f, 1, .85f, .75f, .67f, .58f, .5f}; const int n = 10; int cur = 4;
    for (int i = 0; i < n; i++) if (std::fabs(S.viewScale - rv[i]) < .01f) cur = i;
    lbl("Масштаб рендера"); if (ImGui::Combo("##vsc", &cur, rs, n)) S.viewScale = rv[cur];
    ui::tooltip("Больше 100% — суперсэмплинг: 3D считается в большем разрешении и сводится к экрану — чище края и мелкие детали, но тяжелее "
                "(не больше 4K по числу пикселей: в 1440p до ~150%). Меньше 100% — быстрее: временной апскейл (TAAU) собирает полное разрешение из нескольких кадров, "
                "как DLSS/FSR в режимах «Качество» (67%), «Баланс» (58%), «Производительность» (50%).\n"
                "«Авто» (по умолчанию) поднимает масштаб выше 100%, пока видеокарта успевает к 60 кадрам в секунду: весь её запас уходит на чёткость, до 200%. "
                "Ниже 100% «Авто» не опускается"); }
  { const char* dm[] = {"Обычный", "Без освещения", "Нормали", "Только освещение", "Затенение (AO)", "Непрямой свет (GI)", "Виртуальные тени (уровни)", "Кластеры (цвета)"};
    lbl("Режим отображения"); ImGui::Combo("##dbg", &S.debugMode, dm, 8);
    ui::tooltip("Что показывает вьюпорт: готовую картинку или отдельные составляющие (для настройки света и проверки сцены)"); }
  ImGui::Checkbox("Сетка", &S.showGrid); ImGui::SameLine(170 * s); ImGui::Checkbox("Значки и формы", &S.showGizmos);
  ImGui::Checkbox("Статистика кадра", &S.showStats); ImGui::SameLine(170 * s); ImGui::Checkbox("Реалтайм", &S.realtime);
  ui::tooltip("Выключено — вьюпорт рисуется по вводу (и 4 раза в секунду), а не каждый кадр: меньше нагрузка, когда вы ничего не делаете");
  ImGui::Checkbox("Счётчик полигонов", &S.showPolys);
  ui::tooltip("В правом нижнем углу вьюпорта и окна игры: сколько полигонов (треугольников) нарисовано в кадре — после отсечения невидимого и LOD,\nи сколько их во всей сцене при полной детализации");
  ImGui::Spacing();
  // ---- окружение сцены ----
  if (ImGui::CollapsingHeader("Окружение и солнце сцены", ImGuiTreeNodeFlags_DefaultOpen)) {
    if (we) { ImGui::TextWrapped("В сцене есть WorldEnvironment «%s» — он определяет небо, тонмаппинг и эффекты.", we->name.c_str()); if (ImGui::Button("Выбрать и настроить в инспекторе", {-1, 0})) select(we); }
    else { ImGui::TextWrapped("В сцене нет WorldEnvironment: во вьюпорте показывается окружение предпросмотра (ниже)."); if (ImGui::Button("Добавить WorldEnvironment в сцену", {-1, 0}) && root()) { Node* n = addNode("WorldEnvironment", root()); if (n) n->name = "Окружение"; } }
    if (sun) { if (ImGui::Button("Выбрать солнце сцены", {-1, 0})) select(sun); }
    else if (ImGui::Button("Добавить солнце в сцену", {-1, 0}) && root()) { Node* n = addNode("DirectionalLight3D", root()); if (n) { n->name = "Солнце"; n->set("rotation", Var::Vec3({-(P.sunAlt) * PI / 180, P.sunAz * PI / 180, 0})); } }
  }
  // ---- окружение предпросмотра (если в сцене нет своего) ----
  if (ImGui::CollapsingHeader("Окружение предпросмотра", we ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) {
    if (we) ImGui::TextDisabled("Отключено: в сцене есть WorldEnvironment.");
    ImGui::BeginDisabled(we != nullptr);
    lbl("Включено"); ImGui::Checkbox("##penv", &S.previewEnv);
    const char* sky[] = {"Физическое небо", "Процедурное небо", "Цвет"}; lbl("Фон"); ImGui::Combo("##sky", &P.sky, sky, 3);
    const char* tm[] = {"Линейный", "Reinhard", "Filmic", "ACES", "AgX", "AgX сочный", "PBR Neutral"}; lbl("Тонмаппинг"); ImGui::Combo("##tm", &P.tonemap, tm, 7);
    lbl("Экспозиция"); ImGui::SliderFloat("##ex", &P.exposure, .1f, 4, "%.2f");
    lbl("Белая точка"); ImGui::SliderFloat("##wh", &P.white, 1, 16, "%.1f");
    { const char* rm[] = {"Выключена", "Тени", "Всё"}; lbl("Трассировка лучей"); ImGui::Combo("##rt", &P.rt, rm, 3);
      ui::tooltip("Аппаратные лучи: тени — точные мягкие тени солнца и ламп; всё — ещё отражения и непрямой свет с AO (как Lumen в UE5)"); }
    ImGui::Checkbox("Автоэкспозиция", &P.autoExposure); ImGui::SameLine(170 * s); ImGui::Checkbox("Свечение (glow)", &P.glow);
    ImGui::Checkbox("SSAO", &P.ssao); ImGui::SameLine(170 * s); ImGui::Checkbox("Отражения SSR", &P.ssr);
    ImGui::Checkbox("Туман", &P.fog); ImGui::SameLine(170 * s); ImGui::Checkbox("Лучи света", &P.volumetric); ui::tooltip("Объёмный туман: видимые лучи солнца и ламп, тени прорезают дымку");
    ImGui::Checkbox("Облака", &P.clouds); ui::tooltip("Объёмные облака на небе: плывут по ветру, отбрасывают тени");
    ImGui::SameLine(170 * s); ImGui::Checkbox("Непрямой свет", &P.ssil); ui::tooltip("Отсветы от освещённых поверхностей на соседние (SSGI)");
    if (P.fog) { lbl("Плотность тумана"); ImGui::SliderFloat("##fd", &P.fogDensity, .0005f, .1f, "%.4f", ImGuiSliderFlags_Logarithmic); }
    if (ImGui::Button("Сбросить предпросмотр", {-1, 0})) { bool a = S.previewSun, b = S.previewEnv; P = world::Preview(); S.previewSun = a; S.previewEnv = b; }
    ImGui::EndDisabled();
  }
  if (ImGui::CollapsingHeader("Солнце предпросмотра", sun ? 0 : ImGuiTreeNodeFlags_DefaultOpen)) {
    if (sun) ImGui::TextDisabled("Отключено: в сцене есть своё солнце.");
    ImGui::BeginDisabled(sun != nullptr);
    lbl("Включено"); ImGui::Checkbox("##psun", &S.previewSun);
    lbl("Высота"); ImGui::SliderFloat("##alt", &P.sunAlt, -10, 90, "%.0f°");
    lbl("Азимут"); ImGui::SliderFloat("##az", &P.sunAz, 0, 360, "%.0f°");
    lbl("Энергия"); ImGui::SliderFloat("##en", &P.sunEnergy, 0, 8, "%.2f");
    lbl("Цвет"); ImGui::ColorEdit3("##sc", &P.sunColor.x, ImGuiColorEditFlags_NoInputs);
    lbl("Тени"); ImGui::Checkbox("##sh", &P.sunShadows);
    lbl("Дальность теней"); ImGui::SliderFloat("##sd", &P.shadowDist, 10, 500, "%.0f м", ImGuiSliderFlags_Logarithmic);
    ImGui::EndDisabled();
  }
  // ---- видеокарта ----
  if (ImGui::CollapsingHeader("Видеокарта и конвейер")) {
    ImGui::TextWrapped("%s", gpu::deviceName.c_str());
    ImGui::Text("Vulkan 1.3, bindless, отложенный рендер"); ImGui::Text("Трассировка лучей: %s", !rnd::rtAvailable() ? "нет" : rnd::rtSoftwareActive() ? "программная (без RT-ядер)" : "аппаратная");
    { rnd::Stats st = rnd::lastStats(); if (st.rtMode) ImGui::Text("Экземпляров в TLAS: %d, сеток (BLAS): %d", st.rtInstances, st.rtBlas); }
    ImGui::Text("Проверка кластеров: %s", gpu::multiDraw ? "на видеокарте (косвенные команды)" : "нет (нет multiDrawIndirect) — рисуются все выбранные");
    { static bool cg = true; if (ImGui::Checkbox("Проверка кластеров видеокартой", &cg)) rnd::setClusterGPU(cg);
      ui::tooltip("Кластерная геометрия (скалы, крупные модели): кластеры, закрытые другими, отбрасывает видеокарта — по глубине прошлого кадра,\nзатем отброшенные перепроверяются по глубине этого. Выключите для сравнения: рисуются все кластеры, выбранные по детализации"); }
    if (rnd::lastStats().rtMode >= 2) ImGui::TextWrapped("Конвейер: кластеры и G-буфер → иерархическая глубина → TLAS сцены → непрямой свет и AO лучами (сначала по экрану, затем по сцене) → отражения лучами → свет с тенями лучами → небо и облака → TAA → свечение → тонмаппинг.");
    else ImGui::TextWrapped("Конвейер: кластеры и G-буфер → иерархическая глубина → виртуальные и каскадные тени → свет и объёмный GI → SSAO → SSR → небо и облака → TAA → свечение → тонмаппинг.");
  }
}
// то же в выпадающем окне верхней строки: ширина постоянная, длинное содержимое прокручивается
void renderPopupBody() {
  float s = ui::scale(); static float contentH = 560;
  float maxH = ImGui::GetMainViewport()->WorkSize.y * .8f, h = std::min(contentH * s, maxH);
  ImGui::BeginChild("##renderpop", {520 * s, h}, ImGuiChildFlags_NavFlattened);   // «плоская» навигация: Escape сразу закрывает окно, а не выходит из прокрутки
  renderPanel();
  contentH = (ImGui::GetCursorPosY() + ImGui::GetStyle().WindowPadding.y) / s;
  ImGui::EndChild();
  ImGui::Separator();
  if (ImGui::Selectable("Открыть как панель «Рендер» (закрепить сбоку)")) openPanel("###render");
}

// ---------------- Поиск по проекту ----------------
struct Hit { std::string file; int line; std::string text; };
static std::vector<Hit> s_hits; static char s_q[160] = ""; static bool s_case = false, s_onlyLua = false; static std::string s_lastQ;
static void runSearch() {
  s_hits.clear(); std::string q = s_q; s_lastQ = q; if (q.empty()) return;
  for (auto& f : projectFiles(s_onlyLua ? ".lua" : ".lua,.tscn,.quanta,.txt,.md,.json,.cfg")) {
    std::string txt; if (!fs::readText(project::abs(f), txt)) continue;
    std::stringstream ss(txt); std::string line; int n = 0;
    while (std::getline(ss, line)) { n++; bool m = s_case ? line.find(q) != std::string::npos : low(line).find(low(q)) != std::string::npos;
      if (m) { if (line.size() > 200) line = line.substr(0, 200) + "…"; size_t a = line.find_first_not_of(" \t"); s_hits.push_back({f, n, a == std::string::npos ? line : line.substr(a)}); if (s_hits.size() > 2000) return; } }
  }
}
void searchPanel() {
  float s = ui::scale(); static bool focus = true;
  if (focus) { ImGui::SetKeyboardFocusHere(); focus = false; }
  ImGui::SetNextItemWidth(-200 * s);
  bool go = ImGui::InputTextWithHint("##sq", "Найти в файлах проекта…", s_q, sizeof s_q, ImGuiInputTextFlags_EnterReturnsTrue);
  ImGui::SameLine(); go |= ImGui::Button("Найти"); ImGui::SameLine(); ImGui::Checkbox("Аа", &s_case); ui::tooltip("Учитывать регистр");
  ImGui::SameLine(); ImGui::Checkbox(".lua", &s_onlyLua); ui::tooltip("Только скрипты");
  if (go) runSearch();
  if (!s_lastQ.empty()) ImGui::TextDisabled("«%s»: совпадений %d", s_lastQ.c_str(), (int)s_hits.size());
  ImGui::BeginChild("##sr");
  std::string curF;
  for (size_t i = 0; i < s_hits.size(); i++) {
    auto& h = s_hits[i];
    if (h.file != curF) { curF = h.file; ImGui::Spacing(); ui::image(fileIcon(h.file)); ImGui::SameLine(); ImGui::PushFont(ui::fontBold); ImGui::TextUnformatted(h.file.c_str()); ImGui::PopFont(); }
    ImGui::PushID((int)i); char b[32]; snprintf(b, sizeof b, "%5d", h.line);
    ImGui::PushFont(ui::fontMono); ImGui::TextColored(ui::v4(ui::col::textDim), "%s", b); ImGui::SameLine(); ImGui::PopFont();
    if (ImGui::Selectable(h.text.c_str())) { if (fs::ext(h.file) == ".lua") openScript(h.file, h.line); else if (fs::ext(h.file) == ".tscn") openScene(h.file); }
    ImGui::PopID();
  }
  ImGui::EndChild();
}

// ---------------- Задачи (TODO / FIXME в скриптах) ----------------
void todoPanel() {
  static std::vector<Hit> items; static double last = -100; static uint64_t gen = ~0ull;
  if (ImGui::Button("Обновить") || S.time - last > 5 || gen != S.fsGen) {
    last = S.time; gen = S.fsGen; items.clear();
    for (auto& f : projectFiles(".lua")) { std::string txt; if (!fs::readText(project::abs(f), txt)) continue; std::stringstream ss(txt); std::string line; int n = 0;
      while (std::getline(ss, line)) { n++; size_t c = line.find("--"); if (c == std::string::npos) continue; std::string cm = line.substr(c + 2);
        for (const char* tag : {"TODO", "FIXME", "HACK", "NOTE", "СДЕЛАТЬ"}) { size_t p = cm.find(tag); if (p != std::string::npos) { size_t a = cm.find_first_not_of(" :\t", p + strlen(tag)); items.push_back({f, n, std::string(tag) + "|" + (a == std::string::npos ? "" : cm.substr(a))}); break; } } } }
  }
  ImGui::SameLine(); ImGui::TextDisabled("Пометки в комментариях скриптов: -- TODO, -- FIXME, -- HACK, -- NOTE");
  if (items.empty()) { ImGui::Spacing(); ImGui::TextDisabled("Задач нет. Напишите в скрипте, например:  -- TODO: добавить звук прыжка"); return; }
  if (ImGui::BeginTable("##todo", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerV)) {
    ImGui::TableSetupColumn("Метка", ImGuiTableColumnFlags_WidthFixed, 70 * ui::scale()); ImGui::TableSetupColumn("Текст"); ImGui::TableSetupColumn("Файл", ImGuiTableColumnFlags_WidthFixed, 200 * ui::scale());
    ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableHeadersRow();
    for (size_t i = 0; i < items.size(); i++) { auto& it = items[i]; size_t bar = it.text.find('|'); std::string tag = it.text.substr(0, bar), body = it.text.substr(bar + 1);
      ImGui::TableNextRow(); ImGui::TableNextColumn();
      ImU32 c = tag == "FIXME" ? IM_COL32(255, 110, 110, 255) : tag == "HACK" ? IM_COL32(255, 180, 80, 255) : tag == "NOTE" ? ui::col::textDim : ui::col::accent;
      ImGui::TextColored(ui::v4(c), "%s", tag.c_str()); ImGui::TableNextColumn(); ImGui::PushID((int)i);
      if (ImGui::Selectable(body.empty() ? "(без текста)" : body.c_str(), false, ImGuiSelectableFlags_SpanAllColumns)) openScript(it.file, it.line);
      ImGui::PopID(); ImGui::TableNextColumn(); ImGui::TextDisabled("%s:%d", it.file.c_str(), it.line); }
    ImGui::EndTable();
  }
}

// ---------------- Статистика сцены и проекта ----------------
void statsPanel() {
  Node* r = root(); std::map<std::string, int> byType; int scripts = 0, inst = 0, depth = 0, hidden = 0;
  std::function<void(Node*, int)> rec = [&](Node* n, int d) { byType[n->type]++; depth = std::max(depth, d); if (!n->script.empty()) scripts++; if (!n->instance.empty()) inst++;
    if ((n->spatial() || n->is("Control")) && !n->b("visible")) hidden++; for (auto& c : n->children) rec(c.get(), d + 1); };
  if (r) rec(r, 1);
  sectionHeader("Текущая сцена", "PackedScene");
  ImGui::Text("Объектов: %d   Глубина: %d   Со скриптом: %d   Экземпляров: %d   Скрытых: %d", nodeCount(r), depth, scripts, inst, hidden);
  std::vector<std::pair<int, std::string>> v; for (auto& kv : byType) v.push_back({kv.second, kv.first}); std::sort(v.rbegin(), v.rend());
  int mx = v.empty() ? 1 : v[0].first;
  for (auto& x : v) { ui::image(classIcon(x.second)); ImGui::SameLine(); ImGui::Text("%-22s", x.second.c_str()); ImGui::SameLine(200 * ui::scale());
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ui::v4(ui::col::accent2)); ImGui::ProgressBar((float)x.first / mx, {-1, 0}, std::to_string(x.first).c_str()); ImGui::PopStyleColor(); }
  ImGui::Spacing(); sectionHeader("Проект", "Filesystem");
  static int cnt[7]; static double last = -100; static uint64_t gen = ~0ull;
  if (S.time - last > 3 || gen != S.fsGen) { last = S.time; gen = S.fsGen; std::fill(cnt, cnt + 7, 0); for (auto& f : projectFiles("")) cnt[fileKind(f)]++; }
  const char* nm[] = {"", "Сцены", "Скрипты", "Модели", "Текстуры", "Аудио", "Прочее"};
  for (int i = 1; i < 7; i++) { ImGui::Text("%s: %d", nm[i], cnt[i]); if (i % 3) ImGui::SameLine(i % 3 * 150 * ui::scale()); }
}

// ---------------- отрисовка панелей (вызывается из frame) ----------------
void drawExtraPanels() {
  if (S.frameHist.size() >= 240) S.frameHist.erase(S.frameHist.begin());
  S.frameHist.push_back(S.dt * 1000);
  void (*fns[])() = {assetsPanel, profilerPanel, consolePanel, renderPanel, searchPanel, todoPanel, statsPanel, checkerPanel, partsPanel, animPanel};
  auto& P = panels();
  { static uint64_t lastSel = 0; Node* sn = S.remote ? nullptr : selected(); uint64_t id = sn ? sn->id : 0;   // выбрали AnimationPlayer — открыть панель «Анимация»
    if (id != lastSel) { lastSel = id; if (sn && sn->type == "AnimationPlayer") for (auto& p : P) if (!strcmp(p.id, "###anim")) focusPanel(p); } }
  for (size_t i = 0; i < P.size(); i++) {
    if (!*P[i].open) continue; std::string name = std::string(P[i].title) + P[i].id;
    // новая панель в старой раскладке (editor_layout.ini без неё) — во вкладки рядом с «Журналом», а не отдельным окном
    if (ImGuiWindow* j = ImGui::FindWindowByName("Журнал###out")) if (j->DockId && !ImGui::FindWindowSettingsByID(ImHashStr(name.c_str()))) ImGui::SetNextWindowDockID(j->DockId, ImGuiCond_FirstUseEver);
    if (ImGui::Begin(name.c_str(), P[i].open)) fns[i](); ImGui::End();
  }
  if (!s_focusPanel.empty()) {   // окно могло ещё не появиться (открыли в этом кадре) — подождать пару кадров
    static int tries = 0; if (ImGui::FindWindowByName(s_focusPanel.c_str()) || ++tries > 3) { ImGui::SetWindowFocus(s_focusPanel.c_str());
      if (ImGuiWindow* w = ImGui::FindWindowByName(s_focusPanel.c_str())) if (w->DockNode && w->DockNode->TabBar) w->DockNode->TabBar->NextSelectedTabId = w->TabId;   // вкладка в доке
      s_focusPanel.clear(); tries = 0; } }
}
// меню панелей: «Вид → Панели» и кнопка «Панели» слева. Без галочки — панели, которые всегда на месте (щелчок — показать),
// с галочкой — те, что можно скрыть
static void panelItem(const char* id, const char* label, const char* key = nullptr) {
  for (auto& p : panels()) if (!strcmp(p.id, id)) { if (ImGui::MenuItem(label, key, *p.open)) togglePanel(p); return; }
}
void panelsMenu() {
  panelItem("###parts", "Части (из чего собрать игру)");
  panelItem("###anim", "Анимация (ключевые кадры)");
  if (ImGui::MenuItem("Иерархия")) s_focusPanel = "###scene";
  if (ImGui::MenuItem("Свойства")) s_focusPanel = "###insp";
  if (ImGui::MenuItem("Проект (файлы)")) s_focusPanel = "###fs";
  if (ImGui::MenuItem("Журнал")) s_focusPanel = "###out";
  ImGui::Separator();
  if (ImGui::MenuItem("События (сигналы, группы)", nullptr, S.pNode)) toggleDock(S.pNode, "###node");
  if (ImGui::MenuItem("История правок", nullptr, S.pHistory)) toggleDock(S.pHistory, "###hist");
  if (ImGui::MenuItem("Отладчик", nullptr, S.pDebugger)) toggleDock(S.pDebugger, "###dbg");
  panelItem("###console", "Консоль Lua", "Ctrl+`");
  panelItem("###prof", "Профайлер");
  ImGui::Separator();
  panelItem("###assets", "Ассеты (плитки с миниатюрами)");
  panelItem("###search", "Поиск по проекту", "Ctrl+Shift+F");
  panelItem("###render", "Рендер и предпросмотр");
  panelItem("###stats", "Статистика сцены");
  panelItem("###todo", "Задачи (TODO в скриптах)");
  panelItem("###check", "Проверка сцены");
}
// открытые панели в editor_state.cfg проекта: «node,console,…» (id без ###)
std::string openPanelsList() {
  std::string r = "v8"; auto add = [&](bool f, const char* id) { if (!f) return; if (!r.empty()) r += ","; r += id + 3; };   // v8 — список знает о панели «Части»
  add(S.pNode, "###node"); add(S.pHistory, "###hist"); add(S.pDebugger, "###dbg");
  for (auto& p : panels()) add(*p.open, p.id);
  return r;
}
void setOpenPanels(const std::string& list) {
  std::string l = "," + list + ","; auto has = [&](const char* id) { return l.find(std::string(",") + (id + 3) + ",") != std::string::npos; };
  S.pNode = has("###node"); S.pHistory = has("###hist"); S.pDebugger = has("###dbg");
  bool v8 = l.find(",v8,") != std::string::npos;
  for (auto& p : panels()) *p.open = has(p.id) || (!v8 && !strcmp(p.id, "###parts"));   // проекты 0.7 — «Части» открыты
}
// проверка без окна: выполнить команду палитры по имени (--cmds "Вырезать объекты;Вставить объекты")
bool runCommand(const std::string& name) {
  for (auto& c : cmds()) if (c.name == name) { if (c.on && !c.on()) { logf("команда недоступна: %s", name.c_str()); return false; } c.fn(); logf("команда: %s", name.c_str()); return true; }
  logf("нет команды: %s", name.c_str()); return false;
}
void testConsole(const std::string& code) {
  std::string out; S.console.push_back({0, code}); bool ok = lapi::exec(S.game.get(), code, nullptr, out); S.console.push_back({ok ? 1 : 2, out}); openPanel("###console");
}
void openPanel(const char* id) {
  if (!strcmp(id, "palette")) { S.winPalette = true; return; } for (auto& p : panels()) if (!strcmp(p.id, id)) focusPanel(p); }
}
