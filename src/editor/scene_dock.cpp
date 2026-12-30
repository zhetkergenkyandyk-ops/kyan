// Панель «Иерархия»: дерево объектов (иконки, видимость, скрипты, перетаскивание), контекстное меню, диалог «Создать объект»
#include "ed.h"
#include <imgui_internal.h>
#include <algorithm>
#include <cstring>
#include <functional>

namespace ed {
static uint64_t s_renameId = 0; static std::string s_renameBuf; static bool s_renameFocus = false;
static std::string s_filter;
static uint64_t s_scrollTo = 0;
static bool s_openInst = false;
// Действия, меняющие дерево (вырезать, удалить, дублировать, переместить, перетащить), нельзя выполнять,
// пока дерево рисуется: строка обращается к объекту и списку детей после меню. Откладываем до конца кадра панели.
static std::vector<std::function<void()>> s_later;
static void later(std::function<void()> f) { s_later.push_back(std::move(f)); }
static void runLater() { auto q = std::move(s_later); s_later.clear(); for (auto& f : q) f(); }
void requestInstance() { s_openInst = true; }

static bool canHide(const Node* n) { return n->is("Node3D") || n->is("Control"); }
static bool matches(Node* n, const std::string& f) {
  if (f.empty()) return true; std::string a = n->name + " " + n->type, b = f;
  for (auto& c : a) c = (char)tolower((unsigned char)c); for (auto& c : b) c = (char)tolower((unsigned char)c);
  return a.find(b) != std::string::npos;
}
static bool subtreeMatches(Node* n, const std::string& f) { if (matches(n, f)) return true; for (auto& c : n->children) if (subtreeMatches(c.get(), f)) return true; return false; }

static void beginRename(Node* n) { if (!n || n->fromInstance) return; s_renameId = n->id; s_renameBuf = n->name; s_renameFocus = true; }
static void applyRename(Node* n) {
  std::string nm = s_renameBuf; while (!nm.empty() && nm.back() == ' ') nm.pop_back();
  for (char& c : nm) if (c == '/' || c == ':' || c == '.' || c == '@' || c == '"' || c == '%') c = '_';
  s_renameId = 0; if (nm.empty() || nm == n->name) return;
  if (n->parent) { std::string old = n->name; n->name = ""; n->parent->uniqueName(nm); n->name = old; }
  n->name = nm; changed("Переименован объект");
}
static void moveSel(int dir) {
  for (Node* n : topSelection()) { if (!n->parent || n->fromInstance) continue; int i = n->index(), j = i + dir; if (j < 0 || j >= (int)n->parent->children.size()) continue;
    std::swap(n->parent->children[i], n->parent->children[j]); }
  changed("Перемещён объект");
}
static void reparentTo(Node* n, Node* np, int at) {
  if (!n || !np || n == np || n->fromInstance) return;
  for (Node* q = np; q; q = q->parent) if (q == n) return;   // нельзя в собственного потомка
  while (np->fromInstance && np->parent) np = np->parent;
  mat4 G = n->global(); bool sp = n->spatial();
  if (n->parent == np && at >= 0 && n->index() < at) at--;
  auto own = n->detach(); std::string nm = own->name; own->name = ""; np->uniqueName(nm); own->name = nm;
  Node* raw = np->add(std::move(own), at); if (sp && np->spatial()) raw->setGlobal(G); else if (sp) raw->setGlobal(G);
  np->editorExpanded = true;
}
static void dropFiles(const std::string& f, Node* target) {
  std::string e = fs::ext(f);
  if (e == ".tscn") instanceScene(f, target);
  else if (e == ".lua") { if (target) { target->script = f; changed("Прикреплён скрипт"); } }
  else if (isModelFile(f)) { Node* n = addNode("MeshInstance3D", target); if (n) { n->name = fs::stem(f); if (n->parent) { std::string nm = n->name; n->name = ""; n->parent->uniqueName(nm); n->name = nm; }
      n->set("mesh", Var::Int(9)); n->set("mesh_file", Var::Str(f)); n->set("solid", Var::Bool(true)); } }
  else if (e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".tga" || e == ".bmp") { if (target && (target->type == "MeshInstance3D" || target->type == "AutoCharacter3D")) { target->set("albedo_texture", Var::Str(f)); changed("Назначена текстура"); } }
}

void openCreateDialog(int mode, Node* target);
static void contextMenu(Node* n) {
  SceneTab* t = tab(); bool inst = n->fromInstance; bool isRoot = t && n == t->root.get(); uint64_t id = n->id;
  auto self = [id]() { return findId(id); };   // объект мог исчезнуть к моменту выполнения
  if (ImGui::MenuItem("Добавить дочерний объект…", "Ctrl+A")) openCreateDialog(0, n);
  if (ImGui::MenuItem("Добавить экземпляр сцены…", "Ctrl+Shift+A")) s_openInst = true;
  ImGui::Separator();
  if (ImGui::MenuItem("Вырезать", "Ctrl+X", false, !isRoot && !inst)) later([] { copySelection(true); });
  if (ImGui::MenuItem("Копировать", "Ctrl+C")) copySelection(false);
  if (ImGui::MenuItem("Вставить", "Ctrl+V", false, !S.clipboard.empty())) later([] { pasteNodes(); });
  ImGui::Separator();
  if (ImGui::MenuItem("Переименовать", "F2", false, !inst)) beginRename(n);
  if (ImGui::MenuItem("Сменить тип…", nullptr, false, !inst && n->instance.empty())) openCreateDialog(2, n);
  if (n->script.empty()) { if (ImGui::MenuItem("Прикрепить скрипт…", nullptr, false, !inst)) attachScriptDialog(n); }
  else { if (ImGui::MenuItem("Открыть скрипт")) openScript(n->script); if (ImGui::MenuItem("Отсоединить скрипт", nullptr, false, !inst)) { n->script.clear(); n->scriptVars.clear(); changed("Скрипт отсоединён"); } }
  ImGui::Separator();
  if (ImGui::MenuItem("Переместить вверх", "Ctrl+Up", false, !isRoot && !inst)) later([] { moveSel(-1); });
  if (ImGui::MenuItem("Переместить вниз", "Ctrl+Down", false, !isRoot && !inst)) later([] { moveSel(1); });
  if (ImGui::MenuItem("Дублировать", "Ctrl+D", false, !isRoot && !inst)) later([] { duplicateSelection(); });
  if (ImGui::MenuItem("Сделать корнем сцены", nullptr, false, !isRoot && !inst)) later([self] { if (Node* q = self()) makeRoot(q); });
  if (ImGui::MenuItem("Сохранить ветку как сцену…", nullptr, false, !inst)) { Node* nn = n; resDialog(true, "Сохранить ветку как сцену", ".tscn", S.fsDir + n->name + ".tscn", [nn](const std::string& p) { if (findId(nn->id)) saveBranch(nn, p); }); }
  if (!n->instance.empty()) { ImGui::Separator();
    if (ImGui::MenuItem("Открыть сцену экземпляра")) { std::string p = n->instance; later([p] { openScene(p); }); }
    if (ImGui::MenuItem("Сделать локальным (развернуть экземпляр)")) { n->walk([&](Node* q) { q->fromInstance = false; }); n->instance.clear(); changed("Экземпляр сделан локальным"); } }
  if (ImGui::MenuItem("Копировать путь объекта")) ImGui::SetClipboardText(n->path().c_str());
  ImGui::Separator();
  if (ImGui::MenuItem("Удалить объект(ы)", "Del", false, !inst)) later([] { deleteSelection(); });
}

static Node* s_dragOver = nullptr;
static void drawNodeRow(Node* n, int depth, bool remote) {
  if (!s_filter.empty() && !subtreeMatches(n, s_filter)) return;
  float s = ui::scale(); ImGui::PushID((void*)n);
  bool sel = isSelected(n); bool hasKids = false; for (auto& c : n->children) if (!c->freed) hasKids = true;
  bool showKids = n->instance.empty() || remote ? true : n->editorExpanded;  (void)showKids;
  ImVec2 rowMin = ImGui::GetCursorScreenPos(); float rowH = ImGui::GetFrameHeight(); float W = ImGui::GetContentRegionAvail().x;
  // строка выделения
  ImGui::SetNextItemAllowOverlap();
  bool clicked = ImGui::Selectable("##row", sel, ImGuiSelectableFlags_AllowDoubleClick | ImGuiSelectableFlags_SpanAvailWidth, {0, rowH});
  bool hovered = ImGui::IsItemHovered();
  if (clicked) { bool add = ImGui::GetIO().KeyCtrl || ImGui::GetIO().KeyShift; select(n, add); if (ImGui::IsMouseDoubleClicked(0) && !remote) { if (!n->instance.empty() && ImGui::GetIO().KeyAlt) openScene(n->instance); else beginRename(n); } }
  if (s_scrollTo == n->id) { ImGui::SetScrollHereY(.4f); s_scrollTo = 0; }
  if (!remote && ImGui::BeginPopupContextItem("ctx")) { if (!isSelected(n)) select(n); contextMenu(n); std::string o; ImGui::EndPopup(); }
  // перетаскивание
  if (!remote && !n->fromInstance && n->parent && ImGui::BeginDragDropSource()) {
    if (!isSelected(n)) select(n); uint64_t id = n->id; ImGui::SetDragDropPayload("QNODE", &id, sizeof id);
    ui::image(classIcon(n->type)); ImGui::SameLine(); auto ts = topSelection(); if (ts.size() > 1) ImGui::Text("%d объекта(ов)", (int)ts.size()); else { GImGuiTextHookOff++; ImGui::TextUnformatted(n->name.c_str()); GImGuiTextHookOff--; }
    ImGui::EndDragDropSource();
  }
  if (!remote && ImGui::BeginDragDropTarget()) {
    float my = ImGui::GetMousePos().y - rowMin.y; int zone = my < rowH * .25f ? -1 : my > rowH * .75f ? 1 : 0;
    if (!n->parent) zone = 0;
    ImDrawList* dl = ImGui::GetWindowDrawList(); ImU32 lc = ui::col::accent;
    if (zone == 0) dl->AddRect(rowMin, {rowMin.x + W, rowMin.y + rowH}, lc, 2, 0, 2);
    else { float y = zone < 0 ? rowMin.y : rowMin.y + rowH; dl->AddLine({rowMin.x + depth * 14 * s, y}, {rowMin.x + W, y}, lc, 2); }
    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("QNODE")) {
      uint64_t tid = n->id; (void)p;
      later([tid, zone] { Node* n = findId(tid); if (!n) return;
        Node* np = zone == 0 || !n->parent ? n : n->parent; int at = zone == 0 || !n->parent ? -1 : n->index() + (zone > 0 ? 1 : 0);
        auto ts = topSelection(); for (Node* q : ts) { reparentTo(q, np, at); if (at >= 0) at = q->index() + 1; }
        changed("Объекты перемещены"); });
    }
    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("QFILE")) { std::string f((const char*)p->Data, p->DataSize - 1); uint64_t tid = n->id; later([f, tid] { dropFiles(f, findId(tid)); }); }
    ImGui::EndDragDropTarget();
  }
  // содержимое строки
  ImDrawList* dl = ImGui::GetWindowDrawList();
  float x = rowMin.x + 4 * s + depth * 16 * s, cy = rowMin.y + rowH * .5f;
  if (hasKids) {
    ImGui::SetCursorScreenPos({x, rowMin.y}); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});
    ImGui::PushStyleColor(ImGuiCol_Button, 0u); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(255, 255, 255, 25));
    if (ImGui::InvisibleButton("exp", {14 * s, rowH})) { n->editorExpanded = !n->editorExpanded; if (ImGui::GetIO().KeyShift) { bool e = n->editorExpanded; n->walk([e](Node* q) { q->editorExpanded = e; }); } }
    ImGui::PopStyleColor(2); ImGui::PopStyleVar();
    ui::Icon ic = ui::icon(n->editorExpanded ? "ArrowDown" : "ArrowRight"); float is = 12 * s;
    if (ic.ok) dl->AddImage(ic.tex, {x + 1, cy - is * .5f}, {x + 1 + is, cy + is * .5f}, ic.uv0, ic.uv1, IM_COL32(200, 200, 205, 255));
  }
  x += 16 * s;
  { ui::Icon ic = ui::icon(classIcon(n->type)); float is = 16 * s; if (ic.ok) dl->AddImage(ic.tex, {x, cy - is * .5f}, {x + is, cy + is * .5f}, ic.uv0, ic.uv1); x += is + 5 * s; }
  bool vis = !canHide(n) || n->b("visible");
  ImU32 tc = n->fromInstance ? IM_COL32(180, 196, 220, 255) : vis ? ui::col::text : ui::col::textDim;
  if (s_renameId == n->id && !remote) {
    ImGui::SetCursorScreenPos({x - 3 * s, rowMin.y}); ImGui::SetNextItemWidth(std::max(80.f, rowMin.x + W - x - 70 * s));
    if (s_renameFocus) { ImGui::SetKeyboardFocusHere(); s_renameFocus = false; }
    bool done = ImGui::InputText("##ren", &s_renameBuf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    if (done || (ImGui::IsItemDeactivated() && !ImGui::IsKeyPressed(ImGuiKey_Escape))) applyRename(n);
    else if (ImGui::IsKeyPressed(ImGuiKey_Escape)) s_renameId = 0;
  } else {
    GImGuiTextHookOff++;   // имена объектов — данные сцены (по ним get_node), их не переводим
    dl->AddText({x, cy - ImGui::GetFontSize() * .5f}, tc, n->name.c_str());
    float nameW = ImGui::CalcTextSize(n->name.c_str()).x; GImGuiTextHookOff--;
    if (!n->instance.empty() && !remote) { float tw = nameW; ui::Icon ic = ui::icon("InstanceOptions"); float is = 14 * s; if (ic.ok) dl->AddImage(ic.tex, {x + tw + 5 * s, cy - is * .5f}, {x + tw + 5 * s + is, cy + is * .5f}, ic.uv0, ic.uv1); }
  }
  // правые значки: скрипт, сигналы, группы, видимость
  float rx = rowMin.x + W - 4 * s; float bs = 16 * s;
  auto rightIcon = [&](const char* id, const char* icon, const char* tip, ImU32 tint) -> bool {
    rx -= bs + 4 * s; ImGui::SetCursorScreenPos({rx, cy - bs * .5f}); bool r = ImGui::InvisibleButton(id, {bs, bs});
    bool h = ImGui::IsItemHovered(); ui::Icon ic = ui::icon(icon); if (ic.ok) dl->AddImage(ic.tex, {rx, cy - bs * .5f}, {rx + bs, cy + bs * .5f}, ic.uv0, ic.uv1, h ? IM_COL32(255, 255, 255, 255) : tint);
    if (tip) ui::tooltip(tip); return r; };
  if (canHide(n)) { if (rightIcon("vis", vis ? "Visible" : "Hidden", "Показать/скрыть", vis ? IM_COL32(220, 220, 225, 255) : IM_COL32(140, 140, 145, 255))) {
      n->set("visible", Var::Bool(!vis)); if (!remote) changed(vis ? "Объект скрыт" : "Объект показан"); } }
  if (!n->script.empty()) { std::string tip = "Скрипт: " + n->script + "\nЩелчок — открыть"; if (rightIcon("scr", "Script", tip.c_str(), IM_COL32(230, 230, 235, 255))) openScript(n->script); }
  if (!n->conns.empty() && !remote) { std::string tip = "Подключено сигналов: " + std::to_string(n->conns.size()); if (rightIcon("sig", "Signals", tip.c_str(), IM_COL32(230, 230, 235, 255))) { select(n); ImGui::SetWindowFocus("События###node"); } }
  if (!n->groups.empty() && !remote) { std::string tip = "Группы:"; for (auto& g : n->groups) tip += " " + g; if (rightIcon("grp", "Groups", tip.c_str(), IM_COL32(230, 230, 235, 255))) { select(n); ImGui::SetWindowFocus("События###node"); } }
  if (hovered && !remote) { std::string tip = n->name + "\nТип: " + n->type; if (!n->instance.empty()) tip += "\nЭкземпляр: " + n->instance; if (!n->script.empty()) tip += "\nСкрипт: " + n->script;
    std::string d = n->s("editor_description"); if (!d.empty()) tip += "\n\n" + d; ui::tooltip(tip.c_str()); }
  ImGui::SetCursorScreenPos({rowMin.x, rowMin.y + rowH}); ImGui::Dummy({0, 0});
  if (n->editorExpanded || !s_filter.empty()) for (size_t i = 0; i < n->children.size(); i++) { Node* c = n->children[i].get(); if (!c->freed) drawNodeRow(c, depth + 1, remote); }
  ImGui::PopID();
}

