#include "app.h"
#include "../gfx/vk.h"
#include <GLFW/glfw3.h>
#include "../core/util.h"
#include <algorithm>
#include <chrono>
#include <thread>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#include <shellapi.h>
#endif
#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#include <immintrin.h>
static inline void cpuRelax() { _mm_pause(); }
#else
static inline void cpuRelax() { std::this_thread::yield(); }
#endif
#ifndef _WIN32
#include <fstream>
#endif

namespace app {
Input in;
GLFWwindow* win = nullptr;
int width = 1280, height = 720;
bool hidden = false; float padDeadzone = .15f;
static bool s_locked = false, s_fs = false; static double s_lastInput = 0;   // время последнего ввода (экономия кадров в редакторе)
static int s_wx = 100, s_wy = 100, s_ww = 1280, s_wh = 720;

static void touch() { s_lastInput = glfwGetTime(); }
static void onKey(GLFWwindow*, int k, int, int action, int) { touch(); if (k >= 0 && k < 512) { if (action == GLFW_PRESS) in.key[k] = in.hit[k] = true; else if (action == GLFW_RELEASE) in.key[k] = false; } }
static void onMb(GLFWwindow*, int b, int action, int) { touch(); if (b >= 0 && b < 8) { in.mb[b] = action == GLFW_PRESS; if (in.mb[b]) in.mhit[b] = true; } }
static void onScroll(GLFWwindow*, double, double y) { touch(); in.wheel += y; }
static void onChar(GLFWwindow*, unsigned c) { touch(); if (in.ntyped < 32) in.typed[in.ntyped++] = c; }
static void onSize(GLFWwindow*, int w, int h) { touch(); width = w; height = h; }
static void onFocus(GLFWwindow*, int f) { touch(); if (!f) { for (bool& k : in.key) k = false; } }
static void onCursor(GLFWwindow*, double, double) { touch(); }
static void onRefresh(GLFWwindow*) { touch(); }   // окно открылось из-под другого — перерисовать


bool create(int w, int h, bool fullscreen, bool hiddenWindow, const char* title, const WinOpts& o) {
  if (!glfwInit()) { logf("GLFW: не инициализирован"); return false; }
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);   // Vulkan: без контекста OpenGL
  hidden = hiddenWindow; if (hidden) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  glfwWindowHint(GLFW_RESIZABLE, o.resizable); glfwWindowHint(GLFW_DECORATED, !o.borderless); glfwWindowHint(GLFW_FLOATING, o.topmost); glfwWindowHint(GLFW_MAXIMIZED, o.maximized && !fullscreen);
  GLFWmonitor* mon = fullscreen ? glfwGetPrimaryMonitor() : nullptr;
  if (mon) { const GLFWvidmode* vm = glfwGetVideoMode(mon); w = vm->width; h = vm->height; glfwWindowHint(GLFW_REFRESH_RATE, vm->refreshRate); }
  win = glfwCreateWindow(w, h, title, mon, nullptr);
  if (!win) { logf("GLFW: окно не создано"); return false; }
  if (o.minW > 0 || o.minH > 0) glfwSetWindowSizeLimits(win, o.minW > 0 ? o.minW : GLFW_DONT_CARE, o.minH > 0 ? o.minH : GLFW_DONT_CARE, GLFW_DONT_CARE, GLFW_DONT_CARE);
  if (o.opacity < 1) glfwSetWindowOpacity(win, std::max(o.opacity, .1f));
  s_fs = mon != nullptr; s_ww = w; s_wh = h;
  glfwGetFramebufferSize(win, &width, &height);
  glfwSetKeyCallback(win, onKey); glfwSetMouseButtonCallback(win, onMb); glfwSetScrollCallback(win, onScroll); glfwSetCharCallback(win, onChar);
  glfwSetFramebufferSizeCallback(win, onSize); glfwSetWindowFocusCallback(win, onFocus); glfwSetCursorPosCallback(win, onCursor); glfwSetWindowRefreshCallback(win, onRefresh);
  glfwGetCursorPos(win, &in.mx, &in.my);
  return true;
}
void poll(double wait) {
  for (int i = 0; i < 512; i++) in.prevKey[i] = in.key[i];
  for (int i = 0; i < 8; i++) in.prevMb[i] = in.mb[i];
  for (int i = 0; i < 16; i++) in.prevPb[i] = in.pb[i];
  in.wheel = 0; in.ntyped = 0;
  for (bool& h : in.hit) h = false; for (bool& h : in.mhit) h = false;
  if (wait > 0) { double t0 = glfwGetTime(); glfwWaitEventsTimeout(wait); gpu::addWaitMs((glfwGetTime() - t0) * 1000); }   // ожидание ввода — не работа процессора
  else glfwPollEvents();
  double x, y; glfwGetCursorPos(win, &x, &y); in.dx = x - in.mx; in.dy = y - in.my; in.mx = x; in.my = y;
  in.pad = false;
  for (int j = GLFW_JOYSTICK_1; j <= GLFW_JOYSTICK_4; j++) {
    GLFWgamepadstate st;
    if (glfwJoystickIsGamepad(j) && glfwGetGamepadState(j, &st)) {
      auto dz = [](float v) { return std::fabs(v) < padDeadzone ? 0.f : v; };
      in.pad = true; in.lx = dz(st.axes[0]); in.ly = dz(st.axes[1]); in.rx = dz(st.axes[2]); in.ry = dz(st.axes[3]);
      in.lt = (st.axes[4] + 1) * .5f; in.rt = (st.axes[5] + 1) * .5f;
      for (int b = 0; b < 15; b++) in.pb[b] = st.buttons[b] == GLFW_PRESS;
      break;
    }
  }
}
bool shouldClose() { return glfwWindowShouldClose(win); }
bool minimized() { int w = 0, h = 0; glfwGetFramebufferSize(win, &w, &h); return w == 0 || h == 0 || glfwGetWindowAttrib(win, GLFW_ICONIFIED); }
void waitEvents(double s) { glfwWaitEventsTimeout(s); }
// ---- точное ожидание и ограничитель кадров ----
// Сон — почти до срока, остаток — ожиданием на ядре (короткие паузы процессора): точность ~0,02 мс вместо 1–2 мс у обычного сна.
// Запас на пробуждение подстраивается сам: насколько система опаздывает будить поток, столько и ждём на ядре.
// На Windows — таймер высокого разрешения (Windows 10 1803+), без него — Sleep с шагом системного таймера 1 мс (timeBeginPeriod)
static double s_margin = .0015;
#ifdef _WIN32
static HANDLE s_hrTimer = nullptr; static bool s_hrTried = false;
#endif
void sleepUntil(double t) {
  for (;;) {
    double now = glfwGetTime(), left = t - now; if (left <= 0) return;
    if (left <= s_margin) { while (glfwGetTime() < t) for (int i = 0; i < 32; i++) cpuRelax(); return; }
    double want = left - s_margin;
#ifdef _WIN32
    if (!s_hrTried) { s_hrTried = true; s_hrTimer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
      if (!s_hrTimer) timeBeginPeriod(1); }
    LARGE_INTEGER due; due.QuadPart = -(LONGLONG)(want * 1e7);
    if (s_hrTimer && SetWaitableTimerEx(s_hrTimer, &due, 0, nullptr, nullptr, nullptr, 0)) WaitForSingleObject(s_hrTimer, INFINITE);
    else Sleep((DWORD)std::max(want * 1000.0, 1.0));
#else
    std::this_thread::sleep_for(std::chrono::microseconds((long long)(want * 1e6)));
#endif
    double late = glfwGetTime() - (now + want);   // на сколько система опоздала разбудить
    s_margin = std::min(std::max(std::max(s_margin * .995, late * 1.25 + .00015), .0003), .004);
  }
}
// ограничитель: срок следующего кадра отсчитывается от прошлого срока (не от «сейчас»), поэтому ошибки не копятся и шаг кадра ровный.
// Отстали больше чем на полкадра (тяжёлый кадр, загрузка) — отсчёт заново, без серии коротких кадров вдогонку
void pace(double fps) {
  static double last = 0;
  if (fps <= 0) { last = 0; return; }
  double per = 1.0 / fps, now = glfwGetTime(), target = last + per;
  if (last <= 0 || target < now - per * .5) target = now;
  double t0 = now; sleepUntil(target);
  last = std::max(target, t0); gpu::addWaitMs((glfwGetTime() - t0) * 1000);
}
double refreshRate() {   // частота монитора, на котором окно (полноэкранное — его монитор; оконное — где центр окна)
  if (!win) return 60;
  GLFWmonitor* m = glfwGetWindowMonitor(win);
  if (!m) { int cnt = 0; GLFWmonitor** ms = glfwGetMonitors(&cnt); int wx, wy, ww, wh; glfwGetWindowPos(win, &wx, &wy); glfwGetWindowSize(win, &ww, &wh); int cx = wx + ww / 2, cy = wy + wh / 2;
    for (int i = 0; i < cnt && !m; i++) { int mx, my; glfwGetMonitorPos(ms[i], &mx, &my); const GLFWvidmode* vm = glfwGetVideoMode(ms[i]);
      if (vm && cx >= mx && cx < mx + vm->width && cy >= my && cy < my + vm->height) m = ms[i]; }
    if (!m) m = glfwGetPrimaryMonitor(); }
  const GLFWvidmode* vm = m ? glfwGetVideoMode(m) : nullptr; return vm && vm->refreshRate > 0 ? vm->refreshRate : 60;
}
// ---- система: ровный кадр ----
#ifdef _WIN32
namespace {
struct PowerThrottle { ULONG Version, ControlMask, StateMask; };   // PROCESS_POWER_THROTTLING_STATE (в старых заголовках MinGW его нет)
const GUID kPlanSaver = {0xa1841308, 0x3541, 0x4fab, {0xbc, 0x81, 0xf7, 0x15, 0x56, 0xf2, 0x0b, 0x4a}};
const GUID kPlanBalanced = {0x381b4222, 0xf694, 0x41f0, {0x96, 0x85, 0xff, 0x5b, 0xb2, 0x60, 0xdf, 0x2e}};
const GUID kPlanHigh = {0x8c5e7fda, 0xe8bf, 0x4a96, {0x9a, 0x85, 0xa6, 0xe2, 0x3a, 0x8c, 0x63, 0x5c}};
const GUID kPlanUltimate = {0xe9a42b02, 0xd5df, 0x448d, {0xaa, 0x00, 0x03, 0xf1, 0x47, 0x49, 0xeb, 0x61}};
template <class F> F winProc(const wchar_t* dll, const char* fn) { HMODULE h = LoadLibraryW(dll); return h ? (F)(void*)GetProcAddress(h, fn) : nullptr; }
}
#endif
void tuneForGames(bool game) {
#ifdef _WIN32
  // Windows 11 сам «экономит» (EcoQoS): замедляет процесс и огрубляет таймер, когда окно не на переднем плане. Для движка — выключить
  using SPI = BOOL(WINAPI*)(HANDLE, int, LPVOID, DWORD);
  if (auto spi = winProc<SPI>(L"kernel32.dll", "SetProcessInformation")) {
    PowerThrottle st{1, 0x1 | 0x4, 0};   // EXECUTION_SPEED | IGNORE_TIMER_RESOLUTION: не замедлять и не игнорировать точность таймера
    if (!spi(GetCurrentProcess(), 4 /* ProcessPowerThrottling */, &st, sizeof st)) { st.ControlMask = 0x1; spi(GetCurrentProcess(), 4, &st, sizeof st); }
  }
  if (game) {
    // MMCSS «Games»: планировщик Windows не отдаёт ядро основного потока фоновым задачам — меньше редких «игл» во времени кадра
    using AVS = HANDLE(WINAPI*)(LPCWSTR, LPDWORD);
    if (auto avs = winProc<AVS>(L"avrt.dll", "AvSetMmThreadCharacteristicsW")) { DWORD idx = 0; if (avs(L"Games", &idx)) logf("Поток игры: приоритет мультимедиа (MMCSS «Games»)"); }
    SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED);   // экран не гаснет, пока идёт игра (например, с геймпадом)
  }
