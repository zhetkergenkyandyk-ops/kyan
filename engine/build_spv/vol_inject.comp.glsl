#version 460
#extension GL_GOOGLE_include_directive : require
#define INJECT 1
#line 1
// Объёмный туман на фрокселях (сетка по экрану 16×16 пикселей × 64 среза глубины, срезы — экспоненциально до uVol.z):
// INJECT — в каждый фроксель: плотность, свет солнца (тень каскадов), ламп (кластеры, тени из атласа) и неба,
//          смешивание с прошлым кадром по репроекции (дрожание срезов → гладкие лучи без шума);
// иначе  — интегрирование вдоль луча: рассеянный свет и пропускание до каждого среза (для прохода освещения).
#include "common.glsl"
layout(local_size_x = 8, local_size_y = 8, local_size_z = 1) in;
layout(push_constant) uniform PC { ivec4 grid; vec4 zp; vec4 jit; } pc;   // grid: x, y, z, история есть; zp: ближняя, log2(дальняя/ближняя), шаг плитки (пикс.); jit: x — сдвиг среза
layout(set = 1, binding = 20, rgba16f) uniform writeonly image3D oVol;
layout(set = 1, binding = 0) uniform sampler3D tSrc;   // INJECT — прошлый кадр, иначе — текущий
#ifdef INJECT
layout(set = 1, binding = 8) uniform sampler2DArrayShadow tShadow; layout(set = 1, binding = 10) uniform samplerCube tEnv;
layout(set = 1, binding = 15) uniform sampler2DArrayShadow tPShadow;
#include "lights.glsl"
layout(std430, set = 1, binding = 27) readonly buffer Clusters { uint clu[]; };
layout(std430, set = 1, binding = 24) readonly buffer PShadowM { mat4 psm[]; };
float sliceDepth(float s) { return pc.zp.x * exp2(s / float(pc.grid.z) * pc.zp.y); }
float hg(float mu, float g) { return (1.0 - g * g) / (4.0 * PI * pow(max(1.0 + g * g - 2.0 * g * mu, 1e-4), 1.5)); }
float sunShadow(vec3 P, float vd) {
  if (uSunDir.w < 0.5) return 1.0;
  int ci = vd < uSplits.x ? 0 : vd < uSplits.y ? 1 : vd < uSplits.z ? 2 : vd < uSplits.w ? 3 : 4; if (ci > 3) return 1.0;
  vec4 s = uShadow[ci] * vec4(P, 1.0); vec3 sc = s.xyz / s.w; sc.xy = sc.xy * 0.5 + 0.5;
  if (any(lessThan(sc.xy, vec2(0.0))) || any(greaterThan(sc.xy, vec2(1.0)))) return 1.0;
  return texture(tShadow, vec4(sc.xy, float(ci), sc.z));
}
float lampShadow(Light Lt, vec3 P) {
  vec3 v = P - Lt.posRange.xyz; vec3 av = abs(v); int face = 0;
  if (lampCube(Lt)) face = (av.x >= av.y && av.x >= av.z) ? (v.x > 0.0 ? 0 : 1) : (av.y >= av.z ? (v.y > 0.0 ? 2 : 3) : (v.z > 0.0 ? 4 : 5));
  int layer = int(Lt.params.w + 0.5) * 6 + face;
  vec4 s = psm[layer] * vec4(P, 1.0); vec3 sc = s.xyz / s.w; sc.xy = sc.xy * 0.5 + 0.5;
  if (any(lessThan(sc.xy, vec2(0.0))) || any(greaterThan(sc.xy, vec2(1.0))) || sc.z > 1.0) return 1.0;
  return texture(tPShadow, vec4(sc.xy, float(layer), sc.z));
}
void main() {
  ivec3 id = ivec3(gl_GlobalInvocationID); if (any(greaterThanEqual(id, pc.grid.xyz))) return;
  vec2 px = (vec2(id.xy) + 0.5 + pc.jit.yz) * pc.zp.z; vec2 uv = clamp(px * uRes.zw, vec2(0.0), vec2(1.0));   // точка внутри плитки — своя в каждом кадре
  float vd = sliceDepth(float(id.z) + pc.jit.x);                    // глубина центра фрокселя (со сдвигом этого кадра)
  vec3 rd = viewRay(uv); vec3 fwd = -vec3(uInvView[2]); vec3 cam = uCamPos.xyz;
  vec3 P = uJitter.w > 0.5 ? worldFromDepth(uv, 1.0) + fwd * vd : cam + rd * (vd / max(dot(rd, fwd), 1e-3));
  float dens = uVol.x; if (uFog.y > 0.0) dens *= exp(-uFog.y * max(P.y - uFog.z, 0.0));
  vec3 L = vec3(0);
  if (uSunCol.w > 0.5) L += uSunCol.rgb * hg(dot(rd, uSunDir.xyz), uVol.y) * sunShadow(P, vd);
  // лампы: огни кластера этого места экрана
  int tX = int(uCluster.x), tY = int(uCluster.y);
  int cx = min(int(px.x) / 32, tX - 1), cy = min(int(px.y) / 32, tY - 1), cs = clamp(int(log2(max(vd, 1e-4)) * uCluster.z + uCluster.w), 0, 15);
  uint hdr = clu[(cs * tY + cy) * tX + cx]; uint off = hdr >> 8u, cnt = hdr & 255u;
  for (uint k = 0u; k < cnt; k++) {
    Light Lt = lights[clu[off + k]]; vec3 dl = Lt.posRange.xyz - P; float d2 = dot(dl, dl); float r = Lt.posRange.w; if (d2 > r * r) continue;
    float d = sqrt(d2); vec3 l = dl / max(d, 1e-4);
    float att = lampAttSimple(Lt, l, max(d2, 0.25));   // вблизи лампы не «взрывается»
    if (att <= 0.0) continue;
    if (Lt.params.w > -0.5) att *= lampShadow(Lt, P);
    L += Lt.color.rgb * att * hg(dot(rd, -l), uVol.y * 0.5);
  }
  L *= uVol.w;
  vec3 amb = textureLod(tEnv, vec3(0, 1, 0), uAtmo.w).rgb * uMisc.x * 0.12 * uVol.w;   // рассеянный свет неба (изотропно, приглушён)
  vec4 cur = vec4((L + amb) * dens, dens);
  // репроекция: где этот фроксель был в прошлом кадре
  if (pc.grid.w > 0 && uJitter.w < 0.5) {
    vec4 pc4 = uPrevViewProj * vec4(P, 1.0);
    if (pc4.w > 0.0) {
      vec2 puv = pc4.xy / pc4.w * 0.5 + 0.5; float ps = log2(max(pc4.w, 1e-4) / pc.zp.x) / pc.zp.y;   // срез 0..1
      if (all(greaterThanEqual(puv, vec2(0))) && all(lessThanEqual(puv, vec2(1))) && ps >= 0.0 && ps <= 1.0) {
        vec4 h = textureLod(tSrc, vec3(puv, ps), 0.0);
        cur = mix(cur, h, 0.9);
      }
    }
  }
  imageStore(oVol, id, cur);
}
#else
void main() {
  ivec2 id = ivec2(gl_GlobalInvocationID.xy); if (any(greaterThanEqual(id, pc.grid.xy))) return;
  vec3 S = vec3(0); float T = 1.0; float prev = 0.0;
  vec2 uv = clamp((vec2(id) + 0.5) * pc.zp.z * uRes.zw, vec2(0.0), vec2(1.0));
  float cosA = max(dot(viewRay(uv), -vec3(uInvView[2])), 0.1);   // срезы — по глубине, путь луча длиннее на 1/cos
  for (int z = 0; z < pc.grid.z; z++) {
    float zf = pc.zp.x * exp2((float(z) + 1.0) / float(pc.grid.z) * pc.zp.y);   // дальняя граница среза
    float dt = (zf - prev) / cosA; prev = zf;
    vec4 v = texelFetch(tSrc, ivec3(id, z), 0);
    float sig = max(v.a, 1e-6); float tr = exp(-sig * dt);
    S += T * v.rgb / sig * (1.0 - tr);   // интеграл рассеяния по срезу (сохраняет энергию при любой длине шага)
    T *= tr;
    imageStore(oVol, ivec3(id, z), vec4(S, T));
  }
}
#endif
