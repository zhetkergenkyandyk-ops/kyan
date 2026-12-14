// Редактор скриптов Lua: вкладки, подсветка (своя палитра), автодополнение по API, проверка синтаксиса, поиск,
// список функций, прикрепление скрипта к объекту (шаблоны), справка по API
#include "ed.h"
#include <TextEditor.h>
#include <imgui_internal.h>
#include <algorithm>
#include <regex>
#include <sstream>
#include <set>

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
  S.curScript = idx; S.ws = 2;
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

// ---------------- автодополнение ----------------
static bool s_acOpen = false; static int s_acSel = 0; static std::vector<std::pair<std::string, std::string>> s_acItems; static std::string s_acPrefix; static TextEditor::Coordinates s_acAt;
static bool wordChar(unsigned char c) { return isalnum(c) || c == '_' || c >= 0x80; }
static void acUpdate(ScriptTab* t) {
  s_acItems.clear(); auto cur = t->te->GetCursorPosition(); std::string line = t->te->GetCurrentLineText(); int idx = charIndex(line, cur.mColumn, 2);
  int st = idx; while (st > 0 && wordChar((unsigned char)line[st - 1])) st--;
  s_acPrefix = line.substr(st, idx - st); char before = st > 0 ? line[st - 1] : 0;
  // внутри строки или комментария не подсказываем
  bool inStr = false; char q = 0; for (int i = 0; i < st; i++) { char c = line[i]; if (!inStr && c == '-' && i + 1 < st && line[i + 1] == '-') return; if (!inStr && (c == '"' || c == '\'')) { inStr = true; q = c; } else if (inStr && c == q && (i == 0 || line[i - 1] != '\\')) inStr = false; }
  if (inStr) return;
  bool member = before == '.' || before == ':';
  if (s_acPrefix.size() < 2 && !(member && !s_acPrefix.empty())) return;
  std::set<std::string> seen;
  auto low = [](std::string x) { for (auto& c : x) c = (char)tolower((unsigned char)c); return x; };
  std::string lp = low(s_acPrefix);
  luaDef();
  for (auto& a : s_api) if (a.first.size() > s_acPrefix.size() && low(a.first).rfind(lp, 0) == 0 && !seen.count(a.first)) { seen.insert(a.first); s_acItems.push_back(a); }
  // слова из этого файла
  std::string text = t->te->GetText(); for (size_t i = 0; i < text.size();) { if (!wordChar((unsigned char)text[i]) || isdigit((unsigned char)text[i])) { i++; continue; } size_t j = i; while (j < text.size() && wordChar((unsigned char)text[j])) j++;
    std::string w = text.substr(i, j - i); if (w.size() > s_acPrefix.size() && low(w).rfind(lp, 0) == 0 && !seen.count(w)) { seen.insert(w); s_acItems.push_back({w, "из этого файла"}); } i = j; }
  std::stable_sort(s_acItems.begin(), s_acItems.end(), [&](auto& a, auto& b) { bool ea = a.first.rfind(s_acPrefix, 0) == 0, eb = b.first.rfind(s_acPrefix, 0) == 0; if (ea != eb) return ea; return a.first.size() < b.first.size(); });
  if (s_acItems.size() > 40) s_acItems.resize(40);
  s_acAt = TextEditor::Coordinates(cur.mLine, columnOf(line, st, 2));
}
static void acAccept(ScriptTab* t) {
  if (s_acSel < 0 || s_acSel >= (int)s_acItems.size()) return; auto cur = t->te->GetCursorPosition();
  t->te->SetSelection(s_acAt, cur); t->te->InsertText(s_acItems[s_acSel].first); s_acOpen = false; s_acItems.clear(); t->isDirty = true; t->editT = S.time;
}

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
  ImGui::BeginChild("list", {0, ImGui::GetContentRegionAvail().y * .45f}, ImGuiChildFlags_Borders);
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
  ImGui::BeginChild("funcs", {0, 0}, ImGuiChildFlags_Borders);
  if (t) for (auto& f : functionsOf(t)) { ImGui::PushID(f.line); ui::image("MemberMethod"); ImGui::SameLine(); if (ImGui::Selectable(f.name.c_str())) { t->te->SetCursorPosition(f.line, 0); } ImGui::PopID(); }
  ImGui::EndChild();
  ImGui::EndChild();
  if (closeIdx >= 0) { closeScript(closeIdx); t = curScript(); }
  ImGui::SameLine();
  ImGui::BeginGroup();
  if (!t) {
    ImVec2 av = ImGui::GetContentRegionAvail(); ImGui::Dummy({av.x, av.y * .35f});
    const char* m = "Откройте скрипт двойным щелчком в «Контент-браузере» или прикрепите его к объекту."; ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (av.x - ImGui::CalcTextSize(m).x) * .5f); ImGui::TextDisabled("%s", m);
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
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) s_acSel = (s_acSel + (int)s_acItems.size() - 1) % (int)s_acItems.size();
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) s_acSel = (s_acSel + 1) % (int)s_acItems.size();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) { s_acOpen = false; }
  }
  t->te->SetHandleKeyboardInputs(!acKeys);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(IM_COL32(0x12, 0x1a, 0x27, 255)));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0});
  ImGui::PushFont(ui::fontMono);
  ImGui::BeginChild("code", {0, -statusH}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNavInputs);
  ImVec2 origin = ImGui::GetCursorScreenPos();
  int totalLines = t->te->GetTotalLines();
  bool codeFocused = ImGui::IsWindowFocused();
  t->te->Render(t->path.c_str(), codeFocused);
  float lineH = ImGui::GetTextLineHeightWithSpacing(); char nb[16]; snprintf(nb, 16, " %d ", totalLines); float textStart = ImGui::CalcTextSize(nb).x + 10;
  float charW = ImGui::CalcTextSize("#").x;
  if (acKeys && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Tab) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))) acAccept(t);
  if (t->te->IsTextChanged()) {
    t->editT = S.time; t->isDirty = t->te->GetText() != t->saved;
    // открыть подсказки после ввода символа
    bool typed = false; for (int i = 0; i < io.InputQueueCharacters.Size; i++) { ImWchar c = io.InputQueueCharacters[i]; if (c == '.' || c == ':' || c == '_' || isalnum(c) || c >= 0x80) typed = true; }
    if (typed) { acUpdate(t); s_acOpen = !s_acItems.empty(); s_acSel = 0; } else s_acOpen = false;
  } else if (s_acOpen && !acKeys && (ImGui::IsMouseClicked(0) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_Home) || ImGui::IsKeyPressed(ImGuiKey_End))) s_acOpen = false;
  if (!codeFocused) s_acOpen = false;
  auto cur = t->te->GetCursorPosition();
  if (s_acOpen && !s_acItems.empty()) {
    ImVec2 p{origin.x + textStart + s_acAt.mColumn * charW, origin.y + (cur.mLine + 1) * lineH + 2};
    ImGui::SetNextWindowPos(p); ImGui::SetNextWindowSizeConstraints({260 * s, 0}, {520 * s, 260 * s});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {4 * s, 4 * s});
    ImGui::Begin("##autocomplete", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_Tooltip);
    for (int i = 0; i < (int)s_acItems.size(); i++) { ImGui::PushID(i); bool on = i == s_acSel;
      if (ImGui::Selectable(s_acItems[i].first.c_str(), on)) { s_acSel = i; acAccept(t); ImGui::PopID(); break; }
      if (on) { ImGui::SetScrollHereY(); } ImGui::PopID(); }
    if (s_acSel < (int)s_acItems.size()) { ImGui::Separator(); ImGui::PushFont(ui::fontMain); ImGui::PushTextWrapPos(480 * s); ImGui::TextDisabled("%s", s_acItems[s_acSel].second.c_str()); ImGui::PopTextWrapPos(); ImGui::PopFont(); }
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
  P("Игра состоит из сцен (.tscn), сцена — из дерева объектов. В панели «Структура» нажмите «3D-сцена», затем «+» (Ctrl+A), чтобы добавить объекты: MeshInstance3D — фигура, DirectionalLight3D — солнце, Camera3D — камера, WorldEnvironment — небо и пост-обработка.");
  H("2. Свойства");
  P("Выделите объект — его свойства появятся в «Деталях» справа. Положение, вращение и масштаб удобно менять гизмо во вьюпорте: W — перемещение, E — вращение, R — масштаб, Q — выделение. Y — привязка к сетке.");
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
  P("Перетащите модели (.glb, .fbx, .obj, .dae, .blend, .3ds, .stl…) и картинки из проводника в окно редактора — они скопируются в проект. Потом перетащите модель из «Контент-браузера» во вьюпорт.");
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
