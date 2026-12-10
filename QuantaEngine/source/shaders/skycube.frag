// небо в кубкарту (для окружающего света и отражений); грань — face
#include "common.glsl"
#include "atmosphere.glsl"
#include "sky.glsl"
layout(push_constant) uniform PC { int face; } pc;
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
vec3 cubeDir(int f, vec2 uv) {
  vec2 p = uv * 2.0 - 1.0;
  if (f == 0) return vec3(1, -p.y, -p.x); if (f == 1) return vec3(-1, -p.y, p.x);
  if (f == 2) return vec3(p.x, 1, p.y); if (f == 3) return vec3(p.x, -1, -p.y);
  if (f == 4) return vec3(p.x, -p.y, 1); return vec3(-p.x, -p.y, -1);
}
void main() { oCol = vec4(skyColor(normalize(cubeDir(pc.face, vUV)), false), 1.0); }
