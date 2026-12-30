// Аппаратные лучи (ray query): сцена — TLAS кадра (привязка 28), таблица экземпляров — привязка 31.
// Номер записи таблицы — customIndex экземпляра TLAS. Вершины и индексы читаются по адресам (buffer_reference):
// вершина — 11 чисел по 4 байта (положение, нормаль, UV, кости, веса, цвет).
// Маска экземпляра: 1 — отбрасывает тень, 2 — виден в отражениях и непрямом свете.
// Полупрозрачные по альфе (листва, решётки) — не непрозрачные экземпляры: у кандидатов проверяется альфа текстуры.
// SWRT — программные лучи (видеокарты без RT-ядер, мобильные): та же сцена, но BVH в обычных буферах (rt_sw.glsl, render/swrt.cpp)
#ifndef SWRT
#extension GL_EXT_ray_query : require
#endif
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
#ifndef SWRT
layout(set = 1, binding = 28) uniform accelerationStructureEXT uTLAS;
#endif
struct RtInst { uvec2 vtx; uvec2 idx; uint tex; uint nv; float alphaCut; uint ntri; vec4 albedo; vec4 uv; vec4 emission; };   // nv/ntri — вершин и треугольников, emission.w — текстура свечения
layout(std430, set = 1, binding = 31) readonly buffer RtInsts { RtInst rtInst[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer RtF { float f[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer RtU { uint u[]; };
const uint RT_SHADOW = 1u, RT_SCENE = 2u;

// запись экземпляра и вершины треугольника: номера ограничены размерами (чтение по адресу за пределами буфера роняет видеокарту)
RtInst rtAt(int ci) { return rtInst[clamp(ci, 0, max(int(rtInst.length()) - 1, 0))]; }
void rtTri(RtInst I, int prim, out uint i0, out uint i1, out uint i2) {
  RtU ib = RtU(I.idx); uint b = min(uint(prim), max(I.ntri, 1u) - 1u) * 3u, m = max(I.nv, 1u) - 1u;
  i0 = min(ib.u[b], m); i1 = min(ib.u[b + 1u], m); i2 = min(ib.u[b + 2u], m);
}
vec2 rtUV(RtInst I, uint i0, uint i1, uint i2, vec3 w) {
  RtF vb = RtF(I.vtx);
  vec2 a = vec2(vb.f[i0 * 11u + 6u], vb.f[i0 * 11u + 7u]), b = vec2(vb.f[i1 * 11u + 6u], vb.f[i1 * 11u + 7u]), c = vec2(vb.f[i2 * 11u + 6u], vb.f[i2 * 11u + 7u]);
  return (a * w.x + b * w.y + c * w.z) * I.uv.xy + I.uv.zw;
}
// кандидат-треугольник прозрачен по альфе? (текстура — без мипов: дальние листья не «тают»)
bool rtAlphaOK(int ci, int prim, vec2 bc) {
  RtInst I = rtAt(ci); float a = I.albedo.a;
  if (I.tex != 0u) { uint i0, i1, i2; rtTri(I, prim, i0, i1, i2); a *= textureLod(TEX(I.tex), rtUV(I, i0, i1, i2, vec3(1.0 - bc.x - bc.y, bc.x, bc.y)), 0.0).a; }
  return a >= I.alphaCut;
}
#ifdef SWRT
#include "rt_sw.glsl"
#else
// видимость по лучу: 1 — ничего не мешает (до tmax)
float rtVis(vec3 o, vec3 d, float tmax, uint mask) {
  rayQueryEXT q;
  rayQueryInitializeEXT(q, uTLAS, gl_RayFlagsTerminateOnFirstHitEXT, mask, o, 0.0, d, tmax);
  while (rayQueryProceedEXT(q)) {
    if (rayQueryGetIntersectionTypeEXT(q, false) == gl_RayQueryCandidateIntersectionTriangleEXT &&
        rtAlphaOK(rayQueryGetIntersectionInstanceCustomIndexEXT(q, false), rayQueryGetIntersectionPrimitiveIndexEXT(q, false), rayQueryGetIntersectionBarycentricsEXT(q, false)))
      rayQueryConfirmIntersectionEXT(q);
  }
  return rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT ? 1.0 : 0.0;
}
// ближайшее попадание: точка, нормаль (к лучу), альбедо (с текстурой), свечение
struct RtHit { bool hit; float t; vec3 P, N, alb, em; };
RtHit rtTrace(vec3 o, vec3 d, float tmax) {
  RtHit h; h.hit = false; h.t = tmax; h.P = o + d * tmax; h.N = -d; h.alb = vec3(0); h.em = vec3(0);
  rayQueryEXT q;
  rayQueryInitializeEXT(q, uTLAS, gl_RayFlagsNoneEXT, RT_SCENE, o, 0.0, d, tmax);
  while (rayQueryProceedEXT(q)) {
    if (rayQueryGetIntersectionTypeEXT(q, false) == gl_RayQueryCandidateIntersectionTriangleEXT &&
        rtAlphaOK(rayQueryGetIntersectionInstanceCustomIndexEXT(q, false), rayQueryGetIntersectionPrimitiveIndexEXT(q, false), rayQueryGetIntersectionBarycentricsEXT(q, false)))
      rayQueryConfirmIntersectionEXT(q);
  }
  if (rayQueryGetIntersectionTypeEXT(q, true) == gl_RayQueryCommittedIntersectionNoneEXT) return h;
  int ci = rayQueryGetIntersectionInstanceCustomIndexEXT(q, true), prim = rayQueryGetIntersectionPrimitiveIndexEXT(q, true);
  vec2 bc = rayQueryGetIntersectionBarycentricsEXT(q, true); vec3 w = vec3(1.0 - bc.x - bc.y, bc.x, bc.y);
  RtInst I = rtAt(ci); uint i0, i1, i2; rtTri(I, prim, i0, i1, i2); RtF vb = RtF(I.vtx);
  vec3 n = vec3(vb.f[i0 * 11u + 3u], vb.f[i0 * 11u + 4u], vb.f[i0 * 11u + 5u]) * w.x + vec3(vb.f[i1 * 11u + 3u], vb.f[i1 * 11u + 4u], vb.f[i1 * 11u + 5u]) * w.y
         + vec3(vb.f[i2 * 11u + 3u], vb.f[i2 * 11u + 4u], vb.f[i2 * 11u + 5u]) * w.z;
  mat4x3 o2w = rayQueryGetIntersectionObjectToWorldEXT(q, true);
  vec3 N = normalize(mat3(o2w) * n); if (dot(N, d) > 0.0) N = -N;   // к лучу (двусторонние и вывернутые грани)
  vec2 uv = rtUV(I, i0, i1, i2, w);
  vec3 alb = I.albedo.rgb; if (I.tex != 0u) alb *= textureLod(TEX(I.tex), uv, 2.0).rgb;   // мелкие детали в отскоках не видны: мип 2 (быстрее)
  vec3 em = I.emission.rgb; if (I.emission.w > 0.5) em *= textureLod(TEX(uint(I.emission.w)), uv, 2.0).rgb;
  h.hit = true; h.t = rayQueryGetIntersectionTEXT(q, true); h.P = o + d * h.t; h.N = N; h.alb = alb; h.em = em;
  return h;
}
#endif
// свет, уходящий от точки попадания (диффузно): свечение, солнце с лучом тени, лампы (без теней), рассеянный свет неба
// sky — свет неба по нормали (кубкарта), amb — его доля (в закрытых местах меньше: на этом держится многократный отскок)
vec3 rtShadeHit(RtHit h, vec3 sky, float amb) {
  vec3 c = h.em;
  if (uSunCol.w > 0.5) { float nl = dot(h.N, uSunDir.xyz);
    if (nl > 0.0) c += h.alb * uSunCol.rgb * (nl / PI) * (uSunDir.w > 0.5 ? rtVis(h.P + h.N * 0.03, uSunDir.xyz, 1e4, RT_SHADOW) : 1.0); }
  int nL = min(int(uMisc.z + 0.5), 48);   // лампы — без кластеров (точка не на экране), до 48 первых
  for (int k = 0; k < nL; k++) {
    Light Lt = lights[k]; vec3 dl = Lt.posRange.xyz - h.P; float d2 = dot(dl, dl); float r = Lt.posRange.w; if (d2 > r * r) continue;
    float dd = sqrt(d2); vec3 l = dl / max(dd, 1e-4); float nl = dot(h.N, l); if (nl <= 0.0) continue;
    c += h.alb * Lt.color.rgb * (lampAttSimple(Lt, l, d2) * nl / PI);
  }
  c += h.alb * sky * amb;
  return c;
}
// прямой свет в точке (в единицах «свет / π», без цвета поверхности): солнце и одна лампа, выбранная по вкладу, — обе с лучом тени
vec3 rcDirect(vec3 P, vec3 N, float xi) {
  vec3 c = vec3(0), o = P + N * 0.02;
  if (uSunCol.w > 0.5) { float nl = dot(N, uSunDir.xyz); if (nl > 0.0) c += uSunCol.rgb * (nl / PI) * (uSunDir.w > 0.5 ? rtVis(o, uSunDir.xyz, 1e4, RT_SHADOW) : 1.0); }
  int nL = min(int(uMisc.z + 0.5), 256), pick = -1; float sum = 0.0, pw = 0.0; vec3 pc = vec3(0);
  for (int k = 0; k < nL; k++) {
    Light Lt = lights[k]; vec3 dl = Lt.posRange.xyz - P; float d2 = dot(dl, dl), r = Lt.posRange.w; if (d2 > r * r) continue;
    vec3 l = dl / max(sqrt(d2), 1e-4); float nl = dot(N, l); if (nl <= 0.0) continue;
    vec3 v = Lt.color.rgb * (lampAttSimple(Lt, l, d2) * nl / PI); float w = luma(v); if (w <= 0.0) continue;
    sum += w; float p = w / sum; if (xi < p) { pick = k; pw = w; pc = v; xi /= p; } else xi = (xi - p) / (1.0 - p); xi = min(xi, 0.99999994);   // одно случайное число на все лампы
  }
  if (pick >= 0) { Light Lt = lights[pick]; vec3 dl = Lt.posRange.xyz - o; float d = length(dl); float vis = Lt.params.w > -0.75 ? rtVis(o, dl / max(d, 1e-4), max(d - max(Lt.axX.w, 0.03), 0.01), RT_SHADOW) : 1.0; c += pc * (vis * sum / max(pw, 1e-6)); }
  return c;
}
// случайные числа: у каждого пикселя свой сдвиг, а по кадрам — последовательность R2: за N кадров направления ложатся ровной сеткой, а не как попало
vec2 rtRand(vec2 px, float salt) {
  vec2 o = vec2(hash12(px + salt * 17.13), hash12(px * 1.37 + salt * 5.71 + 91.7));
  return fract(o + mod(uJitter.z, 4096.0) * vec2(0.754877666, 0.569840291));
}
vec3 rtCosine(vec3 N, vec2 xi) {
  vec3 T = normalize(abs(N.y) < 0.99 ? cross(N, vec3(0, 1, 0)) : cross(N, vec3(1, 0, 0))), B = cross(N, T);
  float r = sqrt(xi.x), a = xi.y * 6.2831853;
  return normalize(T * (r * cos(a)) + B * (r * sin(a)) + N * sqrt(max(0.0, 1.0 - xi.x)));
}
// эталон: полный путь до 8 отскоков без кэша и приближений (медленно; для сравнения картинок)
vec3 rtPath(RtHit h, float maxD, float salt, vec2 px) {
  vec3 L = vec3(0), t = vec3(1);
  for (int b = 0; b < 8; b++) {
    L += t * h.em; t *= h.alb; L += t * rcDirect(h.P, h.N, rtRand(px, salt + 50.0 + float(b) * 7.0).x);
    vec3 d = rtCosine(h.N, rtRand(px, salt + 90.0 + float(b) * 7.0)); vec3 o = h.P + h.N * 0.02; h = rtTrace(o, d, maxD); if (!h.hit) { L += t * rtSky(d); break; }
  }
  return L;
}
