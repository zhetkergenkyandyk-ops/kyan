#version 460
#extension GL_GOOGLE_include_directive : require
#define SHADOW 1
#define SELMASK 1
#line 1
// Сетки: экземпляры (матрица мира + прошлая) → GBuffer, карта теней или воксели GI (VOXEL)
#include "common.glsl"
#include "pc_mesh.glsl"
layout(location = 0) in vec3 aPos; layout(location = 1) in vec3 aN; layout(location = 2) in vec2 aUV;
layout(location = 3) in uvec4 aJ; layout(location = 4) in vec4 aW; layout(location = 5) in vec4 aC;
layout(location = 0) out vec3 vWP; layout(location = 1) out vec3 vN; layout(location = 2) out vec2 vUV; layout(location = 3) out vec4 vCol;
layout(location = 4) out vec4 vCur; layout(location = 5) out vec4 vPrev; layout(location = 6) out vec3 vLP; layout(location = 7) out vec3 vLN;
layout(location = 8) flat out uint vI; layout(location = 9) flat out uint vK;   // vK — код кластера (отладка «Кластеры»), 0 — обычная сетка
layout(std430, set = 1, binding = 29) readonly buffer Bones { mat4 bones[]; };   // скелеты: кадр, затем прошлый кадр
// ветер: порывы бегут волной по направлению ветра, сверху — мелкая дрожь; w — вес вершины (0 у корня), amp — размах (м)
vec3 windAt(vec3 p, float w, float amp, float t) {
  float s = length(uWind.xy); if (s < 1e-4 || w <= 0.0) return vec3(0);
  vec2 dn = uWind.xy / s; float sp = max(uWind.z, 0.05);
  float wave = dot(p.xz, dn) * 0.21 - t * sp * 1.9;
  float gust = 0.55 + 0.45 * sin(wave) * (0.65 + 0.35 * sin(wave * 0.37 + 1.7));
  float flutter = sin(t * (6.5 + 2.5 * sp) + p.x * 1.9 + p.z * 2.3 + p.y * 1.3) * 0.18;
  float side = sin(t * 1.15 * sp + p.x * 0.8 - p.z * 0.6) * 0.22;
  vec2 d = (dn * (gust + flutter) + vec2(-dn.y, dn.x) * side) * (s * amp * w);
  return vec3(d.x, -0.35 * dot(d, d) / max(amp, 0.02), d.y);   // кончик чуть опускается при наклоне
}
void main() {
  uint r = remap[gl_InstanceIndex], id = r & 0xFFFFFFu; vI = id; vK = r >> 24;   // объектов в кадре — меньше 2^24
  mat4 M = inst[id].M;
  // скелетная анимация (до 4 костей на вершину); прошлое положение — по костям прошлого кадра (для векторов движения)
  vec3 pos = aPos, nrm = aN, ppos = aPos; uint bw = uint(inst[id].flags.w);
  if (bw != 0u) {
    uint o = (bw & 0xFFFFFu) - 1u, nb = bw >> 20; vec4 w = aW / max(dot(aW, vec4(1)), 1e-4);
    mat4 S = bones[o + aJ.x] * w.x + bones[o + aJ.y] * w.y + bones[o + aJ.z] * w.z + bones[o + aJ.w] * w.w;
    mat4 SP = bones[o + nb + aJ.x] * w.x + bones[o + nb + aJ.y] * w.y + bones[o + nb + aJ.z] * w.z + bones[o + nb + aJ.w] * w.w;
    pos = (S * vec4(aPos, 1.0)).xyz; nrm = mat3(S) * aN; ppos = (SP * vec4(aPos, 1.0)).xyz;
  }
  vec4 wp = M * vec4(pos, 1.0);
  vec4 uvx = inst[id].uvXform; int fl = inst[id].flags.x;
  bool windy = (fl & 32) != 0;   // ветер: альфа цвета вершины — вес качания, не прозрачность
  vUV = aUV * uvx.xy + uvx.zw; vCol = (fl & 8) != 0 ? vec4(aC.rgb, windy ? 1.0 : aC.a) * inst[id].tint : inst[id].tint;
#if (!defined(SHADOW) || defined(SELMASK)) && !defined(VOXEL)
  // тени (и воксели GI) не качаются: каскады кэшируются, а дрожь тени листвы почти незаметна; маска выделения — качается, как картинка
  float wAmp = float(inst[id].flags.y) * 0.001;
  vec3 wOff = windy ? windAt(wp.xyz, aC.a, wAmp, uCamPos.w) : vec3(0);
  wp.xyz += wOff;
#endif
  vLP = aPos; vLN = aN; vWP = wp.xyz;
#ifdef SHADOW
  gl_Position = pc.vp * wp; vN = nrm; vCur = vec4(0); vPrev = vec4(0);
#else
  // нормали: присоединённая матрица (дешевле обратной), знак — по определителю (зеркальный масштаб)
  mat3 m = mat3(M); vec3 c0 = cross(m[1], m[2]), c1 = cross(m[2], m[0]), c2 = cross(m[0], m[1]);
  float det = dot(m[0], c0); vN = normalize(mat3(c0, c1, c2) * nrm) * (det < 0.0 ? -1.0 : 1.0);
#ifdef VOXEL
  gl_Position = pc.vp * wp; vCur = vec4(0); vPrev = vec4(0);   // проекция вдоль оси уровня вокселей
#else
  vec4 pw = inst[id].P * vec4(ppos, 1.0); if (windy) pw.xyz += windAt(pw.xyz, aC.a, wAmp, uWind.w);
  gl_Position = uViewProj * wp; vCur = uViewProjNJ * wp; vPrev = uPrevViewProj * pw;
#endif
#endif
}
