// Инспектор (свойства объекта по классам и группам, переменные скрипта) и панель «События» (сигналы, группы)
#include "ed.h"
#include <imgui_internal.h>
#include <algorithm>
#include <cstring>
#include <sstream>
#include <set>

namespace ed {
static std::string s_propFilter;
static bool s_remoteEdit = false;
static Var s_propClip; static int s_propClipType = -1;   // буфер «Копировать значение» свойства

// применить значение ко всем выделенным объектам, у которых есть это свойство
static void applyProp(Node* n, const std::string& name, const Var& v, const char* label) {
  auto sel = selection(); bool inSel = std::find(sel.begin(), sel.end(), n) != sel.end();
  if (inSel && sel.size() > 1) { for (Node* q : sel) if (!q->fromInstance && classdb::prop(q->type, name)) q->set(name, v); }
  else n->set(name, v);
  if (!s_remoteEdit) { std::string l = std::string("Изменено: ") + label; changed(l.c_str()); }
}
static float labelW() { return std::max(110.f * ui::scale(), ImGui::GetContentRegionAvail().x * .42f); }
static void rowLabel(const char* label, const char* tip, bool modified) {
  ImGui::AlignTextToFramePadding();
  float w = labelW() - 6 * ui::scale(); ImVec2 p = ImGui::GetCursorScreenPos();
  ImGui::PushClipRect(p, {p.x + w, p.y + ImGui::GetFrameHeight()}, true);
  if (modified) ImGui::TextUnformatted(label); else ImGui::TextColored(ui::v4(ui::col::textDim), "%s", label);
  ImGui::PopClipRect();
  if (tip && *tip && ImGui::IsItemHovered()) ui::tooltip(tip);
  ImGui::SameLine(labelW());
}
static bool revertButton(bool show, const char* id) {
  if (!show) return false; ImGui::SameLine(0, 2); return toolButton(id, "Reload", "Вернуть значение по умолчанию");
}
static float fieldW(bool revert) { return ImGui::GetContentRegionAvail().x - (revert ? 26 * ui::scale() : 0); }
// точность: число знаков из «Настройки редактора → Точность»; значения не округляются до показанных знаков
static const ImGuiSliderFlags kPrecise = ImGuiSliderFlags_NoRoundToFormat;
static std::string numFmt(bool angle, const std::string& suffix = "") {
  char f[16]; snprintf(f, sizeof f, "%%.%df", clampi(angle ? S.angDecimals : S.numDecimals, 0, 7)); std::string r = f; if (!suffix.empty()) r += " " + suffix; return r;
}
static float dragSp(float base) { return base * S.dragSpeed; }

// поле вектора с цветными подписями осей; возвращает индекс изменённой оси или -1
static bool vecEdit(const char* id, float* v, int n, float speed, const char* fmt, float mn, float mx, float width) {
  bool ch = false; float s = ui::scale(); float sp = 3 * s; float w = (width - sp * (n - 1)) / n;
  ImU32 cols[4] = {ui::col::axisX, ui::col::axisY, ui::col::axisZ, IM_COL32(200, 200, 200, 255)}; const char* nm[4] = {"x", "y", "z", "w"};
  ImGui::PushID(id);
  for (int i = 0; i < n; i++) {
    if (i) ImGui::SameLine(0, sp);
    ImVec2 p = ImGui::GetCursorScreenPos(); ImGui::SetNextItemWidth(w); ImGui::PushID(i);
    char f[32]; snprintf(f, sizeof f, "   %s", fmt);
    ch |= ImGui::DragFloat("##v", &v[i], speed, mn, mx, f, kPrecise);
    ImGui::GetWindowDrawList()->AddText({p.x + 5 * s, p.y + ImGui::GetStyle().FramePadding.y}, cols[i], nm[i]);
    ImGui::PopID();
  }
  ImGui::PopID(); return ch;
}
static std::vector<std::string> splitFilter(const std::string& hint) {   // «*.png,*.jpg» → «.png,.jpg»
  std::string r; std::stringstream ss(hint); std::string f; while (std::getline(ss, f, ',')) { while (!f.empty() && (f[0] == ' ' || f[0] == '*')) f.erase(0, 1); if (!r.empty()) r += ","; r += f; }
  return {r};
}
// выбор файла ресурса: кнопка с именем, всплывающий список, приём перетаскивания
static bool fileEdit(const char* id, std::string& val, const std::string& hint, float width) {
  bool ch = false; float s = ui::scale(); std::string filt = splitFilter(hint)[0];
  ImGui::PushID(id);
  bool img = filt.find(".png") != std::string::npos;
  std::string shown = val.empty() ? "<пусто>" : fs::filename(val);
  float bw = width - 2 * (22 * s);
  std::string ve = fs::ext(val);   // у «модели или рисунка» значение бывает и моделью — картинку показываем только у картинок
  if (img && (ve == ".png" || ve == ".jpg" || ve == ".jpeg" || ve == ".bmp" || ve == ".tga" || ve == ".webp" || ve == ".dds")) {
    uint32_t t = world::texture(val, true); float th = 40 * s;
    if (t) { ImGui::Image(ui::tex(t), {th, th}); ImGui::SameLine(); bw -= th + ImGui::GetStyle().ItemSpacing.x; if (ImGui::IsItemHovered() && ImGui::BeginTooltip()) { ImGui::Image(ui::tex(t), {256 * s, 256 * s}); ImGui::EndTooltip(); } }
  }
  ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, {0, .5f});
  if (ImGui::Button((shown + "##f").c_str(), {std::max(40.f, bw), 0})) ImGui::OpenPopup("pick");
  ImGui::PopStyleVar();
  if (!val.empty()) ui::tooltip(val.c_str()); else ui::tooltip("Выберите файл или перетащите его из «Проекта»");
  if (ImGui::BeginDragDropTarget()) { if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("QFILE")) { std::string f((const char*)p->Data, p->DataSize - 1);
      std::string e = fs::ext(f); if (filt.empty() || filt.find(e) != std::string::npos) { val = f; ch = true; } } ImGui::EndDragDropTarget(); }
  std::string o; if (quickPick("pick", filt, o)) { val = o; ch = true; }
  ImGui::SameLine(0, 2); if (toolButton("load", "Load", "Импортировать файл с диска в проект и выбрать")) {
    std::vector<std::string> pats; std::string pat; for (auto& c : filt) { if (c == ',') { pat += " "; continue; } if (c == '.') pat += "*"; pat += c; }
    auto r = pickExternalFile("Выбрать файл", pat);
    if (!r.empty()) { importExternal({r}, S.fsDir); val = S.fsDir + fs::filename(r); ch = true; } }
  ImGui::SameLine(0, 2); if (toolButton("clr", "Clear", "Очистить") && !val.empty()) { val.clear(); ch = true; }
  ImGui::PopID(); return ch;
}

