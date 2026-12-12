#include <chrono>
#include "runtime.h"
#include "lua_api.h"
#include "audio.h"
#include "../scene/particles.h"
#include "../core/util.h"
#include "../platform/app.h"
#include <GLFW/glfw3.h>
#include <sstream>
#include <algorithm>
#include <cstring>

namespace game {
Runtime* active = nullptr;

// ---------------- клавиши ----------------
static std::vector<std::pair<int, std::string>>& keyTable() {
  static std::vector<std::pair<int, std::string>> t;
  if (!t.empty()) return t;
  for (int c = 'A'; c <= 'Z'; c++) t.push_back({c, std::string(1, (char)c)});
  for (int c = '0'; c <= '9'; c++) t.push_back({c, std::string(1, (char)c)});
  t.insert(t.end(), {{GLFW_KEY_SPACE, "Space"}, {GLFW_KEY_ENTER, "Enter"}, {GLFW_KEY_ESCAPE, "Escape"}, {GLFW_KEY_TAB, "Tab"}, {GLFW_KEY_BACKSPACE, "Backspace"},
    {GLFW_KEY_LEFT, "Left"}, {GLFW_KEY_RIGHT, "Right"}, {GLFW_KEY_UP, "Up"}, {GLFW_KEY_DOWN, "Down"}, {GLFW_KEY_LEFT_SHIFT, "Shift"}, {GLFW_KEY_LEFT_CONTROL, "Ctrl"},
    {GLFW_KEY_LEFT_ALT, "Alt"}, {GLFW_KEY_RIGHT_SHIFT, "RShift"}, {GLFW_KEY_RIGHT_CONTROL, "RCtrl"}, {GLFW_KEY_RIGHT_ALT, "RAlt"}, {GLFW_KEY_INSERT, "Insert"},
    {GLFW_KEY_DELETE, "Delete"}, {GLFW_KEY_HOME, "Home"}, {GLFW_KEY_END, "End"}, {GLFW_KEY_PAGE_UP, "PageUp"}, {GLFW_KEY_PAGE_DOWN, "PageDown"},
    {GLFW_KEY_CAPS_LOCK, "CapsLock"}, {GLFW_KEY_MINUS, "Minus"}, {GLFW_KEY_EQUAL, "Equal"}, {GLFW_KEY_COMMA, "Comma"}, {GLFW_KEY_PERIOD, "Period"},
    {GLFW_KEY_SLASH, "Slash"}, {GLFW_KEY_SEMICOLON, "Semicolon"}, {GLFW_KEY_APOSTROPHE, "Apostrophe"}, {GLFW_KEY_LEFT_BRACKET, "BracketLeft"},
    {GLFW_KEY_RIGHT_BRACKET, "BracketRight"}, {GLFW_KEY_BACKSLASH, "Backslash"}, {GLFW_KEY_GRAVE_ACCENT, "QuoteLeft"}, {GLFW_KEY_KP_ENTER, "KpEnter"}});
  for (int i = 0; i < 12; i++) t.push_back({GLFW_KEY_F1 + i, "F" + std::to_string(i + 1)});
  for (int i = 0; i < 10; i++) t.push_back({GLFW_KEY_KP_0 + i, "Kp" + std::to_string(i)});
  const char* mb[] = {"Mouse Left", "Mouse Right", "Mouse Middle", "Mouse 4", "Mouse 5"}; for (int i = 0; i < 5; i++) t.push_back({600 + i, mb[i]});
  const char* pb[] = {"Pad A", "Pad B", "Pad X", "Pad Y", "Pad LB", "Pad RB", "Pad Back", "Pad Start", "Pad Guide", "Pad LStick", "Pad RStick", "Pad Up", "Pad Right", "Pad Down", "Pad Left"};
  for (int i = 0; i < 15; i++) t.push_back({700 + i, pb[i]});
  const char* ax[] = {"Pad LX-", "Pad LX+", "Pad LY-", "Pad LY+", "Pad RX-", "Pad RX+", "Pad RY-", "Pad RY+", "Pad LT", "Pad LT+", "Pad RT", "Pad RT+"};
  for (int i = 0; i < 12; i++) if (i != 9 && i != 11) t.push_back({800 + i, ax[i]});
  return t;
}
std::string keyName(int c) { for (auto& k : keyTable()) if (k.first == c) return k.second; return "Key" + std::to_string(c); }
int keyCode(const std::string& n) {
  for (auto& k : keyTable()) if (k.second == n) return k.first;
  if (n.size() == 1) { char c = (char)toupper((unsigned char)n[0]); for (auto& k : keyTable()) if (k.second.size() == 1 && k.second[0] == c) return k.first; }
  std::string l = n; for (auto& c : l) c = (char)tolower((unsigned char)c);
  for (auto& k : keyTable()) { std::string x = k.second; for (auto& c : x) c = (char)tolower((unsigned char)c); if (x == l) return k.first; }
  if (l == "escape" || l == "esc") return GLFW_KEY_ESCAPE; if (l == "return") return GLFW_KEY_ENTER; if (l == "control") return GLFW_KEY_LEFT_CONTROL;
  return -1;
}
std::vector<std::string> allKeyNames() { std::vector<std::string> r; for (auto& k : keyTable()) r.push_back(k.second); return r; }

// ---------------- настройки проекта ----------------
void defaultActions(Settings& s) {
  s.actions = {{"ui_accept", {"Enter", "KpEnter", "Space", "Pad A"}}, {"ui_cancel", {"Escape", "Pad B"}},
    {"ui_left", {"Left", "Pad Left", "Pad LX-"}}, {"ui_right", {"Right", "Pad Right", "Pad LX+"}}, {"ui_up", {"Up", "Pad Up", "Pad LY-"}}, {"ui_down", {"Down", "Pad Down", "Pad LY+"}},
    {"move_left", {"A", "Left", "Pad LX-"}}, {"move_right", {"D", "Right", "Pad LX+"}}, {"move_forward", {"W", "Up", "Pad LY-"}}, {"move_back", {"S", "Down", "Pad LY+"}},
    {"jump", {"Space", "Pad A"}}, {"sprint", {"Shift", "Pad LB"}}, {"interact", {"E", "Pad X"}}, {"fire", {"Mouse Left", "Pad RT"}}};
}
static std::vector<std::string> strList(const std::string& v) { std::vector<std::string> r; size_t i = 0; while ((i = v.find('"', i)) != std::string::npos) { size_t e = v.find('"', i + 1); if (e == std::string::npos) break; r.push_back(v.substr(i + 1, e - i - 1)); i = e + 1; } return r; }
bool loadSettings(const std::string& dir, Settings& s) {
  s = Settings(); defaultActions(s);
  std::string t; if (!fs::readText(fs::join(dir, "project.quanta"), t)) return false;
  std::stringstream ss(t); std::string line, sec; bool inputSeen = false;
  while (std::getline(ss, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back(); if (line.empty() || line[0] == ';') continue;
    if (line[0] == '[') { sec = line.substr(1, line.find(']') - 1); if (sec == "input" && !inputSeen) { inputSeen = true; s.actions.clear(); } continue; }
    size_t eq = line.find('='); if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq), v = line.substr(eq + 1); while (!k.empty() && k.back() == ' ') k.pop_back(); while (!v.empty() && v[0] == ' ') v.erase(0, 1);
    Var x = Var::parse(v);
    if (sec == "application") { if (k == "config/name") s.name = x.s; else if (k == "run/main_scene") s.mainScene = x.s; else if (k == "config/description") s.description = x.s; }
    else if (sec == "display") { if (k == "window/width") s.width = (int)x.num(); else if (k == "window/height") s.height = (int)x.num(); else if (k == "window/fullscreen") s.fullscreen = x.truthy();
      // window/vsync (0.7) не читается: 0.7 записывал true во все проекты, а теперь по умолчанию кадры без ограничения
      else if (k == "window/frame_limit") s.frameLimit = std::min(std::max((int)x.num(), -2), 1000);
      else if (k == "window/frame_pacing") s.framePacing = x.truthy(); else if (k == "debug/frame_stats") s.frameStats = x.truthy();
      else if (k == "debug/poly_counter") s.polyCounter = x.truthy(); }
    else if (sec == "physics") { if (k == "gravity") s.gravity = (float)x.num(); else if (k == "interpolation") s.physInterp = x.truthy(); }
    else if (sec == "rendering") { if (k == "clear_color") s.clearColor = x.v; else if (k == "render_scale") s.renderScale = std::min(std::max((float)x.num(), .25f), 2.f); else if (k == "quality") s.quality = std::min(std::max((int)x.num(), 0), 5);
      else if (k == "dynamic_resolution") s.dynamicRes = x.truthy(); else if (k == "target_fps") s.targetFps = std::min(std::max((int)x.num(), 20), 360); else if (k == "min_render_scale") s.minScale = std::min(std::max((float)x.num(), .25f), 1.f); }
    else if (sec == "input") s.actions.push_back({k, strList(v)});
    else if (sec == "autoload") s.autoload.push_back({k, x.s});
  }
  if (s.width < 64) s.width = 1152; if (s.height < 64) s.height = 648;
  return true;
}
bool saveSettings(const std::string& dir, const Settings& s) {
  std::string o = "; Проект Quanta Engine\n\n[application]\nconfig/name = " + Var::Str(s.name).text() + "\n";
  if (!s.description.empty()) o += "config/description = " + Var::Str(s.description).text() + "\n";
  o += "run/main_scene = " + Var::Str(s.mainScene).text() + "\n\n[display]\nwindow/width = " + std::to_string(s.width) + "\nwindow/height = " + std::to_string(s.height) +
       "\nwindow/fullscreen = " + (s.fullscreen ? "true" : "false") +
       "\n; частота кадров: 0 — без ограничения, -1 — вертикальная синхронизация, -2 — синхронизация и на 3 ниже частоты монитора (G-Sync/FreeSync), N — не больше N кадров в секунду\nwindow/frame_limit = " + std::to_string(s.frameLimit) +
       (s.framePacing ? std::string() : "\nwindow/frame_pacing = false") + (s.frameStats ? "\ndebug/frame_stats = true" : std::string()) + "\ndebug/poly_counter = " + (s.polyCounter ? "true" : "false") +
       "\n\n[physics]\ngravity = " + Var::Float(s.gravity).text() + "\ninterpolation = " + (s.physInterp ? "true" : "false") +
       "\n\n[rendering]\nclear_color = " + Var::Color(s.clearColor).text() + "\nrender_scale = " + Var::Float(s.renderScale).text() + "\nquality = " + std::to_string(s.quality) +
       (s.dynamicRes ? "\ndynamic_resolution = true\ntarget_fps = " + std::to_string(s.targetFps) + "\nmin_render_scale = " + Var::Float(s.minScale).text() : std::string()) + "\n\n[input]\n";
  for (auto& a : s.actions) { o += a.first + " = ["; for (size_t i = 0; i < a.second.size(); i++) o += (i ? ", " : "") + Var::Str(a.second[i]).text(); o += "]\n"; }
  if (!s.autoload.empty()) { o += "\n[autoload]\n"; for (auto& a : s.autoload) o += a.first + " = " + Var::Str(a.second).text() + "\n"; }
  return fs::writeText(fs::join(dir, "project.quanta"), o);
}

// ---------------- интерфейс поверх игры ----------------
namespace hud {
ImFont* font = nullptr;
static uint64_t s_armed = 0, s_hover = 0;
static ImU32 col(vec4 c, vec4 m) { return ImGui::ColorConvertFloat4ToU32({c.x * m.x, c.y * m.y, c.z * m.z, c.w * m.w}); }
Rect rectOf(const Node* c, ImVec2 origin, ImVec2 size, float s) {
  if (c->i("anchor") == 9) return {origin, {origin.x + size.x, origin.y + size.y}};   // во весь родительский прямоугольник
  int an = clampi(c->i("anchor"), 0, 8); float ax = (an % 3) * .5f, ay = (an / 3) * .5f; vec4 p = c->get("position").v, z = c->get("size").v;
  ImVec2 a{origin.x + size.x * ax + (p.x - z.x * ax) * s, origin.y + size.y * ay + (p.y - z.y * ay) * s};
  return {a, {a.x + z.x * s, a.y + z.y * s}};
}
static void text(ImDrawList* dl, ImFont* f, float sz, ImVec2 p, ImU32 c, const std::string& t, bool outline, float s) {
  if (outline) { ImU32 oc = IM_COL32(0, 0, 0, (int)(((c >> 24) & 255) * .8f)); float o = std::max(1.f, sz * .06f);
    for (int i = 0; i < 8; i++) { float a = i * TAU / 8; dl->AddText(f, sz, {p.x + std::cos(a) * o, p.y + std::sin(a) * o}, oc, t.c_str()); } }
  dl->AddText(f, sz, p, c, t.c_str()); (void)s;
}
static void drawNode(ImDrawList* dl, Node* n, ImVec2 origin, ImVec2 size, float s, vec4 mod, bool interactive, const std::function<void(Node*, const char*)>& emit,
                     ImVec2 mouse, bool down, bool released) {
  if (n->freed) return;
  ImVec2 o = origin, z = size;
  if (n->is("Control")) {
    if (!n->b("visible")) return;
    vec4 m = n->c("modulate"); mod = {mod.x * m.x, mod.y * m.y, mod.z * m.z, mod.w * m.w};
    Rect r = rectOf(n, origin, size, s); o = r.a; z = {r.b.x - r.a.x, r.b.y - r.a.y};
    ImFont* f = font ? font : ImGui::GetFont();
    if (n->type == "ColorRect") dl->AddRectFilled(r.a, r.b, col(n->c("color"), mod));
    else if (n->type == "TextureRect") {
      std::string tp = n->s("texture"); uint32_t tx = tp.empty() ? 0 : world::texture(tp, false);
      if (tx) { ImVec2 a = r.a, b = r.b; int sm = n->i("stretch_mode"); int tw = 0, th = 0; world::textureSize(tp, tw, th);
        if (sm > 0 && tw > 0 && th > 0) { float bw = r.b.x - r.a.x, bh = r.b.y - r.a.y; float k = sm == 1 ? std::min(bw / tw, bh / th) : s; float w = tw * k, h = th * k;
          a = {(r.a.x + r.b.x - w) * .5f, (r.a.y + r.b.y - h) * .5f}; b = {a.x + w, a.y + h}; }
        ImVec2 u0{0, 0}, u1{1, 1}; if (n->b("flip_h")) std::swap(u0.x, u1.x);
        dl->AddImage((ImTextureID)(uint64_t)tx, a, b, u0, u1, col({1, 1, 1, 1}, mod)); }
      else if (!interactive) dl->AddRect(r.a, r.b, col({1, 1, 1, .3f}, mod));
    }
    else if (n->type == "Label") {
      float fs = n->f("font_size") * s; std::string t = n->s("text"); int al = n->i("horizontal_alignment"); std::stringstream ss(t); std::string line; float y = r.a.y;
      while (std::getline(ss, line)) { ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, line.c_str()); float x = al == 0 ? r.a.x : al == 1 ? (r.a.x + r.b.x - ts.x) * .5f : r.b.x - ts.x;
        text(dl, f, fs, {x, y}, col(n->c("font_color"), mod), line, n->b("outline"), s); y += fs * 1.15f; }
    } else if (n->type == "Button") {
      bool hov = interactive && mouse.x >= r.a.x && mouse.y >= r.a.y && mouse.x < r.b.x && mouse.y < r.b.y;
      if (interactive) {
        if (hov && s_hover != n->id) { s_hover = n->id; emit(n, "mouse_entered"); } else if (!hov && s_hover == n->id) { s_hover = 0; emit(n, "mouse_exited"); }
        if (hov && down && !s_armed) s_armed = n->id;
        if (released && s_armed == n->id) { s_armed = 0; if (hov) emit(n, "pressed"); }
      }
      bool pr = s_armed == n->id && hov; vec4 bg = pr ? vec4(.12f, .14f, .17f, .95f) : hov ? vec4(.27f, .3f, .36f, .95f) : vec4(.19f, .21f, .25f, .92f);
      dl->AddRectFilled(r.a, r.b, col(bg, mod), 4 * s); dl->AddRect(r.a, r.b, col(hov ? vec4(.44f, .73f, .98f, 1) : vec4(.35f, .38f, .44f, 1), mod), 4 * s, 0, std::max(1.f, s));
      float fs = n->f("font_size") * s; std::string t = n->s("text"); ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, t.c_str());
      dl->AddText(f, fs, {(r.a.x + r.b.x - ts.x) * .5f, (r.a.y + r.b.y - ts.y) * .5f}, col({.9f, .91f, .93f, 1}, mod), t.c_str());
    } else if (n->type == "ProgressBar") {
      float mx = n->f("max_value"), v = n->f("value"), k = mx != 0 ? clampf(v / mx, 0, 1) : 0;
      dl->AddRectFilled(r.a, r.b, col({.1f, .11f, .13f, .85f}, mod), 3 * s);
      if (k > 0) dl->AddRectFilled(r.a, {r.a.x + (r.b.x - r.a.x) * k, r.b.y}, col(n->c("fill_color"), mod), 3 * s);
      if (n->b("show_percentage")) { char b[16]; snprintf(b, sizeof b, "%d%%", (int)std::lround(k * 100)); float fs = std::min((r.b.y - r.a.y) * .8f, 18 * s); ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, b);
        text(dl, f, fs, {(r.a.x + r.b.x - ts.x) * .5f, (r.a.y + r.b.y - ts.y) * .5f}, col({1, 1, 1, 1}, mod), b, true, s); }
    }
  } else if (n->spatial() && !n->b("visible")) return;
  for (size_t i = 0; i < n->children.size(); i++) drawNode(dl, n->children[i].get(), o, z, s, mod, interactive, emit, mouse, down, released);
}
void draw(ImDrawList* dl, Node* root, ImVec2 origin, ImVec2 size, float s, bool interactive, const std::function<void(Node*, const char*)>& emit, ImVec2 mouse, bool down, bool released) {
  if (!root) return; drawNode(dl, root, origin, size, s, {1, 1, 1, 1}, interactive, emit, mouse, down, released);
  if (released) s_armed = 0;
}
}

