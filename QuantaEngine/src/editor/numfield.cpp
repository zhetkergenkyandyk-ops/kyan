// Точные поля чисел для инспектора и настроек: перетаскивание, ввод формулы с единицами, шаг колесом и кнопками
#include "ed.h"
#include "../core/numtext.h"
#include <imgui_internal.h>
#include <cmath>
#include <cstring>

namespace ed {
namespace {
struct Edit { ImGuiID id = 0; std::string buf, err; bool focus = false, wasActive = false; int idle = 0; };
Edit s_ed;

// текст для правки: значение полностью, без хвоста ошибок округления (45.0000003 → 45.0000003 остаётся, 0.30000000000000004 → 0.3)
std::string editText(double v, bool isInt) {
  if (isInt) { char b[32]; snprintf(b, sizeof b, "%lld", (long long)std::llround(v)); return b; }
  std::string s = numtext::fmtDouble(v);
  char b[40]; snprintf(b, sizeof b, "%.12g", v);
  if (std::strtod(b, nullptr) != v && s.size() > strlen(b) + 3) s = b;   // 17 цифр «шума» — 12 значащих достаточно для правки
  return s;
}
double clampd(double v, double a, double b) { return v < a ? a : v > b ? b : v; }

// ввод формулы вместо перетаскивания; true — значение принято
bool textEdit(const char* id, double& v, const NumOpt& o, bool isInt, float width) {
  bool ch = false;
  if (s_ed.focus) ImGui::SetKeyboardFocusHere();
  ImGui::PushStyleColor(ImGuiCol_FrameBg, ui::v4(s_ed.err.empty() ? IM_COL32(28, 50, 74, 255) : IM_COL32(80, 28, 36, 255)));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1); ImGui::PushStyleColor(ImGuiCol_Border, ui::v4(s_ed.err.empty() ? ui::col::accent : IM_COL32(255, 90, 90, 255)));
  ImGui::SetNextItemWidth(width);
  ImGui::InputText(id, &s_ed.buf, ImGuiInputTextFlags_AutoSelectAll);
  ImGui::PopStyleColor(2); ImGui::PopStyleVar();
  bool active = ImGui::IsItemActive();
  if (active) { s_ed.wasActive = true; s_ed.focus = false; s_ed.idle = 0; }
  else if (++s_ed.idle > 4 && !s_ed.wasActive) { s_ed.id = 0; return false; }   // фокус не получен (окно закрыли, прокрутили) — выходим из правки
  if (active && ImGui::BeginTooltip()) {
    if (!s_ed.err.empty()) ImGui::TextColored({1, .55f, .55f, 1}, "%s", s_ed.err.c_str());
    ImGui::TextDisabled("Enter — принять, Esc — отмена. Формулы и единицы: 1/3, 25 см, 45°, +=0,5, x*2");
    ImGui::EndTooltip();
  }
  if (ImGui::IsItemDeactivated() && s_ed.wasActive) {
    bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape)) { s_ed.id = 0; return false; }
    numtext::Ctx c; c.cur = v; c.angleDeg = o.angle; double r; std::string err;
    if (numtext::eval(s_ed.buf, c, r, &err)) {
      if (isInt) r = std::round(r);
      double cl = clampd(r, o.hardMn, o.hardMx);
      if (cl != r) { char b[160]; snprintf(b, sizeof b, "Значение ограничено: %s (допустимо %s … %s)", editText(cl, isInt).c_str(),
                                            o.hardMn < -1e299 ? "−∞" : editText(o.hardMn, isInt).c_str(), o.hardMx > 1e299 ? "∞" : editText(o.hardMx, isInt).c_str()); showToast(b); }
      v = cl; ch = true; s_ed.id = 0;
    } else if (enter) { s_ed.err = err; s_ed.focus = true; s_ed.wasActive = false; s_ed.idle = 0; }   // Enter с ошибкой — правка остаётся открытой
    else { showToast("Не принято: " + err); s_ed.id = 0; }
  }
  return ch;
}

