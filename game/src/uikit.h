// Общие мелочи интерфейса: текст с тенью, кнопки и панели в стиле шлема.
#pragma once
#include "editor/ui.h"
#include <string>

namespace kit {
extern float S;   // масштаб под высоту окна
ImU32 rgba(float r, float g, float b, float a = 1);
void text(ImDrawList* d, ImVec2 p, float size, ImU32 col, const std::string& t, int align = 0, float wrap = 0, bool bold = true);
ImVec2 textSize(float size, const std::string& t, float wrap = 0);
bool button(const char* label, float w, bool enabled = true);
bool beginPanel(const char* title, float w, float h);
void endPanel();
}
