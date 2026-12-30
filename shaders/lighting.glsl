// Общее освещение (отложенное и прямое — для прозрачных): тени солнца, лампы кластеров, BRDF, туман, объёмный туман.
// Нужны привязки: 8/9 — каскады теней, 15 — атлас теней ламп (кроме FORWARD), 16 — фроксели, 26/27 — огни и кластеры.
// Таблицы LTC (площадной свет) и глубина атласа ламп (мягкие тени PCSS) — в bindless, номера — в uLtc.
layout(set = 1, binding = 8) uniform sampler2DArrayShadow tShadow; layout(set = 1, binding = 9) uniform sampler2DArray tShadowD;
#ifndef FORWARD
layout(set = 1, binding = 15) uniform sampler2DArrayShadow tPShadow;
#endif
#include "lights.glsl"
layout(std430, set = 1, binding = 27) readonly buffer Clusters { uint clu[]; };      // заголовки кластеров (смещение << 8 | число), затем индексы огней
#ifndef FORWARD
layout(std430, set = 1, binding = 24) readonly buffer PShadowM { mat4 psm[]; };      // матрицы граней атласа теней ламп
#endif

const vec2 POISSON[16] = vec2[](vec2(-0.94201624, -0.39906216), vec2(0.94558609, -0.76890725), vec2(-0.094184101, -0.92938870), vec2(0.34495938, 0.29387760),
  vec2(-0.91588581, 0.45771432), vec2(-0.81544232, -0.87912464), vec2(-0.38277543, 0.27676845), vec2(0.97484398, 0.75648379), vec2(0.44323325, -0.97511554),
  vec2(0.53742981, -0.47373420), vec2(-0.26496911, -0.41893023), vec2(0.79197514, 0.19090188), vec2(-0.24188840, 0.99706507), vec2(-0.81409955, 0.91437590),
  vec2(0.19984126, 0.78641367), vec2(0.14383161, -0.14100790));

