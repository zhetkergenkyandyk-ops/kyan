#version 460
#extension GL_GOOGLE_include_directive : require
#define DOWN 1
#line 1
// bloom: DOWN — 13 выборок (первый уровень — с порогом и подавлением «светлячков»; uRadius там — сила подавления), UP — шатровый фильтр
#include "common.glsl"
layout(push_constant) uniform PC { vec2 uTexel; int uFirst; float uRadius; float uThresh; } pc;
#define uTexel pc.uTexel
#define uFirst pc.uFirst
#define uRadius pc.uRadius
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tSrc;
#ifdef DOWN
vec3 s(vec2 o) { return texture(tSrc, vUV + o * uTexel).rgb; }
vec3 karis(vec3 c) { return c / (1.0 + luma(c)); }
void main() {
  vec3 a = s(vec2(-2, 2)), b = s(vec2(0, 2)), c = s(vec2(2, 2)), d = s(vec2(-2, 0)), e = s(vec2(0, 0)), f = s(vec2(2, 0)), g = s(vec2(-2, -2)), h = s(vec2(0, -2)), i = s(vec2(2, -2));
  vec3 j = s(vec2(-1, 1)), k = s(vec2(1, 1)), l = s(vec2(-1, -1)), m = s(vec2(1, -1));
  vec3 r;
  if (uFirst == 1) {
    vec3 g0 = (a + b + d + e) * .25, g1 = (b + c + e + f) * .25, g2 = (d + e + g + h) * .25, g3 = (e + f + h + i) * .25, g4 = (j + k + l + m) * .25;
    float kk = uRadius; float w0 = 1.0 / (1.0 + luma(g0) * kk), w1 = 1.0 / (1.0 + luma(g1) * kk), w2 = 1.0 / (1.0 + luma(g2) * kk), w3 = 1.0 / (1.0 + luma(g3) * kk), w4 = 1.0 / (1.0 + luma(g4) * kk);
    r = (g0 * w0 * .125 + g1 * w1 * .125 + g2 * w2 * .125 + g3 * w3 * .125 + g4 * w4 * .5) / (w0 * .125 + w1 * .125 + w2 * .125 + w3 * .125 + w4 * .5);
    float br = max(r.r, max(r.g, r.b)); float knee = pc.uThresh * 0.5 + 1e-4; float sft = clamp(br - pc.uThresh + knee, 0.0, 2.0 * knee); sft = sft * sft / (4.0 * knee);
    r *= max(sft, br - pc.uThresh) / max(br, 1e-4);
  } else r = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
  oCol = vec4(r, 1);
}
#else
void main() {
  vec2 t = uTexel * uRadius; vec3 r = vec3(0);
  r += texture(tSrc, vUV + vec2(-t.x, t.y)).rgb; r += texture(tSrc, vUV + vec2(0, t.y)).rgb * 2.0; r += texture(tSrc, vUV + vec2(t.x, t.y)).rgb;
  r += texture(tSrc, vUV + vec2(-t.x, 0)).rgb * 2.0; r += texture(tSrc, vUV).rgb * 4.0; r += texture(tSrc, vUV + vec2(t.x, 0)).rgb * 2.0;
  r += texture(tSrc, vUV + vec2(-t.x, -t.y)).rgb; r += texture(tSrc, vUV + vec2(0, -t.y)).rgb * 2.0; r += texture(tSrc, vUV + vec2(t.x, -t.y)).rgb;
  oCol = vec4(r / 16.0, 1);
}
#endif
