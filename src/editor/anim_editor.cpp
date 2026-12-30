// Панель «Анимация» (как AnimationPlayer в Godot): анимации выбранного проигрывателя, дорожки свойств, ключи на шкале времени,
// просмотр и перемотка прямо во вьюпорте. Анимации хранятся текстом в свойстве «animations» (формат — scene/animation.h).
#include "ed.h"
#include "../scene/animation.h"
#include "i18n.h"
#include "recorder.h"
#include <cmath>
#include <cstring>
#include <algorithm>

namespace ed {
static uint64_t s_player = 0;          // последний выбранный проигрыватель (панель «держит» его, пока выделяют другие объекты)
static std::string s_anim;             // открытая анимация
static float s_time = 0; static bool s_playing = false;
static int s_selTrack = -1, s_selKey = -1; static bool s_dragging = false;
static std::map<std::pair<uint64_t, std::string>, Var> s_rest;   // значения до просмотра — вернуть по «Стоп»
static char s_newName[64] = "";

static const char* interpName(int i) { return i == 0 ? "Ступенькой" : i == 2 ? "Плавно" : "Линейно"; }
static const char* interpShort(int i) { return i == 0 ? "Шаг" : i == 2 ? "Плавно" : "Линейно"; }
static bool animatable(const PropDef& p) {
  return p.type == PT::Bool || p.type == PT::Int || p.type == PT::Float || p.type == PT::Vec2 || p.type == PT::Vec3 || p.type == PT::Color || p.type == PT::Enum;
}
static void restore() {
  for (auto& r : s_rest) if (Node* n = findId(r.first.first)) n->set(r.first.second, r.second);
  s_rest.clear();
}
static void preview(Node* P, const anim::Anim& a, float t) {
  for (auto& tr : a.tracks) { Node* n = anim::resolve(P, tr.path); if (!n || tr.keys.empty()) continue;
    auto k = std::make_pair(n->id, tr.prop); if (!s_rest.count(k)) s_rest[k] = n->get(tr.prop); }
  anim::apply(P, a, t);
}
static void store(Node* P, const std::vector<anim::Anim>& L, const char* label) { P->set("animations", Var::Str(anim::serialize(L))); changed(label); }
static anim::Anim* findA(std::vector<anim::Anim>& L, const std::string& n) { for (auto& a : L) if (a.name == n) return &a; return nullptr; }
static std::string cleanName(std::string s) { for (char& c : s) if (c == '|' || c == '\n' || c == '\r') c = '_'; while (!s.empty() && s.back() == ' ') s.pop_back(); while (!s.empty() && s.front() == ' ') s.erase(0, 1); return s; }
static std::string uniqueAnim(const std::vector<anim::Anim>& L, std::string base) {
  if (base.empty()) base = "анимация"; std::string n = base; int i = 2;
  while (anim::find(L, n)) n = base + std::to_string(i++); return n;
}
static std::string trackTitle(Node* P, const anim::Track& tr) {
  Node* n = anim::resolve(P, tr.path); std::string who = n ? n->name : tr.path + " (?)";
  std::string lab = tr.prop; if (n) if (const PropDef* d = n->cls() ? n->cls()->findProp(tr.prop) : nullptr) lab = d->label;
  return who + " › " + i18n::tr(lab);   // имя объекта — данные (не переводится), название свойства — на языке интерфейса
}
// ключ «сейчас» со значением свойства объекта; дорожка создаётся, если её нет
static void keyNow(Node* P, std::vector<anim::Anim>& L, anim::Anim& a, Node* n, const std::string& prop) {
  Node* R = anim::rootOf(P); if (!R || !n) return;
  std::string path = R->pathTo(n); const Var& v = n->get(prop); if (v.t == Var::NIL) return;
  anim::Track* tr = nullptr; for (auto& t : a.tracks) if (t.path == path && t.prop == prop) tr = &t;
  if (!tr) { anim::Track t; t.path = path; t.prop = prop; t.interp = v.t == Var::BOOL || v.t == Var::STRING ? 0 : (n->cls() && n->cls()->findProp(prop) && n->cls()->findProp(prop)->type == PT::Enum) ? 0 : 1; a.tracks.push_back(t); tr = &a.tracks.back(); }
  bool done = false; for (auto& k : tr->keys) if (std::fabs(k.t - s_time) < 1e-3f) { k.v = v; done = true; }
  if (!done) { tr->keys.push_back({s_time, v}); anim::sortKeys(*tr); }
  auto k = std::make_pair(n->id, prop); if (!s_rest.count(k)) s_rest[k] = v;
  s_selTrack = (int)(tr - a.tracks.data()); s_selKey = -1; for (size_t i = 0; i < tr->keys.size(); i++) if (std::fabs(tr->keys[i].t - s_time) < 1e-3f) s_selKey = (int)i;
  store(P, L, "Анимация: ключ");
}
static void propMenu(Node* P, std::vector<anim::Anim>& L, anim::Anim& a, Node* n) {
  const ClassDef* c = n->cls(); if (!c) return;
  for (const PropDef* d : classdb::props(n->type)) {
    if (!animatable(*d) || d->name == "script") continue; if (d->visible && !d->visible(*n)) continue;
    std::string lab = d->label + "##" + d->name;
    if (ImGui::MenuItem(lab.c_str(), d->name.c_str())) keyNow(P, L, a, n, d->name);
  }
}
static void nodeMenu(Node* P, std::vector<anim::Anim>& L, anim::Anim& a, Node* n, int depth) {
  if (n == P || n->freed) return;
  std::string lab = std::string(depth ? std::string(depth * 2, ' ') : "") + n->name + "##" + std::to_string(n->id);
  if (ImGui::BeginMenu(lab.c_str())) { propMenu(P, L, a, n); ImGui::EndMenu(); }
  for (auto& c : n->children) nodeMenu(P, L, a, c.get(), depth + 1);
}
static float niceStep(float pps) { for (float s : {.01f, .02f, .05f, .1f, .2f, .25f, .5f, 1.f, 2.f, 5.f, 10.f, 30.f, 60.f}) if (s * pps >= 56 * ui::scale()) return s; return 120; }
static bool valueEditor(const char* id, Var& v, const PropDef* d) {
  ImGui::PushID(id); bool ch = false;
  switch (v.t) {
    case Var::FLOAT: { float f = (float)v.f; if (d && d->degrees) { f *= 180 / PI; ch = ImGui::DragFloat("##v", &f, .5f, 0, 0, "%.2f°"); if (ch) v.f = f * PI / 180; }
                       else { ch = ImGui::DragFloat("##v", &f, .01f); if (ch) v.f = f; } break; }
    case Var::INT: { int i = (int)v.i; if (d && d->type == PT::Enum) { auto it = classdb::enumItems(*d); std::string cur = i >= 0 && i < (int)it.size() ? it[i] : std::to_string(i);
                       if (ImGui::BeginCombo("##v", cur.c_str())) { for (int k = 0; k < (int)it.size(); k++) if (ImGui::Selectable(it[k].c_str(), k == i)) { i = k; ch = true; } ImGui::EndCombo(); } }
                     else ch = ImGui::DragInt("##v", &i); if (ch) v.i = i; break; }
    case Var::BOOL: ch = ImGui::Checkbox("##v", &v.b); break;
    case Var::VEC2: ch = ImGui::DragFloat2("##v", &v.v.x, .01f); break;
    case Var::VEC3: if (d && d->degrees) { float g[3] = {v.v.x * 180 / PI, v.v.y * 180 / PI, v.v.z * 180 / PI}; ch = ImGui::DragFloat3("##v", g, .5f, 0, 0, "%.2f°");
                      if (ch) { v.v.x = g[0] * PI / 180; v.v.y = g[1] * PI / 180; v.v.z = g[2] * PI / 180; } }
                    else ch = ImGui::DragFloat3("##v", &v.v.x, .01f); break;
    case Var::COLOR: ch = ImGui::ColorEdit4("##v", &v.v.x); break;
    case Var::STRING: ch = ImGui::InputText("##v", &v.s); break;
    default: ImGui::TextDisabled("—");
  }
  ImGui::PopID(); return ch;
}

void animCurrent(unsigned long long& player, std::string& name) { player = s_player; name = s_anim; }
void animShow(unsigned long long player, const std::string& name) { s_player = player; s_anim = name; s_time = 0; s_playing = false; s_selTrack = s_selKey = -1; }
void animStopPreview() { s_playing = false; s_time = 0; restore(); }

void animPanel() {
  float sc = ui::scale();
  rec::toolbar();
  if (rec::active()) { ImGui::TextDisabled("Идёт запись: двигайте объекты во вьюпорте (или играйте). Дорожки появятся после остановки."); return; }
  if (S.remote) { ImGui::TextDisabled("Во время игры анимации правятся после остановки."); return; }
  Node* sel = selected();
  if (sel && sel->type == "AnimationPlayer" && sel->id != s_player) { restore(); s_player = sel->id; s_anim.clear(); s_time = 0; s_playing = false; s_selTrack = s_selKey = -1; }
  Node* P = s_player ? findId(s_player) : nullptr;
  if (!P || P->type != "AnimationPlayer") {
    s_player = 0; s_rest.clear();
    ImGui::Spacing(); ui::image("AnimationPlayer", 32 * sc); ImGui::SameLine();
    ImGui::BeginGroup(); ImGui::TextUnformatted("Выберите узел «Анимация» (AnimationPlayer) в дереве сцены.");
    ImGui::TextDisabled("Анимация меняет свойства объектов по ключевым кадрам: дверь открывается, платформа едет, свет мигает.");
    if (root() && ImGui::Button("+ Добавить AnimationPlayer")) { Node* n = addNode("AnimationPlayer", root(), true); if (n) s_player = n->id; }
    ImGui::EndGroup(); return;
  }
  std::vector<anim::Anim> L = anim::parse(P->s("animations"));
  anim::Anim* A = findA(L, s_anim);
  if (!A && !L.empty()) { std::string cur = P->s("autoplay"); A = findA(L, cur); if (!A) A = &L[0]; s_anim = A->name; s_selTrack = s_selKey = -1; }

  // ---- строка инструментов ----
  // имена объектов и анимаций — данные (по ним play("…") и get_node), их не переводим
  std::string none = i18n::tr("(нет анимаций)");
  ui::image("AnimationPlayer", 16 * sc); ImGui::SameLine(); GImGuiTextHookOff++; ImGui::TextUnformatted(P->name.c_str()); ImGui::SameLine();
  ImGui::SetNextItemWidth(170 * sc);
  if (ImGui::BeginCombo("##anim", A ? A->name.c_str() : none.c_str())) {
    for (auto& a : L) if (ImGui::Selectable(a.name.c_str(), A && a.name == A->name)) { restore(); s_anim = a.name; s_time = 0; s_playing = false; s_selTrack = s_selKey = -1; }
    ImGui::EndCombo(); }
  GImGuiTextHookOff--;
  ImGui::SameLine(); if (ImGui::Button("+ Новая")) { snprintf(s_newName, sizeof s_newName, "%s", uniqueAnim(L, L.empty() ? "открыть" : "анимация").c_str()); ImGui::OpenPopup("newanim"); }
  ui::tooltip("Новая анимация этого проигрывателя");
  if (ImGui::BeginPopup("newanim")) {
    ImGui::TextUnformatted("Имя анимации"); if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    GImGuiTextHookOff++; bool ok = ImGui::InputText("##nm", s_newName, sizeof s_newName, ImGuiInputTextFlags_EnterReturnsTrue); GImGuiTextHookOff--; ImGui::SameLine();
    if (ImGui::Button("Создать") || ok) { std::string n = uniqueAnim(L, cleanName(s_newName)); anim::Anim a; a.name = n; a.length = 1; L.push_back(a);
      if (P->s("autoplay").empty() && L.size() == 1) {}   // автозапуск — только по галочке
      store(P, L, "Анимация: новая"); restore(); s_anim = n; s_time = 0; s_selTrack = s_selKey = -1; ImGui::CloseCurrentPopup(); }
    ImGui::EndPopup(); }
  if (!A) { ImGui::Spacing(); ImGui::TextDisabled("Анимаций пока нет — нажмите «+ Новая», затем выделите объект и нажмите «Ключ»."); return; }
  ImGui::SameLine(); if (ui::iconButton("ren", "Edit", "Переименовать")) { snprintf(s_newName, sizeof s_newName, "%s", A->name.c_str()); ImGui::OpenPopup("renanim"); }
  if (ImGui::BeginPopup("renanim")) {
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    GImGuiTextHookOff++; bool ok = ImGui::InputText("##nm", s_newName, sizeof s_newName, ImGuiInputTextFlags_EnterReturnsTrue); GImGuiTextHookOff--; ImGui::SameLine();
    if (ImGui::Button("ОК") || ok) { std::string n = cleanName(s_newName); if (!n.empty() && n != A->name && !anim::find(L, n)) {
        if (P->s("autoplay") == A->name) P->set("autoplay", Var::Str(n)); A->name = n; s_anim = n; store(P, L, "Анимация: имя"); } ImGui::CloseCurrentPopup(); }
    ImGui::EndPopup(); }
  ImGui::SameLine(); if (ui::iconButton("dup", "Duplicate", "Копия анимации")) { anim::Anim c = *A; c.name = uniqueAnim(L, A->name); s_anim = c.name; L.push_back(c); store(P, L, "Анимация: копия"); return; }
  ImGui::SameLine(); if (ui::iconButton("del", "Remove", "Удалить анимацию")) {
    std::string nm = A->name; uint64_t pid = P->id;
    ask("Удалить анимацию", "Удалить анимацию «" + nm + "» со всеми дорожками?", {"Удалить", "Отмена"}, [nm, pid](int b) { if (b != 0) return; Node* p = findId(pid); if (!p) return;
      auto l = anim::parse(p->s("animations")); l.erase(std::remove_if(l.begin(), l.end(), [&](const anim::Anim& a) { return a.name == nm; }), l.end());
      if (p->s("autoplay") == nm) p->set("autoplay", Var::Str("")); restore(); store(p, l, "Анимация: удалить"); s_anim.clear(); });
  }
  ImGui::SameLine(); if (ImGui::GetContentRegionAvail().x < 440 * sc) ImGui::NewLine(); else { ImGui::TextDisabled("|"); ImGui::SameLine(); }   // узко — вторая строка
  // проигрывание
  if (ui::iconButton("play", s_playing ? "Pause" : "Play", s_playing ? "Пауза" : "Проиграть (во вьюпорте)", s_playing)) { s_playing = !s_playing; if (s_playing && s_time >= A->length - 1e-4f && !A->loop) s_time = 0; }
  ImGui::SameLine(); if (ui::iconButton("stop", "Stop", "Стоп: в начало и вернуть объекты как были")) { s_playing = false; s_time = 0; restore(); }
  ImGui::SameLine(); ImGui::SetNextItemWidth(70 * sc); float len = A->length;
  if (ImGui::DragFloat("##len", &len, .01f, .01f, 3600, "%.2f с")) { A->length = std::max(len, .01f); store(P, L, "Анимация: длина"); }
  ui::tooltip("Длина анимации, секунды");
  ImGui::SameLine(); bool loop = A->loop; if (ImGui::Checkbox("Повтор", &loop)) { A->loop = loop; store(P, L, "Анимация: повтор"); }
  ImGui::SameLine(); bool ap = P->s("autoplay") == A->name; if (ImGui::Checkbox("Автозапуск", &ap)) { P->set("autoplay", Var::Str(ap ? A->name : "")); changed("Анимация: автозапуск"); }
  ui::tooltip("Начинается сама при запуске игры");
  ImGui::SameLine(); ImGui::TextDisabled("%.2f / %.2f с", s_time, A->length);

  // ---- проигрывание в редакторе ----
  if (s_playing) { s_time += S.dt * std::max(std::fabs(P->f("speed_scale")), .01f);
    if (s_time >= A->length) { if (A->loop) s_time = std::fmod(s_time, std::max(A->length, 1e-3f)); else { s_time = A->length; s_playing = false; } } }
  s_time = clampf(s_time, 0, A->length);
  if (s_playing) preview(P, *A, s_time);   // остановлено — не мешать двигать объекты во вьюпорте

  // ---- шкала времени и дорожки ----
  float rowH = 24 * sc, rulerH = 22 * sc, leftW = 250 * sc;
  float bottomH = ImGui::GetFrameHeightWithSpacing() * 2 + 6 * sc;
  ImVec2 avail = ImGui::GetContentRegionAvail(); float h = std::max(avail.y - bottomH, rulerH + rowH * 2);
  ImGui::BeginChild("timeline", {avail.x, h}, ImGuiChildFlags_Borders);
  ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 o = ImGui::GetCursorScreenPos(); float W = ImGui::GetContentRegionAvail().x;
  float x0 = o.x + leftW, tw = std::max(W - leftW - 12 * sc, 40.f), pps = tw / std::max(A->length, 1e-3f);
  auto tx = [&](float t) { return x0 + 6 * sc + t * pps; };
  auto xt = [&](float x) { return clampf((x - x0 - 6 * sc) / pps, 0, A->length); };
  auto snapT = [&](float t) { float st = ImGui::GetIO().KeyCtrl ? .1f : .01f; return std::round(t / st) * st; };
  ImU32 cText = ImGui::GetColorU32(ImGuiCol_Text), cDim = ImGui::GetColorU32(ImGuiCol_TextDisabled), cLine = ImGui::GetColorU32(ImGuiCol_Border);
  // линейка
  dl->AddRectFilled({o.x, o.y}, {o.x + W, o.y + rulerH}, ImGui::GetColorU32(ImGuiCol_FrameBg));
  float step = niceStep(pps);
  for (int i = 0; ; i++) { float t = i * step; if (t > A->length + 1e-4f) break; float x = tx(t);
    dl->AddLine({x, o.y + rulerH * .55f}, {x, o.y + rulerH}, cDim); char b[32]; snprintf(b, sizeof b, step < .1f ? "%.2f" : step < 1 ? "%.1f" : "%.0f", t);
    dl->AddText({x + 3 * sc, o.y + 2 * sc}, cDim, b); }
  dl->AddText({o.x + 6 * sc, o.y + 3 * sc}, cDim, "Дорожки");
  ImGui::SetCursorScreenPos({x0, o.y}); ImGui::InvisibleButton("ruler", {tw + 12 * sc, rulerH});
  if (ImGui::IsItemActive()) { s_time = snapT(xt(ImGui::GetIO().MousePos.x)); s_playing = false; preview(P, *A, s_time); }
  ui::tooltip("Перетащите, чтобы перемотать (Ctrl — по 0,1 с)");
  // дорожки
  int delTrack = -1; bool edited = false;
  for (int ti = 0; ti < (int)A->tracks.size(); ti++) {
    anim::Track& tr = A->tracks[ti]; float y = o.y + rulerH + ti * rowH; ImGui::PushID(ti);
    if (ti % 2) dl->AddRectFilled({o.x, y}, {o.x + W, y + rowH}, ImGui::GetColorU32(ImGuiCol_TableRowBgAlt));
    if (ti == s_selTrack) dl->AddRectFilled({o.x, y}, {o.x + leftW, y + rowH}, ImGui::GetColorU32(ImGuiCol_Header));
    Node* tn = anim::resolve(P, tr.path);
    ImGui::SetCursorScreenPos({o.x + 4 * sc, y + (rowH - 16 * sc) * .5f}); ui::image(tn ? (tn->cls() ? tn->cls()->icon.c_str() : "Node") : "StatusWarning", 16 * sc);
    std::string t = trackTitle(P, tr); ImGui::SetCursorScreenPos({o.x + 24 * sc, y + (rowH - ImGui::GetTextLineHeight()) * .5f});
    ImGui::PushClipRect({o.x, y}, {x0 - 92 * sc, y + rowH}, true); GImGuiTextHookOff++; ImGui::TextColored(ui::v4(tn ? cText : ImGui::GetColorU32(ImGuiCol_PlotHistogram)), "%s", t.c_str()); GImGuiTextHookOff--; ImGui::PopClipRect();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s : %s%s", tr.path.c_str(), tr.prop.c_str(), tn ? "" : "\nОбъект не найден — его переименовали или удалили");
    ImGui::SetCursorScreenPos({x0 - 90 * sc, y + (rowH - ImGui::GetTextLineHeight()) * .5f - 1});
    if (ImGui::SmallButton(interpShort(tr.interp))) { tr.interp = (tr.interp + 1) % 3; edited = true; }
    ui::tooltip((std::string("Переход между ключами: ") + interpName(tr.interp) + " (щёлкните, чтобы сменить)").c_str());
    ImGui::SetCursorScreenPos({x0 - 22 * sc, y + (rowH - 18 * sc) * .5f}); if (ui::iconButton("x", "Close", "Удалить дорожку", false, 14 * sc)) delTrack = ti;
    dl->AddLine({x0, y + rowH}, {o.x + W, y + rowH}, cLine);
    // ключи
    ImGui::SetCursorScreenPos({x0, y}); ImGui::InvisibleButton("keys", {tw + 12 * sc, rowH}, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    bool hovRow = ImGui::IsItemHovered(); ImVec2 mp = ImGui::GetIO().MousePos; int hovKey = -1;
    for (int k = 0; k < (int)tr.keys.size(); k++) { float kx = tx(tr.keys[k].t), cy = y + rowH * .5f, r = 6 * sc;
      bool selK = ti == s_selTrack && k == s_selKey; if (hovRow && std::fabs(mp.x - kx) <= r + 2 && std::fabs(mp.y - cy) <= r + 2) hovKey = k;
      ImU32 fc = selK ? IM_COL32(255, 210, 90, 255) : hovKey == k ? IM_COL32(170, 220, 255, 255) : IM_COL32(110, 180, 255, 255);
      dl->AddQuadFilled({kx, cy - r}, {kx + r, cy}, {kx, cy + r}, {kx - r, cy}, fc); dl->AddQuad({kx, cy - r}, {kx + r, cy}, {kx, cy + r}, {kx - r, cy}, IM_COL32(0, 0, 0, 160)); }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
      if (hovKey >= 0) { s_selTrack = ti; s_selKey = hovKey; s_dragging = true; s_time = tr.keys[hovKey].t; s_playing = false; preview(P, *A, s_time); }
      else { s_selTrack = ti; s_selKey = -1; s_time = snapT(xt(mp.x)); s_playing = false; preview(P, *A, s_time); } }
    if (hovRow && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && hovKey < 0 && tn) { s_time = snapT(xt(mp.x)); ImGui::PopID(); keyNow(P, L, *A, tn, tr.prop); ImGui::EndChild(); return; }
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && hovKey >= 0) { s_selTrack = ti; s_selKey = hovKey; ImGui::OpenPopup("keymenu"); }
    if (hovKey >= 0 && !s_dragging) { char b[160]; snprintf(b, sizeof b, "%.2f с: %s\nПеретащите, чтобы сдвинуть; правая кнопка — удалить", tr.keys[hovKey].t, tr.keys[hovKey].v.text().c_str()); ImGui::SetTooltip("%s", b); }
    else if (hovRow && hovKey < 0 && !s_dragging) ui::tooltip("Двойной щелчок — ключ здесь с текущим значением");
    if (s_dragging && ti == s_selTrack && s_selKey >= 0 && s_selKey < (int)tr.keys.size() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
      float nt = snapT(xt(mp.x)); if (nt != tr.keys[s_selKey].t) { tr.keys[s_selKey].t = nt; s_time = nt; Var v = tr.keys[s_selKey].v; anim::sortKeys(tr);
        for (int k = 0; k < (int)tr.keys.size(); k++) if (tr.keys[k].t == nt && tr.keys[k].v == v) s_selKey = k; edited = true; preview(P, *A, s_time); } }
    if (ImGui::BeginPopup("keymenu")) {
      if (ImGui::MenuItem("Удалить ключ") && s_selKey >= 0 && s_selKey < (int)tr.keys.size()) { tr.keys.erase(tr.keys.begin() + s_selKey); s_selKey = -1; edited = true; }
      if (ImGui::MenuItem("Перейти к ключу") && s_selKey >= 0 && s_selKey < (int)tr.keys.size()) s_time = tr.keys[s_selKey].t;
      ImGui::EndPopup(); }
    ImGui::PopID();
  }
  if (s_dragging && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) { s_dragging = false; changed("Анимация: сдвиг ключа"); }
  if (A->tracks.empty()) { ImGui::SetCursorScreenPos({o.x + 10 * sc, o.y + rulerH + 8 * sc});
    ImGui::TextDisabled("Дорожек нет. Выделите объект (дверь, платформу, свет), поставьте время и нажмите «Ключ: положение» внизу.\nИли «+ Дорожка» — любое свойство любого объекта."); }
  // указатель времени
  float px = tx(s_time); float bottom = o.y + rulerH + std::max((float)A->tracks.size(), 2.f) * rowH;
  dl->AddLine({px, o.y}, {px, std::max(bottom, o.y + h - 4)}, IM_COL32(255, 90, 90, 230), 2 * sc);
  dl->AddTriangleFilled({px - 5 * sc, o.y}, {px + 5 * sc, o.y}, {px, o.y + 7 * sc}, IM_COL32(255, 90, 90, 255));
  ImGui::SetCursorScreenPos({o.x, bottom}); ImGui::Dummy({1, 1});
  ImGui::EndChild();
  if (delTrack >= 0) { A->tracks.erase(A->tracks.begin() + delTrack); s_selTrack = s_selKey = -1; store(P, L, "Анимация: удалить дорожку"); return; }
  if (edited && !s_dragging) { store(P, L, "Анимация: ключ"); return; }
  if (edited && s_dragging) P->set("animations", Var::Str(anim::serialize(L)));   // точка отмены — когда отпустят мышь