static void emptySceneButtons() {
  float s = ui::scale(); ImGui::Spacing(); ImGui::TextDisabled("Создать корневой объект:"); ImGui::Spacing();
  auto big = [&](const char* icon, const char* label, const char* tip) {
    ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x, h = 30 * s;
    bool r = ImGui::Button((std::string("##") + label).c_str(), {w, h}); ui::tooltip(tip);
    ImDrawList* dl = ImGui::GetWindowDrawList(); ui::Icon ic = ui::icon(icon); float is = 16 * s;
    if (ic.ok) dl->AddImage(ic.tex, {p.x + 10 * s, p.y + (h - is) * .5f}, {p.x + 10 * s + is, p.y + (h + is) * .5f}, ic.uv0, ic.uv1);
    dl->AddText({p.x + 34 * s, p.y + (h - ImGui::GetFontSize()) * .5f}, ui::col::text, label); return r; };
  if (big("Node3D", "3D-сцена", "Корень — Node3D: уровень, персонаж, предмет")) { Node* n = addNode("Node3D", nullptr); if (n) n->name = "Сцена"; }
  if (big("Control", "Интерфейс", "Корень — Control: меню, экран интерфейса")) { Node* n = addNode("Control", nullptr); if (n) { n->name = "Интерфейс"; n->set("anchor", Var::Int(9)); } }
  if (big("Node", "Другой объект…", "Выбрать тип корневого объекта")) openCreateDialog(1);
  if (big("Instance", "Экземпляр сцены…", "Начать с копии другой сцены")) ImGui::OpenPopup("root_inst");
  { std::string o; if (quickPick("root_inst", ".tscn", o)) instanceScene(o, nullptr); }
  ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
  ImGui::TextDisabled("Или перетащите .tscn или модель (.glb, .fbx, .obj…) из «Проекта».");
}

