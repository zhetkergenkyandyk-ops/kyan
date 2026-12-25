#version 460
#extension GL_GOOGLE_include_directive : require
#define CLEAR 1
#line 1
// Объёмный GI, вычислительные проходы над одним уровнем вокселей:
// CLEAR — очистка перед вокселизацией, MIP — мип уровня из предыдущего (по каждому из 6 направлений — спереди назад),
// иначе — свет в вокселях: каждая грань (направление, в которое смотрит поверхность) освещается отдельно —
// солнце с тенью, лампы, отскоки и небо по прошлому кадру излучения (каждый кадр добавляет ещё один отскок).
#include "common.glsl"
layout(local_size_x = 4, local_size_y = 4, local_size_z = 4) in;
#if defined(CLEAR)
layout(set = 1, binding = 20, rgba8) uniform writeonly image3D vxAlb; layout(set = 1, binding = 21, r32ui) uniform writeonly uimage3D vxMask;
layout(set = 1, binding = 22, rgba16f) uniform writeonly image3D vxEm;
layout(push_constant) uniform PC { ivec4 p; } pc;   // x уровень, y вокселей по стороне
void main() {
  ivec3 id = ivec3(gl_GlobalInvocationID); int R = pc.p.y; if (any(greaterThanEqual(id, ivec3(R)))) return;
  id.z += pc.p.x * R; imageStore(vxAlb, id, vec4(0)); imageStore(vxMask, id, uvec4(0)); imageStore(vxEm, id, vec4(0));
}
#elif defined(MIP)
layout(set = 1, binding = 20, rgba16f) uniform readonly image3D src; layout(set = 1, binding = 21, rgba16f) uniform writeonly image3D dst;
layout(push_constant) uniform PC { ivec4 p; } pc;   // x уровень, y сторона уровня в мипе-приёмнике
void main() {
  ivec3 id = ivec3(gl_GlobalInvocationID); int S = pc.p.y; if (any(greaterThanEqual(id, ivec3(S)))) return;
  for (int k = 0; k < 6; k++) {
    ivec3 b = ivec3(k * 2 * S + id.x * 2, id.y * 2, (pc.p.x * S + id.z) * 2);
    int a = k >> 1; bool pos = (k & 1) == 0;   // свет уходит в +a: ближняя к смотрящему половина — с большим a
    vec4 acc = vec4(0); float amax = 0.0;
    for (int j = 0; j < 4; j++) {
      int b0 = j & 1, b1 = j >> 1;
      ivec3 o0 = a == 0 ? ivec3(0, b0, b1) : a == 1 ? ivec3(b0, 0, b1) : ivec3(b0, b1, 0); ivec3 o1 = o0; o1[a] = 1;
      vec4 f = imageLoad(src, b + (pos ? o1 : o0)), bk = imageLoad(src, b + (pos ? o0 : o1));
      vec4 c = f + (1.0 - f.a) * bk;   // передний закрывает задний
      acc += c; amax = max(amax, c.a);
    }
    acc *= 0.25;
    // поперёк направления — ближе к максимуму, а не к среднему: крупный тексель у края комнаты захватывает пустоту снаружи,
    // и при простом среднем стены «просвечивают» (свет неба попадает в закрытое помещение)
    float a2 = mix(acc.a, amax, 0.75); acc.rgb *= acc.a > 1e-4 ? a2 / acc.a : 0.0; acc.a = a2;
    imageStore(dst, ivec3(k * S + id.x, id.y, pc.p.x * S + id.z), acc);
  }
}
#else
layout(set = 1, binding = 20, rgba8) uniform readonly image3D vxAlb; layout(set = 1, binding = 21, r32ui) uniform readonly uimage3D vxMask;
layout(set = 1, binding = 22, rgba16f) uniform readonly image3D vxEm; layout(set = 1, binding = 23, rgba16f) uniform writeonly image3D oRad;
layout(set = 1, binding = 0) uniform sampler3D tRad;              // излучение прошлого кадра (мипы ≥ 1 — их этот проход не пишет)
layout(set = 1, binding = 8) uniform sampler2DShadow tSunSh;      // тень солнца на весь объём GI
layout(set = 1, binding = 10) uniform samplerCube tEnv;
layout(set = 1, binding = 15) uniform sampler2DArrayShadow tPShadow;
#include "lights.glsl"
layout(std430, set = 1, binding = 27) readonly buffer LList { uint lidx[]; };     // лампы, задевающие объём GI
layout(std430, set = 1, binding = 24) readonly buffer PShadowM { mat4 psm[]; };
layout(push_constant) uniform PC { mat4 sunVP; ivec4 p; vec4 q; } pc;   // p: x уровень, y вокселей по стороне, z ламп, w 1 — тень солнца; q.x — 1/разрешение тени
#include "vx.glsl"
float lampShadow(Light Lt, vec3 P) {
  int slot = int(Lt.params.w + 0.5); vec3 v = P - Lt.posRange.xyz; vec3 av = abs(v); int face = 0;
  if (lampCube(Lt)) face = av.x >= av.y && av.x >= av.z ? (v.x > 0.0 ? 0 : 1) : av.y >= av.z ? (v.y > 0.0 ? 2 : 3) : (v.z > 0.0 ? 4 : 5);
  int layer = slot * 6 + face;
  vec4 s = psm[layer] * vec4(P, 1.0); vec3 sc = s.xyz / s.w; sc.xy = sc.xy * 0.5 + 0.5;
  if (any(lessThan(sc.xy, vec2(0.0))) || any(greaterThan(sc.xy, vec2(1.0))) || sc.z > 1.0) return 1.0;
  return texture(tPShadow, vec4(sc.xy, float(layer), sc.z - 0.002));
}
// прямой свет на грань с нормалью N (точка — центр вокселя, проверки тени — со сдвигом наружу по нормали)
vec3 direct(vec3 P, vec3 N, float vs) {
  vec3 dir = vec3(0);
  if (uSunCol.w > 0.5) {
    float nl = saturate(dot(N, uSunDir.xyz));
    if (nl > 0.0) {
      float sh = 1.0;
      if (pc.p.w > 0) {
        vec4 s = pc.sunVP * vec4(P + N * vs * 0.9 + uSunDir.xyz * vs * 0.3, 1.0); vec3 sc = s.xyz / s.w; sc.xy = sc.xy * 0.5 + 0.5;
        if (all(greaterThan(sc.xy, vec2(0.0))) && all(lessThan(sc.xy, vec2(1.0))) && sc.z < 1.0) {
          float t = pc.q.x; sh = 0.0;
          for (int k = 0; k < 4; k++) sh += texture(tSunSh, vec3(sc.xy + (vec2(k & 1, k >> 1) - 0.5) * t, sc.z));
          sh *= 0.25;
        }
      }
      dir += uSunCol.rgb * nl * sh;
    }
  }
  for (int k = 0; k < pc.p.z; k++) {
    Light Lt = lights[lidx[k]]; vec3 dl = Lt.posRange.xyz - P; float d2 = dot(dl, dl); float r = Lt.posRange.w; if (d2 > r * r) continue;
    float d = sqrt(d2); vec3 l = dl / max(d, 1e-4); float nl = saturate(dot(N, l));
    float att = lampAttSimple(Lt, l, max(d2, vs * vs));   // вблизи лампы — не ближе вокселя
    if (att <= 0.0 || nl <= 0.0) continue;
    if (Lt.params.w > -0.5) att *= lampShadow(Lt, P + N * vs * 0.9);
    dir += Lt.color.rgb * att * nl;
  }
  return dir;
}
void main() {
  ivec3 id = ivec3(gl_GlobalInvocationID); int R = pc.p.y; if (any(greaterThanEqual(id, ivec3(R)))) return;
  int lv = pc.p.x; ivec3 vc = ivec3(id.xy, id.z + lv * R);
  uint mask = imageLoad(vxMask, vc).r;
  if (mask == 0u) { for (int k = 0; k < 6; k++) imageStore(oRad, ivec3(k * R + id.x, id.y, vc.z), vec4(0)); return; }   // пусто
  vec3 alb = imageLoad(vxAlb, vc).rgb, E = imageLoad(vxEm, vc).rgb;
  float vs = uVxL[lv].w; vec3 P = uVxL[lv].xyz + (vec3(id) + 0.5) * vs;
  int NL = int(uVx.y + 0.5); float far = uVxL[NL - 1].w * uVx.x * 0.5;
  for (int k = 0; k < 6; k++) {
    vec4 o = vec4(0, 0, 0, 1);   // занятый воксель непрозрачен со всех сторон; светит — только гранями, что смотрят в эту сторону
    if ((mask & (1u << uint(k))) != 0u) {
      vec3 N = vec3(0); N[k >> 1] = (k & 1) == 0 ? 1.0 : -1.0;
      vec4 cn = vxCone(P + N * vs * 1.5, N, 0.7, vs, far, 1.0);   // отскоки и небо: широкий конус от грани
      o.rgb = alb * (direct(P, N, vs) / PI + cn.rgb * uVx.z + vxSky(N, uAtmo.w) * (1.0 - cn.a)) + E;
    }
    imageStore(oRad, ivec3(k * R + id.x, id.y, vc.z), o);
  }
}
#endif
