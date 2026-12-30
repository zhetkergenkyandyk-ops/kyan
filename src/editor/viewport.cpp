// 3D-вьюпорт редактора: камера, выбор и подсветка объектов, перетаскивание мышью (с прилипанием к поверхностям),
// гизмо перемещения/вращения/масштаба, контекстное меню, быстрое создание, значки, формы, оси, перетаскивание файлов
#include "ed.h"
#include <functional>
#include "../platform/app.h"
#include "../game/physics.h"
#include "../game/behaviors.h"
#include <ImGuizmo.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cstring>
#include <unordered_set>

namespace ed {
static ImVec2 s_pos, s_size{1, 1};        // экранный прямоугольник картинки
static mat4 s_V, s_P;                      // вид и проекция в стиле OpenGL (для гизмо и проекции точек)
static float s_near = .05f;
static bool s_flying = false, s_orbit = false, s_pan = false;
static bool s_lmbArmed = false, s_pressOnGizmo = false, s_boxSel = false; static ImVec2 s_pressPos;
static bool s_wasUsing = false; static std::map<uint64_t, mat4> s_G0; static mat4 s_G0p; static uint64_t s_primary = 0;
static ImDrawList* s_dl = nullptr;
// работа с объектами мышью
static uint64_t s_hoverId = 0;
static bool s_dragArmed = false, s_dragging = false; static vec3 s_dragGrab; static float s_dragBottom0 = 0; static vec3 s_dragDelta{0, 0, 0};
static std::map<uint64_t, mat4> s_dragG0; static uint64_t s_dragLead = 0;
static bool s_rmbArmed = false, s_ctxRequest = false; static double s_rmbT = 0; static float s_rmbMove = 0; static vec3 s_ctxPt{0, 0, 0};
// выбор по видеокарте (как hit proxies в UE): рендер пишет номер рисунка в каждый пиксель, область под курсором приходит
// через пару кадров; здесь — для кадров «в пути»: рисунок → узел и камера того кадра
struct PickFrame { uint32_t tag = 0; std::vector<uint64_t> ids; mat4 V, P; };
static PickFrame s_pf[4]; static uint32_t s_pickTag = 0;
static std::unordered_set<uint64_t> s_drawn;   // узлы (и их предки), у которых в этом кадре есть рисунки — им хватает обводки
static bool s_gizmoDrawn = false;              // гизмо рисовалось в этом кадре (иначе ImGuizmo помнит старое положение и «съедает» щелчки)
static bool gizmoOver() { return s_gizmoDrawn && (ImGuizmo::IsOver() || ImGuizmo::IsUsing()); }

static mat4 glPersp(float fovy, float aspect, float n, float f) { mat4 r = mat4::zero(); float t = 1 / std::tan(fovy * .5f); r.m[0] = t / aspect; r.m[5] = t; r.m[10] = -(f + n) / (f - n); r.m[11] = -1; r.m[14] = -2 * f * n / (f - n); return r; }
static mat4 glOrtho(float hw, float hh, float n, float f) { mat4 r; r.m[0] = 1 / hw; r.m[5] = 1 / hh; r.m[10] = -2 / (f - n); r.m[14] = -(f + n) / (f - n); return r; }
static bool toScreen(vec3 p, ImVec2& out) {
  vec4 c = s_P * (s_V * vec4(p, 1)); if (c.w <= 1e-5f) return false;
  out = {s_pos.x + (c.x / c.w * .5f + .5f) * s_size.x, s_pos.y + (1 - (c.y / c.w * .5f + .5f)) * s_size.y}; return true;
}
static void line3(vec3 a, vec3 b, ImU32 col, float th = 1.5f) {
  vec3 va = xformPoint(s_V, a), vb = xformPoint(s_V, b); float zn = -s_near * 1.01f;
  if (va.z > zn && vb.z > zn) return;
  if (va.z > zn) { float t = (zn - vb.z) / (va.z - vb.z); va = vb + (va - vb) * t; }
  else if (vb.z > zn) { float t = (zn - va.z) / (vb.z - va.z); vb = va + (vb - va) * t; }
  mat4 I = inverse(s_V); ImVec2 sa, sb; if (toScreen(xformPoint(I, va), sa) && toScreen(xformPoint(I, vb), sb)) s_dl->AddLine(sa, sb, col, th);
}
static void rayFrom(ImVec2 m, vec3& ro, vec3& rd) {
  float nx = (m.x - s_pos.x) / s_size.x * 2 - 1, ny = 1 - (m.y - s_pos.y) / s_size.y * 2;
  mat4 IVP = inverse(s_P * s_V); vec4 a = IVP * vec4(nx, ny, -1, 1), b = IVP * vec4(nx, ny, 1, 1);
  vec3 pa = a.xyz() / a.w, pb = b.xyz() / b.w; ro = pa; rd = normalize(pb - pa);
}
static Node* pickRoot(Node* n) { while (n && n->fromInstance && n->parent) n = n->parent; return n; }

// ---------------- камера ----------------
static void setView(Cam& c, float yaw, float pitch) { c.yaw = yaw; c.pitch = clampf(pitch, -1.5697f, 1.5697f); }
static void focusSelection(SceneTab* t) {
  AABB b; for (Node* n : selection()) { AABB w = world::worldBox(n); if (w.valid()) { b.add(w.lo); b.add(w.hi); } else if (n->spatial()) { vec3 p = n->global().pos(); b.add(p - vec3(.5f)); b.add(p + vec3(.5f)); } }
  if (!b.valid()) return; t->cam.pivot = (b.lo + b.hi) * .5f; t->cam.dist = clampf(length(b.hi - b.lo) * 1.1f + .5f, .5f, 2000);
}
static void frameScene(SceneTab* t) {
  if (!t->root || t->root->children.empty()) { t->camInit = true; return; }
  AABB b; std::function<void(Node*)> rec = [&](Node* n) { if (n->type != "CollisionShape3D") { AABB w = world::worldBox(n); if (w.valid()) { b.add(w.lo); b.add(w.hi); } } for (auto& ch : n->children) rec(ch.get()); };
  rec(t->root.get()); if (!b.valid()) return; t->camInit = true;
  t->cam.pivot = (b.lo + b.hi) * .5f; t->cam.pivot.y = b.lo.y + std::min(b.hi.y - b.lo.y, 2.f) * .5f;
  t->cam.dist = clampf(length(b.hi - b.lo) * .62f, 3.f, 400);
}
static void cameraInput(SceneTab* t, bool hovered) {
  ImGuiIO& io = ImGui::GetIO(); Cam& c = t->cam; float s = ui::scale(); (void)s;
  // полёт: правая кнопка + WASD
  // правая кнопка: короткий щелчок — контекстное меню, удержание или движение мыши — полёт
  if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) { s_rmbArmed = true; s_rmbT = app::time(); s_rmbMove = 0; }
  if (s_rmbArmed) {
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right)) { s_rmbArmed = false; if (!s_flying) s_ctxRequest = true; }
    else if (!s_flying) { s_rmbMove += std::fabs(io.MouseDelta.x) + std::fabs(io.MouseDelta.y);
      if (s_rmbMove > 4 || app::time() - s_rmbT > .22) { s_flying = true; if (!app::hidden) app::setCursorLocked(true); } }
  }
  if (s_flying && !ImGui::IsMouseDown(ImGuiMouseButton_Right)) { s_flying = false; s_rmbArmed = false; if (app::cursorLocked()) app::setCursorLocked(false); }
  if (s_flying) {
    vec3 eye = c.eye(); float dx = (float)app::in.dx, dy = (float)app::in.dy;
    if (!app::cursorLocked()) { dx = io.MouseDelta.x; dy = io.MouseDelta.y; }
    setView(c, c.yaw - dx * .0035f, c.pitch - dy * .0035f);
    mat4 B = c.basis(); vec3 r = B.col(0), u = {0, 1, 0}, f = c.fwd();
    vec3 mv{0, 0, 0};
    if (ImGui::IsKeyDown(ImGuiKey_W)) mv += f; if (ImGui::IsKeyDown(ImGuiKey_S)) mv -= f;
    if (ImGui::IsKeyDown(ImGuiKey_D)) mv += r; if (ImGui::IsKeyDown(ImGuiKey_A)) mv -= r;
    if (ImGui::IsKeyDown(ImGuiKey_E)) mv += u; if (ImGui::IsKeyDown(ImGuiKey_Q)) mv -= u;
    if (app::in.wheel != 0) S.flySpeed = clampf(S.flySpeed * std::pow(1.2f, (float)app::in.wheel), .2f, 200);
    float sp = S.flySpeed * (io.KeyShift ? 3.f : 1.f) * (io.KeyAlt ? .3f : 1.f);
    eye += mv * (sp * S.dt);
    c.pivot = eye + c.fwd() * c.dist;
    ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    return;
  }
  // средняя кнопка: вращение, Shift — сдвиг, Ctrl — приближение
  if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) { if (io.KeyShift) s_pan = true; else s_orbit = true; }
  if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle)) s_orbit = s_pan = false;
  ImVec2 d = io.MouseDelta;
  if (s_orbit && io.KeyCtrl) c.dist = clampf(c.dist * std::pow(1.01f, d.y), .05f, 5000);
  else if (s_orbit) setView(c, c.yaw - d.x * .006f, c.pitch - d.y * .006f);
  if (s_pan) { mat4 B = c.basis(); float k = (c.ortho ? c.dist : c.dist * 2 * std::tan(c.fov * PI / 360)) / std::max(s_size.y, 1.f);
    c.pivot -= B.col(0) * (d.x * k); c.pivot += B.col(1) * (d.y * k); }
  // Alt + левая: вращение (как в Maya)
  if (hovered && io.KeyAlt && ImGui::IsMouseDragging(ImGuiMouseButton_Left)) setView(c, c.yaw - d.x * .006f, c.pitch - d.y * .006f);
  if (hovered && io.MouseWheel != 0) { if (io.KeyCtrl) c.fov = clampf(c.fov - io.MouseWheel * 2, 10, 140); else c.dist = clampf(c.dist * std::pow(.87f, io.MouseWheel), .05f, 5000); }
  // клавиши вида
  if ((hovered || ImGui::IsWindowFocused()) && !io.WantTextInput) {
    bool ctrl = io.KeyCtrl;
    if (ImGui::IsKeyPressed(ImGuiKey_Keypad1)) setView(c, ctrl ? PI : 0, 0);
    if (ImGui::IsKeyPressed(ImGuiKey_Keypad3)) setView(c, ctrl ? -PI / 2 : PI / 2, 0);
    if (ImGui::IsKeyPressed(ImGuiKey_Keypad7)) setView(c, 0, ctrl ? 1.5697f : -1.5697f);
    if (ImGui::IsKeyPressed(ImGuiKey_Keypad5)) c.ortho = !c.ortho;
    if (ImGui::IsKeyPressed(ImGuiKey_Keypad4)) setView(c, c.yaw - PI / 12, c.pitch);
    if (ImGui::IsKeyPressed(ImGuiKey_Keypad6)) setView(c, c.yaw + PI / 12, c.pitch);
    if (ImGui::IsKeyPressed(ImGuiKey_Keypad8)) setView(c, c.yaw, c.pitch + PI / 12);
    if (ImGui::IsKeyPressed(ImGuiKey_Keypad2)) setView(c, c.yaw, c.pitch - PI / 12);
    if (ImGui::IsKeyPressed(ImGuiKey_F) && !ctrl) focusSelection(t);
  }
}

