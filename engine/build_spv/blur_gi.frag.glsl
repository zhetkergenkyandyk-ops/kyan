#version 460
#extension GL_GOOGLE_include_directive : require
#define GI 1
#line 1
// двустороннее размытие AO по глубине (глубина — в канале g той же картинки)
#include "common.glsl"
layout(push_constant) uniform PC { vec2 uDir; } pc;
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tSrc;
#ifdef GI
layout(set = 1, binding = 1) uniform sampler2D tAO;   // глубина — в AO.g
void main() {   // размытие непрямого света с весами по глубине (a — доля видимого неба у GI лучами, размывается вместе со светом)
  float d0 = texture(tAO, vUV).g; vec4 s = vec4(0); float w = 0.0;
  for (int i = -4; i <= 4; i++) {
    vec2 uv = vUV + pc.uDir * float(i); float k = exp(-float(i * i) / 10.0) * exp(-abs(texture(tAO, uv).g - d0) / (0.05 * d0 + 0.05));
    s += texture(tSrc, uv) * k; w += k;
  }
  oCol = s / max(w, 1e-4);
}
#else
void main() {
  vec2 c0 = texture(tSrc, vUV).rg; float d0 = c0.g; float s = 0.0, w = 0.0;
  for (int i = -4; i <= 4; i++) {
    vec2 t = texture(tSrc, vUV + pc.uDir * float(i)).rg;
    float k = exp(-float(i * i) / 8.0) * exp(-abs(t.g - d0) / (0.05 * d0 + 0.05));
    s += t.r * k; w += k;
  }
  oCol = vec4(s / max(w, 1e-4), d0, 0, 0);
}
#endif
