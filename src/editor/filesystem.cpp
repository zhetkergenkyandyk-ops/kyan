// Панель «Проект»: дерево res://, создание папок/сцен/скриптов, переименование (с обновлением ссылок), удаление, импорт
#include "ed.h"
#include "../game/audio.h"
#include <algorithm>
#include <functional>
#include <cstring>
#include <pfd/portable_file_dialogs.h>

namespace ed {
static std::string s_fsFilter;
// диалог имени (новая папка / сцена / скрипт / переименование)
struct NameDlg { bool open = false, req = false; int kind = 0; std::string dir, from, name, err; };   // kind: 0 папка, 1 сцена, 2 скрипт, 3 переименовать, 4 дублировать
static NameDlg s_nd;
static int s_sceneRoot = 0;   // тип корня новой сцены
static void openName(int kind, const std::string& dir, const std::string& from = "") {
  s_nd = NameDlg(); s_nd.req = true; s_nd.kind = kind; s_nd.dir = dir; s_nd.from = from;
  if (kind == 0) s_nd.name = "новая_папка"; else if (kind == 1) s_nd.name = "новая_сцена.tscn"; else if (kind == 2) s_nd.name = "новый_скрипт.lua";
  else { std::string f = from; if (!f.empty() && f.back() == '/') f.pop_back(); s_nd.name = f.substr(f.rfind('/') + 1); if (kind == 4) { std::string st = fs::stem(s_nd.name), e = fs::ext(s_nd.name); s_nd.name = st + "_копия" + e; } }
}
static bool removeTree(const std::string& abs) {
  if (fs::isDir(abs)) { for (auto& e : fs::list(abs)) removeTree(fs::join(abs, e.name)); }
  return fs::remove(abs);
}
// ссылки на файл во всех сценах проекта и в открытых вкладках
static void updateRefs(const std::string& from, const std::string& to) {
  bool dir = !from.empty() && from.back() == '/';
  auto fix = [&](std::string& s) { if (s == from || (dir && s.rfind(from, 0) == 0)) { s = to + s.substr(from.size()); return true; } return false; };
  int nFiles = 0;
  for (auto& f : projectFiles(".tscn")) {
    std::string text; if (!fs::readText(project::abs(f), text)) continue; std::string o = text; size_t p = 0; std::string q = "\"" + from;
    while ((p = text.find(q, p)) != std::string::npos) { size_t e = text.find('"', p + 1); std::string val = text.substr(p + 1, e - p - 1);
      if (fix(val)) { text.replace(p + 1, e - p - 1, val); p += val.size(); } else p = e; }
    if (text != o) { fs::writeText(project::abs(f), text); nFiles++; }
  }
  for (auto& t : S.tabs) {
    fix(t->path);
    if (t->root) { bool any = false; t->root->walk([&](Node* n) { any |= fix(n->script); any |= fix(n->instance); for (auto& kv : n->p) if (kv.second.t == Var::STRING && fix(kv.second.s)) { any = true; n->touch(); } });
      if (any) { t->stable = saveScene(t->root.get()); if (!t->dirty()) t->saved = t->stable; } }
  }
  for (auto& sc : S.scripts) fix(sc->path);
  if (fix(S.cfg.mainScene)) game::saveSettings(S.projDir, S.cfg);
  for (auto& r : S.recentScenes) fix(r);
  if (nFiles) logf("Обновлены ссылки в сценах: %d", nFiles);
}
static void doMove(const std::string& from, const std::string& to) {   // from/to — res:// (папки с «/» на конце)
  std::string a = project::abs(from), b = project::abs(to);
  if (!a.empty() && a.back() == '/') a.pop_back(); if (!b.empty() && b.back() == '/') b.pop_back();
  if (fs::exists(b)) { notice("Уже существует: " + to); return; }
  if (!fs::rename(a, b)) { notice("Не удалось переместить " + from + " → " + to); return; }
  updateRefs(from, to); S.fsGen++; S.scriptInfo.clear(); logf("Перемещено: %s → %s", from.c_str(), to.c_str());
}
static bool isImage(const std::string& e) { return e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".tga" || e == ".bmp"; }
void openResFile(const std::string& f) {
  std::string e = fs::ext(f);
  if (e == ".tscn") openScene(f);
  else if (e == ".lua" || e == ".txt" || e == ".md" || e == ".json" || e == ".cfg") openScript(f);
  else if (isModelFile(f)) { if (Node* r = root()) { Node* n = addNode("MeshInstance3D", r); n->name = fs::stem(f); n->set("mesh", Var::Int(9)); n->set("mesh_file", Var::Str(f)); n->set("solid", Var::Bool(true)); } else notice("Откройте или создайте сцену, затем перетащите модель во вьюпорт."); }
  else if (e == ".quanta") S.winSettings = true;
  else if (e == ".wav" || e == ".mp3" || e == ".flac") { if (audio::previewing()) audio::stopPreview(); else if (audio::preview(f)) showToast("Звук: " + f + " (повторный двойной щелчок — стоп)"); }
}
void resFileMenu(const std::string& f, bool dir) {
  std::string e = fs::ext(f); std::string parentDir = dir ? f : f.substr(0, f.rfind('/') + 1);
  if (!dir && ImGui::MenuItem("Открыть")) openResFile(f);
  if (!dir && e == ".tscn") {
    if (ImGui::MenuItem("Добавить экземпляр в сцену")) instanceScene(f, nullptr);
    if (ImGui::MenuItem("Сделать главной сценой", nullptr, S.cfg.mainScene == f)) { S.cfg.mainScene = f; game::saveSettings(S.projDir, S.cfg); logf("Главная сцена: %s", f.c_str()); }
    if (ImGui::MenuItem("Запустить эту сцену")) play(2, f);
  }
  if (dir) {
    if (ImGui::BeginMenu("Создать")) {
      if (ImGui::MenuItem("Папку…")) openName(0, f);
      if (ImGui::MenuItem("Сцену…")) openName(1, f);
      if (ImGui::MenuItem("Скрипт…")) openName(2, f);
      ImGui::EndMenu(); }
    if (ImGui::MenuItem("Импортировать файлы сюда…")) { auto r = pfd::open_file("Импорт в проект", fs::home(), {"Модели, текстуры, скрипты", std::string(modelFilePatterns()) + " *.png *.jpg *.jpeg *.tga *.bmp *.webp *.dds *.lua *.tscn", "Все файлы", "*"}, pfd::opt::multiselect).result();
      if (!r.empty()) importExternal(r, f); }
  }
  ImGui::Separator();
  if (ImGui::MenuItem("Копировать путь")) ImGui::SetClipboardText(f.c_str());
  if (f != "res://") {
    if (ImGui::MenuItem("Переименовать…", "F2")) openName(3, parentDir == f ? f.substr(0, f.substr(0, f.size() - 1).rfind('/') + 1) : parentDir, f);
    if (!dir && ImGui::MenuItem("Дублировать…")) openName(4, parentDir, f);
    if (ImGui::MenuItem("Удалить")) { std::string ff = f; ask("Удалить", "Удалить " + f + (dir ? " со всем содержимым" : "") + "?\nЭто действие нельзя отменить.", {"Удалить", "Отмена"}, [ff](int b) {
        if (b) return; if (removeTree(project::abs(ff.back() == '/' ? ff.substr(0, ff.size() - 1) : ff))) { S.fsGen++; logf("Удалено: %s", ff.c_str()); if (S.fsSel == ff) S.fsSel.clear(); } else notice("Не удалось удалить " + ff); }); }
  }
  ImGui::Separator();
  if (ImGui::MenuItem("Показать в проводнике")) {
    std::string p = project::abs(dir ? f : parentDir);
#ifdef _WIN32
    std::string cmd = "explorer \"" + p + "\""; for (auto& c : cmd) if (c == '/') c = '\\';
#else
    std::string cmd = "xdg-open \"" + p + "\" &";
#endif
    if (system(cmd.c_str())) {} }
}

static std::map<std::string, bool> s_open = {{"res://", true}};
static bool filterHit(const std::string& name) {
  if (s_fsFilter.empty()) return true; std::string a = name, b = s_fsFilter; for (auto& c : a) c = (char)tolower((unsigned char)c); for (auto& c : b) c = (char)tolower((unsigned char)c);
  return a.find(b) != std::string::npos;
}
static bool dirHasHit(const std::string& abs) {
  for (auto& e : fs::list(abs)) { if (e.name[0] == '.') continue; if (filterHit(e.name)) return true; if (e.dir && dirHasHit(fs::join(abs, e.name))) return true; }
  return false;
}
static void dropOnDir(const std::string& dir) {
  if (!ImGui::BeginDragDropTarget()) return;
  if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("QFILE")) {
    std::string f((const char*)p->Data, p->DataSize - 1); std::string name = f; if (name.back() == '/') name.pop_back(); name = name.substr(name.rfind('/') + 1);
    std::string to = dir + name + (f.back() == '/' ? "/" : "");
    if (to != f && dir.rfind(f, 0) != 0) doMove(f, to);
  }
  ImGui::EndDragDropTarget();
}
static void drawDir(const std::string& res, int depth) {
  float s = ui::scale(); std::string abs = project::abs(res);
  for (auto& e : fs::list(abs)) {
    if (e.name.empty() || e.name[0] == '.') continue;
    if (depth == 0 && e.name == "export" && e.dir) continue;
    std::string r = res + e.name + (e.dir ? "/" : "");
    if (!s_fsFilter.empty() && !filterHit(e.name) && !(e.dir && dirHasHit(fs::join(abs, e.name)))) continue;
    ImGui::PushID(r.c_str());
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + depth * 14 * s);
    bool& op = s_open[r];
    if (e.dir) {
      if (!s_fsFilter.empty()) op = true;
      ImGui::PushStyleColor(ImGuiCol_Button, 0u);
      if (ui::iconButton("ex", op ? "ArrowDown" : "ArrowRight", nullptr, false, 12 * s)) op = !op;
      ImGui::PopStyleColor(); ImGui::SameLine(0, 2);
    } else { ImGui::Dummy({12 * s + ImGui::GetStyle().FramePadding.x * 2, 1}); ImGui::SameLine(0, 2); }
    std::string ext = fs::ext(e.name);
    ImU32 tint = e.dir ? IM_COL32(140, 190, 250, 255) : 0xFFFFFFFF;
    ui::image(e.dir ? "Folder" : fileIcon(e.name), 0, tint); ImGui::SameLine();
    bool isMain = !e.dir && r == S.cfg.mainScene;
    if (isMain) ImGui::PushStyleColor(ImGuiCol_Text, ui::v4(ui::col::accent));
    bool cl = ImGui::Selectable(e.name.c_str(), S.fsSel == r, ImGuiSelectableFlags_AllowDoubleClick);
    if (isMain) ImGui::PopStyleColor();
    if (cl) { S.fsSel = r; S.fsDir = e.dir ? r : res; if (ImGui::IsMouseDoubleClicked(0)) { if (e.dir) op = !op; else openResFile(r); } }
    if (ImGui::IsItemHovered()) {
      if (isImage(ext)) { uint32_t t = world::texture(r, true); if (t && ImGui::BeginTooltip()) { ImGui::Image(ui::tex(t), {160 * s, 160 * s}); ImGui::TextUnformatted(r.c_str()); ImGui::EndTooltip(); } }
      else if (!e.dir) { char b[64]; snprintf(b, sizeof b, "\n%.1f КБ", e.size / 1024.0); ui::tooltip((r + b + (isMain ? "\nГлавная сцена проекта" : "")).c_str()); }
    }
    if (ImGui::BeginDragDropSource()) { ImGui::SetDragDropPayload("QFILE", r.c_str(), r.size() + 1); ui::image(e.dir ? "Folder" : fileIcon(e.name)); ImGui::SameLine(); ImGui::TextUnformatted(r.c_str()); ImGui::EndDragDropSource(); }
    if (e.dir) dropOnDir(r);
    if (ImGui::BeginPopupContextItem("ctx")) { S.fsSel = r; resFileMenu(r, e.dir); ImGui::EndPopup(); }
    ImGui::PopID();
    if (e.dir && op) drawDir(r, depth + 1);
  }
}