// ---------------- значки и формы ----------------
struct IconHit { ImVec2 p; Node* n; };
static std::vector<IconHit> s_icons;
static const ImU32 C_SHAPE = IM_COL32(80, 175, 235, 210), C_SHAPE_OFF = IM_COL32(80, 120, 150, 120), C_SEL = IM_COL32(255, 145, 30, 255), C_CAM = IM_COL32(200, 120, 230, 230), C_LIGHT = IM_COL32(255, 220, 110, 220);
static void bracketBox(const AABB& b, const mat4& M, ImU32 col) {
  vec3 c[8]; for (int i = 0; i < 8; i++) c[i] = xformPoint(M, {i & 1 ? b.hi.x : b.lo.x, i & 2 ? b.hi.y : b.lo.y, i & 4 ? b.hi.z : b.lo.z});
  vec3 ext = b.hi - b.lo; float L = .25f;
  for (int i = 0; i < 8; i++) for (int ax = 0; ax < 3; ax++) { int j = i ^ (1 << ax); line3(c[i], c[i] + (c[j] - c[i]) * L, col, 2.f); }
  (void)ext;
}
static void circle3(vec3 c, vec3 a, vec3 b, float r, ImU32 col, int seg = 48) { vec3 prev = c + a * r; for (int i = 1; i <= seg; i++) { float t = i * TAU / seg; vec3 p = c + (a * std::cos(t) + b * std::sin(t)) * r; line3(prev, p, col, 1.2f); prev = p; } }
static void cameraFrustum(Node* n, ImU32 col) {
  float asp = (float)S.cfg.width / std::max(S.cfg.height, 1); float d = 1.2f; float hh, hw;
  rnd::Camera rc; game::cameraFromNode(n, n->global(), asp, rc); mat4 G = inverse(rc.view);   // как в игре: со сдвигами и режимом поля зрения
  if (rc.ortho) { hh = rc.size * .5f; hw = hh * asp; } else { hh = std::tan(rc.fov * PI / 360) * d; hw = hh * asp; }
  vec3 o = G.pos(); vec3 c[4]; int k = 0; for (float y : {-1.f, 1.f}) for (float x : {-1.f, 1.f}) c[k++] = xformPoint(G, {x * hw, y * hh, -d});
  bool ortho = n->i("projection") == 1; vec3 o2[4]; for (int i = 0; i < 4; i++) o2[i] = ortho ? xformPoint(G, {(i & 1 ? 1 : -1) * hw, (i & 2 ? 1 : -1) * hh, 0}) : o;
  for (int i = 0; i < 4; i++) line3(o2[i], c[i], col);
  line3(c[0], c[1], col); line3(c[1], c[3], col); line3(c[3], c[2], col); line3(c[2], c[0], col);
  vec3 up1 = xformPoint(G, {-hw * .5f, hh * 1.1f, -d}), up2 = xformPoint(G, {hw * .5f, hh * 1.1f, -d}), up3 = xformPoint(G, {0, hh * 1.6f, -d});
  line3(up1, up2, col); line3(up2, up3, col); line3(up3, up1, col);
}
static void drawGizmos(Node* root) {
  s_icons.clear(); float s = ui::scale(); std::vector<vec3> L;
  root->walk([&](Node* n) {
    if (n->freed) return;
    bool vis = true; for (Node* q = n; q; q = q->parent) if (q->spatial() && !q->b("visible")) { vis = false; break; }
    bool sel = isSelected(n) || (n->parent && isSelected(n->parent) && n->type == "CollisionShape3D");
    if (n->type == "CollisionShape3D" && vis) { L.clear(); phys::shapeLines(n, L); ImU32 c = n->b("disabled") ? C_SHAPE_OFF : sel ? IM_COL32(120, 210, 255, 255) : C_SHAPE; for (size_t i = 0; i + 1 < L.size(); i += 2) line3(L[i], L[i + 1], c, sel ? 1.8f : 1.2f); }
    if (!S.showGizmos) return;
    const char* icon = nullptr;
    if (n->type == "DirectionalLight3D") icon = "GizmoDirLight"; else if (n->type == "OmniLight3D") icon = "GizmoLight"; else if (n->type == "SpotLight3D") icon = "GizmoSpotLight"; else if (n->type == "RectLight3D") icon = "GizmoRectLight"; else if (n->type == "Camera3D") icon = "GizmoCamera";
    else if (n->type == "AudioStreamPlayer3D") icon = "GizmoListener"; else if (n->type == "CPUParticles3D" || n->type == "GPUParticles3D") icon = "GizmoParticles";
    if (icon && n->fromInstance && !sel && (n->type == "AudioStreamPlayer3D" || n->type == "CPUParticles3D" || n->type == "GPUParticles3D")) icon = nullptr;   // не загромождать экземпляры
    mat4 G = n->global();
    if (n->type == "RayCast3D") { vec3 t = n->v3("target_position"); vec3 o = G.pos(), e = o + G.col(0) * t.x + G.col(1) * t.y + G.col(2) * t.z;
      line3(o, e, n->b("enabled") ? IM_COL32(255, 150, 60, 230) : IM_COL32(150, 150, 150, 160), sel ? 2.5f : 1.6f); }
    if (sel && n->type == "AudioStreamPlayer3D") { float r = n->f("max_distance"); vec3 o = G.pos(); for (int a = 0; a < 3; a++) for (int i = 0; i < 48; i++) { float t0 = i / 48.f * 6.2832f, t1 = (i + 1) / 48.f * 6.2832f;
        auto pt = [&](float t) { vec3 v = a == 0 ? vec3(std::cos(t), 0, std::sin(t)) : a == 1 ? vec3(std::cos(t), std::sin(t), 0) : vec3(0, std::cos(t), std::sin(t)); return o + v * r; };
        line3(pt(t0), pt(t1), IM_COL32(150, 112, 255, 120), 1); } }
    if (n->type == "Path3D") {   // кривая пути: видна всегда, у выделенного — ярче
      std::vector<vec3> pts; world::pathPoints(n, pts); for (vec3& q : pts) q = xformPoint(G, q); bool hot = sel || (n->parent && isSelected(n->parent));
      for (Node* c : selection()) if (c->parent == n) hot = true;
      ImU32 pc = hot ? IM_COL32(90, 220, 255, 240) : IM_COL32(90, 200, 255, 130);
      for (size_t i = 0; i + 1 < pts.size(); i++) line3(pts[i], pts[i + 1], pc, hot ? 2.4f : 1.5f);
      if (pts.size() >= 2) { vec3 a = pts[0], b = pts[1]; vec3 d = b - a; float l = length(d); if (l > 1e-4f) { d = d / l; vec3 sd = normalize(cross(d, {0, 1, 0})) * .25f; line3(a, a + d * .5f + sd, pc, 2); line3(a, a + d * .5f - sd, pc, 2); } } }
    if (n->type == "VisibleOnScreenNotifier3D" && (sel || !n->fromInstance)) { vec3 h = n->v3("size") * .5f; bracketBox({-h, h}, G, sel ? IM_COL32(255, 200, 80, 230) : IM_COL32(255, 200, 80, 110)); }
    if (n->type == "SpringArm3D") { vec3 o = G.pos(), e = o + normalize(G.col(2)) * n->f("spring_length"); line3(o, e, sel ? IM_COL32(255, 160, 70, 240) : IM_COL32(255, 160, 70, 120), sel ? 2.2f : 1.4f); }
    if (sel && (n->type == "Oscillator3D") && n->parent && n->parent->spatial()) {   // куда уедет родитель
      mat4 P = n->parent->global(); vec3 a = P.pos(); vec3 off = n->v3("offset"); mat4 Q = n->parent->parent ? n->parent->parent->global() : mat4(); vec3 b = a + Q.col(0) * off.x + Q.col(1) * off.y + Q.col(2) * off.z;
      line3(a, b, IM_COL32(110, 230, 160, 230), 2); bracketBox({b - vec3(.15f), b + vec3(.15f)}, mat4(), IM_COL32(110, 230, 160, 230)); }
    if (n->type == "Marker3D") { vec3 o = G.pos(); line3(o - G.col(0) * .5f, o + G.col(0) * .5f, IM_COL32(240, 80, 90, 230), 2); line3(o - G.col(1) * .5f, o + G.col(1) * .5f, IM_COL32(140, 220, 40, 230), 2); line3(o - G.col(2) * .5f, o + G.col(2) * .5f, IM_COL32(60, 140, 245, 230), 2); }
    if (n->type == "Camera3D" && (sel || !n->fromInstance)) cameraFrustum(n, sel ? C_CAM : IM_COL32(200, 120, 230, 90));
    if (sel && n->type == "DirectionalLight3D") { vec3 o = G.pos(), dir = normalize(-G.col(2)); line3(o, o + dir * 2, C_LIGHT, 2); vec3 r = normalize(G.col(0)) * .15f, u = normalize(G.col(1)) * .15f; vec3 tip = o + dir * 2;
      line3(tip, tip - dir * .3f + r, C_LIGHT, 2); line3(tip, tip - dir * .3f - r, C_LIGHT, 2); line3(tip, tip - dir * .3f + u, C_LIGHT, 2); line3(tip, tip - dir * .3f - u, C_LIGHT, 2); }
    if (sel && n->type == "OmniLight3D") { vec3 o = G.pos(); float r = n->f("omni_range"); circle3(o, {1, 0, 0}, {0, 1, 0}, r, C_LIGHT); circle3(o, {1, 0, 0}, {0, 0, 1}, r, C_LIGHT); circle3(o, {0, 1, 0}, {0, 0, 1}, r, C_LIGHT); }
    if (n->type == "RectLight3D" && (sel || !n->fromInstance)) {   // панель видна всегда (её форма — это и есть свет), направление и дальность — у выделенной
      vec3 o = G.pos(), X = normalize(G.col(0)) * (n->f("area_width") * .5f), Y = normalize(G.col(1)) * (n->f("area_height") * .5f), f = normalize(-G.col(2));
      ImU32 cc = sel ? C_LIGHT : IM_COL32(255, 214, 120, 120); float w = sel ? 2.f : 1.2f;
      line3(o - X - Y, o + X - Y, cc, w); line3(o + X - Y, o + X + Y, cc, w); line3(o + X + Y, o - X + Y, cc, w); line3(o - X + Y, o - X - Y, cc, w);
      if (sel) { float R = n->f("area_range"); line3(o, o + f * std::min(R, 2.f), C_LIGHT, 2);
        for (vec3 c : {o - X - Y, o + X - Y, o + X + Y, o - X + Y}) line3(c, c + f * std::min(R, 2.f) * .35f, C_LIGHT, 1);
        if (n->b("area_two_sided")) line3(o, o - f * std::min(R, 2.f) * .5f, C_LIGHT, 1); } }
    if (sel && n->type == "SpotLight3D") { vec3 o = G.pos(), f = normalize(-G.col(2)), r = normalize(G.col(0)), u = normalize(G.col(1)); float R = n->f("spot_range"), a = n->f("spot_angle") * PI / 180;
      float rad = std::sin(a) * R, dd = std::cos(a) * R; circle3(o + f * dd, r, u, rad, C_LIGHT); for (int i = 0; i < 4; i++) { float t = i * TAU / 4; line3(o, o + f * dd + (r * std::cos(t) + u * std::sin(t)) * rad, C_LIGHT); } }
    if (icon) { ImVec2 p; vec3 o = G.pos(); if (toScreen(o, p) && xformPoint(s_V, o).z < -s_near) { float is = 34 * s; ui::Icon ic = ui::icon(icon);
        ImU32 tint = sel ? C_SEL : n->is("Light3D") ? IM_COL32(255, 255, 255, 230) : IM_COL32(255, 255, 255, 220);
        if (n->is("Light3D")) { vec4 lc = n->c("light_color"); if (!sel) tint = IM_COL32((int)(clampf(lc.x, 0, 1) * 155 + 100), (int)(clampf(lc.y, 0, 1) * 155 + 100), (int)(clampf(lc.z, 0, 1) * 155 + 100), 235); }
        if (ic.ok) s_dl->AddImage(ic.tex, {p.x - is * .5f, p.y - is * .5f}, {p.x + is * .5f, p.y + is * .5f}, ic.uv0, ic.uv1, tint);
        s_icons.push_back({p, n}); } }
  });
  // надписи 3D — так же, как в игре (без проверки загораживания)
  beh::drawLabels3D(s_dl, root, s, [&](vec3 p, ImVec2& out, float& ppm, float& dist) {
      vec4 c = s_P * (s_V * vec4(p, 1)); if (c.w <= 1e-5f) return false;
      out = {s_pos.x + (c.x / c.w * .5f + .5f) * s_size.x, s_pos.y + (1 - (c.y / c.w * .5f + .5f)) * s_size.y};
      bool ortho = std::fabs(s_P.m[15] - 1) < 1e-4f; dist = length(p - inverse(s_V).pos());
      ppm = s_size.y * .5f * std::fabs(s_P.m[5]) / (ortho ? 1.f : c.w); return true; },
    [](vec3) { return false; });
  // выделенные: уголки рамки
  for (Node* n : selection()) {
    if (!n->spatial()) continue;
    AABB b = world::localBox(n);
    if (b.valid()) bracketBox(b, n->global(), C_SEL);
    else { AABB wb = world::worldBox(n); if (wb.valid()) bracketBox(wb, mat4(), C_SEL); else { vec3 o = n->global().pos(); bracketBox({o - vec3(.25f), o + vec3(.25f)}, mat4(), C_SEL); } }
  }
}

