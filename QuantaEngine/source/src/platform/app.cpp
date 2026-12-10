#include "app.h"
#include "../gfx/vk.h"
#include <GLFW/glfw3.h>
#include "../core/util.h"

namespace app {
Input in;
GLFWwindow* win = nullptr;
int width = 1280, height = 720;
bool hidden = false;
static bool s_locked = false, s_fs = false;
static int s_wx = 100, s_wy = 100, s_ww = 1280, s_wh = 720;

static void onKey(GLFWwindow*, int k, int, int action, int) { if (k >= 0 && k < 512) { if (action == GLFW_PRESS) in.key[k] = in.hit[k] = true; else if (action == GLFW_RELEASE) in.key[k] = false; } }
static void onMb(GLFWwindow*, int b, int action, int) { if (b >= 0 && b < 8) { in.mb[b] = action == GLFW_PRESS; if (in.mb[b]) in.mhit[b] = true; } }
static void onScroll(GLFWwindow*, double, double y) { in.wheel += y; }
static void onChar(GLFWwindow*, unsigned c) { if (in.ntyped < 32) in.typed[in.ntyped++] = c; }
static void onSize(GLFWwindow*, int w, int h) { width = w; height = h; }
static void onFocus(GLFWwindow*, int f) { if (!f) { for (bool& k : in.key) k = false; } }


bool create(int w, int h, bool fullscreen, bool hiddenWindow, const char* title) {
  if (!glfwInit()) { logf("GLFW: не инициализирован"); return false; }
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);   // Vulkan: без контекста OpenGL
  hidden = hiddenWindow; if (hidden) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  GLFWmonitor* mon = fullscreen ? glfwGetPrimaryMonitor() : nullptr;
  if (mon) { const GLFWvidmode* vm = glfwGetVideoMode(mon); w = vm->width; h = vm->height; glfwWindowHint(GLFW_REFRESH_RATE, vm->refreshRate); }
  win = glfwCreateWindow(w, h, title, mon, nullptr);
  if (!win) { logf("GLFW: окно не создано"); return false; }
  s_fs = mon != nullptr; s_ww = w; s_wh = h;
  glfwGetFramebufferSize(win, &width, &height);
  glfwSetKeyCallback(win, onKey); glfwSetMouseButtonCallback(win, onMb); glfwSetScrollCallback(win, onScroll); glfwSetCharCallback(win, onChar);
  glfwSetFramebufferSizeCallback(win, onSize); glfwSetWindowFocusCallback(win, onFocus);
  glfwGetCursorPos(win, &in.mx, &in.my);
  return true;
}
void poll() {
  for (int i = 0; i < 512; i++) in.prevKey[i] = in.key[i];
  for (int i = 0; i < 8; i++) in.prevMb[i] = in.mb[i];
  for (int i = 0; i < 16; i++) in.prevPb[i] = in.pb[i];
  in.wheel = 0; in.ntyped = 0;
  for (bool& h : in.hit) h = false; for (bool& h : in.mhit) h = false;
  glfwPollEvents();
  double x, y; glfwGetCursorPos(win, &x, &y); in.dx = x - in.mx; in.dy = y - in.my; in.mx = x; in.my = y;
  in.pad = false;
  for (int j = GLFW_JOYSTICK_1; j <= GLFW_JOYSTICK_4; j++) {
    GLFWgamepadstate st;
    if (glfwJoystickIsGamepad(j) && glfwGetGamepadState(j, &st)) {
      auto dz = [](float v) { return std::fabs(v) < .15f ? 0.f : v; };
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
void toggleFullscreen() {
  if (s_fs) { glfwSetWindowMonitor(win, nullptr, s_wx, s_wy, s_ww, s_wh, 0); s_fs = false; }
  else { glfwGetWindowPos(win, &s_wx, &s_wy); glfwGetWindowSize(win, &s_ww, &s_wh); GLFWmonitor* m = glfwGetPrimaryMonitor(); const GLFWvidmode* vm = glfwGetVideoMode(m); glfwSetWindowMonitor(win, m, 0, 0, vm->width, vm->height, vm->refreshRate); s_fs = true; }
}
double time() { return glfwGetTime(); }
}
