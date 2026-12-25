#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Глубина резкости (в половинном разрешении): размер кружка рассеяния — по глубине и фокусу; сбор 24 выборок по спирали.
// a — доля размытия (финал смешивает резкую картинку с этой по альфе).
// Выборка учитывается, только если её собственный кружок дотягивается до центра — резкий передний план не «растекается» по фону.
#include "common.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tCol; layout(set = 1, binding = 7) uniform sampler2D gDepth;
layout(push_constant) uniform PC { float focus, amount, maxR; float pad; vec2 texel; } pc;   // maxR — наибольший радиус, texel — пиксель выхода (полного размера)
float cocAt(vec2 uv) { float d = texture(gDepth, uv).r; float vd = d <= 0.0 ? 1e6 : linDepth(d); return saturate(pc.amount * 2.0 * abs(1.0 - pc.focus / max(vd, 1e-3))) * pc.maxR; }
void main() {
  float c0 = cocAt(vUV); vec4 base = texture(tCol, vUV);
  if (c0 < 0.5) { oCol = vec4(base.rgb, 0.0); return; }
  vec3 acc = base.rgb; float w = 1.0; const int N = 24;
  float j = ign(gl_FragCoord.xy + float(int(uJitter.z) % 8) * 7.7) * 6.2831;
  for (int i = 0; i < N; i++) {
    float r = sqrt((float(i) + 0.5) / float(N)) * c0; float a = float(i) * 2.399963 + j;
    vec2 uv = vUV + vec2(cos(a), sin(a)) * r * pc.texel;
    float ci = cocAt(uv); float k = saturate(ci - r + 1.0);
    acc += texture(tCol, uv).rgb * k; w += k;
  }
  oCol = vec4(acc / w, smoothstep(0.5, 2.0, c0));
}
