// Редактор: состояние, вкладки сцен, отмена/повтор, меню, панели, запуск игры, диалоги
#include "apk.h"
const unsigned char* quantaAppIcon(size_t* n);   // main.cpp: значок движка 256×256 (для APK)
#include "../render/import.h"
#include "ed.h"
#include "i18n.h"
#include "recorder.h"
#include "../scene/particles.h"
#include "../scene/fluid.h"
#include "../platform/app.h"
#include "../gfx/vk.h"
#include <imgui_internal.h>
#include <GLFW/glfw3.h>
#include <pfd/portable_file_dialogs.h>
#include <map>
#include <mutex>
#include <sstream>
#include <algorithm>
#include <cstring>

namespace ed {
State S;
static std::mutex s_logMx; static std::vector<State::Line> s_logIn; static bool s_sinkSet = false;
static std::vector<std::string> s_drops;

// ---------------- вкладки, выделение ----------------
std::string SceneTab::name() const { if (!path.empty()) return fs::stem(path); return root ? root->name : "[пусто]"; }
SceneTab* tab() { return S.cur >= 0 && S.cur < (int)S.tabs.size() ? S.tabs[S.cur].get() : nullptr; }
Node* root() { SceneTab* t = tab(); return t ? t->root.get() : nullptr; }
Node* findId(uint64_t id) {
  if (S.remote && S.game && S.game->scene) { auto it = S.game->nodes.find(id); return it == S.game->nodes.end() || it->second->freed ? nullptr : it->second; }
  Node* r = root(); Node* f = nullptr; if (r) r->walk([&](Node* q) { if (q->id == id) f = q; }); return f;
}
Node* selected() {
  if (S.remote) return findId(S.remoteSel);
  SceneTab* t = tab(); if (!t) return nullptr;
  for (size_t i = t->sel.size(); i-- > 0;) if (Node* n = findId(t->sel[i])) return n;
  return nullptr;
}
std::vector<Node*> selection() {
  std::vector<Node*> r; if (S.remote) { if (Node* n = selected()) r.push_back(n); return r; }
  SceneTab* t = tab(); if (!t) return r; for (uint64_t id : t->sel) if (Node* n = findId(id)) r.push_back(n); return r;
}
std::vector<Node*> topSelection() {
  auto s = selection(); std::vector<Node*> r;
  for (Node* n : s) { bool inner = false; for (Node* q = n->parent; q; q = q->parent) if (isSelected(q)) inner = true; if (!inner) r.push_back(n); }
  return r;
}
bool isSelected(const Node* n) {
  if (S.remote) return n && n->id == S.remoteSel;
  SceneTab* t = tab(); if (!t || !n) return false; return std::find(t->sel.begin(), t->sel.end(), n->id) != t->sel.end();
}
void select(Node* n, bool add) {
  if (S.remote) { S.remoteSel = n ? n->id : 0; return; }
  SceneTab* t = tab(); if (!t) return;
  if (!add) t->sel.clear();
  if (n) { auto it = std::find(t->sel.begin(), t->sel.end(), n->id); if (it != t->sel.end()) { if (add) { t->sel.erase(it); return; } } t->sel.push_back(n->id);
    for (Node* q = n->parent; q; q = q->parent) q->editorExpanded = true; }
  S.inspectId = 0;
}
void deselect() { if (S.remote) S.remoteSel = 0; else if (SceneTab* t = tab()) t->sel.clear(); }
Node* inspected() { if (S.inspectId) if (Node* n = findId(S.inspectId)) return n; return selected(); }
void openInspectorFor(Node* n) { S.inspectId = n ? n->id : 0; }

// ---------------- отмена ----------------
static std::vector<std::string> selPaths(SceneTab* t) { std::vector<std::string> r; for (uint64_t id : t->sel) if (Node* n = findId(id)) r.push_back(n->path()); return r; }
static void restore(SceneTab* t, const std::string& text, const std::vector<std::string>& sel) {
  std::string err; t->root = loadSceneText(text, &err); t->stable = text; t->sel.clear();
  if (t->root) for (auto& p : sel) if (Node* n = t->root->find(p)) t->sel.push_back(n->id);
}
void changed(const char* label) { if (S.remote || rec::active()) return; if (SceneTab* t = tab()) { t->pending = true; t->pendingLabel = label; } }
static void commitTab(SceneTab* t, bool force) {
  if (!t->pending) return;
  if (!force && (ImGui::IsAnyItemActive() || S.gizmoUsing)) return;
  t->pending = false; std::string text = saveScene(t->root.get());
  if (text == t->stable) return;
  t->undo.push_back({t->stable, t->pendingLabel, selPaths(t)}); if (t->undo.size() > 300) t->undo.erase(t->undo.begin());
  t->redo.clear(); t->stable = text;
}
void commit() { if (SceneTab* t = tab()) commitTab(t, false); }
void undo() { rec::abortInEditor();
  SceneTab* t = tab(); if (!t) return; commitTab(t, true); if (t->undo.empty()) return;
  auto s = t->undo.back(); t->undo.pop_back(); t->redo.push_back({t->stable, s.label, selPaths(t)}); restore(t, s.text, s.sel);
  logf("Отменено: %s", s.label.c_str());
}
void redo() { rec::abortInEditor();
  SceneTab* t = tab(); if (!t || t->redo.empty()) return;
  auto s = t->redo.back(); t->redo.pop_back(); t->undo.push_back({t->stable, s.label, selPaths(t)}); restore(t, s.text, s.sel);
  logf("Повторено: %s", s.label.c_str());
}
void undoTo(int k) { SceneTab* t = tab(); if (!t) return; while ((int)t->undo.size() > k && !t->undo.empty()) undo(); while ((int)t->undo.size() < k && !t->redo.empty()) redo(); }

// ---------------- сцены ----------------
static void frameScene(SceneTab* t) {
  AABB b; if (t->root) t->root->walk([&](Node* q) { AABB w = world::worldBox(q); if (w.valid()) { b.add(w.lo); b.add(w.hi); } });
  if (b.valid()) { t->cam.pivot = (b.lo + b.hi) * .5f; t->cam.dist = clampf(length(b.hi - b.lo) * .9f, 2, 400); }
}
void newScene() {
  auto t = std::make_unique<SceneTab>(); t->stable = t->saved = saveScene(nullptr);
  S.tabs.push_back(std::move(t)); S.cur = (int)S.tabs.size() - 1; S.selectTab = S.cur;
}
void addRecentScene(const std::string& res) {
  auto& r = S.recentScenes; r.erase(std::remove(r.begin(), r.end(), res), r.end()); r.insert(r.begin(), res); if (r.size() > 10) r.resize(10);
}
bool openScene(const std::string& res) {
  for (size_t i = 0; i < S.tabs.size(); i++) if (S.tabs[i]->path == res) { S.cur = (int)i; S.selectTab = S.cur; if (S.ws > 1) S.ws = 1; return true; }
  std::string err; auto r = loadSceneFile(project::abs(res), &err);
  if (!r) { notice("Не удалось открыть сцену " + res + "\n" + err); return false; }
  if (!err.empty()) logw("%s: %s", res.c_str(), err.c_str());
  // пустую неизменённую вкладку заменяем
  if (SceneTab* t = tab()) if (!t->root && t->path.empty() && !t->dirty()) { S.tabs.erase(S.tabs.begin() + S.cur); }
  auto t = std::make_unique<SceneTab>(); t->root = std::move(r); t->path = res; t->stable = t->saved = saveScene(t->root.get());
  frameScene(t.get()); S.tabs.push_back(std::move(t)); S.cur = (int)S.tabs.size() - 1; S.selectTab = S.cur;
  if (S.ws > 1) S.ws = 1; addRecentScene(res); return true;
}
static std::string snake(const std::string& s) {
  std::string r; for (size_t i = 0; i < s.size(); i++) { char c = s[i]; if (isupper((unsigned char)c)) { if (i && !isupper((unsigned char)s[i - 1])) r += '_'; r += (char)tolower(c); } else r += c == ' ' ? '_' : c; }
  return r;
}
static bool writeTab(SceneTab* t) {
  commitTab(t, true); std::string text = saveScene(t->root.get());
  if (!fs::writeText(project::abs(t->path), text)) { notice("Не удалось сохранить " + t->path); return false; }
  t->stable = t->saved = text; logf("Сохранено: %s", t->path.c_str()); showToast("Сохранено: " + t->path); addRecentScene(t->path); S.fsGen++; return true;
}
bool saveTab(SceneTab* t, bool as) { if (rec::active() && !S.game) { showToast("Сначала остановите запись (F9)"); return false; }
  if (!t) return false;
  if (!t->root) { notice("Нельзя сохранить пустую сцену: сначала создайте корневой объект."); return false; }
  if (as || t->path.empty()) {
    std::string def = t->path.empty() ? S.fsDir + snake(t->root->name) + ".tscn" : t->path;
    resDialog(true, "Сохранить сцену как…", ".tscn", def, [t](const std::string& p) { for (auto& x : S.tabs) if (x.get() == t) { t->path = p; writeTab(t); } });
    return false;
  }
  return writeTab(t);
}
void saveAll() { for (auto& t : S.tabs) if (t->root && t->dirty() && !t->path.empty()) writeTab(t.get()); saveScripts(); }
void closeTab(int i, bool force) {
  if (i < 0 || i >= (int)S.tabs.size()) return;
  SceneTab* t = S.tabs[i].get();
  if (!force && t->dirty() && t->root) {
    ask("Сохранить изменения?", "Сохранить изменения в сцене «" + t->name() + "» перед закрытием?", {"Сохранить", "Не сохранять", "Отмена"}, [t](int b) {
      int idx = -1; for (size_t k = 0; k < S.tabs.size(); k++) if (S.tabs[k].get() == t) idx = (int)k; if (idx < 0) return;
      if (b == 0) { if (!t->path.empty()) { if (writeTab(t)) closeTab(idx, true); } else saveTab(t, true); }
      else if (b == 1) closeTab(idx, true); });
    return;
  }
  S.tabs.erase(S.tabs.begin() + i);
  if (S.tabs.empty()) newScene();
  S.cur = clampi(S.cur >= i ? S.cur - 1 : S.cur, 0, (int)S.tabs.size() - 1); S.selectTab = S.cur;
}

// ---------------- объекты ----------------
static void defaults(Node* n) {
  if (n->type == "DirectionalLight3D") n->set("rotation", Var::Vec3({-50 * PI / 180, -30 * PI / 180, 0}));
  if (n->type == "Camera3D") n->set("position", Var::Vec3({0, 1, 3}));
  if (n->is("Control")) controlDefaults(n);
}
Node* addNode(const std::string& type, Node* parent, bool sel) {
  SceneTab* t = tab(); if (!t) return nullptr;
  auto n = makeNode(type); defaults(n.get()); Node* raw = n.get();
  if (!t->root) { t->root = std::move(n); }
  else { if (!parent) parent = selected(); if (!parent) parent = t->root.get();
    while (parent->fromInstance && parent->parent) parent = parent->parent;
    parent->add(std::move(n)); parent->editorExpanded = true; }
  if (sel) select(raw);
  auto& r = S.recentTypes; r.erase(std::remove(r.begin(), r.end(), type), r.end()); r.insert(r.begin(), type); if (r.size() > 12) r.resize(12);
  changed(("Добавлен объект " + type).c_str()); return raw;
}
void deleteSelection() {
  SceneTab* t = tab(); if (!t) return; auto sel = topSelection(); if (sel.empty()) return;
  for (Node* n : sel) { if (n->fromInstance) continue; if (n == t->root.get()) { t->root.reset(); break; } n->detach(); }
  t->sel.clear(); changed("Удалены объекты");
}
void duplicateSelection() {
  SceneTab* t = tab(); if (!t) return; auto sel = topSelection(); std::vector<uint64_t> ns;
  for (Node* n : sel) { if (!n->parent || n->fromInstance) continue; auto c = cloneNode(n); c->walk([](Node* q) { if (q->instance.empty()) {} }); Node* raw = c.get();
    n->parent->add(std::move(c), n->index() + 1); ns.push_back(raw->id); }
  if (!ns.empty()) { t->sel = ns; changed("Дублированы объекты"); }
}
void copySelection(bool cut) {
  auto sel = topSelection(); if (sel.empty()) return;
  auto box = makeNode("Node", "__clipboard"); for (Node* n : sel) { auto c = cloneNode(n); box->children.push_back(std::move(c)); box->children.back()->parent = box.get(); }
  S.clipboard = saveScene(box.get()); logf("Скопировано объектов: %d", (int)sel.size());
  if (cut) deleteSelection();
}
void pasteNodes() {
  SceneTab* t = tab(); if (!t || S.clipboard.empty()) return; auto box = loadSceneText(S.clipboard); if (!box) return;
  Node* parent = selected(); std::vector<uint64_t> ns;
  for (auto& c : box->children) { auto cc = cloneNode(c.get());
    if (!t->root) { t->root = std::move(cc); ns.push_back(t->root->id); parent = t->root.get(); continue; }
    Node* p = parent ? parent : t->root.get(); Node* raw = p->add(std::move(cc)); ns.push_back(raw->id); }
  t->sel = ns; changed("Вставлены объекты");
}
Node* instanceScene(const std::string& res, Node* parent) {
  SceneTab* t = tab(); if (!t) return nullptr;
  if (res == t->path) { notice("Нельзя вставить сцену саму в себя."); return nullptr; }
  std::string err; auto n = loadSceneFile(project::abs(res), &err); if (!n) { notice("Не удалось загрузить " + res + "\n" + err); return nullptr; }
  n->instance = res; n->walk([&](Node* q) { if (q != n.get()) q->fromInstance = true; }); n->editorExpanded = false;
  Node* raw = n.get();
  if (!t->root) { t->root = std::move(n); }   // корень-экземпляр: наследуемая сцена — просто копия
  else { if (!parent) parent = selected(); if (!parent) parent = t->root.get(); while (parent->fromInstance && parent->parent) parent = parent->parent; parent->add(std::move(n)); }
  select(raw); changed("Добавлен экземпляр сцены"); return raw;
}
void changeType(Node* n, const std::string& type) {
  n->type = type; for (auto it = n->p.begin(); it != n->p.end();) { if (!classdb::prop(type, it->first)) it = n->p.erase(it); else ++it; }
  n->touch(); n->rcache.reset(); changed("Изменён тип объекта");
}
void makeRoot(Node* n) {
  SceneTab* t = tab(); if (!t || !n->parent || n->fromInstance) return;
  auto self = n->detach(); auto old = std::move(t->root); self->add(std::move(old), 0); t->root = std::move(self); select(n); changed("Объект стал корнем");
}
void saveBranch(Node* n, const std::string& res) {
  auto c = cloneNode(n); c->walk([](Node* q) { q->fromInstance = false; });
  if (n->parent) { c->set("position", Var::Vec3({0, 0, 0})); c->set("rotation", Var::Vec3({0, 0, 0})); c->set("scale", Var::Vec3({1, 1, 1})); }
  if (!fs::writeText(project::abs(res), saveScene(c.get()))) { notice("Не удалось сохранить " + res); return; }
  S.fsGen++; logf("Ветка сохранена как сцена: %s", res.c_str());
  if (!n->parent) return;
  std::string err; auto inst = loadSceneFile(project::abs(res), &err); if (!inst) return;
  inst->instance = res; inst->walk([&](Node* q) { if (q != inst.get()) q->fromInstance = true; }); inst->name = n->name;
  if (n->spatial()) { inst->set("position", n->get("position")); inst->set("rotation", n->get("rotation")); inst->set("scale", n->get("scale")); }
  Node* par = n->parent; int idx = n->index(); n->detach(); Node* raw = par->add(std::move(inst), idx); select(raw); changed("Ветка сохранена как сцена");
}

// ---------------- оформление ----------------
const char* classIcon(const std::string& type) {
  const ClassDef* c = classdb::get(type); if (!c) return "Node";
  if (type == "Light3D") return "OmniLight3D"; if (type == "CollisionObject3D") return "Object";
  return c->icon.c_str();
}
const char* classTitle(const std::string& type) { const ClassDef* c = classdb::get(type); return c && !c->title.empty() ? c->title.c_str() : type.c_str(); }
const char* fileIcon(const std::string& p) {
  std::string e = fs::ext(p);
  if (e == ".tscn" || e == ".scn") return "PackedScene"; if (e == ".lua") return "Script"; if (e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".tga" || e == ".bmp") return "ImageTexture";
  if (isModelFile(e)) return "Mesh"; if (e == ".wav" || e == ".mp3" || e == ".flac" || e == ".ogg") return "AudioStreamPlayer"; if (e == ".quanta") return "Tools"; if (e == ".txt" || e == ".md" || e == ".json" || e == ".cfg") return "TextFile";
  return "File";
}
bool toolButton(const char* id, const char* icon, const char* tip, bool active) { return ui::iconButton(id, icon, tip, active); }
void sectionHeader(const char* text, const char* icon) {
  ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x, h = ImGui::GetFrameHeight();
  dl->AddRectFilled(p, {p.x + w, p.y + h}, IM_COL32(24, 38, 58, 255), 4); dl->AddRectFilled(p, {p.x + 3, p.y + h}, ui::col::accent, 2);
  ImGui::Dummy({w, h}); ImVec2 tp = {p.x + 10, p.y + (h - ImGui::GetFontSize()) * .5f};
  if (icon) { ui::Icon ic = ui::icon(icon); float s = 16 * ui::scale(); if (ic.ok) dl->AddImage(ic.tex, {tp.x, p.y + (h - s) * .5f}, {tp.x + s, p.y + (h + s) * .5f}, ic.uv0, ic.uv1); tp.x += s + 6; }
  ImGui::PushFont(ui::fontBold); dl->AddText(tp, ui::col::text, text); ImGui::PopFont();
}
std::string humanName(const std::string& s) { std::string r; bool up = true; for (char c : s) { if (c == '_') { r += ' '; up = true; continue; } r += up ? (char)toupper((unsigned char)c) : c; up = false; } return r; }
vec2 gameSize() { return {(float)S.cfg.width, (float)S.cfg.height}; }

// ---------------- диалоги ----------------
struct Ask { std::string title, text; std::vector<std::string> buttons; std::function<void(int)> cb; bool open = false; };
static std::vector<Ask> s_asks;
void ask(const std::string& title, const std::string& text, const std::vector<std::string>& b, std::function<void(int)> cb) { s_asks.push_back({title, text, b, cb, false}); }
void notice(const std::string& t) { ask("Внимание", t, {"OK"}, nullptr); }
struct ResDlg { bool active = false, save = false, open = false; std::string title, filter, dir = "res://", name; std::function<void(const std::string&)> cb; };
static ResDlg s_rd;
void resDialog(bool save, const std::string& title, const std::string& filter, const std::string& def, std::function<void(const std::string&)> cb) {
  s_rd = ResDlg(); s_rd.active = true; s_rd.save = save; s_rd.title = title; s_rd.filter = filter; s_rd.cb = cb;
  if (!def.empty()) { std::string d = def.substr(0, def.rfind('/') + 1); s_rd.dir = d.size() >= 6 ? d : "res://"; s_rd.name = def.substr(def.rfind('/') + 1); }
}
static bool matchFilter(const std::string& name, const std::string& filter) {
  if (filter.empty()) return true; std::string e = fs::ext(name); std::stringstream ss(filter); std::string f;
  while (std::getline(ss, f, ',')) { while (!f.empty() && (f[0] == ' ' || f[0] == '*')) f.erase(0, 1); if (f == e) return true; }
  return false;
}
static void drawResDialog() {
  if (!s_rd.active) return;
  if (!s_rd.open) { ImGui::OpenPopup("###resdlg"); s_rd.open = true; }
  ImGui::SetNextWindowSize({560 * ui::scale(), 440 * ui::scale()}, ImGuiCond_Appearing);
  bool keep = true;
  if (ImGui::BeginPopupModal((s_rd.title + "###resdlg").c_str(), &keep)) {
    ImGui::TextDisabled("Путь:"); ImGui::SameLine(); ImGui::TextUnformatted(s_rd.dir.c_str());
    // SameLine только когда кнопка «Наверх» есть: иначе список файлов вставал в ту же строку и сжимался в узкую полоску
    if (s_rd.dir != "res://") ImGui::SameLine(ImGui::GetContentRegionAvail().x - 24 * ui::scale());
    if (s_rd.dir != "res://" && toolButton("up", "ArrowDown", "Наверх")) { std::string d = s_rd.dir.substr(0, s_rd.dir.size() - 1); s_rd.dir = d.substr(0, d.rfind('/') + 1); if (s_rd.dir.size() < 6) s_rd.dir = "res://"; }
    ImGui::BeginChild("files", {0, -ImGui::GetFrameHeightWithSpacing() * 2.2f}, ImGuiChildFlags_Borders);
    for (auto& e : fs::list(project::abs(s_rd.dir))) {
      if (!e.dir && !matchFilter(e.name, s_rd.filter)) continue; if (e.dir && e.name == "export") {}
      ui::image(e.dir ? "Folder" : fileIcon(e.name), 0, e.dir ? IM_COL32(140, 190, 250, 255) : 0xFFFFFFFF); ImGui::SameLine();
      if (ImGui::Selectable(e.name.c_str(), !e.dir && s_rd.name == e.name, ImGuiSelectableFlags_AllowDoubleClick)) {
        if (e.dir) { if (ImGui::IsMouseDoubleClicked(0) || true) s_rd.dir += e.name + "/"; }
        else { s_rd.name = e.name; if (ImGui::IsMouseDoubleClicked(0)) { s_rd.cb(s_rd.dir + s_rd.name); s_rd.active = false; ImGui::CloseCurrentPopup(); } }
      }
    }
    ImGui::EndChild();
    ImGui::SetNextItemWidth(-130 * ui::scale()); bool enter = ImGui::InputText("##name", &s_rd.name, ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine(); if (s_rd.save && ImGui::Button("Новая папка")) { std::string d = project::abs(s_rd.dir + "new_folder"); fs::mkdirs(d); S.fsGen++; }
    float bw = 110 * ui::scale(); ImGui::SetCursorPosX(ImGui::GetWindowWidth() - bw * 2 - 20 * ui::scale());
    bool ok = ImGui::Button(s_rd.save ? "Сохранить" : "Открыть", {bw, 0}) || enter; ImGui::SameLine(); bool cancel = ImGui::Button("Отмена", {bw, 0});
    if (ok && !s_rd.name.empty()) {
      std::string n = s_rd.name; if (s_rd.save && !s_rd.filter.empty() && fs::ext(n).empty()) n += s_rd.filter.substr(s_rd.filter.find('.'), s_rd.filter.find(',') == std::string::npos ? std::string::npos : s_rd.filter.find(',') - s_rd.filter.find('.'));
      std::string p = s_rd.dir + n; auto cb = s_rd.cb; s_rd.active = false; ImGui::CloseCurrentPopup();
      if (s_rd.save && fs::exists(project::abs(p))) ask("Файл существует", "Файл " + p + " уже есть. Заменить?", {"Заменить", "Отмена"}, [cb, p](int b) { if (b == 0) cb(p); });
      else cb(p);
    }
    if (cancel) { s_rd.active = false; ImGui::CloseCurrentPopup(); }
    ImGui::EndPopup();
  }
  if (!keep) s_rd.active = false;
}
static void drawAsks() {
  if (s_asks.empty()) return;
  Ask& a = s_asks.front();
  if (!a.open) { ImGui::OpenPopup(("###ask" + std::to_string((uintptr_t)&a)).c_str()); a.open = true; }
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
  ImGui::SetNextWindowSizeConstraints({360 * ui::scale(), 0}, {720 * ui::scale(), 600 * ui::scale()});
  if (ImGui::BeginPopupModal((a.title + "###ask" + std::to_string((uintptr_t)&a)).c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::PushTextWrapPos(640 * ui::scale()); ImGui::TextUnformatted(a.text.c_str()); ImGui::PopTextWrapPos(); ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    int hit = -1; float bw = 120 * ui::scale(); float total = a.buttons.size() * (bw + 6);
    ImGui::SetCursorPosX(std::max(8.f, ImGui::GetWindowWidth() - total - 8));
    for (size_t i = 0; i < a.buttons.size(); i++) { if (i) ImGui::SameLine(); if (ImGui::Button(a.buttons[i].c_str(), {bw, 0})) hit = (int)i; }
    if (a.buttons.size() == 1 && ImGui::IsKeyPressed(ImGuiKey_Enter)) hit = 0;
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) hit = (int)a.buttons.size() - 1;
    if (hit >= 0) { ImGui::CloseCurrentPopup(); ImGui::EndPopup(); auto cb = a.cb; s_asks.erase(s_asks.begin()); if (cb) cb(hit); return; }
    ImGui::EndPopup();
  } else if (a.open) s_asks.erase(s_asks.begin());
}

// список файлов проекта
static std::vector<std::string> s_files; static double s_filesT = -10; static uint64_t s_filesGen = ~0ull;
std::vector<std::string> projectFiles(const std::string& filter) {
  if (S.time - s_filesT > 2 || s_filesGen != S.fsGen) {
    s_files.clear(); s_filesT = S.time; s_filesGen = S.fsGen;
    std::function<void(const std::string&, const std::string&)> rec = [&](const std::string& a, const std::string& r) {
      for (auto& e : fs::list(a)) { if (e.name == "export" && r == "res://") continue; if (e.dir) rec(fs::join(a, e.name), r + e.name + "/"); else s_files.push_back(r + e.name); } };
    rec(S.projDir, "res://");
  }
  if (filter.empty()) return s_files; std::vector<std::string> r; for (auto& f : s_files) if (matchFilter(f, filter)) r.push_back(f); return r;
}
bool quickPick(const char* id, const std::string& filter, std::string& out) {
  bool r = false; static std::string q;
  ImGui::SetNextWindowSize({420 * ui::scale(), 360 * ui::scale()}, ImGuiCond_Appearing);
  if (ImGui::BeginPopup(id)) {
    if (ImGui::IsWindowAppearing()) { q.clear(); ImGui::SetKeyboardFocusHere(); }
    ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##q", "Поиск…", &q);
    ImGui::BeginChild("l", {0, 0});
    for (auto& f : projectFiles(filter)) {
      if (!q.empty()) { std::string a = f, b = q; for (auto& c : a) c = (char)tolower((unsigned char)c); for (auto& c : b) c = (char)tolower((unsigned char)c); if (a.find(b) == std::string::npos) continue; }
      ui::image(fileIcon(f)); ImGui::SameLine(); if (ImGui::Selectable(f.c_str())) { out = f; r = true; ImGui::CloseCurrentPopup(); }
    }
    ImGui::EndChild(); ImGui::EndPopup();
  }
  return r;
}
void importExternal(const std::vector<std::string>& paths, const std::string& toRes) {
  int n = 0;
  for (auto& p : paths) {
    std::string dst = project::abs(toRes) + "/" + fs::filename(p);
    if (fs::isDir(p)) { std::function<void(const std::string&, const std::string&)> rec = [&](const std::string& a, const std::string& b) {
        for (auto& e : fs::list(a)) { if (e.dir) rec(fs::join(a, e.name), fs::join(b, e.name)); else if (fs::copyFile(fs::join(a, e.name), fs::join(b, e.name))) n++; } }; rec(p, dst); }
    else if (fs::copyFile(p, dst)) n++;
    // FBX, OBJ, DAE, …: файлы, которые модель читает (.mtl, текстуры), — рядом с ней; лежавшие вне папки модели — прямо к ней
    if (imp::isForeign(p) && !fs::isDir(p)) { std::vector<uint8_t> b, glb; std::vector<std::string> deps; std::string e; imp::Opt o; o.deps = &deps;
      std::string sdir = fs::normalize(fs::parent(p));
      if (fs::readBytes(p, b) && imp::toGlb(fs::normalize(p), b, glb, e, nullptr, o)) for (auto& d : deps) { std::string src = fs::normalize(d);
          std::string rel = src.rfind(sdir + "/", 0) == 0 && src.find("/../") == std::string::npos ? src.substr(sdir.size() + 1) : fs::filename(src);
          std::string to = fs::join(fs::parent(dst), rel); if (fs::exists(to)) continue; fs::mkdirs(fs::parent(to)); if (fs::copyFile(src, to)) n++; }
      else logf("импорт %s: %s", p.c_str(), e.c_str()); }
    // glTF: соседние файлы (.bin, текстуры) — тоже
    if (fs::ext(p) == ".gltf") { std::string t; if (fs::readText(p, t)) { size_t i = 0; while ((i = t.find("\"uri\"", i)) != std::string::npos) { size_t a = t.find('"', t.find(':', i) + 1), b = t.find('"', a + 1);
          std::string u = t.substr(a + 1, b - a - 1); i = b; if (u.rfind("data:", 0) == 0) continue; if (fs::copyFile(fs::join(fs::parent(p), u), fs::join(fs::parent(dst), u))) n++; } } }
  }
  S.fsGen++; logf("Импортировано файлов: %d → %s", n, toRes.c_str());
}

// ---------------- запуск игры ----------------
void play(int mode, const std::string& custom) { rec::abortInEditor();
  if (S.game) stopGame();
  saveScripts(); checkBeforePlay();
  std::string path; std::unique_ptr<Node> sc;
  auto fromTab = [&](const std::string& p) -> bool { for (auto& t : S.tabs) if (t->path == p && t->root) { sc = cloneNode(t->root.get()); return true; } return false; };
  if (mode == 0) {
    if (S.cfg.mainScene.empty() || !fs::exists(project::abs(S.cfg.mainScene))) {
      ask("Главная сцена не выбрана", "Какую сцену запускать при старте игры (F5)? Её можно сменить в «Проект → Настройки проекта».", {"Выбрать текущую", "Выбрать…", "Отмена"}, [](int b) {
        if (b == 0) { SceneTab* t = tab(); if (!t || !t->root) { notice("Сначала создайте сцену."); return; }
          auto go = [t]() { S.cfg.mainScene = t->path; game::saveSettings(S.projDir, S.cfg); play(0); };
          if (t->path.empty()) { resDialog(true, "Сохранить сцену как…", ".tscn", "res://" + snake(t->root->name) + ".tscn", [t, go](const std::string& p) { t->path = p; if (writeTab(t)) go(); }); } else go(); }
        else if (b == 1) resDialog(false, "Главная сцена", ".tscn", "", [](const std::string& p) { S.cfg.mainScene = p; game::saveSettings(S.projDir, S.cfg); play(0); });
      });
      return;
    }
    path = S.cfg.mainScene;
  } else if (mode == 1) { SceneTab* t = tab(); if (!t || !t->root) { notice("Нет сцены для запуска."); return; } commitTab(t, true); sc = cloneNode(t->root.get()); path = t->path; }
  else path = custom;
  if (!sc && !fromTab(path)) { std::string err; sc = loadSceneFile(project::abs(path), &err); if (!sc) { notice("Не удалось загрузить сцену " + path + "\n" + err); return; } }
  auto R = std::make_unique<game::Runtime>(); R->cfg = S.cfg; R->embedded = true;
  logMsg(LogLevel::Info, "=== Запуск: " + (path.empty() ? std::string("несохранённая сцена") : path) + " ===");
  R->start(std::move(sc), path); S.game = std::move(R); S.gameScene = path; S.ws = 3; S.gameFocusReq = true;
}
void stopGame() {
  if (!S.game) return; S.game.reset(); S.remote = false; S.remoteSel = 0; logMsg(LogLevel::Info, "=== Игра остановлена ===");
  if (S.ws == 3) S.ws = 1;
}

// ---------------- вывод ----------------
static void sink(LogLevel lv, const std::string& s) { std::lock_guard<std::mutex> lk(s_logMx); s_logIn.push_back({lv, s, 1}); }
static void flushLog() {
  std::vector<State::Line> in; { std::lock_guard<std::mutex> lk(s_logMx); in.swap(s_logIn); }
  for (auto& l : in) {
    if (!S.log.empty() && S.log.back().text == l.text && S.log.back().lv == l.lv) { S.log.back().count++; continue; }
    S.log.push_back(l); if (l.lv == LogLevel::Error) S.nErr++; if (l.lv == LogLevel::Warning) S.nWarn++;
    S.logToBottom = true;
  }
  if (S.log.size() > 5000) S.log.erase(S.log.begin(), S.log.begin() + 1000);
}
static void openLink(const std::string& text) {   // res://x.lua:12 → открыть скрипт
  size_t p = text.find("res://"); if (p == std::string::npos) return; size_t e = text.find(':', p + 6); std::string f = text.substr(p, e == std::string::npos ? std::string::npos : e - p);
  while (!f.empty() && (f.back() == ' ' || f.back() == '"' || f.back() == ')')) f.pop_back();
  int line = e != std::string::npos ? atoi(text.c_str() + e + 1) : 0;
  if (fs::ext(f) == ".lua") openScript(f, line); else if (fs::ext(f) == ".tscn") openScene(f);
}
void outputPanel() {
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4, 2});
  ImGui::SetNextItemWidth(220 * ui::scale()); ImGui::InputTextWithHint("##fs", "Фильтр сообщений", &S.logSearch); ImGui::SameLine();
  int counts[4] = {}; for (auto& l : S.log) counts[(int)l.lv] += l.count;
  auto filt = [&](int i, const char* icon, const char* tip) { ImGui::SameLine(); char id[16]; snprintf(id, sizeof id, "lf%d", i); if (toolButton(id, icon, tip, S.logShow[i])) S.logShow[i] = !S.logShow[i];
    ImGui::SameLine(0, 2); ImGui::TextDisabled("%d", counts[i]); };
  filt(0, "Info", "Сообщения"); filt(3, "Script", "Вывод скриптов (print)"); filt(1, "StatusWarning", "Предупреждения"); filt(2, "StatusError", "Ошибки");
  ImGui::SameLine(); if (toolButton("clr", "Clear", "Очистить")) { S.log.clear(); S.nErr = S.nWarn = 0; }
  ImGui::PopStyleVar();
  ImGui::BeginChild("log", {0, 0}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
  ImGui::PushFont(ui::fontMono);
  for (size_t i = 0; i < S.log.size(); i++) {
    auto& l = S.log[i]; if (!S.logShow[(int)l.lv]) continue;
    if (!S.logSearch.empty() && l.text.find(S.logSearch) == std::string::npos) continue;
    ImU32 c = l.lv == LogLevel::Error ? IM_COL32(255, 120, 120, 255) : l.lv == LogLevel::Warning ? IM_COL32(255, 214, 120, 255) : l.lv == LogLevel::Script ? IM_COL32(225, 228, 232, 255) : IM_COL32(175, 180, 188, 255);
    if (l.lv == LogLevel::Error || l.lv == LogLevel::Warning) { ui::image(l.lv == LogLevel::Error ? "StatusError" : "StatusWarning", 14 * ui::scale()); ImGui::SameLine(); }
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::ColorConvertU32ToFloat4(c)); ImGui::PushID((int)i);
    std::string t = l.count > 1 ? l.text + "  (×" + std::to_string(l.count) + ")" : l.text;
    if (ImGui::Selectable(t.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick) && ImGui::IsMouseDoubleClicked(0)) openLink(l.text);
    if (l.text.find("res://") != std::string::npos) ui::tooltip("Двойной щелчок — открыть место");
    if (ImGui::BeginPopupContextItem()) { if (ImGui::MenuItem("Копировать")) ImGui::SetClipboardText(l.text.c_str()); ImGui::EndPopup(); }
    ImGui::PopID(); ImGui::PopStyleColor();
  }
  if (S.logToBottom) { ImGui::SetScrollHereY(1); S.logToBottom = false; }
  ImGui::PopFont(); ImGui::EndChild();
}
void debuggerPanel() {
  if (ImGui::BeginTabBar("dbg")) {
    int ne = S.game ? (int)S.game->errors.size() : 0;
    std::string el = "Ошибки" + std::string(ne ? " (" + std::to_string(ne) + ")" : "") + "###errs";
    if (ImGui::BeginTabItem(el.c_str())) {
      if (!S.game) ImGui::TextDisabled("Игра не запущена. Ошибки скриптов появятся здесь во время запуска (F5).");
      else if (S.game->errors.empty()) ImGui::TextDisabled("Ошибок нет.");
      else if (ImGui::BeginTable("e", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupColumn("Время", ImGuiTableColumnFlags_WidthFixed, 60 * ui::scale()); ImGui::TableSetupColumn("Место", ImGuiTableColumnFlags_WidthFixed, 200 * ui::scale());
        ImGui::TableSetupColumn("Ошибка"); ImGui::TableSetupColumn("×", ImGuiTableColumnFlags_WidthFixed, 40 * ui::scale()); ImGui::TableHeadersRow();
        for (size_t i = 0; i < S.game->errors.size(); i++) { auto& e = S.game->errors[i]; ImGui::TableNextRow(); ImGui::PushID((int)i);
          ImGui::TableNextColumn(); ImGui::Text("%.1f", e.time); ImGui::TableNextColumn();
          std::string loc = e.file.empty() ? "—" : e.file + ":" + std::to_string(e.line);
          if (ImGui::Selectable(loc.c_str(), false, ImGuiSelectableFlags_SpanAllColumns) && !e.file.empty()) openScript(e.file, e.line);
          ImGui::TableNextColumn(); ImGui::TextColored({1, .5f, .5f, 1}, "%s", e.msg.c_str()); ImGui::TableNextColumn(); ImGui::Text("%d", e.count); ImGui::PopID(); }
        ImGui::EndTable(); }
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Монитор")) {
      auto st = rnd::lastStats();
      if (ImGui::BeginTable("m", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        auto row = [](const char* k, const std::string& v) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextDisabled("%s", k); ImGui::TableNextColumn(); ImGui::TextUnformatted(v.c_str()); };
        char b[64];
        snprintf(b, sizeof b, "%.0f", 1 / std::max(S.dt, 1e-4f)); row("Кадров в секунду (редактор)", b);
        snprintf(b, sizeof b, "%.2f мс", S.dt * 1000); row("Время кадра", b);
        snprintf(b, sizeof b, "%.2f мс", gpu::gpuMs()); row("Видеокарта", b);
        row("Видеокарта (устройство)", gpu::deviceName);
        if (S.game) { snprintf(b, sizeof b, "%.0f", S.game->fps); row("Игра: кадров в секунду", b);
          row("Игра: объектов", std::to_string(S.game->nodes.size())); row("Игра: тел физики", std::to_string(S.game->world.bodies.size()));
          snprintf(b, sizeof b, "%zu КБ", lapi::memoryKB(S.game.get())); row("Игра: память Lua", b);
          snprintf(b, sizeof b, "%.1f с", S.game->time); row("Игра: время", b); }
        row("Вызовов отрисовки (последний вид)", std::to_string(st.draws)); row("Треугольников", std::to_string(st.tris));
        ImGui::EndTable(); }
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
}
void historyDock() {
  SceneTab* t = tab(); if (!t) { ImGui::TextDisabled("Нет сцены."); return; }
  int cur = (int)t->undo.size();
  ImGui::BeginChild("h");
  if (ImGui::Selectable("Исходное состояние", cur == 0)) undoTo(0);
  for (int i = 0; i < (int)t->undo.size(); i++) { ImGui::PushID(i); if (ImGui::Selectable(t->undo[i].label.c_str(), cur == i + 1)) undoTo(i + 1); ImGui::PopID(); }
  for (int i = (int)t->redo.size() - 1; i >= 0; i--) { ImGui::PushID(1000 + i); ImGui::PushStyleColor(ImGuiCol_Text, ui::v4(ui::col::textDim));
    if (ImGui::Selectable(t->redo[i].label.c_str(), false)) undoTo(cur + (int)t->redo.size() - i); ImGui::PopStyleColor(); ImGui::PopID(); }
  ImGui::EndChild();
}

// ---------------- окна: настройки проекта, экспорт, о программе ----------------
static int s_capture = -1;   // индекс действия, для которого ждём клавишу
static std::string s_wantTab;   // вкладка, которую выбрать при следующем показе окна
void openSettings(const std::string& tab) { S.winSettings = true; s_wantTab = tab; }
static ImGuiTabItemFlags tabSel(const char* id) { if (s_wantTab != id) return 0; s_wantTab.clear(); return ImGuiTabItemFlags_SetSelected; }
static void settingsWindow() {
  if (!S.winSettings) return;
  ImGui::SetNextWindowSize({760 * ui::scale(), 520 * ui::scale()}, ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, {.5f, .5f});
  if (!ImGui::Begin("Настройки проекта###projset", &S.winSettings, ImGuiWindowFlags_NoDocking)) { ImGui::End(); return; }
  bool ch = false; auto& c = S.cfg;
  if (ImGui::BeginTabBar("ps")) {
    if (ImGui::BeginTabItem("Общие", nullptr, tabSel("general"))) {
      if (ImGui::BeginTable("g", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, 220 * ui::scale()); ImGui::TableSetupColumn("v");
        auto row = [](const char* k) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%s", k); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); };
        row("Название"); ch |= ImGui::InputText("##n", &c.name);
        row("Описание"); ch |= ImGui::InputText("##d", &c.description);
        row("Главная сцена"); ImGui::SetNextItemWidth(-34 * ui::scale()); ch |= ImGui::InputText("##ms", &c.mainScene); ImGui::SameLine();
        if (toolButton("pickms", "Load", "Выбрать сцену")) ImGui::OpenPopup("pick_ms"); { std::string o; if (quickPick("pick_ms", ".tscn", o)) { c.mainScene = o; ch = true; } }
        row("Ширина окна"); ch |= ImGui::InputInt("##w", &c.width, 16); row("Высота окна"); ch |= ImGui::InputInt("##h", &c.height, 16);
        row("Полный экран"); ch |= ImGui::Checkbox("##fs", &c.fullscreen);
        row("Частота кадров"); { const int fv[] = {0, -1, -2, 30, 60, 120, 144, 240}; const int nf = 8;
          const char* fn[] = {"Без ограничения", "Вертикальная синхронизация", "G-Sync/FreeSync: на 3 ниже частоты монитора", "Не больше 30", "Не больше 60", "Не больше 120", "Не больше 144", "Не больше 240", "Своё значение"};
          int cur = nf; for (int i = 0; i < nf; i++) if (c.frameLimit == fv[i]) cur = i;
          if (ImGui::Combo("##fl", &cur, fn, nf + 1)) { c.frameLimit = cur < nf ? fv[cur] : 58; ch = true; }
          if (cur == nf) { row("Не больше, кадров/с"); int v = std::max(c.frameLimit, 1); if (ImGui::InputInt("##flv", &v, 1, 10)) { c.frameLimit = std::min(std::max(v, 20), 1000); ch = true; } } }
        ui::tooltip("Без ограничения — столько кадров, сколько тянут видеокарта и процессор (без разрывов картинки, если видеокарта умеет показ MAILBOX).\n"
                    "Вертикальная синхронизация — ровно с частотой монитора, без разрывов; лучший выбор для обычного монитора.\n"
                    "G-Sync/FreeSync — синхронизация и точный ограничитель на 3 кадра ниже частоты монитора (на 60 Гц — 57, на 144 Гц — 141): как связка RTSS + G-Sync,\n"
                    "кадр ровный и без задержки синхронизации. Только для мониторов с переменной частотой — на обычном раз в треть секунды повторится кадр.\n"
                    "«Не больше N» и «Своё значение» — точный ограничитель (сон + ожидание на ядре, точность ~0,02 мс): ровное время кадра, тише вентиляторы");
        row("Ровный шаг времени"); ch |= ImGui::Checkbox("##fp", &c.framePacing);
        ui::tooltip("При ограничении кадров (синхронизация, G-Sync/FreeSync, «Не больше N») время кадра для анимации, скриптов и физики — ровно период,\n"
                    "а не замер часов: дрожание часов и ожиданий на десятые доли миллисекунды не превращается в дрожание движения. Разница с настоящим временем возвращается понемногу");
        row("Статистика кадра в игре"); ch |= ImGui::Checkbox("##fst", &c.frameStats);
        ui::tooltip("Поверх игры: частота кадров, 1% и 0,1% low (средняя частота самых медленных кадров — то, что видно как рывки), худший кадр и график времени кадра");
        row("Счётчик полигонов в игре"); ch |= ImGui::Checkbox("##pc", &c.polyCounter);
        ui::tooltip("В правом нижнем углу запущенной игры (отдельное окно и экспорт): полигонов нарисовано в кадре и всего в сцене.\nДля выпуска игры — выключите. Во вкладке «Игра» редактора счётчик включается в «Вид → Счётчик полигонов»");
        row("Качество графики"); { const char* qn[] = {"Низкое", "Среднее", "Высокое", "Ультра", "Ультра (RT)", "Кино"}; if (ImGui::Combo("##gq", &c.quality, qn, 6)) ch = true;
          ui::tooltip("Ультра (RT) — всё лучами (тени, отражения, непрямой свет и AO): на видеокартах с RT-ядрами (GeForce RTX, Radeon RX 6000 и новее) — аппаратными,\nна остальных — программными (медленнее, та же картинка; выбор — во вкладке «Основы»).\n"
                      "Кино — «Ультра (RT)», и AO, непрямой свет и отражения считаются в полном разрешении (вчетверо больше лучей), геометрия детальнее: для мощных видеокарт и роликов"); }
        ui::tooltip("Высокое и ультра — с виртуальными тенями солнца и объёмным непрямым светом (если включены в сцене); среднее и низкое — быстрее, для слабых видеокарт.\nКластерная геометрия (скалы, крупные модели): ошибка упрощения на экране — до 1 пикселя на высоком и ультра, 2 на среднем, 3 на низком");
        row("Масштаб рендера 3D"); { int pct = (int)std::lround(c.renderScale * 100); if (ImGui::SliderInt("##rs", &pct, 50, 200, "%d%%")) { c.renderScale = pct / 100.f; ch = true; } }
        ui::tooltip("Меньше 100% — игра считает 3D в меньшем разрешении, а временной апскейл (TAAU) собирает полное из нескольких кадров:\n"
                    "67% — режим «Качество» (как у DLSS/FSR): почти без потери чёткости и примерно вдвое меньше пикселей; 58% — «Баланс»; 50% — «Производительность».\n"
                    "Больше 100% — суперсэмплинг: картинка считается крупнее и уменьшается до экрана — чище тонкие детали и края, видеокарта загружена сильнее.\n"
                    "Внутреннее разрешение — не больше 3840×2160 (если экран меньше 4K)");
        row("Динамическое разрешение"); ch |= ImGui::Checkbox("##dr", &c.dynamicRes);
        ui::tooltip("Игра держит целевую частоту кадров: когда видеокарта не успевает, масштаб рендера снижается (шагами по 5%), а запас — тратится на чёткость,\nвплоть до «Масштаба рендера 3D» (в том числе выше 100% — суперсэмплинг). Сглаживание (TAA) сохраняет историю, поэтому смена масштаба не мерцает");
        if (c.dynamicRes) {
          row("Целевая частота кадров"); { const int fv[] = {30, 60, 90, 120, 144}; const char* fn[] = {"30", "60", "90", "120", "144"}; int cur = 1; for (int i = 0; i < 5; i++) if (c.targetFps == fv[i]) cur = i;
            if (ImGui::Combo("##tf", &cur, fn, 5)) { c.targetFps = fv[cur]; ch = true; } }
          row("Наименьший масштаб"); { int pct = (int)std::lround(c.minScale * 100); if (ImGui::SliderInt("##mins", &pct, 25, 100, "%d%%")) { c.minScale = pct / 100.f; ch = true; } }
          ui::tooltip("Ниже этого масштаба динамическое разрешение не опускается. Наибольший — «Масштаб рендера 3D» выше");
        }
        row("Цвет фона (без WorldEnvironment)"); ch |= ImGui::ColorEdit4("##cc", &c.clearColor.x, ImGuiColorEditFlags_NoAlpha);
        ImGui::EndTable();
      }
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Основы", nullptr, tabSel("fundamentals"))) {
      const ImGuiSliderFlags P = ImGuiSliderFlags_NoRoundToFormat | ImGuiSliderFlags_AlwaysClamp; auto& u = c.tune;
      ImGui::TextDisabled("Точные значения: Ctrl+клик или двойной клик по полю — ввести число с клавиатуры. 0 у настроек рендера — как в пресете качества");
      if (ImGui::BeginTable("fu", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, 280 * ui::scale()); ImGui::TableSetupColumn("v");
        auto row = [](const char* k) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%s", k); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); };
        auto sec = [](const char* t) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Spacing(); ImGui::TextUnformatted(t); ImGui::TableNextColumn(); };
        sec("Время");
        row("Скорость времени"); ch |= ImGui::DragFloat("##ts", &c.timeScale, .001f, .0001f, 100, "%.4f×", P | ImGuiSliderFlags_Logarithmic);
        ui::tooltip("Во сколько раз игровое время быстрее настоящего при запуске: 1 — обычно, 0,25 — замедление вчетверо, 2 — вдвое быстрее.\nДвижение, анимации, таймеры и физика идут с этой скоростью. Из Lua — Engine.time_scale");
        row("Наибольший шаг кадра, с"); ch |= ImGui::DragFloat("##md", &c.maxFrameDelta, .0005f, .001f, 1, "%.4f", P);
        ui::tooltip("Если кадр шёл дольше (загрузка, перетаскивание окна), игра продвигается только на это время: 0,1 с — обычно.\nМеньше — после рывка игра не перескакивает вперёд; физика всё равно считает ровными шагами");
        { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TableNextColumn(); const float sv[] = {.25f, .5f, 1, 2};
          for (float x : sv) { char b[16]; snprintf(b, sizeof b, "%g×", x); if (ImGui::SmallButton(b)) { c.timeScale = x; ch = true; } ImGui::SameLine(); } ImGui::NewLine(); }
        sec("Тени солнца");
        row("Разрешение карты теней"); { const int rv[] = {0, 1024, 2048, 4096, 8192, 16384}; const char* rn[] = {"По качеству", "1024", "2048", "4096", "8192", "16384", "Своё значение"};
          int cur = 6; for (int i = 0; i < 6; i++) if (u.shadowRes == rv[i]) cur = i;
          if (ImGui::Combo("##shr", &cur, rn, 7)) { u.shadowRes = cur < 6 ? rv[cur] : 3072; ch = true; }
          if (cur == 6) { row("Разрешение, пикселей"); if (ImGui::InputInt("##shv", &u.shadowRes, 64, 512)) { u.shadowRes = std::min(std::max(u.shadowRes, 512), 16384); ch = true; } } }
        ui::tooltip("Каскадная карта теней солнца (а виртуальные тени уточняют её вблизи). По качеству — 2048, на ультра — 4096.\n8192 и 16384 — резче дальние тени, но много видеопамяти (16384 — 1 ГБ)");
        row("Дальность теней, ×"); ch |= ImGui::DragFloat("##shd", &u.shadowDistScale, .005f, .05f, 20, "%.3f", P);
        ui::tooltip("Множитель дальности теней у всех солнц: меньше — резче тени вблизи, больше — тени дальше от камеры");
        row("Границы каскадов, доли дальности"); { float cs[3] = {u.cascadeSplit[0], u.cascadeSplit[1], u.cascadeSplit[2]};
          if (ImGui::DragFloat3("##csp", cs, .0005f, .005f, .99f, "%.4f", P)) { cs[1] = std::max(cs[1], cs[0] + .005f); cs[2] = std::max(cs[2], cs[1] + .005f); for (int i = 0; i < 3; i++) u.cascadeSplit[i] = std::min(cs[i], .99f); ch = true; } }
        ui::tooltip("Где кончается каждый из 4 каскадов карты теней — доля дальности теней (по умолчанию 0,1 / 0,2 / 0,5).\nПример: дальность 100 м и 0,05 — первый, самый резкий каскад покрывает 5 м от камеры.\nМеньше первое число — резче тени вблизи; больше последнее — дальние тени точнее");
        row("Смещение теней, ×"); ch |= ImGui::DragFloat("##sbs", &u.shadowBiasScale, .001f, 0, 10, "%.3f", P);
        ui::tooltip("Множитель смещения (bias) у всех солнц: меньше — тень прилегает к предмету плотнее (предметы не парят над полом),\nно на наклонных поверхностях могут появиться полосы (shadow acne). Больше — наоборот. 1 — как задано у солнца");
        row("Выборок сглаживания тени"); ch |= ImGui::SliderInt("##stp", &u.shadowTaps, 1, 16, "%d", ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("Сколько раз за пиксель читается карта теней (PCF): 1 — жёсткий пиксельный край, 16 — мягкий и ровный (по умолчанию).\nДальние каскады берут вдвое меньше — TAA добирает остальное");
        row("Шагов контактных теней"); ch |= ImGui::SliderInt("##cst", &u.contactSteps, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("Контактные тени — короткий луч к солнцу по глубине экрана: тени в щелях, под мелкими предметами, у травы.\nБольше шагов — точнее мелкие детали (по умолчанию 10). Включаются в WorldEnvironment → Контактные тени");
        row("Длина контактных теней, ×"); ch |= ImGui::DragFloat("##csl", &u.contactLenScale, .005f, .05f, 20, "%.3f", P);
        ui::tooltip("Обычно длина луча — 5% расстояния до камеры (от 8 см до 1,2 м). Больше — длиннее тени от мелких деталей, но больше ложных теней");
        sec("Геометрия");
        row("Ошибка кластерной геометрии, пикс"); ch |= ImGui::DragFloat("##ge", &u.geomErrorPx, .01f, 0, 16, u.geomErrorPx > 0 ? "%.3f" : "по качеству", P);
        ui::tooltip("На сколько пикселей экрана упрощённая сетка (скалы, крупные модели) может отличаться от полной.\nПо качеству: 1 на высоком и ультра, 0,5 в режиме Кино, 2 на среднем, 3 на низком. 0,25 — почти без упрощения, дороже");
        sec("Уровни детализации (LOD)");
        row("Как выбирать уровень"); { const char* mn[] = {"По размеру на экране (пиксели)", "По расстоянию (метры)", "Всегда один уровень"}; ch |= ImGui::Combo("##lm", &u.lodMode, mn, 3); }
        ui::tooltip("Для моделей с уровнями детализации (LOD0 — полная сетка, LOD1 — проще, LOD2 — ещё проще).\nПо размеру на экране — как в UE5: крупный далёкий объект остаётся детальным, мелкий упрощается раньше; не зависит от разрешения и угла обзора.\nПо расстоянию — как в Godot и Unity: граница в метрах от камеры до центра объекта, одинаковая для всех.\nВсегда один уровень — для проверки, как выглядит каждый LOD");
        if (u.lodMode == 0) {
          row("LOD1, когда объект меньше, пикс"); ch |= ImGui::DragFloat("##l1p", &u.lod1Px, .1f, .5f, 10000, "%.2f", P | ImGuiSliderFlags_Logarithmic);
          ui::tooltip("Радиус описанной сферы объекта на экране (в пикселях высоты кадра 1080p). Меньше этого — LOD1. По умолчанию 90");
          row("LOD2, когда объект меньше, пикс"); ch |= ImGui::DragFloat("##l2p", &u.lod2Px, .1f, .25f, 10000, "%.2f", P | ImGuiSliderFlags_Logarithmic);
          ui::tooltip("Меньше этого — LOD2. По умолчанию 28. Должно быть меньше порога LOD1");
          if (u.lod2Px > u.lod1Px) u.lod2Px = u.lod1Px;
        } else if (u.lodMode == 1) {
          row("LOD1 дальше, м"); ch |= ImGui::DragFloat("##l1d", &u.lod1Dist, .05f, .01f, 1e6f, "%.3f", P | ImGuiSliderFlags_Logarithmic);
          ui::tooltip("Расстояние от камеры до центра объекта, после которого рисуется LOD1. По умолчанию 30 м");
          row("LOD2 дальше, м"); ch |= ImGui::DragFloat("##l2d", &u.lod2Dist, .05f, .01f, 1e6f, "%.3f", P | ImGuiSliderFlags_Logarithmic);
          ui::tooltip("После этого расстояния — LOD2. По умолчанию 80 м. Должно быть больше границы LOD1");
          if (u.lod2Dist < u.lod1Dist) u.lod2Dist = u.lod1Dist;
        } else { row("Уровень"); ch |= ImGui::SliderInt("##lf", &u.lodFixed, 0, 2, "LOD%d", ImGuiSliderFlags_AlwaysClamp); }
        row("Дальность уровней LOD, ×"); ch |= ImGui::DragFloat("##ld", &u.lodDistScale, .005f, .05f, 20, "%.3f", P);
        ui::tooltip("Растягивает все границы сразу: больше — полная сетка держится дальше от камеры, меньше — быстрее");
        row("Сдвиг уровня"); ch |= ImGui::SliderInt("##lb", &u.lodBias, -2, 2, "%+d", ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("+1 — везде на уровень проще (слабые устройства), −1 — на уровень детальнее");
        row("Прореживание травы, дальность ×"); ch |= ImGui::DragFloat("##thn", &u.thinDistScale, .005f, 0, 20, u.thinDistScale > 0 ? "%.3f" : "не прореживать", P);
        ui::tooltip("Трава и рассыпанные объекты (MultiMesh) редеют вдали. Больше — густо дальше от камеры; 0 — не прореживать совсем (дорого)");
        sec("Свет и отражения");
        row("Поправка экспозиции, EV"); ch |= ImGui::DragFloat("##ev", &u.exposureEV, .01f, -10, 10, "%+.3f", P);
        ui::tooltip("Ко всем сценам: +1 — вдвое ярче, −1 — вдвое темнее. Экспозицию отдельной сцены задаёт WorldEnvironment → Тонмаппинг");
        row("Шагов отражений (SSR)"); { int v = u.ssrSteps; if (ImGui::DragInt("##ssr", &v, 1, 0, 1024, v > 0 ? "%d" : "по качеству", ImGuiSliderFlags_AlwaysClamp)) { u.ssrSteps = v; ch = true; } }
        ui::tooltip("Сколько шагов луч отражения делает по экрану: больше — точнее отражения тонких предметов, дороже. По качеству: как в сцене, на ультра — вдвое больше");
        row("Трассировка лучей"); { const char* rn[] = {"Авто", "Всегда программная", "Только аппаратная"};
          if (ImGui::Combo("##rts", &u.rtSoftware, rn, 3)) ch = true; }
        ui::tooltip("Лучи (качество «Ультра (RT)» и WorldEnvironment → Лучи) работают на любой видеокарте с Vulkan 1.3.\nАвто — аппаратные на видеокартах с RT-ядрами (RTX, RX 6000+, Arc), иначе программные: BVH в шейдерах, медленнее, но та же картинка.\nВсегда программная — для проверки, как игра выглядит без RT-ядер. Только аппаратная — без RT-ядер лучи выключаются.\nПрограммные лучи пока не видят скелетные модели (персонажей с костями)");
        sec("Лучи (RT): точность");
        row("Лучи в кадре"); { const char* mn[] = {"По пресету и сцене", "Выключены", "Только тени", "Всё лучами"}; int m = u.rtMode + 1;
          if (ImGui::Combo("##rtm", &m, mn, 4)) { u.rtMode = m - 1; ch = true; } }
        ui::tooltip("По пресету и сцене — «Ультра (RT)» и «Кино» включают всё, иначе как в WorldEnvironment → Лучи.\nТолько тени — тени солнца и ламп лучами (точные, без карт теней), остальное экранное.\nВсё лучами — тени, AO, непрямой свет и отражения — на любом пресете качества");
        row("Лучей непрямого света на пиксель"); ch |= ImGui::SliderInt("##rgr", &u.rtGiRays, 1, 16, "%d", ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("Сколько лучей непрямого света и AO пускается из каждого пикселя за кадр. 1 — по умолчанию (как Lumen: шум убирает накопление по кадрам).\n4–8 — заметно меньше шума и мерцания в движении; стоимость растёт почти линейно");
        row("Лучей отражений на пиксель"); ch |= ImGui::SliderInt("##rrr", &u.rtReflRays, 1, 16, "%d", ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("Для шероховатых отражений: больше лучей — ровнее размытое отражение. Зеркалам всегда хватает одного");
        row("Лучей тени на пиксель"); ch |= ImGui::SliderInt("##rsr", &u.rtShadowRays, 1, 16, "%d", ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("К солнцу и к каждой лампе. Мягкая полутень (размер солнца, радиус лампы) с 1 лучом копится по кадрам;\n4–8 — чистая полутень сразу, без шума в движении");
        row("Накопление, кадров"); ch |= ImGui::DragFloat("##rth", &u.rtHistory, .05f, 0, 128, u.rtHistory > 0 ? "%.1f" : "по умолчанию", P);
        ui::tooltip("Сколько кадров усредняется (непрямой свет, AO, отражения). По умолчанию: непрямой свет — 10, отражения — от 1,7 (гладкие) до 8 (шероховатые).\nБольше — меньше шума, но свет дольше догоняет изменения (шлейф). 1 — без накопления: честный шум текущего кадра");
        row("Шагов луча по экрану"); ch |= ImGui::SliderInt("##rss", &u.rtScreenSteps, 0, 64, u.rtScreenSteps ? "%d" : "сразу по сцене", ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("Перед лучом по сцене непрямой свет проверяет щели по буферу глубины (видно траву и частицы, которых нет в сцене лучей). 8 — по умолчанию");
        row("Дальность непрямого света, м"); ch |= ImGui::DragFloat("##rgd", &u.rtGiDist, .1f, 0, 2000, u.rtGiDist > 0 ? "%.2f" : "из сцены", P | ImGuiSliderFlags_Logarithmic);
        ui::tooltip("Как далеко ищет свет луч непрямого освещения. Дальше — правильнее большие помещения и долины, но дороже. 0 — как в WorldEnvironment (10–500 м)");
        row("Дальность отражений, м"); ch |= ImGui::DragFloat("##rrd", &u.rtReflDist, 1, 1, 20000, "%.1f", P | ImGuiSliderFlags_Logarithmic);
        ui::tooltip("Дальше этого отражается небо (кубкарта). По умолчанию 1000 м");
        row("Отражения лучами до шероховатости"); ch |= ImGui::SliderFloat("##rrm", &u.rtReflRoughMax, 0, 1, "%.3f", P);
        ui::tooltip("Поверхности шероховатее берут отражение из кубкарты (дешевле). 0,75 — по умолчанию, 1 — лучами всё");
        row("Разрешение эффектов"); { const char* rn[] = {"По пресету", "Половинное", "Полное"}; ch |= ImGui::Combo("##fxr", &u.fxRes, rn, 3); }
        ui::tooltip("AO, непрямой свет и отражения: в половинном разрешении в 4 раза дешевле, в полном — резче мелкие детали. По пресету — полное только в «Кино»");
        { float px = 1920.f * 1080.f, fx = u.fxRes == 2 ? px : px / 4; int m = u.rtMode;
          double rays = (m != 0 ? px * u.rtShadowRays : 0) + (m == 2 || m < 0 ? fx * (u.rtGiRays + u.rtReflRays) : 0);
          ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TableNextColumn();
          ImGui::TextDisabled(i18n::tr("При 1080p: ~%.1f млн лучей за кадр (тени солнца; каждая лампа добавляет столько же)").c_str(), rays / 1e6);
          ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TableNextColumn();
          struct Pr { const char* n; int g, r, sh; float h; } pr[] = {{"Быстро", 1, 1, 1, 0}, {"Баланс", 2, 2, 2, 0}, {"Качество", 4, 4, 4, 8}, {"Эталон", 16, 8, 16, 64}};
          for (auto& x : pr) { if (ImGui::SmallButton(x.n)) { u.rtGiRays = x.g; u.rtReflRays = x.r; u.rtShadowRays = x.sh; u.rtHistory = x.h; ch = true; } ImGui::SameLine(); } ImGui::NewLine(); }
        sec("AO и экранный непрямой свет");
        row("Выборок AO"); ch |= ImGui::SliderInt("##aos", &u.ssaoSamples, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("Экранное затенение (SSAO, без лучей): точек на пиксель. 16 — по умолчанию, 32–64 — ровнее в углах");
        row("Выборок непрямого света (SSGI)"); ch |= ImGui::SliderInt("##gis", &u.ssgiSamples, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("Экранный непрямой свет (WorldEnvironment → Непрямой свет: экранный): направлений на пиксель. 12 — по умолчанию");
        ImGui::EndTable();
      }
      ImGui::Spacing();
      if (ImGui::Button("Сбросить основы")) { c.timeScale = 1; c.maxFrameDelta = .1f; u = rnd::Tuning(); ch = true; }
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Физика", nullptr, tabSel("physics"))) {
      const ImGuiSliderFlags P = ImGuiSliderFlags_NoRoundToFormat | ImGuiSliderFlags_AlwaysClamp; auto& q = c.phys;
      if (ImGui::BeginTable("ph", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, 260 * ui::scale()); ImGui::TableSetupColumn("v");
        auto row = [](const char* k) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%s", k); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); };
        auto sec = [](const char* t) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Spacing(); ImGui::TextUnformatted(t); ImGui::TableNextColumn(); };
        sec("Мир");
        row("Гравитация, м/с²"); ch |= ImGui::DragFloat("##gr", &c.gravity, .01f, 0, 1000, "%.4f", P);
        ui::tooltip("Земля — 9,80665; Луна — 1,62; Марс — 3,71; Юпитер — 24,79");
        row("Направление гравитации"); { vec3 d = c.gravityDir; if (ImGui::DragFloat3("##gd", &d.x, .01f, -1, 1, "%.4f", P)) { c.gravityDir = d; ch = true; } }
        ui::tooltip("Вектор (нормализуется при запуске): (0, −1, 0) — вниз. Можно наклонить мир или сделать тяжесть «вбок»");
        { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TableNextColumn(); const struct { const char* n; float g; } pl[] = {{"Земля", 9.80665f}, {"Луна", 1.62f}, {"Марс", 3.721f}, {"Юпитер", 24.79f}, {"Невесомость", 0}};
          for (auto& x : pl) { if (ImGui::SmallButton(x.n)) { c.gravity = x.g; ch = true; } ImGui::SameLine(); } ImGui::NewLine(); }
        sec("Время");
        row("Шагов физики в секунду"); ch |= ImGui::SliderInt("##tps", &c.physicsTps, 10, 1000, "%d Гц", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("Чаще — точнее (быстрые тела, высокие стопки, мелкие детали), но дороже для процессора. 60 — обычно, 120–240 — для точных симуляций");
        row("Наибольшее число шагов за кадр"); ch |= ImGui::SliderInt("##mps", &c.maxPhysicsSteps, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("Если кадр долгий, физика догоняет время несколькими шагами. Больше этого числа — физика замедляется, а не «взрывается»");
        row("Сглаживание физики"); ch |= ImGui::Checkbox("##pi", &c.physInterp);
        ui::tooltip("Когда кадров больше (или меньше), чем шагов физики, положения тел, персонажей и камеры\nмежду шагами интерполируются — движение плавное при любой частоте кадров. Телепорт (скачок больше 5 м) не сглаживается;\nиз Lua — node:reset_physics_interpolation()");
        sec("Решатель");
        row("Подшагов на шаг"); ch |= ImGui::SliderInt("##sub", &q.substeps, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("Главная настройка точности: больше подшагов — жёстче контакты, устойчивее стопки и цепи, меньше проникновение. 4 — обычно, 8–16 — точно");
        row("Итераций решателя"); ch |= ImGui::SliderInt("##it", &q.iterations, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp);
        row("Итераций расслабления"); ch |= ImGui::SliderInt("##rl", &q.relaxIterations, 0, 64, "%d", ImGuiSliderFlags_AlwaysClamp);
        ui::tooltip("Проходы без выталкивания: убирают лишнюю скорость, которую дало исправление проникновения (тела не подпрыгивают)");
        row("Жёсткость контактов, Гц"); ch |= ImGui::DragFloat("##hz", &q.contactHz, .1f, .1f, 1000, "%.3f", P);
        ui::tooltip("Частота «пружины» контакта между подвижными телами (с неподвижными — вдвое выше). Выше — твёрже, но нужно больше подшагов");
        row("Затухание контактов"); ch |= ImGui::DragFloat("##dmp", &q.contactDamping, .05f, 0, 100, "%.3f", P);
        ui::tooltip("1 — критическое затухание; больше — контакт мягко гасит колебания");
        row("Скорость выталкивания, м/с"); ch |= ImGui::DragFloat("##mp", &q.maxPush, .01f, 0, 1000, "%.3f", P);
        ui::tooltip("Наибольшая скорость, с которой тела расталкиваются из проникновения");
        row("Порог упругости, м/с"); ch |= ImGui::DragFloat("##rt", &q.restitutionThreshold, .01f, 0, 100, "%.3f", P);
        ui::tooltip("Отскок («Упругость») действует только при ударе быстрее этой скорости — медленные касания не дрожат");
        row("Запас поиска контактов, м"); ch |= ImGui::DragFloat("##sm", &q.speculativeMargin, .0005f, 0, 10, "%.4f", P);
        ui::tooltip("Контакты ищутся заранее на этом расстоянии — быстрые тела не проходят сквозь тонкие стены");
        row("Предел скорости тел, м/с"); ch |= ImGui::DragFloat("##mlv", &q.maxLinearVelocity, 1, 1, 1e5f, "%.0f", P);
        ui::tooltip("Ни одно тело не разгонится быстрее: защищает от «улёта» при ошибках в сцене");
        sec("Суставы");
        row("Жёсткость суставов, Гц"); ch |= ImGui::DragFloat("##jhz", &q.jointHz, .1f, .1f, 1000, "%.3f", P);
        ui::tooltip("Как сильно суставы (петли, цепи, оси колёс) держат форму. Выше — твёрже, нужно больше подшагов. У каждого сустава можно задать своё");
        row("Затухание суставов"); ch |= ImGui::DragFloat("##jdm", &q.jointDamping, .05f, 0, 100, "%.3f", P);
        ui::tooltip("Гасит дрожание цепей и рэгдоллов; 1 — критическое затухание");
        row("Тёплый старт суставов"); ch |= ImGui::Checkbox("##jws", &q.jointWarmStart);
        ui::tooltip("Суставы начинают с прошлых усилий — длинные цепи и мосты не провисают. Выключите, если цепь «звенит»");
        sec("Засыпание");
        row("Засыпание тел"); ch |= ImGui::Checkbox("##sl", &q.sleeping);
        ui::tooltip("Покоящиеся тела не считаются, пока их не толкнут. Выключите для точных долгих опытов");
        if (q.sleeping) {
          row("Время до сна, с"); ch |= ImGui::DragFloat("##st", &q.sleepTime, .01f, 0, 60, "%.3f", P);
          row("Порог скорости, м/с"); ch |= ImGui::DragFloat("##sv", &q.sleepLinear, .001f, 0, 100, "%.4f", P);
          row("Порог вращения, рад/с"); ch |= ImGui::DragFloat("##sw", &q.sleepAngular, .001f, 0, 100, "%.4f", P);
        }
        ImGui::EndTable();
      }
      ImGui::Spacing();
      if (ImGui::Button("Обычно")) { c.physicsTps = 60; q = phys::Config(); ch = true; } ImGui::SameLine();
      if (ImGui::Button("Точно")) { c.physicsTps = 120; q = phys::Config(); q.substeps = 8; q.iterations = 2; q.relaxIterations = 2; q.contactHz = 60; q.jointHz = 120; ch = true; } ImGui::SameLine();
      if (ImGui::Button("Очень точно")) { c.physicsTps = 240; q = phys::Config(); q.substeps = 16; q.iterations = 4; q.relaxIterations = 2; q.contactHz = 120; q.jointHz = 240; q.speculativeMargin = .01f; ch = true; }
      ui::tooltip("Для симуляций: в 8 раз больше вычислений, чем «Обычно»");
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Карта ввода", nullptr, tabSel("input"))) {
      static std::string newAct;
      ImGui::SetNextItemWidth(260 * ui::scale()); ImGui::InputTextWithHint("##na", "Новое действие", &newAct); ImGui::SameLine();
      if (ImGui::Button("Добавить") && !newAct.empty()) { c.actions.push_back({newAct, {}}); newAct.clear(); ch = true; }
      ImGui::SameLine(); if (ImGui::Button("Сбросить по умолчанию")) { game::defaultActions(c); ch = true; }
      ImGui::TextDisabled("В скриптах: Input.is_action_pressed(\"jump\"), Input.get_vector(\"move_left\", \"move_right\", \"move_forward\", \"move_back\")");
      ImGui::BeginChild("acts", {0, 0}, ImGuiChildFlags_Borders);
      for (size_t i = 0; i < c.actions.size(); i++) {
        auto& a = c.actions[i]; ImGui::PushID((int)i);
        ImGui::AlignTextToFramePadding(); ui::image("Key"); ImGui::SameLine(); ImGui::PushFont(ui::fontBold); ImGui::TextUnformatted(a.first.c_str()); ImGui::PopFont();
        ImGui::SameLine(240 * ui::scale());
        for (size_t k = 0; k < a.second.size(); k++) { ImGui::PushID((int)k); std::string lbl = a.second[k] + "  ×";
          if (ImGui::SmallButton(lbl.c_str())) { a.second.erase(a.second.begin() + k); ch = true; ImGui::PopID(); break; } ui::tooltip("Убрать"); ImGui::SameLine(); ImGui::PopID(); }
        if (ImGui::SmallButton("+ клавиша")) { s_capture = (int)i; ImGui::OpenPopup("cap"); }
        ImGui::SameLine(); if (toolButton("del", "Remove", "Удалить действие")) { c.actions.erase(c.actions.begin() + i); ch = true; ImGui::PopID(); break; }
        if (ImGui::BeginPopup("cap")) {
          ImGui::TextUnformatted("Нажмите клавишу, кнопку мыши или геймпада…"); ImGui::Separator();
          std::string got;
          for (int k = 32; k < 349; k++) if (app::in.pressed(k)) got = game::keyName(k);
          for (int b = 0; b < 5; b++) if (app::in.mpressed(b) && !ImGui::IsAnyItemHovered() && ImGui::IsWindowHovered()) got = game::keyName(600 + b);
          for (int b = 0; b < 15; b++) if (app::in.ppressed(b)) got = game::keyName(700 + b);
          ImGui::TextDisabled("или выберите:"); ImGui::SetNextItemWidth(200 * ui::scale());
          static int pick = 0; auto names = game::allKeyNames();
          if (ImGui::BeginCombo("##pick", names[pick % names.size()].c_str())) { for (size_t q = 0; q < names.size(); q++) if (ImGui::Selectable(names[q].c_str(), (int)q == pick)) pick = (int)q; ImGui::EndCombo(); }
          ImGui::SameLine(); if (ImGui::Button("Добавить##k")) got = names[pick % names.size()];
          if (!got.empty() && s_capture >= 0 && s_capture < (int)c.actions.size()) { auto& v = c.actions[s_capture].second; if (std::find(v.begin(), v.end(), got) == v.end()) v.push_back(got); ch = true; ImGui::CloseCurrentPopup(); }
          ImGui::EndPopup();
        }
        ImGui::Separator(); ImGui::PopID();
      }
      ImGui::EndChild(); ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Автозагрузка", nullptr, tabSel("autoload"))) {
      ImGui::TextWrapped("Скрипты-синглтоны: создаются при запуске игры, живут между сценами и доступны в любом скрипте по имени (например, Game.score).");
      static std::string an, ap;
      ImGui::SetNextItemWidth(160 * ui::scale()); ImGui::InputTextWithHint("##an", "Имя", &an); ImGui::SameLine(); ImGui::SetNextItemWidth(260 * ui::scale()); ImGui::InputTextWithHint("##ap", "res://скрипт.lua", &ap);
      ImGui::SameLine(); if (toolButton("pa", "Load", "Выбрать")) ImGui::OpenPopup("pick_al"); quickPick("pick_al", ".lua", ap);
      ImGui::SameLine(); if (ImGui::Button("Добавить##al") && !an.empty() && !ap.empty()) { c.autoload.push_back({an, ap}); an.clear(); ap.clear(); ch = true; }
      for (size_t i = 0; i < c.autoload.size(); i++) { ImGui::PushID((int)i); ImGui::BulletText("%s  →  %s", c.autoload[i].first.c_str(), c.autoload[i].second.c_str()); ImGui::SameLine();
        if (ImGui::SmallButton("Удалить")) { c.autoload.erase(c.autoload.begin() + i); ch = true; ImGui::PopID(); break; } ImGui::PopID(); }
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
  if (ch) game::saveSettings(S.projDir, c);
  ImGui::End();
}
static std::string s_exportPath; static bool s_embed = true; static std::string s_exportMsg;
// ---- Android (APK) ----
struct AndroidExport {
  std::string path, label, package, versionName = "1.0"; int versionCode = 1, orientation = 0, quality = 1; float renderScale = .75f, sens = 1.f, touchScale = 1.f;
  bool dynRes = true, stats = false, touch = true, joystick = true, look = true, bundledVk = true; int cpuRes = 960;
  bool btn[6] = {true, true, true, false, false, false};
  bool loaded = false; std::string dir;
};
static AndroidExport s_and; static int s_exportTab = 0, s_exportTabReq = -1;
static const struct { int key; const char* label; const char* name; } kTouchBtns[6] = {
  {32, "Прыжок", "Прыжок (Space)"}, {69, "E", "Действие (E)"}, {-1, "Огонь", "Огонь (левая кнопка мыши)"}, {340, "Бег", "Бег (Shift)"}, {-2, "Прицел", "Прицел (правая кнопка мыши)"}, {82, "R", "Перезарядка (R)"}};
static std::string andCfgPath() { return fs::join(S.projDir, ".quanta/android_export.txt"); }
static void andLoad() {
  if (s_and.loaded && s_and.dir == S.projDir) return;
  s_and = AndroidExport(); s_and.loaded = true; s_and.dir = S.projDir;
  std::string name = S.cfg.name.empty() ? std::string("game") : S.cfg.name;
  s_and.label = name; s_and.package = apk::defaultPackage(name); s_and.path = fs::join(fs::join(S.projDir, "export"), name + ".apk");
  std::string t; if (!fs::readText(andCfgPath(), t)) return;
  size_t p = 0;
  while (p < t.size()) {
    size_t e = t.find('\n', p); std::string l = t.substr(p, e == std::string::npos ? std::string::npos : e - p); p = e == std::string::npos ? t.size() : e + 1;
    size_t q = l.find('='); if (q == std::string::npos) continue; std::string k = l.substr(0, q), v = l.substr(q + 1);
    if (k == "path") s_and.path = v; else if (k == "label") s_and.label = v; else if (k == "package") s_and.package = v; else if (k == "version_name") s_and.versionName = v;
    else if (k == "version_code") s_and.versionCode = std::max(1, atoi(v.c_str())); else if (k == "orientation") s_and.orientation = atoi(v.c_str());
    else if (k == "quality") s_and.quality = atoi(v.c_str()); else if (k == "render_scale") s_and.renderScale = (float)atof(v.c_str());
    else if (k == "sensitivity") s_and.sens = (float)atof(v.c_str()); else if (k == "touch_scale") s_and.touchScale = (float)atof(v.c_str());
    else if (k == "dynamic_res") s_and.dynRes = v == "1"; else if (k == "stats") s_and.stats = v == "1"; else if (k == "touch") s_and.touch = v == "1";
    else if (k == "joystick") s_and.joystick = v == "1"; else if (k == "look") s_and.look = v == "1";
    else if (k == "bundled_vulkan") s_and.bundledVk = v == "1"; else if (k == "cpu_res") s_and.cpuRes = std::max(320, std::min(2560, atoi(v.c_str())));
    else if (k.rfind("btn", 0) == 0) { int i = atoi(k.c_str() + 3); if (i >= 0 && i < 6) s_and.btn[i] = v == "1"; }
  }
}
static void andSave() {
  auto& a = s_and; std::string t;
  t += "path=" + a.path + "\nlabel=" + a.label + "\npackage=" + a.package + "\nversion_name=" + a.versionName + "\nversion_code=" + std::to_string(a.versionCode);
  t += "\norientation=" + std::to_string(a.orientation) + "\nquality=" + std::to_string(a.quality) + "\nrender_scale=" + std::to_string(a.renderScale);
  t += "\nsensitivity=" + std::to_string(a.sens) + "\ntouch_scale=" + std::to_string(a.touchScale) + "\ndynamic_res=" + (a.dynRes ? "1" : "0") + "\nstats=" + (a.stats ? "1" : "0");
  t += std::string("\ntouch=") + (a.touch ? "1" : "0") + "\njoystick=" + (a.joystick ? "1" : "0") + "\nlook=" + (a.look ? "1" : "0");
  for (int i = 0; i < 6; i++) t += "\nbtn" + std::to_string(i) + "=" + (a.btn[i] ? "1" : "0");
  t += std::string("\nbundled_vulkan=") + (a.bundledVk ? "1" : "0") + "\ncpu_res=" + std::to_string(a.cpuRes);
  fs::mkdirs(fs::join(S.projDir, ".quanta")); fs::writeText(andCfgPath(), t + "\n");
}
// собрать APK: пак проекта + libquanta.so + настройки; возвращает сообщение для окна
std::string exportAndroid(const std::string& projDir, const game::Settings& cfg, const AndroidExport& a) {
  std::vector<std::string> files;
  for (auto& f : projectFiles()) { std::string rel = f.substr(6); if (rel.rfind(".quanta/", 0) == 0 || rel.rfind("export/", 0) == 0) continue; files.push_back(rel); }
  if (cfg.mainScene.empty()) return "Не выбрана главная сцена.";
  apk::Options o; o.out = a.path; o.package = a.package; o.label = a.label.empty() ? cfg.name : a.label; o.versionCode = a.versionCode; o.versionName = a.versionName;
  o.orientation = a.orientation; o.libPath = apk::libPath(); if (a.bundledVk) o.vulkanPath = apk::bundledVulkanPath();
  if (o.libPath.empty()) return "Нет движка для Android: рядом с Quanta.exe должна быть папка android/arm64-v8a с libquanta.so (она есть в архиве движка — распакуйте архив целиком).";
  std::string tmp = fs::join(projDir, ".quanta/android_game.pck"), err; std::remove(tmp.c_str());
  if (!fs::writePack(tmp, projDir, files, false, &err)) return "Ошибка пака: " + err;
  fs::readBytes(tmp, o.pack); std::remove(tmp.c_str());
  std::string ic = fs::join(projDir, "icon.png");
  if (!fs::exists(ic) || !fs::readBytes(ic, o.iconPng)) { size_t n = 0; const unsigned char* d = quantaAppIcon(&n); o.iconPng.assign(d, d + n); }
  char buf[64]; std::string c = "touch=" + std::string(a.touch ? "1" : "0") + "\njoystick=" + (a.joystick ? "1" : "0") + "\nlook=" + (a.look ? "1" : "0");
  snprintf(buf, sizeof buf, "\nsensitivity=%.2f\nscale=%.2f", a.sens, a.touchScale); c += buf;
  for (int i = 0; i < 6; i++) if (a.btn[i]) c += "\nbutton=" + std::to_string(kTouchBtns[i].key) + ":" + i18n::tr(kTouchBtns[i].label);
  snprintf(buf, sizeof buf, "\nquality=%d\nrender_scale=%.2f\ndynamic_res=%d\nstats=%d\ncpu_res=%d\n", a.quality, a.renderScale, a.dynRes ? 1 : 0, a.stats ? 1 : 0, a.cpuRes); c += buf;
  o.cfg = c;
  if (!apk::build(o, &err)) return "Ошибка: " + err;
  return "Готово: " + a.path + " (" + std::to_string(files.size()) + " файлов проекта" + (o.vulkanPath.empty() ? "" : ", встроенный Vulkan 1.3") + "). Скопируйте APK на устройство и откройте его — Android попросит разрешить установку из этого источника.";
}
void openExport(int tab) { S.winExport = true; s_exportTabReq = tab; }
std::string exportApk(const std::string& out) { andLoad(); AndroidExport a = s_and; if (!out.empty()) a.path = out; return exportAndroid(S.projDir, S.cfg, a); }
static void exportWindow() {
  if (!S.winExport) return;
  ImGui::SetNextWindowSize({680 * ui::scale(), 560 * ui::scale()}, ImGuiCond_FirstUseEver);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, {.5f, .5f});
  if (!ImGui::Begin("Экспорт###export", &S.winExport, ImGuiWindowFlags_NoDocking)) { ImGui::End(); return; }
#ifdef _WIN32
  const char* plat = "Windows (x86_64)"; const char* ext = ".exe";
#else
  const char* plat = "Linux (x86_64)"; const char* ext = "";
#endif
  if (ImGui::BeginTabBar("##exptabs")) {
    if (ImGui::BeginTabItem(plat, nullptr, s_exportTabReq == 0 ? ImGuiTabItemFlags_SetSelected : 0)) { s_exportTab = 0; ImGui::EndTabItem(); }
    if (ImGui::BeginTabItem("Android (APK)", nullptr, s_exportTabReq == 1 ? ImGuiTabItemFlags_SetSelected : 0)) { s_exportTab = 1; ImGui::EndTabItem(); }
    s_exportTabReq = -1;
    ImGui::EndTabBar();
  }
  if (s_exportTab == 0) {
  if (s_exportPath.empty()) s_exportPath = fs::join(fs::join(S.projDir, "export"), (S.cfg.name.empty() ? std::string("game") : S.cfg.name) + ext);
  ui::image("Tools"); ImGui::SameLine(); ImGui::Text("Платформа: %s", plat);
  ImGui::TextDisabled("Игра = исполняемый файл Quanta + данные проекта (сцены, скрипты, ваши модели и текстуры)."); ImGui::Spacing();
  ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Путь:"); ImGui::SameLine(); ImGui::SetNextItemWidth(-110 * ui::scale()); ImGui::InputText("##ep", &s_exportPath); ImGui::SameLine();
  if (ImGui::Button("Выбрать…")) { auto r = pfd::save_file("Экспорт игры", s_exportPath, {"Игра", std::string("*") + ext}).result(); if (!r.empty()) s_exportPath = r; }
  ImGui::Checkbox("Встроить данные в исполняемый файл (один файл)", &s_embed);
  if (!S.cfg.mainScene.empty()) ImGui::TextDisabled("Главная сцена: %s", S.cfg.mainScene.c_str()); else ImGui::TextColored({1, .7f, .4f, 1}, "Главная сцена не выбрана — укажите её в настройках проекта.");
  ImGui::Spacing();
  if (ImGui::Button("Экспортировать проект", {220 * ui::scale(), 0})) {
    saveAll(); std::string err; std::string exe = fs::exePath(); std::string out = s_exportPath;
    std::vector<std::string> files; std::string exportDirRel;
    for (auto& f : projectFiles()) { std::string rel = f.substr(6); if (rel.rfind(".quanta/", 0) == 0) continue; files.push_back(rel); }
    if (S.cfg.mainScene.empty()) s_exportMsg = "Не выбрана главная сцена.";
    else if (!fs::copyFile(exe, out)) s_exportMsg = "Не удалось скопировать " + exe + " → " + out;
    else {
      bool ok = s_embed ? fs::writePack(out, S.projDir, files, true, &err) : fs::writePack(fs::join(fs::parent(out), fs::stem(out) + ".pck"), S.projDir, files, false, &err);
#ifndef _WIN32
      std::string cmd = "chmod +x \"" + out + "\""; if (system(cmd.c_str())) {}
#endif
      s_exportMsg = ok ? "Готово: " + out + " (" + std::to_string(files.size()) + " файлов проекта)" : "Ошибка: " + err;
      logf("Экспорт: %s", s_exportMsg.c_str());
    }
  }
  } else {
    andLoad(); auto& a = s_and; bool ch = false; float lw = 200 * ui::scale();
    auto label = [&](const char* t, const char* tip = nullptr) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(t); if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip); ImGui::SameLine(lw); ImGui::SetNextItemWidth(-1); };
    ImGui::TextDisabled("APK для телефонов и планшетов Android 10 и новее (arm64). Нет Vulkan 1.3 — игра пойдёт на встроенном.");
    ImGui::TextDisabled("Android SDK не нужен: редактор сам собирает и подписывает APK."); ImGui::Spacing();
    ImGui::SeparatorText("Приложение");
    label("Файл APK"); ImGui::SetNextItemWidth(-110 * ui::scale()); ch |= ImGui::InputText("##apkp", &a.path); ImGui::SameLine();
    if (ImGui::Button("Выбрать…##apk")) { auto r = pfd::save_file("APK", a.path, {"APK", "*.apk"}).result(); if (!r.empty()) { a.path = r; if (fs::ext(a.path) != ".apk") a.path += ".apk"; ch = true; } }
    label("Название", "Подпись под значком на рабочем столе Android"); ch |= ImGui::InputText("##apkl", &a.label);
    label("Имя пакета", "Уникальное имя приложения: com.студия.игра (латиница). Одинаковое имя и ключ — новая версия ставится поверх старой с сохранениями"); ch |= ImGui::InputText("##apkpk", &a.package);
    if (!apk::validPackage(a.package)) { ImGui::SameLine(lw); ImGui::TextColored({1, .6f, .4f, 1}, "Нужно вида com.studio.game: латиница, цифры и точки"); ImGui::NewLine(); }
    label("Версия", "Номер сборки (растёт с каждым обновлением) и версия для людей"); ImGui::SetNextItemWidth(110 * ui::scale());
    if (ImGui::InputInt("##apkvc", &a.versionCode)) { a.versionCode = std::max(1, a.versionCode); ch = true; } ImGui::SameLine(); ImGui::SetNextItemWidth(-1); ch |= ImGui::InputText("##apkvn", &a.versionName);
    label("Ориентация экрана"); { const char* on[] = {"Альбомная", "Книжная", "Любая (поворот)"}; ch |= ImGui::Combo("##apko", &a.orientation, on, 3); }
    ImGui::TextDisabled("Значок: icon.png в корне проекта (если нет — значок Quanta)");
    ImGui::SeparatorText("Графика на устройстве");
    label("Качество", "Пресет графики для Android. Мобильные видеокарты слабее настольных: «Среднее» — хороший выбор"); { const char* qn[] = {"Низкое", "Среднее", "Высокое", "Ультра"}; ch |= ImGui::Combo("##apkq", &a.quality, qn, 4); }
    label("Масштаб рендера", "Доля разрешения экрана для 3D: 0,75 — заметно быстрее при почти той же чёткости"); ch |= ImGui::SliderFloat("##apkrs", &a.renderScale, .4f, 1.f, "%.2f");
    label("Динамическое разрешение", "Если кадр не успевает к 60 к/с, разрешение 3D снижается само"); ch |= ImGui::Checkbox("##apkdr", &a.dynRes);
    label("Статистика кадра"); ch |= ImGui::Checkbox("##apkst", &a.stats);
    ImGui::SeparatorText("Vulkan 1.3");
    label("Встроенный Vulkan 1.3", "В APK кладётся программный Vulkan 1.3 (Mesa lavapipe). Если у телефона нет Vulkan 1.3 или драйвер старый, игра запустится на нём: рисует процессор, медленнее видеокарты, качество — «Низкое». С видеокартой Vulkan 1.3 используется она"); ch |= ImGui::Checkbox("##apkvk", &a.bundledVk);
    if (a.bundledVk) {
      ImGui::SameLine(); if (apk::bundledVulkanPath().empty() && !apk::libPath().empty()) ImGui::TextColored({1, .6f, .4f, 1}, "%s", "нет android/arm64-v8a/libvulkan_lvp.so рядом с редактором"); else ImGui::TextDisabled("%s", "+ ~17 МБ к APK");
      label("Кадр без видеокарты", "Длинная сторона кадра (в пикселях) на встроенном Vulkan; система растягивает его на весь экран. Меньше — быстрее"); ch |= ImGui::SliderInt("##apkcr", &a.cpuRes, 480, 1600);
    }
    ImGui::SeparatorText("Сенсорное управление");
    label("Экранное управление", "Кнопки и джойстик поверх игры — игры для клавиатуры и мыши работают на сенсорном экране без переделки. С геймпадом скрывается"); ch |= ImGui::Checkbox("##apkt", &a.touch);
    ImGui::BeginDisabled(!a.touch);
    label("Джойстик слева", "Левый палец: клавиши W A S D и левый стик геймпада"); ch |= ImGui::Checkbox("##apkj", &a.joystick);
    label("Обзор пальцем справа", "Правый палец двигает «мышь» (поворот камеры), короткое касание — щелчок левой кнопкой"); ch |= ImGui::Checkbox("##apklk", &a.look);
    label("Чувствительность обзора"); ch |= ImGui::SliderFloat("##apks", &a.sens, .2f, 3.f, "%.1f");
    label("Размер кнопок"); ch |= ImGui::SliderFloat("##apkbs", &a.touchScale, .6f, 1.6f, "%.1f");
    label("Кнопки");
    ImGui::BeginGroup(); for (int i = 0; i < 6; i++) { ch |= ImGui::Checkbox(kTouchBtns[i].name, &a.btn[i]); if (i % 2 == 0) ImGui::SameLine(lw * 1.25f); } ImGui::EndGroup();
    ImGui::EndDisabled();
    if (!a.touch) ImGui::TextDisabled("Без экранного управления касание работает как левая кнопка мыши (для игр с меню и кнопками).");
    ImGui::Spacing();
    if (!S.cfg.mainScene.empty()) ImGui::TextDisabled("Главная сцена: %s", S.cfg.mainScene.c_str()); else ImGui::TextColored({1, .7f, .4f, 1}, "Главная сцена не выбрана — укажите её в настройках проекта.");
    bool haveLib = !apk::libPath().empty();
    if (!haveLib) ImGui::TextColored({1, .6f, .4f, 1}, "Нет движка для Android (android/arm64-v8a/libquanta.so рядом с редактором)");
    ImGui::BeginDisabled(!haveLib || !apk::validPackage(a.package));
    if (ImGui::Button("Собрать APK", {220 * ui::scale(), 0})) {
      saveAll(); andSave(); s_exportMsg = exportAndroid(S.projDir, S.cfg, a); logf("Экспорт Android: %s", s_exportMsg.c_str());
      if (s_exportMsg.rfind("Готово", 0) == 0) { a.versionCode++; andSave(); }   // следующая сборка — следующий номер (для обновления поверх)
    }
    ImGui::EndDisabled();
    ImGui::SameLine(); ImGui::TextDisabled("Подпись: свой ключ (создаётся при первой сборке)");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s\n%s", "Файл ключа — храните его: обновление ставится поверх, только если подписано тем же ключом", apk::keyPath().c_str());
    if (ch) andSave();
  }
  if (!s_exportMsg.empty()) ImGui::TextWrapped("%s", s_exportMsg.c_str());
  ImGui::End();
}
static const char* kDonateHint = "donationalerts.com/r/quanta_engine";
static void aboutWindow() {
  if (!S.winAbout) return;
  ImGui::SetNextWindowSize({520 * ui::scale(), 0}); ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
  if (ImGui::Begin("О Quanta Engine###about", &S.winAbout, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse)) {
    ui::image("LogoBig", 96 * ui::scale()); ImGui::SameLine(); ImGui::BeginGroup(); ImGui::PushFont(ui::fontTitle); ImGui::TextUnformatted("Quanta Engine"); ImGui::PopFont();
    ImGui::TextDisabled("3D-движок и редактор"); ImGui::Text("Рендер: Vulkan 1.3 (%s)", gpu::deviceName.c_str()); ImGui::TextUnformatted("Скрипты: Lua 5.4"); ImGui::EndGroup();
    ImGui::Separator();
    ImGui::TextWrapped("Сторонние компоненты: Dear ImGui, ImGuiZMO / ImGuizmo, ImGuiColorTextEdit, Lua 5.4 (MIT), GLFW (zlib), stb, cgltf (MIT), "
                       "portable-file-dialogs (WTFPL), miniaudio, шрифты Noto Sans и JetBrains Mono (SIL OFL).");
    ImGui::Separator();
    ImGui::TextWrapped("Quanta бесплатный. Если движок вам нравится, поддержите его развитие донатом.");
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.86f, .36f, .22f, 1.f)); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.95f, .45f, .3f, 1.f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(.75f, .3f, .18f, 1.f)); ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
    if (ImGui::Button("Поддержать проект на DonationAlerts", {-1, 0})) openDonate();
    ImGui::PopStyleColor(4);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", kDonateHint);
  }
  ImGui::End();
}

// ---------------- меню и верхняя панель ----------------
// пять меню без повторов; справа от них в той же строке — сохранение, запуск игры и поиск команд (shell.cpp)
void toProjectManager() {
  if (std::any_of(S.tabs.begin(), S.tabs.end(), [](auto& x) { return x->dirty() && x->root; }) || scriptsDirty())
    ask("Несохранённые изменения", "Сохранить изменения перед выходом в список проектов?", {"Сохранить", "Не сохранять", "Отмена"}, [](int b) { if (b == 0) saveAll(); if (b < 2) S.manager = true; });
  else S.manager = true;
}
static void mainMenu() {
  float s = ui::scale();
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {8 * s, 8 * s});
  if (ImGui::BeginMainMenuBar()) {
    ImGui::PopStyleVar(); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {6 * s, 4 * s});
    { // логотип и название слева (раньше — значок 20 пикселей, его не было заметно); щелчок — «О Quanta Engine»
      ImVec2 p = ImGui::GetCursorScreenPos(), wp = ImGui::GetWindowPos(); float h = ImGui::GetWindowHeight(), is = 26 * s;
      ImGui::PushFont(ui::fontBold); float tw = ImGui::CalcTextSize("Quanta").x; ImGui::PopFont();
      float bw = 4 * s + is + 7 * s + tw + 8 * s;
      ImGui::SetCursorScreenPos({p.x, wp.y}); bool clicked = ImGui::InvisibleButton("##brand", {bw, h}); bool hv = ImGui::IsItemHovered();
      ui::tooltip("Quanta Engine — о движке");
      ImDrawList* dl = ImGui::GetWindowDrawList(); ui::Icon ic = ui::icon("Logo");
      if (hv) dl->AddRectFilled({p.x, wp.y + 3 * s}, {p.x + bw, wp.y + h - 3 * s}, IM_COL32(255, 255, 255, 14), 6 * s);
      if (ic.ok) dl->AddImage(ic.tex, {p.x + 4 * s, wp.y + (h - is) * .5f}, {p.x + 4 * s + is, wp.y + (h + is) * .5f}, ic.uv0, ic.uv1);
      ImGui::PushFont(ui::fontBold); dl->AddText({p.x + 4 * s + is + 7 * s, wp.y + (h - ImGui::GetFontSize()) * .5f}, hv ? ui::col::accent : ui::col::text, "Quanta"); ImGui::PopFont();
      if (clicked) S.winAbout = true;
      ImGui::SetCursorScreenPos({p.x + bw + 4 * s, p.y}); }
    ImGui::PopStyleVar(); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {8 * s, 7 * s});
    SceneTab* t = tab(); bool sel = selected() != nullptr, running = S.game != nullptr;
    if (ImGui::BeginMenu("Сцена")) {
      if (ImGui::MenuItem("Новая сцена", "Ctrl+N")) newScene();
      if (ImGui::MenuItem("Открыть сцену…", "Ctrl+O")) resDialog(false, "Открыть сцену", ".tscn", "", [](const std::string& p) { openScene(p); });
      if (ImGui::MenuItem("Быстро открыть сцену или скрипт…", "Ctrl+Shift+O")) S.winQuickOpen = true;
      if (ImGui::BeginMenu("Недавние сцены", !S.recentScenes.empty())) { for (auto& r : S.recentScenes) if (ImGui::MenuItem(r.c_str())) { std::string x = r; openScene(x); break; } ImGui::EndMenu(); }
      ImGui::Separator();
      if (ImGui::MenuItem("Сохранить", "Ctrl+S", false, t && t->root)) saveTab(t, false);
      if (ImGui::MenuItem("Сохранить как…", "Ctrl+Shift+S", false, t && t->root)) saveTab(t, true);
      if (ImGui::MenuItem("Сохранить все", "Ctrl+Shift+Alt+S")) saveAll();
      ImGui::Separator();
      if (ImGui::MenuItem("Закрыть сцену", "Ctrl+Shift+W")) closeTab(S.cur);
      ImGui::Separator();
      if (ImGui::MenuItem("Выйти в список проектов")) toProjectManager();
      if (ImGui::MenuItem("Выйти", "Ctrl+Q")) requestClose();
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Правка")) {
      if (ImGui::MenuItem("Отменить", "Ctrl+Z", false, t && (!t->undo.empty() || t->pending))) undo();
      if (ImGui::MenuItem("Повторить", "Ctrl+Shift+Z", false, t && !t->redo.empty())) redo();
      ImGui::Separator();
      if (ImGui::MenuItem("Вырезать", "Ctrl+X", false, sel)) copySelection(true);
      if (ImGui::MenuItem("Копировать", "Ctrl+C", false, sel)) copySelection(false);
      if (ImGui::MenuItem("Вставить", "Ctrl+V", false, t && t->root)) pasteNodes();
      if (ImGui::MenuItem("Дублировать", "Ctrl+D", false, sel)) duplicateSelection();
      if (ImGui::MenuItem("Удалить", "Del", false, sel)) deleteSelection();
      ImGui::Separator();
      if (ImGui::MenuItem("Добавить объект…", "Ctrl+A", false, t != nullptr)) openCreateDialog(t && t->root ? 0 : 1, selected());
      if (ImGui::MenuItem("Добавить экземпляр сцены…", "Ctrl+Shift+A", false, t != nullptr)) requestInstance();
      if (ImGui::MenuItem("Прикрепить скрипт…", nullptr, false, sel)) attachScriptDialog(selected());
      if (ImGui::MenuItem("Снять выделение", "Esc", false, sel)) deselect();
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Вид")) {
      ImGui::TextDisabled("Рабочая область");
      const char* wsn[] = {"2D", "3D", "Код", "Игра"}; const char* wsk[] = {"Ctrl+F1", "Ctrl+F2", "Ctrl+F3", "Ctrl+F4"};
      for (int i = 0; i < 4; i++) if (ImGui::MenuItem(wsn[i], wsk[i], S.ws == i)) S.ws = i;
      ImGui::Separator();
      if (ImGui::BeginMenu("Панели")) { panelsMenu(); ImGui::EndMenu(); }
      if (ImGui::MenuItem("Все команды…", "Ctrl+Shift+P")) S.winPalette = true;
      ImGui::Separator();
      if (ImGui::MenuItem("Сбросить расположение панелей")) S.resetLayout = true;
      if (ImGui::MenuItem("Полноэкранный режим", "Shift+F11", app::isFullscreen())) app::toggleFullscreen();
      ImGui::Separator();
      if (ImGui::MenuItem("Настройки редактора…")) S.winEditorSettings = true;
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Рендер")) { renderPopupBody(); ImGui::EndMenu(); }   // качество, лучи, отображение, окружение предпросмотра
    if (ImGui::BeginMenu("Проект")) {
      if (ImGui::MenuItem("Запустить игру", "F5")) play(0);
      if (ImGui::MenuItem("Запустить текущую сцену", "F6")) play(1);
      if (ImGui::MenuItem("Пауза", "F7", running && S.game->paused, running)) S.game->paused = !S.game->paused;
      if (ImGui::MenuItem("Остановить", "F8", false, running)) stopGame();
      ImGui::Separator();
      if (ImGui::MenuItem("Импортировать файлы…")) { auto r = pfd::open_file("Импорт в проект", fs::home(), {"Модели и текстуры", std::string(modelFilePatterns()) + " *.png *.jpg *.jpeg *.tga *.bmp *.webp *.dds *.wav *.mp3 *.flac *.lua *.tscn", "Все файлы", "*"}, pfd::opt::multiselect).result(); if (!r.empty()) importExternal(r, S.fsDir); }
      if (ImGui::MenuItem("Открыть папку проекта")) openFolderExternally(S.projDir);
      ImGui::Separator();
      if (ImGui::MenuItem("Настройки проекта…")) S.winSettings = true;
      if (ImGui::MenuItem("Экспорт игры…")) S.winExport = true;
      ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Справка")) {
      if (ImGui::MenuItem("Справка по API (Lua)", "F1")) S.winDocs = true;
      if (ImGui::MenuItem("Первые шаги")) { S.winDocs = true; S.docsFocus = "Первые шаги"; }
      ImGui::Separator(); if (ImGui::MenuItem("О Quanta Engine")) S.winAbout = true;
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, .66f, .52f, 1.f));
      if (ImGui::MenuItem("Поддержать проект (DonationAlerts)")) openDonate();
      ImGui::PopStyleColor();
      ImGui::EndMenu();
    }
    ImGui::PopStyleVar(); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {4 * s, 4 * s});
    menuBarTools();
    ImGui::EndMainMenuBar();
  }
  ImGui::PopStyleVar();
}

// ---------------- горячие клавиши ----------------
static void shortcuts() {
  ImGuiIO& io = ImGui::GetIO(); bool txt = io.WantTextInput;
  auto K = [](ImGuiKeyChord k) { return ImGui::IsKeyChordPressed(k); };
  if (K(ImGuiMod_Ctrl | ImGuiKey_S)) { if (S.ws == 2) saveScripts(); else { saveTab(tab(), false); saveScripts(); } }
  if (K(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S)) saveTab(tab(), true);
  if (K(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiMod_Alt | ImGuiKey_S)) saveAll();
  if (K(ImGuiKey_F9)) rec::toggle();
  if (K(ImGuiKey_F5)) play(0); if (K(ImGuiKey_F6)) play(1); if (K(ImGuiKey_F8)) stopGame(); if (K(ImGuiKey_F7) && S.game) S.game->paused = !S.game->paused;
  if (K(ImGuiMod_Ctrl | ImGuiKey_Q)) requestClose();
  if (K(ImGuiKey_F1)) S.winDocs = true;
  if (K(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_P)) S.winPalette = true;
  if (K(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_F)) openPanel("###search");
  if (K(ImGuiMod_Ctrl | ImGuiKey_GraveAccent)) openPanel("###console");
  if (K(ImGuiMod_Shift | ImGuiKey_F11)) app::toggleFullscreen();
  for (int i = 0; i < 4; i++) if (K(ImGuiMod_Ctrl | (ImGuiKey)(ImGuiKey_F1 + i))) S.ws = i;
  if (txt) return;
  if (K(ImGuiMod_Ctrl | ImGuiKey_N)) newScene();
  if (K(ImGuiMod_Ctrl | ImGuiKey_O)) resDialog(false, "Открыть сцену", ".tscn", "", [](const std::string& p) { openScene(p); });
  if (K(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_O)) S.winQuickOpen = true;
  if (K(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_W)) closeTab(S.cur);
  if (S.ws != 2) { if (K(ImGuiMod_Ctrl | ImGuiKey_Z)) undo(); if (K(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z) || K(ImGuiMod_Ctrl | ImGuiKey_Y)) redo(); }
  if (S.ws <= 1 && !S.remote) {   // как написано в меню «Правка»: и во вьюпорте, а не только в «Иерархии»
    if (K(ImGuiMod_Ctrl | ImGuiKey_A)) openCreateDialog(tab() && tab()->root ? 0 : 1, selected());
    if (K(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_A)) requestInstance();
  }
}

// ---------------- раскладка панелей ----------------
// раскладка Quanta: «Иерархия» во всю высоту слева, «Свойства» и «События» во всю высоту справа,
// снизу под вьюпортом — «Проект» (файлы) и «Журнал». Остальные панели закрыты, но их место задано здесь:
// открытая из «Вид → Панели» панель встаёт вкладкой туда, где ей место
static void buildLayout(ImGuiID id) {
  ImGui::DockBuilderRemoveNode(id); ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace);
  ImGui::DockBuilderSetNodeSize(id, ImGui::GetMainViewport()->WorkSize);
  ImGuiID center = id;
  ImGuiID left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, .17f, nullptr, &center);
  ImGuiID right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, .25f, nullptr, &center);
  ImGuiID bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, .28f, nullptr, &center);
  ImGuiID bottomL = ImGui::DockBuilderSplitNode(bottom, ImGuiDir_Left, .32f, nullptr, &bottom);
  ImGui::DockBuilderDockWindow("Иерархия###scene", left);
  ImGui::DockBuilderDockWindow("Проект###fs", bottomL);
  ImGui::DockBuilderDockWindow("Свойства###insp", right); ImGui::DockBuilderDockWindow("События###node", right); ImGui::DockBuilderDockWindow("История###hist", right);
  ImGui::DockBuilderDockWindow("Рендер###render", right);
  ImGui::DockBuilderDockWindow("Части###parts", bottom); ImGui::DockBuilderDockWindow("Ассеты###assets", bottom); ImGui::DockBuilderDockWindow("Журнал###out", bottom); ImGui::DockBuilderDockWindow("Консоль###console", bottom);
  ImGui::DockBuilderDockWindow("Отладчик###dbg", bottom); ImGui::DockBuilderDockWindow("Поиск###search", bottom); ImGui::DockBuilderDockWindow("Задачи###todo", bottom);
  ImGui::DockBuilderDockWindow("Профайлер###prof", bottom); ImGui::DockBuilderDockWindow("Статистика###stats", bottom); ImGui::DockBuilderDockWindow("Проверка сцены###check", bottom);
  ImGui::DockBuilderDockWindow("###main", center);
  if (ImGuiDockNode* n = ImGui::DockBuilderGetNode(center)) n->LocalFlags |= ImGuiDockNodeFlags_NoTabBar | ImGuiDockNodeFlags_NoDockingOverMe;
  // у вкладки в доке свой номер (TabId окна = GetID("#TAB") внутри окна), а не номер самого окна
  auto tabOf = [](const char* w) { return ImHashStr("#TAB", 0, ImHashStr(w)); };
  if (ImGuiDockNode* n = ImGui::DockBuilderGetNode(right)) n->SelectedTabId = tabOf("Свойства###insp");
  if (ImGuiDockNode* n = ImGui::DockBuilderGetNode(bottom)) n->SelectedTabId = tabOf(S.pParts ? "Части###parts" : "Журнал###out");
  ImGui::DockBuilderFinish(id);
}
static int s_focusFrames = 0;