void sceneDock() {
  float s = ui::scale(); SceneTab* t = tab();
  bool remote = S.remote && S.game;
  // панель инструментов
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {3 * s, 4 * s});
  if (toolButton("add", "Add", "Добавить дочерний объект (Ctrl+A)")) openCreateDialog(t && t->root ? 0 : 1);
  ImGui::SameLine(); if (toolButton("inst", "Instance", "Добавить экземпляр сцены (Ctrl+Shift+A)") || s_openInst) { ImGui::OpenPopup("inst_pick"); s_openInst = false; }
  { std::string o; if (quickPick("inst_pick", ".tscn", o)) instanceScene(o, nullptr); }
  ImGui::SameLine(); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 52 * s); ImGui::InputTextWithHint("##filter", "Фильтр: имя или тип", &s_filter);
  ImGui::SameLine(); Node* sel = selected();
  if (sel && sel->script.empty()) { if (toolButton("ascr", "ScriptCreate", "Прикрепить скрипт к объекту") && !remote) attachScriptDialog(sel); }
  else if (sel) { if (toolButton("dscr", "ScriptRemove", "Отсоединить скрипт") && !remote) { sel->script.clear(); sel->scriptVars.clear(); changed("Скрипт отсоединён"); } }
  else toolButton("ascr0", "ScriptCreate", "Прикрепить скрипт (выделите объект)");
  ImGui::SameLine(); if (toolButton("more", "GuiTabMenu", "Ещё")) ImGui::OpenPopup("more");
  if (ImGui::BeginPopup("more")) {
    if (ImGui::MenuItem("Развернуть всё")) { if (Node* r = root()) r->walk([](Node* q) { q->editorExpanded = true; }); }
    if (ImGui::MenuItem("Свернуть всё")) { if (Node* r = root()) { r->walk([](Node* q) { q->editorExpanded = false; }); r->editorExpanded = true; } }
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar();
  if (S.game) {   // как в Godot: «Удалённое» / «Локальное» во время игры
    float w = (ImGui::GetContentRegionAvail().x - 4 * s) * .5f;
    if (ImGui::RadioButton("Удалённое", S.remote)) S.remote = true; ui::tooltip("Дерево запущенной игры: можно смотреть и менять свойства на лету");
    ImGui::SameLine(w); if (ImGui::RadioButton("Локальное", !S.remote)) S.remote = false;
  }
  ImGui::Separator();
  ImGui::BeginChild("tree", {0, 0}, ImGuiChildFlags_None);
  if (remote) { if (S.game->scene) drawNodeRow(S.game->scene.get(), 0, true); for (auto& a : S.game->autoloads) drawNodeRow(a.get(), 0, true); }
  else if (!t || !t->root) emptySceneButtons();
  else drawNodeRow(t->root.get(), 0, false);
  runLater();
  // пустое место: снять выделение, приём файлов
  ImGui::Dummy({ImGui::GetContentRegionAvail().x, std::max(40.f, ImGui::GetContentRegionAvail().y)});
  if (ImGui::IsItemClicked(0) && !remote) deselect();
  if (!remote && ImGui::BeginDragDropTarget()) {
    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("QFILE")) { std::string f((const char*)p->Data, p->DataSize - 1); dropFiles(f, root()); }
    if (ImGui::AcceptDragDropPayload("QNODE")) { if (Node* r = root()) { for (Node* q : topSelection()) reparentTo(q, r, -1); changed("Объекты перемещены"); } }
    ImGui::EndDragDropTarget();
  }
  if (!remote && t && t->root && ImGui::BeginPopupContextWindow("bgctx", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems)) {
    if (ImGui::MenuItem("Добавить объект…")) openCreateDialog(0, t->root.get());
    if (ImGui::MenuItem("Вставить", "Ctrl+V", false, !S.clipboard.empty())) pasteNodes();
    ImGui::EndPopup();
  }
  ImGui::EndChild();
  // клавиши, когда панель в фокусе
  if (!remote && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::GetIO().WantTextInput) {
    auto K = [](ImGuiKeyChord k) { return ImGui::IsKeyChordPressed(k); };
    if (K(ImGuiKey_Delete)) deleteSelection();
    if (K(ImGuiMod_Ctrl | ImGuiKey_D)) duplicateSelection();
    if (K(ImGuiMod_Ctrl | ImGuiKey_C)) copySelection(false);
    if (K(ImGuiMod_Ctrl | ImGuiKey_X)) copySelection(true);
    if (K(ImGuiMod_Ctrl | ImGuiKey_V)) pasteNodes();
    if (K(ImGuiKey_F2)) beginRename(selected());
    if (K(ImGuiMod_Ctrl | ImGuiKey_A)) openCreateDialog(t && t->root ? 0 : 1);
    if (K(ImGuiMod_Ctrl | ImGuiKey_UpArrow)) moveSel(-1);
    if (K(ImGuiMod_Ctrl | ImGuiKey_DownArrow)) moveSel(1);
    if (K(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_A)) s_openInst = true;
  }
}