static bool colorEdit(const char* id, vec4& c, float width, bool alpha) {
  bool ch = false; ImGui::PushID(id);
  if (ImGui::ColorButton("##cb", ImVec4(c.x, c.y, c.z, c.w), ImGuiColorEditFlags_AlphaPreviewHalf, {width, ImGui::GetFrameHeight()})) ImGui::OpenPopup("cp");
  if (ImGui::BeginPopup("cp")) { ch |= ImGui::ColorPicker4("##p", &c.x, (alpha ? ImGuiColorEditFlags_AlphaBar : ImGuiColorEditFlags_NoAlpha) | ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_DisplayHex | ImGuiColorEditFlags_PickerHueWheel); ImGui::EndPopup(); }
  ImGui::PopID(); return ch;
}

// поле значения произвольного типа (для переменных скрипта)
static bool varEdit(const char* id, Var& v, float width) {
  bool ch = false; ImGui::PushID(id); ImGui::SetNextItemWidth(width);
  switch (v.t) {
    case Var::BOOL: ch = ImGui::Checkbox("Вкл", &v.b); break;
    case Var::INT: { int x = (int)v.i; if (ImGui::DragInt("##i", &x, dragSp(.2f))) { v.i = x; ch = true; } break; }
    case Var::FLOAT: { float x = (float)v.f; if (ImGui::DragFloat("##f", &x, dragSp(.01f), 0, 0, numFmt(false).c_str(), kPrecise)) { v.f = x; ch = true; } break; }
    case Var::VEC2: ch = vecEdit("v2", &v.v.x, 2, dragSp(.01f), numFmt(false).c_str(), 0, 0, width); break;
    case Var::VEC3: ch = vecEdit("v3", &v.v.x, 3, dragSp(.01f), numFmt(false).c_str(), 0, 0, width); break;
    case Var::COLOR: ch = colorEdit("c", v.v, width, true); break;
    case Var::STRING: ch = ImGui::InputText("##s", &v.s); break;
    default: ImGui::TextDisabled("nil"); break;
  }
  ImGui::PopID(); return ch;
}

