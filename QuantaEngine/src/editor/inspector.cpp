// Инспектор (свойства объекта по классам и группам, переменные скрипта) и панель «События» (сигналы, группы)
#include "ed.h"
#include "../core/numtext.h"
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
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
static float labelW() { return std::max(90.f * ui::scale(), ImGui::GetContentRegionAvail().x * clampf(S.labelFrac, .15f, .75f)); }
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
static float dragSp(float base) { return base * S.dragSpeed; }
static std::string exact(double v) { return numtext::fmtDouble(v); }

// показ хранимого числа в единицах поля (k — множитель, например 180/π для градусов) без хвоста ошибок перевода:
// самая короткая десятичная запись, которая переводится обратно в то же самое хранимое число.
// Введено 45° → хранится 0,785398185 рад (float) → показано 45, а не 45,0000012
static double niceScaled(double stored, double k, bool asFloat) {
  double d = stored * k; if (k == 1 && !asFloat) return d;
  if (!std::isfinite(d)) return d;
  char b[48];
  for (int p = 1; p <= 17; p++) {
    snprintf(b, sizeof b, "%.*g", p, d); double s = std::strtod(b, nullptr), back = s / k;
    if (asFloat ? (float)back == (float)stored : back == stored) return s;
  }
  return d;
}
static bool isAngleField(const PropDef& p) { return p.degrees || p.hint.find("\xC2\xB0") != std::string::npos; }

