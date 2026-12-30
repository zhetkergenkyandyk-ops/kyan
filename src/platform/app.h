// Окно, контекст OpenGL 4.5 core, ввод (клавиатура, мышь, геймпад)
#pragma once
#include <string>
#include "../core/math.h"

struct GLFWwindow;
namespace app {
struct Input {
  bool key[512] = {}, prevKey[512] = {};
  bool mb[8] = {}, prevMb[8] = {};
  bool hit[512] = {}, mhit[8] = {};   // нажатия за кадр: короткое нажатие (отпущено в том же кадре) не теряется
  double mx = 0, my = 0, dx = 0, dy = 0, wheel = 0;
  // геймпад
  bool pad = false; float lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0; bool pb[16] = {}, prevPb[16] = {};
  unsigned typed[32]; int ntyped = 0;
  bool down(int k) const { return k >= 0 && k < 512 && key[k]; }
  bool pressed(int k) const { return k >= 0 && k < 512 && ((key[k] && !prevKey[k]) || hit[k]); }
  bool mdown(int b) const { return mb[b]; }
  bool mpressed(int b) const { return (mb[b] && !prevMb[b]) || mhit[b]; }
  bool ppressed(int b) const { return pb[b] && !prevPb[b]; }
};
extern Input in;
extern GLFWwindow* win;
extern int width, height;      // размер буфера кадра
extern bool hidden;            // тест без окна
struct WinOpts { bool resizable = true, borderless = false, topmost = false, maximized = false; int minW = 0, minH = 0; float opacity = 1; };
bool create(int w, int h, bool fullscreen, bool hiddenWindow, const char* title, const WinOpts& o = WinOpts());
extern float padDeadzone;      // стик ближе к центру — ноль
void poll(double wait = 0);   // wait > 0 — ждать ввода до wait секунд (редактор без изменений не рисует лишних кадров)
bool shouldClose();
bool minimized();          // окно свёрнуто — не рисуем
void waitEvents(double s);
void pace(double fps);     // точный ограничитель кадров: в конце кадра — ждать до срока (fps <= 0 — без ограничения)
void sleepUntil(double t); // точное ожидание до момента t (по app::time): сон + ожидание на ядре
double refreshRate();      // частота монитора, на котором окно (Гц)
void tuneForGames(bool game);   // Windows: без «экономии» EcoQoS и огрубления таймера; для игры — MMCSS «Games» и экран не гаснет
std::string powerPlan(bool* slow);   // схема электропитания (Windows) или регулятор частоты ЦП (Linux); slow — экономная
bool setHighPerformancePlan();  // Windows: включить «Высокую производительность» (по кнопке пользователя)
bool focused();            // окно в фокусе
double lastInput();        // время (app::time) последнего ввода: клавиши, мышь, колесо, размер, фокус
bool anyDown();            // зажата клавиша или кнопка мыши
void requestClose();
void swap();
void setVsync(bool on);
extern bool vsync;
void setCursorLocked(bool on);
bool cursorLocked();
void toggleFullscreen();
void openURL(const char* url);   // ссылка в браузере по умолчанию
bool isFullscreen();
double time();
#ifdef __ANDROID__
void* nativeWindow();       // ANativeWindow* текущего окна (или nullptr, пока приложение свёрнуто)
#endif
}

// коды клавиш GLFW (часть)
enum {
  K_SPACE = 32, K_APOS = 39, K_0 = 48, K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9,
  K_A = 65, K_B, K_C, K_D, K_E, K_F, K_G, K_H, K_I, K_J, K_K, K_L, K_M, K_N, K_O, K_P, K_Q, K_R, K_S, K_T, K_U, K_V, K_W, K_X, K_Y, K_Z,
  K_ESC = 256, K_ENTER = 257, K_TAB = 258, K_BACKSPACE = 259, K_RIGHT = 262, K_LEFT = 263, K_DOWN = 264, K_UP = 265,
  K_F1 = 290, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10, K_F11, K_F12,
  K_LSHIFT = 340, K_LCTRL = 341, K_LALT = 342, K_RSHIFT = 344, K_RCTRL = 345
};
