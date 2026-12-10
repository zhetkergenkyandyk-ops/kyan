// GBuffer: 0 — альбедо + AO, 1 — нормаль (окт) + шероховатость + металл, 2 — скорость, 3 — свечение + флаги
// Вариант SHADOW — только отсечение по альфе (непрозрачные тени рисуются вовсе без фрагментного шейдера).
#include "common.glsl"
#include "pc_mesh.glsl"
layout(location = 0) in vec3 vWP; layout(location = 1) in vec3 vN; layout(location = 2) in vec2 vUV; layout(location = 3) in vec4 vCol;
layout(location = 4) in vec4 vCur; layout(location = 5) in vec4 vPrev; layout(location = 6) in vec3 vLP; layout(location = 7) in vec3 vLN;
layout(location = 8) flat in uint vI;
#ifndef SHADOW
layout(location = 0) out vec4 o0; layout(location = 1) out vec4 o1; layout(location = 2) out vec2 o2; layout(location = 3) out vec4 o3;
#endif
int gFlags; vec4 gUV;
mat3 cotangent(vec3 N, vec3 p, vec2 uv) {
  vec3 dp1 = dFdx(p), dp2 = dFdy(p); vec2 du1 = dFdx(uv), du2 = dFdy(uv);
  vec3 dp2p = cross(dp2, N), dp1p = cross(N, dp1);
  vec3 T = dp2p * du1.x + dp1p * du2.x, B = dp2p * du1.y + dp1p * du2.y;
  float inv = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-12); return mat3(T * inv, B * inv, N);
}
// трипланарная выборка (по локальным координатам, масштаб UV)
vec4 tri(uint t, vec3 p, vec3 n) {
  vec3 w = pow(abs(n), vec3(4.0)); w /= (w.x + w.y + w.z);
  vec2 s = gUV.xy; vec2 o = gUV.zw;
  return texture(TEX(t), p.zy * s + o) * w.x + texture(TEX(t), p.xz * s + o) * w.y + texture(TEX(t), p.xy * s + o) * w.z;
}
vec4 samp(uint t) { if (t == 0u) return vec4(1); return (gFlags & 4) != 0 ? tri(t, vLP, vLN) : texture(TEX(t), vUV); }
void main() {
  gFlags = inst[vI].flags.x; gUV = inst[vI].uvXform; uvec4 tx = inst[vI].tex; vec4 rmac = inst[vI].rmac;
  vec4 a = samp(tx.x) * inst[vI].albedo;
  a *= vCol;
  if ((gFlags & 1) != 0 && a.a < rmac.z) discard;
#ifndef SHADOW
  vec4 em4 = inst[vI].emission;
  vec3 N = normalize(vN); if (!gl_FrontFacing) N = -N;
  if (em4.w > 0.0 && tx.y != 0u) {
    vec3 tn = samp(tx.y).xyz * 2.0 - 1.0; tn.xy *= em4.w;
    N = normalize(cotangent(N, vWP, (gFlags & 4) != 0 ? vWP.xz : vUV) * normalize(tn));
  }
  vec4 orm = samp(tx.z);   // glTF: R — AO, G — шероховатость, B — металл
  float rough = clamp(orm.g * rmac.x, 0.03, 1.0), metal = saturate(orm.b * rmac.y);
  float ao = mix(1.0, orm.r, rmac.w);
  // геометрическое сглаживание бликов (меньше мерцания на мелких деталях)
  vec3 dn = fwidth(N); rough = max(rough, min(sqrt(dot(dn, dn)) * 0.35, 0.6));
  o0 = vec4(a.rgb, ao);
  o1 = vec4(encodeN(N), rough, metal);
  vec2 c = vCur.xy / vCur.w, pr = vPrev.xy / vPrev.w; o2 = (c - pr) * 0.5;
  vec3 em = (tx.w != 0u ? samp(tx.w).rgb : vec3(1)) * em4.rgb;
  float fl = (gFlags & 2) != 0 ? 1.0 : 0.0;
  if (fl > 0.5) em = a.rgb;   // без освещения: цвет как есть
  o3 = vec4(em, fl);
#endif
}