float shadowAt(vec3 P, vec3 N, float vd, vec2 px) {
  int ci = vd < uSplits.x ? 0 : vd < uSplits.y ? 1 : vd < uSplits.z ? 2 : vd < uSplits.w ? 3 : 4;
  if (ci > 3) return 1.0;
  float texel = uShadowP.x; float wsTex = 2.0 / length(vec3(uShadow[ci][0][0], uShadow[ci][1][0], uShadow[ci][2][0]));
  float nlS = saturate(dot(N, uSunDir.xyz));
  float slopeB = 1.0 + 3.0 * (1.0 - nlS);
  vec3 Pb = P + N * wsTex * texel * 1.8 * slopeB * uShadowP.z + uSunDir.xyz * wsTex * texel * 1.2 * uShadowP.z;
  vec4 s = uShadow[ci] * vec4(Pb, 1.0); vec3 sc = s.xyz / s.w; sc.xy = sc.xy * 0.5 + 0.5;
  if (any(lessThan(sc.xy, vec2(0.002))) || any(greaterThan(sc.xy, vec2(0.998)))) return 1.0;
  // поворот узора меняется от кадра к кадру — TAA накапливает выборки, поэтому дальним каскадам хватает 8
  // (две ветки с постоянным числом выборок: циклы разворачиваются, узор — константы)
  float ang = ign(px + float(int(uJitter.z) % 8) * 5.588) * 6.2831; mat2 rot = mat2(cos(ang), sin(ang), -sin(ang), cos(ang));
  float rad = 1.5 * texel; float acc = 0.0, sh;
  if (ci == 0) {
    if (uShadowP.y > 0.5) {   // PCSS: ширина полутени по средней глубине заслоняющих
      float sum = 0.0, cnt = 0.0; float sr = uShadowP.w * 4.0 / wsTex;
      for (int i = 0; i < 8; i++) { float d = texture(tShadowD, vec3(sc.xy + rot * POISSON[i] * sr, 0.0)).r; if (d < sc.z) { sum += d; cnt += 1.0; } }
      if (cnt < 0.5) return 1.0;
      float zr = (sc.z - sum / cnt) / length(vec3(uShadow[0][0][2], uShadow[0][1][2], uShadow[0][2][2]));
      rad = clamp(zr * uShadowP.w / wsTex, texel * 1.2, texel * 14.0);
    }
    int nt = clamp(int(uQ2.z + 0.5), 1, 16), st = 16 / nt;   // выборок сглаживания — из точных настроек
    for (int i = 0; i < nt; i++) acc += texture(tShadow, vec4(sc.xy + rot * POISSON[i * st] * rad, 0.0, sc.z));
    sh = acc / float(nt);
  } else {
    float lay = float(ci);
    if (uShadowP.y > 0.5) {
      float sum = 0.0, cnt = 0.0; float sr = uShadowP.w * 4.0 / wsTex;
      for (int i = 0; i < 5; i++) { float d = texture(tShadowD, vec3(sc.xy + rot * POISSON[i * 3] * sr, lay)).r; if (d < sc.z) { sum += d; cnt += 1.0; } }
      if (cnt < 0.5) return 1.0;
      float zr = (sc.z - sum / cnt) / length(vec3(uShadow[ci][0][2], uShadow[ci][1][2], uShadow[ci][2][2]));
      rad = clamp(zr * uShadowP.w / wsTex, texel * 1.2, texel * 14.0);
    }
    int nt = max(clamp(int(uQ2.z + 0.5), 1, 16) / 2, 1), st = 16 / nt;   // дальним каскадам — вдвое меньше (TAA доберёт)
    for (int i = 0; i < nt; i++) acc += texture(tShadow, vec4(sc.xy + rot * POISSON[i * st] * rad, lay, sc.z));
    sh = acc / float(nt);
  }
  if (ci == 3) sh = mix(sh, 1.0, smoothstep(uSplits.w * 0.85, uSplits.w, vd));
  return sh;
}
#ifndef FORWARD
// тень лампы из атласа: грань кубической карты по главной оси (прожектор — одна грань).
// Источник с размером — PCSS: средняя глубина заслоняющих → ширина полутени (у основания предмета тень резкая, вдали — мягкая).
// Глубина сравнения — по плоскости приёмника (наклон поверхности в пространстве карты): широкое ядро не затеняет саму стену
float pointShadow(Light Lt, vec3 P, vec3 N, vec3 l, float d, vec2 px) {
  vec3 v = P - Lt.posRange.xyz; vec3 av = abs(v); int face = 0;
  if (lampCube(Lt)) face = (av.x >= av.y && av.x >= av.z) ? (v.x > 0.0 ? 0 : 1) : (av.y >= av.z ? (v.y > 0.0 ? 2 : 3) : (v.z > 0.0 ? 4 : 5));
  int layer = int(Lt.params.w + 0.5) * 6 + face;
  float tw = 2.0 * d * uPShadow.x;   // размер текселя в мире на этом расстоянии (~90°)
  float nl = saturate(dot(N, l));
  vec3 Pb = P + N * tw * (1.0 + 2.0 * (1.0 - nl)) * Lt.color.w + l * tw * 0.6 * Lt.color.w;
  mat4 M = psm[layer];
  vec4 s = M * vec4(Pb, 1.0); vec3 sc = s.xyz / s.w; sc.xy = sc.xy * 0.5 + 0.5;
  if (any(lessThan(sc.xy, vec2(0.0))) || any(greaterThan(sc.xy, vec2(1.0))) || sc.z > 1.0) return 1.0;
  // наклон глубины по плоскости приёмника: две точки касательной плоскости → dz/duv (плоскость остаётся плоскостью и после проекции)
  vec3 T = normalize(cross(N, abs(N.y) < 0.99 ? vec3(0, 1, 0) : vec3(1, 0, 0))), B = cross(N, T); float e = max(tw * 4.0, 0.005);
  vec4 s1 = M * vec4(Pb + T * e, 1.0), s2 = M * vec4(Pb + B * e, 1.0);
  vec3 c1 = s1.xyz / s1.w, c2 = s2.xyz / s2.w; c1.xy = c1.xy * 0.5 + 0.5; c2.xy = c2.xy * 0.5 + 0.5;
  vec2 j0 = c1.xy - sc.xy, j1 = c2.xy - sc.xy; vec2 dz = vec2(c1.z - sc.z, c2.z - sc.z); float det = j0.x * j1.y - j1.x * j0.y;
  vec2 dzuv = abs(det) > 1e-14 ? vec2(j1.y * dz.x - j0.y * dz.y, j0.x * dz.y - j1.x * dz.x) / det : vec2(0.0);
  float ang = ign(px + 3.1 + float(int(uJitter.z) % 8) * 5.588) * 6.2831; mat2 rot = mat2(cos(ang), sin(ang), -sin(ang), cos(ang));
  float rad = 1.6 * uPShadow.x, acc = 0.0;
  float R = lampRect(Lt) ? length(Lt.axX.xyz + Lt.axY.xyz) * 0.7 : Lt.axX.w;   // размер источника (м)
  if (uLtc.w > 0.5 && R > 0.004) {
    float uvPerM = 0.5 * length(vec3(M[0][0], M[1][0], M[2][0])) / max(s.w, 1e-3);   // доля грани на 1 м у точки
    float zf = Lt.posRange.w, zn = max(0.02, zf * 0.004);
    float sr = clamp(R * uvPerM * 1.5, 2.0 * uPShadow.x, 0.06), sum = 0.0, cnt = 0.0;
    uint dt = uint(uLtc.z + 0.5) + uint(layer);
    for (int i = 0; i < 8; i++) {
      vec2 o = rot * POISSON[i * 2 + 1] * sr; float zr = sc.z + clamp(dot(dzuv, o), -0.02, 0.02);
      float bd = textureLod(TEX(dt), clamp(sc.xy + o, 0.0, 1.0), 0.0).r;
      if (bd < zr - 2e-5) { sum += zf * zn / (zf - bd * (zf - zn)); cnt += 1.0; }
    }
    if (cnt < 0.5) return 1.0;
    float db = sum / cnt;   // средняя дальность заслоняющих (вдоль оси грани)
    rad = clamp(R * max(s.w - db, 0.0) / max(db, 1e-3) * uvPerM, 1.2 * uPShadow.x, 0.05);
    for (int i = 0; i < 16; i++) { vec2 o = rot * POISSON[i] * rad;
      acc += texture(tPShadow, vec4(clamp(sc.xy + o, 0.0, 1.0), float(layer), sc.z + clamp(dot(dzuv, o), -0.02, 0.02))); }
    return acc / 16.0;
  }
  for (int i = 0; i < 8; i++) { vec2 o = rot * POISSON[i * 2] * rad;
    acc += texture(tPShadow, vec4(clamp(sc.xy + o, 0.0, 1.0), float(layer), sc.z + clamp(dot(dzuv, o), -0.02, 0.02))); }
  return acc / 8.0;
}
#endif
// объёмный туман из фрокселей: rgb — рассеянный свет от камеры до глубины vd, a — пропускание
layout(set = 1, binding = 16) uniform sampler3D tVol;
vec4 volAt(vec2 uv, float vd) {
  float w = log2(max(vd, 1e-4) / uVolZ.x) / uVolZ.y - 0.5 / uVolZ.z;
  return textureLod(tVol, vec3(uv, clamp(w, 0.0, 1.0)), 0.0);
}
float D_GGX(float nh, float a) { float a2 = a * a; float d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (PI * d * d); }
float V_SmithJ(float nv, float nl, float a) { float a2 = a * a; float gv = nl * sqrt(nv * nv * (1.0 - a2) + a2), gl = nv * sqrt(nl * nl * (1.0 - a2) + a2); return 0.5 / max(gv + gl, 1e-5); }
vec2 envBRDF(float nv, float r) { vec4 c0 = vec4(-1, -0.0275, -0.572, 0.022), c1 = vec4(1, 0.0425, 1.04, -0.04); vec4 rr = r * c0 + c1; float a004 = min(rr.x * rr.x, exp2(-9.28 * nv)) * rr.x + rr.y; return vec2(-1.04, 1.04) * a004 + rr.zw; }
// диффузный Бёрли (шероховатые поверхности темнеют по краям, гладкие — нет)
float burley(float nv, float nl, float vh, float r) { float f90 = 0.5 + 2.0 * r * vh * vh; float l = 1.0 + (f90 - 1.0) * pow(1.0 - nl, 5.0), v = 1.0 + (f90 - 1.0) * pow(1.0 - nv, 5.0); return l * v; }

