// Quanta: запись движений в реальном времени.
//  • в редакторе: выделите объекты → F9 → двигайте мышью (гизмо или перетаскиванием) → F9. Время идёт с первого движения.
//    Если в анимации уже есть другие дорожки, они проигрываются во время записи (отсчёт 3 с) — движения накладываются слоями.
//  • в игре: F9 — пишется всё, что движется (физика, персонажи, машины, скрипты), F9 — стоп, и это уже анимация сцены.
#include "recorder.h"
#include "ed.h"
#include "../scene/animation.h"
#include "i18n.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace ed {
namespace rec {
namespace {
struct Sample { float t; vec3 v; };
struct Obj {
  uint64_t id = 0;                 // узел, который пишется (в редакторе или в игре)
  std::string path;                // путь от корня анимации
  vec3 rest[3];                    // значения до записи
  std::vector<Sample> s[3];        // положение, поворот, масштаб
  float joined = 0;                // когда добавлен в запись
};
const char* const kProp[3] = {"position", "rotation", "scale"};

bool s_on = false, s_game = false, s_started = false, s_stopAsked = false;
float s_t = 0, s_countdown = 0, s_fixed = 0, s_lastMove = 0, s_lastFrame = 0;
SceneTab* s_tab = nullptr; uint64_t s_player = 0; std::string s_anim, s_scene, s_rootPath;
std::vector<Obj> s_obj;
std::map<std::pair<uint64_t, std::string>, Var> s_others;   // значения до проигрывания других дорожек
float s_smooth = .06f, s_tol = 1;

Node* byId(Node* r, uint64_t id) { Node* f = nullptr; if (r) r->walk([&](Node* n) { if (n->id == id) f = n; }); return f; }
Node* editorNode(uint64_t id) { return s_tab ? byId(s_tab->root.get(), id) : nullptr; }
Node* gameNode(uint64_t id) { if (!S.game) return nullptr; auto it = S.game->nodes.find(id); return it == S.game->nodes.end() || it->second->freed ? nullptr : it->second; }

// пишутся только свойства объекта: добавка «живой анимации» не запекается — она и при проигрывании идёт поверх ключей
void current(Node* n, vec3 out[3]) { out[0] = n->v3("position"); out[1] = n->v3("rotation"); out[2] = n->v3("scale"); }
bool differs(vec3 a, vec3 b) { return std::fabs(a.x - b.x) > 1e-4f || std::fabs(a.y - b.y) > 1e-4f || std::fabs(a.z - b.z) > 1e-4f; }
// поворот без скачков на 360° и «перевёртышей» разложения матрицы
vec3 unwrap(vec3 r, vec3 prev) {
  vec3 a = r, b{PI - r.x, r.y + PI, r.z + PI};
  for (int i = 0; i < 3; i++) { a[i] += TAU * std::round((prev[i] - a[i]) / TAU); b[i] += TAU * std::round((prev[i] - b[i]) / TAU); }
  return length(a - prev) <= length(b - prev) + 1e-5f ? a : b;
}
// сглаживание дрожи руки: гауссово среднее по времени; окно симметричное — концы остаются на месте
void smooth(std::vector<Sample>& s, float sigma) {
  if (sigma <= 0 || s.size() < 3) return;
  std::vector<Sample> out = s;
  for (size_t i = 1; i + 1 < s.size(); i++) {
    float r = std::min({sigma * 2.5f, s[i].t - s.front().t, s.back().t - s[i].t});
    vec3 sum{0, 0, 0}; float W = 0;
    for (size_t j = i + 1; j-- > 0 && s[i].t - s[j].t <= r;) { float d = (s[i].t - s[j].t) / sigma, w = std::exp(-.5f * d * d); sum += s[j].v * w; W += w; }
    for (size_t j = i + 1; j < s.size() && s[j].t - s[i].t <= r; j++) { float d = (s[j].t - s[i].t) / sigma, w = std::exp(-.5f * d * d); sum += s[j].v * w; W += w; }
    if (W > 0) out[i].v = sum / W;
  }
  s.swap(out);
}
// прореживание ключей (Рамер — Дуглас — Пекер по времени): остаются только те, без которых ошибка больше допуска
std::vector<Sample> reduce(const std::vector<Sample>& s, float tol) {
  if (s.size() <= 2) return s;
  std::vector<char> keep(s.size(), 0); keep.front() = keep.back() = 1;
  std::vector<std::pair<size_t, size_t>> stack{{0, s.size() - 1}};
  while (!stack.empty()) {
    auto [a, b] = stack.back(); stack.pop_back(); if (b - a < 2) continue;
    float worst = tol; size_t at = 0;
    for (size_t i = a + 1; i < b; i++) {
      float u = (s[i].t - s[a].t) / std::max(s[b].t - s[a].t, 1e-6f);
      float e = length(s[i].v - (s[a].v + (s[b].v - s[a].v) * u));
      if (e > worst) { worst = e; at = i; }
    }
    if (at) { keep[at] = 1; stack.push_back({a, at}); stack.push_back({at, b}); }
  }
  std::vector<Sample> r; for (size_t i = 0; i < s.size(); i++) if (keep[i]) r.push_back(s[i]);
  return r;
}
void restoreOthers() {
  for (auto& r : s_others) if (Node* n = editorNode(r.first.first)) n->set(r.first.second, r.second);
  s_others.clear();
}
void restoreRest() {
  if (s_game) return;
  for (auto& o : s_obj) if (Node* n = editorNode(o.id)) for (int i = 0; i < 3; i++) if (differs(n->v3(kProp[i]), o.rest[i])) n->set(kProp[i], Var::Vec3(o.rest[i]));
}
Obj makeObj(Node* n, const std::string& path, float t) {
  Obj o; o.id = n->id; o.path = path; o.joined = t; o.rest[0] = n->v3("position"); o.rest[1] = n->v3("rotation"); o.rest[2] = n->v3("scale");
  return o;
}
bool recordable(Node* n) { return n && n->spatial() && !n->fromInstance && !n->freed && n->type != "CollisionShape3D"; }
bool targeted(uint64_t id) { for (auto& o : s_obj) if (o.id == id) return true; return false; }

// проигрыватель и анимация, куда писать (нет — создать)
bool choosePlayer() {
  Node* root = s_tab->root.get();
  unsigned long long pid = 0; std::string name; animCurrent(pid, name);
  Node* P = byId(root, pid);
  if (!P || P->type != "AnimationPlayer") { P = nullptr; root->walk([&](Node* n) { if (!P && n->type == "AnimationPlayer" && !n->fromInstance) P = n; }); name.clear(); }
  if (!P) {
    auto n = makeNode("AnimationPlayer", i18n::tr("Запись")); std::string nm = n->name; root->uniqueName(nm); n->name = nm; P = root->add(std::move(n));
    s_tab->pending = true; s_tab->pendingLabel = "Анимация: новая";
  }
  auto L = anim::parse(P->s("animations"));
  if (!anim::find(L, name)) name = L.empty() ? "" : L[0].name;
  if (name.empty()) { anim::Anim a; a.name = i18n::tr("запись"); a.loop = true; L.push_back(a); name = a.name; P->set("animations", Var::Str(anim::serialize(L))); s_tab->pending = true; s_tab->pendingLabel = "Анимация: новая"; }
  s_player = P->id; s_anim = name; animShow(s_player, s_anim);
  return true;
}
void start() {
  SceneTab* t = tab(); if (!t || !t->root) { showToast("Сначала откройте сцену"); return; }
  s_tab = t; s_game = S.game != nullptr; s_obj.clear(); s_others.clear(); s_started = false; s_stopAsked = false; s_t = s_lastMove = s_lastFrame = 0; s_fixed = 0; s_countdown = 0;
  if (s_game && S.gameScene != t->path) { showToast("Откройте вкладку сцены, которая сейчас запущена, — туда запишется анимация"); return; }
  animStopPreview();
  if (!s_game) {
    std::vector<Node*> sel; for (Node* n : selection()) if (recordable(n)) sel.push_back(n);
    if (sel.empty()) { showToast("Выделите объект, который будете двигать, и нажмите F9"); return; }
  }
  if (!choosePlayer()) return;
  Node* P = editorNode(s_player); Node* R = anim::rootOf(P); if (!R) { showToast("У проигрывателя нет корня путей"); return; }
  s_scene = t->path; s_rootPath = R == t->root.get() ? "" : t->root->pathTo(R);
  if (!s_game) {
    for (Node* n : selection()) if (recordable(n) && n != R) s_obj.push_back(makeObj(n, R->pathTo(n), 0));
    if (s_obj.empty()) { showToast("Корень анимации не записывается — выделите объект внутри него"); return; }
    auto L = anim::parse(P->s("animations"));
    if (const anim::Anim* a = anim::find(L, s_anim)) {
      for (auto& tr : a->tracks) { Node* n = anim::resolve(P, tr.path); if (n && !targeted(n->id) && !tr.keys.empty()) s_fixed = a->length; }
    }
    if (s_fixed > 0) s_countdown = 3;
  } else {
    Node* groot = s_rootPath.empty() ? S.game->scene.get() : S.game->scene->find(s_rootPath);
    if (!groot) { showToast("В игре нет корня этой анимации"); return; }
    groot->walk([&](Node* n) { if (n == groot || !recordable(n)) return; std::string path = groot->pathTo(n); if (R->find(path)) s_obj.push_back(makeObj(n, path, 0)); });
    for (auto& o : s_obj) if (Node* n = gameNode(o.id)) { vec3 v[3]; current(n, v); for (int i = 0; i < 3; i++) { o.rest[i] = v[i]; o.s[i].push_back({0, v[i]}); } }
    s_started = true;
  }
  s_on = true;
}
void sample(Obj& o, Node* n, float t) {
  vec3 v[3]; current(n, v);
  for (int i = 0; i < 3; i++) {
    auto& s = o.s[i];
    vec3 prev = s.empty() ? o.rest[i] : s.back().v;
    if (i == 1) v[i] = unwrap(v[i], prev);
    if (s.empty()) { if (!differs(v[i], o.rest[i])) continue; s.push_back({o.joined, o.rest[i]}); }
    else if (!differs(v[i], s.back().v)) continue;
    // после паузы — ключ «стоял на месте», чтобы движение не размазалось на всю паузу
    if (s_lastFrame > s.back().t + 1e-4f && t > s_lastFrame) s.push_back({s_lastFrame, s.back().v});
    if (t > s.back().t + 1e-4f) s.push_back({t, v[i]}); else s.back().v = v[i];
    s_lastMove = t;
  }
}
void finish() {
  s_on = false;
  Node* P = editorNode(s_player);
  restoreOthers();
  if (!P) { restoreRest(); showToast("Проигрыватель анимации удалён — запись не сохранена"); return; }
  auto L = anim::parse(P->s("animations")); anim::Anim* A = nullptr; for (auto& a : L) if (a.name == s_anim) A = &a;
  if (!A) { restoreRest(); showToast("Анимация удалена — запись не сохранена"); return; }
  // длина: по последнему движению (хвост, пока тянулись к кнопке, отрезается), а при записи слоем — прежняя
  bool otherTracks = s_fixed > 0;
  float len = otherTracks ? s_fixed : std::max(s_lastMove, .1f);
  const float tol[3] = {.005f * s_tol, .5f * PI / 180 * s_tol, .005f * s_tol};
  if (s_game && A->tracks.empty()) A->loop = false;   // записанное в игре (падение, разрушение) не повторяется по кругу
  int tracks = 0, keys = 0; std::vector<uint64_t> moved;
  for (auto& o : s_obj) {
    bool any = false;
    for (int i = 0; i < 3; i++) {
      auto s = o.s[i]; if (s.size() < 2) continue;
      if (!s_game) smooth(s, s_smooth);
      if (s.back().t < len - 1e-3f && otherTracks) s.push_back({len, s.back().v});
      s = reduce(s, tol[i]);
      bool constant = true; for (auto& k : s) if (length(k.v - s.front().v) > tol[i]) constant = false;
      if (constant && !differs(s.front().v, o.rest[i])) continue;
      anim::Track* tr = nullptr; for (auto& q : A->tracks) if (q.path == o.path && q.prop == kProp[i]) tr = &q;
      if (!tr) { A->tracks.push_back({o.path, kProp[i], 1, {}}); tr = &A->tracks.back(); }
      tr->interp = 1; tr->keys.clear();
      for (auto& k : s) tr->keys.push_back({k.t, Var::Vec3(k.v)});
      tracks++; keys += (int)s.size(); any = true;
    }
    if (any) moved.push_back(o.id);
  }
  restoreRest();
  if (!tracks) { s_tab->pending = true; s_tab->pendingLabel = "Анимация: запись"; showToast("Ничего не двигалось — записывать нечего"); return; }
  A->length = len;
  P->set("animations", Var::Str(anim::serialize(L)));
  int frozen = 0;
  if (s_game) {   // чтобы анимация не спорила с физикой, записанные тела замораживаются; проигрывается сама
    for (auto& o : s_obj) if (std::find(moved.begin(), moved.end(), o.id) != moved.end()) {
      Node* R = anim::rootOf(P); Node* n = R ? R->find(o.path) : nullptr;
      if (n && n->is("RigidBody3D") && !n->b("freeze")) { n->set("freeze", Var::Bool(true)); frozen++; }
    }
    if (P->s("autoplay").empty()) P->set("autoplay", Var::Str(s_anim));
  }
  s_tab->pending = true; s_tab->pendingLabel = "Анимация: запись";
  animShow(s_player, s_anim); openPanel("###anim");
  char b[256]; snprintf(b, sizeof b, "Записано: дорожек %d, ключей %d, %.2f с", tracks, keys, len);
  std::string msg = i18n::tr(b);
  if (frozen) { snprintf(b, sizeof b, "Физические тела заморожены: %d", frozen); msg += ". " + std::string(i18n::tr(b)); }
  showToast(msg); logf("%s", msg.c_str());
}
void overlay() {
  ImDrawList* dl = ImGui::GetForegroundDrawList(); float s = ui::scale(); ImVec2 W = ImGui::GetIO().DisplaySize;
  char b[256];
  if (s_countdown > 0) snprintf(b, sizeof b, "Запись через %d…   (Esc — отмена)", (int)std::ceil(s_countdown));
  else if (!s_started) snprintf(b, sizeof b, "Двигайте объект — запись начнётся с первого движения   (F9 — стоп, Esc — отмена)");
  else if (s_fixed > 0) snprintf(b, sizeof b, "ЗАПИСЬ  %.1f из %.1f с   (F9 — стоп)", s_t, s_fixed);
  else snprintf(b, sizeof b, "ЗАПИСЬ  %.1f с   (F9 — стоп)", s_t);
  std::string txt = i18n::tr(b);
  ImVec2 ts = ImGui::CalcTextSize(txt.c_str()); ImVec2 p{(W.x - ts.x) * .5f, 78 * s};
  dl->AddRectFilled({p.x - 30 * s, p.y - 8 * s}, {p.x + ts.x + 12 * s, p.y + ts.y + 8 * s}, IM_COL32(40, 8, 10, 230), 6 * s);
  bool blink = std::fmod(S.time, 1.0) < .6 || !s_started;
  dl->AddCircleFilled({p.x - 15 * s, p.y + ts.y * .5f}, 6 * s, blink ? IM_COL32(255, 70, 70, 255) : IM_COL32(120, 40, 40, 255));
  dl->AddText(p, IM_COL32(255, 235, 235, 255), txt.c_str());
}
}  // namespace

bool active() { return s_on; }
void cancel() {
  if (!s_on) return; s_on = false;
  for (auto& t : S.tabs) if (t.get() == s_tab) { restoreOthers(); restoreRest(); s_tab->pending = true; s_tab->pendingLabel = "Анимация: запись"; }   // без изменений — точки отмены не будет
  s_others.clear(); showToast("Запись отменена");
}
void abortInEditor() { if (s_on && !s_game) cancel(); }
void stop() { if (s_on) s_stopAsked = true; }
void toggle() { if (s_on) stop(); else start(); }

void tick(float dt) {
  if (!s_on) return;
  bool tabAlive = false; for (auto& t : S.tabs) if (t.get() == s_tab) tabAlive = true;
  if (!tabAlive || tab() != s_tab || !s_tab->root || s_tab->path != s_scene) { cancel(); return; }
  if (!s_game && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) { cancel(); return; }
  if (!s_game && S.game) { cancel(); return; }           // запустили игру посреди записи
  if (s_game && !S.game) { finish(); return; }           // игру остановили — сохраняется записанное
  overlay();
  // пока перетаскивают, не заканчивать: иначе перетаскивание сдвинет объект после возврата на место
  if (s_stopAsked && (s_game || !ImGui::IsMouseDown(0))) { finish(); return; }
  Node* P = editorNode(s_player); if (!P) { finish(); return; }
  if (s_countdown > 0) { s_countdown -= dt; if (s_countdown > 0) return; s_started = true; return; }

  if (s_game) {
    if (S.game->paused) return;
    s_t += dt;
    for (auto& o : s_obj) if (Node* n = gameNode(o.id)) sample(o, n, s_t);
  } else {
    // новые выделенные объекты тоже пишутся (с этого момента)
    Node* R = anim::rootOf(P);
    for (Node* n : selection()) if (R && recordable(n) && n != R && !targeted(n->id)) {
      for (auto it = s_others.begin(); it != s_others.end();) if (it->first.first == n->id) { n->set(it->first.second, it->second); it = s_others.erase(it); } else ++it;
      s_obj.push_back(makeObj(n, R->pathTo(n), s_t)); }
    if (!s_started) {
      for (auto& o : s_obj) if (Node* n = editorNode(o.id)) if (differs(n->v3(kProp[0]), o.rest[0]) || differs(n->v3(kProp[1]), o.rest[1]) || differs(n->v3(kProp[2]), o.rest[2])) s_started = true;
      if (!s_started) return;
    }
    s_t += std::min(dt, .1f);
    if (s_fixed > 0 && s_t >= s_fixed) s_t = s_fixed;
    // остальные дорожки играют синхронно с записью
    auto L = anim::parse(P->s("animations"));
    if (const anim::Anim* a = anim::find(L, s_anim)) {
      for (auto& tr : a->tracks) { Node* n = anim::resolve(P, tr.path); if (!n || targeted(n->id) || tr.keys.empty()) continue;
        auto k = std::make_pair(n->id, tr.prop); if (!s_others.count(k)) s_others[k] = n->get(tr.prop);
        Var v = anim::sample(tr, s_t); if (v.t != Var::NIL && v != n->get(tr.prop)) n->set(tr.prop, v); }
    }
    for (auto& o : s_obj) if (Node* n = editorNode(o.id)) sample(o, n, s_t);
    if (s_fixed > 0 && s_t >= s_fixed) s_stopAsked = true;
    if (s_t > 600) s_stopAsked = true;
  }
  s_lastFrame = s_t;
}

void toolbar() {
  float sc = ui::scale();
  ImGui::PushStyleColor(ImGuiCol_Button, s_on ? ImVec4(.75f, .15f, .15f, 1) : ImVec4(.45f, .13f, .15f, 1));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.85f, .2f, .2f, 1));
  if (ImGui::Button(s_on ? "Стоп (F9)###rec" : "● Записать движения (F9)###rec")) toggle();
  ImGui::PopStyleColor(2);
  ui::tooltip(S.game ? "Записать всё, что движется в игре (физику, персонажей, машины), в анимацию"
                     : "Выделите объект, нажмите и двигайте его мышью — движения станут ключами анимации");
  if (s_on) { ImGui::SameLine(); if (ImGui::Button("Отмена##rec")) cancel(); return; }
  ImGui::SameLine(); if (ImGui::Button("Настройки записи")) ImGui::OpenPopup("recopt");
  if (ImGui::BeginPopup("recopt")) {
    ImGui::SetNextItemWidth(160 * sc); ImGui::SliderFloat("Сглаживание руки", &s_smooth, 0, .3f, "%.2f с");
    ui::tooltip("Убирает дрожь мыши; 0 — записывать как есть");
    ImGui::SetNextItemWidth(160 * sc); ImGui::SliderFloat("Прореживание ключей", &s_tol, .1f, 10, "×%.1f", ImGuiSliderFlags_Logarithmic);
    ui::tooltip("Больше — меньше ключей и проще править; меньше — точнее повторяет движение");
    ImGui::EndPopup(); }
  ImGui::SameLine(); if (ImGui::Button("+ Живая анимация")) ImGui::OpenPopup("liveadd");
  ui::tooltip("Оживить выделенный объект без ключей: парение, прыжки, желе…");
  if (ImGui::BeginPopup("liveadd")) {
    Node* n = selected(); if (n && n->type == "LiveAnimation3D") n = n->parent;
    if (!n || !n->spatial() || n == root()) ImGui::TextDisabled("Сначала выделите объект (не корень сцены)");
    else if (const PropDef* d = classdb::prop("LiveAnimation3D", "style")) {
      auto items = classdb::enumItems(*d);
      for (int i = 0; i < (int)items.size(); i++) if (ImGui::Selectable(items[i].c_str())) {
        Node* c = nullptr; for (auto& q : n->children) if (q->type == "LiveAnimation3D") c = q.get();
        if (!c) { c = addNode("LiveAnimation3D", n, false); if (c) { std::string nm = i18n::tr("Живая анимация"); n->uniqueName(nm); c->name = nm; } }
        if (c) { c->set("style", Var::Int(i)); changed("Живая анимация"); }
      }
    }
    ImGui::EndPopup(); }
}
}  // namespace rec
}  // namespace ed
