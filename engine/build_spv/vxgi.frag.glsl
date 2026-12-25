#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Объёмный GI на экране (половинное разрешение): из каждого пикселя — 6 конусов по полусфере через воксели вокруг камеры.
// rgb — свет, пришедший к поверхности (отскоки от всего, что рядом, в том числе за кадром, плюс видимое небо), a — доля видимого неба.
// За пределами объёма — обычный свет неба (плавный переход у края).
#include "common.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler3D tRad;
layout(set = 1, binding = 5) uniform sampler2D gNrm; layout(set = 1, binding = 7) uniform sampler2D gDepth;
layout(set = 1, binding = 10) uniform samplerCube tEnv;
#include "vx.glsl"
void main() {
  float dz = texture(gDepth, vUV).r; if (dz <= 0.0) { oCol = vec4(0, 0, 0, 1); return; }
  vec3 P = worldFromDepth(vUV, dz); vec3 N = decodeN(texture(gNrm, vUV).xy);
  vec4 fb = vec4(vxSky(N, uAtmo.w), 1.0);   // как без GI
  int NL = int(uVx.y + 0.5); float R = uVx.x;
  vec4 Lc = uVxL[NL - 1]; float half_ = Lc.w * R * 0.5; vec3 ctr = Lc.xyz + half_;
  vec3 e3 = abs(P - ctr) / half_; float fade = smoothstep(0.78, 0.94, max(e3.x, max(e3.y, e3.z)));
  int lv = vxLevel(P, 2.0);
  if (lv < 0 || fade >= 1.0) { oCol = fb; return; }
  float vs = uVxL[lv].w; mat3 B = vxBasis(N);
  // набор конусов поворачивается вокруг нормали и старт сдвигается от кадра к кадру: TAA сглаживает пятна грубых уровней
  float j = ign(gl_FragCoord.xy + float(int(uJitter.z) % 16) * 5.588), ang = j * 1.2566;
  float ca = cos(ang), sa = sin(ang); B = mat3(B[0] * ca + B[1] * sa, B[1] * ca - B[0] * sa, B[2]);
  vec3 p0 = P + N * vs;   // старт над поверхностью: свой воксель не закрывает конусы
  float far = half_;
  vec3 sum = vec3(0); float sky = 0.0;
  for (int i = 0; i < 6; i++) {
    vec3 d = B * VX_CONES[i];
    vec4 c = vxCone(p0, d, 0.577, vs * (1.0 + 0.5 * fract(j + float(i) * 0.618)), far, 0.0);
    sum += VX_W[i] * (c.rgb * uVx.z + vxSky(d, uAtmo.w * 0.75) * (1.0 - c.a));
    sky += VX_W[i] * (1.0 - c.a);
  }
  oCol = mix(vec4(sum, sky), fb, fade);
}
