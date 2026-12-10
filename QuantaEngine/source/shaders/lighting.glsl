// Общее освещение (отложенное и прямое — для прозрачных): тени солнца, лампы кластеров, BRDF, туман, объёмный туман.
// Нужны привязки: 8/9 — каскады теней, 15 — атлас теней ламп (кроме FORWARD), 16 — фроксели, 26/27 — огни и кластеры.
layout(set = 1, binding = 8) uniform sampler2DArrayShadow tShadow; layout(set = 1, binding = 9) uniform sampler2DArray tShadowD;
#ifndef FORWARD
layout(set = 1, binding = 15) uniform sampler2DArrayShadow tPShadow;
#endif
struct Light { vec4 posRange; vec4 color; vec4 dirCos; vec4 params; };   // color.w — смещение тени; params: x cos внутр., y тип (0 точечный, 1 прожектор), z затухание, w место в атласе теней (−1 — нет)
layout(std430, set = 1, binding = 26) readonly buffer Lights { Light lights[]; };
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
    for (int i = 0; i < 16; i++) acc += texture(tShadow, vec4(sc.xy + rot * POISSON[i] * rad, 0.0, sc.z));
    sh = acc / 16.0;
  } else {
    float lay = float(ci);
    if (uShadowP.y > 0.5) {
      float sum = 0.0, cnt = 0.0; float sr = uShadowP.w * 4.0 / wsTex;
      for (int i = 0; i < 5; i++) { float d = texture(tShadowD, vec3(sc.xy + rot * POISSON[i * 3] * sr, lay)).r; if (d < sc.z) { sum += d; cnt += 1.0; } }
      if (cnt < 0.5) return 1.0;
      float zr = (sc.z - sum / cnt) / length(vec3(uShadow[ci][0][2], uShadow[ci][1][2], uShadow[ci][2][2]));
      rad = clamp(zr * uShadowP.w / wsTex, texel * 1.2, texel * 14.0);
    }
    for (int i = 0; i < 8; i++) acc += texture(tShadow, vec4(sc.xy + rot * POISSON[i * 2] * rad, lay, sc.z));
    sh = acc / 8.0;
  }
  if (ci == 3) sh = mix(sh, 1.0, smoothstep(uSplits.w * 0.85, uSplits.w, vd));
  return sh;
}
#ifndef FORWARD
// тень лампы из атласа: грань кубической карты по главной оси (прожектор — одна грань)
float pointShadow(Light Lt, vec3 P, vec3 N, vec3 l, float d, vec2 px) {
  vec3 v = P - Lt.posRange.xyz; vec3 av = abs(v); int face = 0;
  if (Lt.params.y < 0.5) face = (av.x >= av.y && av.x >= av.z) ? (v.x > 0.0 ? 0 : 1) : (av.y >= av.z ? (v.y > 0.0 ? 2 : 3) : (v.z > 0.0 ? 4 : 5));
  int layer = int(Lt.params.w + 0.5) * 6 + face;
  float tw = 2.0 * d * uPShadow.x;   // размер текселя в мире на этом расстоянии (~90°)
  float nl = saturate(dot(N, l));
  vec3 Pb = P + N * tw * (1.0 + 2.0 * (1.0 - nl)) * Lt.color.w + l * tw * 0.6 * Lt.color.w;
  vec4 s = psm[layer] * vec4(Pb, 1.0); vec3 sc = s.xyz / s.w; sc.xy = sc.xy * 0.5 + 0.5;
  if (any(lessThan(sc.xy, vec2(0.0))) || any(greaterThan(sc.xy, vec2(1.0))) || sc.z > 1.0) return 1.0;
  float ang = ign(px + 3.1 + float(int(uJitter.z) % 8) * 5.588) * 6.2831; mat2 rot = mat2(cos(ang), sin(ang), -sin(ang), cos(ang));
  float rad = 1.6 * uPShadow.x, acc = 0.0;
  for (int i = 0; i < 8; i++) acc += texture(tPShadow, vec4(clamp(sc.xy + rot * POISSON[i * 2] * rad, 0.0, 1.0), float(layer), sc.z));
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

vec3 shade(vec3 N, vec3 V, vec3 L, vec3 diffC, vec3 f0, float a, float rough, vec3 radiance) {
  float nl = saturate(dot(N, L)); if (nl <= 0.0) return vec3(0);
  vec3 H = normalize(L + V); float nv = max(dot(N, V), 1e-3), nh = saturate(dot(N, H)), vh = saturate(dot(V, H));
  vec3 F = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
  vec3 spec = D_GGX(nh, a) * V_SmithJ(nv, nl, a) * F;
  return (diffC / PI * burley(nv, nl, vh, rough) * (1.0 - F) + spec) * radiance * nl;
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
