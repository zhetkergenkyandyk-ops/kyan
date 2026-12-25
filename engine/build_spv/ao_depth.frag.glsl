#version 460
#extension GL_GOOGLE_include_directive : require
#define DEPTHONLY 1
#line 1
// SSAO в половинном разрешении: полусфера по нормали, 16 выборок; r — затенение, g — линейная глубина (для размытия и масштабирования)
#include "common.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 5) uniform sampler2D gNrm; layout(set = 1, binding = 7) uniform sampler2D gDepth;
#ifdef GI
// непрямой свет (SSGI): освещённые поверхности рядом (прошлый кадр, репроекция) подсвечивают точку — цветные отсветы
layout(set = 1, binding = 0) uniform sampler2D tPrev; layout(location = 1) out vec4 oGI;
#endif
void main() {
  float dz = texture(gDepth, vUV).r; if (dz <= 0.0) { oCol = vec4(1, 1e6, 0, 0); return; }
#ifdef DEPTHONLY
  oCol = vec4(1, linDepth(dz), 0, 0); return;   // AO выключено: только глубина половинного разрешения (для отражений)
#endif
  vec3 P = worldFromDepth(vUV, dz); vec3 N = decodeN(texture(gNrm, vUV).xy); float vd0 = linDepth(dz);
  float R = uSSAO.x; bool ortho = uJitter.w > 0.5;
  float j = ign(gl_FragCoord.xy + float(int(uJitter.z) % 8) * 7.1); float ang = j * 6.2831;
  vec3 T = normalize(abs(N.y) < 0.9 ? cross(N, vec3(0, 1, 0)) : cross(N, vec3(1, 0, 0))); vec3 B = cross(N, T);
  float occ = 0.0; int S = max(int(uQ2.x + 0.5), 1);
  for (int i = 0; i < S; i++) {
    float fi = (float(i) + j) / float(S); float a = ang + float(i) * 2.399963; float r = sqrt(fi);
    vec3 h = T * (cos(a) * r) + B * (sin(a) * r) + N * sqrt(max(0.0, 1.0 - r * r));
    vec3 s = P + N * 0.02 + h * R * (0.15 + 0.85 * fi * fi);
    vec4 c = uViewProj * vec4(s, 1.0); vec2 uv = c.xy / c.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1)))) continue;
    float sd = texture(gDepth, uv).r; if (sd <= 0.0) continue;
    float diff = (ortho ? viewDepth(s) : c.w) - linDepth(sd);
    occ += step(0.02, diff) * smoothstep(R * 2.0, 0.0, diff);
  }
  oCol = vec4(uSSAO.w > 0.5 ? pow(saturate(1.0 - occ / float(S) * uSSAO.y), uSSAO.z) : 1.0, vd0, 0, 0);
#ifdef GI
  // 12 направлений по косинусу, радиус больше, чем у AO; свет попавшей поверхности — из прошлого кадра
  vec3 gi = vec3(0); float RG = max(uGI.z, 0.5); int SG = max(int(uQ2.y + 0.5), 1);
  float jg = ign(gl_FragCoord.yx + float(int(uJitter.z) % 8) * 11.3); float ag = jg * 6.2831;
  for (int i = 0; i < SG; i++) {
    float fi = (float(i) + jg) / float(SG); float a = ag + float(i) * 2.399963; float r = sqrt(fi);
    vec3 h = T * (cos(a) * r) + B * (sin(a) * r) + N * sqrt(max(0.0, 1.0 - r * r));
    vec3 s = P + N * 0.03 + h * RG * (0.1 + 0.9 * fi);
    vec4 c = uViewProj * vec4(s, 1.0); vec2 uv = c.xy / c.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1)))) continue;
    float sd = texture(gDepth, uv).r; if (sd <= 0.0) continue;
    float diff = (ortho ? viewDepth(s) : c.w) - linDepth(sd);
    if (diff < 0.03 || diff > RG * 1.5) continue;                       // точка выборки не за поверхностью — света оттуда нет
    vec3 Ps = worldFromDepth(uv, sd); vec3 Ns = decodeN(texture(gNrm, uv).xy); vec3 dl = P - Ps; float dd = length(dl);
    float face = saturate(dot(Ns, dl / max(dd, 1e-4)));                // поверхность смотрит на нашу точку
    vec4 pc = uPrevViewProj * vec4(Ps, 1.0); vec2 puv = pc.xy / pc.w * 0.5 + 0.5;
    if (any(lessThan(puv, vec2(0))) || any(greaterThan(puv, vec2(1)))) continue;
    gi += min(textureLod(tPrev, puv, 0.0).rgb, vec3(16.0)) * face;
  }
  oGI = vec4(gi / float(SG) * uGI.y, 1.0);
#endif
}
