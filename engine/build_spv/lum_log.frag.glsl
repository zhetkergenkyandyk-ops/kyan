#version 460
#extension GL_GOOGLE_include_directive : require
#define LOG 1
#line 1
// автоэкспозиция: LOG — логарифм яркости в 128×128 (с весом к центру), ADAPT — плавное привыкание глаза
#include "common.glsl"
layout(push_constant) uniform PC { float uDt; int uReset; float uMip; } pc;
#define uDt pc.uDt
#define uReset pc.uReset
#define uMip pc.uMip
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tSrc; layout(set = 1, binding = 1) uniform sampler2D tPrev;
#ifdef LOG
void main() {
  vec3 c = texture(tSrc, vUV).rgb; float w = exp(-dot(vUV - 0.5, vUV - 0.5) * 4.0);
  oCol = vec4(log2(max(luma(c), 1e-4)) * w, w, 0, 1);
}
#else
void main() {
  vec2 s = textureLod(tSrc, vec2(0.5), uMip).rg; float avg = s.x / max(s.y, 1e-4);
  float prev = texture(tPrev, vec2(0.5)).r;
  float tgt = clamp(avg, -6.0, 9.0);
  float k = uReset == 1 ? 1.0 : 1.0 - exp(-uDt * (tgt > prev ? 1.6 : 0.9));
  oCol = vec4(mix(prev, tgt, k), 0, 0, 1);
}
#endif
