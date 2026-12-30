// Отражения лучами (половинное разрешение): направление — по видимым нормалям GGX (шероховатость), по умолчанию один луч на пиксель за кадр (Настройки проекта → Основы).
// Попадание — свет поверхности (свечение, солнце с лучом тени, лампы, непрямой свет этого кадра, если точка на экране), промах — небо.
// Накопление: гладкие — почти без истории (отражение не тянется шлейфом), шероховатые — дольше (меньше шума).
// Выход: rgb — отражённый свет (с энергией отражений), a — глубина (проверка истории и масштабирование до полного разрешения).
#include "common.glsl"
#include "lighting.glsl"
vec3 rtSky(vec3 d);
#include "rt.glsl"
#include "rc.glsl"
layout(push_constant) uniform PC { int reset; float maxDist; float pad0, pad1; } pc;
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol; layout(location = 1) out vec4 oAux;   // oAux: накоплено кадров, разброс яркости, шероховатость
layout(set = 1, binding = 0) uniform sampler2D tPrev; layout(set = 1, binding = 1) uniform sampler2D tGI; layout(set = 1, binding = 3) uniform sampler2D tAOD;
layout(set = 1, binding = 2) uniform sampler2D gVel; layout(set = 1, binding = 5) uniform sampler2D gNrm; layout(set = 1, binding = 7) uniform sampler2D gDepth;
layout(set = 1, binding = 10) uniform samplerCube tEnv; layout(set = 1, binding = 4) uniform sampler2D tPrevAux;
bool onScreen(vec2 uv) { return all(greaterThanEqual(uv, vec2(0))) && all(lessThanEqual(uv, vec2(1))); }
vec3 skyL(vec3 d, float lod) { int m = int(uAmb.w + 0.5); return (m == 1 ? uAmb.rgb : m == 2 ? vec3(0) : textureLod(tEnv, d, lod).rgb) * uMisc.x; }   // рассеянный свет окружения
vec3 rtSky(vec3 d) { return skyL(d, 0.0); }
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
  float dz = texture(gDepth, vUV).r; if (dz <= 0.0) { oCol = vec4(0, 0, 0, 1e6); oAux = vec4(0); return; }
  vec4 nn = texture(gNrm, vUV); float rough = nn.z, vd = linDepth(dz);
  if (rough > uQ1.y) { oCol = vec4(0, 0, 0, vd); oAux = vec4(0, 0, 1, 0); return; }   // шероховатым хватает кубкарты (и непрямого света)
  vec3 P = worldFromDepth(vUV, dz); vec3 N = decodeN(nn.xy); vec3 V = uJitter.w > 0.5 ? -viewRay(vUV) : normalize(uCamPos.xyz - P);
  vec3 T = normalize(abs(N.y) < 0.99 ? cross(N, vec3(0, 1, 0)) : cross(N, vec3(1, 0, 0))), B = cross(N, T);
  int n = max(int(uQ0.y + 0.5), 1); float mips = uAtmo.w; vec3 L = vec3(0); float far = 0.0;
  if (rough <= 0.04) n = 1;   // зеркало: все лучи одинаковые
  for (int i = 0; i < n; i++) {
    vec3 H = N;
    if (rough > 0.04) { vec3 Ht = sampleVNDF(vec3(dot(V, T), dot(V, B), max(dot(V, N), 1e-3)), max(rough * rough, 0.002), rtRand(gl_FragCoord.xy, 11.0 + float(i) * 17.0)); H = T * Ht.x + B * Ht.y + N * Ht.z; }
    vec3 R = reflect(-V, H); if (dot(R, N) <= 0.0) R = reflect(-V, N);
    RtHit h = rtTrace(P + N * (0.02 + vd * 0.002), R, pc.maxDist);
    vec3 Li;
    if (!h.hit) Li = textureLod(tEnv, R, sqrt(rough) * mips * 0.5).rgb;
    else {
      vec3 amb = skyL(h.N, mips); float ambK = 0.5; int ci = rcOn() ? rcTouch(h.P, h.N, rtRand(gl_FragCoord.xy, 43.0 + float(i))) : -1; bool ready = rcReady(ci);
      if (ready) { amb = rc[ci].ind; ambK = 1.0; }
      vec4 hc = uViewProj * vec4(h.P, 1.0);   // точка попадания на экране этого кадра — её непрямой свет (уже посчитан)
      if (hc.w > 0.0) { vec2 huv = hc.xy / hc.w * 0.5 + 0.5; float hd = uJitter.w > 0.5 ? viewDepth(h.P) : hc.w;
        if (onScreen(huv) && abs(textureLod(tAOD, huv, 0.0).g - hd) < 0.04 * hd + 0.1) { amb = textureLod(tGI, huv, 0.0).rgb; ambK = 1.0; } }
      Li = uTune.y < 0.0 ? rtPath(h, pc.maxDist, float(i) * 170.0, gl_FragCoord.xy) : ready && rough > 0.3 && h.t > rcSize(h.P) ? h.em + h.alb * (rc[ci].dir + rc[ci].ind) : rtShadeHit(h, amb, ambK);   // матовым хватает света из кэша, в гладких тени видны чётко
    }
    L += min(Li * uMisc.y, vec3(64.0)); far += h.hit ? h.t : 1e3;
  }
  L /= float(n); far /= float(n);
  float hist = 0.0, var = 0.0, l = luma(L), most = rough <= 0.04 ? 0.67 : mix(3.0, uTune.z, saturate((rough - 0.04) / 0.3));   // сколько кадров копить: зеркало — почти без истории
  if (pc.reset == 0) {
    vec2 puv = vUV - texture(gVel, vUV).xy, sz = vec2(textureSize(tPrev, 0)); vec4 pcp = uPrevViewProj * vec4(P, 1.0); float pvd = uJitter.w > 0.5 ? vd : pcp.w;
    if (rough < 0.25 && uJitter.w < 0.5 && distance(puv, pcp.xy / pcp.w * 0.5 + 0.5) < 0.5 / sz.x) {   // гладкое неподвижное: отражение сдвигается, как предмет за зеркалом
      vec4 q = uPrevViewProj * vec4(P - V * far, 1.0); puv = mix(q.xy / max(q.w, 1e-4) * 0.5 + 0.5, puv, smoothstep(0.1, 0.25, rough)); }
    if (onScreen(puv)) {
      vec2 st = puv * sz - 0.5, f = fract(st); ivec2 b = ivec2(floor(st)), mx = ivec2(sz) - 1; vec4 hc = vec4(0), hx = vec4(0); float sw = 0.0, tol = (0.02 + 0.04 / max(dot(N, V), 0.15)) * pvd + 0.02;
      for (int i = 0; i < 4; i++) {
        ivec2 q = clamp(b + ivec2(i & 1, i >> 1), ivec2(0), mx); vec4 a = texelFetch(tPrev, q, 0), x = texelFetch(tPrevAux, q, 0); if (abs(a.a - pvd) > tol || abs(x.z - rough) > 0.15) continue;
        float w = ((i & 1) == 1 ? f.x : 1.0 - f.x) * ((i >> 1) == 1 ? f.y : 1.0 - f.y) + 1e-3; hc += a * w; hx += x * w; sw += w;
      }
      if (sw > 0.01) { hc /= sw; hx /= sw; hist = min(hx.x, most); float m = luma(hc.rgb);
        if (hist > 3.0 && l > m * 12.0 + 0.5) { L *= (m * 12.0 + 0.5) / l; l = m * 12.0 + 0.5; }   // редкая яркая искра не остаётся в истории пятном
        float k = 1.0 / (hist + 1.0), dl = l - m; L = mix(hc.rgb, L, k); var = (1.0 - k) * (hx.y + k * dl * dl); }
    }
  }
  oCol = vec4(L, vd); oAux = vec4(hist + 1.0, var, rough, 0);
}
