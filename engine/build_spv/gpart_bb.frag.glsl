#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Частицы на видеокарте: пиксели спрайта. Глубина сцены — вручную (цель без буфера глубины): за поверхностью — нет,
// у поверхности — плавно гаснет (мягкие частицы, без резкой линии пересечения с полом и стенами).
// Без текстуры — мягкий клуб с шумом по краям; солнце освещает его по сферической нормали (объём, светлые края на просвет).
#include "common.glsl"
layout(location = 0) in vec3 vBase; layout(location = 1) in vec2 vUV; layout(location = 2) in float vDepth;
layout(location = 3) flat in uint vTex; layout(location = 4) flat in vec4 vSoftA;
layout(location = 5) in vec3 vSun; layout(location = 6) flat in vec3 vLq; layout(location = 7) in vec4 vFog;
layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 7) uniform sampler2D tDepth;
float vnoise(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash12(i), hash12(i + vec2(1.0, 0.0)), f.x), mix(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0, 1.0)), f.x), f.y); }
void main() {
  float sd = linDepth(texelFetch(tDepth, ivec2(gl_FragCoord.xy), 0).r);
  float fade = saturate((sd - vDepth) / vSoftA.x) * saturate((vDepth - 0.06) * 4.0);
  if (fade <= 0.0) discard;
  float r2 = dot(vUV, vUV);
  vec3 rgb; float a;
  bool add = vSoftA.z > 0.5;
  if (vTex != 0u) { vec4 tx = texture(TEX(vTex), vUV * vec2(0.5, -0.5) + 0.5); rgb = (vBase + vSun * saturate(vLq.z * 0.5 + 0.5)) * tx.rgb; a = tx.a; }
  else {
    if (r2 >= 1.0) discard;
    float d = 1.0 - r2;
    vec2 sp = vUV * 1.9 + vSoftA.w;   // шум формы: свой у каждой частицы
    float n = vnoise(sp) * 0.62 + vnoise(sp * 2.3 + 7.1) * 0.38;
    a = add ? d * d : smoothstep(0.0, 1.0, saturate(d * (0.35 + 1.3 * n)));
    vec3 N = vec3(vUV, sqrt(d));   // сфера, вписанная в спрайт (z — к камере)
    float sh = saturate(dot(N, vLq) * 0.6 + 0.4);
    rgb = vBase + vSun * sh;
  }
  rgb = rgb * vFog.a + vFog.rgb;
  a *= vSoftA.y * fade;
  oCol = vec4(rgb * a, add ? 0.0 : a);
}
