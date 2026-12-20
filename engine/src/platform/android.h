// Android: связь с native_app_glue и экранное управление (только сборка под Android)
#pragma once
#ifdef __ANDROID__
#include <string>
struct android_app; struct ImDrawList;
namespace app {
void androidInit(android_app* a);
android_app* androidApp();
void gpuReady(bool on);                         // Vulkan создан: при смене окна пересоздавать поверхность
void touchConfig(const std::string& cfg);       // assets/android.cfg: touch, joystick, look, sensitivity, scale, button=код:надпись
void cpuRender(int maxSide);                    // встроенный Vulkan: кадр не больше maxSide по длинной стороне, вывод процессором
bool touchActive();
void drawTouchControls(ImDrawList* dl);
}
#endif
