// Android: окно (ANativeWindow), жизненный цикл, касания, экранное управление, клавиатура и геймпад.
// Касания превращаются в обычный ввод движка: джойстик слева — клавиши W/A/S/D (и левый стик геймпада),
// перетаскивание справа — движение мыши (обзор), короткое касание — щелчок левой кнопкой, кнопки — клавиши.
// Так игры, сделанные для клавиатуры и мыши, работают на планшете без переделки.
#ifdef __ANDROID__
#include "app.h"
#include "android.h"
#include "../gfx/vk.h"
#include "../core/util.h"
#include <android_native_app_glue.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <imgui.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>
#include <vector>
#include <string>
#include <cstring>

namespace app {
Input in;
GLFWwindow* win = nullptr;
int width = 1280, height = 720;
bool hidden = false; float padDeadzone = .15f;
bool vsync = true;
static android_app* s_app = nullptr;
static bool s_resumed = true, s_focused = true, s_close = false, s_locked = false, s_gpuReady = false;
static double s_lastInput = 0;
// встроенный (программный) Vulkan: кадр меньше экрана — его растягивает система; координаты касаний делятся на s_div
static float s_div = 1; static int s_cpuMax = 0, s_physW = 0, s_physH = 0, s_geomW = 0, s_geomH = 0; static ANativeWindow* s_geomWin = nullptr;

double time() { using namespace std::chrono; static const auto t0 = steady_clock::now(); return duration<double>(steady_clock::now() - t0).count(); }
static void touchT() { s_lastInput = time(); }

// ---------- экранное управление ----------
struct Btn { int key; std::string label; float x = 0, y = 0, r = 0; int ptr = -1; };
static struct Touch {
  bool on = true, joystick = true, look = true; float sens = 1.f, scale = 1.f;
  std::vector<Btn> btns;
  int joyPtr = -1; float jcx = 0, jcy = 0, jx = 0, jy = 0;   // центр и смещение джойстика (доля радиуса)
  double joyT0 = 0; bool joyMoved = false;
  int lookPtr = -1; float lx0 = 0, ly0 = 0, lpx = 0, lpy = 0; double lookT0 = 0; bool lookMoved = false;
  int mousePtr = -1;
  double dx = 0, dy = 0;
  bool clickPending = false; float clickX = 0, clickY = 0;
  double lastTouch = 0, lastPad = -1;
} T;
static float S() { return std::max(.6f, std::min(width, height) / 720.f) * T.scale; }
static float joyR() { return 105 * S(); }
static void layout() {
  float s = S(), w = (float)width, h = (float)height;
  // кнопки справа снизу: дугой вокруг угла
  static const float pos[6][2] = {{-110, -120}, {-250, -95}, {-115, -265}, {-260, -235}, {-385, -90}, {-120, -405}};
  for (size_t i = 0; i < T.btns.size() && i < 6; i++) { T.btns[i].x = w + pos[i][0] * s; T.btns[i].y = h + pos[i][1] * s; T.btns[i].r = (i == 0 ? 62 : 50) * s; }
  if (T.joyPtr < 0) { T.jcx = 70 * s + joyR(); T.jcy = h - 70 * s - joyR(); }
}
void touchConfig(const std::string& cfg) {
  T.btns.clear(); bool anyBtn = false;
  size_t p = 0;
  while (p < cfg.size()) {
    size_t e = cfg.find('\n', p); std::string l = cfg.substr(p, e == std::string::npos ? std::string::npos : e - p); p = e == std::string::npos ? cfg.size() : e + 1;
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    size_t q = l.find('='); if (q == std::string::npos) continue;
    std::string k = l.substr(0, q), v = l.substr(q + 1);
    if (k == "touch") T.on = v != "0"; else if (k == "joystick") T.joystick = v != "0"; else if (k == "look") T.look = v != "0";
    else if (k == "sensitivity") T.sens = std::max(.1f, (float)atof(v.c_str())); else if (k == "scale") T.scale = std::min(2.f, std::max(.5f, (float)atof(v.c_str())));
    else if (k == "button") { size_t c = v.find(':'); if (c != std::string::npos) { Btn b; b.key = atoi(v.substr(0, c).c_str()); b.label = v.substr(c + 1); T.btns.push_back(b); anyBtn = true; } }
  }
  (void)anyBtn; layout();
}
bool touchActive() { return T.on && T.lastPad < T.lastTouch; }   // экранное управление видно, пока не взяли геймпад (касание — снова видно)

static void setKey(int k, bool down) {
  if (k >= 0 && k < 512) { if (down && !in.key[k]) in.hit[k] = true; in.key[k] = down; }
  else if (k < 0 && k >= -8) { int b = -k - 1; if (down && !in.mb[b]) in.mhit[b] = true; in.mb[b] = down; }
}
static void applyJoystick() {
  float x = T.jx, y = T.jy, dz = .3f;
  setKey(K_A, x < -dz); setKey(K_D, x > dz); setKey(K_W, y < -dz); setKey(K_S, y > dz);
}
static bool inJoyZone(float x, float y) { return T.joystick && x < width * .42f && y > height * .35f; }
static int btnAt(float x, float y) {
  for (size_t i = 0; i < T.btns.size(); i++) { float dx = x - T.btns[i].x, dy = y - T.btns[i].y; float r = T.btns[i].r * 1.15f; if (dx * dx + dy * dy < r * r) return (int)i; }
  return -1;
}
static void pointerDown(int id, float x, float y) {
  T.lastTouch = time();
  if (!T.on) { if (T.mousePtr < 0) { T.mousePtr = id; in.mx = x; in.my = y; setKey(-1, true); } return; }
  int b = btnAt(x, y);
  if (b >= 0 && T.btns[b].ptr < 0) { T.btns[b].ptr = id; setKey(T.btns[b].key, true); return; }
  if (T.joyPtr < 0 && inJoyZone(x, y)) { T.joyPtr = id; T.jcx = x; T.jcy = y; T.jx = T.jy = 0; T.joyT0 = time(); T.joyMoved = false; in.mx = x; in.my = y; return; }
  if (T.look && T.lookPtr < 0) { T.lookPtr = id; T.lx0 = T.lpx = x; T.ly0 = T.lpy = y; T.lookT0 = time(); T.lookMoved = false; in.mx = x; in.my = y; return; }
  if (!T.look && T.mousePtr < 0) { T.mousePtr = id; in.mx = x; in.my = y; setKey(-1, true); }
}
static void pointerMove(int id, float x, float y) {
  if (id == T.joyPtr) { float R = joyR(), dx = (x - T.jcx) / R, dy = (y - T.jcy) / R, l = std::sqrt(dx * dx + dy * dy); if (l > 1) { dx /= l; dy /= l; } T.jx = dx; T.jy = dy; if (l > .2f) T.joyMoved = true; applyJoystick(); return; }
  if (id == T.lookPtr) {
    float k = T.sens * 1.6f;   // палец проходит меньше, чем мышь: чуть быстрее
    T.dx += (x - T.lpx) * k; T.dy += (y - T.lpy) * k; T.lpx = x; T.lpy = y;
    if (std::fabs(x - T.lx0) + std::fabs(y - T.ly0) > 18 * S()) T.lookMoved = true;
    if (!s_locked) { in.mx = x; in.my = y; }
    return;
  }
  if (id == T.mousePtr) { in.mx = x; in.my = y; }
}
static void pointerUp(int id) {
  for (auto& b : T.btns) if (b.ptr == id) { b.ptr = -1; setKey(b.key, false); }
  if (id == T.joyPtr) {   // короткое касание без сдвига в зоне джойстика — тоже щелчок (кнопки меню в левом нижнем углу)
    if (!T.joyMoved && time() - T.joyT0 < .35) { T.clickPending = true; T.clickX = T.jcx; T.clickY = T.jcy; }
    T.joyPtr = -1; T.jx = T.jy = 0; applyJoystick(); layout(); }
  if (id == T.lookPtr) { T.lookPtr = -1; if (!T.lookMoved && time() - T.lookT0 < .35) { T.clickPending = true; T.clickX = T.lx0; T.clickY = T.ly0; } }
  if (id == T.mousePtr) { T.mousePtr = -1; setKey(-1, false); }
}
void drawTouchControls(ImDrawList* dl) {
  if (!touchActive() || !dl) return;
  float s = S();
  auto ring = [&](float x, float y, float r, bool act) {
    dl->AddCircleFilled({x, y}, r, act ? IM_COL32(80, 170, 255, 70) : IM_COL32(20, 26, 36, 70), 48);
    dl->AddCircle({x, y}, r, act ? IM_COL32(140, 210, 255, 200) : IM_COL32(255, 255, 255, 90), 48, 2.5f * s);
  };
  if (T.joystick) {
    float R = joyR(); ring(T.jcx, T.jcy, R, T.joyPtr >= 0);
    dl->AddCircleFilled({T.jcx + T.jx * R * .6f, T.jcy + T.jy * R * .6f}, R * .42f, T.joyPtr >= 0 ? IM_COL32(150, 215, 255, 190) : IM_COL32(255, 255, 255, 110), 40);
  }
  ImFont* f = ImGui::GetFont();
  for (auto& b : T.btns) {
    ring(b.x, b.y, b.r, b.ptr >= 0);
    float fs = std::min(b.r * .5f, 26 * s); ImVec2 ts = f->CalcTextSizeA(fs, 1e9f, 0, b.label.c_str());
    if (ts.x > b.r * 1.7f) { fs *= b.r * 1.7f / ts.x; ts = f->CalcTextSizeA(fs, 1e9f, 0, b.label.c_str()); }
    dl->AddText(f, fs, {b.x - ts.x * .5f, b.y - ts.y * .5f}, IM_COL32(255, 255, 255, 220), b.label.c_str());
  }
}

// ---------- клавиатура и геймпад (Android → коды GLFW) ----------
static int mapKey(int k) {
  if (k >= AKEYCODE_A && k <= AKEYCODE_Z) return K_A + (k - AKEYCODE_A);
  if (k >= AKEYCODE_0 && k <= AKEYCODE_9) return K_0 + (k - AKEYCODE_0);
  if (k >= AKEYCODE_F1 && k <= AKEYCODE_F12) return K_F1 + (k - AKEYCODE_F1);
  switch (k) {
    case AKEYCODE_SPACE: return K_SPACE; case AKEYCODE_ENTER: case AKEYCODE_NUMPAD_ENTER: return K_ENTER; case AKEYCODE_ESCAPE: case AKEYCODE_BACK: return K_ESC;
    case AKEYCODE_TAB: return K_TAB; case AKEYCODE_DEL: return K_BACKSPACE; case AKEYCODE_DPAD_LEFT: return K_LEFT; case AKEYCODE_DPAD_RIGHT: return K_RIGHT;
    case AKEYCODE_DPAD_UP: return K_UP; case AKEYCODE_DPAD_DOWN: return K_DOWN; case AKEYCODE_SHIFT_LEFT: return K_LSHIFT; case AKEYCODE_SHIFT_RIGHT: return K_RSHIFT;
    case AKEYCODE_CTRL_LEFT: return K_LCTRL; case AKEYCODE_CTRL_RIGHT: return K_RCTRL; case AKEYCODE_ALT_LEFT: return K_LALT; case AKEYCODE_APOSTROPHE: return K_APOS;
    default: return -1;
  }
}
// кнопки геймпада в порядке GLFW: A B X Y LB RB Back Start Guide LS RS Up Right Down Left
static int mapPad(int k) {
  switch (k) {
    case AKEYCODE_BUTTON_A: return 0; case AKEYCODE_BUTTON_B: return 1; case AKEYCODE_BUTTON_X: return 2; case AKEYCODE_BUTTON_Y: return 3;
    case AKEYCODE_BUTTON_L1: return 4; case AKEYCODE_BUTTON_R1: return 5; case AKEYCODE_BUTTON_SELECT: return 6; case AKEYCODE_BUTTON_START: return 7;
    case AKEYCODE_BUTTON_MODE: return 8; case AKEYCODE_BUTTON_THUMBL: return 9; case AKEYCODE_BUTTON_THUMBR: return 10;
    default: return -1;
  }
}
static bool s_padSeen = false; static float s_pad[6] = {}; static bool s_padBtn[16] = {};
static int32_t onInput(android_app*, AInputEvent* e) {
  touchT();
  int type = AInputEvent_getType(e), src = AInputEvent_getSource(e);
  if (type == AINPUT_EVENT_TYPE_KEY) {
    int k = AKeyEvent_getKeyCode(e), act = AKeyEvent_getAction(e);
    if (act != AKEY_EVENT_ACTION_DOWN && act != AKEY_EVENT_ACTION_UP) return 0;
    bool down = act == AKEY_EVENT_ACTION_DOWN;
    int p = mapPad(k); if (p >= 0) { s_padSeen = true; T.lastPad = time(); s_padBtn[p] = down; return 1; }
    if (k == AKEYCODE_VOLUME_UP || k == AKEYCODE_VOLUME_DOWN || k == AKEYCODE_VOLUME_MUTE) return 0;   // громкость — системе
    int g = mapKey(k); if (g < 0) return 0;
    setKey(g, down);
    if (down && in.ntyped < 32) { if (g >= K_A && g <= K_Z) in.typed[in.ntyped++] = (unsigned)('a' + g - K_A); else if (g >= K_0 && g <= K_9) in.typed[in.ntyped++] = (unsigned)('0' + g - K_0); else if (g == K_SPACE) in.typed[in.ntyped++] = ' '; }
    return 1;
  }
  if (type != AINPUT_EVENT_TYPE_MOTION) return 0;
  if ((src & AINPUT_SOURCE_JOYSTICK) == AINPUT_SOURCE_JOYSTICK) {
    s_padSeen = true; T.lastPad = time();
    s_pad[0] = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_X, 0); s_pad[1] = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_Y, 0);
    s_pad[2] = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_Z, 0); s_pad[3] = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_RZ, 0);
    s_pad[4] = std::max(AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_LTRIGGER, 0), AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_BRAKE, 0));
    s_pad[5] = std::max(AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_RTRIGGER, 0), AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_GAS, 0));
    float hx = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_HAT_X, 0), hy = AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_HAT_Y, 0);
    s_padBtn[11] = hy < -.5f; s_padBtn[12] = hx > .5f; s_padBtn[13] = hy > .5f; s_padBtn[14] = hx < -.5f;
    return 1;
  }
  if ((src & AINPUT_SOURCE_MOUSE) == AINPUT_SOURCE_MOUSE) {   // мышь (DeX, Chromebook)
    int act = AMotionEvent_getAction(e) & AMOTION_EVENT_ACTION_MASK; float x = AMotionEvent_getX(e, 0) / s_div, y = AMotionEvent_getY(e, 0) / s_div;
    if (act == AMOTION_EVENT_ACTION_SCROLL) { in.wheel += AMotionEvent_getAxisValue(e, AMOTION_EVENT_AXIS_VSCROLL, 0); return 1; }
    T.dx += x - in.mx; T.dy += y - in.my; in.mx = x; in.my = y;
    int bs = AMotionEvent_getButtonState(e); setKey(-1, (bs & AMOTION_EVENT_BUTTON_PRIMARY) != 0); setKey(-2, (bs & AMOTION_EVENT_BUTTON_SECONDARY) != 0); setKey(-3, (bs & AMOTION_EVENT_BUTTON_TERTIARY) != 0);
    return 1;
  }
  int act = AMotionEvent_getAction(e), a = act & AMOTION_EVENT_ACTION_MASK, idx = (act & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
  switch (a) {
    case AMOTION_EVENT_ACTION_DOWN: case AMOTION_EVENT_ACTION_POINTER_DOWN:
      pointerDown(AMotionEvent_getPointerId(e, idx), AMotionEvent_getX(e, idx) / s_div, AMotionEvent_getY(e, idx) / s_div); break;
    case AMOTION_EVENT_ACTION_UP: case AMOTION_EVENT_ACTION_POINTER_UP: pointerUp(AMotionEvent_getPointerId(e, idx)); break;
    case AMOTION_EVENT_ACTION_CANCEL: for (size_t i = 0; i < AMotionEvent_getPointerCount(e); i++) pointerUp(AMotionEvent_getPointerId(e, i)); break;
    case AMOTION_EVENT_ACTION_MOVE: for (size_t i = 0; i < AMotionEvent_getPointerCount(e); i++) pointerMove(AMotionEvent_getPointerId(e, i), AMotionEvent_getX(e, i) / s_div, AMotionEvent_getY(e, i) / s_div); break;
  }
  return 1;
}
static void updateSize() {
  if (!s_app || !s_app->window) return;
  int w = ANativeWindow_getWidth(s_app->window), h = ANativeWindow_getHeight(s_app->window);
  if (s_cpuMax > 0) {
    // после setBuffersGeometry окно сообщает размер буфера, а не экрана: экран — из contentRect или прежний
    if (s_app->window == s_geomWin && w == s_geomW && h == s_geomH && s_physW > 0) {
      w = s_physW; h = s_physH;
      const ARect& r = s_app->contentRect; int cw = r.right - r.left, ch = r.bottom - r.top;
      if (cw > 0 && ch > 0 && (cw > ch) != (w > h)) { w = cw; h = ch; }   // экран повернули
    }
    s_physW = w; s_physH = h;
    s_div = std::max(1.f, (float)std::max(w, h) / (float)s_cpuMax);
    w = std::max(1, (int)std::lround(w / s_div)); h = std::max(1, (int)std::lround(h / s_div));
  }
  if (w > 0 && h > 0 && (w != width || h != height)) { width = w; height = h; layout(); }
}
// вывод кадра встроенного Vulkan: RGBA → буфер окна (система растягивает его на весь экран)
static void cpuPresent(const uint8_t* px, int w, int h) {
  ANativeWindow* nw = s_app ? s_app->window : nullptr; if (!nw || w <= 0 || h <= 0) return;
  if (nw != s_geomWin || w != s_geomW || h != s_geomH) { ANativeWindow_setBuffersGeometry(nw, w, h, WINDOW_FORMAT_RGBX_8888); s_geomWin = nw; s_geomW = w; s_geomH = h; }
  ANativeWindow_Buffer b; if (ANativeWindow_lock(nw, &b, nullptr) != 0) return;
  if (b.format == WINDOW_FORMAT_RGBX_8888 || b.format == WINDOW_FORMAT_RGBA_8888) {
    int cw = std::min(w, b.width), ch = std::min(h, b.height);
    for (int y = 0; y < ch; y++) std::memcpy((uint8_t*)b.bits + (size_t)y * b.stride * 4, px + (size_t)y * w * 4, (size_t)cw * 4);
  }
  ANativeWindow_unlockAndPost(nw);
}
void cpuRender(int maxSide) { s_cpuMax = std::max(160, maxSide); gpu::setCpuPresent(cpuPresent); updateSize(); }
static void onCmd(android_app* a, int32_t cmd) {
  touchT();
  switch (cmd) {
    case APP_CMD_INIT_WINDOW: s_geomWin = nullptr; updateSize(); if (s_gpuReady) gpu::surfaceRecreate(); break;
    case APP_CMD_TERM_WINDOW: if (s_gpuReady) gpu::surfaceRelease(); break;
    case APP_CMD_WINDOW_RESIZED: case APP_CMD_CONFIG_CHANGED: case APP_CMD_CONTENT_RECT_CHANGED: updateSize(); break;
    case APP_CMD_GAINED_FOCUS: s_focused = true; break;
    case APP_CMD_LOST_FOCUS: s_focused = false; for (bool& k : in.key) k = false; for (bool& b : in.mb) b = false; break;
    case APP_CMD_RESUME: s_resumed = true; break;
    case APP_CMD_PAUSE: s_resumed = false; break;
    case APP_CMD_DESTROY: s_close = true; break;
  }
  (void)a;
}
void androidInit(android_app* a) { s_app = a; a->onAppCmd = onCmd; a->onInputEvent = onInput; }
android_app* androidApp() { return s_app; }
void* nativeWindow() { return s_app ? s_app->window : nullptr; }
void gpuReady(bool on) { s_gpuReady = on; }
static void pump(int timeoutMs) {
  int events; android_poll_source* src = nullptr;
  for (;;) {
    int r = ALooper_pollOnce(timeoutMs, nullptr, &events, (void**)&src);
    if (r < 0) break;
    if (src) src->process(s_app, src);
    timeoutMs = 0;
    if (s_app->destroyRequested) { s_close = true; break; }
  }
}
bool create(int, int, bool, bool hiddenWindow, const char*, const WinOpts&) {
  hidden = hiddenWindow;
  while (!s_app->window && !s_close) pump(100);   // ждать окно
  updateSize(); layout();
  return s_app->window != nullptr;
}
void poll(double wait) {
  for (int i = 0; i < 512; i++) in.prevKey[i] = in.key[i];
  for (int i = 0; i < 8; i++) in.prevMb[i] = in.mb[i];
  for (int i = 0; i < 16; i++) in.prevPb[i] = in.pb[i];
  in.wheel = 0; in.ntyped = 0;
  for (bool& h : in.hit) h = false; for (bool& h : in.mhit) h = false;
  // короткое касание прошлого кадра — отпустить кнопку
  static bool clickHeld = false; if (clickHeld) { if (T.mousePtr < 0) setKey(-1, false); clickHeld = false; }
  pump(wait > 0 ? (int)(wait * 1000) : 0);
  updateSize();
  in.dx = T.dx; in.dy = T.dy; T.dx = T.dy = 0;
  if (T.clickPending) { T.clickPending = false; in.mx = T.clickX; in.my = T.clickY; setKey(-1, true); clickHeld = true; }
  // геймпад: настоящий — как есть; иначе экранный джойстик как левый стик
  auto dz = [](float v) { return std::fabs(v) < padDeadzone ? 0.f : v; };
  if (s_padSeen) { in.pad = true; in.lx = dz(s_pad[0]); in.ly = dz(s_pad[1]); in.rx = dz(s_pad[2]); in.ry = dz(s_pad[3]); in.lt = s_pad[4]; in.rt = s_pad[5]; for (int b = 0; b < 15; b++) in.pb[b] = s_padBtn[b]; }
  else { in.pad = T.joyPtr >= 0; in.lx = T.jx; in.ly = T.jy; in.rx = in.ry = in.lt = in.rt = 0; for (bool& b : in.pb) b = false; }
}
bool shouldClose() { return s_close || (s_app && s_app->destroyRequested); }
bool minimized() { return !s_app || !s_app->window || !s_resumed; }
void waitEvents(double s) { pump((int)(s * 1000)); }
void sleepUntil(double t) { double d = t - time(); if (d > .002) std::this_thread::sleep_for(std::chrono::duration<double>(d - .001)); while (time() < t) std::this_thread::yield(); }
void pace(double fps) { static double next = 0; if (fps <= 0) { next = 0; return; } double per = 1 / fps, now = time(); if (next == 0 || now - next > per) next = now; else sleepUntil(next); next += per; }
double refreshRate() { return 60; }
void tuneForGames(bool) {}
std::string powerPlan(bool* slow) { if (slow) *slow = false; return ""; }
bool setHighPerformancePlan() { return false; }
bool focused() { return s_focused; }
double lastInput() { return s_lastInput; }
bool anyDown() { for (bool k : in.key) if (k) return true; for (bool b : in.mb) if (b) return true; return false; }
void requestClose() { s_close = true; if (s_app) ANativeActivity_finish(s_app->activity); }
void swap() {}
void setVsync(bool on) { vsync = on; }
void setCursorLocked(bool on) { s_locked = on; }
bool cursorLocked() { return s_locked; }
void toggleFullscreen() {}
void openURL(const char* url) { logf("Ссылка: %s", url ? url : ""); }
bool isFullscreen() { return true; }
}
#endif
