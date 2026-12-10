// 3D-вьюпорт редактора: камера (как в Godot), выбор, гизмо перемещения/вращения/масштаба, значки, формы, оси, перетаскивание файлов
#include "ed.h"
#include <functional>
#include "../platform/app.h"
#include "../game/physics.h"
#include <ImGuizmo.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cstring>

namespace ed {
static ImVec2 s_pos, s_size{1, 1};        // экранный прямоугольник картинки
static mat4 s_V, s_P;                      // вид и проекция в стиле OpenGL (для гизмо и проекции точек)
static float s_near = .05f;
static bool s_flying = false, s_orbit = false, s_pan = false;
static bool s_lmbArmed = false, s_pressOnGizmo = false, s_boxSel = false; static ImVec2 s_pressPos;
static bool s_wasUsing = false; static std::map<uint64_t, mat4> s_G0; static mat4 s_G0p; static uint64_t s_primary = 0;
static ImDrawList* s_dl = nullptr;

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
  if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) { s_flying = true; if (!app::hidden) app::setCursorLocked(true); }
  if (s_flying && !ImGui::IsMouseDown(ImGuiMouseButton_Right)) { s_flying = false; if (app::cursorLocked()) app::setCursorLocked(false); }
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
  mat4 G = n->global(); for (int k = 0; k < 3; k++) { vec3 a = G.col(k); float l = length(a); if (l > 1e-6f) for (int i = 0; i < 3; i++) G.m[k * 4 + i] /= l; }
  float asp = (float)S.cfg.width / std::max(S.cfg.height, 1); float d = 1.2f; float hh, hw;
  if (n->i("projection") == 1) { hh = n->f("size") * .5f; hw = hh * asp; } else { hh = std::tan(n->f("fov") * PI / 360) * d; hw = hh * asp; }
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
    if (n->type == "DirectionalLight3D") icon = "GizmoDirLight"; else if (n->type == "OmniLight3D") icon = "GizmoLight"; else if (n->type == "SpotLight3D") icon = "GizmoSpotLight"; else if (n->type == "Camera3D") icon = "GizmoCamera";
    else if (n->type == "AudioStreamPlayer3D") icon = "GizmoListener"; else if (n->type == "CPUParticles3D") icon = "GizmoParticles";
    if (icon && n->fromInstance && !sel && (n->type == "AudioStreamPlayer3D" || n->type == "CPUParticles3D")) icon = nullptr;   // не загромождать экземпляры
    mat4 G = n->global();
    if (n->type == "RayCast3D") { vec3 t = n->v3("target_position"); vec3 o = G.pos(), e = o + G.col(0) * t.x + G.col(1) * t.y + G.col(2) * t.z;
      line3(o, e, n->b("enabled") ? IM_COL32(255, 150, 60, 230) : IM_COL32(150, 150, 150, 160), sel ? 2.5f : 1.6f); }
    if (sel && n->type == "AudioStreamPlayer3D") { float r = n->f("max_distance"); vec3 o = G.pos(); for (int a = 0; a < 3; a++) for (int i = 0; i < 48; i++) { float t0 = i / 48.f * 6.2832f, t1 = (i + 1) / 48.f * 6.2832f;
        auto pt = [&](float t) { vec3 v = a == 0 ? vec3(std::cos(t), 0, std::sin(t)) : a == 1 ? vec3(std::cos(t), std::sin(t), 0) : vec3(0, std::cos(t), std::sin(t)); return o + v * r; };
        line3(pt(t0), pt(t1), IM_COL32(150, 112, 255, 120), 1); } }
    if (n->type == "Marker3D") { vec3 o = G.pos(); line3(o - G.col(0) * .5f, o + G.col(0) * .5f, IM_COL32(240, 80, 90, 230), 2); line3(o - G.col(1) * .5f, o + G.col(1) * .5f, IM_COL32(140, 220, 40, 230), 2); line3(o - G.col(2) * .5f, o + G.col(2) * .5f, IM_COL32(60, 140, 245, 230), 2); }
    if (n->type == "Camera3D" && (sel || !n->fromInstance)) cameraFrustum(n, sel ? C_CAM : IM_COL32(200, 120, 230, 90));
    if (sel && n->type == "DirectionalLight3D") { vec3 o = G.pos(), dir = normalize(-G.col(2)); line3(o, o + dir * 2, C_LIGHT, 2); vec3 r = normalize(G.col(0)) * .15f, u = normalize(G.col(1)) * .15f; vec3 tip = o + dir * 2;
      line3(tip, tip - dir * .3f + r, C_LIGHT, 2); line3(tip, tip - dir * .3f - r, C_LIGHT, 2); line3(tip, tip - dir * .3f + u, C_LIGHT, 2); line3(tip, tip - dir * .3f - u, C_LIGHT, 2); }
    if (sel && n->type == "OmniLight3D") { vec3 o = G.pos(); float r = n->f("omni_range"); circle3(o, {1, 0, 0}, {0, 1, 0}, r, C_LIGHT); circle3(o, {1, 0, 0}, {0, 0, 1}, r, C_LIGHT); circle3(o, {0, 1, 0}, {0, 0, 1}, r, C_LIGHT); }
    if (sel && n->type == "SpotLight3D") { vec3 o = G.pos(), f = normalize(-G.col(2)), r = normalize(G.col(0)), u = normalize(G.col(1)); float R = n->f("spot_range"), a = n->f("spot_angle") * PI / 180;
      float rad = std::sin(a) * R, dd = std::cos(a) * R; circle3(o + f * dd, r, u, rad, C_LIGHT); for (int i = 0; i < 4; i++) { float t = i * TAU / 4; line3(o, o + f * dd + (r * std::cos(t) + u * std::sin(t)) * rad, C_LIGHT); } }
    if (icon) { ImVec2 p; vec3 o = G.pos(); if (toScreen(o, p) && xformPoint(s_V, o).z < -s_near) { float is = 34 * s; ui::Icon ic = ui::icon(icon);
        ImU32 tint = sel ? C_SEL : n->is("Light3D") ? IM_COL32(255, 255, 255, 230) : IM_COL32(255, 255, 255, 220);
        if (n->is("Light3D")) { vec4 lc = n->c("light_color"); if (!sel) tint = IM_COL32((int)(clampf(lc.x, 0, 1) * 155 + 100), (int)(clampf(lc.y, 0, 1) * 155 + 100), (int)(clampf(lc.z, 0, 1) * 155 + 100), 235); }
        if (ic.ok) s_dl->AddImage(ic.tex, {p.x - is * .5f, p.y - is * .5f}, {p.x + is * .5f, p.y + is * .5f}, ic.uv0, ic.uv1, tint);
        s_icons.push_back({p, n}); } }
  });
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