// ---------------- оси в углу ----------------
static void axisGizmo(Cam& c) {
  float s = ui::scale(); float R = 42 * s; ImVec2 ctr{s_pos.x + s_size.x - R - 14 * s, s_pos.y + R + 14 * s};
  ImVec2 m = ImGui::GetMousePos(); bool hov = (m.x - ctr.x) * (m.x - ctr.x) + (m.y - ctr.y) * (m.y - ctr.y) < (R + 12 * s) * (R + 12 * s);
  if (hov) s_dl->AddCircleFilled(ctr, R + 10 * s, IM_COL32(255, 255, 255, 28), 40);
  struct A { vec3 d; ImU32 col; const char* l; int ax; bool neg; float z; ImVec2 p; };
  A as[6] = {{{1, 0, 0}, IM_COL32(245, 70, 90, 255), "X", 0, false}, {{0, 1, 0}, IM_COL32(140, 215, 30, 255), "Y", 1, false}, {{0, 0, 1}, IM_COL32(50, 140, 245, 255), "Z", 2, false},
             {{-1, 0, 0}, IM_COL32(245, 70, 90, 255), "", 0, true}, {{0, -1, 0}, IM_COL32(140, 215, 30, 255), "", 1, true}, {{0, 0, -1}, IM_COL32(50, 140, 245, 255), "", 2, true}};
  for (auto& a : as) { vec3 v = xformDir(s_V, a.d); a.z = v.z; a.p = {ctr.x + v.x * R * .8f, ctr.y - v.y * R * .8f}; }
  std::sort(as, as + 6, [](const A& a, const A& b) { return a.z < b.z; });
  int hit = -1; float br = 9 * s;
  for (int i = 0; i < 6; i++) { if ((m.x - as[i].p.x) * (m.x - as[i].p.x) + (m.y - as[i].p.y) * (m.y - as[i].p.y) < br * br) hit = i; }
  for (int i = 0; i < 6; i++) {
    A& a = as[i]; bool h = i == hit;
    if (!a.neg) { s_dl->AddLine(ctr, a.p, a.col, 2.5f * s); s_dl->AddCircleFilled(a.p, br, h ? IM_COL32(255, 255, 255, 255) : a.col, 20);
      ImVec2 ts = ImGui::CalcTextSize(a.l); s_dl->AddText({a.p.x - ts.x * .5f, a.p.y - ts.y * .5f}, IM_COL32(20, 20, 25, 255), a.l); }
    else { s_dl->AddCircleFilled(a.p, br * .8f, (a.col & 0x00FFFFFF) | (h ? 0xFF000000 : 0x70000000), 20); s_dl->AddCircle(a.p, br * .8f, a.col, 20, 1.5f); }
  }
  if (hit >= 0 && ImGui::IsMouseClicked(0)) {
    A& a = as[hit]; int ax = a.ax; bool neg = a.neg;
    if (ax == 0) setView(c, neg ? -PI / 2 : PI / 2, 0); else if (ax == 2) setView(c, neg ? PI : 0, 0); else setView(c, 0, neg ? 1.5697f : -1.5697f);
    s_lmbArmed = false;
  }
  if (hit >= 0) ui::tooltip("Щелчок — вид вдоль оси");
}

// ---------------- перетаскивание файлов и частей во вьюпорт ----------------
static bool s_dropMark = false; static vec3 s_dropPt; static const char* s_dropTitle = "";
static void drawDropMark() {
  if (!s_dropMark) return; s_dropMark = false; ImVec2 sp; float s = ui::scale();
  if (!toScreen(s_dropPt, sp) || xformPoint(s_V, s_dropPt).z > -s_near) return;
  s_dl->AddCircleFilled(sp, 5 * s, IM_COL32(255, 145, 30, 235)); s_dl->AddCircle(sp, 14 * s, IM_COL32(255, 145, 30, 210), 0, 2 * s);
  ImVec2 tp{sp.x + 20 * s, sp.y - ImGui::GetTextLineHeight() * .5f}; ImVec2 ts = ImGui::CalcTextSize(s_dropTitle);
  s_dl->AddRectFilled({tp.x - 5 * s, tp.y - 2 * s}, {tp.x + ts.x + 5 * s, tp.y + ts.y + 2 * s}, IM_COL32(16, 20, 32, 200), 4 * s);
  s_dl->AddText(tp, IM_COL32(255, 255, 255, 235), s_dropTitle);
}
static void dropTarget(Node* root) {
  if (!ImGui::BeginDragDropTarget()) return;
  // точка под курсором: поверхность, иначе пол (y = 0), иначе 5 м перед камерой
  auto dropPoint = [&](Node** hitOut) {
    vec3 ro, rd; rayFrom(ImGui::GetMousePos(), ro, rd); Node* hit = nullptr; float t = 0; vec3 pt;
    bool h = root && world::raycast(root, ro, rd, &hit, &t, true);
    if (h) pt = ro + rd * t; else if (rd.y < -1e-3f) pt = ro + rd * (-ro.y / rd.y); else pt = ro + rd * 5.f;
    if (hitOut) *hitOut = h ? hit : nullptr; return pt;
  };
  // часть из панели «Части»: пока тянем — метка на месте будущего объекта, отпустили — объект встаёт туда
  if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("QPART", ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
    std::string id((const char*)p->Data, p->DataSize - 1); vec3 pt = dropPoint(nullptr);
    s_dropMark = true; s_dropPt = pt; s_dropTitle = "";   // метку рисуем поверх картинки вьюпорта (она ещё не нарисована)
    for (const QuickItem& q : quickItems()) if (id == q.id) { s_dropTitle = q.title; break; }
    if (p->IsDelivery()) { quickCreate(id, &pt, true); ImGui::SetWindowFocus(); s_dropMark = false; }
  }
  if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("QFILE")) {
    std::string f((const char*)p->Data, p->DataSize - 1); std::string e = fs::ext(f);
    Node* hit = nullptr; vec3 pt = dropPoint(&hit);
    auto place = [&](Node* n) { if (!n || !n->spatial()) return; mat4 G = n->global(); G.m[12] = pt.x; G.m[13] = pt.y; G.m[14] = pt.z; n->setGlobal(G); };
    if (e == ".tscn") { Node* n = instanceScene(f, root); place(n); }
    else if (isModelFile(f)) { Node* n = addNode("MeshInstance3D", root); if (n) { std::string nm = fs::stem(f); if (n->parent) { n->name = ""; n->parent->uniqueName(nm); } n->name = nm;
        n->set("mesh", Var::Int(9)); n->set("mesh_file", Var::Str(f)); n->set("solid", Var::Bool(true)); place(n); } }
    else if ((e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".tga" || e == ".bmp") && hit) { Node* m = hit; if ((m->type == "MeshInstance3D" || m->type == "AutoCharacter3D") && !m->fromInstance) { m->set("albedo_texture", Var::Str(f)); select(m); changed("Назначена текстура"); } }
    else if (e == ".lua" && hit) { Node* m = pickRoot(hit); m->script = f; select(m); changed("Прикреплён скрипт"); }
  }
  ImGui::EndDragDropTarget();
}

