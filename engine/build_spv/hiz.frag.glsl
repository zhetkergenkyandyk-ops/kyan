#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Иерархическая глубина для отсечения невидимых: минимум (самое дальнее при обратном Z) по блоку пикселей.
// Читается на процессоре через 2 кадра: объект, целиком лежащий дальше самого дальнего в своих блоках, не рисуется.
#include "common.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out float oD;
layout(set = 1, binding = 7) uniform sampler2D gDepth;
layout(push_constant) uniform P { ivec4 b; } p;   // xy — размер блока, zw — размер глубины
void main() {
  ivec2 o = ivec2(gl_FragCoord.xy) * p.b.xy; float m = 1.0;
  for (int y = 0; y < p.b.y; y++) for (int x = 0; x < p.b.x; x++) m = min(m, texelFetch(gDepth, min(o + ivec2(x, y), p.b.zw - 1), 0).r);
  oD = m;
}
