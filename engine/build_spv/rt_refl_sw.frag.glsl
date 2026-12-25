#version 460
#extension GL_GOOGLE_include_directive : require
#define SWRT 1
#line 1
// Отражения лучами (половинное разрешение): направление — по видимым нормалям GGX (шероховатость), по умолчанию один луч на пиксель за кадр (Настройки проекта → Основы).
// Попадание — свет поверхности (свечение, солнце с лучом тени, лампы, непрямой свет этого кадра, если точка на экране), промах — небо.
// Накопление: гладкие — почти без истории (отражение не тянется шлейфом), шероховатые — дольше (меньше шума).
// Выход: rgb — отражённый свет (с энергией отражений), a — глубина (проверка истории и масштабирование до полного разрешения).
#include "common.glsl"
#include "lighting.glsl"
#include "rt.glsl"
layout(push_constant) uniform PC { int reset; float maxDist; float pad0, pad1; } pc;
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tPrev; layout(set = 1, binding = 1) uniform sampler2D tGI; layout(set = 1, binding = 3) uniform sampler2D tAOD;
layout(set = 1, binding = 2) uniform sampler2D gVel; layout(set = 1, binding = 5) uniform sampler2D gNrm; layout(set = 1, binding = 7) uniform sampler2D gDepth;
layout(set = 1, binding = 10) uniform samplerCube tEnv;
bool onScreen(vec2 uv) { return all(greaterThanEqual(uv, vec2(0))) && all(lessThanEqual(uv, vec2(1))); }
vec3 skyL(vec3 d, float lod) { int m = int(uAmb.w + 0.5); return (m == 1 ? uAmb.rgb : m == 2 ? vec3(0) : textureLod(tEnv, d, lod).rgb) * uMisc.x; }   // рассеянный свет окружения
// видимые нормали GGX (Heitz 2018): Ve — направление на камеру в базисе нормали (z — нормаль)
vec3 sampleVNDF(vec3 Ve, float a, vec2 u) {
  vec3 Vh = normalize(vec3(a * Ve.x, a * Ve.y, Ve.z)); float l2 = Vh.x * Vh.x + Vh.y * Vh.y;
  vec3 T1 = l2 > 0.0 ? vec3(-Vh.y, Vh.x, 0.0) * inversesqrt(l2) : vec3(1, 0, 0), T2 = cross(Vh, T1);
  float r = sqrt(u.x), ph = 6.2831853 * u.y, t1 = r * cos(ph), t2 = r * sin(ph), s = 0.5 * (1.0 + Vh.z);
  t2 = (1.0 - s) * sqrt(max(0.0, 1.0 - t1 * t1)) + s * t2;
  vec3 Nh = t1 * T1 + t2 * T2 + sqrt(max(0.0, 1.0 - t1 * t1 - t2 * t2)) * Vh;
  return normalize(vec3(a * Nh.x, a * Nh.y, max(0.0, Nh.z)));
}
void main() {
  float dz = texture(gDepth, vUV).r; if (dz <= 0.0) { oCol = vec4(0, 0, 0, 1e6); return; }
  vec4 nn = texture(gNrm, vUV); float rough = nn.z, vd = linDepth(dz);
  if (rough > uQ1.y) { oCol = vec4(0, 0, 0, vd); return; }   // шероховатым хватает кубкарты (и непрямого света)
  vec3 P = worldFromDepth(vUV, dz); vec3 N = decodeN(nn.xy); vec3 V = uJitter.w > 0.5 ? -viewRay(vUV) : normalize(uCamPos.xyz - P);
  vec3 T = normalize(abs(N.y) < 0.99 ? cross(N, vec3(0, 1, 0)) : cross(N, vec3(1, 0, 0))), B = cross(N, T);
  int n = max(int(uQ0.y + 0.5), 1); float mips = uAtmo.w; vec3 L = vec3(0);
  if (rough <= 0.04) n = 1;   // зеркало: все лучи одинаковые
  for (int i = 0; i < n; i++) {
    vec3 H = N;
    if (rough > 0.04) { vec3 Ht = sampleVNDF(vec3(dot(V, T), dot(V, B), max(dot(V, N), 1e-3)), max(rough * rough, 0.002), rtRand(gl_FragCoord.xy, 11.0 + float(i) * 17.0)); H = T * Ht.x + B * Ht.y + N * Ht.z; }
    vec3 R = reflect(-V, H); if (dot(R, N) <= 0.0) R = reflect(-V, N);
    RtHit h = rtTrace(P + N * (0.02 + vd * 0.002), R, pc.maxDist);
    vec3 Li;
    if (!h.hit) Li = textureLod(tEnv, R, sqrt(rough) * mips * 0.5).rgb;
    else {
      vec3 amb = skyL(h.N, mips); float ambK = 0.5;
      vec4 hc = uViewProj * vec4(h.P, 1.0);   // точка попадания на экране этого кадра — её непрямой свет (уже посчитан)
      if (hc.w > 0.0) { vec2 huv = hc.xy / hc.w * 0.5 + 0.5; float hd = uJitter.w > 0.5 ? viewDepth(h.P) : hc.w;
        if (onScreen(huv) && abs(textureLod(tAOD, huv, 0.0).g - hd) < 0.04 * hd + 0.1) { amb = textureLod(tGI, huv, 0.0).rgb; ambK = 1.0; } }
      Li = rtShadeHit(h, amb, ambK);
    }
    L += min(Li * uMisc.y, vec3(64.0));
  }
  L /= float(n);
  if (pc.reset == 0) {
    vec2 puv = vUV - texture(gVel, vUV).xy;
    if (onScreen(puv)) {
      vec4 ph = textureLod(tPrev, puv, 0.0); vec4 pcp = uPrevViewProj * vec4(P, 1.0); float pvd = uJitter.w > 0.5 ? vd : pcp.w;
      if (abs(ph.a - pvd) < 0.05 * pvd + 0.05) L = mix(ph.rgb, L, uQ0.w > 0.0 ? max(uQ0.w, 0.6 * step(rough, 0.04)) : mix(0.6, 0.12, saturate(rough / 0.4)));
    }
  }
  oCol = vec4(L, vd);
}
