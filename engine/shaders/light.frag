// Отложенное освещение Quanta: направленный свет с каскадными тенями (PCSS) и контактными тенями (вариант RT — тени лучами),
// точечные и прожекторные огни (кластеры: каждый пиксель перебирает только огни своего кластера) с тенями из атласа,
// окружение (предфильтрованная кубкарта неба: рассеянный свет и отражения), SSAO, SSR, туман, объёмный туман (фроксели), фон.
#include "common.glsl"
#include "atmosphere.glsl"
#include "sky.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 4) uniform sampler2D gAlb; layout(set = 1, binding = 5) uniform sampler2D gNrm; layout(set = 1, binding = 6) uniform sampler2D gEm;
layout(set = 1, binding = 7) uniform sampler2D gDepth;
layout(set = 1, binding = 10) uniform samplerCube tEnv; layout(set = 1, binding = 11) uniform sampler2D tAO; layout(set = 1, binding = 12) uniform sampler2D tSSR;
layout(set = 1, binding = 17) uniform sampler3D tNoise; layout(set = 1, binding = 18) uniform sampler2D tClouds;   // шум облаков и панорама облаков
#include "clouds.glsl"
#include "lighting.glsl"
#include "vsm.glsl"
#ifdef RT
#include "rt.glsl"
// тень солнца лучом: направление — случайная точка диска солнца (угловой размер), один луч на пиксель — полутень копит TAA
float rtSunShadow(vec3 P, vec3 Nb, float vd, vec2 px) {
  vec3 L = uSunDir.xyz; int n = max(int(uQ0.z + 0.5), 1); float vis = 0.0;   // лучей тени на пиксель — из точных настроек
  vec3 T = normalize(abs(L.y) < 0.99 ? cross(L, vec3(0, 1, 0)) : cross(L, vec3(1, 0, 0))), B = cross(L, T);
  for (int i = 0; i < n; i++) {
    vec2 xi = rtRand(px, float(i) * 17.0);
    float r = sqrt(xi.x) * uShadowP.w * 0.5, a = xi.y * 6.2831853;
    vec3 d = normalize(L + (T * cos(a) + B * sin(a)) * r);
    vis += rtVis(P + Nb * (0.01 + vd * 0.0015), d, 1e4, RT_SHADOW);
  }
  return vis / float(n);
}
// тень лампы лучом к случайной точке источника: шар — диск его радиуса поперёк направления, площадной — точка прямоугольника.
// Один луч на пиксель, полутень копит TAA. У самой лампы луч не проверяется — её плафон не заслоняет свет
float rtLampShadow(Light Lt, vec3 P, vec3 N, float vd, vec2 px, float salt) {
  vec3 o = P + N * (0.01 + vd * 0.0015); int n = max(int(uQ0.z + 0.5), 1); float vis = 0.0;
  for (int i = 0; i < n; i++) {
    vec2 xi = rtRand(px, 7.0 + salt + float(i) * 17.0); vec3 Lp = Lt.posRange.xyz; float skip;
    if (lampRect(Lt)) { Lp += Lt.axX.xyz * (xi.x * 2.0 - 1.0) + Lt.axY.xyz * (xi.y * 2.0 - 1.0); skip = 0.02; }
    else {
      vec3 w = normalize(Lp - o); vec3 t = normalize(abs(w.y) < 0.99 ? cross(w, vec3(0, 1, 0)) : cross(w, vec3(1, 0, 0))), b = cross(w, t);
      float R = max(Lt.axX.w, 0.0), rr = sqrt(xi.x) * R, a = xi.y * 6.2831853; Lp += (t * cos(a) + b * sin(a)) * rr; skip = max(R, 0.06) + 0.02;
    }
    vec3 dl = Lp - o; float dist = length(dl);
    vis += dist <= skip + 0.02 ? 1.0 : rtVis(o, dl / dist, dist - skip, RT_SHADOW);
  }
  return vis / float(n);
}
#endif
// контактные тени: короткий луч к солнцу по буферу глубины — мелкие детали, которые карта теней не различает
float contactShadow(vec3 P, vec3 N, vec3 L, float vd, vec2 px) {
  bool ortho = uJitter.w > 0.5;
  float len = clamp(vd * 0.05, 0.08, 1.2) * uQ1.w; int S = max(int(uQ1.z + 0.5), 1);
  float j = ign(px + float(int(uJitter.z) % 8) * 13.7);
  vec3 o = P + N * (0.004 + vd * 0.0015);
  vec4 c0 = uViewProj * vec4(o, 1.0), dc = uViewProj * vec4(L, 0.0);   // точка луча в отсечении линейна по t
  float v0 = viewDepth(o), dv = -(uView * vec4(L, 0.0)).z;
  for (int i = 0; i < S; i++) {
    float t = (float(i) + j) / float(S); t = t * t * len;
    vec4 c = c0 + dc * t; vec2 uv = c.xy / c.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1)))) break;
    float sd = texture(gDepth, uv).r; if (sd <= 0.0) continue;
    float diff = (ortho ? v0 + dv * t : c.w) - linDepth(sd);
    float th = 0.04 + vd * 0.012;
    if (diff > 0.01 + vd * 0.0008 && diff < th) return mix(0.0, 1.0, smoothstep(0.6, 1.0, t / len));
  }
  return 1.0;
}
// AO из половинного разрешения: 4 соседа с весами по глубине (края объектов не размываются)
float aoAt(vec2 uv, float vd) {
  if (uFx.w < 0.5) return texture(tAO, uv).r;
  vec2 sz = vec2(textureSize(tAO, 0)); vec2 f = fract(uv * sz - 0.5);
  vec4 a = textureGather(tAO, uv, 0), z = textureGather(tAO, uv, 1);
  vec4 w = vec4((1.0 - f.x) * f.y, f.x * f.y, f.x * (1.0 - f.y), (1.0 - f.x) * (1.0 - f.y)) + 1e-3;
  w *= exp(-abs(z - vd) / (0.03 * vd + 0.03));
  float sw = dot(w, vec4(1)); return sw > 1e-4 ? dot(a, w) / sw : dot(a, vec4(0.25));
}
layout(set = 1, binding = 19) uniform sampler2D tGI;
// картинки половинного разрешения (отражения, непрямой свет): 4 соседа с весами по глубине (глубина — в AO.g)
vec4 upHalf(sampler2D tSSR, vec2 uv, float vd) {
  vec2 sz = vec2(textureSize(tSSR, 0)); vec2 st = uv * sz - 0.5; vec2 f = fract(st); ivec2 b = ivec2(floor(st)), mx = ivec2(sz) - 1;
  vec4 z = textureGather(tAO, uv, 1);
  vec4 w = vec4((1.0 - f.x) * f.y, f.x * f.y, f.x * (1.0 - f.y), (1.0 - f.x) * (1.0 - f.y)) + 1e-3;
  w *= exp(-abs(z - vd) / (0.03 * vd + 0.03)); float sw = dot(w, vec4(1)); if (sw < 1e-4) w = vec4(0.25); else w /= sw;
  return texelFetch(tSSR, clamp(b + ivec2(0, 1), ivec2(0), mx), 0) * w.x + texelFetch(tSSR, clamp(b + ivec2(1, 1), ivec2(0), mx), 0) * w.y
       + texelFetch(tSSR, clamp(b + ivec2(1, 0), ivec2(0), mx), 0) * w.z + texelFetch(tSSR, clamp(b, ivec2(0), mx), 0) * w.w;
}
void main() {
  vec2 px = gl_FragCoord.xy; float dz = texture(gDepth, vUV).r; vec3 cam = uCamPos.xyz;
  int dbg = int(uMisc.w + 0.5);
  if (dz <= 0.0) {   // фон
    vec3 rd = viewRay(vUV);
    vec3 c = skyColor(rd, true);
    if (uCloud1.w > 0.5 && rd.y > 0.0) { vec4 cl = textureLod(tClouds, cloudUV(rd), 0.0); c = c * cl.a + cl.rgb; }
    if (uFogCol.w > 0.5) c = mix(c, applyFog(c, cam + rd * 3000.0, cam), 1.0 - smoothstep(-0.02, 0.32, rd.y));   // туман у горизонта, зенит чистый
    if (uVolZ.w > 0.5) { vec4 vl = volAt(vUV, 1e9); c = c * vl.a + vl.rgb; }
    oCol = vec4(c, 1.0); return;
  }
  vec3 P = worldFromDepth(vUV, dz); vec3 V = uJitter.w > 0.5 ? -viewRay(vUV) : normalize(cam - P); float vd = linDepth(dz);
  vec4 A = texture(gAlb, vUV), Nn = texture(gNrm, vUV), E = texture(gEm, vUV);
  if (E.a > 0.5) { oCol = vec4(E.rgb, 1.0); return; }   // без освещения
  vec3 alb = A.rgb; float matAO = A.a; vec3 N = decodeN(Nn.xy); float rough = Nn.z, metal = Nn.w;
  if (dbg == 1) { oCol = vec4(alb, 1); return; }
  if (dbg == 2) { oCol = vec4(N * 0.5 + 0.5, 1); return; }
  if (dbg == 7) { oCol = vec4(alb * (0.25 + 0.75 * max(dot(N, V), 0.0)), 1); return; }   // кластеры: цвет и форма
  { float nvR = dot(N, V); if (nvR < 0.05) N = normalize(N + V * (0.05 - nvR)); }
  float ao = (uSSAO.w > 0.5 ? aoAt(vUV, vd) : 1.0);
  float a = max(rough * rough, 0.002);
  vec3 f0 = mix(vec3(0.04), alb, metal); vec3 diffC = alb * (1.0 - metal);
  if (dbg == 3) { diffC = vec3(0.6); f0 = vec3(0.04); }
  float nv = max(dot(N, V), 1e-3);
  vec2 ab = envBRDF(nv, rough); vec3 ms = 1.0 + f0 * (1.0 / max(ab.x + ab.y, 1e-3) - 1.0);   // энергия многократного рассеяния бликов
  vec3 col = vec3(0);
  // солнце
  bool foliage = E.a > 0.1;   // листва и трава: тонкие, свет проходит насквозь
  if (dbg == 6) {   // виртуальные тени: уровень страницы (цвет), красный — страница ещё не готова (тень из каскадов)
    if (uVsm.w < 0.5 || uSunDir.w < 0.5) { oCol = vec4(vec3(0.25), 1); return; }
    int vl = vsmLevel(vsmLS(P).xy, vd); float s = 0.0;   // отвёрнутые от солнца — в тени (страницы для них не нужны)
    if (dot(N, uSunDir.xyz) > 0.0 || foliage) s = vd <= uSplits.w ? vsmShadow(P, foliage ? uSunDir.xyz : N, vd, px, vl) : 1.0;
    if (s >= 0.0) s *= vsmDynShadow(P, foliage ? uSunDir.xyz : N, px);
    vec3 lc = 0.55 + 0.45 * cos(6.2831 * (float(vl) / 10.0 + vec3(0.0, 0.33, 0.67)));
    oCol = vec4(s < 0.0 ? vec3(1, 0, 0) : lc * (0.2 + 0.8 * s), 1); return;
  }
  if (uSunCol.w > 0.5) {
    float sh = 1.0; float nl = dot(N, uSunDir.xyz);
#ifdef RT
    if (uRT.x > 0.5) { if (uSunDir.w > 0.5 && (nl > 0.0 || foliage)) sh = rtSunShadow(P, foliage ? uSunDir.xyz : N, vd, px); }   // тень лучом вместо карт теней
    else
#endif
    if (uSunDir.w > 0.5 && (nl > 0.0 || foliage)) {
      vec3 Ns = foliage ? uSunDir.xyz : N; float vs = -1.0; int vl = 0;
      if (uVsm.w > 0.5 && vd <= uSplits.w) vs = vsmShadow(P, Ns, vd, px, vl);   // виртуальные тени неподвижного; страницы нет — каскады
      sh = vs >= 0.0 ? vs : shadowAt(P, Ns, vd, px);
      if (uVsm.w > 0.5 && sh > 0.0) sh *= vsmDynShadow(P, Ns, px);   // подвижные объекты у камеры — своя карта на кадр
    }
    if (uFx.x > 0.5 && sh > 0.02 && nl > 0.0) sh *= contactShadow(P, N, uSunDir.xyz, vd, px);
    if (uCloud1.z > 0.5 && sh > 0.0) sh *= cloudShadow(P);   // тени облаков бегут по земле
    col += shadeEx(N, V, uSunDir.xyz, diffC, f0, a, rough, uSunCol.rgb, ms, matAO) * sh;
    if (foliage) {   // просвет: мягкий свет с обратной стороны и яркий ореол против солнца
      float back = saturate(0.35 - nl) * 0.55 + pow(saturate(dot(-V, uSunDir.xyz)), 4.0) * 0.9;
      vec3 through = mix(diffC, diffC * diffC / max(max(diffC.r, max(diffC.g, diffC.b)), 0.02), 0.5) * vec3(1.12, 1.08, 0.75);   // лист на просвет теплее и насыщеннее
      col += through * uSunCol.rgb * ((0.25 + 0.75 * sh) * back / PI);
    }
  }
  // огни своего кластера
  int tX = int(uCluster.x), tY = int(uCluster.y);
  int cx = min(int(px.x) / 32, tX - 1), cy = min(int(px.y) / 32, tY - 1), cs = clamp(int(log2(max(vd, 1e-4)) * uCluster.z + uCluster.w), 0, 15);
  uint hdr = clu[(cs * tY + cy) * tX + cx]; uint off = hdr >> 8u, cnt = hdr & 255u;
  for (uint k = 0u; k < cnt; k++) {
    Light Lt = lights[clu[off + k]]; vec3 dl = Lt.posRange.xyz - P; float d2 = dot(dl, dl); float r = Lt.posRange.w; if (d2 > r * r) continue;
    float d = sqrt(d2); vec3 l = dl / max(d, 1e-4);
    vec3 c;   // вклад без тени: сначала свет (дёшево), тень — только если он есть
    if (lampRect(Lt)) c = rectLight(Lt, P, N, V, diffC, f0, rough, matAO);
    else { float att = lampFalloff(Lt, d2) * lampCone(Lt, l); if (att <= 0.0) continue; c = shadeSphere(N, V, dl, Lt.axX.w, diffC, f0, a, rough, Lt.color.rgb * att, ms, matAO); }
    if (max(c.r, max(c.g, c.b)) <= 0.0) continue;
#ifdef RT
    if (uRT.x > 0.5) { if (Lt.params.w > -0.75) c *= rtLampShadow(Lt, P, N, vd, px, float(k)); }   // все лампы с тенью, без атласа
    else
#endif
    if (Lt.params.w > -0.5) c *= pointShadow(Lt, P, N, l, d, px);
    col += c;
  }
  // окружение
  vec3 R = reflect(-V, N);
  vec3 aoMB = max(vec3(ao * matAO), ((ao * matAO * (2.0404 * alb - 0.3324) + (-4.7951 * alb + 0.6417)) * ao * matAO + (2.7552 * alb + 0.6903)) * ao * matAO);
  if (foliage) aoMB = mix(vec3(1.0), aoMB, 0.6);   // в кроне свет рассеивается: щели не чернеют
  float mips = uAtmo.w;
  vec3 irr; int ambMode = int(uAmb.w + 0.5);
  if (ambMode == 1) irr = uAmb.rgb; else if (ambMode == 2) irr = vec3(0); else irr = textureLod(tEnv, N, mips).rgb;
  bool vx = uVx.w > 0.5; vec4 vg = vec4(0);
#ifdef RT
  // непрямой свет лучами: отскоки, небо и затенение уже в нём (a — доля видимого неба); AO — только для отражений
  if (uRT.z > 0.5) { vx = true; vg = upHalf(tGI, vUV, vd);
    vec3 maoMB = max(vec3(matAO), ((matAO * (2.0404 * alb - 0.3324) + (-4.7951 * alb + 0.6417)) * matAO + (2.7552 * alb + 0.6903)) * matAO);
    col += diffC * vg.rgb * maoMB; } else
#endif
  if (vx) { vg = upHalf(tGI, vUV, vd); col += diffC * vg.rgb * aoMB; }   // объёмный GI: отскоки и видимое небо (уже с энергией окружения)
  else col += diffC * irr * uMisc.x * aoMB;
  if (uGI.x > 0.5) col += diffC * upHalf(tGI, vUV, vd).rgb * matAO;   // отсветы соседних поверхностей
  // оклюзия отражений (Лагард): кубкарта неба не должна светиться в щелях и складках — по AO и шероховатости;
  // отражения SSR и лучами уже знают, что видно, — их не затеняем второй раз
  float specOcc = saturate(pow(nv + ao * matAO, exp2(-16.0 * rough - 1.0)) - 1.0 + ao * matAO);
  vec3 envS = textureLod(tEnv, R, sqrt(rough) * mips).rgb * uMisc.y;
  if (vx) envS = mix(envS, vg.rgb * uMisc.y, saturate(1.0 - vg.a) * 0.85);   // в закрытом месте небо не отражается: вместо него — свет вокруг
  envS *= specOcc;
  vec3 fss = f0 * ab.x + ab.y;
#ifdef RT
  if (uRT.y > 0.5) { vec4 s = upHalf(tSSR, vUV, vd); envS = mix(envS, s.rgb * mix(1.0, specOcc, 0.35), smoothstep(0.75, 0.45, rough)); } else   // отражения лучами (a — глубина)
#endif
  if (uSSR.x > 0.5) { vec4 s = upHalf(tSSR, vUV, vd); envS = mix(envS, s.rgb * mix(1.0, specOcc, 0.35), s.a * smoothstep(0.75, 0.35, rough)); }
  col += envS * fss * ms;   // многократное рассеяние (энергия не теряется на металлах)
  col += E.rgb;
  if (dbg == 4) { oCol = vec4(vec3(ao * matAO), 1); return; }
  if (dbg == 5) { oCol = vec4(vx ? vg.rgb : irr * uMisc.x, 1); return; }   // непрямой свет
  col = applyFog(col, P, cam);
  if (uVolZ.w > 0.5) { vec4 vl = volAt(vUV, vd); col = col * vl.a + vl.rgb; }
  oCol = vec4(col, 1.0);
}