static void propRow(Node* n, const PropDef& p) {
  const Var& cur = n->get(p.name); bool mod = cur != p.def;
  float s = ui::scale(); (void)s;
  ImGui::PushID(p.name.c_str());
  rowLabel(p.label.c_str(), (p.tip.empty() ? p.name : p.name + "\n" + p.tip + "\nПравый щелчок — копировать, вставить, точное значение").c_str(), mod);
  float w = fieldW(mod); Var v = cur; bool ch = false;
  // меню значения: копировать/вставить между объектами, округлить до шага, сбросить
  Var pv; bool pch = false;
  if (ImGui::BeginPopupContextItem("pctx")) {
    if (ImGui::MenuItem("Копировать значение")) { s_propClip = cur; s_propClipType = (int)p.type; ImGui::SetClipboardText(cur.text().c_str()); }
    if (ImGui::MenuItem("Вставить значение", nullptr, false, s_propClipType == (int)p.type && !(n->fromInstance && !S.remote))) { pv = s_propClip; pch = true; }
    bool numeric = p.type == PT::Float || p.type == PT::Vec2 || p.type == PT::Vec3;
    if (numeric) {
      float st = p.degrees ? S.snapR * PI / 180 : S.snapT; char lb[64]; snprintf(lb, sizeof lb, "Округлить до шага привязки (%g%s)", p.degrees ? S.snapR : S.snapT, p.degrees ? "°" : "");
      auto rnd = [&](float x) { return std::round(x / st) * st; };
      if (ImGui::MenuItem(lb)) { pv = cur; if (p.type == PT::Float) pv = Var::Float(clampf(rnd((float)cur.num()), p.mn, p.mx)); else { pv.v.x = rnd(pv.v.x); pv.v.y = rnd(pv.v.y); pv.v.z = rnd(pv.v.z); } pch = true; }
      if (ImGui::MenuItem("Обнулить", nullptr, false, p.type != PT::Float || (p.mn <= 0 && p.mx >= 0))) { pv = cur; pv.v = {0, 0, 0, pv.v.w}; if (p.type == PT::Float) pv = Var::Float(0); pch = true; }
    }
    if (ImGui::MenuItem("Сбросить к умолчанию", nullptr, false, mod)) { pv = p.def; pch = true; }
    ImGui::Separator(); ImGui::TextDisabled("Точно: %s", cur.text().c_str());
    ImGui::TextDisabled("Ctrl+щелчок по полю — ввести число; Shift — быстрее, Alt — медленнее");
    ImGui::EndPopup(); }
  ImGui::BeginDisabled(n->fromInstance && !S.remote);
  switch (p.type) {
    case PT::Bool: ch = ImGui::Checkbox("Вкл", &v.b); v.t = Var::BOOL; break;
    case PT::Int: { int x = (int)v.num(); ImGui::SetNextItemWidth(w);
      float sp = p.mx - p.mn > 1e5f ? std::max(.2f, std::fabs((float)x) * .01f) : .2f;   // большие числа (частицы) — шаг растёт с величиной
      if (ImGui::DragInt("##i", &x, dragSp(sp), (int)p.mn, (int)p.mx)) { v = Var::Int(clampi(x, (int)p.mn, (int)p.mx)); ch = true; } break; }
    case PT::Float: {
      float x = (float)v.num(); float k = p.degrees ? 180 / PI : 1; float d = x * k; std::string fmt = numFmt(p.degrees, !p.hint.empty() ? p.hint : p.degrees ? "°" : "");
      ImGui::SetNextItemWidth(w);
      if (p.mn > -1e8f && p.mx < 1e8f && p.mx - p.mn <= 1.0001f && p.mn >= 0) { if (ImGui::SliderFloat("##f", &d, p.mn * k, p.mx * k, fmt.c_str(), kPrecise)) ch = true; }
      else if (ImGui::DragFloat("##f", &d, dragSp(p.step * (p.degrees ? 10 : 1)), p.mn * k, p.mx * k, fmt.c_str(), kPrecise)) ch = true;
      if (ch) v = Var::Float(clampf(d / k, p.mn, p.mx)); break; }
    case PT::Vec2: { float a[2] = {v.v.x, v.v.y}; if (vecEdit("v", a, 2, dragSp(p.step > 0 ? p.step * (p.step < 1 ? 10 : 1) : 1), numFmt(false).c_str(), 0, 0, w)) { v = Var::Vec2(a[0], a[1]); ch = true; } break; }
    case PT::Vec3: {
      float k = p.degrees ? 180 / PI : 1; float a[3] = {v.v.x * k, v.v.y * k, v.v.z * k};
      if (vecEdit("v", a, 3, dragSp(p.degrees ? .5f : p.step), p.degrees ? (numFmt(true) + "°").c_str() : numFmt(false).c_str(), 0, 0, w)) { v = Var::Vec3({a[0] / k, a[1] / k, a[2] / k}); ch = true; } break; }
    case PT::Color: ch = colorEdit("c", v.v, w, true); v.t = Var::COLOR; break;
    case PT::String: ImGui::SetNextItemWidth(w); ch = ImGui::InputText("##s", &v.s); v.t = Var::STRING; break;
    case PT::Multiline: ch = ImGui::InputTextMultiline("##m", &v.s, {w, ImGui::GetTextLineHeight() * 3.6f}); v.t = Var::STRING; break;
    case PT::Enum: {
      auto items = classdb::enumItems(p); int x = (int)v.num(); ImGui::SetNextItemWidth(w);
      if (ImGui::BeginCombo("##e", x >= 0 && x < (int)items.size() ? items[x].c_str() : "?")) {
        for (int i = 0; i < (int)items.size(); i++) { bool on = i == x; if (ImGui::Selectable(items[i].c_str(), on)) { v = Var::Int(i); ch = true; } if (on) ImGui::SetItemDefaultFocus(); }
        ImGui::EndCombo(); }
      break; }
    case PT::File: { std::string f = v.s; if (fileEdit("file", f, p.hint, w)) { v = Var::Str(f); ch = true; } break; }
  }
  ImGui::EndDisabled();
  if (revertButton(mod, "rv")) { v = p.def; ch = true; }
  if (pch) { v = pv; ch = true; }
  if (ch) {
    // удобные значения по умолчанию при смене типа сетки / привязки
    if (p.name == "mesh") { int m = (int)v.num(); if ((m == 3 || m == 4) && std::fabs(n->f("height") - 1) < 1e-4f) n->set("height", Var::Float(2)); if (m == 2 && std::fabs(n->f("height") - 2) < 1e-4f) n->set("height", Var::Float(1)); }
    if (p.name == "anchor" && v.num() < 9) { int an = clampi((int)v.num(), 0, 8); float ax = (an % 3) * .5f, ay = (an / 3) * .5f; n->set("position", Var::Vec2(16 - 32 * ax, 16 - 32 * ay)); }
    applyProp(n, p.name, v, p.label.c_str());
  }
  ImGui::PopID();
}