// ---------------- запуск ----------------
Runtime::Runtime() {
  lapi::open(this); active = this;
  world.emit = [this](Node* who, const char* sig, Node* other) { emitSignal(who, sig, other); };
}
Runtime::~Runtime() { stop(); }
void Runtime::updateRay(Node* n) {
  RayRes& r = rays[n->id]; r = RayRes(); if (!n->b("enabled")) return;
  mat4 G = n->global(); vec3 t = n->v3("target_position"); vec3 from = G.pos(), to = from + G.col(0) * t.x + G.col(1) * t.y + G.col(2) * t.z;
  std::vector<uint64_t> ex; if (n->b("exclude_parent") && n->parent) ex.push_back(n->parent->id);
  phys::Hit h; if (world.raycast(from, to, h, ex)) { r.hit = true; r.pos = h.pos; r.normal = h.normal; r.collider = h.collider ? h.collider->id : 0; }
}
void Runtime::stop() {
  if (weLocked) { app::setCursorLocked(false); weLocked = false; }
  audio::stopAll(this);
  if (!L) return;
  lapi::close(this);
  scene.reset(); orphans.clear(); autoloads.clear(); nodes.clear(); world.clear();   // в мире физики не должно остаться указателей на удалённые узлы
  if (active == this) active = nullptr;
}
void Runtime::registerNode(Node* n) { n->walk([&](Node* q) { nodes[q->id] = q; }); }
void Runtime::forget(Node* n) {
  n->walk([&](Node* q) { nodes.erase(q->id); lapi::forget(this, q); timers.erase(q->id); noProcess.erase(q->id); noPhysics.erase(q->id); });
}
void Runtime::error(const std::string& full) {
  std::string first = full.substr(0, full.find('\n')); ScriptError e; e.msg = first; e.time = time;
  size_t p = first.find("res://");
  if (p != std::string::npos) { size_t c = first.find(':', p + 6); if (c != std::string::npos) { e.file = first.substr(p, c - p); e.line = atoi(first.c_str() + c + 1);
      size_t m = first.find(": ", c + 1); if (m != std::string::npos) e.msg = first.substr(m + 2); } }
  errorsTotal++;
  for (auto& x : errors) if (x.file == e.file && x.line == e.line && x.msg == e.msg) { x.count++; x.time = time; return; }
  errors.push_back(e); if (errors.size() > 200) errors.erase(errors.begin());
  logMsg(LogLevel::Error, full);
}
bool Runtime::keyDown(int c) const { return c >= 0 && c < 1024 && key[c]; }
bool Runtime::actionPressed(const std::string& a, float* strength) const {
  float st = 0;
  for (auto& ac : cfg.actions) if (ac.first == a) for (auto& k : ac.second) { int c = keyCode(k); if (c < 0) continue;
      if (c >= 800 && c < 812) { int ai = (c - 800) / 2; float v = ai < 4 ? axis[ai] * ((c - 800) % 2 ? 1.f : -1.f) : axis[ai]; if (c == 808 || c == 810) v = axis[(c - 800) / 2 + 0];
        if (v > .2f) st = std::max(st, clampf((v - .2f) / .8f, 0, 1)); }
      else if (keyDown(c)) st = 1; }
  if (strength) *strength = st; return st > 0;
}
bool Runtime::actionJust(const std::string& a, bool pressed) const {
  for (auto& ac : cfg.actions) if (ac.first == a) for (auto& k : ac.second) { int c = keyCode(k); if (c < 0 || c >= 1024) continue;
      if (inPhysics ? (pressed ? physJustP[c] : physJustR[c]) : pressed ? (key[c] && !prevKey[c]) : (!key[c] && prevKey[c])) return true; }
  return false;
}
Node* Runtime::currentCamera() { return frame.camera; }
void Runtime::emitSignal(Node* n, const std::string& sig, Node* arg) { if (L) lapi::emit(this, n, sig, arg); }
Node* Runtime::addChild(Node* parent, Node* child) {
  for (auto it = orphans.begin(); it != orphans.end(); ++it) if (it->get() == child) {
    auto u = std::move(*it); orphans.erase(it); parent->add(std::move(u)); if (parent->inTree) enterTree(child); return child; }
  error("add_child: объект " + child->name + " нельзя добавить (он уже в дереве?)"); return nullptr;
}
void Runtime::enterTree(Node* top) {
  std::vector<Node*> order; top->walk([&](Node* q) { if (!q->freed) order.push_back(q); });
  for (Node* q : order) { q->inTree = true; nodes[q->id] = q; }
  for (Node* q : order) lapi::attach(this, q);
  for (Node* q : order) lapi::connectScene(this, q);
  for (Node* q : order) { lapi::call(this, q, "_enter_tree"); emitSignal(q, "tree_entered"); }
  std::vector<uint64_t> post; std::function<void(Node*)> rec = [&](Node* q) { for (auto& c : q->children) rec(c.get()); post.push_back(q->id); }; rec(top);
  for (uint64_t id : post) { auto it = nodes.find(id); if (it == nodes.end()) continue; Node* q = it->second; if (q->freed || q->ready) continue; q->ready = true;
    if (q->type == "Timer" && q->b("autostart")) timers[q->id] = {q->f("wait_time"), true};
    if ((q->type == "AudioStreamPlayer" || q->type == "AudioStreamPlayer3D") && q->b("autoplay")) audio::play(this, q);
    lapi::call(this, q, "_ready"); emitSignal(q, "ready"); }
}
void Runtime::queueFree(Node* n) { if (std::find(pendingFree.begin(), pendingFree.end(), n->id) == pendingFree.end()) pendingFree.push_back(n->id); }
void Runtime::flushFree() {
  for (int guard = 0; guard < 8 && !pendingFree.empty(); guard++) {
    std::vector<uint64_t> list; list.swap(pendingFree);
    for (uint64_t id : list) {
      auto it = nodes.find(id); if (it == nodes.end()) continue; Node* n = it->second;
      std::vector<Node*> sub; n->walk([&](Node* q) { sub.push_back(q); });
      for (Node* q : sub) if (q->inTree) { emitSignal(q, "tree_exiting"); lapi::call(this, q, "_exit_tree"); }
      forget(n); n->walk([](Node* q) { q->freed = true; q->inTree = false; });
      world.forgetFreed();   // до уничтожения узлов: иначе до следующего шага физики лучи и move_and_slide (из _input, _process) читали бы удалённое
      if (n == scene.get()) { scene.reset(); continue; }
      if (n->parent) { n->detach(); continue; }
      for (auto o = orphans.begin(); o != orphans.end(); ++o) if (o->get() == n) { orphans.erase(o); break; }
    }
  }
}
void Runtime::changeScene(const std::string& path) { changeTo = path; }
bool Runtime::start(std::unique_ptr<Node> root, const std::string& path) {
  world.clear(); scene = std::move(root); scenePath = path; world.gravity = {0, -cfg.gravity, 0};
  if (!scene) return false;
  if (autoloads.empty()) for (auto& a : cfg.autoload) {
    auto n = makeNode("Node", a.first); n->script = a.second; Node* raw = n.get(); autoloads.push_back(std::move(n)); registerNode(raw); raw->inTree = true;
    lapi::attach(this, raw); lapi::setGlobal(this, a.first, raw); }
  registerNode(scene.get());
  for (auto& a : autoloads) if (!a->ready) { a->ready = true; lapi::call(this, a.get(), "_ready"); }
  enterTree(scene.get());
  started = true; return true;
}

