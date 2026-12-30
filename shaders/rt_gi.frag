// Непрямой свет и AO лучами (половинное разрешение), как Lumen в UE5: косинусные лучи, по умолчанию один на пиксель за кадр (Настройки проекта → Основы).
// Сначала короткий луч по экрану (буфер глубины): так видно то, чего нет в TLAS (трава, частицы) и мелкие щели; свет в его попадании —
// прошлый кадр. Не попал — луч по сцене: попадание — свет поверхности из мирового кэша (rc.glsl), а где кэша ещё нет — солнце с лучом тени,
// лампы и рассеянный свет в этой точке. Промах — небо. AO — по длине луча до попадания.
// Накопление по кадрам: 4 соседа прошлого кадра с проверкой глубины; у каждого пикселя — свой счёт накопленных кадров (новое место быстро
// набирает точность, старое держит её) и разброс яркости — по ним размывает следующий проход (atrous.frag).
// Выходы: 0 — AO, глубина, накоплено кадров, разброс; 1 — непрямой свет (rgb, уже с энергией окружения) и доля видимого неба (a).
#include "common.glsl"
#include "lighting.glsl"
vec3 rtSky(vec3 d);
#include "rt.glsl"
#include "rc.glsl"
layout(push_constant) uniform PC { int reset; float maxDist; float aoR; float pad; } pc;
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oAO; layout(location = 1) out vec4 oGI;
layout(set = 1, binding = 0) uniform sampler2D tPrevAO; layout(set = 1, binding = 1) uniform sampler2D tPrevGI;
layout(set = 1, binding = 2) uniform sampler2D gVel; layout(set = 1, binding = 5) uniform sampler2D gNrm; layout(set = 1, binding = 7) uniform sampler2D gDepth;
layout(set = 1, binding = 10) uniform samplerCube tEnv; layout(set = 1, binding = 3) uniform sampler2D tPrevCol;   // прошлый кадр (после TAA)
bool onScreen(vec2 uv) { return all(greaterThanEqual(uv, vec2(0))) && all(lessThanEqual(uv, vec2(1))); }
// рассеянный свет окружения по направлению: небо (кубкарта), цвет или ничего — как в освещении
vec3 skyL(vec3 d, float lod) { int m = int(uAmb.w + 0.5); return (m == 1 ? uAmb.rgb : m == 2 ? vec3(0) : textureLod(tEnv, d, lod).rgb) * uMisc.x; }
vec3 rtSky(vec3 d) { return skyL(d, 0.0); }
// луч по экрану: шаги гуще у начала; попадание — луч ушёл за поверхность в буфере глубины, но не глубже «толщины»
bool screenTrace(vec3 o, vec3 d, float maxT, float vd, float salt, out float tHit, out vec2 uvHit) {
  int S = int(uQ1.x + 0.5); float j = fract(ign(gl_FragCoord.xy + float(int(uJitter.z) % 8) * 7.31) + salt * 0.61803399); bool ortho = uJitter.w > 0.5;
  for (int i = 0; i < S; i++) {
    float u = (float(i) + j) / float(S); float t = maxT * u * u + 0.02;
    vec3 q = o + d * t; vec4 c = uViewProj * vec4(q, 1.0); if (c.w <= 1e-4) return false;
    vec2 uv = c.xy / c.w * 0.5 + 0.5; if (!onScreen(uv)) return false;
    float sd = textureLod(gDepth, uv, 0.0).r; if (sd <= 0.0) continue;   // небо
    float diff = (ortho ? viewDepth(q) : c.w) - linDepth(sd);
    if (diff > 0.01 + vd * 0.001 && diff < max(0.12, t * 0.6)) { tHit = t; uvHit = uv; return true; }
  }
  return false;
}
void main() {
  float dz = texture(gDepth, vUV).r; if (dz <= 0.0) { oAO = vec4(1, 1e6, 0, 0); oGI = vec4(0, 0, 0, 1); return; }
  vec3 P = worldFromDepth(vUV, dz); vec3 N = decodeN(texture(gNrm, vUV).xy); float vd = linDepth(dz);
  int n = max(int(uQ0.x + 0.5), 1); vec3 L = vec3(0); float sky = 0.0, ao = 0.0, mips = uAtmo.w;
  vec3 o = P + N * (0.02 + vd * 0.002);
  for (int i = 0; i < n; i++) {   // лучей на пиксель — из точных настроек; каждый со своим случайным направлением
    vec3 d = rtCosine(N, rtRand(gl_FragCoord.xy, 3.0 + float(i) * 17.0)); float tS; vec2 uvS;
    bool sHit = screenTrace(o, d, clamp(0.3 + vd * 0.03, 0.3, 2.0), vd, float(i), tS, uvS);
    RtHit h; if (sHit) { h.hit = false; h.t = tS; } else h = rtTrace(o, d, pc.maxDist);
    vec3 Li; float aoi = 1.0;
    if (sHit) {   // попадание по экрану: свет той точки в прошлом кадре (репроекция по её скорости)
      vec2 pu = uvS - textureLod(gVel, uvS, 0.0).xy;
      Li = pc.reset == 0 && onScreen(pu) ? textureLod(tPrevCol, pu, 0.0).rgb : skyL(-d, mips) * 0.25;
      aoi = pow(saturate(tS / max(pc.aoR, 0.05)), 0.6);
    } else if (!h.hit) { Li = skyL(d, mips * 0.6); sky += 1.0; }
    else {
      if (uTune.y < 0.0) Li = rtPath(h, pc.maxDist, float(i) * 170.0, gl_FragCoord.xy); else {
      int ci = rcOn() ? rcTouch(h.P, h.N, rtRand(gl_FragCoord.xy, 41.0 + float(i))) : -1; bool ready = rcReady(ci);
      if (ready && h.t > rcSize(h.P)) Li = h.em + h.alb * (rc[ci].dir + rc[ci].ind);   // вплотную к поверхности ячейка слишком крупная — там свет считается точно
      else {
        vec3 amb = skyL(h.N, mips); float ambK = 0.5;
        if (ready) { amb = rc[ci].ind; ambK = 1.0; }
        else if (pc.reset == 0) {   // точка попадания в прошлом кадре на экране — её непрямой свет (многократные отскоки)
          vec4 hc = uPrevViewProj * vec4(h.P, 1.0);
          if (hc.w > 0.0) { vec2 huv = hc.xy / hc.w * 0.5 + 0.5; float hd = uJitter.w > 0.5 ? viewDepth(h.P) : hc.w;
            if (onScreen(huv) && abs(textureLod(tPrevAO, huv, 0.0).g - hd) < 0.04 * hd + 0.1) { amb = textureLod(tPrevGI, huv, 0.0).rgb; ambK = 1.0; } }
        }
        Li = rtShadeHit(h, amb, ambK);
      } }
      aoi = pow(saturate(h.t / max(pc.aoR, 0.05)), 0.6);
    }
    L += min(Li, vec3(32.0)); ao += aoi;
  }
  L /= float(n); sky /= float(n); ao /= float(n);
  L = min(L, vec3(32.0));   // редкие очень яркие попадания не растекаются пятнами по истории
  float hist = 0.0, var = 0.0, l = luma(L);
  if (pc.reset == 0) {
    vec2 puv = vUV - texture(gVel, vUV).xy, sz = vec2(textureSize(tPrevAO, 0));
    if (onScreen(puv)) {
      vec2 st = puv * sz - 0.5, f = fract(st); ivec2 b = ivec2(floor(st)), mx = ivec2(sz) - 1; vec4 pcp = uPrevViewProj * vec4(P, 1.0); float pvd = uJitter.w > 0.5 ? vd : pcp.w, sw = 0.0;
      float tol = (0.02 + 0.04 / max(dot(N, uJitter.w > 0.5 ? -viewRay(vUV) : normalize(uCamPos.xyz - P)), 0.15)) * pvd + 0.02; vec4 ha = vec4(0), hg = vec4(0);
      for (int i = 0; i < 4; i++) {
        ivec2 q = clamp(b + ivec2(i & 1, i >> 1), ivec2(0), mx); vec4 a = texelFetch(tPrevAO, q, 0); if (abs(a.g - pvd) > tol) continue;
        float w = ((i & 1) == 1 ? f.x : 1.0 - f.x) * ((i >> 1) == 1 ? f.y : 1.0 - f.y) + 1e-3; ha += a * w; hg += texelFetch(tPrevGI, q, 0) * w; sw += w;
      }
      if (sw > 0.01) { ha /= sw; hg /= sw; hist = min(ha.b, uTune.z); float k = 1.0 / (hist + 1.0), dl = l - luma(hg.rgb);
        L = mix(hg.rgb, L, k); sky = mix(hg.a, sky, k); ao = mix(ha.r, ao, k); var = (1.0 - k) * (ha.a + k * dl * dl); }
    }
  }
  oAO = vec4(ao, vd, hist + 1.0, var); oGI = vec4(L, sky);
}