static bool groupOpen(const std::string& key, const char* title, bool defOpen = true) {
  ImGui::PushStyleColor(ImGuiCol_Header, IM_COL32(52, 60, 74, 255)); ImGui::PushStyleColor(ImGuiCol_HeaderHovered, IM_COL32(62, 72, 88, 255));
  bool o = ImGui::CollapsingHeader((std::string(title) + "##" + key).c_str(), (defOpen ? ImGuiTreeNodeFlags_DefaultOpen : 0) | ImGuiTreeNodeFlags_SpanAvailWidth);
  ImGui::PopStyleColor(2); return o;
}
// длинные группы (материал и т. п.): сначала главное (первые свойства группы) и всё изменённое, остальное — по «Ещё…»
static const size_t kLongGroup = 8, kMainRows = 4;
static std::set<std::string> s_moreOpen;   // группы, где показаны все свойства (класс|группа)
static const char* propsWord(size_t k) { size_t a = k % 100, b = k % 10; if (a >= 11 && a <= 14) return "свойств"; if (b == 1) return "свойство"; if (b >= 2 && b <= 4) return "свойства"; return "свойств"; }
static bool filtered(const PropDef& p) {
  if (s_propFilter.empty()) return false; std::string a = p.label + " " + p.name + " " + p.group, b = s_propFilter;
  for (auto& c : a) c = (char)tolower((unsigned char)c); for (auto& c : b) c = (char)tolower((unsigned char)c);
  return a.find(b) == std::string::npos;
}

