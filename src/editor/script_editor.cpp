// Редактор скриптов Lua: вкладки, подсветка (своя палитра), автодополнение по API, проверка синтаксиса, поиск,
// список функций, прикрепление скрипта к объекту (шаблоны), справка по API
#include "ed.h"
#include <TextEditor.h>
#include <imgui_internal.h>
#include <algorithm>
#include <regex>
#include <sstream>
#include <set>
#include <map>
#include <cstring>

namespace ed {
// ---------------- шаблоны ----------------
std::string scriptTemplate(const std::string& type, bool empty) {
  if (empty) return "-- " + type + "\n\nfunction _ready()\nend\n";
  if (type == "CharacterBody3D") return
    "-- Персонаж: ходьба (WASD или стрелки), прыжок (пробел), гравитация.\n"
    "-- Клавиши действий настраиваются в «Проект → Настройки проекта → Карта ввода».\n"
    "export {\n  speed = 5.0,\n  jump_velocity = 4.5,\n}\n\n"
    "function _physics_process(dt)\n"
    "  -- гравитация, пока персонаж в воздухе\n"
    "  if not is_on_floor() then\n    velocity = velocity + Physics.gravity * dt\n  end\n"
    "  -- прыжок\n"
    "  if Input.is_action_just_pressed(\"jump\") and is_on_floor() then\n    velocity.y = jump_velocity\n  end\n"
    "  -- направление движения в осях персонажа\n"
    "  local input = Input.get_vector(\"move_left\", \"move_right\", \"move_forward\", \"move_back\")\n"
    "  local dir = basis.x * input.x + basis.z * input.y\n"
    "  if dir:length() > 0.01 then\n    dir = dir:normalized()\n    velocity.x = dir.x * speed\n    velocity.z = dir.z * speed\n"
    "  else\n    velocity.x = move_toward(velocity.x, 0, speed)\n    velocity.z = move_toward(velocity.z, 0, speed)\n  end\n"
    "  move_and_slide()\nend\n";
  std::string h = "-- Скрипт объекта " + type + ". Свойства объекта доступны по имени";
  if (classdb::isA(type, "Node3D")) h += " (position, rotation, scale, visible…)";
  else if (classdb::isA(type, "Control")) h += " (position, size, visible, text…)";
  h += ".\n-- Справка по API — F1.\n\n";
  h += "-- переменные, которые видны и меняются в инспекторе\nexport {\n  speed = 1.0,\n}\n\n";
  h += "-- объект и его дети появились в сцене\nfunction _ready()\nend\n\n";
  h += "-- каждый кадр; dt — время кадра в секундах\nfunction _process(dt)\n";
  if (classdb::isA(type, "Node3D")) h += "  -- например, вращение: rotate_y(speed * dt)\n";
  h += "end\n";
  return h;
}

static bool s_focusCode = false;   // перевести фокус в код (после открытия скрипта или вставки кирпичика)
// ---------------- язык и палитра ----------------
static TextEditor::LanguageDefinition s_lua; static bool s_luaInit = false;
static std::vector<std::pair<std::string, std::string>> s_api;   // имя → описание (для автодополнения)
static const TextEditor::LanguageDefinition& luaDef() {
  if (s_luaInit) return s_lua; s_luaInit = true;
  s_lua = TextEditor::LanguageDefinition::Lua(); s_lua.mName = "Lua (Quanta)";
  std::set<std::string> seen;
  auto add = [&](const std::string& n, const std::string& d) { if (n.empty() || seen.count(n)) return; seen.insert(n); TextEditor::Identifier id; id.mDeclaration = d; s_lua.mIdentifiers[n] = id; s_api.push_back({n, d}); };
  for (auto& c : lapi::docs()) {
    add(c.name, c.desc);
    for (auto& m : c.methods) { std::string n = m.name; size_t p = n.find_last_of(".:"); if (p != std::string::npos) n = n.substr(p + 1); add(n, m.sig + "\n" + m.desc); }
  }
  for (const ClassDef* c : classdb::all()) { add(c->name, c->desc); for (auto& p : c->props) add(p.name, c->name + "." + p.name + " — " + p.label); for (auto& sg : c->signals) add(sg.substr(0, sg.find('(')), "сигнал " + c->name + "." + sg); }
  for (const char* cb : {"_ready", "_process", "_physics_process", "_input", "_exit_tree", "self"}) add(cb, "функция обратного вызова движка");
  for (const char* kw : {"local", "function", "end", "if", "then", "else", "elseif", "for", "while", "do", "return", "and", "or", "not", "nil", "true", "false", "repeat", "until", "break", "in"}) s_api.push_back({kw, "ключевое слово"});
  return s_lua;
}
static const TextEditor::Palette& palette() {
  static TextEditor::Palette p = {{
    // своя палитра Quanta: фиолетовые ключевые слова, бирюзовое API движка, зелёные строки, оранжевые числа
    0xd6e2f0ff, 0xc792ffff, 0xffb86bff, 0x7ee2a8ff, 0x7ee2a8ff, 0x9fb3ccff, 0xff8fb8ff, 0xd6e2f0ff, 0x45d3f2ff, 0xffd25eff,
    0x6d7f99ff, 0x6d7f99ff, 0x121a27ff, 0xffffffff, 0x2f5d8aa0, 0xff505060, 0x90909090, 0xff404040, 0x5a6c88ff, 0x45d3f20c, 0xffffff06, 0x45d3f222 }};
  return p;
}

// ---------------- вкладки ----------------
static ScriptTab* curScript() { return S.curScript >= 0 && S.curScript < (int)S.scripts.size() ? S.scripts[S.curScript].get() : nullptr; }
static void loadInto(ScriptTab* t) {
  std::string text; fs::readText(project::abs(t->path), text);
  auto cur = t->te->GetCursorPosition(); t->te->SetText(text); t->saved = text; t->isDirty = false; t->conflict = false; t->mtime = fs::mtime(project::abs(t->path)); t->checked.clear(); t->editT = S.time - 1;
  if (cur.mLine < t->te->GetTotalLines()) t->te->SetCursorPosition(cur);
}
void openScript(const std::string& res, int line) {
  int idx = -1; for (size_t i = 0; i < S.scripts.size(); i++) if (S.scripts[i]->path == res) idx = (int)i;
  if (idx < 0) {
    if (!fs::exists(project::abs(res))) { notice("Файл не найден: " + res); return; }
    auto t = std::make_unique<ScriptTab>(); t->path = res; t->te = std::make_unique<TextEditor>();
    t->te->SetPalette(palette()); t->te->SetTabSize(2); t->te->SetShowWhitespaces(false);
    if (fs::ext(res) == ".lua") t->te->SetLanguageDefinition(luaDef()); else t->te->SetColorizerEnable(false);
    t->te->SetImGuiChildIgnored(true);
    loadInto(t.get()); S.scripts.push_back(std::move(t)); idx = (int)S.scripts.size() - 1;
  }
  S.curScript = idx; S.ws = 2; s_focusCode = true;
  if (line > 0) { ScriptTab* t = S.scripts[idx].get(); t->te->SetCursorPosition(std::max(0, line - 1), 0); t->te->SelectWordUnderCursor(); t->te->ClearSelections(); }
}
bool scriptsDirty() { for (auto& t : S.scripts) if (t->dirty()) return true; return false; }
static bool saveOne(ScriptTab* t) {
  std::string text = t->te->GetText();
  if (!fs::writeText(project::abs(t->path), text)) { notice("Не удалось сохранить " + t->path); return false; }
  t->saved = text; t->isDirty = false; t->conflict = false; t->mtime = fs::mtime(project::abs(t->path)); S.scriptInfo.erase(t->path); logf("Сохранено: %s", t->path.c_str()); return true;
}
void saveScripts() { for (auto& t : S.scripts) if (t->dirty()) saveOne(t.get()); }
static void closeScript(int i, bool force = false) {
  if (i < 0 || i >= (int)S.scripts.size()) return; ScriptTab* t = S.scripts[i].get();
  if (!force && t->dirty()) { ask("Сохранить изменения?", "Сохранить изменения в " + t->path + " перед закрытием?", {"Сохранить", "Не сохранять", "Отмена"}, [t](int b) {
      int k = -1; for (size_t j = 0; j < S.scripts.size(); j++) if (S.scripts[j].get() == t) k = (int)j; if (k < 0 || b == 2) return; if (b == 0) saveOne(t); closeScript(k, true); }); return; }
  S.scripts.erase(S.scripts.begin() + i); S.curScript = std::min(S.curScript, (int)S.scripts.size() - 1);
}

// ---------------- сведения о скрипте (экспорт) ----------------
const ScriptInfo& scriptInfo(const std::string& res) {
  ScriptInfo& si = S.scriptInfo[res]; int64_t mt = fs::mtime(project::abs(res));
  if (si.mt != mt) { si.mt = mt; si.ex.clear(); si.err.clear(); std::string code; if (fs::readText(project::abs(res), code)) lapi::scriptExports(code, res, si.ex, &si.err); else si.err = "файл не найден"; }
  return si;
}

// ---------------- прикрепление скрипта ----------------
static uint64_t s_asNode = 0; static bool s_asOpen = false; static std::string s_asPath; static int s_asTmpl = 0;
static std::string snake(const std::string& s) {
  std::string r; for (size_t i = 0; i < s.size(); i++) { unsigned char c = s[i]; if (c < 128) { if (isalnum(c)) { if (isupper(c) && i && islower((unsigned char)s[i - 1])) r += '_'; r += (char)tolower(c); } else if (!r.empty() && r.back() != '_') r += '_'; } }
  while (!r.empty() && r.back() == '_') r.pop_back(); return r.empty() ? "script" : r;
}
void attachScriptDialog(Node* n) {
  if (!n) return; s_asNode = n->id; s_asOpen = true; s_asTmpl = n->type == "CharacterBody3D" ? 2 : 0;
  std::string dir = S.fsDir; if (SceneTab* t = tab()) if (!t->path.empty()) dir = t->path.substr(0, t->path.rfind('/') + 1);
  std::string base = snake(n->name); if (base == "script" || base.size() < 2) base = snake(n->type);
  s_asPath = dir + base + ".lua";
}
static void attachDialog() {
  if (s_asOpen) { ImGui::OpenPopup("###attach"); s_asOpen = false; }
  float s = ui::scale(); ImGui::SetNextWindowSize({560 * s, 0}); ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
  if (!ImGui::BeginPopupModal("Прикрепить скрипт к объекту###attach", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
  Node* n = findId(s_asNode); if (!n) { ImGui::CloseCurrentPopup(); ImGui::EndPopup(); return; }
  if (ImGui::BeginTable("a", 2)) {
    ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, 130 * s); ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthFixed, 390 * s);
    auto row = [](const char* k) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%s", k); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); };
    row("Язык"); ImGui::BeginDisabled(); int l = 0; const char* langs[] = {"Lua 5.4"}; ImGui::Combo("##l", &l, langs, 1); ImGui::EndDisabled();
    row("Объект"); ui::image(classIcon(n->type)); ImGui::SameLine(); ImGui::Text("%s (%s)", n->name.c_str(), n->type.c_str());
    row("Шаблон"); { std::vector<const char*> t = {"По умолчанию", "Пустой"}; if (n->type == "CharacterBody3D") t.push_back("Движение персонажа"); s_asTmpl = std::min(s_asTmpl, (int)t.size() - 1); ImGui::Combo("##t", &s_asTmpl, t.data(), (int)t.size()); }
    row("Путь"); ImGui::SetNextItemWidth(-30 * s); ImGui::InputText("##p", &s_asPath); ImGui::SameLine(); if (toolButton("pick", "Load", "Выбрать существующий скрипт")) ImGui::OpenPopup("pick_s"); quickPick("pick_s", ".lua", s_asPath);
    ImGui::EndTable();
  }
  bool exists = fs::exists(project::abs(s_asPath)); bool valid = s_asPath.rfind("res://", 0) == 0 && fs::ext(s_asPath) == ".lua";
  if (!valid) ImGui::TextColored({1, .5f, .5f, 1}, "Путь должен начинаться с res:// и заканчиваться на .lua");
  else if (exists) ImGui::TextColored({1, .85f, .45f, 1}, "Файл уже есть — он будет прикреплён к объекту.");
  else ImGui::TextColored({.5f, 1, .6f, 1}, "Будет создан новый файл скрипта.");
  ImGui::Spacing(); float bw = 120 * s; ImGui::SetCursorPosX(ImGui::GetWindowWidth() - bw * 2 - 20 * s);
  ImGui::BeginDisabled(!valid);
  if (ImGui::Button(exists ? "Прикрепить" : "Создать", {bw, 0})) {
    if (!exists) { std::string code = s_asTmpl == 2 ? scriptTemplate("CharacterBody3D", false) : scriptTemplate(n->type, s_asTmpl == 1);
      fs::mkdirs(fs::parent(project::abs(s_asPath))); fs::writeText(project::abs(s_asPath), code); S.fsGen++; }
    n->script = s_asPath; n->scriptVars.clear(); changed("Прикреплён скрипт"); ImGui::CloseCurrentPopup(); openScript(s_asPath);
  }
  ImGui::EndDisabled(); ImGui::SameLine(); if (ImGui::Button("Отмена", {bw, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
  ImGui::EndPopup();
}

// ---------------- поиск, переход, комментарии ----------------
static bool s_find = false, s_findFocus = false, s_goto = false; static std::string s_findText, s_replText; static bool s_matchCase = false; static int s_gotoLine = 1;
static int charIndex(const std::string& line, int column, int tab) { int col = 0; for (int i = 0; i < (int)line.size();) { if (col >= column) return i; unsigned char c = line[i]; if (c == '\t') col = (col / tab + 1) * tab; else col++;
    int len = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; i += len; } return (int)line.size(); }
static int columnOf(const std::string& line, int idx, int tab) { int col = 0; for (int i = 0; i < idx && i < (int)line.size();) { unsigned char c = line[i]; if (c == '\t') col = (col / tab + 1) * tab; else col++; int len = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; i += len; } return col; }
static bool findNext(ScriptTab* t, bool back) {
  if (s_findText.empty()) return false;
  auto lines = t->te->GetTextLines(); auto cur = t->te->GetCursorPosition(); int n = (int)lines.size();
  auto low = [](std::string x) { for (auto& c : x) c = (char)tolower((unsigned char)c); return x; };
  std::string needle = s_matchCase ? s_findText : low(s_findText);
  int startLine = cur.mLine; int startIdx = charIndex(lines[startLine], cur.mColumn, 2);
  for (int k = 0; k <= n; k++) {
    int li = back ? ((startLine - k) % n + n) % n : (startLine + k) % n; std::string L = s_matchCase ? lines[li] : low(lines[li]);
    size_t p;
    if (!back) p = L.find(needle, k == 0 ? (size_t)startIdx : 0);
    else { size_t lim = k == 0 ? (size_t)std::max(0, startIdx - (int)needle.size() - 1) : std::string::npos; p = startIdx == 0 && k == 0 ? std::string::npos : L.rfind(needle, lim); }
    if (p != std::string::npos) { int c0 = columnOf(lines[li], (int)p, 2), c1 = columnOf(lines[li], (int)(p + needle.size()), 2);
      t->te->SetSelection(TextEditor::Coordinates(li, c0), TextEditor::Coordinates(li, c1)); t->te->SetCursorPosition(TextEditor::Coordinates(li, c1)); t->te->SetSelection(TextEditor::Coordinates(li, c0), TextEditor::Coordinates(li, c1)); return true; }
  }
  return false;
}
static int replaceAll(ScriptTab* t) {
  if (s_findText.empty()) return 0; std::string text = t->te->GetText(); int n = 0; size_t p = 0;
  while ((p = text.find(s_findText, p)) != std::string::npos) { text.replace(p, s_findText.size(), s_replText); p += s_replText.size(); n++; }
  if (n) { t->te->SelectAll(); t->te->InsertText(text); t->isDirty = text != t->saved; t->editT = S.time; }
  return n;
}
static void toggleComment(ScriptTab* t) {
  auto a = t->te->GetSelectionStart(), b = t->te->GetSelectionEnd(); auto cur = t->te->GetCursorPosition();
  int l0 = std::min(a.mLine, b.mLine), l1 = std::max(a.mLine, b.mLine); if (a == b) l0 = l1 = cur.mLine;
  auto lines = t->te->GetTextLines(); bool all = true;
  for (int i = l0; i <= l1; i++) { std::string s = lines[i]; size_t f = s.find_first_not_of(" \t"); if (f != std::string::npos && s.compare(f, 2, "--") != 0) all = false; }
  for (int i = l0; i <= l1; i++) { std::string& s = lines[i]; size_t f = s.find_first_not_of(" \t"); if (f == std::string::npos) continue;
    if (all) { s.erase(f, 2); if (f < s.size() && s[f] == ' ') s.erase(f, 1); } else s.insert(f, "-- "); }
  std::string out; for (size_t i = 0; i < lines.size(); i++) { if (i) out += "\n"; out += lines[i]; }
  t->te->SelectAll(); t->te->InsertText(out); t->te->SetCursorPosition(cur); t->isDirty = out != t->saved; t->editT = S.time;
}

static bool wordCharAc(unsigned char c) { return isalnum(c) || c == '_' || c >= 0x80; }
// ---------------- подсказки в коде (как в Godot) ----------------
// Список открывается сам после первой буквы, сразу после «.» и «:», и по Ctrl+Space. Члены подбираются по
// тому, что стоит перед точкой: self — тип объекта со скриптом, Input/Physics/get_tree() — их функции, позиции — вектор.
// При вводе «(» сверху видна подпись функции с выделенным текущим параметром.
enum AcKind { AK_METHOD, AK_PROP, AK_SIGNAL, AK_CLASS, AK_KEYWORD, AK_WORD, AK_SNIPPET, AK_FUNC };
struct AcItem { std::string name, sig, desc; int kind = AK_WORD; int score = 0; const char* snip = nullptr; };
struct Snip { const char* group; const char* name; const char* trig; const char* code; const char* desc; };
// заготовки: «$» — куда встанет курсор; отступ — два пробела
static const std::vector<Snip>& snippets() {
  static const std::vector<Snip> v = {
    {"Функции движка", "_ready — при появлении", "_ready", "function _ready()\n  $\nend", "Вызывается один раз, когда объект и его дети появились в сцене."},
    {"Функции движка", "_process — каждый кадр", "_process", "function _process(dt)\n  $\nend", "Каждый кадр; dt — время кадра в секундах."},
    {"Функции движка", "_physics_process — шаг физики", "_physics_process", "function _physics_process(dt)\n  $\nend", "60 раз в секунду: движение тел, move_and_slide()."},
    {"Функции движка", "_input — нажатия", "_input", "function _input(event)\n  if event:is_action_pressed(\"jump\") then\n    $\n  end\nend", "События клавиатуры, мыши и геймпада."},
    {"Функции движка", "Переменные в инспекторе", "export", "export {\n  speed = 5.0,$\n}", "Эти значения видны и меняются в «Свойствах» объекта."},
    {"Lua", "if … then", "if", "if $ then\nend", "Условие."},
    {"Lua", "if … else", "ifelse", "if $ then\nelse\nend", "Условие с иначе."},
    {"Lua", "for i = 1, 10", "for", "for i = 1, 10 do\n  $\nend", "Цикл со счётчиком."},
    {"Lua", "for _, x in ipairs(список)", "forin", "for _, item in ipairs($) do\nend", "Перебрать список (например, get_children())."},
    {"Lua", "while", "while", "while $ do\nend", "Цикл с условием."},
    {"Lua", "Своя функция", "function", "function name($)\nend", "Новая функция скрипта."},
    {"Lua", "local переменная", "local", "local $ = ", "Переменная внутри функции."},
    {"Движение", "Ходьба по WASD", "walk", "local input = Input.get_vector(\"move_left\", \"move_right\", \"move_forward\", \"move_back\")\nvelocity.x = input.x * speed\nvelocity.z = input.y * speed\nmove_and_slide()$", "Для CharacterBody3D внутри _physics_process. Нужна переменная speed (export)."},
    {"Движение", "Прыжок", "jump", "if Input.is_action_just_pressed(\"jump\") and is_on_floor() then\n  velocity.y = 4.5$\nend", "Для CharacterBody3D внутри _physics_process."},
    {"Движение", "Гравитация", "gravity", "if not is_on_floor() then\n  velocity = velocity + Physics.gravity * dt\nend$", "Падение персонажа; внутри _physics_process."},
    {"Движение", "Вращать объект", "spin", "rotate_y(1.5 * dt)$", "Поворот вокруг вертикальной оси; внутри _process."},
    {"Движение", "Плавно к цели", "follow", "position = position:lerp(target, 5 * dt)$", "Плавное движение к точке target."},
    {"Движение", "Смотреть на точку", "lookat", "look_at($)", "Повернуть объект к точке (Vector3)."},
    {"Физика", "Толкнуть тело", "impulse", "apply_impulse(Vector3(0, 5, 0))$", "Для RigidBody3D: мгновенный толчок."},
    {"Физика", "Луч вниз", "ray", "local hit = Physics.raycast(global_position, global_position + Vector3(0, -2, 0))\nif hit then\n  $\nend", "Что под объектом: hit.position, hit.normal, hit.collider."},
    {"Сигналы", "Подключить сигнал", "connect", "connect(\"body_entered\", function(body)\n  $\nend)", "Вызвать функцию, когда что-то вошло в зону (Area3D)."},
    {"Сигналы", "Нажатие кнопки", "pressed", "get_node(\"Кнопка\"):connect(\"pressed\", function()\n  $\nend)", "Реакция на нажатие кнопки интерфейса."},
    {"Сигналы", "Свой сигнал", "emit", "emit_signal(\"$\")", "Послать сигнал от этого объекта."},
    {"Время", "Подождать", "wait", "wait(1.0)$", "Пауза внутри _ready, сигнала или go()."},
    {"Время", "Сделать через время", "timer", "get_tree():create_timer(1.5, function()\n  $\nend)", "Вызвать функцию через 1.5 секунды."},
    {"Время", "Таймер-узел", "timeout", "get_node(\"Таймер\"):connect(\"timeout\", function()\n  $\nend)", "Реакция на сигнал Timer.timeout."},
    {"Анимация", "Проиграть анимацию", "anim", "get_node(\"AnimationPlayer\"):play(\"$\")", "Запустить анимацию узла AnimationPlayer."},
    {"Анимация", "Когда анимация кончилась", "animdone", "get_node(\"AnimationPlayer\"):connect(\"animation_finished\", function(name)\n  $\nend)", "Сигнал AnimationPlayer.animation_finished."},
    {"Анимация", "Плавно изменить свойство", "tween", "tween(self, \"position\", position + Vector3(0, 2, 0), 0.5)$", "Анимация свойства за 0.5 с (как Tween в Godot)."},
    {"Сцены", "Создать из сцены", "spawn", "local obj = load(\"res://$.tscn\"):instantiate()\nadd_child(obj)", "Сделать копию сцены и добавить в дерево."},
    {"Сцены", "Удалить объект", "free", "queue_free()$", "Удалить этот объект в конце кадра."},
    {"Сцены", "Сменить сцену", "scene", "get_tree():change_scene_to_file(\"res://$.tscn\")", "Перейти на другой уровень."},
    {"Сцены", "Все объекты группы", "group", "for _, n in ipairs(get_tree():get_nodes_in_group(\"$\")) do\nend", "Перебрать объекты группы."},
    {"Звук и вывод", "Проиграть звук", "sound", "get_node(\"$\"):play()", "Для AudioStreamPlayer или AudioStreamPlayer3D."},
    {"Звук и вывод", "Написать в журнал", "print", "print($)", "Вывести значения в панель «Журнал»."},
  };
  return v;
}
struct ApiIdx { std::map<std::string, std::vector<AcItem>> cls; std::vector<AcItem> globals; };
static ApiIdx& api() {
  static ApiIdx a; static bool init = false; if (init) return a; init = true;
  auto it = [](const std::string& n, const std::string& sig, const std::string& d, int k) { AcItem i; i.name = n; i.sig = sig; i.desc = d; i.kind = k; return i; };
  for (auto& c : lapi::docs()) {
    if (c.name == "Глобальные функции") {
      for (auto& m : c.methods) { if (m.name.find(".new") != std::string::npos) continue; std::stringstream ss(m.name); std::string w;
        while (std::getline(ss, w, '/')) { while (!w.empty() && w.front() == ' ') w.erase(0, 1); while (!w.empty() && w.back() == ' ') w.pop_back();
          if (!w.empty()) a.globals.push_back(it(w, w == m.name ? m.sig : (m.sig.rfind(w + "(", 0) == 0 ? m.sig : w + "(…)"), m.desc, AK_FUNC)); } }
      continue;
    }
    if (c.name == "Функции скрипта" || c.name == "Physics" || c.name == "Engine / Time" || c.name == "Vector2" || c.name == "Color") continue;
    auto& v = a.cls[c.name];
    for (auto& m : c.methods) {
      int k = m.sig == "свойство" ? AK_PROP : m.sig == "сигнал" ? AK_SIGNAL : AK_METHOD;
      std::string n = m.name; if (k == AK_SIGNAL) n = n.substr(0, n.find('('));
      std::string sig = k == AK_SIGNAL ? "сигнал " + m.name : k == AK_PROP ? "свойство" : m.sig;
      size_t dot = sig.find_first_of(".:"); if (k == AK_METHOD && dot != std::string::npos && dot < sig.find('(')) sig = sig.substr(dot + 1);
      if (n == "paused" || n == "mouse_mode") k = AK_PROP;
      v.push_back(it(n, sig, m.desc, k));
    }
  }
  for (const ClassDef* c : classdb::all()) a.globals.push_back(it(c->name, c->name + ".new()", c->desc, AK_CLASS));
  for (const char* g : {"Input", "Physics", "Engine", "Time", "Vector3", "Vector2", "Color"}) a.globals.push_back(it(g, "", "Встроенный модуль: поставьте точку, чтобы увидеть его функции.", AK_CLASS));
  auto& v3 = a.cls["Vector3"];
  for (const char* f : {"x", "y", "z"}) v3.push_back(it(f, "число", "Компонента вектора.", AK_PROP));
  for (const char* f : {"ZERO", "ONE", "UP", "DOWN", "LEFT", "RIGHT", "FORWARD", "BACK"}) v3.push_back(it(f, "Vector3." + std::string(f), "Константа (пишется через Vector3.).", AK_PROP));
  auto& col = a.cls["Color"];
  for (const char* f : {"r", "g", "b", "a"}) col.push_back(it(f, "число 0…1", "Канал цвета.", AK_PROP));
  col.push_back(it("from_hsv", "Color.from_hsv(оттенок, насыщенность, яркость)", "Цвет из HSV (всё 0…1).", AK_METHOD));
  for (const char* f : {"lerp", "darkened", "lightened", "inverted", "to_html"}) col.push_back(it(f, std::string(f) + "(…)", "Метод цвета.", AK_METHOD));
  for (const char* f : {"WHITE", "BLACK", "RED", "GREEN", "BLUE", "YELLOW"}) col.push_back(it(f, "Color." + std::string(f), "Константа цвета.", AK_PROP));
  auto& ph = a.cls["Physics"];
  ph.push_back(it("raycast", "raycast(от, до, исключить=nil)", "Луч: {position, normal, collider, distance} или nil.", AK_METHOD));
  ph.push_back(it("sphere_cast", "sphere_cast(от, до, радиус)", "Толстый луч-шар.", AK_METHOD));
  ph.push_back(it("overlap_sphere", "overlap_sphere(центр, радиус)", "Тела внутри шара.", AK_METHOD));
  ph.push_back(it("overlap_box", "overlap_box(центр, полуразмер)", "Тела внутри коробки.", AK_METHOD));
  ph.push_back(it("explode", "explode(центр, радиус, сила)", "Взрыв: толкает тела вокруг.", AK_METHOD));
  ph.push_back(it("gravity", "Vector3", "Вектор силы тяжести.", AK_PROP));
  auto& en = a.cls["Engine"];
  en.push_back(it("get_frames_per_second", "get_frames_per_second()", "Кадров в секунду.", AK_METHOD));
  en.push_back(it("get_process_frames", "get_process_frames()", "Номер кадра.", AK_METHOD));
  en.push_back(it("get_physics_frames", "get_physics_frames()", "Номер шага физики.", AK_METHOD));
  en.push_back(it("time_scale", "число", "Скорость времени: 1 — обычно, 0.5 — замедление.", AK_PROP));
  auto& tm = a.cls["Time"];
  tm.push_back(it("get_ticks_msec", "get_ticks_msec()", "Миллисекунды с запуска.", AK_METHOD));
  tm.push_back(it("get_ticks_usec", "get_ticks_usec()", "Микросекунды с запуска.", AK_METHOD));
  tm.push_back(it("get_unix_time_from_system", "get_unix_time_from_system()", "Время Unix в секундах.", AK_METHOD));
  auto& ev = a.cls["InputEvent"];
  ev.push_back(it("is_action_pressed", "is_action_pressed(\"действие\")", "Это нажатие действия.", AK_METHOD));
  ev.push_back(it("is_action_released", "is_action_released(\"действие\")", "Это отпускание действия.", AK_METHOD));
  ev.push_back(it("is_action", "is_action(\"действие\")", "Событие относится к действию.", AK_METHOD));
  ev.push_back(it("is_pressed", "is_pressed()", "Клавиша или кнопка нажата.", AK_METHOD));
  for (const char* f : {"type", "keycode", "pressed", "position", "relative", "button_index"}) ev.push_back(it(f, "поле события", "type: \"key\", \"mouse_button\", \"mouse_motion\", \"mouse_wheel\".", AK_PROP));
  for (const char* kw : {"local", "function", "end", "if", "then", "else", "elseif", "for", "while", "do", "return", "and", "or", "not", "nil", "true", "false", "repeat", "until", "break", "in", "self"})
    a.globals.push_back(it(kw, "", "ключевое слово Lua", AK_KEYWORD));
  return a;
}
// тип объекта, к которому прикреплён скрипт (по открытым сценам), иначе ""
static std::string scriptNodeType(const std::string& path) {
  std::string r; for (auto& tb : S.tabs) if (tb->root) tb->root->walk([&](Node* q) { if (r.empty() && q->script == path) r = q->type; });
  return r;
}
// члены объекта типа type (все предки); type == "" — всех классов узлов
static void nodeMembers(const std::string& type, std::vector<AcItem>& out, std::set<std::string>& seen) {
  auto& A = api();
  for (const ClassDef* c : classdb::all()) { if (!type.empty() && !classdb::isA(type, c->name)) continue;
    auto f = A.cls.find(c->name); if (f == A.cls.end()) continue;
    for (auto& i : f->second) if (seen.insert(i.name).second) out.push_back(i); }
}
// выражение перед «.»/«:» на позиции st (начало слова): «self», «Input», «get_tree()», «body»…
static std::string objBefore(const std::string& line, int st, char* sep) {
  *sep = 0; if (st < 1 || (line[st - 1] != '.' && line[st - 1] != ':')) return ""; *sep = line[st - 1];
  int i = st - 2; std::string suffix;
  if (i >= 0 && line[i] == ')') { int d = 0; for (; i >= 0; i--) { if (line[i] == ')') d++; else if (line[i] == '(' && --d == 0) break; } i--; suffix = "()"; }
  int e = i; while (i >= 0 && (wordCharAc((unsigned char)line[i]))) i--;
  return e > i ? line.substr(i + 1, e - i) + suffix : "";
}
static void acCollect(ScriptTab* t, const std::string& obj, char sep, std::vector<AcItem>& items) {
  auto& A = api(); std::set<std::string> seen; std::string type = scriptNodeType(t->path);
  auto addCls = [&](const std::string& c) { auto f = A.cls.find(c); if (f != A.cls.end()) for (auto& i : f->second) if (seen.insert(i.name).second) items.push_back(i); };
  if (sep == 0) {   // просто слово: глобальное, свойства и методы своего объекта, заготовки, слова файла
    for (auto& s : snippets()) { AcItem i; i.name = s.trig; i.sig = s.name; i.desc = s.desc; i.kind = AK_SNIPPET; i.snip = s.code; items.push_back(i); }
    for (auto& g : A.globals) if (seen.insert(g.name).second) items.push_back(g);
    nodeMembers(type, items, seen);
    std::string text = t->te->GetText();
    for (size_t i = 0; i < text.size();) { if (!wordCharAc((unsigned char)text[i]) || isdigit((unsigned char)text[i])) { i++; continue; } size_t j = i; while (j < text.size() && wordCharAc((unsigned char)text[j])) j++;
      std::string w = text.substr(i, j - i); if (w.size() > 2 && seen.insert(w).second) { AcItem it; it.name = w; it.desc = "слово из этого файла"; it.kind = AK_WORD; items.push_back(it); } i = j; }
    return;
  }
  static const std::set<std::string> vecNames = {"position", "global_position", "velocity", "rotation", "scale", "direction", "dir", "pos", "input", "offset", "normal", "target", "linear_velocity", "angular_velocity", "size", "gravity"};
  if (obj == "self") nodeMembers(type, items, seen);
  else if (obj == "get_tree()") addCls("SceneTree");
  else if (obj == "event") addCls("InputEvent");
  else if (obj == "Vector3" || obj == "Vector2" || vecNames.count(obj) || obj.rfind("Vector3", 0) == 0) addCls("Vector3");
  else if (A.cls.count(obj) && !classdb::get(obj)) addCls(obj);           // Input, Physics, Engine, Time, Color
  else if (classdb::get(obj) && sep == '.') { AcItem i; i.name = "new"; i.sig = obj + ".new()"; i.desc = "Создать объект " + obj + " из кода (затем add_child)."; i.kind = AK_METHOD; items.push_back(i); }
  else { nodeMembers("", items, seen); addCls("Vector3"); }                 // неизвестная переменная: любой узел или вектор
}
static bool s_acOpen = false, s_acScrollTo = false, s_hintOn = false, s_codeFocused = false; static int s_acSel = 0; static std::vector<AcItem> s_acItems; static std::string s_acPrefix; static TextEditor::Coordinates s_acAt;
static bool wordChar(unsigned char c) { return wordCharAc(c); }
static bool inStringOrComment(const std::string& line, int upto) {
  bool inStr = false; char q = 0;
  for (int i = 0; i < upto && i < (int)line.size(); i++) { char c = line[i];
    if (!inStr && c == '-' && i + 1 < (int)line.size() && line[i + 1] == '-') return true;
    if (!inStr && (c == '"' || c == '\'')) { inStr = true; q = c; } else if (inStr && c == q && (i == 0 || line[i - 1] != '\\')) inStr = false; }
  return inStr;
}
static void acUpdate(ScriptTab* t, bool force) {
  s_acItems.clear(); auto cur = t->te->GetCursorPosition(); std::string line = t->te->GetCurrentLineText(); int idx = charIndex(line, cur.mColumn, 2);
  int st = idx; while (st > 0 && wordChar((unsigned char)line[st - 1])) st--;
  s_acPrefix = line.substr(st, idx - st);
  if (inStringOrComment(line, st)) return;
  char sep = 0; std::string obj = objBefore(line, st, &sep);
  if (sep == 0 && s_acPrefix.empty() && !force) return;
  if (!s_acPrefix.empty() && isdigit((unsigned char)s_acPrefix[0])) return;
  std::vector<AcItem> all; acCollect(t, obj, sep, all);
  auto low = [](std::string x) { for (auto& c : x) c = (char)tolower((unsigned char)c); return x; };
  std::string lp = low(s_acPrefix);
  for (auto& a : all) {
    if (a.kind == AK_SNIPPET && s_acPrefix.empty()) continue;
    std::string ln = low(a.name); int sc;
    if (s_acPrefix.empty()) sc = 0;
    else if (a.name == s_acPrefix) { if (a.kind != AK_SNIPPET && a.kind != AK_FUNC && a.kind != AK_METHOD) continue; sc = 0; }
    else if (a.name.rfind(s_acPrefix, 0) == 0) sc = 1; else if (ln.rfind(lp, 0) == 0) sc = 2;
    else if (lp.size() >= 2 && ln.find(lp) != std::string::npos) sc = 3; else continue;
    if (a.kind == AK_WORD) sc += 2; if (a.kind == AK_KEYWORD && lp.size() < 2) sc += 1;
    if (sep == ':' && a.kind != AK_METHOD) sc += 4;   // после «:» нужен метод
    a.score = sc; s_acItems.push_back(a);
  }
  std::stable_sort(s_acItems.begin(), s_acItems.end(), [](const AcItem& a, const AcItem& b) {
    if (a.score != b.score) return a.score < b.score;
    bool ua = !a.name.empty() && a.name[0] == '_', ub = !b.name.empty() && b.name[0] == '_'; if (ua != ub) return ub;
    return a.name < b.name; });
  if (s_acItems.size() > 80) s_acItems.resize(80);
  s_acAt = TextEditor::Coordinates(cur.mLine, columnOf(line, st, 2));
}
// вставить заготовку с отступом текущей строки; «$» — курсор
static void insertSnippet(ScriptTab* t, const std::string& code) {
  std::string line = t->te->GetCurrentLineText(); std::string ind; for (char c : line) { if (c == ' ' || c == '\t') ind += c; else break; }
  std::string body; for (char c : code) { body += c; if (c == '\n') body += ind; }
  size_t p = body.find('$'); std::string a = body.substr(0, p), b = p == std::string::npos ? "" : body.substr(p + 1);
  t->te->InsertText(a); auto at = t->te->GetCursorPosition(); if (!b.empty()) { t->te->InsertText(b); t->te->SetCursorPosition(at); }
  t->isDirty = true; t->editT = S.time;
}
static void acAccept(ScriptTab* t) {
  if (s_acSel < 0 || s_acSel >= (int)s_acItems.size()) return; auto cur = t->te->GetCursorPosition(); const AcItem it = s_acItems[s_acSel];
  if (s_acAt.mLine == cur.mLine && s_acAt.mColumn < cur.mColumn) { t->te->SetSelection(s_acAt, cur); t->te->Delete(); }
  if (it.kind == AK_SNIPPET && it.snip) insertSnippet(t, it.snip);
  else if ((it.kind == AK_METHOD || it.kind == AK_FUNC) && it.sig.find('(') != std::string::npos) {
    std::string line = t->te->GetCurrentLineText(); int idx = charIndex(line, t->te->GetCursorPosition().mColumn, 2);
    if (idx < (int)line.size() && line[idx] == '(') t->te->InsertText(it.name);                       // скобка уже есть
    else { bool noArgs = it.sig.find("()") != std::string::npos; t->te->InsertText(it.name + "()");
      if (!noArgs) { auto c = t->te->GetCursorPosition(); t->te->SetCursorPosition(TextEditor::Coordinates(c.mLine, std::max(0, c.mColumn - 1))); } }
  } else t->te->InsertText(it.name);
  s_acOpen = false; s_acItems.clear(); t->isDirty = true; t->editT = S.time;
}
// подпись вызываемой функции: имя перед незакрытой «(» и номер параметра
static bool callHint(ScriptTab* t, std::string& sig, std::string& desc, int& arg) {
  auto cur = t->te->GetCursorPosition(); std::string line = t->te->GetCurrentLineText(); int idx = charIndex(line, cur.mColumn, 2);
  std::vector<std::pair<int, int>> st; bool inStr = false; char q = 0;   // (позиция «(», запятых)
  for (int i = 0; i < idx && i < (int)line.size(); i++) { char c = line[i];
    if (!inStr && c == '-' && i + 1 < (int)line.size() && line[i + 1] == '-') return false;
    if (inStr) { if (c == q && line[i - 1] != '\\') inStr = false; continue; }
    if (c == '"' || c == '\'') { inStr = true; q = c; } else if (c == '(') st.push_back({i, 0}); else if (c == ')') { if (!st.empty()) st.pop_back(); }
    else if (c == ',' && !st.empty()) st.back().second++; }
  if (st.empty()) return false;
  int p = st.back().first; arg = st.back().second; int e = p - 1; while (e >= 0 && line[e] == ' ') e--; int b = e; while (b >= 0 && wordChar((unsigned char)line[b])) b--;
  if (e <= b) return false; std::string name = line.substr(b + 1, e - b); if (name == "function" || name == "if" || name == "while") return false;
  char sep = 0; std::string obj = objBefore(line, b + 1, &sep);
  std::vector<AcItem> pool; acCollect(t, obj, sep, pool);
  if (sep) for (auto& g : api().globals) pool.push_back(g); else { std::set<std::string> seen; nodeMembers("", pool, seen); }
  for (auto& i : pool) if (i.name == name && i.sig.find('(') != std::string::npos && (i.kind == AK_METHOD || i.kind == AK_FUNC || i.kind == AK_CLASS)) { sig = i.sig; desc = i.desc; return true; }
  return false;
}
static const char* kindIcon(const AcItem& i) {
  switch (i.kind) { case AK_METHOD: case AK_FUNC: return "MemberMethod"; case AK_PROP: return "MemberProperty"; case AK_SIGNAL: return "MemberSignal";
    case AK_CLASS: return classdb::get(i.name) ? classIcon(i.name) : "Script"; case AK_SNIPPET: return "Key"; case AK_KEYWORD: return "Script"; default: return "File"; }
}
static const char* kindName(int k) { static const char* n[] = {"метод", "свойство", "сигнал", "класс", "слово Lua", "из файла", "заготовка", "функция"}; return n[k]; }

// ---------------- рабочая область ----------------
struct Func { std::string name; int line; };
static std::vector<Func> functionsOf(ScriptTab* t) {
  std::vector<Func> r; auto lines = t->te->GetTextLines(); static const std::regex re(R"(^\s*(local\s+)?function\s+([\w\.:]+)\s*\()");
  for (size_t i = 0; i < lines.size(); i++) { std::smatch m; if (std::regex_search(lines[i], m, re)) r.push_back({m[2].str(), (int)i}); }
  return r;
}
static std::string s_scrFilter;
static void scriptMenus(ScriptTab* t) {
  float s = ui::scale();
  ImGui::SetCursorPos({6 * s, 4 * s});
  if (ImGui::Button("Файл")) ImGui::OpenPopup("m_file"); ImGui::SameLine(); if (ImGui::Button("Правка")) ImGui::OpenPopup("m_edit"); ImGui::SameLine();
  if (ImGui::Button("Поиск")) ImGui::OpenPopup("m_find"); ImGui::SameLine(); if (ImGui::Button("Перейти")) ImGui::OpenPopup("m_go"); ImGui::SameLine();
  if (ImGui::BeginPopup("m_file")) {
    if (ImGui::MenuItem("Новый скрипт…")) { Node* n = selected(); if (n && n->script.empty()) attachScriptDialog(n); else { std::string p = S.fsDir + "новый_скрипт.lua"; int k = 2; while (fs::exists(project::abs(p))) p = S.fsDir + "новый_скрипт_" + std::to_string(k++) + ".lua"; fs::writeText(project::abs(p), scriptTemplate("Node", false)); S.fsGen++; openScript(p); } }
    if (ImGui::MenuItem("Открыть…")) resDialog(false, "Открыть скрипт", ".lua", "", [](const std::string& p) { openScript(p); });
    if (ImGui::MenuItem("Сохранить", "Ctrl+S", false, t != nullptr)) { if (t) saveOne(t); }
    if (ImGui::MenuItem("Сохранить как…", nullptr, false, t != nullptr)) { ScriptTab* tt = t; resDialog(true, "Сохранить скрипт как", ".lua", t->path, [tt](const std::string& p) { for (auto& x : S.scripts) if (x.get() == tt) { tt->path = p; saveOne(tt); S.fsGen++; } }); }
    if (ImGui::MenuItem("Сохранить все", "Ctrl+Shift+Alt+S")) saveScripts();
    if (ImGui::MenuItem("Перезагрузить с диска", nullptr, false, t != nullptr)) loadInto(t);
    ImGui::Separator(); if (ImGui::MenuItem("Закрыть", "Ctrl+W", false, t != nullptr)) closeScript(S.curScript);
    if (ImGui::MenuItem("Закрыть все")) { for (int i = (int)S.scripts.size() - 1; i >= 0; i--) closeScript(i); }
    if (t && ImGui::MenuItem("Показать в проекте")) { S.fsSel = t->path; S.fsDir = t->path.substr(0, t->path.rfind('/') + 1); }
    ImGui::EndPopup(); }
  if (ImGui::BeginPopup("m_edit")) {
    if (ImGui::MenuItem("Отменить", "Ctrl+Z", false, t && t->te->CanUndo())) t->te->Undo(); if (ImGui::MenuItem("Повторить", "Ctrl+Y", false, t && t->te->CanRedo())) t->te->Redo();
    ImGui::Separator(); if (ImGui::MenuItem("Вырезать", "Ctrl+X", false, t != nullptr)) t->te->Cut(); if (ImGui::MenuItem("Копировать", "Ctrl+C", false, t != nullptr)) t->te->Copy(); if (ImGui::MenuItem("Вставить", "Ctrl+V", false, t != nullptr)) t->te->Paste();
    if (ImGui::MenuItem("Выделить всё", "Ctrl+A", false, t != nullptr)) t->te->SelectAll();
    ImGui::Separator(); if (ImGui::MenuItem("Закомментировать / раскомментировать", "Ctrl+K", false, t != nullptr)) toggleComment(t);
    ImGui::EndPopup(); }
  if (ImGui::BeginPopup("m_find")) { if (ImGui::MenuItem("Найти…", "Ctrl+F")) { s_find = true; s_findFocus = true; } if (ImGui::MenuItem("Найти далее", "F3", false, t != nullptr)) findNext(t, false);
    if (ImGui::MenuItem("Найти предыдущее", "Shift+F3", false, t != nullptr)) findNext(t, true); ImGui::EndPopup(); }
  if (ImGui::BeginPopup("m_go")) { if (ImGui::MenuItem("К строке…", "Ctrl+L")) { s_goto = true; } ImGui::EndPopup(); }
  // справа
  float bw = 170 * s; ImGui::SetCursorPos({ImGui::GetWindowWidth() - bw - 8 * s, 4 * s});
  if (ImGui::Button("Справка по API (F1)", {bw, 0})) S.winDocs = true;
}
void scriptWorkspace() {
  float s = ui::scale(); ImGuiIO& io = ImGui::GetIO(); ScriptTab* t = curScript();
  scriptMenus(t);
  ImGui::SetCursorPosX(4 * s);
  ImGui::BeginChild("left", {230 * s, 0}, ImGuiChildFlags_ResizeX);
  ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##sf", "Фильтр скриптов", &s_scrFilter);
  ImGui::BeginChild("list", {0, ImGui::GetContentRegionAvail().y * .26f}, ImGuiChildFlags_Borders);
  int closeIdx = -1;
  for (size_t i = 0; i < S.scripts.size(); i++) { ScriptTab* x = S.scripts[i].get(); std::string nm = fs::filename(x->path);
    if (!s_scrFilter.empty() && nm.find(s_scrFilter) == std::string::npos) continue;
    ImGui::PushID((int)i); ui::image(fileIcon(x->path)); ImGui::SameLine();
    std::string lbl = nm + (x->dirty() ? "(*)" : "");
    if (x->errLine > 0) ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 130, 130, 255));
    if (ImGui::Selectable(lbl.c_str(), (int)i == S.curScript)) S.curScript = (int)i;
    if (x->errLine > 0) ImGui::PopStyleColor();
    ui::tooltip(x->path.c_str());
    if (ImGui::IsItemClicked(ImGuiMouseButton_Middle)) closeIdx = (int)i;
    if (ImGui::BeginPopupContextItem()) { if (ImGui::MenuItem("Сохранить")) saveOne(x); if (ImGui::MenuItem("Закрыть")) closeIdx = (int)i; ImGui::EndPopup(); }
    ImGui::PopID(); }
  if (S.scripts.empty()) ImGui::TextDisabled("Нет открытых скриптов");
  ImGui::EndChild();
  sectionHeader("Функции", "MemberMethod");
  ImGui::BeginChild("funcs", {0, ImGui::GetContentRegionAvail().y * .3f}, ImGuiChildFlags_Borders);
  if (t) for (auto& f : functionsOf(t)) { ImGui::PushID(f.line); ui::image("MemberMethod"); ImGui::SameLine(); GImGuiTextHookOff++; bool c = ImGui::Selectable(f.name.c_str()); GImGuiTextHookOff--; if (c) { t->te->SetCursorPosition(f.line, 0); } ImGui::PopID(); }
  ImGui::EndChild();
  // кирпичики кода: готовые куски для новичков — щелчок вставляет в место курсора
  sectionHeader("Кирпичики кода", "Key");
  ImGui::BeginChild("snips", {0, 0}, ImGuiChildFlags_Borders);
  { const char* grp = ""; bool open = false;
    for (size_t i = 0; i < snippets().size(); i++) { const Snip& sn = snippets()[i];
      if (strcmp(grp, sn.group)) { if (open) ImGui::TreePop(); grp = sn.group; open = ImGui::TreeNodeEx(sn.group, ImGuiTreeNodeFlags_SpanAvailWidth | (i < 5 ? ImGuiTreeNodeFlags_DefaultOpen : 0)); }
      if (!open) continue;
      ImGui::PushID((int)i);
      if (ImGui::Selectable(sn.name, false, t ? 0 : ImGuiSelectableFlags_Disabled) && t) { insertSnippet(t, sn.code); s_focusCode = true; }
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) { ImGui::BeginTooltip(); ImGui::TextUnformatted(sn.desc); ImGui::Separator(); ImGui::PushFont(ui::fontMono); GImGuiTextHookOff++;
        std::string c = sn.code; c.erase(std::remove(c.begin(), c.end(), '$'), c.end()); ImGui::TextUnformatted(c.c_str()); GImGuiTextHookOff--; ImGui::PopFont();
        ImGui::TextDisabled("Щелчок — вставить в место курсора. В коде: начните печатать %s", sn.trig); ImGui::EndTooltip(); }
      ImGui::PopID(); }
    if (open) ImGui::TreePop(); }
  ImGui::EndChild();
  ImGui::EndChild();
  if (closeIdx >= 0) { closeScript(closeIdx); t = curScript(); }
  ImGui::SameLine();
  ImGui::BeginGroup();
  if (!t) {
    ImVec2 av = ImGui::GetContentRegionAvail(); ImGui::Dummy({av.x, av.y * .35f});
    const char* m = "Откройте скрипт двойным щелчком в «Проекте» или прикрепите его к объекту."; ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (av.x - ImGui::CalcTextSize(m).x) * .5f); ImGui::TextDisabled("%s", m);
    float bw = 220 * s; ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (av.x - bw) * .5f);
    if (ImGui::Button("Новый скрипт", {bw, 0})) { Node* n = selected(); if (n && n->script.empty()) attachScriptDialog(n); else { std::string p = S.fsDir + "новый_скрипт.lua"; int k = 2; while (fs::exists(project::abs(p))) p = S.fsDir + "новый_скрипт_" + std::to_string(k++) + ".lua"; fs::writeText(project::abs(p), scriptTemplate("Node", false)); S.fsGen++; openScript(p); } }
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (av.x - bw) * .5f);
    if (ImGui::Button("Открыть…", {bw, 0})) resDialog(false, "Открыть скрипт", ".lua", "", [](const std::string& p) { openScript(p); });
    ImGui::EndGroup(); attachDialog(); return;
  }
  // внешние изменения файла
  static double lastCheck = 0;
  if (S.time - lastCheck > 1) { lastCheck = S.time; for (auto& x : S.scripts) { int64_t mt = fs::mtime(project::abs(x->path)); if (mt && mt != x->mtime) { if (!x->dirty()) { loadInto(x.get()); logf("Скрипт изменён на диске и перезагружен: %s", x->path.c_str()); } else x->conflict = true; } } }
  if (t->conflict) { ImGui::TextColored({1, .8f, .4f, 1}, "Файл изменён на диске другой программой."); ImGui::SameLine(); if (ImGui::SmallButton("Загрузить с диска")) loadInto(t); ImGui::SameLine(); if (ImGui::SmallButton("Оставить мой")) { t->conflict = false; t->mtime = fs::mtime(project::abs(t->path)); } }
  // горячие клавиши
  bool focusEd = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
  if (focusEd) {
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F)) { s_find = true; s_findFocus = true; std::string sel = t->te->GetSelectedText(); if (!sel.empty() && sel.find('\n') == std::string::npos) s_findText = sel; }
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_L) || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_G)) s_goto = true;
    if (ImGui::IsKeyChordPressed(ImGuiKey_F3)) findNext(t, false); if (ImGui::IsKeyChordPressed(ImGuiMod_Shift | ImGuiKey_F3)) findNext(t, true);
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_K)) toggleComment(t);
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_W)) { closeScript(S.curScript); ImGui::EndGroup(); attachDialog(); return; }
  }
  // строка поиска
  if (s_find) {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4 * s, 3 * s});
    ImGui::SetNextItemWidth(220 * s); if (s_findFocus) { ImGui::SetKeyboardFocusHere(); s_findFocus = false; }
    if (ImGui::InputTextWithHint("##find", "Найти", &s_findText, ImGuiInputTextFlags_EnterReturnsTrue)) { findNext(t, io.KeyShift); ImGui::SetKeyboardFocusHere(-1); }
    ImGui::SameLine(); if (ImGui::Button("Далее")) findNext(t, false); ImGui::SameLine(); if (ImGui::Button("Назад")) findNext(t, true);
    ImGui::SameLine(); ImGui::Checkbox("Учитывать регистр", &s_matchCase);
    ImGui::SameLine(); ImGui::SetNextItemWidth(180 * s); ImGui::InputTextWithHint("##repl", "Заменить на", &s_replText);
    ImGui::SameLine(); if (ImGui::Button("Заменить все")) { int n = replaceAll(t); logf("Заменено: %d", n); }
    ImGui::SameLine(); if (toolButton("closefind", "Close", "Закрыть (Esc)") || (ImGui::IsKeyPressed(ImGuiKey_Escape) && focusEd)) s_find = false;
    ImGui::PopStyleVar();
  }
  // редактор
  float statusH = ImGui::GetFrameHeightWithSpacing();
  // автодополнение: перехват клавиш до того, как их увидит редактор
  bool acKeys = s_acOpen && !s_acItems.empty() && (ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Tab) || ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
  if (acKeys) {
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) { s_acSel = (s_acSel + (int)s_acItems.size() - 1) % (int)s_acItems.size(); s_acScrollTo = true; }
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) { s_acSel = (s_acSel + 1) % (int)s_acItems.size(); s_acScrollTo = true; }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) { s_acOpen = false; }
  }
  t->te->SetHandleKeyboardInputs(!acKeys);
  // что напечатано в этом кадре — запоминаем до Render: редактор сам забирает символы из очереди ввода
  bool typedWord = false, typedParen = false, forceAc = false;
  for (int i = 0; i < io.InputQueueCharacters.Size; i++) { ImWchar c = io.InputQueueCharacters[i];
    if (c == '.' || c == ':' || c == '_' || (c < 128 && isalnum(c)) || c >= 0x80) typedWord = true; if (c == '(' || c == ',') typedParen = true; }
  if (s_codeFocused && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Space)) forceAc = true;
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(IM_COL32(0x12, 0x1a, 0x27, 255)));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0});
  ImGui::PushFont(ui::fontMono);
  ImGui::BeginChild("code", {0, -statusH}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNavInputs);
  ImVec2 origin = ImGui::GetCursorScreenPos();
  int totalLines = t->te->GetTotalLines();
  bool codeFocused = ImGui::IsWindowFocused(); s_codeFocused = codeFocused;
  if (s_focusCode) { ImGui::SetWindowFocus(); s_focusCode = false; }
  t->te->Render(t->path.c_str(), codeFocused);
  float lineH = ImGui::GetTextLineHeightWithSpacing(); char nb[16]; snprintf(nb, 16, " %d ", totalLines); float textStart = ImGui::CalcTextSize(nb).x + 10;
  float charW = ImGui::CalcTextSize("#").x;
  if (acKeys && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Tab) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))) acAccept(t);
  if (t->te->IsTextChanged()) {
    t->editT = S.time; t->isDirty = t->te->GetText() != t->saved;
    // открыть подсказки после ввода буквы, «.» или «:»
    if (typedWord) { acUpdate(t, false); s_acOpen = !s_acItems.empty(); s_acSel = 0; } else s_acOpen = false;
    if (typedParen) s_hintOn = true;
  } else if (forceAc) { acUpdate(t, true); s_acOpen = !s_acItems.empty(); s_acSel = 0; s_hintOn = true;
  } else if (s_acOpen && !acKeys && (ImGui::IsMouseClicked(0) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_Home) || ImGui::IsKeyPressed(ImGuiKey_End))) s_acOpen = false;
  if (!codeFocused) s_acOpen = false;
  auto cur = t->te->GetCursorPosition();
  float scrollY = ImGui::GetScrollY(), scrollX = ImGui::GetScrollX();
  ImVec2 caret{origin.x + textStart + cur.mColumn * charW - scrollX, origin.y + cur.mLine * lineH - scrollY};
  // подпись функции над строкой: show_text(«текст», цвет) — текущий параметр выделен
  { std::string sig, desc; int arg = 0;
    if (codeFocused && s_hintOn && callHint(t, sig, desc, arg)) {
      size_t a = sig.find('('), b = sig.rfind(')');
      ImGui::SetNextWindowPos({caret.x - 8 * s, caret.y - 4 * s}, ImGuiCond_Always, {0, 1});
      ImGui::Begin("##callhint", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_Tooltip | ImGuiWindowFlags_NoInputs);
      GImGuiTextHookOff++;
      if (a != std::string::npos && b != std::string::npos && b > a) {
        ImGui::TextUnformatted(sig.substr(0, a + 1).c_str()); std::string params = sig.substr(a + 1, b - a - 1); int k = 0; size_t s0 = 0;
        while (true) { size_t e = params.find(',', s0); std::string piece = params.substr(s0, e == std::string::npos ? std::string::npos : e - s0 + 1);
          ImGui::SameLine(0, 0); if (k == arg) ImGui::TextColored({.45f, .85f, 1, 1}, "%s", piece.c_str()); else ImGui::TextDisabled("%s", piece.c_str());
          if (e == std::string::npos) break; s0 = e + 1; k++; }
        ImGui::SameLine(0, 0); ImGui::TextUnformatted(sig.substr(b).c_str());
      } else ImGui::TextUnformatted(sig.c_str());
      GImGuiTextHookOff--;
      if (!desc.empty()) { ImGui::PushFont(ui::fontMain); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 460 * s); ImGui::TextDisabled("%s", desc.c_str()); ImGui::PopTextWrapPos(); ImGui::PopFont(); }
      ImGui::End();
    } else s_hintOn = false; }
  if (s_acOpen && !s_acItems.empty()) {
    ImVec2 p{origin.x + textStart + s_acAt.mColumn * charW - scrollX, caret.y + lineH + 2};
    ImGui::SetNextWindowPos(p); ImGui::SetNextWindowSizeConstraints({340 * s, 0}, {620 * s, 380 * s});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {4 * s, 4 * s});
    ImGui::Begin("##autocomplete", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_Tooltip);
    ImGui::BeginChild("acl", {std::max(340 * s, 0.f), std::min((float)s_acItems.size(), 9.f) * ImGui::GetTextLineHeightWithSpacing() + 4 * s}, ImGuiChildFlags_None);
    for (int i = 0; i < (int)s_acItems.size(); i++) { ImGui::PushID(i); bool on = i == s_acSel; const AcItem& it = s_acItems[i];
      ImVec2 rp = ImGui::GetCursorScreenPos();
      GImGuiTextHookOff++; bool click = ImGui::Selectable(("##" + it.name).c_str(), on); GImGuiTextHookOff--;
      ImDrawList* dl = ImGui::GetWindowDrawList(); float is = 14 * s, rh = ImGui::GetTextLineHeight();
      { ui::Icon ic = ui::icon(kindIcon(it)); if (ic.ok) dl->AddImage(ic.tex, {rp.x + 2 * s, rp.y + (rh - is) * .5f}, {rp.x + 2 * s + is, rp.y + (rh + is) * .5f}, ic.uv0, ic.uv1); }
      // совпадающая часть имени ярче
      ImU32 cMain = on ? IM_COL32(255, 255, 255, 255) : IM_COL32(215, 222, 235, 255);
      GImGuiTextHookOff++; dl->AddText({rp.x + is + 8 * s, rp.y}, cMain, it.name.c_str()); GImGuiTextHookOff--;
      if (it.kind == AK_SNIPPET || !it.sig.empty()) { std::string r = it.kind == AK_SNIPPET ? it.sig : it.kind == AK_PROP || it.kind == AK_SIGNAL ? kindName(it.kind) : "";
        if (!r.empty()) {
          float w = ImGui::CalcTextSize(r.c_str()).x; float x2 = rp.x + ImGui::GetContentRegionAvail().x - w - 4 * s;
          if (x2 > rp.x + is + 16 * s + ImGui::CalcTextSize(it.name.c_str()).x) dl->AddText({x2, rp.y}, IM_COL32(120, 132, 150, 255), r.c_str()); } }
      if (click) { s_acSel = i; acAccept(t); ImGui::PopID(); break; }
      if (on && s_acScrollTo) { ImGui::SetScrollHereY(); s_acScrollTo = false; } ImGui::PopID(); }
    ImGui::EndChild();
    if (s_acSel < (int)s_acItems.size()) { const AcItem& it = s_acItems[s_acSel]; ImGui::Separator();
      if (!it.sig.empty() && it.kind != AK_PROP && it.kind != AK_SIGNAL && it.kind != AK_SNIPPET) { GImGuiTextHookOff++; ImGui::TextColored({.45f, .85f, 1, 1}, "%s", it.sig.c_str()); GImGuiTextHookOff--; }
      else if (it.kind == AK_SIGNAL) { GImGuiTextHookOff++; ImGui::TextColored({.95f, .75f, .4f, 1}, "%s", it.sig.c_str()); GImGuiTextHookOff--; }
      ImGui::PushFont(ui::fontMain); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 560 * s);
      if (it.kind == AK_SNIPPET && it.snip) { ImGui::TextDisabled("%s", it.desc.c_str()); ImGui::PushFont(ui::fontMono); GImGuiTextHookOff++; std::string c = it.snip; c.erase(std::remove(c.begin(), c.end(), '$'), c.end()); ImGui::TextColored({.75f, .8f, .9f, 1}, "%s", c.c_str()); GImGuiTextHookOff--; ImGui::PopFont(); }
      else if (!it.desc.empty()) ImGui::TextDisabled("%s", it.desc.c_str());
      ImGui::TextDisabled("Enter или Tab — вставить, Esc — закрыть, Ctrl+Space — открыть снова");
      ImGui::PopTextWrapPos(); ImGui::PopFont(); }
    ImGui::End(); ImGui::PopStyleVar();
  }
  ImGui::EndChild();
  ImGui::PopFont(); ImGui::PopStyleVar(); ImGui::PopStyleColor();
  // проверка синтаксиса через 0.4 с после правки
  if (fs::ext(t->path) == ".lua" && S.time - t->editT > .4) {
    std::string text = t->te->GetText();
    if (text != t->checked) { t->checked = text; int line = 0; std::string msg;
      if (!lapi::checkSyntax(text, t->path, &line, &msg)) { t->errLine = std::max(line, 1); t->errMsg = msg; TextEditor::ErrorMarkers m; m[t->errLine] = msg; t->te->SetErrorMarkers(m); }
      else { t->errLine = 0; t->errMsg.clear(); t->te->SetErrorMarkers({}); } }
  }
  // строка состояния
  ImGui::Separator();
  ImGui::AlignTextToFramePadding();
  if (t->errLine > 0) { ui::image("StatusError"); ImGui::SameLine(); ImGui::TextColored({1, .45f, .45f, 1}, "Строка %d: %s", t->errLine, t->errMsg.c_str()); if (ImGui::IsItemClicked()) t->te->SetCursorPosition(t->errLine - 1, 0); ui::tooltip("Щелчок — перейти к строке"); }
  else { ui::image("StatusSuccess"); ImGui::SameLine(); ImGui::TextDisabled("Ошибок нет"); }
  char st[96]; snprintf(st, sizeof st, "%s   Строка %d, столбец %d   Lua 5.4", t->dirty() ? "изменён" : "", cur.mLine + 1, cur.mColumn + 1);
  ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 20 * s, ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(st).x - 8 * s)); ImGui::TextDisabled("%s", st);
  ImGui::EndGroup();
  // переход к строке
  if (s_goto) { ImGui::OpenPopup("goto"); s_goto = false; s_gotoLine = cur.mLine + 1; }
  if (ImGui::BeginPopup("goto")) { ImGui::TextUnformatted("Перейти к строке:"); if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(); ImGui::SetNextItemWidth(120 * s);
    if (ImGui::InputInt("##gl", &s_gotoLine, 1, 10, ImGuiInputTextFlags_EnterReturnsTrue)) { t->te->SetCursorPosition(clampi(s_gotoLine, 1, t->te->GetTotalLines()) - 1, 0); ImGui::CloseCurrentPopup(); }
    ImGui::EndPopup(); }
  attachDialog();
}
void scriptDialogs() { if (S.ws != 2) attachDialog(); }

