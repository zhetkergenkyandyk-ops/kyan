#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// предфильтрация окружения по GGX (важностная выборка, уровень мипа источника по плотности) → мипы кубкарты отражений
#include "common.glsl"
layout(set = 1, binding = 0) uniform samplerCube tSrc;
layout(push_constant) uniform PC { int face; float rough; float srcRes; float srcMips; } pc;
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
vec3 cubeDir(int f, vec2 uv) {
  vec2 p = uv * 2.0 - 1.0;
  if (f == 0) return vec3(1, -p.y, -p.x); if (f == 1) return vec3(-1, -p.y, p.x);
  if (f == 2) return vec3(p.x, 1, p.y); if (f == 3) return vec3(p.x, -1, -p.y);
  if (f == 4) return vec3(p.x, -p.y, 1); return vec3(-p.x, -p.y, -1);
}
vec2 ham(uint i, uint n) { uint b = i; b = (b << 16u) | (b >> 16u); b = ((b & 0x55555555u) << 1u) | ((b & 0xAAAAAAAAu) >> 1u); b = ((b & 0x33333333u) << 2u) | ((b & 0xCCCCCCCCu) >> 2u);
  b = ((b & 0x0F0F0F0Fu) << 4u) | ((b & 0xF0F0F0F0u) >> 4u); b = ((b & 0x00FF00FFu) << 8u) | ((b & 0xFF00FF00u) >> 8u); return vec2(float(i) / float(n), float(b) * 2.3283064365386963e-10); }
void main() {
  vec3 N = normalize(cubeDir(pc.face, vUV)); vec3 V = N;
  if (pc.rough < 0.01) { oCol = vec4(textureLod(tSrc, N, 0.0).rgb, 1); return; }
  float a = pc.rough * pc.rough; vec3 up = abs(N.y) < 0.999 ? vec3(0, 1, 0) : vec3(1, 0, 0); vec3 T = normalize(cross(up, N)), B = cross(N, T);
  vec3 acc = vec3(0); float w = 0.0; const uint S = 96u;
  float saTexel = 4.0 * PI / (6.0 * pc.srcRes * pc.srcRes);
  for (uint i = 0u; i < S; i++) {
    vec2 x = ham(i, S); float ph = 2.0 * PI * x.x; float ct = sqrt((1.0 - x.y) / (1.0 + (a * a - 1.0) * x.y)), st = sqrt(1.0 - ct * ct);
    vec3 H = T * (st * cos(ph)) + B * (st * sin(ph)) + N * ct; vec3 L = normalize(2.0 * dot(V, H) * H - V);
    float nl = dot(N, L); if (nl <= 0.0) continue;
    float nh = saturate(dot(N, H)); float d = (nh * nh * (a * a - 1.0) + 1.0); float D = a * a / (PI * d * d);
    float pdf = D * 0.25 + 1e-4; float saS = 1.0 / (float(S) * pdf);
    float lod = clamp(0.5 * log2(saS / saTexel) + 1.0, 0.0, pc.srcMips - 1.0);
    acc += textureLod(tSrc, L, lod).rgb * nl; w += nl;
  }
  oCol = vec4(acc / max(w, 1e-4), 1);
}
