#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Сетка редактора на плоскости y=0 (поверх итоговой картинки, с учётом глубины сцены): клетки 1 м и 10 м, оси X (красная) и Z (синяя)
#include "common.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 7) uniform sampler2D gDepth;
layout(push_constant) uniform PC { float plane; int axis; float step0; float opacity; } pc;
float gridLine(vec2 p, float s, float w) { vec2 q = p / s; vec2 g = abs(fract(q - 0.5) - 0.5) / max(fwidth(q), 1e-5); return 1.0 - saturate(min(g.x, g.y) - w + 1.0); }
void main() {
  vec3 ro, rd;
  if (uJitter.w > 0.5) { ro = worldFromDepth(vUV, 1.0); rd = viewRay(vUV); } else { ro = uCamPos.xyz; rd = viewRay(vUV); }
  if (abs(rd.y) < 1e-5) discard;
  float t = (pc.plane - ro.y) / rd.y; if (t <= 0.0) discard;
  vec3 P = ro + rd * t;
  vec4 c = uViewProjNJ * vec4(P, 1.0); float pd = c.z / c.w;
  // сцена ближе (обратный Z). Допуск — на наклон глубины за пиксель: глубина сцены может быть другого разрешения (масштаб рендера)
  // и с дрожанием TAA, и пол на высоте сетки иначе закрывал бы её полосами
  float sd = texture(gDepth, vUV).r; float occl = sd > pd * 1.0005 + fwidth(pd) * 1.5 ? 1.0 : 0.0;
  float dist = uJitter.w > 0.5 ? 10.0 : length(P - uCamPos.xyz); float h = max(abs(uCamPos.y - pc.plane), 1.0);
  // уровень детализации сетки: по высоте камеры
  float lvl = floor(log(h) / log(10.0)); float s0 = pc.step0 * pow(10.0, max(lvl, 0.0)); float k = fract(log(h) / log(10.0));
  float g1 = gridLine(P.xz, s0, 1.0) * (1.0 - k), g2 = gridLine(P.xz, s0 * 10.0, 1.3);
  float fade = 1.0 - smoothstep(h * 12.0, h * 40.0 + 60.0, dist);
  fade *= smoothstep(0.0, 0.15, abs(rd.y));
  vec4 col = vec4(0.62, 0.66, 0.74, max(g1 * 0.22, g2 * 0.42) * fade);
  // оси
  vec2 fw = fwidth(P.xz) * 1.4;
  float ax = 1.0 - smoothstep(fw.y * 0.5, fw.y, abs(P.z)), az = 1.0 - smoothstep(fw.x * 0.5, fw.x, abs(P.x));
  if (ax > 0.0) col = mix(col, vec4(0.96, 0.25, 0.32, 0.85 * fade), ax);
  if (az > 0.0) col = mix(col, vec4(0.27, 0.55, 0.97, 0.85 * fade), az);
  col.a *= mix(1.0, 0.0, occl) * pc.opacity;
  if (col.a < 0.003) discard;
  oCol = col;
}
