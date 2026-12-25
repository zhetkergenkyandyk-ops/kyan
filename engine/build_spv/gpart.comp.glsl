#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Частицы на видеокарте: шаг. Живые — движение (гравитация, затухание, турбулентность, пол); пустые и отжившие —
// рождение, если фаза ячейки попала в этот шаг (между положениями испускателя — без «ступенек» у быстрого испускателя).
// Затем живые собираются в плотный список: счётчик группы в общей памяти, одно атомарное сложение на группу.
layout(local_size_x = 256) in;
#include "gpart.glsl"
layout(std430, set = 1, binding = 30) buffer Parts { Part parts[]; };
layout(std430, set = 1, binding = 31) writeonly buffer Alive { uint alive[]; };
layout(std430, set = 1, binding = 26) buffer Args { uint args[]; };   // [1] — экземпляров спрайтов, [5] — экземпляров сеток (indirect), [12] — живых (для статистики)
shared uint sCount, sBase;

// поле без расхождения (каждая составляющая не зависит от своей оси): вихри без «стоков» и «источников»
vec3 flow(vec3 p, float t) {
  vec3 a = vec3(sin(p.y * 1.7 + t * 0.9) + 0.6 * sin(p.z * 2.3 - t * 1.1),
                sin(p.z * 1.3 + t * 0.7) + 0.6 * sin(p.x * 2.1 + t * 1.3),
                sin(p.x * 1.9 - t * 0.8) + 0.6 * sin(p.y * 2.7 + t * 1.2));
  vec3 q = p * 2.7 + 11.0;
  vec3 b = vec3(sin(q.y * 1.3 - t * 1.7) + sin(q.z * 1.9 + t * 1.3),
                sin(q.z * 1.7 + t * 1.1) + sin(q.x * 1.1 - t * 1.9),
                sin(q.x * 1.5 + t * 1.4) + sin(q.y * 2.1 - t * 1.5));
  return (a + b * 0.45) * 0.5;
}
void integrate(inout Part P, float dt, float rad) {
  vec3 v = P.vl.xyz;
  v += E.grav.xyz * dt;
  if (E.vel.w > 0.0) v += flow(P.pa.xyz * E.grav.w, E.mot.y) * (E.vel.w * dt);
  if (E.vel.z > 0.0) v *= max(0.0, 1.0 - E.vel.z * dt);
  vec3 p = P.pa.xyz + v * dt;
  float fy = E.coll.x + rad;   // центр частицы не ниже пола на её радиус (шары лежат на полу, а не тонут в нём)
  if (E.coll.w > 0.5 && p.y < fy) {   // пол: отскок с потерей скорости, трение — пока касается
    p.y = fy + (fy - p.y) * E.coll.y;
    if (v.y < 0.0) v.y = -v.y * E.coll.y;
    if (abs(v.y) < 0.25) { v.y = 0.0; p.y = fy; }
    v.xz *= exp(-E.coll.z * 8.0 * dt);
  }
  P.pa.xyz = p; P.vl.xyz = v;
}
float partRadius(uint i, Part P) {   // как в шейдерах отрисовки: размер по возрасту и случайность размера
  float t = clamp(P.pa.w / max(P.vl.w, 1e-4), 0.0, 1.0); uint h = partHash(i, P);
  return 0.5 * mix(E.look.x, E.look.y, t) * (1.0 - E.look2.w * float(h & 0xFFFFu) / 65535.0);
}
void spawn(inout Part P, uint i, int cyc, float tb) {
  uint s = pcg(i * 0x9E3779B9u ^ pcg(uint(cyc) * 0x85EBCA6Bu + uint(E.u.y)));
  float span = E.t.y - E.t.x;
  float f = span > 1e-7 ? clamp((tb - E.t.x) / span, 0.0, 1.0) : 1.0;
  mat4 B = E.PM + (E.M - E.PM) * f;   // испускатель в момент рождения
  int shape = int(E.sp.w + 0.5); vec3 lp = vec3(0);
  if (shape == 1) { float z = urand(s) * 2.0 - 1.0, ph = urand(s) * 6.2831853, r = sqrt(max(0.0, 1.0 - z * z));
                    lp = vec3(r * cos(ph), z, r * sin(ph)) * (E.shp.x * pow(urand(s), 1.0 / 3.0)); }
  else if (shape == 2) lp = (vec3(urand(s), urand(s), urand(s)) - 0.5) * E.shp.xyz;
  else if (shape == 3) { float a = urand(s) * 6.2831853; lp = vec3(cos(a), 0.0, sin(a)) * E.shp.x; }
  vec3 pos = (B * vec4(lp, 1.0)).xyz;
  vec3 dir = mat3(B) * E.dirE.xyz; float dl = length(dir); dir = dl > 1e-6 ? dir / dl : vec3(0.0, 1.0, 0.0);
  float ct = 1.0 - urand(s) * (1.0 - cos(E.sp.z)), st = sqrt(max(0.0, 1.0 - ct * ct)), ph = urand(s) * 6.2831853;
  vec3 up = abs(dir.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0); vec3 t1 = normalize(cross(up, dir)), t2 = cross(dir, t1);
  vec3 d = dir * ct + t1 * (st * cos(ph)) + t2 * (st * sin(ph));
  float spd = mix(E.vel.x, max(E.vel.x, E.vel.y), urand(s));
  float life = max(E.t.w * (1.0 - E.sp.x * urand(s)), 0.01);
  float age = max(E.t.y - tb, 0.0);
  P.pa = vec4(pos, 0.0); P.vl = vec4(d * spd, life);
  if (age >= life) P.vl.w = 0.0;
  else if (age > 0.0) { integrate(P, age, partRadius(i, P)); P.pa.w = age; }
}
void main() {
  uint i = gl_GlobalInvocationID.x, N = uint(E.u.x);
  if (gl_LocalInvocationIndex == 0u) sCount = 0u;
  barrier();
  bool live = false;
  if (i < N) {
    Part P = parts[i];
    float dt = E.t.z;
    if (P.vl.w > 0.0) {
      P.pa.w += dt;
      if (P.pa.w >= P.vl.w) P.vl.w = 0.0; else integrate(P, dt, partRadius(i, P));
    }
    // рождение: у ячейки i своя фаза в цикле (взрывность сжимает фазы к началу цикла — все рождаются разом)
    float L = max(E.t.w, 1e-3);
    float ph = (N > 1u ? float(i) / float(N) : 0.0) * (1.0 - clamp(E.sp.y, 0.0, 1.0));
    float c0 = E.t.x / L - ph, c1 = E.t.y / L - ph, k1 = floor(c1);
    if (E.dirE.w > 0.5 && E.t.y > E.t.x && k1 > floor(c0)) {
      int cyc = E.u.z + int(k1);
      if (cyc >= 0 && (E.shp.w < 0.5 || cyc == 0)) spawn(P, i, cyc, (k1 + ph) * L);
    }
    live = P.vl.w > 0.0;
    parts[i] = P;
  }
  // спрайты с прозрачностью рисуются по порядку ячеек (пустые отбрасывает вершинный шейдер): порядок смешивания
  // не меняется от кадра к кадру — дым не мерцает; остальные — плотным списком живых (порядок групп случайный, но сложению и сеткам он не важен)
  bool ordered = int(E.look.w + 0.5) == 1;
  uint slot = 0u;
  if (live) slot = atomicAdd(sCount, 1u);
  barrier();
  if (gl_LocalInvocationIndex == 0u && sCount > 0u) {
    atomicAdd(args[12], sCount);
    if (!ordered) { sBase = atomicAdd(args[1], sCount); atomicAdd(args[5], sCount); }
  }
  barrier();
  if (live && !ordered) alive[sBase + slot] = i;
}