// ---------------- панель инструментов ----------------
static void toolbar(SceneTab* t) {
  float s = ui::scale(); (void)t;
  ImGui::SetCursorPos({6 * s, ImGui::GetCursorPosY() + 2 * s});
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {2 * s, 2 * s});
  const char* tools[] = {"ToolSelect", "ToolMove", "ToolRotate", "ToolScale"}; const char* tips[] = {"Выделение (Q)", "Перемещение (W)", "Вращение (E)", "Масштаб (R)"};
  for (int i = 0; i < 4; i++) { if (toolButton(tools[i], tools[i], tips[i], S.tool == i)) S.tool = i; ImGui::SameLine(); }
  ImGui::SameLine(0, 10 * s); ImGui::TextDisabled("|"); ImGui::SameLine(0, 10 * s);
  if (toolButton("local", "Object", S.localSpace ? "Локальные оси (T): гизмо по осям объекта" : "Глобальные оси (T): гизмо по осям мира", S.localSpace)) S.localSpace = !S.localSpace; ImGui::SameLine();
  if (toolButton("snap", "Snap", "Привязка к шагу (Y; Ctrl — временно)\nПравый щелчок — шаги привязки", S.snap)) S.snap = !S.snap; ImGui::SameLine();
  if (toolButton("surf", "SnapSurface", S.dragSurface ? "Перетаскивание мышью ставит объект на поверхность под курсором (вкл.)\nShift при перетаскивании — по вертикали" : "Перетаскивание мышью — по горизонтали (прилипание к поверхностям выкл.)", S.dragSurface)) S.dragSurface = !S.dragSurface;
  if (ImGui::BeginPopupContextItem("snapset")) { const ImGuiSliderFlags fl = ImGuiSliderFlags_NoRoundToFormat | ImGuiSliderFlags_AlwaysClamp;
    ImGui::TextDisabled("Шаги привязки (Ctrl+щелчок — ввести число)");
    ImGui::SetNextItemWidth(140 * s); ImGui::DragFloat("Перемещение, м", &S.snapT, .005f, .0001f, 1000, "%.4f", fl);
    ImGui::SetNextItemWidth(140 * s); ImGui::DragFloat("Вращение, °", &S.snapR, .05f, .01f, 180, "%.2f", fl);
    ImGui::SetNextItemWidth(140 * s); ImGui::DragFloat("Масштаб", &S.snapS, .001f, .0001f, 100, "%.4f", fl);
    ImGui::SetNextItemWidth(140 * s); ImGui::DragFloat("Стрелки без привязки, м", &S.nudgeT, .001f, .0001f, 100, "%.4f", fl);
    ui::tooltip("Шаг сдвига выделенного стрелками и PageUp/PageDown, когда привязка выключена (Shift — ×10, Alt — ×0,1)");
    ImGui::Separator(); ImGui::TextDisabled("Быстро:");
    const float pre[] = {.001f, .01f, .05f, .1f, .25f, .5f, 1, 2}; for (float v : pre) { ImGui::SameLine(); char b[16]; snprintf(b, sizeof b, "%g", v); if (ImGui::SmallButton(b)) S.snapT = v; }
    ImGui::TextDisabled("Углы: "); const float pr[] = {1, 5, 7.5f, 10, 15, 30, 45, 90}; for (float v : pr) { ImGui::SameLine(); char b[16]; snprintf(b, sizeof b, "%g°", v); if (ImGui::SmallButton(b)) S.snapR = v; }
    ImGui::EndPopup(); }
  ImGui::SameLine(0, 10 * s); ImGui::TextDisabled("|"); ImGui::SameLine(0, 10 * s);
  { ImGui::PushStyleColor(ImGuiCol_Button, ui::v4(IM_COL32(30, 110, 150, 255))); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui::v4(IM_COL32(40, 140, 185, 255)));
    if (ImGui::Button("+ Создать")) ImGui::OpenPopup("createmenu"); ImGui::PopStyleColor(2); ui::tooltip("Быстро создать фигуру, физическое тело, свет, игрока…\nПравый щелчок во вьюпорте — создать в точке под курсором"); ImGui::SameLine();
    if (ImGui::BeginPopup("createmenu")) { quickCreateMenu(nullptr); ImGui::EndPopup(); } }
  if (ImGui::Button("Вид")) ImGui::OpenPopup("viewmenu"); ImGui::SameLine();
  if (ImGui::BeginPopup("viewmenu")) {
    SceneTab* tb = tab(); Cam& c = tb->cam;
    if (ImGui::MenuItem("Сверху", "Num7")) setView(c, 0, -1.5697f); if (ImGui::MenuItem("Снизу", "Ctrl+Num7")) setView(c, 0, 1.5697f);
    if (ImGui::MenuItem("Спереди", "Num1")) setView(c, 0, 0); if (ImGui::MenuItem("Сзади", "Ctrl+Num1")) setView(c, PI, 0);
    if (ImGui::MenuItem("Справа", "Num3")) setView(c, PI / 2, 0); if (ImGui::MenuItem("Слева", "Ctrl+Num3")) setView(c, -PI / 2, 0);
    ImGui::Separator(); if (ImGui::MenuItem("Ортогональная проекция", "Num5", c.ortho)) c.ortho = !c.ortho;
    if (ImGui::MenuItem("Показать выделенное", "F")) focusSelection(tb);
    if (ImGui::MenuItem("Сбросить камеру")) c = Cam();
    ImGui::Separator();
    ImGui::MenuItem("Сетка", nullptr, &S.showGrid); ImGui::MenuItem("Значки и формы", nullptr, &S.showGizmos); ImGui::MenuItem("Статистика кадра", nullptr, &S.showStats);
    ImGui::MenuItem("Счётчик полигонов", nullptr, &S.showPolys);
    ImGui::MenuItem("Реалтайм", nullptr, &S.realtime); ui::tooltip("Включено — вьюпорт обновляется каждый кадр: частицы, вода и анимации идут сами.\nВыключено — кадр рисуется по движению мыши и клавишам (и 4 раза в секунду): меньше нагрузка на видеокарту и батарею.\nОкно в фоне замедляется, только если включено «Экономить ресурсы, когда окно не активно» (Настройки редактора)");
    if (ImGui::BeginMenu("Режим отображения")) { const char* m[] = {"Обычный", "Без освещения", "Нормали", "Только освещение", "Затенение (AO)", "Непрямой свет (GI)", "Виртуальные тени (уровни)", "Кластеры (цвета)"};
      for (int i = 0; i < 8; i++) if (ImGui::MenuItem(m[i], nullptr, S.debugMode == i)) S.debugMode = i; ImGui::EndMenu(); }
    ImGui::Separator(); ImGui::SetNextItemWidth(140 * s); ImGui::SliderFloat("Поле зрения", &c.fov, 20, 120, "%.0f°");
    ImGui::SetNextItemWidth(140 * s); ImGui::SliderFloat("Скорость полёта", &S.flySpeed, .2f, 100, "%.1f м/с", ImGuiSliderFlags_Logarithmic);
    ImGui::EndPopup();
  }
  Node* sc = selected(); bool isCam = sc && sc->type == "Camera3D";
  if (isCam) { ImGui::SameLine(); ImGui::Checkbox("Предпросмотр", &S.camPreview); ui::tooltip("Смотреть через выделенную камеру"); }
  else S.camPreview = false;
  // справа: предпросмотр солнца и окружения
  float rw = 3 * (26 * s);
  ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 10 * s, ImGui::GetWindowWidth() - rw - 10 * s));
  if (toolButton("psun", "DirectionalLight3D", "Предпросмотр солнца (если в сцене нет DirectionalLight3D)", S.previewSun)) S.previewSun = !S.previewSun; ImGui::SameLine();
  if (toolButton("penv", "WorldEnvironment", "Предпросмотр окружения (если в сцене нет WorldEnvironment)", S.previewEnv)) S.previewEnv = !S.previewEnv; ImGui::SameLine();
  if (toolButton("pmore", "GuiTabMenu", "Добавить солнце/окружение в сцену")) ImGui::OpenPopup("pmore");
  if (ImGui::BeginPopup("pmore")) {
    Node* r = root();
    if (ImGui::MenuItem("Добавить солнце в сцену", nullptr, false, r != nullptr)) { Node* n = addNode("DirectionalLight3D", r); if (n) { n->name = "Солнце"; n->set("rotation", Var::Vec3({-50 * PI / 180, 30 * PI / 180, 0})); } }
    if (ImGui::MenuItem("Добавить окружение в сцену", nullptr, false, r != nullptr)) { Node* n = addNode("WorldEnvironment", r); if (n) n->name = "Окружение"; }
    if (ImGui::MenuItem("Добавить оба", nullptr, false, r != nullptr)) { Node* n = addNode("DirectionalLight3D", r, false); if (n) { n->name = "Солнце"; n->set("rotation", Var::Vec3({-50 * PI / 180, 30 * PI / 180, 0})); }
      Node* e = addNode("WorldEnvironment", r); if (e) e->name = "Окружение"; }
    ImGui::EndPopup();
  }
  ImGui::PopStyleVar();
}

// нажатие в центр выделенного объекта (инструменты выделения и перемещения) — «взять и тащить» мышью, а не гизмо
static bool centerHit(ImVec2 m) {
  if (S.tool > 1) return false; Node* p = selected(); if (!p || !p->spatial() || p->fromInstance || p->editorLocked || p == root()) return false;
  ImVec2 sp; float cr = 14 * ui::scale(); vec3 o = p->global().pos();
  return toScreen(o, sp) && xformPoint(s_V, o).z < -s_near && (sp.x - m.x) * (sp.x - m.x) + (sp.y - m.y) * (sp.y - m.y) < cr * cr;
}
// ---------------- гизмо преобразования ----------------
static void transformGizmo(SceneTab* t) {
  Node* p = selected(); S.gizmoUsing = false; s_gizmoDrawn = false;
  if (!p || !p->spatial() || p->fromInstance) { s_wasUsing = false; return; }
  ImGuizmo::SetDrawlist(s_dl); ImGuizmo::SetRect(s_pos.x, s_pos.y, s_size.x, s_size.y); ImGuizmo::SetOrthographic(t->cam.ortho);
  ImGuizmo::SetScreenMoveEnabled(false);   // центр гизмо обрабатывает picking(): перетаскивание по поверхностям
  { ImVec2 m = ImGui::GetMousePos(); bool inVp = m.x >= s_pos.x && m.y >= s_pos.y && m.x < s_pos.x + s_size.x && m.y < s_pos.y + s_size.y;
    ImGuizmo::Enable(!(s_dragging || s_dragArmed || (inVp && ImGui::IsMouseClicked(0) && !ImGuizmo::IsUsing() && centerHit(m)))); }
  ImGuizmo::OPERATION op = S.tool == 1 ? ImGuizmo::TRANSLATE : S.tool == 2 ? ImGuizmo::ROTATE : S.tool == 3 ? ImGuizmo::SCALE : ImGuizmo::UNIVERSAL;
  ImGuizmo::MODE mode = S.localSpace || S.tool == 3 ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
  bool snap = S.snap != ImGui::GetIO().KeyCtrl; float sv[3];
  float st = S.tool == 2 ? S.snapR : S.tool == 3 ? S.snapS : S.snapT; sv[0] = sv[1] = sv[2] = st;
  mat4 G = p->global(); if (!s_wasUsing) s_G0p = G;
  bool ch = ImGuizmo::Manipulate(s_V.m, s_P.m, op, mode, G.m, nullptr, snap ? sv : nullptr); s_gizmoDrawn = true;
  bool using_ = ImGuizmo::IsUsing(); S.gizmoUsing = using_;
  if (using_ && !s_wasUsing) { s_G0.clear(); for (Node* n : topSelection()) if (n->spatial() && !n->fromInstance) s_G0[n->id] = n->global(); s_G0p = s_G0.count(p->id) ? s_G0[p->id] : p->global(); s_primary = p->id; }
  if (ch && using_) {
    mat4 D = G * inverse(s_G0p);
    for (auto& kv : s_G0) if (Node* n = findId(kv.first)) n->setGlobal(kv.first == s_primary ? G : D * kv.second);
    if (!s_G0.count(p->id)) p->setGlobal(G);
  }
  if (!using_ && s_wasUsing) changed(S.tool == 2 ? "Вращение" : S.tool == 3 ? "Масштаб" : "Перемещение");
  s_wasUsing = using_;
}

