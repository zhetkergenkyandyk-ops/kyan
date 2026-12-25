#version 460
#extension GL_GOOGLE_include_directive : require
#define TRANSMITTANCE 1
#line 1
// Таблицы неба: TRANSMITTANCE (256×64), MULTISCAT (32×32), SKYVIEW (200×120)
#include "common.glsl"
#include "atmosphere.glsl"
layout(set = 1, binding = 0) uniform sampler2D uTrans; layout(set = 1, binding = 1) uniform sampler2D uMulti;
layout(push_constant) uniform PC { vec3 uViewPos; } pc;
#define uViewPos pc.uViewPos
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;

#ifdef TRANSMITTANCE
void main() {
  float c = 2.0 * vUV.x - 1.0, h = mix(groundR, atmoR, vUV.y);
  vec3 pos = vec3(0, h, 0), sun = normalize(vec3(0, c, -sqrt(max(0.0, 1.0 - c * c))));
  if (raySphere(pos, sun, groundR) > 0.0) { oCol = vec4(0, 0, 0, 1); return; }
  float t = raySphere(pos, sun, atmoR); const int N = 40; vec3 tr = vec3(1); float dt = t / float(N), cur = 0.0;
  for (int i = 0; i < N; i++) { float nt = cur + dt; vec3 p = pos + sun * (cur + nt) * 0.5; vec3 ray, ext; float mie; scatterVals(p, ray, mie, ext); tr *= exp(-dt * ext); cur = nt; }
  oCol = vec4(tr, 1);
}
#endif

#ifdef MULTISCAT
vec3 sphDir(float th, float ph) { return vec3(sin(ph) * sin(th), cos(ph), sin(ph) * cos(th)); }
void main() {
  float c = 2.0 * vUV.x - 1.0, h = mix(groundR, atmoR, vUV.y);
  vec3 pos = vec3(0, h, 0), sun = normalize(vec3(0, c, -sqrt(max(0.0, 1.0 - c * c))));
  vec3 lum = vec3(0), fms = vec3(0); const float S = 8.0; const vec3 albedo = vec3(0.3);
  for (float i = 0.5; i < S; i += 1.0) for (float j = 0.5; j < S; j += 1.0) {
    float th = 2.0 * PI * i / S, ph = acos(1.0 - 2.0 * j / S); vec3 rd = sphDir(th, ph);
    float ag = raySphere(pos, rd, atmoR), gd = raySphere(pos, rd, groundR); float tMax = gd > 0.0 ? gd : ag; if (tMax < 0.0) continue;
    float cs = dot(rd, sun), mp = miePhase(cs), rp = rayleighPhase(-cs);
    vec3 L = vec3(0), tr = vec3(1), f = vec3(0); const int N = 20; float dt = tMax / float(N), cur = 0.0;
    for (int k = 0; k < N; k++) {
      float nt = cur + dt; vec3 p = pos + rd * (cur + nt) * 0.5; vec3 ray, ext; float mie; scatterVals(p, ray, mie, ext);
      vec3 stt = exp(-dt * ext); vec3 sunT = sampleLUT(uTrans, p, sun);
      vec3 rs = ray + mie; vec3 sc = (ray * rp + mie * mp) * sunT;
      L += tr * (sc - sc * stt) / ext; f += tr * (rs - rs * stt) / ext; tr *= stt; cur = nt;
    }
    if (gd > 0.0) { vec3 hp = pos + gd * rd; if (dot(pos, sun) > 0.0) { hp = normalize(hp) * groundR; L += tr * albedo * sampleLUT(uTrans, hp, sun); } }
    fms += f / (S * S); lum += L / (S * S);
  }
  oCol = vec4(lum / (1.0 - fms), 1);
}
#endif

#ifdef SKYVIEW
vec3 raymarch(vec3 pos, vec3 rd, vec3 sun, float tMax) {
  float cs = dot(rd, sun), mp = miePhase(cs), rp = rayleighPhase(-cs);
  vec3 L = vec3(0), tr = vec3(1); const int N = 32; float cur = 0.0;
  for (int i = 0; i < N; i++) {
    float nt = tMax * pow((float(i) + 1.0) / float(N), 1.6), dt = nt - cur; vec3 p = pos + rd * (cur + dt * 0.5);
    vec3 ray, ext; float mie; scatterVals(p, ray, mie, ext); vec3 stt = exp(-dt * ext);
    vec3 sunT = sampleLUT(uTrans, p, sun); vec3 psi = sampleLUT(uMulti, p, sun);
    vec3 rIn = ray * (rp * sunT + psi), mIn = mie * (mp * sunT + psi);
    L += tr * (rIn + mIn - (rIn + mIn) * stt) / ext; tr *= stt; cur = nt;
  }
  return L;
}
void main() {
  float h = length(uViewPos); vec3 up = uViewPos / h; float horizon = acos(sqrt(h * h - groundR * groundR) / h) - 0.5 * PI;
  float az = (vUV.x - 0.5) * 2.0 * PI; float alt;
  if (vUV.y < 0.5) { float c = 1.0 - 2.0 * vUV.y; alt = horizon - c * c * (0.5 * PI + horizon); }
  else { float c = 2.0 * vUV.y - 1.0; alt = horizon + c * c * (0.5 * PI - horizon); }
  vec3 rd = normalize(vec3(cos(alt) * sin(az), sin(alt), -cos(alt) * cos(az)));
  // солнце — в плоскости azimuth 0
  vec3 sunW = normalize(uSunDir.xyz); float sunAlt = asin(clamp(sunW.y, -1.0, 1.0));
  vec3 sun = vec3(0, sin(sunAlt), -cos(sunAlt));
  float ag = raySphere(uViewPos, rd, atmoR), gd = raySphere(uViewPos, rd, groundR); float tMax = gd > 0.0 ? gd : ag;
  oCol = vec4(raymarch(uViewPos, rd, sun, max(tMax, 0.0)), 1);
}
#endif
