// Рабочая область «2D»: интерфейс игры (Control) на рамке окна игры — выбор, перемещение, изменение размера, масштаб
#include "ed.h"
#include <imgui_internal.h>
#include <algorithm>

namespace ed {
namespace hud = game::hud;
static float s_zoom = 0; static ImVec2 s_pan{0, 0}; static bool s_userView = false; static ImVec2 s_lastAv{0, 0}; static bool s_snap2d = true;
static int s_drag = -1;            // -1 нет, 0 перемещение, 1..8 ручки
static ImVec2 s_dragStart; static vec4 s_p0, s_z0; static bool s_moved = false; static bool s_panning = false;

// прямоугольник родителя (рамка игры или родительский Control) в экранных координатах
static hud::Rect parentRect(Node* n, ImVec2 o, ImVec2 sz, float k) {
  std::vector<Node*> chain; for (Node* q = n->parent; q; q = q->parent) if (q->is("Control")) chain.push_back(q);
  hud::Rect r{o, {o.x + sz.x, o.y + sz.y}};
  for (size_t i = chain.size(); i-- > 0;) r = hud::rectOf(chain[i], r.a, {r.b.x - r.a.x, r.b.y - r.a.y}, k);
  return r;
}
static hud::Rect rectOfNode(Node* n, ImVec2 o, ImVec2 sz, float k) { hud::Rect p = parentRect(n, o, sz, k); return hud::rectOf(n, p.a, {p.b.x - p.a.x, p.b.y - p.a.y}, k); }
static bool visibleCtl(Node* n) { for (Node* q = n; q; q = q->parent) { if (q->is("Control") && !q->b("visible")) return false; if (q->spatial() && !q->b("visible")) return false; } return true; }

void canvas2d() {
  float s = ui::scale(); ImGuiIO& io = ImGui::GetIO(); SceneTab* t = tab(); Node* r = t ? t->root.get() : nullptr;
  // панель
  ImGui::SetCursorPos({6 * s, ImGui::GetCursorPosY() + 2 * s});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {2 * s, 2 * s});
  toolButton("sel2d", "ToolSelect", "Выделение и перемещение (перетаскивайте элементы, ручки меняют размер)", true); ImGui::SameLine(0, 10 * s);
  if (toolButton("snap2d", "SnapGrid", "Привязка к сетке 8 пикселей", s_snap2d)) s_snap2d = !s_snap2d; ImGui::SameLine(0, 10 * s);
  ImGui::TextDisabled("|"); ImGui::SameLine(0, 10 * s);
  bool zoomOut = toolButton("zl", "ZoomLess", "Уменьшить"); ImGui::SameLine();
  char zb[16]; snprintf(zb, sizeof zb, "%d%%", (int)std::round(std::max(s_zoom, .01f) * 100)); bool zr = ImGui::Button(zb); ui::tooltip("Вписать кадр"); ImGui::SameLine();
  bool zoomIn = toolButton("zm", "ZoomMore", "Увеличить"); ImGui::SameLine(0, 10 * s);
  ImGui::TextDisabled("Окно игры: %d × %d (Проект: Настройки)", S.cfg.width, S.cfg.height);
  ImGui::SameLine(); ImGui::TextDisabled("|  Добавить:"); ImGui::SameLine();
  for (const char* ty : {"Label", "Button", "ColorRect", "ProgressBar"}) { char id[32]; snprintf(id, sizeof id, "add_%s", ty); std::string tip = std::string("Добавить ") + ty;
    if (toolButton(id, ty, tip.c_str())) { Node* par = selected(); if (par && !par->is("Control") && par != r) par = nullptr; Node* n = addNode(ty, par ? par : r); (void)n; } ImGui::SameLine(); }
  ImGui::NewLine();
  ImGui::PopStyleVar();
  ImVec2 av = ImGui::GetContentRegionAvail(); av.x = std::max(av.x, 32.f); av.y = std::max(av.y, 32.f); ImVec2 p0 = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("##canvas", av, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle | ImGuiButtonFlags_MouseButtonRight);
  bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
  ImDrawList* dl = ImGui::GetWindowDrawList(); dl->PushClipRect(p0, {p0.x + av.x, p0.y + av.y}, true);
  dl->AddRectFilled(p0, {p0.x + av.x, p0.y + av.y}, IM_COL32(39, 39, 39, 255));
  float gw = (float)std::max(S.cfg.width, 1), gh = (float)std::max(S.cfg.height, 1);
  float fit = std::min((av.x - 60 * s) / gw, (av.y - 60 * s) / gh);
  if (!s_userView && (std::fabs(av.x - s_lastAv.x) > 1 || std::fabs(av.y - s_lastAv.y) > 1)) s_zoom = 0;   // пока вид не трогали — вписывать при изменении размера
  s_lastAv = av;
  if (s_zoom <= 0 || zr) { s_zoom = std::max(.05f, fit); s_pan = {0, 0}; if (zr) s_userView = false; }
  if (zoomIn || zoomOut || (hovered && io.MouseWheel != 0) || s_panning) s_userView = true;
  ImVec2 mouse = io.MousePos;
  auto zoomAt = [&](float k, ImVec2 at) { float nz = clampf(s_zoom * k, .05f, 16); ImVec2 c{p0.x + av.x * .5f + s_pan.x, p0.y + av.y * .5f + s_pan.y};
    s_pan.x += (at.x - c.x) * (1 - nz / s_zoom); s_pan.y += (at.y - c.y) * (1 - nz / s_zoom); s_zoom = nz; };
  if (zoomIn) zoomAt(1.25f, {p0.x + av.x * .5f, p0.y + av.y * .5f}); if (zoomOut) zoomAt(.8f, {p0.x + av.x * .5f, p0.y + av.y * .5f});
  if (hovered && io.MouseWheel != 0) zoomAt(std::pow(1.15f, io.MouseWheel), mouse);
  if (hovered && (ImGui::IsMouseClicked(ImGuiMouseButton_Middle) || ImGui::IsMouseClicked(ImGuiMouseButton_Right))) s_panning = true;
  if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle) && !ImGui::IsMouseDown(ImGuiMouseButton_Right)) s_panning = false;
  if (s_panning) { s_pan.x += io.MouseDelta.x; s_pan.y += io.MouseDelta.y; }
  float k = s_zoom; ImVec2 fsz{gw * k, gh * k};
  ImVec2 o{std::floor(p0.x + (av.x - fsz.x) * .5f + s_pan.x), std::floor(p0.y + (av.y - fsz.y) * .5f + s_pan.y)};
  // сетка
  float step = 64 * k; while (step < 16) step *= 2; while (step > 128) step *= .5f;
  for (float x = std::fmod(o.x - p0.x, step); x < av.x; x += step) dl->AddLine({p0.x + x, p0.y}, {p0.x + x, p0.y + av.y}, IM_COL32(255, 255, 255, 10));
  for (float y = std::fmod(o.y - p0.y, step); y < av.y; y += step) dl->AddLine({p0.x, p0.y + y}, {p0.x + av.x, p0.y + y}, IM_COL32(255, 255, 255, 10));
  // кадр игры
  dl->AddRectFilled(o, {o.x + fsz.x, o.y + fsz.y}, IM_COL32(65, 65, 65, 255));
  dl->AddRect({o.x - 1, o.y - 1}, {o.x + fsz.x + 1, o.y + fsz.y + 1}, IM_COL32(150, 120, 240, 255), 0, 0, 2);
  dl->AddText({o.x, o.y - ImGui::GetFontSize() - 4 * s}, IM_COL32(170, 150, 240, 255), "Окно игры");
  if (r) hud::draw(dl, r, o, fsz, k, false, [](Node*, const char*, const Var*) {}, {-1e9f, -1e9f}, false, false);
  // элементы
  std::vector<Node*> ctls; if (r) r->walk([&](Node* n) { if (n->is("Control") && visibleCtl(n)) ctls.push_back(n); });
  // пунктир вокруг всех элементов
  for (Node* n : ctls) { hud::Rect rr = rectOfNode(n, o, fsz, k); if (!isSelected(n)) dl->AddRect(rr.a, rr.b, IM_COL32(255, 255, 255, 40)); }
  Node* sel = selected(); bool canEdit = sel && sel->is("Control") && !sel->fromInstance && sel->i("anchor") != 9;
  hud::Rect sr{}; ImVec2 hp[9];
  if (canEdit) {
    sr = rectOfNode(sel, o, fsz, k);
    dl->AddRect({sr.a.x - 1, sr.a.y - 1}, {sr.b.x + 1, sr.b.y + 1}, ui::col::accent, 0, 0, 2);
    float mx = (sr.a.x + sr.b.x) * .5f, my = (sr.a.y + sr.b.y) * .5f;
    ImVec2 pts[9] = {{0, 0}, sr.a, {mx, sr.a.y}, {sr.b.x, sr.a.y}, {sr.b.x, my}, sr.b, {mx, sr.b.y}, {sr.a.x, sr.b.y}, {sr.a.x, my}};
    for (int i = 1; i <= 8; i++) { hp[i] = pts[i]; float h = 4 * s; dl->AddRectFilled({pts[i].x - h, pts[i].y - h}, {pts[i].x + h, pts[i].y + h}, IM_COL32(255, 255, 255, 255)); dl->AddRect({pts[i].x - h, pts[i].y - h}, {pts[i].x + h, pts[i].y + h}, ui::col::accent); }
    // привязка: значок в точке якоря
    hud::Rect pr = parentRect(sel, o, fsz, k); int an = clampi(sel->i("anchor"), 0, 8); ImVec2 ap{pr.a.x + (pr.b.x - pr.a.x) * (an % 3) * .5f, pr.a.y + (pr.b.y - pr.a.y) * (an / 3) * .5f};
    dl->AddCircleFilled(ap, 5 * s, IM_COL32(110, 220, 140, 255)); dl->AddLine(ap, {mx, my}, IM_COL32(110, 220, 140, 120), 1);
  }
  // мышь
  if (hovered && ImGui::IsMouseClicked(0)) {
    s_drag = -1; s_moved = false;
    if (canEdit) for (int i = 1; i <= 8; i++) if (std::fabs(mouse.x - hp[i].x) < 7 * s && std::fabs(mouse.y - hp[i].y) < 7 * s) s_drag = i;
    if (s_drag < 0) {
      Node* hit = nullptr; for (Node* n : ctls) { hud::Rect rr = rectOfNode(n, o, fsz, k); if (mouse.x >= rr.a.x && mouse.y >= rr.a.y && mouse.x < rr.b.x && mouse.y < rr.b.y) hit = n; }
      if (hit) { while (hit->fromInstance && hit->parent) hit = hit->parent; if (!isSelected(hit) || io.KeyCtrl) select(hit, io.KeyCtrl); s_drag = 0; }
      else if (!io.KeyCtrl) deselect();
    }
    sel = selected();
    if (sel && sel->is("Control") && sel->i("anchor") != 9) { s_p0 = sel->get("position").v; s_z0 = sel->get("size").v; s_dragStart = mouse; } else s_drag = -1;
  }
  if (s_drag >= 0 && ImGui::IsMouseDown(0) && sel && sel->is("Control") && !sel->fromInstance) {
    float dx = (mouse.x - s_dragStart.x) / k, dy = (mouse.y - s_dragStart.y) / k;
    auto sn = [&](float v) { return s_snap2d && !io.KeyAlt ? std::round(v / 8) * 8 : std::round(v); };
    if (std::fabs(dx) + std::fabs(dy) > .5f) s_moved = true;
    if (s_moved) {
      if (s_drag == 0) sel->set("position", Var::Vec2(sn(s_p0.x + dx), sn(s_p0.y + dy)));
      else {
        int an = clampi(sel->i("anchor"), 0, 8); float ax = (an % 3) * .5f, ay = (an / 3) * .5f;
        // левый/верхний край в единицах игры относительно якоря
        float L = s_p0.x - s_z0.x * ax, T = s_p0.y - s_z0.y * ay, Rr = L + s_z0.x, B = T + s_z0.y;
        int h = s_drag;
        if (h == 1 || h == 7 || h == 8) L = std::min(sn(L + dx), Rr - 4); if (h == 3 || h == 4 || h == 5) Rr = std::max(sn(Rr + dx), L + 4);
        if (h == 1 || h == 2 || h == 3) T = std::min(sn(T + dy), B - 4); if (h == 5 || h == 6 || h == 7) B = std::max(sn(B + dy), T + 4);
        float w = Rr - L, hh = B - T; sel->set("size", Var::Vec2(w, hh)); sel->set("position", Var::Vec2(L + w * ax, T + hh * ay));
      }
    }
  }
  if (s_drag >= 0 && !ImGui::IsMouseDown(0)) { if (s_moved) changed(s_drag == 0 ? "Перемещён элемент интерфейса" : "Изменён размер элемента"); s_drag = -1; }
  // стрелки
  if (canEdit && (hovered || ImGui::IsWindowFocused()) && !io.WantTextInput) {
    float st = io.KeyShift ? 8.f : 1.f; vec4 p = sel->get("position").v; bool mv = false;
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) { p.x -= st; mv = true; } if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) { p.x += st; mv = true; }
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) { p.y -= st; mv = true; } if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) { p.y += st; mv = true; }
    if (mv) { sel->set("position", Var::Vec2(p.x, p.y)); changed("Перемещён элемент интерфейса"); }
    if (ImGui::IsKeyPressed(ImGuiKey_Delete)) deleteSelection();
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_D)) duplicateSelection();
  }
  // курсор над ручками
  if (canEdit && hovered) for (int i = 1; i <= 8; i++) if (std::fabs(mouse.x - hp[i].x) < 7 * s && std::fabs(mouse.y - hp[i].y) < 7 * s)
    ImGui::SetMouseCursor(i == 2 || i == 6 ? ImGuiMouseCursor_ResizeNS : i == 4 || i == 8 ? ImGuiMouseCursor_ResizeEW : i == 1 || i == 5 ? ImGuiMouseCursor_ResizeNWSE : ImGuiMouseCursor_ResizeNESW);
  if (ctls.empty()) {
    const char* m1 = r ? "В сцене нет элементов интерфейса" : "Сцена пуста"; const char* m2 = "Кнопки выше добавят Label, Button, ColorRect или ProgressBar — они рисуются поверх игры.";
    ImVec2 a = ImGui::CalcTextSize(m1), b = ImGui::CalcTextSize(m2); ImVec2 cc{o.x + fsz.x * .5f, o.y + fsz.y * .5f};
    dl->AddText({cc.x - a.x * .5f, cc.y - a.y - 4 * s}, IM_COL32(225, 228, 235, 255), m1); dl->AddText({cc.x - b.x * .5f, cc.y + 4 * s}, IM_COL32(165, 170, 180, 255), m2);
  }
  dl->PopClipRect();
  if (ImGui::BeginDragDropTarget()) { if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("QFILE")) { std::string f((const char*)p->Data, p->DataSize - 1); if (fs::ext(f) == ".tscn") instanceScene(f, nullptr); } ImGui::EndDragDropTarget(); }
}
}