// ---------------- выбор, подсветка и перетаскивание мышью ----------------
// щелчок по части физического тела (сетке, форме) выделяет само тело; щелчок по уже выделенному телу — выбранную часть
static Node* pickTarget(Node* hit, bool drill) {
  Node* n = pickRoot(hit); if (!n) return nullptr;
  Node* p = n->parent;
  if (p && p->is("CollisionObject3D") && !n->is("CollisionObject3D") && !p->fromInstance) {
    if (drill && (isSelected(p) || isSelected(n))) return n;
    return p;
  }
  return n;
}
// узел под точкой экрана по буферу номеров рисунков (ответ прошлых кадров). exact — только если камера с тех пор не двигалась.
// false — ответа нет (точка вне скопированной области, кадр устарел или камера сдвинулась): нужен луч на процессоре
static bool gpuPick(ImVec2 m, bool exact, Node*& hit, vec3* pt) {
  hit = nullptr; if (!S.view3d) return false;
  const rnd::PickResult& pr = rnd::pickResult(S.view3d); if (!pr.valid || s_pickTag - pr.tag > 8) return false;
  const PickFrame* f = nullptr; for (auto& q : s_pf) if (q.tag && q.tag == pr.tag) f = &q; if (!f) return false;
  if (exact && (std::memcmp(&f->V, &s_V, sizeof(mat4)) || std::memcmp(&f->P, &s_P, sizeof(mat4)))) return false;
  float u = (m.x - s_pos.x) / s_size.x, v = (m.y - s_pos.y) / s_size.y;
  if (!pr.covers(u, v)) return false;
  uint32_t d = 0; float z = 0; if (!pr.at(u, v, d, z) || d >= f->ids.size()) return true;   // пусто (небо)
  hit = findId(f->ids[d]); if (hit && pt && !pr.worldAt(u, v, *pt)) *pt = hit->global().pos();
  return true;
}
// что под курсором: значки света и камер (по экрану), затем буфер номеров видеокарты (точно по пикселям: скелеты, ветер,
// листва с прозрачностью) и формы без сетки; если ответа видеокарты нет — луч по треугольникам на процессоре.
// hover — для подсветки: старый ответ видеокарты годится, а луч по всем треугольникам каждый кадр не пускается
static Node* hitAt(Node* r, ImVec2 m, vec3* pt = nullptr, bool hover = false) {
  float best = 20 * ui::scale(); Node* hit = nullptr;
  for (auto& ic : s_icons) { float dd = std::sqrt((ic.p.x - m.x) * (ic.p.x - m.x) + (ic.p.y - m.y) * (ic.p.y - m.y)); if (dd < best) { best = dd; hit = ic.n; } }
  if (hit) { if (pt) *pt = hit->global().pos(); return hit; }
  vec3 ro, rd; rayFrom(m, ro, rd); float tt = 0;
  Node* g = nullptr; vec3 gp{0, 0, 0};
  if (gpuPick(m, !hover, g, &gp)) {
    float tg = g ? dot(gp - ro, rd) : 1e30f; Node* h = nullptr;
    if (world::raycast(r, ro, rd, &h, &tt, true, nullptr, world::RAY_HELPERS) && tt < tg) { if (pt) *pt = ro + rd * tt; return h; }
    if (g && pt) *pt = gp;
    return g;
  }
  if (hover && rnd::pickResult(S.view3d).valid) return nullptr;   // ответ видеокарты придёт через кадр
  if (world::raycast(r, ro, rd, &hit, &tt, true)) { if (pt) *pt = ro + rd * tt; return hit; }
  return nullptr;
}
// пересечение луча из точки экрана с горизонтальной плоскостью y = const
static bool planePoint(ImVec2 m, float y, vec3& out) {
  vec3 ro, rd; rayFrom(m, ro, rd); if (std::fabs(rd.y) < 1e-4f) return false;
  float t = (y - ro.y) / rd.y; if (t <= 0 || t > 5000) return false; out = ro + rd * t; return true;
}
// точка в мире под курсором: поверхность, иначе пол (y = 0)
static bool worldPointAt(Node* r, ImVec2 m, vec3& out) {
  vec3 ro, rd; rayFrom(m, ro, rd); Node* h = nullptr; float tt = 0;
  if (r && world::raycast(r, ro, rd, &h, &tt, false)) { out = ro + rd * tt; return true; }
  return planePoint(m, 0, out);
}
static AABB branchBox(Node* n) {
  AABB b; n->walk([&](Node* q) { if (q->type == "CollisionShape3D" || q->is("Control")) return; AABB w = world::worldBox(q); if (w.valid()) { b.add(w.lo); b.add(w.hi); } });
  if (!b.valid() && n->spatial()) { vec3 o = n->global().pos(); b.add(o - vec3(.25f)); b.add(o + vec3(.25f)); }
  return b;
}
static bool movable(Node* n) { return n && n->spatial() && !n->fromInstance && !n->editorLocked && n != root(); }
static float snapf(float v, float st) { return st > 1e-5f ? std::round(v / st) * st : v; }

static void beginDrag() {
  s_dragging = true; s_dragG0.clear(); s_dragDelta = {0, 0, 0};
  AABB b; for (Node* n : topSelection()) if (movable(n)) { s_dragG0[n->id] = n->global(); AABB w = branchBox(n); b.add(w.lo); b.add(w.hi); }
  s_dragBottom0 = b.valid() ? b.lo.y : s_dragGrab.y;
  if (s_dragG0.empty()) s_dragging = false;
}
static void updateDrag(SceneTab* t) {
  ImGuiIO& io = ImGui::GetIO(); Node* r = t->root.get(); vec3 d{0, 0, 0}; bool ok = false;
  bool snap = S.snap != io.KeyCtrl;
  if (io.KeyShift) {   // Shift — по вертикали: плоскость, обращённая к камере
    vec3 ro, rd; rayFrom(io.MousePos, ro, rd); vec3 nrm = t->cam.fwd(); nrm.y = 0; if (length(nrm) < 1e-3f) nrm = {0, 0, 1}; nrm = normalize(nrm);
    float den = dot(rd, nrm); if (std::fabs(den) > 1e-4f) { float tt = dot(s_dragGrab - ro, nrm) / den; if (tt > 0) { vec3 p = ro + rd * tt; d = {0, p.y - s_dragGrab.y, 0}; if (snap) d.y = snapf(d.y, S.snapT); ok = true; } }
  } else {
    if (S.dragSurface && r) {   // на поверхность под курсором (кроме самих перетаскиваемых)
      vec3 ro, rd; rayFrom(io.MousePos, ro, rd); Node* h = nullptr; float tt = 0;
      if (world::raycast(r, ro, rd, &h, &tt, false, [](const Node* q) { return s_dragG0.count(q->id) > 0; })) {
        vec3 p = ro + rd * tt; d = {p.x - s_dragGrab.x, p.y - s_dragBottom0, p.z - s_dragGrab.z}; ok = true; }
    }
    if (!ok) { vec3 p; if (planePoint(io.MousePos, s_dragGrab.y, p)) { d = {p.x - s_dragGrab.x, 0, p.z - s_dragGrab.z}; ok = true; } }
    if (ok && snap) { d.x = snapf(d.x, S.snapT); d.z = snapf(d.z, S.snapT); }
  }
  if (!ok) return;
  s_dragDelta = d;
  for (auto& kv : s_dragG0) if (Node* n = findId(kv.first)) { mat4 G = kv.second; G.m[12] += d.x; G.m[13] += d.y; G.m[14] += d.z; n->setGlobal(G); }
}
// положить выделенное на поверхность под ним (или на пол y = 0)
static void dropToSurface() {
  Node* r = root(); if (!r) return; int moved = 0;
  for (Node* q : topSelection()) {
    if (!movable(q)) continue;
    AABB b = branchBox(q); vec3 c = (b.lo + b.hi) * .5f; Node* h = nullptr; float tt = 0;
    float y = 0; if (world::raycast(r, c, {0, -1, 0}, &h, &tt, false, [q](const Node* x) { return x == q; })) y = c.y - tt; else if (b.lo.y < 0) continue;
    mat4 G = q->global(); G.m[13] += y - b.lo.y; q->setGlobal(G); moved++;
  }
  if (moved) changed("Положено на поверхность");
}
static void resetRotScale() {
  int k = 0; for (Node* q : topSelection()) if (movable(q)) { q->set("rotation", Var::Vec3({0, 0, 0})); q->set("scale", Var::Vec3({1, 1, 1})); k++; }
  if (k) changed("Сброс поворота и масштаба");
}
static void moveSelectionTo(vec3 p) {
  Node* r = root(); if (!r) return; int k = 0;
  for (Node* q : topSelection()) if (movable(q)) { AABB b = branchBox(q); vec3 c = (b.lo + b.hi) * .5f; mat4 G = q->global(); G.m[12] += p.x - c.x; G.m[13] += p.y - b.lo.y; G.m[14] += p.z - c.z; q->setGlobal(G); k++; }
  if (k) changed("Перемещено в точку");
}