// ---------------- центральная область ----------------
static void sceneTabs() {
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {10 * ui::scale(), 5 * ui::scale()});
  if (ImGui::BeginTabBar("scenetabs", ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_FittingPolicyScroll | ImGuiTabBarFlags_AutoSelectNewTabs)) {
    int closeIdx = -1;
    for (size_t i = 0; i < S.tabs.size(); i++) {
      SceneTab* t = S.tabs[i].get(); bool open = true;
      std::string lbl = t->name() + (t->dirty() && t->root ? "(*)" : "") + "###t" + std::to_string((uintptr_t)t);
      ImGuiTabItemFlags fl = S.selectTab == (int)i ? ImGuiTabItemFlags_SetSelected : 0; if (t->dirty() && t->root) fl |= ImGuiTabItemFlags_UnsavedDocument;
      if (ImGui::BeginTabItem(lbl.c_str(), &open, fl)) { if (S.selectTab < 0 || S.selectTab == (int)i) S.cur = (int)i; ImGui::EndTabItem(); }
      if (!t->path.empty()) ui::tooltip(t->path.c_str());
      if (ImGui::BeginPopupContextItem()) { if (ImGui::MenuItem("Закрыть")) closeIdx = (int)i; if (ImGui::MenuItem("Сохранить")) saveTab(t, false);
        if (!t->path.empty() && ImGui::MenuItem("Показать в проекте")) { S.fsSel = t->path; S.fsDir = t->path.substr(0, t->path.rfind('/') + 1); } ImGui::EndPopup(); }
      if (!open) closeIdx = (int)i;
    }
    if (ImGui::TabItemButton("+", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip)) newScene(); ui::tooltip("Новая сцена (Ctrl+N)");
    S.selectTab = -1;
    ImGui::EndTabBar();
    if (closeIdx >= 0) closeTab(closeIdx);
  }
  ImGui::PopStyleVar();
}
static void center(VkCommandBuffer c) {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
  bool vis = ImGui::Begin("###main", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNavInputs);
  ImGui::PopStyleVar();
  if (vis) {
    if (S.ws <= 1) { ImGui::SetCursorPos({4, 3}); sceneTabs(); if (S.ws == 1) viewport3d(c); else canvas2d(); }
    else if (S.ws == 2) scriptWorkspace();
    else gameWorkspace(c);
  }
  ImGui::End();
}