static void scriptVars(Node* n) {
  const ScriptInfo& si = scriptInfo(n->script);
  std::string head = fs::filename(n->script);
  sectionHeader(head.c_str(), "Script");
  if (!si.err.empty()) { ImGui::PushTextWrapPos(); ImGui::TextColored({1, .5f, .5f, 1}, "Ошибка в скрипте: %s", si.err.c_str()); ImGui::PopTextWrapPos(); }
  if (si.ex.empty()) { ImGui::TextDisabled("Нет переменных export { … }"); ui::tooltip("Добавьте в скрипт:\nexport {\n  speed = 5.0,\n  jump = 4.5,\n}\nи значения можно будет менять здесь."); }
  for (auto& e : si.ex) {
    ImGui::PushID(e.name.c_str());
    auto it = n->scriptVars.find(e.name); Var v = it != n->scriptVars.end() ? it->second : e.def; bool mod = it != n->scriptVars.end() && it->second != e.def;
    if (v.t != e.def.t && !(e.def.t == Var::FLOAT && v.t == Var::INT)) v = e.def;
    rowLabel(humanName(e.name).c_str(), e.name.c_str(), mod); float w = fieldW(mod);
    bool ch = varEdit("v", v, w);
    if (revertButton(mod, "rv")) { n->scriptVars.erase(e.name); if (!s_remoteEdit) changed("Сброшена переменная скрипта"); }
    else if (ch) { n->scriptVars[e.name] = v; if (!s_remoteEdit) changed("Изменена переменная скрипта");
      if (S.remote && S.game) { /* живое значение в игре */ lapi::setVar(S.game.get(), n, e.name, v); } }
    ImGui::PopID();
  }
}