#else
  (void)game;
#endif
}
std::string powerPlan(bool* slow) {
  if (slow) *slow = false;
#ifdef _WIN32
  using PGA = DWORD(WINAPI*)(HKEY, GUID**);
  auto pga = winProc<PGA>(L"powrprof.dll", "PowerGetActiveScheme"); GUID* g = nullptr; if (!pga || pga(nullptr, &g) != 0 || !g) return "";
  std::string r = "своя";
  if (IsEqualGUID(*g, kPlanSaver)) { r = "Экономия энергии"; if (slow) *slow = true; }
  else if (IsEqualGUID(*g, kPlanBalanced)) { r = "Сбалансированная"; if (slow) *slow = true; }
  else if (IsEqualGUID(*g, kPlanHigh)) r = "Высокая производительность";
  else if (IsEqualGUID(*g, kPlanUltimate)) r = "Максимальная производительность";
  LocalFree(g); return r;
#else
  std::string gov; std::ifstream f("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor"); if (f) std::getline(f, gov);
  if (gov.empty()) return "";
  if (slow) *slow = gov == "powersave" || gov == "conservative";
  return "регулятор частоты ЦП: " + gov;
#endif
}
bool setHighPerformancePlan() {
#ifdef _WIN32
  using PSA = DWORD(WINAPI*)(HKEY, const GUID*);
  auto psa = winProc<PSA>(L"powrprof.dll", "PowerSetActiveScheme"); if (!psa) return false;
  bool ok = psa(nullptr, &kPlanHigh) == 0;
  logf(ok ? "Схема электропитания: включена «Высокая производительность»" : "Схема электропитания: Windows не дала включить «Высокую производительность» — включите её в «Панель управления → Электропитание»");
  return ok;
#else
  return false;
#endif
}
bool focused() { return win && glfwGetWindowAttrib(win, GLFW_FOCUSED); }
double lastInput() { return s_lastInput; }
bool anyDown() { for (bool k : in.key) if (k) return true; for (bool b : in.mb) if (b) return true; return false; }
void requestClose() { glfwSetWindowShouldClose(win, 1); }
bool vsync = true;
void swap() {}
void setVsync(bool on) { vsync = on; }
void setCursorLocked(bool on) {
  if (hidden) return; s_locked = on;
  glfwSetInputMode(win, GLFW_CURSOR, on ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
  if (on && glfwRawMouseMotionSupported()) glfwSetInputMode(win, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
  glfwGetCursorPos(win, &in.mx, &in.my); in.dx = in.dy = 0;
}
bool cursorLocked() { return s_locked; }
bool isFullscreen() { return s_fs; }
// открыть адрес в браузере по умолчанию (без окна консоли на Windows)
void openURL(const char* url) {
#ifdef _WIN32
  ShellExecuteA(nullptr, "open", url, nullptr, nullptr, SW_SHOWNORMAL);
#elif defined(__APPLE__)
  std::string c = std::string("open '") + url + "' &"; if (system(c.c_str())) {}
#else
  std::string c = std::string("xdg-open '") + url + "' >/dev/null 2>&1 &"; if (system(c.c_str())) {}
#endif
}
void toggleFullscreen() {
  if (s_fs) { glfwSetWindowMonitor(win, nullptr, s_wx, s_wy, s_ww, s_wh, 0); s_fs = false; }
  else { glfwGetWindowPos(win, &s_wx, &s_wy); glfwGetWindowSize(win, &s_ww, &s_wh); GLFWmonitor* m = glfwGetPrimaryMonitor(); const GLFWvidmode* vm = glfwGetVideoMode(m); glfwSetWindowMonitor(win, m, 0, 0, vm->width, vm->height, vm->refreshRate); s_fs = true; }
}
double time() { return glfwGetTime(); }
}
