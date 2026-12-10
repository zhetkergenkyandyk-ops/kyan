// SSAO в половинном разрешении: полусфера по нормали, 16 выборок; r — затенение, g — линейная глубина (для размытия и масштабирования)
#include "common.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 5) uniform sampler2D gNrm; layout(set = 1, binding = 7) uniform sampler2D gDepth;
void main() {
  float dz = texture(gDepth, vUV).r; if (dz <= 0.0) { oCol = vec4(1, 1e6, 0, 0); return; }
  vec3 P = worldFromDepth(vUV, dz); vec3 N = decodeN(texture(gNrm, vUV).xy); float vd0 = linDepth(dz);
  float R = uSSAO.x; bool ortho = uJitter.w > 0.5;
  float j = ign(gl_FragCoord.xy + float(int(uJitter.z) % 8) * 7.1); float ang = j * 6.2831;
  vec3 T = normalize(abs(N.y) < 0.9 ? cross(N, vec3(0, 1, 0)) : cross(N, vec3(1, 0, 0))); vec3 B = cross(N, T);
  float occ = 0.0; const int S = 16;
  for (int i = 0; i < S; i++) {
    float fi = (float(i) + j) / float(S); float a = ang + float(i) * 2.399963; float r = sqrt(fi);
    vec3 h = T * (cos(a) * r) + B * (sin(a) * r) + N * sqrt(max(0.0, 1.0 - r * r));
    vec3 s = P + N * 0.02 + h * R * (0.15 + 0.85 * fi * fi);
    vec4 c = uViewProj * vec4(s, 1.0); vec2 uv = c.xy / c.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1)))) continue;
    float sd = texture(gDepth, uv).r; if (sd <= 0.0) continue;
    float diff = (ortho ? viewDepth(s) : c.w) - linDepth(sd);
    occ += step(0.02, diff) * smoothstep(R * 2.0, 0.0, diff);
  }
  oCol = vec4(pow(saturate(1.0 - occ / float(S) * uSSAO.y), uSSAO.z), vd0, 0, 0);
}
