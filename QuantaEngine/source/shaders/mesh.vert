// Сетки: экземпляры (матрица мира + прошлая) → GBuffer или карта теней
#include "common.glsl"
#include "pc_mesh.glsl"
layout(location = 0) in vec3 aPos; layout(location = 1) in vec3 aN; layout(location = 2) in vec2 aUV;
layout(location = 3) in uvec4 aJ; layout(location = 4) in vec4 aW; layout(location = 5) in vec4 aC;
layout(location = 0) out vec3 vWP; layout(location = 1) out vec3 vN; layout(location = 2) out vec2 vUV; layout(location = 3) out vec4 vCol;
layout(location = 4) out vec4 vCur; layout(location = 5) out vec4 vPrev; layout(location = 6) out vec3 vLP; layout(location = 7) out vec3 vLN;
layout(location = 8) flat out uint vI;
void main() {
  uint id = remap[gl_InstanceIndex]; vI = id;
  mat4 M = inst[id].M;
  vec4 wp = M * vec4(aPos, 1.0);
  vec4 uvx = inst[id].uvXform; int fl = inst[id].flags.x;
  vUV = aUV * uvx.xy + uvx.zw; vCol = (fl & 8) != 0 ? aC * inst[id].tint : inst[id].tint;
  vLP = aPos; vLN = aN; vWP = wp.xyz;
#ifdef SHADOW
  gl_Position = pc.vp * wp; vN = aN; vCur = vec4(0); vPrev = vec4(0);
#else
  // нормали: присоединённая матрица (дешевле обратной), знак — по определителю (зеркальный масштаб)
  mat3 m = mat3(M); vec3 c0 = cross(m[1], m[2]), c1 = cross(m[2], m[0]), c2 = cross(m[0], m[1]);
  float det = dot(m[0], c0); vN = normalize(mat3(c0, c1, c2) * aN) * (det < 0.0 ? -1.0 : 1.0);
  gl_Position = uViewProj * wp; vCur = uViewProjNJ * wp; vPrev = uPrevViewProj * (inst[id].P * vec4(aPos, 1.0));
#endif
}