// поле вектора с цветными подписями осей; меню оси (правый щелчок): копировать/вставить вектор, всем осям, сбросить, обнулить.
// Возвращает −1 — без изменений, номер оси — изменена одна ось, 99 — изменено несколько осей
static int vecEdit(const char* id, double* v, int n, float speed, NumOpt o, float width, const double* def = nullptr) {
  int ch = -1; float s = ui::scale(); float sp = 3 * s; float w = (width - sp * (n - 1)) / n;
  ImU32 cols[4] = {ui::col::axisX, ui::col::axisY, ui::col::axisZ, IM_COL32(200, 200, 200, 255)}; const char* nm[4] = {"x", "y", "z", "w"};
  o.prefix = "   "; o.buttons = false;
  ImGui::PushID(id);
  for (int i = 0; i < n; i++) {
    if (i) ImGui::SameLine(0, sp);
    ImVec2 p = ImGui::GetCursorScreenPos(); ImGui::PushID(i);
    if (numDouble("##v", v[i], speed, o, w)) ch = ch < 0 ? i : 99;
    ImGui::GetWindowDrawList()->AddText({p.x + 5 * s, p.y + ImGui::GetStyle().FramePadding.y}, cols[i], nm[i]);
    if (ImGui::BeginPopupContextItem("ax")) {
      ImGui::TextDisabled("Ось %s: %s%s", nm[i], exact(v[i]).c_str(), o.suffix.empty() ? "" : (" " + o.suffix).c_str());
      ImGui::Separator();
      std::string all; for (int k = 0; k < n; k++) { if (k) all += "; "; all += exact(v[k]); }
      if (ImGui::MenuItem("Копировать вектор", all.c_str())) ImGui::SetClipboardText(all.c_str());
      { const char* cb = ImGui::GetClipboardText(); std::vector<double> got; numtext::Ctx c; c.angleDeg = o.angle;
        bool can = cb && numtext::parseList(cb, got, c) && (int)got.size() >= n;
        if (ImGui::MenuItem("Вставить вектор", can ? nullptr : "в буфере нет чисел", false, can)) { for (int k = 0; k < n; k++) v[k] = std::min(std::max(got[k], o.hardMn), o.hardMx); ch = 99; } }
      if (ImGui::MenuItem((std::string("Всем осям — как ") + nm[i]).c_str())) { for (int k = 0; k < n; k++) v[k] = v[i]; ch = 99; }
      if (def && ImGui::MenuItem("Сбросить ось", exact(def[i]).c_str())) { v[i] = def[i]; ch = ch < 0 ? i : 99; }
      if (ImGui::MenuItem("Обнулить ось", nullptr, false, o.hardMn <= 0 && o.hardMx >= 0)) { v[i] = 0; ch = ch < 0 ? i : 99; }
      if (ImGui::MenuItem("Сменить знак", nullptr, false, o.hardMn < 0)) { v[i] = -v[i]; ch = ch < 0 ? i : 99; }
      { double st = o.angle ? S.snapR : S.snapT; char lb[64]; snprintf(lb, sizeof lb, "Округлить до шага привязки (%g%s)", st, o.angle ? "°" : "");
        if (ImGui::MenuItem(lb)) { for (int k = 0; k < n; k++) v[k] = std::round(v[k] / st) * st; ch = 99; } }
      ImGui::Separator(); ImGui::TextDisabled("Ctrl+щелчок по оси — ввести число или формулу");
      ImGui::EndPopup();
    }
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
  if (img && !val.empty()) {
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

// цвет: образец (щелчок — палитра) и сразу числа R G B A в долях 0–1 (Ctrl+щелчок по числу — ввести точно).
// В палитре: RGB, HSV и HEX, цветовая температура в кельвинах, копировать/вставить текстом, линейные значения
static bool colorEdit(const char* id, vec4& c, float width, bool alpha) {
  bool ch = false; ImGui::PushID(id); float fh = ImGui::GetFrameHeight();
  float sw = S.colorNumbers ? std::min(width, fh * 1.6f) : width;
  if (ImGui::ColorButton("##cb", ImVec4(c.x, c.y, c.z, c.w), ImGuiColorEditFlags_AlphaPreviewHalf, {sw, fh})) ImGui::OpenPopup("cp");
  if (S.colorNumbers && width - sw > 60 * ui::scale()) {
    ImGui::SameLine(0, 3); ImGui::SetNextItemWidth(width - sw - 3);
    ch |= ImGui::ColorEdit4("##ce", &c.x, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoPicker | ImGuiColorEditFlags_NoSmallPreview | ImGuiColorEditFlags_NoLabel |
                            ImGuiColorEditFlags_NoOptions | ImGuiColorEditFlags_DisplayRGB | (alpha ? ImGuiColorEditFlags_AlphaBar : ImGuiColorEditFlags_NoAlpha));
  }
  if (ImGui::BeginPopup("cp")) {
    float s = ui::scale(); ImGui::SetNextItemWidth(260 * s);
    ch |= ImGui::ColorPicker4("##p", &c.x, (alpha ? ImGuiColorEditFlags_AlphaBar : ImGuiColorEditFlags_NoAlpha) | ImGuiColorEditFlags_Float | ImGuiColorEditFlags_DisplayRGB |
                                         ImGuiColorEditFlags_DisplayHSV | ImGuiColorEditFlags_DisplayHex | ImGuiColorEditFlags_PickerHueWheel | ImGuiColorEditFlags_AlphaPreviewHalf);
    ImGui::SeparatorText("Точно");
    static float s_kelvin = 6500;
    ImGui::SetNextItemWidth(170 * s);
    if (ImGui::DragFloat("Температура", &s_kelvin, 10, 1000, 40000, "%.0f K", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic)) {
      float rgb[3]; numtext::kelvinToRGB(s_kelvin, rgb, true); c.x = rgb[0]; c.y = rgb[1]; c.z = rgb[2]; ch = true; }
    ui::tooltip("Цвет нагретого тела (спектр Планка → цвет по CIE 1931 → sRGB):\n1900 K — свеча, 2700 K — лампа накаливания, 3200 K — студийный свет,\n"
                "4000 K — нейтральный белый, 5500 K — полуденное солнце, 6500 K — дневной свет (D65), 9000–12000 K — тень и голубое небо");
    ImGui::SameLine(); for (int k : {1900, 2700, 4000, 5500, 6500, 10000}) { char b[16]; snprintf(b, sizeof b, "%d", k); ImGui::SameLine(0, 2);
      if (ImGui::SmallButton(b)) { s_kelvin = (float)k; float rgb[3]; numtext::kelvinToRGB(k, rgb, true); c.x = rgb[0]; c.y = rgb[1]; c.z = rgb[2]; ch = true; } }
    float rgba[4] = {c.x, c.y, c.z, c.w};
    std::string hex = numtext::hexColor(rgba, alpha && c.w < 1);
    std::string txt = "Color(" + exact(c.x) + ", " + exact(c.y) + ", " + exact(c.z) + ", " + exact(c.w) + ")";
    if (ImGui::Button("Копировать HEX")) ImGui::SetClipboardText(hex.c_str()); ui::tooltip(hex.c_str()); ImGui::SameLine();
    if (ImGui::Button("Копировать числа")) ImGui::SetClipboardText(txt.c_str()); ui::tooltip(txt.c_str()); ImGui::SameLine();
    { const char* cb = ImGui::GetClipboardText(); float got[4]; bool can = cb && numtext::parseColor(cb, got);
      ImGui::BeginDisabled(!can); if (ImGui::Button("Вставить")) { c = {got[0], got[1], got[2], alpha ? got[3] : c.w}; ch = true; } ImGui::EndDisabled();
      ui::tooltip(can ? "Из буфера обмена" : "В буфере нет цвета: #RRGGBB, #RRGGBBAA, Color(r, g, b, a) или r, g, b (0–1 или 0–255)"); }
    for (auto pr : {std::pair<const char*, vec4>{"Белый", {1, 1, 1, 1}}, {"Чёрный", {0, 0, 0, 1}}, {"Серый 50%", {.5f, .5f, .5f, 1}}, {"Серый 18%", {.4613f, .4613f, .4613f, 1}}}) {
      if (ImGui::SmallButton(pr.first)) { c = {pr.second.x, pr.second.y, pr.second.z, c.w}; ch = true; } ImGui::SameLine(); }
    ImGui::NewLine();
    auto lin = [](float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); };
    ImGui::TextDisabled("Хранится (sRGB): %.6f  %.6f  %.6f  A %.6f", c.x, c.y, c.z, c.w);
    ImGui::TextDisabled("В расчёте света (линейно): %.6f  %.6f  %.6f", lin(c.x), lin(c.y), lin(c.z));
    ImGui::EndPopup();
  }
  ImGui::PopID(); return ch;
}

// поле значения произвольного типа (для переменных скрипта)
static bool varEdit(const char* id, Var& v, float width) {
  bool ch = false; ImGui::PushID(id);
  NumOpt o; o.decimals = S.numDecimals; o.buttons = S.stepButtons; o.step = .01;
  switch (v.t) {
    case Var::BOOL: ch = ImGui::Checkbox("Вкл", &v.b); break;
    case Var::INT: { int64_t x = v.i; if (numInt("##i", x, dragSp(.2f), INT32_MIN, INT32_MAX, width)) { v.i = x; ch = true; } break; }
    case Var::FLOAT: { double x = v.f; if (numDouble("##f", x, dragSp(.01f), o, width)) { v.f = x; ch = true; } break; }
    case Var::VEC2: case Var::VEC3: { int n = v.t == Var::VEC2 ? 2 : 3; double a[3] = {niceScaled(v.v.x, 1, true), niceScaled(v.v.y, 1, true), niceScaled(v.v.z, 1, true)};
      if (vecEdit("v", a, n, dragSp(.01f), o, width) >= 0) { v.v.x = (float)a[0]; v.v.y = (float)a[1]; if (n == 3) v.v.z = (float)a[2]; ch = true; } break; }
    case Var::COLOR: ch = colorEdit("c", v.v, width, true); break;
    case Var::STRING: ImGui::SetNextItemWidth(width); ch = ImGui::InputText("##s", &v.s); break;
    default: ImGui::TextDisabled("nil"); break;
  }
  ImGui::PopID(); return ch;
}

// слои столкновений: 20 кнопок вместо битовой маски (щелчок — вкл/выкл, Shift+щелчок — только этот слой) и число
static bool layerGrid(int64_t& v, float w) {
  ImGui::BeginGroup();
  w = std::min(w, ImGui::GetContentRegionAvail().x);
  bool ch = false; float s = ui::scale(), sp = 2 * s, bw = std::floor(std::max(10 * s, (w - sp * 9) / 10)), bh = ImGui::GetFrameHeight() * .86f;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0}); ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3 * s);
  for (int b = 0; b < 20; b++) {
    if (b % 10) ImGui::SameLine(0, sp); else if (b) ImGui::Dummy({0, 0});
    bool on = (v >> b) & 1; char lb[16]; snprintf(lb, sizeof lb, "%d##L%d", b + 1, b);
    ImGui::PushStyleColor(ImGuiCol_Button, on ? ui::v4(IM_COL32(40, 150, 190, 255)) : ui::v4(ui::col::dark1));
    ImGui::PushStyleColor(ImGuiCol_Text, on ? ui::v4(IM_COL32(255, 255, 255, 255)) : ui::v4(ui::col::textDim));
    if (ImGui::Button(lb, {bw, bh})) { if (ImGui::GetIO().KeyShift) v = (int64_t)1 << b; else v ^= (int64_t)1 << b; ch = true; }
    ImGui::PopStyleColor(2);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("Слой %d (бит %d, значение %lld) — %s\nЩелчок — включить/выключить, Shift+щелчок — только этот слой", b + 1, b, 1LL << b, on ? "включён" : "выключен");
  }
  ImGui::PopStyleVar(2);
  float nw = std::max(50 * s, w - ImGui::CalcTextSize("ВсеНет").x - 4 * ImGui::GetStyle().FramePadding.x - 10 * s); if (numInt("##num", v, dragSp(.2f), 0, 1048575, nw)) ch = true;
  ui::tooltip("Маска числом: сумма 2^(слой−1). Ctrl+щелчок — ввести (можно формулой: 1+4+16)");
  ImGui::SameLine(0, 4); if (ImGui::SmallButton("Все")) { v = 1048575; ch = true; }
  ImGui::SameLine(0, 4); if (ImGui::SmallButton("Нет")) { v = 0; ch = true; } ui::tooltip("Ни одного слоя");
  ImGui::EndGroup();
  return ch;
}
static bool isLayerMask(const PropDef& p) { return p.type == PT::Int && p.mn == 0 && p.mx == 1048575.f; }
static bool isScaleLike(const PropDef& p) { return p.type == PT::Vec3 && !p.degrees && (p.name == "scale" || p.name == "size" || p.name == "emission_box"); }

