#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Частицы на видеокарте: маленькие сетки (сферы, кубы) в GBuffer — с полным освещением, тенями от окружения и векторами движения.
// Фрагментный шейдер — обычный mesh.frag: материал — у «заместителя» испускателя в буфере экземпляров (u.w), цвет частицы — в vCol.
#include "common.glsl"
#include "pc_mesh.glsl"
#include "gpart.glsl"
layout(location = 0) in vec3 aPos; layout(location = 1) in vec3 aN; layout(location = 2) in vec2 aUV;
layout(location = 0) out vec3 vWP; layout(location = 1) out vec3 vN; layout(location = 2) out vec2 vUV; layout(location = 3) out vec4 vCol;
layout(location = 4) out vec4 vCur; layout(location = 5) out vec4 vPrev; layout(location = 6) out vec3 vLP; layout(location = 7) out vec3 vLN;
layout(location = 8) flat out uint vI; layout(location = 9) flat out uint vK;
layout(std430, set = 1, binding = 30) readonly buffer Parts { Part parts[]; };
layout(std430, set = 1, binding = 31) readonly buffer Alive { uint alive[]; };
mat3 rotAxis(vec3 a, float ang) { float c = cos(ang), s = sin(ang), k = 1.0 - c;
  return mat3(c + a.x * a.x * k, a.y * a.x * k + a.z * s, a.z * a.x * k - a.y * s,
              a.x * a.y * k - a.z * s, c + a.y * a.y * k, a.z * a.y * k + a.x * s,
              a.x * a.z * k + a.y * s, a.y * a.z * k - a.x * s, c + a.z * a.z * k); }
void main() {
  uint pi = alive[gl_InstanceIndex]; Part P = parts[pi];
  float t = clamp(P.pa.w / max(P.vl.w, 1e-4), 0.0, 1.0);
  uint h = partHash(pi, P);
  float s = mix(E.look.x, E.look.y, t) * (1.0 - E.look2.w * float(h & 0xFFFFu) / 65535.0);
  vec4 col = mix(E.col0, E.col1, t);
  // поворот: случайная ось и угол у каждого рождения, вращение — с возрастом
  uint h2 = pcg(h);
  vec3 ax = normalize(vec3(float(h2 & 1023u), float((h2 >> 10) & 1023u), float((h2 >> 20) & 1023u)) / 511.5 - 1.0 + vec3(1e-3, 0.0, 0.0));
  float ang = float(h >> 16) * (6.2831853 / 65536.0) + P.pa.w * E.look2.z;
  mat3 R = rotAxis(ax, ang);
  float angP = ang - E.mot.x * E.look2.z; mat3 RP = rotAxis(ax, angP);
  vec3 wp = P.pa.xyz + R * (aPos * s);
  vec3 pp = P.pa.xyz - P.vl.xyz * E.mot.x + RP * (aPos * s);
  vWP = wp; vN = R * aN; vUV = aUV; vCol = vec4(col.rgb, 1.0); vLP = aPos; vLN = aN;
  vI = uint(E.u.w); vK = 0u;
  gl_Position = uViewProj * vec4(wp, 1.0); vCur = uViewProjNJ * vec4(wp, 1.0); vPrev = uPrevViewProj * vec4(pp, 1.0);
}
