#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// небо в кубкарту (для окружающего света и отражений); грань — face
#include "common.glsl"
#include "atmosphere.glsl"
#include "sky.glsl"
layout(set = 1, binding = 18) uniform sampler2D tClouds;
#include "clouds_uv.glsl"
layout(push_constant) uniform PC { int face; } pc;
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
vec3 cubeDir(int f, vec2 uv) {
  vec2 p = uv * 2.0 - 1.0;
  if (f == 0) return vec3(1, -p.y, -p.x); if (f == 1) return vec3(-1, -p.y, p.x);
  if (f == 2) return vec3(p.x, 1, p.y); if (f == 3) return vec3(p.x, -1, -p.y);
  if (f == 4) return vec3(p.x, -p.y, 1); return vec3(-p.x, -p.y, -1);
}
void main() {
  vec3 rd = normalize(cubeDir(pc.face, vUV)); vec3 c = skyColor(rd, false);
  if (uCloud1.w > 0.5 && rd.y > 0.0) { vec4 cl = textureLod(tClouds, cloudUV(rd), 0.0); c = c * cl.a + cl.rgb; }   // облака — и в отражениях, и в окружающем свете
  oCol = vec4(c, 1.0);
}