void Runtime::update(const FrameIn& f) {
  // время кадра — всегда настоящее (секунды), а не «один кадр»: скорость игры не зависит от частоты кадров
  auto updStart = std::chrono::steady_clock::now();
  double clockNow = app::time();
  float frameDt = f.dt >= 0 ? f.dt : clockPrev < 0 ? 0.f : (float)(clockNow - clockPrev); clockPrev = clockNow;
  float dt = std::min(frameDt, .1f) * timeScale;
  vpPos = f.pos; vpSize = f.size; focused = f.focused;
  memcpy(prevKey, key, sizeof key); events.clear();
  // ввод: только когда окно игры в фокусе
  bool act = focused;
  if (embedded && act && weLocked && app::in.pressed(GLFW_KEY_ESCAPE)) { app::setCursorLocked(false); weLocked = false; escReleased = true; }
  // короткое нажатие (нажали и отпустили за один кадр) считается нажатым на этот кадр
  for (int k = 0; k < 512; k++) key[k] = act && (app::in.key[k] || app::in.hit[k]);
  for (int b = 0; b < 8; b++) key[600 + b] = act && (app::in.mb[b] || app::in.mhit[b]) && (f.hovered || weLocked);
  for (int b = 0; b < 15; b++) key[700 + b] = act && app::in.pad && app::in.pb[b];
  float ax[6] = {app::in.lx, app::in.ly, app::in.rx, app::in.ry, app::in.lt, app::in.rt};
  for (int i = 0; i < 6; i++) axis[i] = act && app::in.pad ? ax[i] : 0;
  for (int i = 0; i < 4; i++) { key[800 + i * 2] = axis[i] < -.5f; key[800 + i * 2 + 1] = axis[i] > .5f; }
  key[808] = axis[4] > .5f; key[810] = axis[5] > .5f;
  vec2 m{(float)app::in.mx - vpPos.x, (float)app::in.my - vpPos.y};
  motion = act ? vec2{(float)app::in.dx, (float)app::in.dy} : vec2{0, 0}; mouse = m; wheel = act && f.hovered ? (float)app::in.wheel : 0;
  // захват мыши
  bool wantLock = act && mouseMode == 2 && !app::hidden;
  if (escReleased && act && f.hovered && app::in.mpressed(0)) escReleased = false;
  if (wantLock && !weLocked && !escReleased) { app::setCursorLocked(true); weLocked = true; }
  if ((!wantLock || !act) && weLocked) { app::setCursorLocked(false); weLocked = false; }
  if (!weLocked && mouseMode == 2) motion = {0, 0};
  for (int k = 0; k < 1024; k++) if (key[k] != prevKey[k]) { if (key[k]) physJustP[k] = true; else physJustR[k] = true; }
  for (int k = 0; k < 1024; k++) if (key[k] != prevKey[k] && (k < 512 || (k >= 600 && k < 608))) { InputEvent e; e.type = k < 512 ? 0 : 1; e.code = k; e.pressed = key[k]; e.pos = mouse; events.push_back(e); }
  if (motion.x != 0 || motion.y != 0) { InputEvent e; e.type = 2; e.pos = mouse; e.rel = motion; events.push_back(e); }
  if (wheel != 0) { InputEvent e; e.type = 3; e.code = wheel > 0 ? 1 : -1; e.pressed = true; e.pos = mouse; events.push_back(e); }

  if (scene && !paused) {
    auto snapshot = [&]() { std::vector<uint64_t> ids; for (auto& a : autoloads) ids.push_back(a->id); scene->walk([&](Node* q) { if (!q->freed && q->luaEnv >= 0) ids.push_back(q->id); }); return ids; };
    auto each = [&](const std::vector<uint64_t>& ids, const std::function<void(Node*)>& fn) { for (uint64_t id : ids) { auto it = nodes.find(id); if (it != nodes.end() && !it->second->freed && it->second->inTree) fn(it->second); } };
    if (!events.empty()) { auto ids = snapshot(); std::reverse(ids.begin(), ids.end());
      for (auto& e : events) each(ids, [&](Node* n) { lapi::callInput(this, n, e); }); }
    physAcc += dt; int steps = 0; const float h = 1 / 60.f; double tS = 0, tP = 0;
    // бюджет физики: шагов за кадр — сколько помещается в PHYS_BUDGET_MS по замеру среднего шага (не больше 6).
    // Раньше всегда до 6: если шаг дорогой (тысячи тел, тяжёлые скрипты), долгий кадр требовал ещё больше шагов, тот кадр
    // становился ещё дольше — «спираль»: 6 шагов по 40 мс = 4 к/с, а процессор занят одним потоком (~20% общей загрузки),
    // видеокарта простаивает. Теперь кадр короткий, видеокарта получает больше кадров, а физика, которая не успевает
    // за настоящим временем, просто идёт медленнее (как в Unity — «Maximum Allowed Timestep»)
    const float PHYS_BUDGET_MS = 25.f;
    maxSteps = msStep > 0 ? clampi((int)(PHYS_BUDGET_MS / msStep), 1, 6) : 6;
    while (physAcc >= h && steps < maxSteps) {
      auto tStep = std::chrono::steady_clock::now();
      physAcc -= h; steps++; if (cfg.physInterp) interpBefore(); world.sync(scene.get()); stepDt = h; inPhysics = true;
      auto t0 = std::chrono::steady_clock::now();
      auto ids = snapshot(); each(ids, [&](Node* n) { if (!noPhysics.count(n->id)) lapi::callDt(this, n, "_physics_process", h); });
      auto t1 = std::chrono::steady_clock::now();
      inPhysics = false; memset(physJustP, 0, sizeof physJustP); memset(physJustR, 0, sizeof physJustR);
      world.sync(scene.get()); world.step(h); physFrames++;
      scene->walk([&](Node* q) { if (q->type == "RayCast3D" && !q->freed) updateRay(q); });
      if (cfg.physInterp) interpAfter();
      auto t2 = std::chrono::steady_clock::now();
      tS += std::chrono::duration<double, std::milli>(t1 - t0).count(); tP += std::chrono::duration<double, std::milli>(t2 - t1).count();
      float one = (float)std::chrono::duration<double, std::milli>(t2 - tStep).count();   // шаг целиком: сборка тел, _physics_process, шаг, лучи
      msStep = msStep > 0 ? msStep * .8f + one * .2f : one;
    }
    // не успели — лишнее время выбрасывается (дробная часть шага остаётся: сглаживание не дёргается)
    if (physAcc >= h) { physLost += physAcc - std::fmod(physAcc, h); physAcc = std::fmod(physAcc, h); }
    lastSteps = steps;
    auto t3 = std::chrono::steady_clock::now();
    stepDt = dt; auto ids = snapshot(); each(ids, [&](Node* n) { if (!noProcess.count(n->id)) lapi::callDt(this, n, "_process", dt); });
    tS += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t3).count();
    msScripts = msScripts * .9f + (float)tS * .1f; msPhysics = msPhysics * .9f + (float)tP * .1f;
    for (auto& t : timers) { if (!t.second.running) continue; auto it = nodes.find(t.first); if (it == nodes.end()) continue; Node* n = it->second;
      t.second.left -= dt; if (t.second.left <= 0) { if (n->b("one_shot")) t.second.running = false; else { t.second.left += n->f("wait_time"); if (t.second.left <= 0) t.second.left = n->f("wait_time"); }
        emitSignal(n, "timeout"); } }
    time += dt; lapi::tick(this);
    particles::step(scene.get(), dt);
  }
  if (paused != wasPaused) { audio::setPaused(this, paused); wasPaused = paused; }
  audio::update(this, inverse(cam.view));
  frames++; if (frameDt > 0) fps = fps <= 0 ? 1 / frameDt : fps * .95f + (1 / frameDt) * .05f;
  // скорость физики относительно настоящего времени за последнюю секунду (меньше 1 — процессор не успевает за физикой)
  speedReal += dt; if (speedReal >= 1) { physSpeed = clampf(1 - physLost / (float)speedReal, 0, 1); physLost = 0; speedReal = 0; }
  msUpdate = msUpdate * .9f + (float)std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - updStart).count() * .1f;
  if (!paused && !app::hidden) perfHint();
  flushFree();
  if (!changeTo.empty() || reload) {
    std::string p = reload ? scenePath : changeTo; changeTo.clear(); reload = false; std::string err;
    auto ns = loadSceneFile(project::abs(p), &err);
    if (!ns) error("change_scene_to_file: не загружена сцена " + p + " " + err);
    else { if (scene) { std::vector<Node*> sub; scene->walk([&](Node* q) { sub.push_back(q); }); for (Node* q : sub) lapi::call(this, q, "_exit_tree"); forget(scene.get()); scene.reset(); }
      waiting.clear(); timers.clear(); world.clear(); scene = std::move(ns); scenePath = p; registerNode(scene.get()); enterTree(scene.get()); }
  }
}
// ---------------- что ограничивает кадр ----------------
// Кадр на процессоре: обновление игры (скрипты, физика) и запись команд рендера идут в основном потоке. Пока он занят,
// видеокарта ждёт, а в диспетчере задач процессор загружен слабо (один поток из многих) — так выглядят «4 к/с при 20% ЦП и 7% GPU»
std::string Runtime::perfLine() const {
  float fm = std::max(gpu::frameMs(), 1e-3f), cpu = gpu::cpuMs(), g = gpu::gpuMs();
  const char* lim = g >= cpu * .9f ? "видеокарта" : msUpdate > msRender ? (msPhysics >= msScripts ? "процессор: физика" : "процессор: скрипты") : "процессор: рендер (запись команд)";
  char b[384], th[48] = "";
  if (world.lastLanes > 1) snprintf(th, sizeof th, ", потоков %d", world.lastLanes);
  snprintf(b, sizeof b, "Кадр %.1f мс: скрипты %.1f, физика %.1f (%d из %d шаг. по %.1f мс%s), рендер %.1f, GPU %.1f — упор: %s%s",
           fm, msScripts, msPhysics, lastSteps, maxSteps, msStep, th, msRender, g, lim,
           physSpeed < .97f ? (physSpeed < .5f ? "; физика замедлена (не успевает)" : "; физика чуть замедлена") : "");
  return b;
}
void Runtime::perfHint() {
  double now = app::time(); float fm = gpu::frameMs(); bool slow = fm > 1000.f / 20 && gpu::gpuMs() < fm * .5f;   // меньше 20 к/с, видеокарта свободна больше половины кадра
  if (!slow) { slowSince = -1; return; }
  if (slowSince < 0) slowSince = now;
  if (now - slowSince < 3 || now - hintAt < 30) return;
  hintAt = now;
  logw("Мало кадров (%.0f к/с), а видеокарта почти свободна: кадр упирается в основной поток процессора. %s", 1000.f / fm, perfLine().c_str());
}
// ---------------- сглаживание физики ----------------
// Физика — 60 шагов в секунду, а кадров может быть сколько угодно (без ограничения — сотни). Без сглаживания тела, персонаж и камера
// стояли бы на месте несколько кадров подряд и прыгали на следующем шаге. Поэтому рисуется промежуточное положение между двумя
// последними шагами (как physics interpolation в Godot и Unity): отставание — не больше шага (16,7 мс), зато движение плавное
void Runtime::interpBefore() {
  interpPre.clear(); interpSkip.clear(); interpTick = true; if (!scene) return;
  scene->walk([&](Node* q) { if (!q->freed && q->spatial()) interpPre.push_back({q->id, q->tver, q->local()}); });
}
void Runtime::interpAfter() {
  for (auto& p : interpPre) {
    auto it = nodes.find(p.id); if (it == nodes.end() || it->second->freed) { interp.erase(p.id); continue; }
    Node* q = it->second;
    if (interpSkip.count(p.id)) { interp.erase(p.id); continue; }                                            // телепорт: reset_physics_interpolation()
    if (q->tver != p.tver) { Interp& I = interp[p.id]; I.tver = q->tver; I.a = p.local; I.b = q->local(); }   // сдвинут этим шагом
    else interp.erase(p.id);                                                                                 // стоит — рисуется как есть
  }
  interpPre.clear(); interpSkip.clear(); interpTick = false;
}
// промежуточная матрица: положение и масштаб — по прямой, поворот — по дуге. Скачок больше 5 м или поворот больше 90° — телепорт
static bool lerpTRS(const mat4& a, const mat4& b, float t, mat4& out) {
  vec3 pa = a.pos(), pb = b.pos(); if (length(pb - pa) > 5.f) return false;
  vec3 sa{length(a.col(0)), length(a.col(1)), length(a.col(2))}, sb{length(b.col(0)), length(b.col(1)), length(b.col(2))};
  auto det3 = [](const mat4& m) { return dot(m.col(0), cross(m.col(1), m.col(2))); };
  if (sa.x < 1e-6f || sa.y < 1e-6f || sa.z < 1e-6f || sb.x < 1e-6f || sb.y < 1e-6f || sb.z < 1e-6f || det3(a) < 0 || det3(b) < 0) {   // вырожденный или зеркальный: поэлементно
    for (int i = 0; i < 16; i++) out.m[i] = a.m[i] + (b.m[i] - a.m[i]) * t; return true; }
  quat qa = quatFromMat(a), qb = quatFromMat(b);
  float d = std::fabs(qa.x * qb.x + qa.y * qb.y + qa.z * qb.z + qa.w * qb.w); if (d < .7071f) return false;   // больше 90°
  out = fromQuat(slerp(qa, qb, t)); vec3 sc = sa + (sb - sa) * t;
  for (int k = 0; k < 3; k++) for (int i = 0; i < 3; i++) out.m[k * 4 + i] *= sc[k];
  vec3 p = pa + (pb - pa) * t; out.m[12] = p.x; out.m[13] = p.y; out.m[14] = p.z; out.m[15] = 1;
  return true;
}
void Runtime::interpFrame() {
  interpL.clear();
  if (!cfg.physInterp || interp.empty()) return;
  float a = clampf(physAcc * 60.f, 0.f, 1.f);   // доля пути до следующего шага физики (шаг — 1/60 с)
  for (auto it = interp.begin(); it != interp.end();) {
    auto nit = nodes.find(it->first);
    if (nit == nodes.end() || nit->second->freed || nit->second->tver != it->second.tver) { it = interp.erase(it); continue; }   // удалён или сдвинут после шага
    mat4 L; if (lerpTRS(it->second.a, it->second.b, a, L)) interpL[nit->second] = L;
    ++it;
  }
}

