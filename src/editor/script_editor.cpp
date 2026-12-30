// Редактор скриптов Lua: вкладки, подсветка (своя палитра), подсказки при наборе (sense.cpp), проверка синтаксиса, поиск,
// список функций, прикрепление скрипта к объекту (шаблоны), справка по API
#include "ed.h"
#include "i18n.h"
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

static std::string s_docSearch;   // поиск в справке
static bool s_focusCode = false;   // перевести фокус в код (после открытия скрипта или вставки кирпичика)
// ---------------- язык и палитра ----------------
static TextEditor::LanguageDefinition s_lua; static bool s_luaInit = false;
static const TextEditor::LanguageDefinition& luaDef() {
  if (s_luaInit) return s_lua; s_luaInit = true;
  s_lua = TextEditor::LanguageDefinition::Lua(); s_lua.mName = "Lua (Quanta)"; s_lua.mAutoIndentation = true;
  std::set<std::string> seen;
  auto add = [&](const std::string& n, const std::string& d) { if (n.empty() || seen.count(n)) return; seen.insert(n); TextEditor::Identifier id; id.mDeclaration = d; s_lua.mIdentifiers[n] = id; };
  for (auto& c : lapi::docs()) {
    add(c.name, c.desc);
    for (auto& m : c.methods) { std::string n = m.name; size_t p = n.find_last_of(".:"); if (p != std::string::npos) n = n.substr(p + 1); add(n, m.sig + "\n" + m.desc); }
  }
  for (const ClassDef* c : classdb::all()) { add(c->name, c->desc); for (auto& p : c->props) add(p.name, c->name + "." + p.name + " — " + p.label); for (auto& sg : c->signals) add(sg.substr(0, sg.find('(')), "сигнал " + c->name + "." + sg); }
  for (const char* cb : {"_ready", "_process", "_physics_process", "_input", "_exit_tree", "_wake", "_sleep", "self"}) add(cb, "функция обратного вызова движка");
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
static void edited(ScriptTab* t) { t->isDirty = t->te->GetText() != t->saved; t->editT = S.time; }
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
  if (n) { t->te->Replace({0, 0}, {t->te->GetTotalLines(), 0}, text); edited(t); }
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
  t->te->Replace({0, 0}, {t->te->GetTotalLines(), 0}, out); t->te->SetCursorPosition(cur); edited(t);
}

// ---------------- подсказки в коде (как в Godot; сами правила — sense.cpp) ----------------
// Список открывается сам после первой буквы, после «.», «:» и кавычки, а также по Ctrl+Space. Типы берутся из кода и открытой сцены.
using Coord = TextEditor::Coordinates;
static int posOf(const std::string& text, Coord c) { size_t p = 0; for (int l = 0; l < c.mLine; l++) { size_t e = text.find('\n', p); if (e == std::string::npos) return (int)text.size(); p = e + 1; } return (int)p + charIndex(text.substr(p, text.find('\n', p) - p), c.mColumn, 2); }
static Coord coordOf(const std::string& text, int pos) { int l = 0; size_t p = 0, e; while ((e = text.find('\n', p)) != std::string::npos && (int)e < pos) { p = e + 1; l++; } return {l, columnOf(text.substr(p, e == std::string::npos ? e : e - p), pos - (int)p, 2)}; }
// сцены проекта читаются с диска один раз, пока файл не изменился
struct SceneFile { int64_t mt = -1; std::string text; std::unique_ptr<Node> root; };
static std::map<std::string, SceneFile> s_scenes;
static SceneFile& sceneFile(const std::string& res) { SceneFile& f = s_scenes[res]; int64_t mt = fs::mtime(project::abs(res)); if (mt != f.mt) { f.mt = mt; f.root.reset(); f.text.clear(); fs::readText(project::abs(res), f.text); } return f; }
static const Node* sceneRoot(const std::string& res) { for (auto& t : S.tabs) if (t->path == res) return t->root.get(); if (fs::ext(res) != ".tscn") return nullptr; SceneFile& f = sceneFile(res); if (!f.root && !f.text.empty()) f.root = loadSceneText(f.text); return f.root.get(); }
static const Node* nodeOf(const std::string& script) {   // объект с этим скриптом: в открытых сценах (сначала в текущей), затем в сценах проекта
  auto in = [&](const Node* r) { const Node* f = nullptr; if (r) const_cast<Node*>(r)->walk([&](Node* q) { if (!f && q->script == script) f = q; }); return f; };
  if (S.cur >= 0 && S.cur < (int)S.tabs.size()) if (const Node* n = in(S.tabs[S.cur]->root.get())) return n; for (auto& t : S.tabs) if (const Node* n = in(t->root.get())) return n;
  static std::string who, where; static double at = -10; if (who != script || S.time - at > 3) { who = script; at = S.time; where.clear(); for (auto& f : projectFiles(".tscn")) if (sceneFile(f).text.find(script) != std::string::npos) { where = f; break; } }
  return where.empty() ? nullptr : in(sceneRoot(where)); }