void fsDock() {
  float s = ui::scale();
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {3 * s, 4 * s});
  if (toolButton("back", "Back", "К родительской папке") && S.fsDir != "res://") { std::string d = S.fsDir.substr(0, S.fsDir.size() - 1); S.fsDir = d.substr(0, d.rfind('/') + 1); }
  ImGui::SameLine(); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 26 * s); ImGui::InputTextWithHint("##ff", "Фильтр файлов", &s_fsFilter);
  ImGui::SameLine(); if (toolButton("rel", "Reload", "Обновить")) { S.fsGen++; S.scriptInfo.clear(); }
  ImGui::PopStyleVar();
  ImGui::TextDisabled("%s", S.fsDir.c_str());
  ImGui::BeginChild("files", {0, 0}, ImGuiChildFlags_None);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4 * s, 2 * s});
  // корень res://
  ImGui::PushID("root"); bool& op = s_open["res://"];
  ImGui::PushStyleColor(ImGuiCol_Button, 0u); if (ui::iconButton("ex", op ? "ArrowDown" : "ArrowRight", nullptr, false, 12 * s)) op = !op; ImGui::PopStyleColor();
  ImGui::SameLine(0, 2); ui::image("Folder", 0, IM_COL32(140, 190, 250, 255)); ImGui::SameLine();
  if (ImGui::Selectable("res://", S.fsSel == "res://")) { S.fsSel = "res://"; S.fsDir = "res://"; }
  dropOnDir("res://");
  if (ImGui::BeginPopupContextItem("ctx")) { resFileMenu("res://", true); ImGui::EndPopup(); }
  ImGui::PopID();
  if (op) drawDir("res://", 1);
  ImGui::PopStyleVar();
  ImGui::Dummy({ImGui::GetContentRegionAvail().x, std::max(30.f, ImGui::GetContentRegionAvail().y)});
  dropOnDir("res://");
  if (ImGui::BeginPopupContextItem("bg")) { resFileMenu(S.fsDir, true); ImGui::EndPopup(); }
  ImGui::EndChild();
  if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput && !S.fsSel.empty() && S.fsSel != "res://") {
    std::string f = S.fsSel; bool dir = f.back() == '/';
    if (ImGui::IsKeyPressed(ImGuiKey_F2)) openName(3, dir ? f.substr(0, f.substr(0, f.size() - 1).rfind('/') + 1) : f.substr(0, f.rfind('/') + 1), f);
    if (ImGui::IsKeyPressed(ImGuiKey_Delete)) ask("Удалить", "Удалить " + f + "?\nЭто действие нельзя отменить.", {"Удалить", "Отмена"}, [f](int b) {
        if (b) return; if (removeTree(project::abs(f.back() == '/' ? f.substr(0, f.size() - 1) : f))) { S.fsGen++; S.fsSel.clear(); logf("Удалено: %s", f.c_str()); } });
    if (ImGui::IsKeyPressed(ImGuiKey_Enter) && !dir) openResFile(f);
  }
}

