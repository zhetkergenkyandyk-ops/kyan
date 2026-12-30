// Интерфейс: Dear ImGui поверх Vulkan-слоя движка (bindless), своя тёмно-синяя тема Quanta, шрифты, иконки
#pragma once
#include <imgui.h>
#include <string>
#include "../gfx/vk.h"

struct GLFWwindow;
namespace ui {
bool init(GLFWwindow* w, float scale, const std::string& iniPath);
#ifdef __ANDROID__
void cpuText(uint32_t* px, int w, int h, int stride, const std::string& text, float size);   // экран ошибки без видеокарты
#endif
void shutdown();
void newFrame();
void render(VkCommandBuffer c, gpu::Image& target, ImVec4 clear);
void applyTheme(float scale);
float scale();

extern ImFont* fontMain; extern ImFont* fontBold; extern ImFont* fontMono; extern ImFont* fontTitle; extern ImFont* fontHud;

struct Icon { ImTextureID tex = 0; ImVec2 uv0, uv1; float w = 0, h = 0; bool ok = false; };
Icon icon(const char* name, bool big = false);           // big — 32 px (для крупных значков)
void image(const char* name, float size = 0, ImU32 tint = 0xFFFFFFFF);
bool iconButton(const char* id, const char* iconName, const char* tooltip = nullptr, bool active = false, float size = 0);
ImTextureID tex(uint32_t bindless);                       // bindless-индекс → текстура ImGui (опак)
ImTextureID texAlpha(uint32_t bindless);                  // с альфой
void tooltip(const char* text);
// ровность кадра поверх картинки: частота, 1% и 0,1% low, худший кадр и график времени последних кадров (полоски выше 1,5× медианы — жёлтые, выше 2× — красные).
// Возвращает высоту нарисованного
float frameStats(ImDrawList* dl, ImVec2 pos, float s, float graphW = 0);
// счётчик полигонов в правом нижнем углу (br — правый нижний угол вида): нарисовано в кадре (после отсечения и LOD) и всего в сцене
void polyCounter(ImDrawList* dl, ImVec2 br, long long frameTris, long long sceneTris, float s);

namespace col {
extern ImU32 base, dark1, dark2, dark3, accent, accent2, text, textDim, border, sel, axisX, axisY, axisZ;
}
inline ImVec4 v4(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }
}