static sense::World world(const ScriptTab* t) {
  sense::World w; w.path = t->path; w.self = nodeOf(t->path); for (auto& a : S.cfg.actions) w.actions.push_back(a.first); w.files = projectFiles(); w.autoload = S.cfg.autoload; w.scene = sceneRoot;
  w.read = [](const std::string& p) { for (auto& x : S.scripts) if (x->path == p) return x->te->GetText(); static std::map<std::string, std::pair<int64_t, std::string>> c; auto& f = c[p]; int64_t mt = fs::mtime(project::abs(p)); if (mt != f.first) { f.first = mt; f.second.clear(); fs::readText(project::abs(p), f.second); } return f.second; };
  return w; }

static sense::Completion s_ac; static bool s_acOpen = false, s_acScroll = false, s_hintOn = false, s_codeFocused = false; static int s_acSel = 0;
static void acUpdate(ScriptTab* t, bool force) { std::string text = t->te->GetText(); s_ac = sense::complete(text, posOf(text, t->te->GetCursorPosition()), world(t), force); s_acOpen = !s_ac.items.empty(); s_acSel = 0; s_acScroll = true; }
// заменить байты [a, b) текста; «$» — место курсора; новые строки получают отступ текущей
static void put(ScriptTab* t, const std::string& text, int a, int b, const std::string& code) {
  size_t ls = text.rfind('\n', a > 0 ? a - 1 : 0); ls = a == 0 || ls == std::string::npos ? 0 : ls + 1; std::string ind; for (size_t i = ls; i < text.size() && (int)i < a && (text[i] == ' ' || text[i] == '\t'); i++) ind += text[i];
  std::string body; int cur = -1; for (char c : code) { if (c == '$' && cur < 0) { cur = (int)body.size(); continue; } body += c; if (c == '\n') body += ind; }
  t->te->Replace(coordOf(text, a), coordOf(text, b), body); std::string now = text.substr(0, a) + body + text.substr(b); t->te->SetCursorPosition(coordOf(now, a + (cur < 0 ? (int)body.size() : cur))); edited(t); }
static void insertSnippet(ScriptTab* t, const std::string& code) { std::string text = t->te->GetText(); int p = posOf(text, t->te->GetCursorPosition()); put(t, text, p, p, code); }
static char closerOf(ImWchar c) { return c == '(' ? ')' : c == '[' ? ']' : c == '{' ? '}' : c == '"' || c == '\'' ? (char)c : 0; }
static void acAccept(ScriptTab* t) {
  if (s_acSel < 0 || s_acSel >= (int)s_ac.items.size()) return; const sense::Item it = s_ac.items[s_acSel]; const std::string text = t->te->GetText(); int a = std::min(s_ac.from, (int)text.size()), b = std::min(s_ac.to, (int)text.size());
  const bool str = s_ac.str, fn = !str && (it.kind == sense::METHOD || it.kind == sense::FUNC) && it.sig.find('(') != std::string::npos; const char next = b < (int)text.size() ? text[b] : 0; std::string ins = it.name; bool more = false; s_acOpen = false; s_ac.items.clear();
  if (it.snip) ins = it.snip;
  else if (fn && a >= 9 && text.compare(a - 9, 9, "function ") == 0) { if (next != '(') ins = it.sig + "\n  $\nend"; }                                  // «function _pro…» — сразу вся функция
  else if (fn && !s_ac.noCall && next != '(') { if (it.sig.find("()") == std::string::npos) { std::string probe = text.substr(0, a) + it.name + "(\"\")"; int at = (int)probe.size() - 2; probe += text.substr(b); more = it.sig.find("(\"") != std::string::npos || !sense::complete(probe, at, world(t), true).items.empty(); } ins += it.sig.find("()") != std::string::npos ? "()" : more ? "(\"$\")" : "($)"; }   // первый аргумент — строка: сразу кавычки и список, что в них
  if (it.colon && a > 0 && text[a - 1] == '.') a--, ins = ":" + ins;   // метод объекта: «.» → «:»
  if (str && a > 0 && closerOf((unsigned char)text[a - 1])) { if (next == text[a - 1]) b++; ins += text[a - 1]; }   // и закрывающая кавычка
  put(t, text, a, b, ins); s_hintOn = fn; if (more) acUpdate(t, true); }