void fsDialogs() {
  if (s_nd.req) { ImGui::OpenPopup("###namedlg"); s_nd.req = false; s_nd.open = true; }
  float s = ui::scale(); ImGui::SetNextWindowSize({460 * s, 0}); ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
  const char* titles[] = {"Новая папка", "Новая сцена", "Новый скрипт", "Переименовать", "Дублировать"};
  if (!ImGui::BeginPopupModal((std::string(titles[s_nd.kind]) + "###namedlg").c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) return;
  ImGui::TextDisabled("Папка: %s", s_nd.dir.c_str());
  if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
  ImGui::SetNextItemWidth(440 * s); bool enter = ImGui::InputText("##n", &s_nd.name, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
  if (s_nd.kind == 1) { ImGui::TextDisabled("Корневой объект:"); ImGui::RadioButton("Node3D", &s_sceneRoot, 0); ImGui::SameLine(); ImGui::RadioButton("Control", &s_sceneRoot, 1); ImGui::SameLine(); ImGui::RadioButton("Node", &s_sceneRoot, 2); }
  if (!s_nd.err.empty()) ImGui::TextColored({1, .5f, .5f, 1}, "%s", s_nd.err.c_str());
  float bw = 110 * s; ImGui::SetCursorPosX(ImGui::GetWindowWidth() - bw * 2 - 20 * s);
  bool ok = ImGui::Button("OK", {bw, 0}) || enter; ImGui::SameLine(); bool cancel = ImGui::Button("Отмена", {bw, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape);
  if (ok) {
    std::string n = s_nd.name; s_nd.err.clear();
    if (n.empty() || n.find('/') != std::string::npos || n.find('\\') != std::string::npos || n.find(':') != std::string::npos) s_nd.err = "Недопустимое имя.";
    else {
      if (s_nd.kind == 1 && fs::ext(n) != ".tscn") n += ".tscn";
      if (s_nd.kind == 2 && fs::ext(n) != ".lua") n += ".lua";
      bool wasDir = !s_nd.from.empty() && s_nd.from.back() == '/';
      std::string target = s_nd.dir + n + (s_nd.kind == 0 || (s_nd.kind == 3 && wasDir) ? "/" : "");
      std::string abs = project::abs(target); if (abs.back() == '/') abs.pop_back();
      if (fs::exists(abs)) s_nd.err = "Такое имя уже есть.";
      else if (s_nd.kind == 0) { fs::mkdirs(abs); s_open[target] = true; S.fsGen++; ImGui::CloseCurrentPopup(); }
      else if (s_nd.kind == 1) {
        const char* types[] = {"Node3D", "Control", "Node"}; auto r = makeNode(types[s_sceneRoot], fs::stem(n));
        fs::writeText(abs, saveScene(r.get())); S.fsGen++; ImGui::CloseCurrentPopup(); openScene(target); }
      else if (s_nd.kind == 2) { Node* sel = selected(); fs::writeText(abs, scriptTemplate(sel ? sel->type : "Node", false)); S.fsGen++; ImGui::CloseCurrentPopup(); openScript(target); }
      else if (s_nd.kind == 3) { ImGui::CloseCurrentPopup(); doMove(s_nd.from, target); S.fsSel = target; }
      else if (s_nd.kind == 4) { if (fs::copyFile(project::abs(s_nd.from), abs)) { S.fsGen++; S.fsSel = target; } ImGui::CloseCurrentPopup(); }
    }
  }
  if (cancel) ImGui::CloseCurrentPopup();
  ImGui::EndPopup();
}
}