// динамическое разрешение: общий регулятор рендера (тот же, что у «Авто» во вьюпорте). Верх — масштаб рендера проекта
// (до 200%: запас видеокарты уходит на чёткость), низ — min_render_scale
static float dynamicScale(Runtime& R, rnd::View* v) {
  const Settings& c = R.cfg; float hi = std::min(c.renderScale, rnd::maxScale(v));
  if (!c.dynamicRes) { R.dyn = rnd::AutoScale(); return c.renderScale; }
  return rnd::autoScale(R.dyn, c.minScale, hi, c.targetFps);
}
void Runtime::render(VkCommandBuffer c, rnd::View* v, int slot, float dt) {
  rnd::setScale(v, dynamicScale(*this, v)); rnd::setQuality(v, cfg.quality);
  auto r0 = std::chrono::steady_clock::now();
  interpFrame(); frame.interp = interpL.empty() ? nullptr : &interpL;
  world::collect(scene.get(), frame, nullptr); frame.interp = nullptr;
  if (!frame.hasEnv) { frame.env.bg = 2; vec4 cc = cfg.clearColor; frame.env.clear = {std::pow(cc.x, 2.2f), std::pow(cc.y, 2.2f), std::pow(cc.z, 2.2f)}; frame.env.tonemap = 0; }
  int w, h; rnd::viewSize(v, w, h); cam = rnd::Camera();
  if (frame.camera) {
    Node* cn = frame.camera; mat4 G = frame.cameraG;   // как нарисована: со сглаживанием физики (камера на персонаже не дёргается)
    for (int k = 0; k < 3; k++) { vec3 a = G.col(k); float l = length(a); if (l > 1e-6f) for (int i = 0; i < 3; i++) G.m[k * 4 + i] /= l; }
    cam.view = inverse(G); cam.pos = G.pos(); cam.fov = cn->f("fov"); cam.znear = cn->f("near"); cam.zfar = cn->f("far"); cam.ortho = cn->i("projection") == 1; cam.size = cn->f("size");
  } else { cam.pos = {0, 2, 6}; cam.view = lookAt(cam.pos, {0, 0, 0}, {0, 1, 0}); }
  view = cam.view; proj = rnd::projection(cam, (float)w / std::max(h, 1));
  rnd::Overlay ov; rnd::render(c, v, slot, cam, frame.draws, frame.lights, frame.sun, frame.env, (float)time, dt, ov, &frame.emitters);
  msRender = msRender * .9f + (float)std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - r0).count() * .1f;
}
void Runtime::drawHud(ImDrawList* dl, ImVec2 o, ImVec2 sz) {
  float s = std::min(sz.x / std::max(cfg.width, 1), sz.y / std::max(cfg.height, 1));
  bool down = key[600], pressed = key[600] && !mouseDownPrev, released = !key[600] && mouseDownPrev; mouseDownPrev = key[600];
  ImVec2 m{o.x + mouse.x, o.y + mouse.y};
  hud::draw(dl, scene.get(), o, sz, s, focused && mouseMode != 2, [this](Node* n, const char* sg) { emitSignal(n, sg); }, m, pressed, released);
  (void)down;
}
}
