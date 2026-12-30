// Программные лучи: обход BVH в шейдере вместо ray query. Те же rtVis и rtTrace, что у аппаратных (rt.glsl).
// Верхний уровень (кадр) — привязка 25: узлы BVH экземпляров с корня 0, затем записи экземпляров по 7 vec4
//   (3 строки мир→объект, 3 строки объект→мир, vec4(корень BLAS, номер RtInst, маска, отсечение по альфе)).
// Нижний уровень (сетки, постоянный буфер) — привязка 29: узлы и треугольники (по 3 vec4: вершины, в .w первой — номер треугольника).
// Узел — 2 vec4: (min, a), (max, b). Лист: b = число | 0x80000000, a — первый элемент; иначе a и b — дети. Все номера — в vec4.
layout(std430, set = 1, binding = 25) readonly buffer SwTop { vec4 swT[]; };
layout(std430, set = 1, binding = 29) readonly buffer SwBot { vec4 swB[]; };
const uint SW_LEAF = 0x80000000u;

float swBox(vec3 o, vec3 inv, vec3 lo, vec3 hi, float tmax) {   // ближний вход в коробку или −1
  vec3 t0 = (lo - o) * inv, t1 = (hi - o) * inv; vec3 mn = min(t0, t1), mx = max(t0, t1);
  float tn = max(max(mn.x, mn.y), max(mn.z, 0.0)), tf = min(min(mx.x, mx.y), min(mx.z, tmax));
  return tn <= tf ? tn : -1.0;
}
vec3 swInv(vec3 d) { return 1.0 / mix(d, vec3(1e-20) * sign(d + 1e-30), lessThan(abs(d), vec3(1e-20))); }
// треугольник с двух сторон (Мёллер — Трумбор); bc — веса второй и третьей вершин, как у ray query
bool swTri(vec3 o, vec3 d, vec3 a, vec3 b, vec3 c, float tmax, out float t, out vec2 bc) {
  vec3 e1 = b - a, e2 = c - a, p = cross(d, e2); float det = dot(e1, p); t = 0.0; bc = vec2(0);
  if (abs(det) < 1e-14) return false; float id = 1.0 / det;
  vec3 s = o - a; float u = dot(s, p) * id; if (u < 0.0 || u > 1.0) return false;
  vec3 q = cross(s, e1); float v = dot(d, q) * id; if (v < 0.0 || u + v > 1.0) return false;
  t = dot(e2, q) * id; bc = vec2(u, v); return t > 0.0 && t < tmax;
}
struct SwHit { float t; int ci; int prim; vec2 bc; uint inst; };
// Циклы обхода — без continue: программный Vulkan (llvmpipe) собирает такие с ошибкой, и счётчик перестаёт расти — кадр зависал навсегда
// сетка: луч уже в её пространстве (d не единичный — t в единицах мира)
bool swBottom(uint root, vec3 o, vec3 d, int ci, bool alpha, bool any, inout SwHit h) {
  vec3 inv = swInv(d); bool hit = false;
  uint st[32]; int sp = 0; st[sp++] = root; int guard = 0;
  while (sp > 0 && guard++ < 4096) {
    uint ni = st[--sp]; vec4 A = swB[ni], B = swB[ni + 1u];
    uint a = floatBitsToUint(A.w), b = floatBitsToUint(B.w);
    if (swBox(o, inv, A.xyz, B.xyz, h.t) >= 0.0) {
      if ((b & SW_LEAF) != 0u) {
        uint n = b & 0x7fffffffu;
        for (uint k = 0u; k < n; k++) { uint ti = a + k * 3u; vec4 v0 = swB[ti]; float t; vec2 bc; int prim = int(floatBitsToUint(v0.w));
          if (swTri(o, d, v0.xyz, swB[ti + 1u].xyz, swB[ti + 2u].xyz, h.t, t, bc) && (!alpha || rtAlphaOK(ci, prim, bc))) { h.t = t; h.ci = ci; h.prim = prim; h.bc = bc; hit = true; if (any) return true; }
        }
      } else {   // ближний ребёнок — последним в стек (его обходим первым)
        vec4 LA = swB[a], LB = swB[a + 1u], RA = swB[b], RB = swB[b + 1u];
        float tl = swBox(o, inv, LA.xyz, LB.xyz, h.t), tr = swBox(o, inv, RA.xyz, RB.xyz, h.t);
        if (tl >= 0.0 && tr >= 0.0) { if (sp < 30) { if (tl <= tr) { st[sp++] = b; st[sp++] = a; } else { st[sp++] = a; st[sp++] = b; } } }
        else if (tl >= 0.0) { if (sp < 31) st[sp++] = a; }
        else if (tr >= 0.0) { if (sp < 31) st[sp++] = b; }
      }
    }
  }
  return hit;
}
bool swCast(vec3 o, vec3 d, float tmax, uint mask, bool any, out SwHit h) {
  h.t = tmax; h.ci = 0; h.prim = 0; h.bc = vec2(0); h.inst = 0u; bool hit = false;
  if (swT.length() < 2) return false;
  vec3 inv = swInv(d);
  uint st[24]; int sp = 0; st[sp++] = 0u; int guard = 0;
  while (sp > 0 && guard++ < 2048) {
    uint ni = st[--sp]; vec4 A = swT[ni], B = swT[ni + 1u];
    uint a = floatBitsToUint(A.w), b = floatBitsToUint(B.w);
    if (swBox(o, inv, A.xyz, B.xyz, h.t) >= 0.0) {
      if ((b & SW_LEAF) != 0u) {
        uint n = b & 0x7fffffffu;
        for (uint k = 0u; k < n; k++) { uint ip = a + k * 7u; vec4 meta = swT[ip + 6u];
          if ((floatBitsToUint(meta.z) & mask) != 0u) {
            vec4 r0 = swT[ip], r1 = swT[ip + 1u], r2 = swT[ip + 2u];
            vec3 oo = vec3(dot(r0.xyz, o) + r0.w, dot(r1.xyz, o) + r1.w, dot(r2.xyz, o) + r2.w), dd = vec3(dot(r0.xyz, d), dot(r1.xyz, d), dot(r2.xyz, d));
            if (swBottom(floatBitsToUint(meta.x), oo, dd, int(floatBitsToUint(meta.y)), floatBitsToUint(meta.w) != 0u, any, h)) { hit = true; h.inst = ip; if (any) return true; } } }
      } else if (sp < 22) { st[sp++] = b; st[sp++] = a; }
    }
  }
  return hit;
}
float rtVis(vec3 o, vec3 d, float tmax, uint mask) { SwHit h; return swCast(o, d, tmax, mask, true, h) ? 0.0 : 1.0; }
struct RtHit { bool hit; float t; vec3 P, N, alb, em; };
RtHit rtTrace(vec3 o, vec3 d, float tmax) {
  RtHit r; r.hit = false; r.t = tmax; r.P = o + d * tmax; r.N = -d; r.alb = vec3(0); r.em = vec3(0);
  SwHit h; if (!swCast(o, d, tmax, RT_SCENE, false, h)) return r;
  vec3 w = vec3(1.0 - h.bc.x - h.bc.y, h.bc.x, h.bc.y);
  RtInst I = rtAt(h.ci); uint i0, i1, i2; rtTri(I, h.prim, i0, i1, i2); RtF vb = RtF(I.vtx);
  vec3 n = vec3(vb.f[i0 * 11u + 3u], vb.f[i0 * 11u + 4u], vb.f[i0 * 11u + 5u]) * w.x + vec3(vb.f[i1 * 11u + 3u], vb.f[i1 * 11u + 4u], vb.f[i1 * 11u + 5u]) * w.y
         + vec3(vb.f[i2 * 11u + 3u], vb.f[i2 * 11u + 4u], vb.f[i2 * 11u + 5u]) * w.z;
  vec4 q0 = swT[h.inst + 3u], q1 = swT[h.inst + 4u], q2 = swT[h.inst + 5u];
  vec3 N = normalize(vec3(dot(q0.xyz, n), dot(q1.xyz, n), dot(q2.xyz, n)) + 1e-12); if (dot(N, d) > 0.0) N = -N;
  vec2 uv = rtUV(I, i0, i1, i2, w);
  vec3 alb = I.albedo.rgb; if (I.tex != 0u) alb *= textureLod(TEX(I.tex), uv, 2.0).rgb;
  vec3 em = I.emission.rgb; if (I.emission.w > 0.5) em *= textureLod(TEX(uint(I.emission.w)), uv, 2.0).rgb;
  r.hit = true; r.t = h.t; r.P = o + d * h.t; r.N = N; r.alb = alb; r.em = em;
  return r;
}
