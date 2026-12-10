// двустороннее размытие по глубине (для AO)
#include "common.glsl"
layout(push_constant) uniform PC { vec2 uDir; } pc;
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tSrc; layout(set = 1, binding = 7) uniform sampler2D gDepth;
float vdAt(vec2 uv) { float d = texture(gDepth, uv).r; return d <= 0.0 ? 1e6 : viewDepth(worldFromDepth(uv, d)); }
void main() {
  float d0 = vdAt(vUV); vec4 s = vec4(0); float w = 0.0;
  for (int i = -4; i <= 4; i++) {
    vec2 uv = vUV + pc.uDir * float(i); float d = vdAt(uv);
    float k = exp(-float(i * i) / 8.0) * exp(-abs(d - d0) / (0.05 * d0 + 0.05));
    s += texture(tSrc, uv) * k; w += k;
  }
  oCol = s / max(w, 1e-4);
}