// ---------------- выделение рамкой ----------------
// Сетки — по буферу номеров видеокарты: выделяется то, что действительно видно в рамке (а не всё, чей габарит её задел).
// Объекты без своих рисунков (свет, камеры, метки, формы, зоны, звук) — по центру внутри рамки.
// «Фон» — объект, чей экранный габарит целиком накрывает рамку (пол, большая стена позади), — не выделяется,
// если в рамку попало что-то ещё: рамка поверх пола берёт ящики, а не пол.
struct BoxPending { bool on = false; ImVec2 a, b; bool add = false; uint32_t tag = 0; int frames = 0; };
static BoxPending s_box;
static bool screenRect(const AABB& w, ImVec2& lo, ImVec2& hi) {   // false — габарит позади камеры или пересекает её плоскость
  lo = {1e9f, 1e9f}; hi = {-1e9f, -1e9f};
  for (int i = 0; i < 8; i++) { vec3 c{i & 1 ? w.hi.x : w.lo.x, i & 2 ? w.hi.y : w.lo.y, i & 4 ? w.hi.z : w.lo.z};
    if (xformPoint(s_V, c).z > -s_near) return false; ImVec2 sp; if (!toScreen(c, sp)) return false;
    lo.x = std::min(lo.x, sp.x); lo.y = std::min(lo.y, sp.y); hi.x = std::max(hi.x, sp.x); hi.y = std::max(hi.y, sp.y); }
  return true;
}
static void finishBoxSelect(const rnd::PickResult* pr, const PickFrame* f) {
  s_box.on = false; Node* r = root(); if (!r) return;
  ImVec2 a = s_box.a, b = s_box.b; if (!s_box.add) deselect();
  std::vector<Node*> got; std::vector<char> viaPixels;
  auto put = [&](Node* n, bool px) { Node* q = pickTarget(n, false); if (!q || q == r) return;
    auto it = std::find(got.begin(), got.end(), q); if (it == got.end()) { got.push_back(q); viaPixels.push_back(px); } };
  bool pixels = pr && f;
  if (pixels) {   // номера рисунков во всех пикселях рамки
    int x0 = std::max(pr->x, (int)std::floor((a.x - s_pos.x) / s_size.x * pr->rw)), x1 = std::min(pr->x + pr->w, (int)std::ceil((b.x - s_pos.x) / s_size.x * pr->rw));
    int y0 = std::max(pr->y, (int)std::floor((a.y - s_pos.y) / s_size.y * pr->rh)), y1 = std::min(pr->y + pr->h, (int)std::ceil((b.y - s_pos.y) / s_size.y * pr->rh));
    std::vector<char> seen(f->ids.size(), 0);
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) { uint32_t d = pr->px[((size_t)(y - pr->y) * pr->w + (x - pr->x)) * 2]; if (d && d - 1 < seen.size()) seen[d - 1] = 1; }
    std::unordered_set<uint64_t> want; for (size_t i = 0; i < seen.size(); i++) if (seen[i] && f->ids[i]) want.insert(f->ids[i]);
    if (!want.empty()) r->walk([&](Node* n) { if (want.count(n->id)) put(n, true); });
  }
  // без своих рисунков (или ответа видеокарты нет) — по центру в рамке
  std::function<void(Node*)> rec = [&](Node* n) {
    if (n->freed || (n->spatial() && !n->b("visible"))) return;   // скрытая ветка не выделяется
    for (auto& ch : n->children) rec(ch.get());
    if (n == r || !n->spatial() || (pixels && s_drawn.count(n->id))) return;
    AABB w = world::worldBox(n);
    bool helper = n->is("Light3D") || n->is("Camera3D") || n->type == "Marker3D" || n->type == "AudioStreamPlayer3D" || n->type == "CPUParticles3D" || n->type == "GPUParticles3D" || n->type == "RayCast3D";
    if (!w.valid() && !helper) return;   // пустые группы (Node3D) — нет: иначе рамка хватала бы и группу, и её детей
    vec3 c = w.valid() ? (w.lo + w.hi) * .5f : n->global().pos(); ImVec2 sp; if (!toScreen(c, sp) || xformPoint(s_V, c).z > -s_near) return;
    if (sp.x >= a.x && sp.x <= b.x && sp.y >= a.y && sp.y <= b.y) put(n, false); };
  rec(r);
  for (auto& ic : s_icons) if (ic.p.x >= a.x && ic.p.x <= b.x && ic.p.y >= a.y && ic.p.y <= b.y) put(ic.n, false);
  // фон: экранный габарит накрывает всю рамку — не брать, если есть что-то ещё
  std::vector<char> bg(got.size(), 0); bool other = false;
  for (size_t i = 0; i < got.size(); i++) {
    if (!viaPixels[i]) { other = true; continue; }
    AABB w = branchBox(got[i]); ImVec2 lo, hi;
    bg[i] = !screenRect(w, lo, hi) || (lo.x <= a.x && lo.y <= a.y && hi.x >= b.x && hi.y >= b.y);
    if (!bg[i]) other = true;
  }
  // часть уже взятого объекта (камера игрока, лампа внутри торшера) отдельно не выделяется
  std::unordered_set<Node*> keep; for (size_t i = 0; i < got.size(); i++) if (!(other && bg[i])) keep.insert(got[i]);
  for (size_t i = 0; i < got.size(); i++) {
    Node* q = got[i]; if (!keep.count(q)) continue;
    bool inner = false; for (Node* p = q->parent; p && !inner; p = p->parent) inner = keep.count(p) > 0;
    if (!inner && !isSelected(q)) select(q, true);
  }
}

static void picking(SceneTab* t, bool hovered) {
  ImGuiIO& io = ImGui::GetIO(); Node* r = t->root.get();
  if (s_box.on) {
    const rnd::PickResult& pr = rnd::pickResult(S.view3d); const PickFrame* f = nullptr;
    if (pr.valid && pr.tag >= s_box.tag) for (auto& q : s_pf) if (q.tag && q.tag == pr.tag) f = &q;
    if (f) finishBoxSelect(&pr, f);
    else if (++s_box.frames > 12 || !r || (hovered && ImGui::IsMouseClicked(0))) finishBoxSelect(nullptr, nullptr);   // ответа нет (или уже новый щелчок) — по центрам
  }
  if (hovered && ImGui::IsMouseClicked(0) && !io.KeyAlt) {
    bool center = centerHit(io.MousePos);
    s_lmbArmed = true; s_pressOnGizmo = !center && gizmoOver(); s_pressPos = io.MousePos; s_boxSel = false; s_dragArmed = false; s_dragging = false;
    // нажатие на уже выделенный объект (или его часть) — его можно тащить мышью
    if (!s_pressOnGizmo && r) { vec3 pt; Node* h = hitAt(r, io.MousePos, &pt); Node* q = h; while (q && !isSelected(q)) q = q->parent;
      if (center) { q = selected(); pt = q->global().pos(); }   // центр гизмо выделенного объекта — тоже «взять и тащить»
      if (movable(q)) { s_dragArmed = true; s_dragGrab = pt; s_dragLead = q->id; } }
  }
  if (!s_lmbArmed) return;
  if (s_pressOnGizmo) { if (!ImGui::IsMouseDown(0)) s_lmbArmed = false; return; }
  ImVec2 d{io.MousePos.x - s_pressPos.x, io.MousePos.y - s_pressPos.y};
  if (ImGui::IsMouseDown(0)) {
    if (d.x * d.x + d.y * d.y > 36) { if (s_dragArmed) { if (!s_dragging) beginDrag(); } else s_boxSel = true; }
    if (s_dragging) {
      S.gizmoUsing = true; updateDrag(t);
      char b[96]; snprintf(b, sizeof b, "сдвиг  %.2f  %.2f  %.2f%s", s_dragDelta.x, s_dragDelta.y, s_dragDelta.z, io.KeyShift ? "  (вертикально)" : "");
      ImVec2 tp{io.MousePos.x + 18 * ui::scale(), io.MousePos.y + 14 * ui::scale()}; ImVec2 ts = ImGui::CalcTextSize(b);
      s_dl->AddRectFilled({tp.x - 5, tp.y - 3}, {tp.x + ts.x + 5, tp.y + ts.y + 3}, IM_COL32(10, 14, 22, 210), 4); s_dl->AddText(tp, IM_COL32(255, 214, 120, 255), b);
      return;
    }
    if (s_boxSel) { ImVec2 a{std::min(s_pressPos.x, io.MousePos.x), std::min(s_pressPos.y, io.MousePos.y)}, b{std::max(s_pressPos.x, io.MousePos.x), std::max(s_pressPos.y, io.MousePos.y)};
      s_dl->AddRectFilled(a, b, IM_COL32(112, 187, 250, 40)); s_dl->AddRect(a, b, IM_COL32(112, 187, 250, 200)); }
    return;
  }
  s_lmbArmed = false;
  if (s_dragging) { s_dragging = false; s_dragArmed = false; s_dragG0.clear(); changed("Перемещение мышью"); return; }
  s_dragArmed = false;
  bool add = io.KeyCtrl || io.KeyShift;
  if (!r) return;
  if (s_boxSel) {   // ответ видеокарты по всей рамке придёт через кадр-другой — тогда и выделить (finishBoxSelect)
    s_boxSel = false;
    s_box.on = true; s_box.a = {std::max(std::min(s_pressPos.x, io.MousePos.x), s_pos.x), std::max(std::min(s_pressPos.y, io.MousePos.y), s_pos.y)};
    s_box.b = {std::min(std::max(s_pressPos.x, io.MousePos.x), s_pos.x + s_size.x), std::min(std::max(s_pressPos.y, io.MousePos.y), s_pos.y + s_size.y)};
    s_box.add = add; s_box.tag = s_pickTag + 1; s_box.frames = 0;   // со следующего кадра копируется ровно эта рамка
    return;
  }
  Node* hit = pickTarget(hitAt(r, io.MousePos), !add);
  if (hit) select(hit, add); else if (!add) deselect();
}

// подсветка объекта под курсором и его имя
static void hoverHighlight(SceneTab* t, bool hovered) {
  s_hoverId = 0; Node* r = t->root.get();
  if (!r || !hovered || s_flying || s_orbit || s_pan || s_dragging || s_boxSel || gizmoOver() || ImGui::GetIO().KeyAlt) return;
  if (const ImGuiPayload* p = ImGui::GetDragDropPayload()) if (p->IsDataType("QPART")) return;   // тянем часть — подсветка мешает видеть точку
  Node* h = pickTarget(hitAt(r, ImGui::GetIO().MousePos, nullptr, true), true); if (!h || h == r) return;
  s_hoverId = h->id; if (isSelected(h)) return;
  AABB b = branchBox(h); if (!b.valid()) return;
  if (!s_drawn.count(h->id)) {   // у объекта нет своих рисунков (форма, метка): обводки не будет — рамка
    vec3 c[8]; for (int i = 0; i < 8; i++) c[i] = {i & 1 ? b.hi.x : b.lo.x, i & 2 ? b.hi.y : b.lo.y, i & 4 ? b.hi.z : b.lo.z};
    ImU32 col = IM_COL32(255, 255, 255, 120);
    for (int i = 0; i < 8; i++) for (int ax = 0; ax < 3; ax++) { int j = i ^ (1 << ax); if (j > i) line3(c[i], c[j], col, 1.2f); }
  }
  ImVec2 sp; vec3 top{(b.lo.x + b.hi.x) * .5f, b.hi.y, (b.lo.z + b.hi.z) * .5f};
  if (toScreen(top, sp) && xformPoint(s_V, top).z < -s_near) {
    std::string lbl = h->name; float s = ui::scale(); ImVec2 ts = ImGui::CalcTextSize(lbl.c_str()); ImVec2 p{sp.x - ts.x * .5f, sp.y - ts.y - 10 * s};
    s_dl->AddRectFilled({p.x - 6 * s, p.y - 2 * s}, {p.x + ts.x + 6 * s, p.y + ts.y + 2 * s}, IM_COL32(12, 18, 28, 200), 4 * s);
    s_dl->AddText(p, IM_COL32(235, 240, 250, 255), lbl.c_str());
  }
}