  // ---- низ: ключи для выделенного объекта, новая дорожка, выбранный ключ ----
  if (ImGui::Button("+ Дорожка")) ImGui::OpenPopup("addtrack");
  ui::tooltip("Анимировать любое свойство любого объекта");
  if (ImGui::BeginPopup("addtrack")) { ImGui::TextDisabled("Объект → свойство (ключ ставится в текущее время)"); ImGui::Separator();
    if (Node* R = anim::rootOf(P)) nodeMenu(P, L, *A, R, 0); ImGui::EndPopup(); }
  Node* tgt = sel && sel != P && !sel->freed ? sel : nullptr;
  ImGui::SameLine(); ImGui::TextDisabled("|"); ImGui::SameLine();
  if (tgt) {
    GImGuiTextHookOff++; ImGui::TextUnformatted((tgt->name + ":").c_str()); GImGuiTextHookOff--;
    auto kb = [&](const char* label, const char* prop) { if (!tgt->cls() || !tgt->cls()->findProp(prop)) return; ImGui::SameLine();
      if (ImGui::Button(label)) keyNow(P, L, *A, tgt, prop); };
    if (tgt->spatial()) { kb("Ключ: положение", "position"); kb("Ключ: поворот", "rotation"); kb("Ключ: масштаб", "scale"); }
    else if (tgt->is("Control")) { kb("Ключ: положение", "position"); kb("Ключ: размер", "size"); }
    kb("Ключ: видимость", "visible");
    if (tgt->is("Light3D")) kb("Ключ: яркость", "light_energy");
    if (tgt->is("Label")) kb("Ключ: текст", "text");
    ImGui::SameLine(); if (ImGui::Button("Другое…")) ImGui::OpenPopup("tgtprops");
    if (ImGui::BeginPopup("tgtprops")) { propMenu(P, L, *A, tgt); ImGui::EndPopup(); }
  } else ImGui::TextDisabled("Выделите объект в дереве или во вьюпорте — появятся кнопки «Ключ» для него");
  // выбранный ключ
  if (s_selTrack >= 0 && s_selTrack < (int)A->tracks.size() && s_selKey >= 0 && s_selKey < (int)A->tracks[s_selTrack].keys.size()) {
    anim::Track& tr = A->tracks[s_selTrack]; anim::Key& k = tr.keys[s_selKey]; Node* tn = anim::resolve(P, tr.path);
    const PropDef* d = tn && tn->cls() ? tn->cls()->findProp(tr.prop) : nullptr;
    ImGui::TextDisabled("Ключ"); ImGui::SameLine(); ImGui::SetNextItemWidth(80 * sc); float kt = k.t;
    bool ch = false; if (ImGui::DragFloat("##kt", &kt, .01f, 0, A->length, "%.2f с")) { k.t = clampf(kt, 0, A->length); ch = true; }
    ImGui::SameLine(); GImGuiTextHookOff++; ImGui::TextUnformatted(trackTitle(P, tr).c_str()); GImGuiTextHookOff--; ImGui::SameLine(); ImGui::SetNextItemWidth(std::min(320 * sc, ImGui::GetContentRegionAvail().x - 120 * sc));
    if (valueEditor("kv", k.v, d)) ch = true;
    ImGui::SameLine(); if (ImGui::SmallButton("Взять текущее") && tn) { k.v = tn->get(tr.prop); ch = true; }
    ui::tooltip("Записать в ключ значение, которое сейчас у объекта");
    if (ch) { Var v = k.v; float t = k.t; anim::sortKeys(tr); for (int i = 0; i < (int)tr.keys.size(); i++) if (tr.keys[i].t == t && tr.keys[i].v == v) s_selKey = i;
      store(P, L, "Анимация: ключ"); preview(P, *A, s_time); }
  } else ImGui::TextDisabled("Щёлкните ключ (ромбик), чтобы изменить его время и значение. Двойной щелчок по дорожке — новый ключ.");
}
}