// поведение поля после перетаскивания: начать ввод, шаг колесом, полоса заполнения
bool afterDrag(ImGuiID gid, double& v, double before, float speed, const NumOpt& o, bool isInt, bool& ch) {
  ImGuiIO& io = ImGui::GetIO();
  bool start = (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) || (ImGui::IsItemActivated() && io.KeyCtrl && ImGui::IsMouseDown(0)) ||
               (ImGui::IsItemFocused() && !ImGui::IsItemActive() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)));
  if (start) { v = before; ch = false; s_ed = Edit(); s_ed.id = gid; s_ed.buf = editText(v, isInt); s_ed.focus = true; ImGui::ClearActiveID(); return true; }
  if (S.wheelStep && io.KeyCtrl && ImGui::IsItemHovered()) {
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    if (io.MouseWheel != 0) {
      double st = o.step > 0 ? o.step : speed; if (isInt) st = std::max(1.0, std::round(st));
      if (io.KeyShift) st *= 10; if (io.KeyAlt && !isInt) st *= .1;
      v = clampd(v + (io.MouseWheel > 0 ? st : -st), std::max(o.hardMn, o.mn), std::min(o.hardMx, std::max(o.mx, v)));
      if (!isInt) v = std::round(v / st) * st;   // ровно по шагу: 0,30000000000000004 не копится
      ch = true;
    }
  }
  if (o.fill && o.mx > o.mn) {
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); float t = (float)clampd((v - o.mn) / (o.mx - o.mn), 0, 1);
    if (t > 0) ImGui::GetWindowDrawList()->AddRectFilled(a, {a.x + (b.x - a.x) * t, b.y}, IM_COL32(54, 214, 245, 38), ImGui::GetStyle().FrameRounding,
                                                         t < .999f ? ImDrawFlags_RoundCornersLeft : ImDrawFlags_RoundCornersAll);
  }
  return false;
}

bool stepButtons(double& v, const NumOpt& o, float speed, bool isInt) {
  bool ch = false; float bw = ImGui::GetFrameHeight();
  double st = o.step > 0 ? o.step : speed; if (isInt) st = std::max(1.0, std::round(st));
  ImGuiIO& io = ImGui::GetIO(); if (io.KeyShift) st *= 10; if (io.KeyAlt && !isInt) st *= .1;
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, ImGui::GetStyle().FramePadding.y}); ImGui::PushButtonRepeat(true);
  ImGui::SameLine(0, 2); if (ImGui::Button("-##dec", {bw, 0})) { v -= st; ch = true; }
  ImGui::SameLine(0, 2); if (ImGui::Button("+##inc", {bw, 0})) { v += st; ch = true; }
  ImGui::PopButtonRepeat(); ImGui::PopStyleVar();
  if (ch) { if (!isInt) v = std::round(v / st) * st; v = clampd(v, std::max(o.hardMn, o.mn), std::min(o.hardMx, std::max(o.mx, v))); }
  return ch;
}
}  // namespace

bool numEditing() { return s_ed.id != 0; }

std::string numFormat(double v, int decimals, const std::string& suffix, bool active) {
  int d = clampi(decimals, 0, 9);
  if (S.trimZeros && !active) {   // наименьшее число знаков, при котором показ не меняется (во время перетаскивания — все, чтобы цифры не прыгали)
    char full[64]; snprintf(full, sizeof full, "%.*f", d, v);
    for (int k = 0; k < d; k++) { char b[64]; snprintf(b, sizeof b, "%.*f", k, v); if (std::strtod(b, nullptr) == std::strtod(full, nullptr)) { d = k; break; } }
  }
  char f[24]; snprintf(f, sizeof f, "%%.%df", d); std::string r = f;
  if (!suffix.empty()) { r += ' '; for (char ch : suffix) { if (ch == '%') r += '%'; r += ch; } }   // «%» в единицах — для printf удваивается
  return r;
}