// ---------------- перетаскивание файлов во вьюпорт ----------------
static void dropTarget(Node* root) {
  if (!ImGui::BeginDragDropTarget()) return;
  if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("QFILE")) {
    std::string f((const char*)p->Data, p->DataSize - 1); std::string e = fs::ext(f);
    vec3 ro, rd; rayFrom(ImGui::GetMousePos(), ro, rd); Node* hit = nullptr; float t = 0; vec3 pt;
    bool h = root && world::raycast(root, ro, rd, &hit, &t, true);
    if (h) pt = ro + rd * t; else if (rd.y < -1e-3f) pt = ro + rd * (-ro.y / rd.y); else pt = ro + rd * 5.f;
    auto place = [&](Node* n) { if (!n || !n->spatial()) return; mat4 G = n->global(); G.m[12] = pt.x; G.m[13] = pt.y; G.m[14] = pt.z; n->setGlobal(G); };
    if (e == ".tscn") { Node* n = instanceScene(f, root); place(n); }
    else if (e == ".glb" || e == ".gltf") { Node* n = addNode("MeshInstance3D", root); if (n) { std::string nm = fs::stem(f); if (n->parent) { n->name = ""; n->parent->uniqueName(nm); } n->name = nm;
        n->set("mesh", Var::Int(9)); n->set("mesh_file", Var::Str(f)); place(n); } }
    else if ((e == ".png" || e == ".jpg" || e == ".jpeg" || e == ".tga" || e == ".bmp") && hit) { Node* m = hit; if (m->type == "MeshInstance3D" && !m->fromInstance) { m->set("albedo_texture", Var::Str(f)); select(m); changed("Назначена текстура"); } }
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
  if (toolButton("local", "Object", S.localSpace ? "Локальные оси (T): гизмо по осям узла" : "Глобальные оси (T): гизмо по осям мира", S.localSpace)) S.localSpace = !S.localSpace; ImGui::SameLine();
  if (toolButton("snap", "Snap", "Привязка (Y; Ctrl — временно)\nПравый щелчок — шаги привязки", S.snap)) S.snap = !S.snap;
  if (ImGui::BeginPopupContextItem("snapset")) { ImGui::SetNextItemWidth(120 * s); ImGui::DragFloat("Перемещение, м", &S.snapT, .05f, .01f, 100, "%.2f");
    ImGui::SetNextItemWidth(120 * s); ImGui::DragFloat("Вращение, °", &S.snapR, .5f, 1, 180, "%.1f"); ImGui::SetNextItemWidth(120 * s); ImGui::DragFloat("Масштаб", &S.snapS, .01f, .01f, 10, "%.2f"); ImGui::EndPopup(); }
  ImGui::SameLine(0, 10 * s); ImGui::TextDisabled("|"); ImGui::SameLine(0, 10 * s);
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
    if (ImGui::BeginMenu("Режим отображения")) { const char* m[] = {"Обычный", "Без освещения", "Нормали", "Только освещение", "Затенение (AO)"};
      for (int i = 0; i < 5; i++) if (ImGui::MenuItem(m[i], nullptr, S.debugMode == i)) S.debugMode = i; ImGui::EndMenu(); }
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

// ---------------- гизмо преобразования ----------------
static void transformGizmo(SceneTab* t) {
  Node* p = selected(); S.gizmoUsing = false;
  if (!p || !p->spatial() || p->fromInstance) { s_wasUsing = false; return; }
  ImGuizmo::SetDrawlist(s_dl); ImGuizmo::SetRect(s_pos.x, s_pos.y, s_size.x, s_size.y); ImGuizmo::SetOrthographic(t->cam.ortho);
  ImGuizmo::OPERATION op = S.tool == 1 ? ImGuizmo::TRANSLATE : S.tool == 2 ? ImGuizmo::ROTATE : S.tool == 3 ? ImGuizmo::SCALE : ImGuizmo::UNIVERSAL;
  ImGuizmo::MODE mode = S.localSpace || S.tool == 3 ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
  bool snap = S.snap != ImGui::GetIO().KeyCtrl; float sv[3];
  float st = S.tool == 2 ? S.snapR : S.tool == 3 ? S.snapS : S.snapT; sv[0] = sv[1] = sv[2] = st;
  mat4 G = p->global(); if (!s_wasUsing) s_G0p = G;
  bool ch = ImGuizmo::Manipulate(s_V.m, s_P.m, op, mode, G.m, nullptr, snap ? sv : nullptr);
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

// ---------------- выбор мышью ----------------
static void picking(SceneTab* t, bool hovered) {
  ImGuiIO& io = ImGui::GetIO();
  if (hovered && ImGui::IsMouseClicked(0) && !io.KeyAlt) { s_lmbArmed = true; s_pressOnGizmo = ImGuizmo::IsOver() || ImGuizmo::IsUsing(); s_pressPos = io.MousePos; s_boxSel = false; }
  if (!s_lmbArmed) return;
  if (s_pressOnGizmo) { if (!ImGui::IsMouseDown(0)) s_lmbArmed = false; return; }
  ImVec2 d{io.MousePos.x - s_pressPos.x, io.MousePos.y - s_pressPos.y};
  if (ImGui::IsMouseDown(0)) {
    if (d.x * d.x + d.y * d.y > 36) s_boxSel = true;
    if (s_boxSel) { ImVec2 a{std::min(s_pressPos.x, io.MousePos.x), std::min(s_pressPos.y, io.MousePos.y)}, b{std::max(s_pressPos.x, io.MousePos.x), std::max(s_pressPos.y, io.MousePos.y)};
      s_dl->AddRectFilled(a, b, IM_COL32(112, 187, 250, 40)); s_dl->AddRect(a, b, IM_COL32(112, 187, 250, 200)); }
    return;
  }
  s_lmbArmed = false; bool add = io.KeyCtrl || io.KeyShift;
  Node* r = t->root.get(); if (!r) return;
  if (s_boxSel) {
    ImVec2 a{std::min(s_pressPos.x, io.MousePos.x), std::min(s_pressPos.y, io.MousePos.y)}, b{std::max(s_pressPos.x, io.MousePos.x), std::max(s_pressPos.y, io.MousePos.y)};
    if (!add) deselect(); std::vector<Node*> got;
    r->walk([&](Node* n) { if (n == r || !n->spatial()) return; bool pickable = n->type == "MeshInstance3D" || n->is("Light3D") || n->type == "Camera3D" || n->type == "Marker3D" || n->type == "AudioStreamPlayer3D" || n->type == "CPUParticles3D" || n->type == "RayCast3D"; if (!pickable) return;
      AABB w = world::worldBox(n); vec3 c = w.valid() ? (w.lo + w.hi) * .5f : n->global().pos(); ImVec2 sp; if (!toScreen(c, sp) || xformPoint(s_V, c).z > -s_near) return;
      if (sp.x >= a.x && sp.x <= b.x && sp.y >= a.y && sp.y <= b.y) { Node* q = pickRoot(n); if (std::find(got.begin(), got.end(), q) == got.end()) got.push_back(q); } });
    for (Node* n : got) if (!isSelected(n)) select(n, true);
    return;
  }
  // значки света и камер — по экрану
  float best = 20 * ui::scale(); Node* hit = nullptr;
  for (auto& ic : s_icons) { float dd = std::sqrt((ic.p.x - io.MousePos.x) * (ic.p.x - io.MousePos.x) + (ic.p.y - io.MousePos.y) * (ic.p.y - io.MousePos.y)); if (dd < best) { best = dd; hit = ic.n; } }
  if (!hit) { vec3 ro, rd; rayFrom(io.MousePos, ro, rd); float tt; world::raycast(r, ro, rd, &hit, &tt, true); }
  hit = pickRoot(hit);
  if (hit) select(hit, add); else if (!add) deselect();
}

// ---------------- вьюпорт ----------------
void viewport3d(VkCommandBuffer c) {
  SceneTab* t = tab(); float s = ui::scale(); ImGuiIO& io = ImGui::GetIO();
  toolbar(t);
  ImVec2 av = ImGui::GetContentRegionAvail(); av.x = std::max(av.x, 32.f); av.y = std::max(av.y, 32.f);
  s_pos = ImGui::GetCursorScreenPos(); s_size = av;
  ImGui::InvisibleButton("##vp", av, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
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
      mat4 G = sc->global(); for (int k = 0; k < 3; k++) { vec3 a = G.col(k); float l = length(a); if (l > 1e-6f) for (int i = 0; i < 3; i++) G.m[k * 4 + i] /= l; }
      V = inverse(G); cam.view = V; cam.pos = G.pos(); cam.fov = sc->f("fov"); cam.znear = sc->f("near"); cam.zfar = sc->f("far"); cam.ortho = sc->i("projection") == 1; cam.size = sc->f("size"); } }
  s_V = V; s_near = cam.znear;
  s_P = cam.ortho ? glOrtho(cam.size * .5f * asp, cam.size * .5f, cam.znear, cam.zfar) : glPersp(cam.fov * PI / 180, asp, cam.znear, cam.zfar);
  // рендер
  world::Frame fr; world::Preview pv = S.pv; pv.sun = S.previewSun; pv.env = S.previewEnv;
  if (r) world::collect(r, fr, &pv); else world::collect(nullptr, fr, &pv);
  rnd::resize(S.view3d, (int)av.x, (int)av.y);
  rnd::Overlay ov; ov.grid = S.showGrid && !prevCam; ov.debug = S.debugMode;
  rnd::render(c, S.view3d, 0, cam, fr.draws, fr.lights, fr.sun, fr.env, (float)S.time, S.dt, ov);
  s_dl->AddImage(ui::tex(rnd::viewTex(S.view3d)), s_pos, {s_pos.x + av.x, s_pos.y + av.y});
  s_dl->PushClipRect(s_pos, {s_pos.x + av.x, s_pos.y + av.y}, true);
  if (r && !prevCam) drawGizmos(r); else s_icons.clear();
  if (!prevCam) transformGizmo(t);
  picking(t, hovered);
  if (!prevCam) axisGizmo(cm);
  // надписи
  ImVec2 tp{s_pos.x + 10 * s, s_pos.y + 8 * s};
  auto label = [&](const std::string& txt, ImU32 col) { ImVec2 ts = ImGui::CalcTextSize(txt.c_str()); s_dl->AddRectFilled({tp.x - 4 * s, tp.y - 2 * s}, {tp.x + ts.x + 4 * s, tp.y + ts.y + 2 * s}, IM_COL32(20, 22, 28, 150), 3);
    s_dl->AddText(tp, col, txt.c_str()); tp.y += ts.y + 6 * s; };
  label(prevCam ? "Камера: " + prevCam->name : cm.ortho ? "Ортогональная" : "Перспектива", IM_COL32(225, 228, 235, 255));
  if (s_flying) label("Полёт: WASD, Q/E — вниз/вверх, Shift — быстрее, колесо — скорость " + std::to_string((int)std::round(S.flySpeed)) + " м/с", IM_COL32(255, 214, 120, 255));
  if (S.showStats) { auto st = rnd::lastStats(); char b[160]; snprintf(b, sizeof b, "Кадр: %.1f мс (%.0f к/с)   GPU: %.2f мс   Вызовов: %d   Треугольников: %d", S.dt * 1000, 1 / std::max(S.dt, 1e-4f), gpu::gpuMs(), st.draws, st.tris); label(b, IM_COL32(200, 230, 255, 255)); }
  if (!r) { const char* m1 = "Сцена пуста"; const char* m2 = "Создайте корневой узел в панели «Сцена» слева"; ImVec2 a = ImGui::CalcTextSize(m1), b = ImGui::CalcTextSize(m2);
    ImVec2 cc{s_pos.x + av.x * .5f, s_pos.y + av.y * .5f}; ImGui::PushFont(ui::fontBold); s_dl->AddText({cc.x - a.x * .5f, cc.y - a.y - 4 * s}, IM_COL32(230, 232, 238, 255), m1); ImGui::PopFont();
    s_dl->AddText({cc.x - b.x * .5f, cc.y + 4 * s}, IM_COL32(170, 175, 185, 255), m2); }
  s_dl->PopClipRect();
  // контекстное меню вьюпорта (правый щелчок без полёта)
  if (hovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && ImGui::GetMouseDragDelta(ImGuiMouseButton_Right).x == 0 && ImGui::GetMouseDragDelta(ImGuiMouseButton_Right).y == 0 && false) ImGui::OpenPopup("vpctx");
}
}