// значение из текста буфера обмена для свойства любого типа (числа — в единицах поля)
static bool fromClipboardText(const PropDef& p, const Var& cur, Var& out) {
  const char* cb = ImGui::GetClipboardText(); if (!cb || !*cb) return false; std::string t = cb;
  double k = p.degrees ? 180 / PI : 1; numtext::Ctx c; c.angleDeg = isAngleField(p);
  switch (p.type) {
    case PT::Float: { c.cur = cur.num() * k; double v; if (!numtext::eval(t, c, v)) return false; out = Var::Float(std::max(v / k, (double)p.mn)); return true; }
    case PT::Int: case PT::Enum: { c.cur = cur.num(); double v; if (!numtext::eval(t, c, v)) return false; out = Var::Int((int64_t)std::llround(v)); return true; }
    case PT::Vec2: case PT::Vec3: { std::vector<double> v; int n = p.type == PT::Vec2 ? 2 : 3; if (!numtext::parseList(t, v, c) || (int)v.size() < n) return false;
      out = n == 2 ? Var::Vec2((float)v[0], (float)v[1]) : Var::Vec3({(float)(v[0] / k), (float)(v[1] / k), (float)(v[2] / k)}); return true; }
    case PT::Color: { float rgba[4]; if (!numtext::parseColor(t, rgba)) return false; out = Var::Color({rgba[0], rgba[1], rgba[2], rgba[3]}); return true; }
    case PT::Bool: { std::string l = t; for (auto& ch : l) ch = (char)tolower((unsigned char)ch);
      if (l == "true" || l == "1" || l == "да" || l == "вкл") { out = Var::Bool(true); return true; } if (l == "false" || l == "0" || l == "нет" || l == "выкл") { out = Var::Bool(false); return true; } return false; }
    default: out = Var::Str(t); return true;
  }
}
// подсказка свойства: имя для скриптов, описание, точное значение, диапазон
static std::string propTip(const PropDef& p, const Var& cur) {
  std::string t = p.name; if (!p.tip.empty()) t += "\n" + p.tip;
  double k = p.degrees ? 180 / PI : 1; std::string u = p.degrees ? "°" : p.hint;
  auto num = [&](double x) { return exact(niceScaled(x, k, false)); };
  if (p.type == PT::Float) {
    t += "\n\nСейчас: " + num(cur.num()) + (u.empty() ? "" : " " + u) + (p.degrees ? "  (" + exact(cur.num()) + " рад)" : "");
    if (p.mn > -1e8f || p.mx < 1e8f) t += "\nДиапазон: " + (p.mn > -1e8f ? num(p.mn) : std::string("−∞")) + " … " + (p.mx < 1e8f ? num(p.mx) : std::string("∞")) + (u.empty() ? "" : " " + u);
    bool over = S.overMax && !isAngleField(p) && !(p.mn >= 0 && p.mx <= 1.0001f) && p.mx < 1e8f;
    if (over) t += " (формулой можно больше)";
    t += "\nПо умолчанию: " + num(p.def.num()) + (u.empty() ? "" : " " + u);
  } else if (p.type == PT::Int) {
    t += "\n\nСейчас: " + std::to_string(cur.i) + "\nДиапазон: " + exact(p.mn) + " … " + exact(p.mx) + "\nПо умолчанию: " + p.def.text();
  } else if (p.type == PT::Vec3 || p.type == PT::Vec2) {
    int n = p.type == PT::Vec2 ? 2 : 3; t += "\n\nСейчас: "; for (int i = 0; i < n; i++) t += (i ? "; " : "") + exact(niceScaled((&cur.v.x)[i], k, true)); if (!u.empty()) t += " " + u;
    t += "\nПо умолчанию: "; for (int i = 0; i < n; i++) t += (i ? "; " : "") + exact(niceScaled((&p.def.v.x)[i], k, true));
  } else if (p.type == PT::Color) {
    float c[4] = {cur.v.x, cur.v.y, cur.v.z, cur.v.w}; t += "\n\nСейчас: " + numtext::hexColor(c, true) + "  (" + exact(c[0]) + "; " + exact(c[1]) + "; " + exact(c[2]) + "; " + exact(c[3]) + ")";
  }
  return t + "\nПравый щелчок — копировать, вставить, сбросить";
}