// контекстное меню вьюпорта (короткий щелчок правой кнопкой)
static void contextMenu(SceneTab* t) {
  Node* r = t->root.get(); ImGuiIO& io = ImGui::GetIO();
  if (s_ctxRequest) {
    s_ctxRequest = false; vec3 pt;
    Node* h = r ? hitAt(r, io.MousePos, &pt) : nullptr;
    if (h) { Node* q = pickTarget(h, false); if (q && !isSelected(q)) select(q); s_ctxPt = pt; }
    else if (!worldPointAt(r, io.MousePos, s_ctxPt)) s_ctxPt = t->cam.pivot;
    ImGui::OpenPopup("vpctx");
  }
  if (!ImGui::BeginPopup("vpctx")) return;
  Node* sel = selected(); bool has = sel != nullptr && sel != r;
  if (sel) { ui::image(classIcon(sel->type)); ImGui::SameLine(); ImGui::PushFont(ui::fontBold); ImGui::TextUnformatted(sel->name.c_str()); ImGui::PopFont(); ImGui::Separator(); }
  if (ImGui::BeginMenu("Создать здесь")) { quickCreateMenu(&s_ctxPt); ImGui::EndMenu(); }
  if (ImGui::MenuItem("Переместить сюда", nullptr, false, has)) moveSelectionTo(s_ctxPt);
  ImGui::Separator();
  if (ImGui::MenuItem("Дублировать", "Ctrl+D", false, has)) duplicateSelection();
  if (ImGui::MenuItem("Копировать", "Ctrl+C", false, sel != nullptr)) copySelection(false);
  if (ImGui::MenuItem("Вставить", "Ctrl+V", false, r && !S.clipboard.empty())) pasteNodes();
  if (ImGui::MenuItem("Удалить", "Del", false, sel != nullptr)) deleteSelection();
  ImGui::Separator();
  if (ImGui::MenuItem("Показать", "F", false, sel != nullptr)) focusSelection(t);
  if (ImGui::MenuItem("Положить на поверхность", "End", false, has)) dropToSurface();
  if (ImGui::MenuItem("Сбросить поворот и масштаб", nullptr, false, has)) resetRotScale();
  if (ImGui::MenuItem("Прикрепить скрипт…", nullptr, false, sel != nullptr)) attachScriptDialog(sel);
  if (ImGui::MenuItem("Снять выделение", "Esc", false, sel != nullptr)) deselect();
  ImGui::EndPopup();
}

// пустая сцена: с чего начать
static void emptyScenePanel(ImVec2 pos, ImVec2 av) {
  float s = ui::scale(); float W = std::min(av.x - 40 * s, 760 * s); if (W < 300 * s) return;
  // продолжить работу: главная сцена проекта и недавние — в один щелчок
  std::vector<std::string> rec; if (!S.cfg.mainScene.empty() && fs::exists(project::abs(S.cfg.mainScene))) rec.push_back(S.cfg.mainScene);
  for (auto& r : S.recentScenes) if (rec.size() < 5 && std::find(rec.begin(), rec.end(), r) == rec.end() && fs::exists(project::abs(r))) rec.push_back(r);
  float cardW = (W - 3 * 12 * s) / 4, cardH = 132 * s; float H = 70 * s + cardH + 18 * s + 40 * s + ImGui::GetFrameHeight() + 16 * s;
  if (!rec.empty()) H += ImGui::GetFrameHeight() + 14 * s;
  ImVec2 o{pos.x + (av.x - W) * .5f, pos.y + std::max(20 * s, (av.y - H) * .5f)};
  ImDrawList* dl = s_dl;
  dl->AddRectFilled({o.x - 20 * s, o.y - 18 * s}, {o.x + W + 20 * s, o.y + H}, IM_COL32(9, 14, 24, 215), 14 * s);
  dl->AddRect({o.x - 20 * s, o.y - 18 * s}, {o.x + W + 20 * s, o.y + H}, IM_COL32(54, 214, 245, 70), 14 * s, 0, 1.5f);
  ImGui::PushFont(ui::fontTitle); dl->AddText(o, ui::col::text, "Пустая сцена"); ImGui::PopFont();
  { ui::Icon lg = ui::icon("LogoBig"); float ls = 46 * s;   // логотип в углу карточки
    if (lg.ok) dl->AddImage(lg.tex, {o.x + W - ls, o.y - 8 * s}, {o.x + W, o.y - 8 * s + ls}, lg.uv0, lg.uv1); }
  dl->AddText({o.x, o.y + 34 * s}, ui::col::textDim, "С чего начнём? Выберите заготовку или создайте объект — правый щелчок во вьюпорте тоже открывает меню.");
  struct Card { const char* icon; const char* title; const char* desc; int kind; } cards[] = {
    {"View3D", "3D-мир", "Небо, солнце, пол, камера и куб", 0},
    {"Terrain3D", "Открытый мир", "Ландшафт, трава, лес и облака", 1},
    {"Node3D", "Пустая 3D", "Только корень — всё с нуля", 2},
    {"Control", "Интерфейс", "Меню или HUD в рабочей области 2D", 3}};
  float y = o.y + 70 * s;
  for (int i = 0; i < 4; i++) {
    ImVec2 a{o.x + i * (cardW + 12 * s), y}, b{a.x + cardW, a.y + cardH};
    ImGui::SetCursorScreenPos(a); ImGui::PushID(i); bool clicked = ImGui::InvisibleButton("##card", {cardW, cardH}); bool hv = ImGui::IsItemHovered(); ImGui::PopID();
    dl->AddRectFilled(a, b, hv ? IM_COL32(30, 52, 80, 255) : IM_COL32(20, 30, 46, 255), 10 * s);
    dl->AddRect(a, b, hv ? ui::col::accent : IM_COL32(44, 62, 90, 255), 10 * s, 0, hv ? 2.f : 1.f);
    ui::Icon ic = ui::icon(cards[i].icon, true); float is = 32 * s;
    if (ic.ok) dl->AddImage(ic.tex, {a.x + 14 * s, a.y + 14 * s}, {a.x + 14 * s + is, a.y + 14 * s + is}, ic.uv0, ic.uv1, hv ? ui::col::accent : 0xFFFFFFFF);
    ImGui::PushFont(ui::fontBold); dl->AddText({a.x + 14 * s, a.y + 56 * s}, ui::col::text, cards[i].title); ImGui::PopFont();
    dl->AddText(nullptr, 0, {a.x + 14 * s, a.y + 80 * s}, ui::col::textDim, cards[i].desc, nullptr, cardW - 24 * s);
    if (clicked) starterScene(cards[i].kind);
  }
  y += cardH + 18 * s;
  dl->AddText({o.x, y + 4 * s}, ui::col::textDim, "Или сразу объект:");
  ImGui::SetCursorScreenPos({o.x + ImGui::CalcTextSize("Или сразу объект:").x + 12 * s, y});
  const char* quick[][3] = {{"cube", "PrimCube", "Куб"}, {"sphere", "PrimSphere", "Сфера"}, {"omni", "OmniLight3D", "Лампочка"}, {"floor", "StaticBody3D", "Пол"}, {"sun", "DirectionalLight3D", "Солнце"}};
  for (auto& q : quick) { ImGui::PushID(q[0]); ui::Icon ic = ui::icon(q[1]);
    ImVec2 p = ImGui::GetCursorScreenPos(); float bw = ImGui::CalcTextSize(q[2]).x + 40 * s, bh = ImGui::GetFrameHeight();
    if (ImGui::InvisibleButton("##q", {bw, bh})) quickCreate(q[0]);
    bool hv = ImGui::IsItemHovered();
    dl->AddRectFilled(p, {p.x + bw, p.y + bh}, hv ? IM_COL32(36, 60, 92, 255) : IM_COL32(24, 36, 54, 255), bh * .5f);
    if (ic.ok) dl->AddImage(ic.tex, {p.x + 10 * s, p.y + (bh - 16 * s) * .5f}, {p.x + 26 * s, p.y + (bh + 16 * s) * .5f}, ic.uv0, ic.uv1);
    dl->AddText({p.x + 31 * s, p.y + (bh - ImGui::GetFontSize()) * .5f}, ui::col::text, q[2]);
    ImGui::SameLine(0, 6 * s); ImGui::PopID(); }
  ImGui::NewLine();
  y += 40 * s; ImGui::SetCursorScreenPos({o.x, y});
  if (ImGui::Button("Открыть сцену…")) resDialog(false, "Открыть сцену", ".tscn", "", [](const std::string& p) { openScene(p); });
  ImGui::SameLine(); if (ImGui::Button("Витрина графики")) starterScene(4);
  ui::tooltip("Готовая сцена, где видны все эффекты рендера: лучи солнца в дымке, тени ламп, отражения, металлы, свечение");
  ImGui::SameLine(); if (ImGui::Button("Витрина природы")) starterScene(5);
  ui::tooltip("Скалы из миллионов треугольников (кластерная геометрия), трава и лес на ветру, люди с анимацией, объёмный непрямой свет и виртуальные тени.\nПервое открытие — несколько секунд: строятся кластеры скал");
  if (!rec.empty()) {
    y += ImGui::GetFrameHeight() + 14 * s; float lw = ImGui::CalcTextSize("Продолжить:").x;
    dl->AddText({o.x, y + (ImGui::GetFrameHeight() - ImGui::GetFontSize()) * .5f}, ui::col::textDim, "Продолжить:");
    ImGui::SetCursorScreenPos({o.x + lw + 12 * s, y});
    for (size_t i = 0; i < rec.size(); i++) {
      if (i) ImGui::SameLine(0, 6 * s);
      std::string lbl = fs::stem(rec[i]) + (rec[i] == S.cfg.mainScene ? "  (главная)" : "");
      if (ImGui::GetCursorScreenPos().x + ImGui::CalcTextSize(lbl.c_str()).x + 20 * s > o.x + W) break;   // не вылезать за рамку
      ImGui::PushID((int)i); bool go = ImGui::Button(lbl.c_str()); ui::tooltip(rec[i].c_str()); ImGui::PopID();
      if (go) { std::string x = rec[i]; openScene(x); break; }
    }
  }
}

