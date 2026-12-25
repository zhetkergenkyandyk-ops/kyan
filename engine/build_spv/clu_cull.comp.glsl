#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Кластерная геометрия: видимость кластеров по иерархической глубине — два прохода, как в Nanite.
// Проход 0: по глубине прошлого кадра (сфера с прошлой матрицей, прошлая камера) — видимые рисуются сразу.
// Проход 1: отброшенные в проходе 0 — по глубине, уже нарисованной в этом кадре; видимые дорисовываются.
// Выход — команда косвенного рисования на кластер (экземпляров 0 или 1); порядок кластеров сохраняется.
#include "common.glsl"
layout(local_size_x = 64) in;
struct Cand { vec4 s; vec4 sp; uvec4 d; };   // сфера в мире, она же в прошлом кадре, (первый индекс, число индексов, экземпляр, —)
layout(std430, set = 1, binding = 24) readonly buffer Cands { Cand cand[]; };
layout(std430, set = 1, binding = 25) buffer Cmds { uint cmd[]; };   // проход 0: [0, 5N), проход 1: [5N, 10N)
layout(std430, set = 1, binding = 26) buffer Stat { uint stat[]; };  // кластеров и треугольников: проход 0, проход 1
layout(set = 1, binding = 7) uniform sampler2D hiz;
layout(push_constant) uniform PC { mat4 vp; ivec4 a; ivec4 b; } pc;   // a: число кластеров, проход, глубина есть, размер блока; b: размер глубины, размер кадра

// закрыт ли шар (центр, радиус) по глубине: блоки, которые накрывает его проекция, и ближайшая к камере точка
bool occluded(vec4 s) {
  vec3 lo = s.xyz - s.w, hi = s.xyz + s.w; vec2 mn = vec2(1e9), mx = vec2(-1e9); float zmax = 0.0;
  for (int k = 0; k < 8; k++) {
    vec3 p = vec3((k & 1) != 0 ? hi.x : lo.x, (k & 2) != 0 ? hi.y : lo.y, (k & 4) != 0 ? hi.z : lo.z);
    vec4 q = pc.vp * vec4(p, 1.0);
    if (q.w <= 1e-3) return false;   // касается плоскости камеры
    vec3 n = q.xyz / q.w; mn = min(mn, n.xy); mx = max(mx, n.xy); zmax = max(zmax, n.z);
  }
  vec2 sc = vec2(pc.b.zw) / float(pc.a.w);
  ivec2 t0 = max(ivec2(floor((mn * 0.5 + 0.5) * sc)) - 1, ivec2(0)), t1 = min(ivec2(floor((mx * 0.5 + 0.5) * sc)) + 1, pc.b.xy - 1);
  if (any(greaterThan(t0, t1))) return false;   // вне кадра той камеры — решит другой проход (или он вне пирамиды)
  if ((t1.x - t0.x + 1) * (t1.y - t0.y + 1) > 25) return false;   // крупный на экране — почти всегда виден
  for (int y = t0.y; y <= t1.y; y++) for (int x = t0.x; x <= t1.x; x++) if (texelFetch(hiz, ivec2(x, y), 0).r <= zmax * 1.0005) return false;
  return true;
}
void main() {
  uint k = gl_GlobalInvocationID.x, n = uint(pc.a.x); if (k >= n) return;
  Cand c = cand[k]; bool vis;
  if (pc.a.y == 0) vis = pc.a.z == 0 || !occluded(c.sp);
  else vis = cmd[k * 5u + 1u] == 0u && (pc.a.z == 0 || !occluded(c.s));
  uint o = (uint(pc.a.y) * n + k) * 5u;
  cmd[o] = c.d.y; cmd[o + 1u] = vis ? 1u : 0u; cmd[o + 2u] = c.d.x; cmd[o + 3u] = 0u; cmd[o + 4u] = c.d.z;
  if (vis) { atomicAdd(stat[pc.a.y * 2], 1u); atomicAdd(stat[pc.a.y * 2 + 1], c.d.y / 3u); }
}