bool numDouble(const char* id, double& v, float speed, const NumOpt& o, float width) {
  if (v == 0) v = 0.0;   // −0 показывается как 0
  ImGuiID gid = ImGui::GetID(id); double before = v; bool ch = false;
  float w = width; if (o.buttons) w -= 2 * (ImGui::GetFrameHeight() + 2);
  if (s_ed.id == gid) ch = textEdit(id, v, o, false, w);
  else {
    bool active = ImGui::GetActiveID() == gid;
    std::string fmt = o.prefix + numFormat(v, o.decimals, o.suffix, active);
    double lo = o.mn, hi = o.mx; bool ranged = lo > -1e299 && hi < 1e299 && hi > lo;
    if (ranged) { lo = std::min(lo, v); hi = std::max(hi, v); }   // значение, введённое формулой за пределами, при перетаскивании не прыгает к краю
    ImGui::SetNextItemWidth(w);
    ch = ImGui::DragScalar(id, ImGuiDataType_Double, &v, speed, ranged ? &lo : nullptr, ranged ? &hi : nullptr, fmt.c_str(), ImGuiSliderFlags_NoRoundToFormat | ImGuiSliderFlags_NoInput);
    if (ch) v = clampd(v, o.hardMn, o.hardMx);
    afterDrag(gid, v, before, speed, o, false, ch);
  }
  if (o.buttons) { ImGui::PushID(id); ch |= stepButtons(v, o, speed, false); ImGui::PopID(); }
  return ch && v != before;
}

bool numInt(const char* id, int64_t& v, float speed, int64_t mn, int64_t mx, float width, const char* suffix) {
  ImGuiID gid = ImGui::GetID(id); int64_t before = v; bool ch = false; double d = (double)v;
  NumOpt o; o.mn = o.hardMn = (double)mn; o.mx = o.hardMx = (double)mx; o.step = 1; o.buttons = S.stepButtons;
  float w = width; if (o.buttons) w -= 2 * (ImGui::GetFrameHeight() + 2);
  if (s_ed.id == gid) ch = textEdit(id, d, o, true, w);
  else {
    std::string fmt = "%lld"; if (suffix && *suffix) { fmt += " "; fmt += suffix; }
    ImGui::SetNextItemWidth(w); long long x = (long long)v, lo = (long long)mn, hi = (long long)mx;
    ch = ImGui::DragScalar(id, ImGuiDataType_S64, &x, speed, &lo, &hi, fmt.c_str(), ImGuiSliderFlags_NoInput | ImGuiSliderFlags_AlwaysClamp);
    d = (double)x; afterDrag(gid, d, (double)before, speed, o, true, ch);
  }
  if (o.buttons) { ImGui::PushID(id); ch |= stepButtons(d, o, 1, true); ImGui::PopID(); }
  if (ch) v = (int64_t)std::llround(clampd(d, (double)mn, (double)mx));
  return ch && v != before;
}

void numHelpTooltip() {
  ImGui::TextUnformatted("Числа в инспекторе");
  ImGui::TextDisabled("Перетаскивание: Shift — в 10 раз быстрее, Alt — в 10 раз медленнее.");
  ImGui::TextDisabled("Ctrl+щелчок, двойной щелчок или Enter — ввести значение или формулу:");
  ImGui::BulletText("1/3   2*pi   sqrt(2)   0,5   1e-3   (запятая или точка)");
  ImGui::BulletText("25 см   1 м 20 см   3 мм   2 км   1 мин 30 с   250 мс   500 г");
  ImGui::BulletText("45°   0,5 рад   0,25 об   sin(30) — функции в градусах");
  ImGui::BulletText("+=0,5   -=1   *=2   /=4   x*1,1 — от текущего значения");
  ImGui::BulletText("50% — половина;  round(x; 2), min(a; b), max(a; b), clamp(x; 0; 1)");
  ImGui::TextDisabled("Ctrl + колесо мыши над числом — шаг (Shift ×10, Alt ×0,1).");
}
}  // namespace ed