// ---------------- вьюпорт ----------------
void viewport3d(VkCommandBuffer c) {
  SceneTab* t = tab(); float s = ui::scale(); ImGuiIO& io = ImGui::GetIO();
  toolbar(t);
  ImVec2 av = ImGui::GetContentRegionAvail(); av.x = std::max(av.x, 32.f); av.y = std::max(av.y, 32.f);
  s_pos = ImGui::GetCursorScreenPos(); s_size = av;
  // область картинки — Dummy, а не кнопка: над кнопкой ImGui считает, что мышь «на элементе», и гизмо ImGuizmo
  // не включается (из-за этого раньше нельзя было двигать, вращать и масштабировать объекты)
  ImGui::Dummy(av);
  bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
  dropTarget(t ? t->root.get() : nullptr);
  s_dl = ImGui::GetWindowDrawList();
  if (!t) return;
  Node* r = t->root.get();
  // инструменты с клавиатуры
  if ((hovered || ImGui::IsWindowFocused()) && !io.WantTextInput && !s_flying && !io.KeyCtrl) {
    if (ImGui::IsKeyPressed(ImGuiKey_Q)) S.tool = 0; if (ImGui::IsKeyPressed(ImGuiKey_W)) S.tool = 1; if (ImGui::IsKeyPressed(ImGuiKey_E)) S.tool = 2; if (ImGui::IsKeyPressed(ImGuiKey_R)) S.tool = 3;
    if (ImGui::IsKeyPressed(ImGuiKey_T)) S.localSpace = !S.localSpace; if (ImGui::IsKeyPressed(ImGuiKey_Y)) S.snap = !S.snap;
    if (ImGui::IsKeyPressed(ImGuiKey_Delete)) deleteSelection();
    if (ImGui::IsKeyPressed(ImGuiKey_End)) dropToSurface();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) && !s_dragging) deselect();
    // стрелки: сдвиг выделенного по осям мира, ближайшим к направлению камеры (Shift — ×10), PageUp/PageDown — вверх/вниз
    vec3 mv{0, 0, 0}; mat4 B = t->cam.basis(); vec3 rr = B.col(0), ff = t->cam.fwd();
    auto axis = [](vec3 v) { return std::fabs(v.x) > std::fabs(v.z) ? vec3(v.x > 0 ? 1.f : -1.f, 0, 0) : vec3(0, 0, v.z > 0 ? 1.f : -1.f); };
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) mv -= axis(rr); if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) mv += axis(rr);
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) mv += axis(ff); if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) mv -= axis(ff);
    if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) mv.y += 1; if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) mv.y -= 1;
    if (mv.x != 0 || mv.y != 0 || mv.z != 0) { float st = (S.snap ? S.snapT : S.nudgeT) * (io.KeyShift ? 10.f : 1.f) * (io.KeyAlt ? .1f : 1.f); int k = 0;
      for (Node* q : topSelection()) if (movable(q)) { mat4 G = q->global(); G.m[12] += mv.x * st; G.m[13] += mv.y * st; G.m[14] += mv.z * st; q->setGlobal(G); k++; }
      if (k) changed("Сдвиг стрелками"); }
  }
  if ((hovered || ImGui::IsWindowFocused()) && !io.WantTextInput) {
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_D)) duplicateSelection();
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_C)) copySelection(false);
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V)) pasteNodes();
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_X)) copySelection(true);
  }
  if (!t->camInit) frameScene(t);
  cameraInput(t, hovered);
  // камера
  Cam& cm = t->cam; rnd::Camera cam; float asp = av.x / av.y; vec3 eye = cm.eye();
  cam.fov = cm.fov; cam.ortho = cm.ortho; cam.size = cm.dist; cam.znear = .05f; cam.zfar = 4000;
  mat4 V = cm.view(); cam.view = V; cam.pos = eye;
  if (cm.ortho) { vec3 e2 = cm.pivot - cm.fwd() * 1000.f; mat4 B = cm.basis(); B.m[12] = e2.x; B.m[13] = e2.y; B.m[14] = e2.z; V = inverse(B); cam.view = V; cam.pos = e2; cam.zfar = 3000; }
  Node* prevCam = nullptr;
  if (S.camPreview) { Node* sc = selected(); if (sc && sc->type == "Camera3D") { prevCam = sc;
      game::cameraFromNode(sc, sc->global(), asp, cam); V = cam.view; } }
  s_V = V; s_near = cam.znear;
  s_P = cam.ortho ? glOrtho(cam.size * .5f * asp, cam.size * .5f, cam.znear, cam.zfar) : glPersp(cam.fov * PI / 180, asp, cam.znear, cam.zfar);
  // рендер
  world::Frame fr; world::Preview pv = S.pv; pv.sun = S.previewSun; pv.env = S.previewEnv;
  fr.viewPos = cam.pos; fr.viewKnown = true;   // картинки к камере и детализация ландшафта — от взгляда вьюпорта
  { live::Layer layer;   // живая анимация видна прямо во вьюпорте; сцена не меняется
    if (!S.game) { live::previewStep(r, S.dt); live::previewApply(r, layer); }
    if (r) world::collect(r, fr, &pv); else world::collect(nullptr, fr, &pv); }
  game::applyLight(S.cfg, fr, cam.pos);
  // масштаб: «Авто» (0) — не меньше 100%, а пока видеокарта успевает к 60 к/с, выше (суперсэмплинг) — до границы для этого размера вида (200% в 1080p)
  { static rnd::AutoScale as; if (S.viewScale > 0) as = rnd::AutoScale();
    rnd::setScale(S.view3d, S.viewScale > 0 ? S.viewScale : rnd::autoScale(as, 1.f, rnd::maxScale(S.view3d), std::max(60, (int)std::lround(app::refreshRate())))); }
  rnd::setQuality(S.view3d, S.viewQuality); rnd::setTuning(S.cfg.tune); rnd::resize(S.view3d, (int)av.x, (int)av.y);
  rnd::setPicking(S.view3d, true);
  { // рисунок → узел для этого кадра; обводка: выделенные (и всё внутри выделенных) и наведённый в прошлом кадре
    PickFrame& pf = s_pf[++s_pickTag & 3]; pf.tag = s_pickTag; pf.V = s_V; pf.P = s_P; pf.ids.resize(fr.draws.size());
    SceneTab* tb = tab(); std::unordered_set<uint64_t> sel; if (tb && !prevCam) sel.insert(tb->sel.begin(), tb->sel.end());
    if (r) sel.erase(r->id);   // выделенный корень — не обводить всю сцену
    s_drawn.clear();
    for (size_t i = 0; i < fr.draws.size(); i++) {
      Node* n = i < fr.drawNodes.size() ? fr.drawNodes[i] : nullptr; pf.ids[i] = n ? n->id : 0; if (!n) continue;
      uint8_t o = 0; bool known = false;
      for (Node* q = n; q; q = q->parent) { if (!known && !s_drawn.insert(q->id).second) known = true; if (sel.count(q->id)) o |= 1; if (q->id == s_hoverId) o |= 2; if (known && o == 3) break; }
      fr.draws[i].outline = prevCam ? 0 : o;
    }
    // область под курсором (и вокруг — на случай движения мыши); при рамке выделения не нужна
    ImVec2 mp = io.MousePos; float R = 24 * s;
    bool inVp = mp.x >= s_pos.x && mp.y >= s_pos.y && mp.x < s_pos.x + av.x && mp.y < s_pos.y + av.y;
    if (s_box.on) rnd::pickRequest(S.view3d, (s_box.a.x - s_pos.x) / av.x, (s_box.a.y - s_pos.y) / av.y, (s_box.b.x - s_pos.x) / av.x, (s_box.b.y - s_pos.y) / av.y, s_pickTag);
    else if (s_boxSel && ImGui::IsMouseDown(0)) {   // рамка выделения: вся её область (к отпусканию кнопки ответ уже почти готов)
      float ax = std::max(std::min(s_pressPos.x, mp.x), s_pos.x), ay = std::max(std::min(s_pressPos.y, mp.y), s_pos.y);
      float bx = std::min(std::max(s_pressPos.x, mp.x), s_pos.x + av.x), by = std::min(std::max(s_pressPos.y, mp.y), s_pos.y + av.y);
      rnd::pickRequest(S.view3d, (ax - s_pos.x) / av.x, (ay - s_pos.y) / av.y, (bx - s_pos.x) / av.x, (by - s_pos.y) / av.y, s_pickTag);
    } else if (inVp && !prevCam && !s_flying) rnd::pickRequest(S.view3d, (mp.x - R - s_pos.x) / av.x, (mp.y - R - s_pos.y) / av.y, (mp.x + R - s_pos.x) / av.x, (mp.y + R - s_pos.y) / av.y, s_pickTag);
  }
  rnd::Overlay ov; ov.grid = S.showGrid && !prevCam; ov.debug = S.debugMode;
  rnd::render(c, S.view3d, 0, cam, fr.draws, fr.lights, fr.sun, fr.env, (float)S.time, S.dt, ov, &fr.emitters, &fr.slotId);
  s_dl->AddImage(ui::tex(rnd::viewTex(S.view3d)), s_pos, {s_pos.x + av.x, s_pos.y + av.y});
  s_dl->PushClipRect(s_pos, {s_pos.x + av.x, s_pos.y + av.y}, true);
  if (r && !prevCam) drawGizmos(r); else s_icons.clear();
  if (!prevCam) transformGizmo(t);
  if (!prevCam) hoverHighlight(t, hovered);
  drawDropMark();
  picking(t, hovered);
  if (!prevCam) axisGizmo(cm);
  // надписи
  ImVec2 tp{s_pos.x + 10 * s, s_pos.y + 8 * s};
  auto label = [&](const std::string& txt, ImU32 col) { ImVec2 ts = ImGui::CalcTextSize(txt.c_str()); s_dl->AddRectFilled({tp.x - 4 * s, tp.y - 2 * s}, {tp.x + ts.x + 4 * s, tp.y + ts.y + 2 * s}, IM_COL32(20, 22, 28, 150), 3);
    s_dl->AddText(tp, col, txt.c_str()); tp.y += ts.y + 6 * s; };
  label(prevCam ? "Камера: " + prevCam->name : cm.ortho ? "Ортогональная" : "Перспектива", IM_COL32(225, 228, 235, 255));
  if (s_flying) label("Полёт: WASD, Q/E — вниз/вверх, Shift — быстрее, колесо — скорость " + std::to_string((int)std::round(S.flySpeed)) + " м/с", IM_COL32(255, 214, 120, 255));
  if (!S.realtime && !S.game) label("Реалтайм выключен (Вид → Реалтайм)", IM_COL32(255, 214, 120, 255));
  if (S.showStats) {   // что ограничивает кадр: видеокарта, процессор или синхронизация с монитором
    auto st = rnd::viewStats(S.view3d); float fm = std::max(gpu::frameMs(), 1e-3f), cpu = gpu::cpuMs(), g = gpu::gpuMs();
    const char* lim = gpu::vsyncOn() && g < fm * .85f && cpu < fm * .85f ? "синхронизация с монитором" : g >= cpu ? "видеокарта" : "процессор";
    char b[256]; snprintf(b, sizeof b, "Кадр: %.1f мс (%.0f к/с)   ЦП: %.2f мс   GPU: %.2f мс   упор: %s", fm, 1000.f / fm, cpu, g, lim); label(b, IM_COL32(200, 230, 255, 255));
    snprintf(b, sizeof b, "Вызовов: %d   Треугольников: %d   Масштаб рендера: %d%%%s   Показ: %s", st.draws, st.tris, (int)std::lround(rnd::viewScale(S.view3d) * 100), S.viewScale > 0 ? "" : " (авто)", gpu::presentName()); label(b, IM_COL32(200, 230, 255, 255));
    tp.y += ui::frameStats(s_dl, tp, s) + 4 * s; }   // ровность кадра: 1% low и график
  if (S.showPolys && r) { auto ps = rnd::viewStats(S.view3d); ui::polyCounter(s_dl, {s_pos.x + av.x, s_pos.y + av.y}, ps.tris, ps.sceneTris, s); }   // правый нижний угол
  if (!r && !S.game) emptyScenePanel(s_pos, av);
  s_dl->PopClipRect();
  contextMenu(t);
}
}