// ---------------- диалог «Создать объект» ----------------
static int s_cMode = -1; static uint64_t s_cTarget = 0; static std::string s_cSearch, s_cSel; static bool s_cOpen = false, s_cFocus = false;
void openCreateDialog(int mode, Node* target) { s_cMode = mode; s_cTarget = target ? target->id : 0; s_cSearch.clear(); s_cOpen = true; s_cFocus = true;
  if (s_cSel.empty()) s_cSel = "Node3D"; if (mode == 2 && target) s_cSel = target->type; }
// строчные буквы для латиницы и кириллицы в UTF-8 (А–Я, Ё)
static std::string lowerRu(std::string t) {
  std::string r; r.reserve(t.size());
  for (size_t i = 0; i < t.size(); i++) { unsigned char c = (unsigned char)t[i];
    if (c == 0xD0 && i + 1 < t.size()) { unsigned char d = (unsigned char)t[i + 1];
      if (d >= 0x90 && d <= 0x9F) { r += (char)0xD0; r += (char)(d + 0x20); i++; continue; }
      if (d >= 0xA0 && d <= 0xAF) { r += (char)0xD1; r += (char)(d - 0x20); i++; continue; }
      if (d == 0x81) { r += (char)0xD1; r += (char)0x91; i++; continue; } }
    r += (char)tolower(c); }
  return r;
}
static bool classMatch(const ClassDef* c) {
  if (s_cSearch.empty()) return true; std::string a = c->name, b = s_cSearch;
  for (auto& x : a) x = (char)tolower((unsigned char)x); for (auto& x : b) x = (char)tolower((unsigned char)x);
  if (a.find(b) != std::string::npos) return true;
  // и по русскому названию и описанию, без учёта регистра
  std::string q = lowerRu(s_cSearch);
  return lowerRu(c->title).find(q) != std::string::npos || lowerRu(c->desc).find(q) != std::string::npos;
}
static bool anyMatch(const ClassDef* c) {
  if (c->creatable && classMatch(c)) return true;
  for (const ClassDef* k : classdb::all()) if (k->parent == c->name && anyMatch(k)) return true; return false;
}
static bool s_cDouble = false;
static void classTree(const ClassDef* c) {
  if (!anyMatch(c)) return;
  std::vector<const ClassDef*> kids; for (const ClassDef* k : classdb::all()) if (k->parent == c->name) kids.push_back(k);
  ImGuiTreeNodeFlags fl = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_DefaultOpen;
  if (kids.empty()) fl |= ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen;
  if (s_cSel == c->name) fl |= ImGuiTreeNodeFlags_Selected;
  if (!s_cSearch.empty()) ImGui::SetNextItemOpen(true);
  bool dim = !c->creatable || !classMatch(c);
  if (dim) ImGui::PushStyleColor(ImGuiCol_Text, ui::v4(ui::col::textDim));
  ui::image(classIcon(c->name)); ImGui::SameLine(0, 4);
  bool open = ImGui::TreeNodeEx(c->name.c_str(), fl, "%s", c->title.c_str());
  if (dim) ImGui::PopStyleColor();
  // щелчок и подсказка — сразу по строке дерева: раньше проверялся последний элемент, то есть серое имя класса справа,
  // и щелчок по самому названию («Статичное тело») ничего не выбирал
  bool clicked = ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen();
  if (clicked && c->creatable) { s_cSel = c->name; if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) s_cDouble = true; }
  ui::tooltip(c->desc.c_str());
  if (c->title != c->name) { ImGui::SameLine(); ImGui::TextDisabled("%s", c->name.c_str()); }
  if (s_cFocus == false && !s_cSearch.empty() && classMatch(c) && c->creatable && !classMatch(classdb::get(s_cSel))) s_cSel = c->name;
  if (open && !kids.empty()) { for (auto* k : kids) classTree(k); ImGui::TreePop(); }
}
void createDialog() {
  if (s_cOpen) { ImGui::OpenPopup("###create"); s_cOpen = false; }
  float s = ui::scale(); ImGui::SetNextWindowSize({860 * s, 560 * s}, ImGuiCond_Appearing);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
  const char* title = s_cMode == 2 ? "Сменить тип объекта###create" : "Создать новый объект###create";
  bool keep = true;
  if (!ImGui::BeginPopupModal(title, &keep)) return;
  bool create = false;
  float leftW = 220 * s;
  ImGui::BeginChild("left", {leftW, -ImGui::GetFrameHeightWithSpacing() * 1.3f});
  sectionHeader("Недавние", "History");
  for (auto& r : S.recentTypes) { ImGui::PushID(r.c_str()); ui::image(classIcon(r)); ImGui::SameLine(); if (ImGui::Selectable(classTitle(r), s_cSel == r, ImGuiSelectableFlags_AllowDoubleClick)) { s_cSel = r; if (ImGui::IsMouseDoubleClicked(0)) create = true; } ImGui::PopID(); }
  if (S.recentTypes.empty()) ImGui::TextDisabled("  пока пусто");
  ImGui::Spacing(); sectionHeader("Часто нужные", "Favorites");
  for (const char* r : {"Node3D", "MeshInstance3D", "StaticBody3D", "CharacterBody3D", "RigidBody3D", "Area3D", "CollisionShape3D", "Camera3D", "DirectionalLight3D", "OmniLight3D", "WorldEnvironment", "Label", "Button", "Timer"}) {
    ImGui::PushID(r); ui::image(classIcon(r)); ImGui::SameLine(); if (ImGui::Selectable(classTitle(r), s_cSel == r, ImGuiSelectableFlags_AllowDoubleClick)) { s_cSel = r; if (ImGui::IsMouseDoubleClicked(0)) create = true; } ImGui::PopID(); }
  ImGui::EndChild(); ImGui::SameLine();
  ImGui::BeginGroup();
  ImGui::TextDisabled("Поиск:"); ImGui::SetNextItemWidth(-1);
  if (s_cFocus) { ImGui::SetKeyboardFocusHere(); }
  bool enter = ImGui::InputTextWithHint("##search", "Например: модель, свет, тело, надпись, Mesh…", &s_cSearch, ImGuiInputTextFlags_EnterReturnsTrue);
  s_cFocus = false;
  ImGui::TextDisabled("Совпадения:");
  float descH = 90 * s;
  ImGui::BeginChild("tree", {0, -ImGui::GetFrameHeightWithSpacing() * 1.3f - descH}, ImGuiChildFlags_Borders);
  s_cDouble = false; classTree(classdb::get("Node")); if (s_cDouble) create = true;
  ImGui::EndChild();
  ImGui::BeginChild("desc", {0, descH - 6 * s}, ImGuiChildFlags_Borders);
  if (const ClassDef* c = classdb::get(s_cSel)) { ui::image(classIcon(c->name)); ImGui::SameLine(); ImGui::PushFont(ui::fontBold); ImGui::TextUnformatted(c->title.c_str()); ImGui::PopFont();
    ImGui::SameLine(); if (c->parent.empty()) ImGui::TextDisabled("%s", c->name.c_str()); else ImGui::TextDisabled("%s  ·  основа: %s", c->name.c_str(), classTitle(c->parent)); ImGui::TextWrapped("%s", c->desc.c_str()); }
  ImGui::EndChild();
  ImGui::EndGroup();
  float bw = 120 * s; ImGui::SetCursorPosX(ImGui::GetWindowWidth() - bw * 2 - 22 * s);
  const ClassDef* c = classdb::get(s_cSel); bool ok = c && c->creatable;
  ImGui::BeginDisabled(!ok); if (ImGui::Button(s_cMode == 2 ? "Сменить" : "Создать", {bw, 0}) || (enter && ok)) create = true; ImGui::EndDisabled();
  ImGui::SameLine(); if (ImGui::Button("Отмена", {bw, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) { ImGui::CloseCurrentPopup(); }
  if (create && ok) {
    Node* target = s_cTarget ? findId(s_cTarget) : nullptr;
    if (s_cMode == 2 && target) changeType(target, s_cSel);
    else if (s_cMode == 1) { SceneTab* t = tab(); if (t && t->root) { Node* n = addNode(s_cSel, t->root.get()); (void)n; } else addNode(s_cSel, nullptr); }
    else addNode(s_cSel, target);
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
  (void)keep;
}
}
