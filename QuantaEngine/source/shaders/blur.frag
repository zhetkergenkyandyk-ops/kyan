// двустороннее размытие AO по глубине (глубина — в канале g той же картинки)
#include "common.glsl"
layout(push_constant) uniform PC { vec2 uDir; } pc;
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tSrc;
void main() {
  vec2 c0 = texture(tSrc, vUV).rg; float d0 = c0.g; float s = 0.0, w = 0.0;
  for (int i = -4; i <= 4; i++) {
    vec2 t = texture(tSrc, vUV + pc.uDir * float(i)).rg;
    float k = exp(-float(i * i) / 8.0) * exp(-abs(t.g - d0) / (0.05 * d0 + 0.05));
    s += t.r * k; w += k;
  }
  oCol = vec4(s / max(w, 1e-4), d0, 0, 0);
}