void inspectorDock() {
  float s = ui::scale();
  Node* n = inspected(); s_remoteEdit = S.remote && S.game;
  if (!n) {
    ImGui::Spacing(); ImGui::TextDisabled("Выделите объект в «Иерархии» или во вьюпорте,");
    ImGui::TextDisabled("чтобы увидеть и изменить его свойства.");
    return;
  }
  // заголовок: значок, имя, тип
  ImGui::PushID((void*)n);
  ui::image(classIcon(n->type), 20 * s); ImGui::SameLine();
  ImGui::BeginGroup();
  std::string nm = n->name; ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
  ImGui::BeginDisabled(n->fromInstance || s_remoteEdit);
  if (ImGui::InputText("##name", &nm, ImGuiInputTextFlags_EnterReturnsTrue) && !nm.empty() && nm != n->name) {
    if (n->parent) { std::string old = n->name; n->name = ""; n->parent->uniqueName(nm); n->name = old; } n->name = nm; changed("Переименован объект"); }
  ImGui::EndDisabled();
  ImGui::TextDisabled("%s  •  %s%s", classTitle(n->type), n->type.c_str(), n->instance.empty() ? "" : ("  •  экземпляр " + n->instance).c_str());
  ImGui::EndGroup();
  auto sel = selection(); if (sel.size() > 1) ImGui::TextColored(ui::v4(ui::col::accent), "Выделено объектов: %d — изменения применяются ко всем подходящим", (int)sel.size());
  if (s_remoteEdit) ImGui::TextColored({1, .8f, .4f, 1}, "Объект запущенной игры: правки действуют сразу и не сохраняются");
  if (n->fromInstance && !s_remoteEdit) ImGui::TextColored({.7f, .8f, 1, 1}, "Объект из экземпляра сцены — правьте исходную сцену");
  ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##pf", "Фильтр свойств", &s_propFilter);
  ImGui::Separator();
  ImGui::BeginChild("props", {0, 0}, ImGuiChildFlags_None);
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4 * s, 3 * s});
  if (!n->script.empty() && s_propFilter.empty()) { scriptVars(n); ImGui::Spacing(); }
  // классы от производного к базовому
  for (const ClassDef* c = classdb::get(n->type); c; c = c->parent.empty() ? nullptr : classdb::get(c->parent)) {
    std::vector<const PropDef*> own; for (auto& p : c->props) if ((!p.visible || p.visible(*n)) && !filtered(p)) own.push_back(&p);
    bool isNode = c->name == "Node";
    if (own.empty() && !isNode) continue;
    sectionHeader(c->title.c_str(), classIcon(c->name));
    if (ImGui::IsItemHovered()) ui::tooltip(c->desc.c_str());
    std::vector<std::string> groups; for (auto* p : own) if (std::find(groups.begin(), groups.end(), p->group) == groups.end()) groups.push_back(p->group);
    std::stable_sort(groups.begin(), groups.end(), [](const std::string& a, const std::string& b) { return a.empty() && !b.empty(); });
    for (auto& g : groups) {
      bool open = g.empty() || groupOpen(c->name + g, g.c_str(), g != "Редактор");   // «Редактор → Описание» нужен редко
      if (!open) continue;
      if (!g.empty()) ImGui::Indent(6 * s);
      std::vector<const PropDef*> rows; for (auto* p : own) if (p->group == g) rows.push_back(p);
      std::string key = c->name + "|" + g; bool lng = !S.allProps && rows.size() > kLongGroup && s_propFilter.empty(), all = !lng || s_moreOpen.count(key);
      size_t hidden = 0; std::string names;
      for (size_t i = 0; i < rows.size(); i++) {
        if (all || i < kMainRows || n->get(rows[i]->name) != rows[i]->def) { propRow(n, *rows[i]); continue; }
        if (++hidden <= 2) names += (hidden > 1 ? ", " : "") + rows[i]->label;
      }
      if (lng && (hidden || s_moreOpen.count(key))) { ImGui::PushID(key.c_str()); ImGui::PushStyleColor(ImGuiCol_Text, ui::v4(hidden ? ui::col::accent : ui::col::textDim));
        std::string lbl = hidden ? "Ещё " + std::to_string(hidden) + " " + propsWord(hidden) + ": " + names + (hidden > 2 ? "…" : "") : std::string("Свернуть дополнительные свойства");
        if (ImGui::Selectable(lbl.c_str())) { if (hidden) s_moreOpen.insert(key); else s_moreOpen.erase(key); }
        ImGui::PopStyleColor(); ImGui::PopID(); }
      if (!g.empty()) ImGui::Unindent(6 * s);
    }
    if (isNode && s_propFilter.empty()) {
      // скрипт объекта
      if (groupOpen("script", "Скрипт")) {
        ImGui::Indent(6 * s); ImGui::PushID("script");
        rowLabel("Скрипт", "Файл Lua, который управляет объектом", !n->script.empty());
        float w = fieldW(false); std::string f = n->script;
        ImGui::BeginDisabled(n->fromInstance || s_remoteEdit);
        if (fileEdit("sf", f, "*.lua", w - 52 * s) && f != n->script) { n->script = f; n->scriptVars.clear(); changed("Изменён скрипт объекта"); }
        ImGui::SameLine(0, 2);
        if (n->script.empty()) { if (toolButton("new", "ScriptCreate", "Создать новый скрипт")) attachScriptDialog(n); }
        else if (toolButton("open", "Edit", "Открыть в редакторе скриптов")) openScript(n->script);
        ImGui::EndDisabled();
        ImGui::PopID(); ImGui::Unindent(6 * s);
      }
    }
  }
  ImGui::PopStyleVar();
  ImGui::Dummy({0, 20 * s});
  ImGui::EndChild();
  ImGui::PopID();
}