// ---------------- быстрое открытие ----------------
static void quickOpen() {
  if (S.winQuickOpen) { ImGui::OpenPopup("quick_open"); S.winQuickOpen = false; }
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
  std::string o; if (quickPick("quick_open", ".tscn,.lua", o)) { if (fs::ext(o) == ".lua") openScript(o); else openScene(o); }
}
// ---------------- настройки редактора (общие для всех проектов: editor_settings.cfg в папке настроек) ----------------
static int s_prefQ = -2, s_prefPolys = -1; static float s_prefScale = -1, s_prefFly = -1; static double s_prefCheck = 0;
static void saveEditorPrefs() {
  std::string o = "ui_scale = " + Var::Float(S.uiScale).text() + "\nvsync = " + (S.vsync ? "true" : "false") + "\nbackground_economy = " + (S.bgEconomy ? "true" : "false") +
                  "\nview_quality = " + std::to_string(S.viewQuality) + "\nview_scale = " + Var::Float(S.viewScale).text() + "\nview_scale_v = 2" + "\nfly_speed = " + Var::Float(S.flySpeed).text() +
                  "\npoly_counter = " + (S.showPolys ? "true" : "false") +
                  "\nnum_decimals = " + std::to_string(S.numDecimals) + "\nangle_decimals = " + std::to_string(S.angDecimals) + "\ndrag_speed = " + Var::Float(S.dragSpeed).text() +
                  "\nall_props = " + (S.allProps ? "true" : "false") + "\nnudge_step = " + Var::Float(S.nudgeT).text() +
                  "\nsnap_move = " + Var::Float(S.snapT).text() + "\nsnap_rotate = " + Var::Float(S.snapR).text() + "\nsnap_scale = " + Var::Float(S.snapS).text() + "\n";
  fs::mkdirs(fs::configDir()); fs::writeText(fs::join(fs::configDir(), "editor_settings.cfg"), o);
  s_prefQ = S.viewQuality; s_prefScale = S.viewScale; s_prefFly = S.flySpeed; s_prefPolys = S.showPolys;
}
static void loadEditorPrefs() {
  static bool done = false; if (done) return; done = true;
  std::string cfg; std::map<std::string, std::string> kv;
  if (fs::readText(fs::join(fs::configDir(), "editor_settings.cfg"), cfg)) { std::stringstream ss(cfg); std::string line;
    while (std::getline(ss, line)) { if (!line.empty() && line.back() == '\r') line.pop_back(); size_t eq = line.find(" = "); if (eq != std::string::npos) kv[line.substr(0, eq)] = line.substr(eq + 3); } }
  auto num = [&](const char* k, float def) { auto it = kv.find(k); return it == kv.end() ? def : (float)atof(it->second.c_str()); };
  if (kv.count("ui_scale")) S.uiScale = num("ui_scale", 1);
  S.vsync = kv["vsync"] == "true"; S.bgEconomy = kv["background_economy"] == "true";
  if (S.viewQuality < 0 && kv.count("view_quality")) S.viewQuality = std::min(std::max((int)num("view_quality", 4), 0), 5);   // --quality из командной строки важнее
  if (S.viewQuality < 0) S.viewQuality = rnd::rtAvailable() && !rnd::rtSoftwareActive() ? 4 : 3;   // по умолчанию — лучшее, что тянет видеокарта
  // --view-scale из командной строки важнее. По умолчанию — 100%: видеокарта рисует столько кадров, сколько может.
  // «Авто» из файлов до 0.8 (там он стоял сам по умолчанию и держал 60 к/с) не переносится — только выбранный заново
  if (S.viewScale < 0) S.viewScale = kv.count("view_scale") && (kv.count("view_scale_v") || num("view_scale", 0) > 0) ? num("view_scale", 1) : 1;
  S.viewScale = S.viewScale <= 0 ? 0.f : clampf(S.viewScale, .5f, 2.f);
  if (kv.count("fly_speed")) S.flySpeed = clampf(num("fly_speed", 4), .2f, 200);
  if (kv.count("poly_counter")) S.showPolys = kv["poly_counter"] == "true";   // нет ключа (настройки до 0.8.1) — счётчик включён
  if (kv.count("num_decimals")) S.numDecimals = clampi((int)num("num_decimals", 4), 0, 7);
  if (kv.count("angle_decimals")) S.angDecimals = clampi((int)num("angle_decimals", 2), 0, 7);
  if (kv.count("drag_speed")) S.dragSpeed = clampf(num("drag_speed", 1), .01f, 10);
  if (kv.count("all_props")) S.allProps = kv["all_props"] == "true";
  if (kv.count("nudge_step")) S.nudgeT = clampf(num("nudge_step", .1f), .0001f, 100);
  if (kv.count("snap_move")) S.snapT = clampf(num("snap_move", 1), .0001f, 1000);
  if (kv.count("snap_rotate")) S.snapR = clampf(num("snap_rotate", 15), .01f, 180);
  if (kv.count("snap_scale")) S.snapS = clampf(num("snap_scale", .1f), .0001f, 100);
  s_prefQ = S.viewQuality; s_prefScale = S.viewScale; s_prefFly = S.flySpeed; s_prefPolys = S.showPolys;
}
static void editorSettings() {
  // качество и масштаб вьюпорта, скорость полёта, счётчик полигонов меняются в других местах — запоминаются через секунду после смены
  if (app::time() > s_prefCheck + 1) { s_prefCheck = app::time(); if (s_prefQ != -2 && (S.viewQuality != s_prefQ || S.viewScale != s_prefScale || S.flySpeed != s_prefFly || (int)S.showPolys != s_prefPolys) && !app::anyDown()) saveEditorPrefs(); }
  if (!S.winEditorSettings) return;
  ImGui::SetNextWindowSize({480 * ui::scale(), 0}); ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
  if (ImGui::Begin("Настройки редактора###edset", &S.winEditorSettings, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoResize)) {
    i18n::languageCombo("Язык интерфейса", 200 * ui::scale());
    ui::tooltip("Language · Тіл · Мова · Sprache · Idioma · Langue · Idioma · Dil");
    float sc = S.uiScale; ImGui::SetNextItemWidth(200 * ui::scale());
    if (ImGui::SliderFloat("Масштаб интерфейса", &sc, .75f, 2.5f, "%.2f")) S.uiScale = sc;
    if (ImGui::IsItemDeactivatedAfterEdit()) saveEditorPrefs();
    ImGui::TextDisabled("Применится после перезапуска редактора.");
    ImGui::SliderFloat("Скорость полёта камеры", &S.flySpeed, .5f, 50, "%.1f м/с");
    ImGui::SeparatorText("Точность");
    { bool ch = false; float w = 200 * ui::scale();
      ImGui::SetNextItemWidth(w); ch |= ImGui::SliderInt("Знаков в числах", &S.numDecimals, 0, 7);
      ui::tooltip("Сколько знаков после запятой показывают поля инспектора (метры, массы, силы…).\nЗначение хранится полностью — показ его не округляет");
      ImGui::SetNextItemWidth(w); ch |= ImGui::SliderInt("Знаков в углах", &S.angDecimals, 0, 7);
      ImGui::SetNextItemWidth(w); ch |= ImGui::SliderFloat("Скорость перетаскивания чисел", &S.dragSpeed, .01f, 10, "×%.2f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_NoRoundToFormat);
      ui::tooltip("Насколько меняется число при перетаскивании мышью.\nВо время перетаскивания: Shift — в 10 раз быстрее, Alt — в 10 раз медленнее.\nCtrl+щелчок по полю — ввести число с клавиатуры");
      ch |= ImGui::Checkbox("Показывать все свойства сразу", &S.allProps);
      ui::tooltip("Выключено — в длинных группах видны первые свойства и изменённые, остальные — по «Ещё N свойств»");
      ImGui::SetNextItemWidth(w); ch |= ImGui::DragFloat("Шаг привязки: перемещение, м", &S.snapT, .005f, .0001f, 1000, "%.4f", ImGuiSliderFlags_NoRoundToFormat | ImGuiSliderFlags_AlwaysClamp);
      ImGui::SetNextItemWidth(w); ch |= ImGui::DragFloat("Шаг привязки: вращение, °", &S.snapR, .05f, .01f, 180, "%.2f", ImGuiSliderFlags_NoRoundToFormat | ImGuiSliderFlags_AlwaysClamp);
      ImGui::SetNextItemWidth(w); ch |= ImGui::DragFloat("Шаг привязки: масштаб", &S.snapS, .001f, .0001f, 100, "%.4f", ImGuiSliderFlags_NoRoundToFormat | ImGuiSliderFlags_AlwaysClamp);
      ImGui::SetNextItemWidth(w); ch |= ImGui::DragFloat("Шаг стрелок без привязки, м", &S.nudgeT, .001f, .0001f, 100, "%.4f", ImGuiSliderFlags_NoRoundToFormat | ImGuiSliderFlags_AlwaysClamp);
      ui::tooltip("Стрелки и PageUp/PageDown во вьюпорте сдвигают выделенное на этот шаг (Shift — ×10, Alt — ×0,1)");
      if (ch && !ImGui::IsMouseDown(0)) saveEditorPrefs(); if (ImGui::IsItemDeactivatedAfterEdit()) saveEditorPrefs(); }
    ImGui::SeparatorText("Производительность");
    if (ImGui::Checkbox("Вертикальная синхронизация", &S.vsync)) { gpu::setVsync(S.vsync); saveEditorPrefs(); }
    ui::tooltip("Выключено (по умолчанию) — редактор рисует столько кадров, сколько тянет видеокарта, без разрывов картинки (показ MAILBOX).\nВключено — не чаще частоты монитора: меньше нагрузка и нагрев");
    if (ImGui::Checkbox("Экономить ресурсы, когда окно не активно", &S.bgEconomy)) saveEditorPrefs();
    ui::tooltip("Выключено (по умолчанию) — редактор в фоне работает на полной скорости.\nВключено — пока окно не в фокусе, не больше 10 кадров в секунду (для ноутбуков)");
    ImGui::TextDisabled("Показ кадров: %s", gpu::presentName());
    { static std::string plan; static bool slow = false; static double at = -10; if (ImGui::GetTime() - at > 3) { plan = app::powerPlan(&slow); at = ImGui::GetTime(); }   // схема меняется редко
      if (!plan.empty()) {
        ImGui::TextDisabled("Электропитание: %s", plan.c_str());
        if (slow) { ImGui::TextColored(ui::v4(IM_COL32(255, 214, 120, 255)), "Экономная схема: ядра засыпают и сбрасывают частоту — отсюда редкие «иглы» во времени кадра.");
#ifdef _WIN32
          if (ImGui::Button("Включить «Высокую производительность»")) { app::setHighPerformancePlan(); at = -10; }
          ui::tooltip("Схема Windows «Высокая производительность»: процессор не сбрасывает частоту между кадрами — ровнее 1% low.\nНа ноутбуке от батареи — быстрее разряд. Вернуть: Панель управления → Электропитание");
#endif
        } } }
    if (ImGui::Button("Сохранить")) saveEditorPrefs();
  }
  ImGui::End();
}

// ---------------- кадр ----------------
static void saveEditorState() {
  if (S.projDir.empty()) return; std::string o;
  for (auto& t : S.tabs) if (!t->path.empty()) o += "open = " + Var::Str(t->path).text() + "\n";
  if (SceneTab* t = tab()) if (!t->path.empty()) o += "current = " + Var::Str(t->path).text() + "\n";
  for (auto& r : S.recentScenes) o += "recent = " + Var::Str(r).text() + "\n";
  o += "workspace = " + std::to_string(S.ws == 3 ? 1 : S.ws) + "\n";
  o += "panels = " + Var::Str(openPanelsList()).text() + "\n";
  fs::writeText(fs::join(S.projDir, ".quanta/editor_state.cfg"), o);
}
bool openProject(const std::string& dir) {
  if (!s_sinkSet) { logSink(sink); s_sinkSet = true; }
  if (!fs::exists(fs::join(dir, "project.quanta"))) return false;
  S.tabs.clear(); S.scripts.clear(); S.game.reset(); S.cur = -1; S.log.clear(); S.nErr = S.nWarn = 0; S.recentScenes.clear(); S.scriptInfo.clear();
  S.projDir = fs::normalize(dir); project::dir = S.projDir; game::loadSettings(S.projDir, S.cfg); S.fsDir = "res://"; S.fsGen++;
  if (!S.view3d) { S.view3d = rnd::newView(); S.gameView = rnd::newView(); S.preview = rnd::newView(); }
  std::string st; std::string current; std::vector<std::string> open; bool panelsSaved = false;
  loadEditorPrefs();
  if (fs::readText(fs::join(S.projDir, ".quanta/editor_state.cfg"), st)) {
    std::stringstream ss(st); std::string line;
    while (std::getline(ss, line)) { size_t eq = line.find(" = "); if (eq == std::string::npos) continue; std::string k = line.substr(0, eq); Var v = Var::parse(line.substr(eq + 3));
      if (k == "open") open.push_back(v.s); else if (k == "current") current = v.s; else if (k == "recent") S.recentScenes.push_back(v.s); else if (k == "workspace") S.ws = clampi((int)v.num(), 0, 2);
      else if (k == "panels") { setOpenPanels(v.s); panelsSaved = true; } }
  }
  if (!panelsSaved) setOpenPanels("node");   // первый запуск проекта или состояние из 0.7 — минимальный набор панелей
  // при открытии проекта возвращаются вкладки прошлого сеанса; если их нет — открывается главная сцена проекта
  S.ws = 1; newScene();
  auto have = [](const std::string& r) { return !r.empty() && fs::exists(project::abs(r)); };
  for (std::string r : open) if (have(r)) openScene(r);
  if (S.tabs.size() == 1 && !S.tabs[0]->root && have(S.cfg.mainScene)) openScene(S.cfg.mainScene);
  if (S.tabs.size() == 1 && !S.tabs[0]->root) { auto rec = S.recentScenes; for (auto& r : rec) if (have(r)) { openScene(r); break; } }
  if (have(current)) openScene(current);
  glfwSetDropCallback(app::win, [](GLFWwindow*, int n, const char** p) { for (int i = 0; i < n; i++) s_drops.push_back(fs::normalize(p[i])); });
  logMsg(LogLevel::Info, "Quanta Engine — Vulkan, " + gpu::deviceName);
  logMsg(LogLevel::Info, "Проект: " + S.cfg.name + " (" + S.projDir + ")");
  pm::addRecent(S.projDir); s_focusFrames = 2;
  return true;
}
std::string title() {
  std::string t = "Quanta Engine"; if (!S.projDir.empty()) t = S.cfg.name + " — " + t;
  if (SceneTab* x = tab()) t = x->name() + (x->dirty() && x->root ? "(*)" : "") + " — " + t; return t;
}
void requestClose() {
  bool dirty = std::any_of(S.tabs.begin(), S.tabs.end(), [](auto& x) { return x->dirty() && x->root; }) || scriptsDirty();
  if (!dirty) { S.quit = true; return; }
  if (S.closeAsked) return; S.closeAsked = true;
  ask("Выход", "Есть несохранённые изменения. Сохранить перед выходом?", {"Сохранить и выйти", "Выйти без сохранения", "Отмена"}, [](int b) {
    S.closeAsked = false; if (b == 0) { saveAll(); bool left = std::any_of(S.tabs.begin(), S.tabs.end(), [](auto& x) { return x->dirty() && x->root && x->path.empty(); }); if (!left) S.quit = true; else notice("Несохранённые новые сцены: сохраните их через «Сцена → Сохранить как…»."); }
    else if (b == 1) S.quit = true; });
}
bool wantsQuit() { return S.quit; }
// ожидание между кадрами редактора. По умолчанию его нет: редактор рисует столько кадров, сколько тянет видеокарта, и в фоне тоже.
// Экономия — только по выбору: «Экономить ресурсы, когда окно не активно» (в фоне до 10 кадров/с) и выключенный «Реалтайм»
// (кадр по вводу и 4 раза в секунду). После ввода ещё ~0,6 с рисуется каждый кадр. Запущенная игра рисуется всегда
double idleWait() {
  if (S.game && !S.game->paused) return 0;
  if (rec::active() || (S.ws == 1 && !S.game && live::previewActive(root()))) return 0;   // живая анимация и запись — каждый кадр
  if (app::anyDown() || app::time() - app::lastInput() < .6) return 0;
  if (!app::focused()) return S.bgEconomy ? .1 : (S.realtime ? 0 : .05);
  if (!S.realtime) return .05;   // без «Реалтайм» — 20 к/с в покое, а не 4: вьюпорт не «замирает»
  return 0;
}
bool wantsManager() { bool r = S.manager; if (r) { saveEditorState(); S.manager = false; S.game.reset(); } return r; }
void shutdown() { saveEditorState(); if (s_prefQ != -2) saveEditorPrefs(); S.game.reset(); }

void frame(VkCommandBuffer c, float dt) {
  S.dt = dt; S.time += dt; flushLog();
  if (!s_drops.empty()) { auto d = s_drops; s_drops.clear(); importExternal(d, S.fsDir); }
  if (S.game && S.game->quit) stopGame();
  if (!S.remote) if (Node* r = root()) { particles::step(r, dt); fluid::step(r, dt, nullptr); }   // частицы и газ видны и в редакторе
  shortcuts();
  mainMenu(); statusBar(); activityBar();
  ImGuiID dsid = ImGui::GetID("QuantaDockspace4");   // новое имя: перегруженная раскладка 0.7 из imgui.ini не подхватывается
  if (!ImGui::DockBuilderGetNode(dsid) || S.resetLayout) { buildLayout(dsid); S.resetLayout = false; s_focusFrames = 2; }
  ImGui::DockSpaceOverViewport(dsid, ImGui::GetMainViewport(), ImGuiDockNodeFlags_None);
  center(c);
  if (ImGui::Begin("Иерархия###scene")) sceneDock(); ImGui::End();
  if (ImGui::Begin("Проект###fs")) fsDock(); ImGui::End();
  if (ImGui::Begin("Свойства###insp")) inspectorDock(); ImGui::End();
  if (S.pNode) { if (ImGui::Begin("События###node", &S.pNode)) nodeDock(); ImGui::End(); }
  if (S.pHistory) { if (ImGui::Begin("История###hist", &S.pHistory)) historyDock(); ImGui::End(); }
  std::string outT = "Журнал" + std::string(S.nErr ? " (" + std::to_string(S.nErr) + ")" : "") + "###out";
  if (ImGui::Begin(outT.c_str())) outputPanel(); ImGui::End();
  std::string dbgT = "Отладчик" + std::string(S.game && !S.game->errors.empty() ? " (" + std::to_string(S.game->errors.size()) + ")" : "") + "###dbg";
  { static size_t seen = 0; size_t ne = S.game ? S.game->errors.size() : 0; if (ne > seen) S.pDebugger = true; seen = ne; }   // новая ошибка в игре — показать отладчик
  if (S.pDebugger) { if (ImGui::Begin(dbgT.c_str(), &S.pDebugger)) debuggerPanel(); ImGui::End(); }
  drawExtraPanels();
  if (s_focusFrames > 0 && --s_focusFrames == 0) {   // выбрать вкладки по умолчанию: «Части» (или «Журнал») снизу, «Свойства» справа
    for (const char* w : {S.pParts ? "Части###parts" : "Журнал###out", "Проект###fs", "Свойства###insp", "Иерархия###scene", "###main"}) ImGui::SetWindowFocus(w);
    // SetWindowFocus вкладку в доке не переключает (выбирается только вкладка последнего окна с фокусом) — просим панель вкладок напрямую
    for (const char* name : {S.pParts ? "Части###parts" : "Журнал###out", "Свойства###insp"})
      if (ImGuiWindow* w = ImGui::FindWindowByName(name))
        if (w->DockNode && w->DockNode->TabBar) w->DockNode->TabBar->NextSelectedTabId = w->TabId;
  }
  // игра обновляется, даже если её вкладка не видна
  if (S.game && S.ws != 3) { game::Runtime::FrameIn fi; fi.dt = dt; fi.size = {800, 450}; S.game->update(fi); }
  rec::tick(dt);
  createDialog(); scriptDialogs(); fsDialogs(); settingsWindow(); exportWindow(); aboutWindow(); editorSettings(); docsWindow(); quickOpen();
  drawResDialog(); drawAsks(); commandPalette();
  commit();
  if (app::shouldClose()) { glfwSetWindowShouldClose(app::win, 0); requestClose(); }
  static double lastSave = 0; if (S.time - lastSave > 10) { lastSave = S.time; saveEditorState(); }
}
void testSetup(int ws, bool playIt) { S.ws = ws; if (playIt) play(1); }
}
namespace ed {
std::string pickExternalFile(const std::string& title, const std::string& patterns) {
  auto r = pfd::open_file(title, fs::home(), {"Файлы", patterns.empty() ? "*" : patterns, "Все файлы", "*"}).result();
  return r.empty() ? std::string() : fs::normalize(r[0]);
}
}