// ---------------- справка ----------------
static std::string s_docSearch; static std::string s_docSel = "Первые шаги";
static void firstSteps() {
  auto H = [](const char* t) { ImGui::Spacing(); ImGui::PushFont(ui::fontBold); ImGui::TextUnformatted(t); ImGui::PopFont(); };
  auto P = [](const char* t) { ImGui::TextWrapped("%s", t); };
  auto C = [](const char* t) { ImGui::PushFont(ui::fontMono); ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(200, 225, 255, 255)); ImGui::TextUnformatted(t); ImGui::PopStyleColor(); ImGui::PopFont(); };
  ImGui::PushFont(ui::fontTitle); ImGui::TextUnformatted("Первые шаги в Quanta Engine"); ImGui::PopFont();
  H("1. Сцена и объекты");
  P("Игра состоит из сцен (.tscn), сцена — из дерева объектов. В панели «Иерархия» нажмите «3D-сцена», затем «+» (Ctrl+A), чтобы добавить объекты: MeshInstance3D — фигура, DirectionalLight3D — солнце, Camera3D — камера, WorldEnvironment — небо и пост-обработка.");
  H("2. Свойства");
  P("Выделите объект — его свойства появятся в «Свойствах» справа. Положение, вращение и масштаб удобно менять гизмо во вьюпорте: W — перемещение, E — вращение, R — масштаб, Q — выделение. Y — привязка к сетке.");
  H("3. Камера вьюпорта");
  P("Правая кнопка мыши + WASD — полёт; колёсико — приближение; средняя кнопка — вращение; Shift + средняя — сдвиг; F — показать выделенное; цифры на цифровом блоке — виды сверху, спереди и сбоку.");
  H("4. Физика");
  P("Тела: StaticBody3D (пол, стены), CharacterBody3D (персонаж), RigidBody3D (падает сам), Area3D (замечает вход). Каждому телу нужен дочерний CollisionShape3D с формой.");
  H("5. Скрипт");
  P("Выделите объект и нажмите значок свитка «Прикрепить скрипт». Скрипты пишутся на Lua 5.4; свойства объекта доступны по имени:");
  C("export { speed = 2.0 }      -- видно в инспекторе\n\nfunction _ready()\n  print(\"Привет из \", name)\nend\n\nfunction _process(dt)\n  rotate_y(speed * dt)\n  position.y = math.sin(Time.get_ticks_msec() / 500) * 0.5\nend");
  H("6. Сигналы");
  P("Панель «События» → «Сигналы»: двойной щелчок по сигналу (например, pressed у Button или body_entered у Area3D) создаст функцию в скрипте. В коде: connect(\"pressed\", function() … end).");
  H("7. Запуск");
  P("F5 — запустить главную сцену проекта, F6 — текущую, F8 — остановить. Игра идёт во вкладке «Игра»; щёлкните по ней, чтобы управлять. Ошибки скриптов — в «Отладчике», вывод print — в «Выводе».");
  H("8. Свои модели и текстуры");
  P("Перетащите модели (.glb, .fbx, .obj, .dae, .blend, .3ds, .stl…) и картинки из проводника в окно редактора — они скопируются в проект. Потом перетащите модель из «Проекта» во вьюпорт.");
  H("9. Экспорт");
  P("«Проект → Экспорт…» соберёт игру в один исполняемый файл со всеми сценами, скриптами и вашими ресурсами.");
}
void docsWindow() {
  if (!S.winDocs) return; float s = ui::scale();
  ImGui::SetNextWindowSize({940 * s, 640 * s}, ImGuiCond_FirstUseEver); ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, {.5f, .5f});
  if (!ImGui::Begin("Справка Quanta###docs", &S.winDocs, ImGuiWindowFlags_NoDocking)) { ImGui::End(); return; }
  if (!S.docsFocus.empty()) { s_docSel = S.docsFocus; S.docsFocus.clear(); }
  auto& D = lapi::docs();
  ImGui::BeginChild("idx", {250 * s, 0}, ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
  ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##ds", "Поиск по API", &s_docSearch);
  auto low = [](std::string x) { for (auto& c : x) c = (char)tolower((unsigned char)c); return x; };
  std::string q = low(s_docSearch);
  ui::image("Help"); ImGui::SameLine(); if (ImGui::Selectable("Первые шаги", s_docSel == "Первые шаги")) s_docSel = "Первые шаги";
  ImGui::Separator();
  for (auto& c : D) {
    bool hit = q.empty() || low(c.name).find(q) != std::string::npos; if (!hit) for (auto& m : c.methods) if (low(m.name).find(q) != std::string::npos) { hit = true; break; }
    if (!hit) continue;
    ui::image(classdb::get(c.name) ? classIcon(c.name) : "MiniObject"); ImGui::SameLine();
    if (ImGui::Selectable(c.name.c_str(), s_docSel == c.name)) s_docSel = c.name;
    if (!q.empty()) for (auto& m : c.methods) if (low(m.name).find(q) != std::string::npos) { ImGui::Indent(); if (ImGui::Selectable((m.name + "##" + c.name).c_str())) s_docSel = c.name; ImGui::Unindent(); }
  }
  ImGui::EndChild(); ImGui::SameLine();
  ImGui::BeginChild("page", {0, 0}, ImGuiChildFlags_Borders);
  if (s_docSel == "Первые шаги") firstSteps();
  else for (auto& c : D) if (c.name == s_docSel) {
    ImGui::PushFont(ui::fontTitle); ImGui::TextUnformatted(c.name.c_str()); ImGui::PopFont();
    if (const ClassDef* cd = classdb::get(c.name)) { if (!cd->parent.empty()) { ImGui::TextDisabled("Наследует: "); ImGui::SameLine(0, 0); for (const ClassDef* p = classdb::get(cd->parent); p; p = p->parent.empty() ? nullptr : classdb::get(p->parent)) { ImGui::SameLine(0, 0); ImGui::TextColored(ui::v4(ui::col::accent), "%s ", p->name.c_str()); if (ImGui::IsItemClicked()) s_docSel = p->name; } } }
    ImGui::PushTextWrapPos(); ImGui::TextUnformatted(c.desc.c_str()); ImGui::PopTextWrapPos();
    if (const ClassDef* cd = classdb::get(c.name)) {
      if (!cd->props.empty()) { ImGui::Spacing(); sectionHeader("Свойства", "MemberProperty");
        for (auto& p : cd->props) { ImGui::PushFont(ui::fontMono); ImGui::TextColored({.74f, .88f, 1, 1}, "%s", p.name.c_str()); ImGui::PopFont(); ImGui::SameLine(); ImGui::TextDisabled("— %s%s", p.label.c_str(), p.def.t != Var::NIL ? ("  (по умолчанию " + p.def.text() + ")").c_str() : ""); } }
      if (!cd->signals.empty()) { ImGui::Spacing(); sectionHeader("Сигналы", "MemberSignal"); for (auto& sg : cd->signals) { ImGui::PushFont(ui::fontMono); ImGui::TextColored({1, .85f, .6f, 1}, "%s", sg.c_str()); ImGui::PopFont(); } }
    }
    if (!c.methods.empty()) { ImGui::Spacing(); sectionHeader("Методы и функции", "MemberMethod");
      for (auto& m : c.methods) { ImGui::PushFont(ui::fontMono); ImGui::TextColored({.34f, .7f, 1, 1}, "%s", m.sig.c_str()); ImGui::PopFont(); ImGui::Indent(); ImGui::PushTextWrapPos(); ImGui::TextUnformatted(m.desc.c_str()); ImGui::PopTextWrapPos(); ImGui::Unindent(); ImGui::Spacing(); } }
  }
  ImGui::EndChild();
  ImGui::End();
}
}