// ---------------- панель «События»: сигналы и группы ----------------
static std::string sigName(const std::string& s) { size_t p = s.find('('); return p == std::string::npos ? s : s.substr(0, p); }
static std::string sigArgs(const std::string& s) { size_t p = s.find('('); if (p == std::string::npos) return ""; return s.substr(p + 1, s.find(')') - p - 1); }
static std::string snakeName(const std::string& s) {
  std::string r; for (size_t i = 0; i < s.size(); i++) { unsigned char c = s[i]; if (c < 128) { if (isalnum(c)) { if (isupper(c) && i && islower((unsigned char)s[i - 1])) r += '_'; r += (char)tolower(c); } else if (!r.empty() && r.back() != '_') r += '_'; } }
  while (!r.empty() && r.back() == '_') r.pop_back();
  if (r.empty()) r = "node"; return r;
}
// диалог подключения
static uint64_t s_cnFrom = 0, s_cnTo = 0; static std::string s_cnSig, s_cnMethod; static bool s_cnOpen = false;
static void openConnect(Node* from, const std::string& sig) {
  s_cnFrom = from->id; s_cnSig = sig; Node* r = root(); Node* to = from;
  for (Node* q = from; q; q = q->parent) if (!q->script.empty() && !q->fromInstance) { to = q; break; }
  (void)r; s_cnTo = to->id; s_cnMethod = "_on_" + snakeName(from->name) + "_" + sigName(sig); s_cnOpen = true;
}
static void connectTree(Node* n, int depth) {
  if (n->fromInstance) return;
  ImGui::PushID((void*)n); ImGui::SetCursorPosX(ImGui::GetCursorPosX() + depth * 14 * ui::scale());
  ui::image(classIcon(n->type)); ImGui::SameLine();
  std::string lbl = n->name + (n->script.empty() ? "" : "  (скрипт)");
  if (ImGui::Selectable(lbl.c_str(), s_cnTo == n->id)) s_cnTo = n->id;
  ImGui::PopID();
  for (auto& c : n->children) connectTree(c.get(), depth + 1);
}
static int appendStub(const std::string& res, const std::string& method, const std::string& args) {
  std::string text; fs::readText(project::abs(res), text);
  if (text.find("function " + method + "(") != std::string::npos) { int line = 1; size_t p = text.find("function " + method + "("); for (size_t i = 0; i < p; i++) if (text[i] == '\n') line++; return line; }
  // если скрипт открыт и изменён — сохраним, чтобы не потерять
  for (auto& sc : S.scripts) if (sc->path == res && sc->dirty()) saveScripts();
  fs::readText(project::abs(res), text);
  if (!text.empty() && text.back() != '\n') text += "\n";
  int line = 1; for (char c : text) if (c == '\n') line++;
  text += "\nfunction " + method + "(" + args + ")\n  print(\"" + method + "\")\nend\n";
  fs::writeText(project::abs(res), text); S.fsGen++; return line + 1;
}
static void connectDialog() {
  if (s_cnOpen) { ImGui::OpenPopup("###connect"); s_cnOpen = false; }
  float s = ui::scale(); ImGui::SetNextWindowSize({620 * s, 520 * s}, ImGuiCond_Appearing);
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
  if (!ImGui::BeginPopupModal("Подключить сигнал к методу###connect")) return;
  Node* from = findId(s_cnFrom);
  if (!from) { ImGui::CloseCurrentPopup(); ImGui::EndPopup(); return; }
  ImGui::Text("Сигнал «%s» объекта «%s»", s_cnSig.c_str(), from->name.c_str()); ImGui::Spacing();
  ImGui::TextDisabled("Подключить к объекту (его скрипт получит функцию):");
  ImGui::BeginChild("t", {0, -ImGui::GetFrameHeightWithSpacing() * 3.4f}, ImGuiChildFlags_Borders);
  if (Node* r = root()) connectTree(r, 0);
  ImGui::EndChild();
  ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Метод-получатель:"); ImGui::SameLine(); ImGui::SetNextItemWidth(-1); ImGui::InputText("##m", &s_cnMethod);
  Node* to = findId(s_cnTo);
  if (to && to->script.empty()) ImGui::TextColored({1, .8f, .45f, 1}, "У «%s» нет скрипта — он будет создан автоматически.", to->name.c_str());
  else ImGui::TextDisabled("Функция будет добавлена в конец скрипта, если её ещё нет.");
  float bw = 120 * s; ImGui::SetCursorPosX(ImGui::GetWindowWidth() - bw * 2 - 22 * s);
  if (ImGui::Button("Подключить", {bw, 0}) && to && !s_cnMethod.empty()) {
    std::string sig = sigName(s_cnSig);
    if (to->script.empty()) {
      std::string dir = S.fsDir; if (SceneTab* t = tab()) if (!t->path.empty()) dir = t->path.substr(0, t->path.rfind('/') + 1);
      std::string p = dir + snakeName(to->name) + ".lua"; int k = 2; while (fs::exists(project::abs(p))) p = dir + snakeName(to->name) + "_" + std::to_string(k++) + ".lua";
      fs::writeText(project::abs(p), scriptTemplate(to->type, false)); to->script = p; S.fsGen++;
    }
    from->conns.push_back({sig, from->pathTo(to), s_cnMethod});
    changed("Подключён сигнал");
    int line = appendStub(to->script, s_cnMethod, sigArgs(s_cnSig));
    openScript(to->script, line + 1);
    ImGui::CloseCurrentPopup();
  }
  ImGui::SameLine(); if (ImGui::Button("Отмена", {bw, 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
  ImGui::EndPopup();
}

void nodeDock() {
  float s = ui::scale(); Node* n = selected(); bool remote = S.remote && S.game;
  if (!n) { ImGui::TextDisabled("Выделите объект, чтобы подключить его сигналы или задать группы."); connectDialog(); return; }
  if (ImGui::BeginTabBar("nd")) {
    if (ImGui::BeginTabItem("Сигналы")) {
      auto sigs = classdb::signals(n->type);
      ImGui::TextDisabled("Двойной щелчок по сигналу — подключить к функции скрипта.");
      ImGui::BeginChild("sigs", {0, -ImGui::GetFrameHeightWithSpacing()}, ImGuiChildFlags_None);
      const ClassDef* lastCls = nullptr;
      for (const ClassDef* c = classdb::get(n->type); c; c = c->parent.empty() ? nullptr : classdb::get(c->parent)) {
        if (c->signals.empty()) continue; (void)lastCls;
        sectionHeader(c->title.c_str(), classIcon(c->name));
        for (auto& sg : c->signals) {
          ImGui::PushID(sg.c_str()); ui::image("Signal"); ImGui::SameLine();
          bool sel = ImGui::Selectable(sg.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick);
          if (sel && ImGui::IsMouseDoubleClicked(0) && !remote && !n->fromInstance) openConnect(n, sg);
          if (ImGui::BeginPopupContextItem()) { if (ImGui::MenuItem("Подключить…", nullptr, false, !remote && !n->fromInstance)) openConnect(n, sg); ImGui::EndPopup(); }
          std::string nm = sigName(sg);
          for (size_t i = 0; i < n->conns.size(); i++) { auto& cn = n->conns[i]; if (cn.signal != nm) continue; ImGui::PushID((int)i);
            ImGui::Indent(20 * s); ui::image("Slot"); ImGui::SameLine(); std::string l = cn.to + "  ::  " + cn.method + "()";
            if (ImGui::Selectable(l.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick) && ImGui::IsMouseDoubleClicked(0)) { if (Node* t = n->find(cn.to)) if (!t->script.empty()) openScript(t->script); }
            if (ImGui::BeginPopupContextItem()) {
              if (ImGui::MenuItem("Перейти к методу")) { if (Node* t = n->find(cn.to)) if (!t->script.empty()) openScript(t->script); }
              if (ImGui::MenuItem("Отключить", nullptr, false, !remote)) { n->conns.erase(n->conns.begin() + i); changed("Сигнал отключён"); ImGui::EndPopup(); ImGui::Unindent(20 * s); ImGui::PopID(); break; }
              ImGui::EndPopup(); }
            ImGui::Unindent(20 * s); ImGui::PopID(); }
          ImGui::PopID();
        }
      }
      ImGui::EndChild();
      ImGui::BeginDisabled(remote || n->fromInstance);
      if (ImGui::Button("Подключить…", {-1, 0})) { ImGui::OpenPopup("pick_sig"); }
      ImGui::EndDisabled();
      if (ImGui::BeginPopup("pick_sig")) { for (auto& sg : sigs) if (ImGui::Selectable(sg.c_str())) openConnect(n, sg); ImGui::EndPopup(); }
      ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Группы")) {
      static std::string g;
      ImGui::TextDisabled("Группы — метки объектов: get_tree():get_nodes_in_group(\"враги\")");
      ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 90 * s);
      bool add = ImGui::InputTextWithHint("##g", "Имя группы", &g, ImGuiInputTextFlags_EnterReturnsTrue); ImGui::SameLine();
      add |= ImGui::Button("Добавить", {-1, 0});
      if (add && !g.empty() && std::find(n->groups.begin(), n->groups.end(), g) == n->groups.end()) { for (Node* q : selection()) if (std::find(q->groups.begin(), q->groups.end(), g) == q->groups.end()) q->groups.push_back(g); g.clear(); if (!remote) changed("Добавлена группа"); }
      ImGui::Separator();
      for (size_t i = 0; i < n->groups.size(); i++) { ImGui::PushID((int)i); ui::image("Groups"); ImGui::SameLine(); ImGui::TextUnformatted(n->groups[i].c_str());
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 10 * s); if (toolButton("rm", "Remove", "Убрать из группы")) { n->groups.erase(n->groups.begin() + i); if (!remote) changed("Убрана группа"); ImGui::PopID(); break; } ImGui::PopID(); }
      if (n->groups.empty()) ImGui::TextDisabled("Объект не состоит в группах.");
      ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
  }
  connectDialog();
}
}