static void propRow(Node* n, const PropDef& p) {
  const Var& cur = n->get(p.name); bool mod = cur != p.def;
  float s = ui::scale();
  ImGui::PushID(p.name.c_str());
  rowLabel(p.label.c_str(), propTip(p, cur).c_str(), mod);
  bool scaleLike = isScaleLike(p);
  float w = fieldW(mod); Var v = cur; bool ch = false;
  bool locked = n->fromInstance && !S.remote;
  // меню значения: копировать/вставить между объектами и текстом, округлить до шага, сбросить
  Var pv; bool pch = false;
  if (ImGui::BeginPopupContextItem("pctx")) {
    if (ImGui::MenuItem("Копировать значение")) { s_propClip = cur; s_propClipType = (int)p.type; ImGui::SetClipboardText(cur.text().c_str()); }
    if (ImGui::MenuItem("Вставить значение", nullptr, false, s_propClipType == (int)p.type && !locked)) { pv = s_propClip; pch = true; }
    { Var t; bool can = !locked && fromClipboardText(p, cur, t);
      if (ImGui::MenuItem("Вставить из буфера обмена (текст)", nullptr, false, can)) { pv = t; pch = true; }
      if (ImGui::IsItemHovered()) ui::tooltip("Число или формула, вектор «1; 2; 3» или «Vector3(1, 2, 3)», цвет #RRGGBB — из любой программы"); }
    bool numeric = p.type == PT::Float || p.type == PT::Vec2 || p.type == PT::Vec3;
    if (numeric) {
      bool ang = isAngleField(p); float st = ang ? (p.degrees ? S.snapR * PI / 180 : S.snapR) : S.snapT;
      char lb[64]; snprintf(lb, sizeof lb, "Округлить до шага привязки (%g%s)", ang ? S.snapR : S.snapT, ang ? "°" : "");
      auto rnd = [&](float x) { return std::round(x / st) * st; };
      if (ImGui::MenuItem(lb)) { pv = cur; if (p.type == PT::Float) pv = Var::Float(clampf(rnd((float)cur.num()), p.mn, p.mx)); else { pv.v.x = rnd(pv.v.x); pv.v.y = rnd(pv.v.y); pv.v.z = rnd(pv.v.z); } pch = true; }
      if (ImGui::MenuItem("Обнулить", nullptr, false, p.type != PT::Float || (p.mn <= 0 && p.mx >= 0))) { pv = cur; pv.v = {0, 0, 0, pv.v.w}; if (p.type == PT::Float) pv = Var::Float(0); pch = true; }
    }
    if (ImGui::MenuItem("Сбросить к умолчанию", p.def.text().c_str(), false, mod)) { pv = p.def; pch = true; }
    ImGui::Separator(); ImGui::TextDisabled("Точно: %s", cur.text().c_str());
    ImGui::TextDisabled("Ctrl+щелчок по полю — ввести число или формулу (1/3, 25 см, 45°, +=0,5)");
    ImGui::EndPopup(); }
  ImGui::BeginDisabled(locked);
  switch (p.type) {
    case PT::Bool: ch = ImGui::Checkbox("Вкл", &v.b); v.t = Var::BOOL; break;
    case PT::Int: {
      int64_t x = (int64_t)cur.num();
      if (isLayerMask(p)) { if (layerGrid(x, w)) { v = Var::Int(x); ch = true; } break; }
      float sp = p.mx - p.mn > 1e5f ? std::max(.2f, std::fabs((float)x) * .01f) : .2f;   // большие числа (частицы) — шаг растёт с величиной
      if (numInt("##i", x, dragSp(sp), (int64_t)p.mn, (int64_t)p.mx, w, p.hint.c_str())) { v = Var::Int(x); ch = true; } break; }
    case PT::Float: {
      bool ang = isAngleField(p); double k = p.degrees ? 180 / PI : 1;
      double d = niceScaled(cur.num(), k, false);
      NumOpt o; o.angle = ang; o.decimals = ang ? S.angDecimals : S.numDecimals; o.suffix = !p.hint.empty() ? p.hint : p.degrees ? "°" : "";
      o.mn = o.hardMn = p.mn * k; o.mx = p.mx * k; o.buttons = S.stepButtons;
      bool frac = p.mn > -1e8f && p.mx < 1e8f && p.mx - p.mn <= 1.0001f && p.mn >= 0;
      o.hardMx = S.overMax && !ang && !frac && p.mx < 1e8f ? 1e9 * k : p.mx * k;
      o.fill = frac; o.step = ang ? 1 : p.step;
      if (numDouble("##f", d, dragSp(p.step * (p.degrees ? 10 : 1)), o, w)) { v = Var::Float(d / k); ch = true; }
      break; }
    case PT::Vec2: { double a[2] = {niceScaled(cur.v.x, 1, true), niceScaled(cur.v.y, 1, true)}, df[2] = {p.def.v.x, p.def.v.y};
      NumOpt o; o.decimals = S.numDecimals; o.step = p.step;
      if (vecEdit("v", a, 2, dragSp(p.step > 0 ? p.step * (p.step < 1 ? 10 : 1) : 1), o, w, df) >= 0) { v = Var::Vec2((float)a[0], (float)a[1]); ch = true; } break; }
    case PT::Vec3: {
      double k = p.degrees ? 180 / PI : 1; double a[3], before[3], df[3];
      for (int i = 0; i < 3; i++) { a[i] = before[i] = niceScaled((&cur.v.x)[i], k, true); df[i] = niceScaled((&p.def.v.x)[i], k, true); }
      NumOpt o; o.angle = isAngleField(p); o.decimals = o.angle ? S.angDecimals : S.numDecimals; o.suffix = p.degrees ? "°" : ""; o.step = p.degrees ? 1 : p.step;
      float vw = w;
      if (scaleLike) {   // замок пропорций: «1:1» — оси меняются вместе
        float bw = ImGui::CalcTextSize("1:1").x + 8 * s; vw -= bw + 3 * s;
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {3 * s, ImGui::GetStyle().FramePadding.y});
        ImGui::PushStyleColor(ImGuiCol_Button, S.lockScale ? ui::v4(IM_COL32(40, 150, 190, 255)) : ui::v4(ui::col::dark1));
        if (ImGui::Button("1:1", {bw, 0})) { S.lockScale = !S.lockScale; }
        ImGui::PopStyleColor(); ImGui::PopStyleVar();
        ui::tooltip(S.lockScale ? "Пропорции сохраняются: правка одной оси меняет остальные в том же отношении (щелчок — выключить)" : "Оси независимы (щелчок — сохранять пропорции)");
        ImGui::SameLine(0, 3 * s);
      }
      int ax = vecEdit("v", a, 3, dragSp(p.degrees ? .5f : p.step), o, vw, df);
      if (ax >= 0) {
        if (scaleLike && S.lockScale && ax < 3) {
          double f = before[ax] != 0 ? a[ax] / before[ax] : 0;
          for (int i = 0; i < 3; i++) if (i != ax) a[i] = before[ax] != 0 ? before[i] * f : a[ax];
        }
        v = Var::Vec3({(float)(a[0] / k), (float)(a[1] / k), (float)(a[2] / k)}); ch = true; }
      break; }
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

// строки «в мире» для 3D-объекта внутри родителя: положение, поворот и масштаб относительно мира (правка пересчитывает свои значения)
static void worldRows(Node* n) {
  if (!S.showWorld || !n->spatial() || !n->parent || !n->parent->spatial()) return;
  { const mat4& PG = n->parent->globalRef(); static const mat4 I; if (std::memcmp(PG.m, I.m, sizeof I.m) == 0) return; }   // родитель в начале координат — «в мире» то же самое
  mat4 G = n->global(); vec3 pos, rot, scl; decompose(G, pos, rot, scl);
  bool locked = n->fromInstance && !S.remote; const double k = 180 / PI;
  ImGui::PushID("world"); ImGui::BeginDisabled(locked);
  const char* tip = "Считается по всем родителям. Правка меняет собственные положение, поворот и масштаб так, чтобы в мире получилось заданное";
  { double a[3] = {niceScaled(pos.x, 1, true), niceScaled(pos.y, 1, true), niceScaled(pos.z, 1, true)};
    rowLabel("Положение в мире", tip, false); float w = fieldW(false); NumOpt o; o.decimals = S.numDecimals; o.step = .01;
    if (vecEdit("wp", a, 3, dragSp(.01f), o, w) >= 0) { n->setGlobalPos({(float)a[0], (float)a[1], (float)a[2]}); if (!s_remoteEdit) changed("Изменено: положение в мире"); } }
  { double a[3] = {niceScaled(rot.x, k, true), niceScaled(rot.y, k, true), niceScaled(rot.z, k, true)};
    rowLabel("Поворот в мире", tip, false); float w = fieldW(false); NumOpt o; o.angle = true; o.decimals = S.angDecimals; o.suffix = "°"; o.step = 1;
    if (vecEdit("wr", a, 3, dragSp(.5f), o, w) >= 0) { n->setGlobal(eulerTRS(pos, {(float)(a[0] / k), (float)(a[1] / k), (float)(a[2] / k)}, scl)); if (!s_remoteEdit) changed("Изменено: поворот в мире"); } }
  { double a[3] = {niceScaled(scl.x, 1, true), niceScaled(scl.y, 1, true), niceScaled(scl.z, 1, true)};
    rowLabel("Масштаб в мире", tip, false); float w = fieldW(false); NumOpt o; o.decimals = S.numDecimals; o.step = .01;
    if (vecEdit("ws", a, 3, dragSp(.01f), o, w) >= 0) { n->setGlobal(eulerTRS(pos, rot, {(float)a[0], (float)a[1], (float)a[2]})); if (!s_remoteEdit) changed("Изменено: масштаб в мире"); } }
  ImGui::EndDisabled(); ImGui::PopID();
}
// меню группы «Преобразование» (правый щелчок по заголовку): копировать, вставить, сбросить — для всех выделенных
static void transformMenu(Node* n) {
  static bool has = false; static Var cp, cr, cs;
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ui::tooltip("Правый щелчок — копировать, вставить или сбросить преобразование");
  if (!ImGui::BeginPopupContextItem("trm")) return;
  bool locked = n->fromInstance && !S.remote;
  auto each = [&](const char* label, const std::function<void(Node*)>& f) {
    auto sel = selection(); bool inSel = std::find(sel.begin(), sel.end(), n) != sel.end();
    if (inSel && sel.size() > 1) { for (Node* q : sel) if (!q->fromInstance && q->spatial()) f(q); } else f(n);
    if (!s_remoteEdit) changed(label); };
  if (ImGui::MenuItem("Копировать преобразование")) { has = true; cp = n->get("position"); cr = n->get("rotation"); cs = n->get("scale");
    ImGui::SetClipboardText(("position = " + cp.text() + "\nrotation = " + cr.text() + "\nscale = " + cs.text()).c_str()); }
  ImGui::BeginDisabled(!has || locked);
  if (ImGui::MenuItem("Вставить всё")) each("Вставлено преобразование", [&](Node* q) { q->set("position", cp); q->set("rotation", cr); q->set("scale", cs); });
  if (ImGui::MenuItem("Вставить положение")) each("Вставлено положение", [&](Node* q) { q->set("position", cp); });
  if (ImGui::MenuItem("Вставить поворот")) each("Вставлен поворот", [&](Node* q) { q->set("rotation", cr); });
  if (ImGui::MenuItem("Вставить масштаб")) each("Вставлен масштаб", [&](Node* q) { q->set("scale", cs); });
  ImGui::EndDisabled();
  ImGui::Separator();
  ImGui::BeginDisabled(locked);
  if (ImGui::MenuItem("Сбросить всё")) each("Сброшено преобразование", [](Node* q) { q->set("position", Var::Vec3({0, 0, 0})); q->set("rotation", Var::Vec3({0, 0, 0})); q->set("scale", Var::Vec3({1, 1, 1})); });
  if (ImGui::MenuItem("Сбросить поворот")) each("Сброшен поворот", [](Node* q) { q->set("rotation", Var::Vec3({0, 0, 0})); });
  if (ImGui::MenuItem("Сбросить масштаб")) each("Сброшен масштаб", [](Node* q) { q->set("scale", Var::Vec3({1, 1, 1})); });
  if (ImGui::MenuItem("Округлить до шага привязки")) each("Округлено преобразование", [](Node* q) {
    auto r = [](vec3 v, float st) { return vec3(std::round(v.x / st) * st, std::round(v.y / st) * st, std::round(v.z / st) * st); };
    q->set("position", Var::Vec3(r(q->v3("position"), S.snapT))); q->set("rotation", Var::Vec3(r(q->v3("rotation"), S.snapR * PI / 180))); q->set("scale", Var::Vec3(r(q->v3("scale"), S.snapS))); });
  ImGui::EndDisabled();
  ImGui::EndPopup();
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
  ImGui::SetNextItemWidth(-ImGui::GetFrameHeight() - 4 * s); ImGui::InputTextWithHint("##pf", "Фильтр свойств", &s_propFilter);
  ImGui::SameLine(0, 4 * s); ImGui::TextDisabled("(?)");
  if (ImGui::IsItemHovered() && ImGui::BeginTooltip()) { numHelpTooltip(); ImGui::Separator();
    ImGui::TextDisabled("Правый щелчок по названию свойства — копировать, вставить (и текстом из других программ), сбросить.");
    ImGui::TextDisabled("Правый щелчок по оси вектора — копировать/вставить вектор, всем осям, обнулить ось.");
    ImGui::TextDisabled("Знаки, шаги, диапазоны — «Настройки редактора → Точность»."); ImGui::EndTooltip(); }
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
      bool isTransform = c->name == "Node3D" && g == "Преобразование";
      bool open = true;
      if (!g.empty()) { open = groupOpen(c->name + g, g.c_str(), g != "Редактор");   // «Редактор → Описание» нужен редко
        if (isTransform) { ImGui::PushID("tr"); transformMenu(n); ImGui::PopID(); } }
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
      if (isTransform && s_propFilter.empty()) worldRows(n);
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