// прямой свет: рассеянный Бёрли + блик GGX (Смит); ms — компенсация многократного рассеяния блика (шероховатый металл не темнеет),
// mao — AO материала: микротени (свет из-под малого угла не проходит в мелкие углубления — Брайнк, Максимов)
float microShadow(float mao, float nl) { return saturate(abs(nl) + 2.0 * mao * mao - 1.0); }
vec3 shadeEx(vec3 N, vec3 V, vec3 L, vec3 diffC, vec3 f0, float a, float rough, vec3 radiance, vec3 ms, float mao) {
  float nl = saturate(dot(N, L)); if (nl <= 0.0) return vec3(0);
  vec3 H = normalize(L + V); float nv = max(dot(N, V), 1e-3), nh = saturate(dot(N, H)), vh = saturate(dot(V, H));
  vec3 F = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
  vec3 spec = D_GGX(nh, a) * V_SmithJ(nv, nl, a) * F * ms;
  return (diffC / PI * burley(nv, nl, vh, rough) * (1.0 - F) + spec) * radiance * (nl * microShadow(mao, nl));
}
vec3 shade(vec3 N, vec3 V, vec3 L, vec3 diffC, vec3 f0, float a, float rough, vec3 radiance) { return shadeEx(N, V, L, diffC, f0, a, rough, radiance, vec3(1), 1.0); }
// освещённость от шара с учётом горизонта (Лагард, «Moving Frostbite to PBR»): крупная лампа светит и чуть за терминатор;
// c — косинус к центру, s2 — квадрат синуса углового радиуса; у маленьких = max(c, 0)
float sphereNL(float c, float s2) {
  if (c * c > s2) return max(c, 0.0);
  float sn = sqrt(max(1.0 - c * c, 1e-6)), x = sqrt(max(1.0 / s2 - 1.0, 0.0)), y = clamp(-x * c / sn, -1.0, 1.0);
  float sy = sn * sqrt(max(1.0 - y * y, 0.0));
  return max((c * acos(y) - x * sy) * s2 + atan(sy, max(x, 1e-6)), 0.0) / (PI * s2);
}
// лампа-шар радиуса R (Lv — к центру, не нормирован): рассеянный — с горизонтом, блик — от точки шара, ближайшей к отражённому лучу,
// с нормировкой энергии (Карис, «Real Shading in UE4»): у большой лампы широкий мягкий блик, а не точка
vec3 shadeSphere(vec3 N, vec3 V, vec3 Lv, float R, vec3 diffC, vec3 f0, float a, float rough, vec3 radiance, vec3 ms, float mao) {
  float d2 = max(dot(Lv, Lv), 1e-8), d = sqrt(d2); vec3 L = Lv / d; float c = dot(N, L);
  float nlD = R > 0.005 ? sphereNL(c, min(R * R / d2, 0.999)) : max(c, 0.0);
  if (nlD <= 0.0) return vec3(0);
  float nv = max(dot(N, V), 1e-3);
  vec3 H0 = normalize(L + V); float vh0 = saturate(dot(V, H0));
  vec3 F0 = f0 + (1.0 - f0) * pow(1.0 - vh0, 5.0);
  vec3 col = diffC / PI * burley(nv, saturate(c), vh0, rough) * (1.0 - F0) * nlD;
  vec3 Rr = reflect(-V, N); vec3 cr = dot(Lv, Rr) * Rr - Lv;
  vec3 Ls = normalize(Lv + cr * saturate(R / max(length(cr), 1e-6)));
  float nl = saturate(dot(N, Ls));
  if (nl > 0.0) {
    vec3 H = normalize(Ls + V); float nh = saturate(dot(N, H)), vh = saturate(dot(V, H));
    float aP = saturate(a + R / (2.0 * d)); vec3 F = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
    col += D_GGX(nh, a) * V_SmithJ(nv, nl, a) * F * (sq(a / aP) * nl) * ms;
  }
  return col * radiance * microShadow(mao, c);
}
// ---- площадной свет (прямоугольник): LTC (Хейц и др.) — блик и рассеянный по точной форме источника, горизонт — отсечением ----
vec3 ltcEdge(vec3 a, vec3 b) {   // векторный форм-фактор ребра (рациональное приближение θ/sinθ)
  float x = dot(a, b), y = abs(x); float p = 0.8543985 + (0.4965155 + 0.0145206 * y) * y, q = 3.4175940 + (4.1616724 + y) * y, v = p / q;
  return cross(a, b) * (x > 0.0 ? v : 0.5 * inversesqrt(max(1.0 - x * x, 1e-7)) - v);
}
float ltcQuad(mat3 M, vec3 q0, vec3 q1, vec3 q2, vec3 q3) {   // q — углы относительно точки; отсечение плоскостью z = 0, до 5 вершин
  vec3 q[4] = vec3[](M * q0, M * q1, M * q2, M * q3), r[5]; int n = 0;
  for (int i = 0; i < 4; i++) {
    vec3 a = q[i], b = q[(i + 1) & 3]; bool ia = a.z > 0.0, ib = b.z > 0.0;
    if (ia) r[n++] = a;
    if (ia != ib) r[n++] = ia ? a.z * b - b.z * a : b.z * a - a.z * b;
  }
  if (n < 3) return 0.0;
  float f = 0.0; vec3 first = normalize(r[0]), prev = first;
  for (int i = 1; i < n; i++) { vec3 cur = normalize(r[i]); f += ltcEdge(prev, cur).z; prev = cur; }
  f += ltcEdge(prev, first).z;
  return max(f, 0.0);
}
// вклад площадного (без тени): энергия — как у точечного той же силы (освещённость напротив панели вдали та же), размер — только мягкость
vec3 rectLight(Light Lt, vec3 P, vec3 N, vec3 V, vec3 diffC, vec3 f0, float rough, float mao) {
  vec3 C = Lt.posRange.xyz, X = Lt.axX.xyz, Y = Lt.axY.xyz; vec3 rel = P - C;
  float side = dot(rel, Lt.dirCos.xyz); if (side <= 0.0 && Lt.axY.w < 0.5) return vec3(0);
  vec3 cp = C + X * clamp(dot(rel, X) / dot(X, X), -1.0, 1.0) + Y * clamp(dot(rel, Y) / dot(Y, Y), -1.0, 1.0);
  float win = lampWindow(dot(P - cp, P - cp), lampRange(Lt)); if (win <= 0.0) return vec3(0);
  vec3 q0 = -rel - X - Y, q1 = -rel + X - Y, q2 = -rel + X + Y, q3 = -rel - X + Y;
  if (side < 0.0) { vec3 t = q1; q1 = q3; q3 = t; }   // с обратной стороны — обход наоборот
  vec3 T1 = V - N * dot(V, N); float tl = dot(T1, T1);
  T1 = tl > 1e-7 ? T1 * inversesqrt(tl) : normalize(abs(N.y) < 0.99 ? cross(N, vec3(0, 1, 0)) : cross(N, vec3(1, 0, 0)));
  mat3 W = transpose(mat3(T1, cross(N, T1), N));
  float fd = ltcQuad(W, q0, q1, q2, q3);
  vec2 uv = vec2(rough, sqrt(1.0 - saturate(dot(N, V)))) * (63.0 / 64.0) + 0.5 / 64.0;
  vec4 t1 = textureLod(TEX(uint(uLtc.x + 0.5)), uv, 0.0), t2 = textureLod(TEX(uint(uLtc.y + 0.5)), uv, 0.0);
  mat3 Minv = mat3(vec3(t1.x, 0.0, t1.y), vec3(0.0, 1.0, 0.0), vec3(t1.z, 0.0, t1.w));
  float fs = ltcQuad(Minv * W, q0, q1, q2, q3);
  float A = max(4.0 * length(X) * length(Y), 1e-4);
  vec3 cl = cp - P; float nlc = dot(N, cl) * inversesqrt(max(dot(cl, cl), 1e-8));
  return Lt.color.rgb / A * (diffC * fd + fs * (f0 * t2.x + (1.0 - f0) * t2.y)) * (win * microShadow(mao, nlc));
}
// туман как в Godot 4: экспоненциальный по расстоянию + по высоте, рассеяние солнца
vec3 applyFog(vec3 col, vec3 P, vec3 cam) {
  if (uFogCol.w < 0.5) return col;
  vec3 d = P - cam; float L = length(d); vec3 rd = d / max(L, 1e-4);
  float od = uFog.x * L;
  if (uFog.y > 0.0) {   // высотный: плотность растёт ниже uFog.z
    float b = uFog.y; float h0 = cam.y - uFog.z; float dy = rd.y * L;
    float k = abs(dy) > 1e-3 ? (1.0 - exp(-b * dy)) / (b * dy) : 1.0;
    od += uFog.x * 4.0 * exp(-b * max(h0, -20.0)) * L * k;
  }
  float T = exp(-od);
  vec3 fc = uFogCol.rgb;
  if (uSunCol.w > 0.5) fc += uSunCol.rgb / PI * uFog.w * pow(saturate(dot(rd, uSunDir.xyz)), 8.0);
  return col * T + fc * (1.0 - T);
}