// ---------------- набор: парные скобки, отступы, end ----------------
static std::string trimmed(const std::string& s) { size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t\r"); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }
static bool wordCh(unsigned char c) { return isalnum(c) || c == '_' || c >= 0x80; }
// до того как символ попадёт в текст: закрывающая скобка уже стоит — шагнуть через неё; выделение — взять в скобки; Backspace между пустой парой — убрать обе
static bool typeBefore(ScriptTab* t, ImWchar c, bool backspace) {
  if (!S.codePairs || t->te->GetCursorCount() > 1 || (!backspace && c != ')' && c != ']' && c != '}' && !closerOf(c))) return false;
  const std::string text = t->te->GetText(); Coord cur = t->te->GetCursorPosition(); const int p = posOf(text, cur); const char prev = p > 0 ? text[p - 1] : 0, next = p < (int)text.size() ? text[p] : 0;
  if (t->te->HasSelection()) { if (backspace || !closerOf(c)) return false; Coord a = t->te->GetSelectionStart(), b = t->te->GetSelectionEnd(); std::string sel = t->te->GetSelectedText(); t->te->Replace(a, b, std::string(1, (char)c) + sel + closerOf(c)); const int s0 = posOf(text, a) + 1; const std::string now = t->te->GetText(); t->te->SetCursorPosition(coordOf(now, s0 + (int)sel.size())); t->te->SetSelection(coordOf(now, s0), coordOf(now, s0 + (int)sel.size())); edited(t); return true; }
  if (backspace) { if (!prev || closerOf((unsigned char)prev) != next || !next) return false; put(t, text, p - 1, p + 1, ""); return true; }
  if (next != (char)c || c == '(' || c == '[' || c == '{') return false; if ((c == '"' || c == '\'') && sense::zone(text, p) != 1) return false;
  t->te->SetCursorPosition(coordOf(text, p + 1)); s_acOpen = false; return true; }
// после: поставить пару, отступ и end, вернуть «else»/«end» на уровень своего блока
static void typeAfter(ScriptTab* t, ImWchar c, bool enter) {
  if (t->te->GetCursorCount() > 1) return; const std::string text = t->te->GetText(); const Coord cur = t->te->GetCursorPosition(); const int p = posOf(text, cur); const char next = p < (int)text.size() ? text[p] : 0;
  auto lines = t->te->GetTextLines(); const std::string line = lines[cur.mLine];
  if (enter && S.codeEnds && cur.mLine > 0) {
    const std::string prev = trimmed(lines[cur.mLine - 1]), rest = trimmed(line); size_t ls = text.rfind('\n', p - 1) + 1; if (prev.empty() || sense::zone(text, (int)ls - 1)) return; const int d = sense::missingEnds(prev); const char last = prev.back();
    const bool pair = (last == '{' || last == '(' || last == '[') && !rest.empty() && rest[0] == closerOf((unsigned char)last), mid = d == 0 && (prev == "else" || (prev.rfind("elseif", 0) == 0 && prev.size() > 4 && prev.compare(prev.size() - 4, 4, "then") == 0));
    if (pair) put(t, text, p, p, "  $\n"); else if (d > 0 && sense::missingEnds(text) > 0 && (rest.empty() || rest[0] == ')' || rest[0] == ',')) put(t, text, p, p, prev.rfind("repeat", 0) == 0 ? "  $\nuntil " : "  $\nend"); else if (d > 0 || mid || last == '{' || last == '(') put(t, text, p, p, "  "); return; }
  if (S.codePairs && closerOf(c) && p > 0 && text[p - 1] == (char)c && sense::zone(text, p - 1) == 0) {
    const bool quote = c == '"' || c == '\''; const bool free = !next || isspace((unsigned char)next) || strchr(")]},;", next); const char before = p > 1 ? text[p - 2] : 0;
    if (free && (!quote || !(wordCh((unsigned char)before) || before == (char)c))) put(t, text, p, p, std::string("$") + closerOf(c)); return; }
  if (S.codeEnds && c < 128 && isalpha(c)) { const std::string w = trimmed(line); if (w != "end" && w != "else" && w != "elseif" && w != "until") return; int depth = 1; for (int l = cur.mLine - 1; l >= 0; l--) { depth -= sense::missingEnds(lines[l]); if (depth > 0) continue; const size_t want = lines[l].find_first_not_of(" \t"), have = line.find_first_not_of(" \t"); const int ls = p - (int)(have + w.size()); if (want < have) { t->te->Replace(coordOf(text, ls), coordOf(text, p), lines[l].substr(0, want) + w); edited(t); } return; } } }

// ---------------- описание под мышью и переход к объявлению ----------------
static void goTo(ScriptTab* t, int pos) {
  sense::Info i; if (!sense::about(t->te->GetText(), pos, world(t), i)) return; const std::string e = fs::ext(i.file); if (e == ".lua") openScript(i.file, i.line >= 0 ? i.line + 1 : 0); else if (e == ".tscn") openScene(i.file); else if (!i.file.empty()) { S.fsSel = i.file; S.fsDir = i.file.substr(0, i.file.rfind('/') + 1); }
  else if (i.line >= 0) { t->te->SetCursorPosition(i.line, 0); s_focusCode = true; } else { S.winDocs = true; s_docSearch = i.title.substr(0, i.title.find_first_of("(:")); } }
static const char* kindIcon(const sense::Item& i) {
  if (!i.icon.empty()) return classdb::get(i.icon) ? classIcon(i.icon) : i.icon.c_str(); if (i.kind == sense::FILE_) return fileIcon(i.name);
  switch (i.kind) { case sense::METHOD: case sense::FUNC: return "MemberMethod"; case sense::PROP: case sense::LOCAL: case sense::VAR: return "MemberProperty"; case sense::SIGNAL: return "MemberSignal"; case sense::CLASS: return classdb::get(i.name) ? classIcon(i.name) : "Script"; case sense::SNIPPET: return "Key"; default: return "File"; } }
static ImU32 kindColor(sense::Kind k) { switch (k) { case sense::METHOD: case sense::FUNC: return IM_COL32(120, 200, 255, 255); case sense::SIGNAL: return IM_COL32(255, 190, 100, 255); case sense::CLASS: case sense::NODE: return IM_COL32(130, 230, 180, 255); case sense::KEYWORD: return IM_COL32(255, 130, 150, 255); case sense::SNIPPET: return IM_COL32(230, 210, 130, 255); default: return IM_COL32(215, 222, 235, 255); } }
static const char* kindName(const sense::Item& i) { static const char* n[] = {"функция", "свойство", "сигнал", "класс", "слово Lua", "", "функция", "", "", "", "", ""}; return n[i.kind]; }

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
  if (ImGui::BeginPopup("m_go")) { if (ImGui::MenuItem("К строке…", "Ctrl+L")) { s_goto = true; } if (ImGui::MenuItem("К объявлению", "F12", false, t != nullptr)) goTo(t, posOf(t->te->GetText(), t->te->GetCursorPosition())); ImGui::EndPopup(); }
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
    for (size_t i = 0; i < sense::snippets().size(); i++) { const sense::Snip& sn = sense::snippets()[i];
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
  // подсказки: перехват клавиш до того, как их увидит редактор
  bool acKeys = s_acOpen && !s_ac.items.empty() && (ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_DownArrow) || ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Tab) || ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
  if (acKeys) {
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) { s_acSel = (s_acSel + (int)s_ac.items.size() - 1) % (int)s_ac.items.size(); s_acScroll = true; }
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) { s_acSel = (s_acSel + 1) % (int)s_ac.items.size(); s_acScroll = true; }
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) { s_acOpen = false; }
  }
  // что напечатано в этом кадре — запоминаем до Render: редактор сам забирает символы из очереди ввода
  const bool lua = fs::ext(t->path) == ".lua", plain = !io.KeyCtrl && !io.KeySuper; ImWchar typed = 0; bool swallowed = false; const bool enter = s_codeFocused && plain && !acKeys && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
  if (lua && s_codeFocused && plain && !acKeys) { if (io.InputQueueCharacters.Size == 1) typed = io.InputQueueCharacters[0]; const bool bs = ImGui::IsKeyPressed(ImGuiKey_Backspace); if ((typed || bs) && typeBefore(t, typed, bs)) { swallowed = true; if (typed) s_hintOn = true; typed = 0; io.InputQueueCharacters.resize(0); } }
  const bool jump = lua && s_codeFocused && io.KeyCtrl && ImGui::IsMouseClicked(0), forceAc = s_codeFocused && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Space);
  t->te->SetHandleKeyboardInputs(!acKeys && !swallowed); t->te->SetHandleMouseInputs(!jump);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::ColorConvertU32ToFloat4(IM_COL32(0x12, 0x1a, 0x27, 255)));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 0});
  ImGui::PushFont(ui::fontMono);
  ImGui::BeginChild("code", {0, -statusH}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNavInputs);
  ImGui::SetWindowFontScale(S.codeZoom); ImVec2 origin = ImGui::GetCursorScreenPos();   // начало текста; прокрутка уже учтена
  int totalLines = t->te->GetTotalLines();
  bool codeFocused = ImGui::IsWindowFocused(); s_codeFocused = codeFocused;
  if (s_focusCode) { ImGui::SetWindowFocus(); s_focusCode = false; }
  t->te->Render(t->path.c_str(), codeFocused);
  float lineH = ImGui::GetTextLineHeightWithSpacing(); char nb[16]; snprintf(nb, 16, " %d ", totalLines); float textStart = ImGui::CalcTextSize(nb).x + 10;
  float charW = ImGui::CalcTextSize("#").x;
  if (acKeys && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_Tab) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter))) acAccept(t);   // может сразу открыть следующий список: пути внутри get_node("")
  else if (t->te->IsTextChanged()) {
    edited(t); if (lua && (typed || enter)) typeAfter(t, typed, enter);
    const bool opens = typed && (typed >= 0x80 || isalnum(typed) || strchr("._:\"'/", (int)typed)); if (lua && opens && S.codeAuto) acUpdate(t, false); else s_acOpen = false;
    if (typed == '(' || typed == ',') s_hintOn = true;
  } else if (lua && forceAc) { acUpdate(t, true); s_hintOn = true; }
  else if (s_acOpen && !acKeys && (ImGui::IsMouseClicked(0) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_Home) || ImGui::IsKeyPressed(ImGuiKey_End))) s_acOpen = false;
  if (!codeFocused) s_acOpen = false;
  const auto cur = t->te->GetCursorPosition(); const ImVec2 caret{origin.x + textStart + cur.mColumn * charW, origin.y + cur.mLine * lineH};
  const std::string text = t->te->GetText(); const ImGuiWindowFlags tipFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_Tooltip;
  // замечания: волнистая линия под словом
  if (S.codeWarn && t->checked == text) for (auto& w : t->warns) { const float y = origin.y + (w.line + 1) * lineH - 2; if (y < ImGui::GetWindowPos().y || y > ImGui::GetWindowPos().y + ImGui::GetWindowHeight()) continue; size_t p = posOf(text, {w.line, 0}); const std::string ln = text.substr(p, text.find('\n', p) - p);
    const float x0 = origin.x + textStart + columnOf(ln, w.from, 2) * charW, x1 = origin.x + textStart + columnOf(ln, w.to, 2) * charW; for (float x = x0; x < x1; x += 4 * s) ImGui::GetWindowDrawList()->AddLine({x, y}, {std::min(x + 2 * s, x1), y - 2 * s}, IM_COL32(255, 200, 90, 255), 1.2f * s), ImGui::GetWindowDrawList()->AddLine({std::min(x + 2 * s, x1), y - 2 * s}, {std::min(x + 4 * s, x1), y}, IM_COL32(255, 200, 90, 255), 1.2f * s); }
  // мышь над словом: описание; Ctrl+щелчок или F12 — к объявлению
  if (lua) { const ImVec2 m = io.MousePos; int over = -1; const int ml = (int)floorf((m.y - origin.y) / lineH), mc = (int)floorf((m.x - origin.x - textStart) / charW);
    if (ImGui::IsWindowHovered() && ml >= 0 && ml < totalLines && mc >= 0) { over = posOf(text, {ml, mc}); if (coordOf(text, over).mColumn < mc || over >= (int)text.size() || text[over] == '\n') over = -1; }
    if (jump && over >= 0) { goTo(t, over); ImGui::EndChild(); ImGui::PopFont(); ImGui::PopStyleVar(); ImGui::PopStyleColor(); ImGui::EndGroup(); attachDialog(); return; }
    if (codeFocused && ImGui::IsKeyPressed(ImGuiKey_F12)) goTo(t, posOf(text, cur));
    static int was = -1; static double since = 0; static sense::Info info; static bool have = false; static std::string why;
    if (over < 0 || io.MouseDelta.x != 0 || io.MouseDelta.y != 0 || io.MouseDown[0]) { if (over < 0 || !have || over < info.from || over >= info.to) was = -1, have = false, since = S.time; }
    if (over >= 0 && was < 0 && S.time - since > .35 && !s_acOpen) { was = over; info = {}; have = S.codeTips && sense::about(text, over, world(t), info); info.node = nullptr; why.clear(); if (t->checked == text) for (auto& w : t->warns) { int p = posOf(text, {w.line, 0}); if (over >= p + w.from && over < p + w.to) why = w.msg, info.from = p + w.from, info.to = p + w.to; } if (t->errLine == ml + 1) why = t->errMsg, info.from = over, info.to = over + 1; have |= !why.empty(); }
    if (over >= 0 && was >= 0 && have) { ImGui::PushFont(ui::fontMain); ImGui::BeginTooltip(); ImGui::PushTextWrapPos(520 * s); if (!why.empty()) ImGui::TextColored({1, .78f, .35f, 1}, "%s", why.c_str());
      if (!info.title.empty()) { GImGuiTextHookOff++; ImGui::TextColored({.45f, .85f, 1, 1}, "%s", info.title.c_str()); GImGuiTextHookOff--; } if (!info.desc.empty()) ImGui::TextUnformatted(info.desc.c_str()); if (info.line >= 0 || !info.file.empty()) ImGui::TextDisabled("Ctrl+щелчок — к объявлению"); ImGui::PopTextWrapPos(); ImGui::EndTooltip(); ImGui::PopFont(); } }
  // подпись функции над строкой: текущий параметр выделен
  { static std::string ht; static int hp = -1; static bool ok = false; static sense::Hint h; const int p = posOf(text, cur); if (s_hintOn && (ht != text || hp != p)) { ht = text; hp = p; ok = sense::callHint(text, p, world(t), h); } if (hp != p || ht != text || !ok) s_hintOn = false;
    if (codeFocused && s_hintOn) { ImGui::SetNextWindowPos({caret.x - 8 * s, caret.y - 4 * s}, ImGuiCond_Always, {0, 1}); ImGui::Begin("##callhint", nullptr, tipFlags | ImGuiWindowFlags_NoInputs); GImGuiTextHookOff++;
      const size_t a = h.sig.find('('), b = h.sig.rfind(')'); ImGui::TextUnformatted(h.sig.substr(0, a + 1).c_str()); int k = 0, d = 0; std::string piece;
      for (size_t i = a + 1; i <= b; i++) { const char c = h.sig[i]; if (i < b) piece += c; if (c == '(') d++; if (c == ')') d--; if (i == b || (c == ',' && d == 0)) { ImGui::SameLine(0, 0); if (k == h.arg) ImGui::TextColored({.45f, .85f, 1, 1}, "%s", piece.c_str()); else ImGui::TextDisabled("%s", piece.c_str()); piece.clear(); k++; } }
      ImGui::SameLine(0, 0); ImGui::TextUnformatted(h.sig.substr(b).c_str()); GImGuiTextHookOff--;
      if (!h.desc.empty()) { ImGui::PushFont(ui::fontMain); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 460 * s); ImGui::TextDisabled("%s", h.desc.c_str()); ImGui::PopTextWrapPos(); ImGui::PopFont(); }
      ImGui::End(); } }
  if (s_acOpen && !s_ac.items.empty()) {
    const Coord at = coordOf(text, s_ac.from); const float rh = ImGui::GetTextLineHeightWithSpacing(), h = std::min((float)s_ac.items.size(), 10.f) * rh + 4 * s, w = 480 * s; const ImVec2 vp = ImGui::GetMainViewport()->Size; const bool up = caret.y + lineH + h + 130 * s > vp.y && caret.y > h;   // не помещается снизу — сверху
    ImGui::SetNextWindowPos({std::max(4.f, std::min(origin.x + textStart + at.mColumn * charW, vp.x - w - 12 * s)), up ? caret.y - 2 : caret.y + lineH + 2}, ImGuiCond_Always, {0, up ? 1.f : 0.f});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {4 * s, 4 * s}); ImGui::Begin("##autocomplete", nullptr, tipFlags); ImGui::BeginChild("acl", {w, h}, ImGuiChildFlags_None);
    for (int i = 0; i < (int)s_ac.items.size(); i++) { ImGui::PushID(i); const bool on = i == s_acSel; const sense::Item& it = s_ac.items[i]; const ImVec2 rp = ImGui::GetCursorScreenPos();
      GImGuiTextHookOff++; const bool click = ImGui::Selectable("##it", on); ImDrawList* dl = ImGui::GetWindowDrawList(); const float is = 14 * s, th = ImGui::GetTextLineHeight(); float x = rp.x + is + 8 * s;
      { ui::Icon ic = ui::icon(kindIcon(it)); if (ic.ok) dl->AddImage(ic.tex, {rp.x + 2 * s, rp.y + (th - is) * .5f}, {rp.x + 2 * s + is, rp.y + (th + is) * .5f}, ic.uv0, ic.uv1); }
      size_t hi = 0; for (size_t c = 0; c < it.name.size();) { const bool hit = hi < it.hit.size() && it.hit[hi] == (int)c; size_t e = c + 1; if (hit) hi++; while (e < it.name.size() && ((it.name[e] & 0xC0) == 0x80 || (hi < it.hit.size() && it.hit[hi] == (int)e) == hit)) { if (hi < it.hit.size() && it.hit[hi] == (int)e) hi++; e++; }   // совпавшие буквы — белые
        dl->AddText({x, rp.y}, hit ? IM_COL32(255, 255, 255, 255) : (kindColor(it.kind) & 0x00FFFFFF) | 0xCC000000, it.name.c_str() + c, it.name.c_str() + e); if (hit) dl->AddText({x + .6f, rp.y}, IM_COL32(255, 255, 255, 255), it.name.c_str() + c, it.name.c_str() + e); x += ImGui::CalcTextSize(it.name.c_str() + c, it.name.c_str() + e).x; c = e; }
      GImGuiTextHookOff--; const std::string side = it.kind == sense::METHOD || it.kind == sense::FUNC ? (it.sig.find('(') != std::string::npos ? it.sig.substr(it.sig.find('(')) : "") : it.sig.empty() || it.sig == "свойство" ? i18n::tr(kindName(it)) : i18n::tr(it.sig.c_str());
      if (!side.empty()) { const float sw = ImGui::CalcTextSize(side.c_str()).x, room = rp.x + w - 16 * s - x - 14 * s; if (room > 30 * s) { dl->PushClipRect({x, rp.y}, {rp.x + w - 14 * s, rp.y + th + 2}, true); GImGuiTextHookOff++; dl->AddText({sw < room ? rp.x + w - 16 * s - sw : x + 14 * s, rp.y}, IM_COL32(120, 132, 150, 255), side.c_str()); GImGuiTextHookOff--; dl->PopClipRect(); } }
      if (click) { s_acSel = i; acAccept(t); s_focusCode = true; ImGui::PopID(); break; } if (on && s_acScroll) { ImGui::SetScrollHereY(); s_acScroll = false; } ImGui::PopID(); }
    ImGui::EndChild();
    if (s_acSel < (int)s_ac.items.size()) { const sense::Item& it = s_ac.items[s_acSel]; ImGui::Separator(); ImGui::PushFont(ui::fontMain); ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + w);
      if (it.sig.find('(') != std::string::npos) { GImGuiTextHookOff++; ImGui::TextColored({.45f, .85f, 1, 1}, "%s", it.sig.c_str()); GImGuiTextHookOff--; } if (!it.desc.empty()) ImGui::TextUnformatted(it.desc.c_str());
      if (it.snip) { ImGui::PushFont(ui::fontMono); GImGuiTextHookOff++; std::string c = it.snip; c.erase(std::remove(c.begin(), c.end(), '$'), c.end()); ImGui::TextColored({.75f, .8f, .9f, 1}, "%s", c.c_str()); GImGuiTextHookOff--; ImGui::PopFont(); }
      ImGui::TextDisabled("Enter или Tab — вставить, Esc — закрыть, Ctrl+Space — открыть снова"); ImGui::PopTextWrapPos(); ImGui::PopFont(); }
    ImGui::End(); ImGui::PopStyleVar(); }
  ImGui::EndChild();
  ImGui::PopFont(); ImGui::PopStyleVar(); ImGui::PopStyleColor();
  // проверка через 0.4 с после правки: сначала синтаксис, затем опечатки в именах, путях, действиях
  if (lua && S.time - t->editT > .4) { std::string now = t->te->GetText();
    if (now != t->checked) { t->checked = now; int line = 0; std::string msg; TextEditor::ErrorMarkers m; t->errLine = 0; t->errMsg.clear(); t->warns.clear();
      if (!lapi::checkSyntax(now, t->path, &line, &msg)) { t->errLine = clampi(line, 1, t->te->GetTotalLines()); auto lines = t->te->GetTextLines(); t->errMsg = sense::friendlier(lines[t->errLine - 1], msg); m[t->errLine] = t->errMsg; }
      else if (S.codeWarn) t->warns = sense::check(now, world(t));
      t->te->SetErrorMarkers(m); } }
  // строка состояния
  ImGui::Separator();
  ImGui::AlignTextToFramePadding();
  if (t->errLine > 0) { ui::image("StatusError"); ImGui::SameLine(); ImGui::TextColored({1, .45f, .45f, 1}, "Строка %d: %s", t->errLine, t->errMsg.c_str()); if (ImGui::IsItemClicked()) t->te->SetCursorPosition(t->errLine - 1, 0); ui::tooltip("Щелчок — перейти к строке"); }
  else if (!t->warns.empty() && S.codeWarn) { size_t k = 0; while (k + 1 < t->warns.size() && t->warns[k].line < cur.mLine) k++; const sense::Warn& w = t->warns[k]; ui::image("StatusWarning"); ImGui::SameLine(); ImGui::TextColored({1, .8f, .4f, 1}, "Строка %d: %s", w.line + 1, w.msg.c_str());
    if (ImGui::IsItemClicked()) { size_t n = t->warns[k].line == cur.mLine && t->warns.size() > 1 ? (k + 1) % t->warns.size() : k; t->te->SetCursorPosition(t->warns[n].line, 0); s_focusCode = true; } ui::tooltip("Щелчок — перейти к строке, ещё раз — к следующему замечанию"); if (t->warns.size() > 1) { ImGui::SameLine(); ImGui::TextDisabled("(всего замечаний: %d)", (int)t->warns.size()); } }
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
static std::string s_docSel = "Первые шаги";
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
