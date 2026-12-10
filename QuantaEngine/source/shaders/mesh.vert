// Сетки: экземпляры (матрица мира + прошлая) → GBuffer или карта теней
#include "common.glsl"
#include "pc_mesh.glsl"
layout(location = 0) in vec3 aPos; layout(location = 1) in vec3 aN; layout(location = 2) in vec2 aUV;
layout(location = 3) in uvec4 aJ; layout(location = 4) in vec4 aW; layout(location = 5) in vec4 aC;
struct Inst { mat4 M; mat4 P; vec4 tint; vec4 extra; };
layout(std430, set = 1, binding = 24) readonly buffer Insts { Inst inst[]; };
layout(location = 0) out vec3 vWP; layout(location = 1) out vec3 vN; layout(location = 2) out vec2 vUV; layout(location = 3) out vec4 vCol;
layout(location = 4) out vec4 vCur; layout(location = 5) out vec4 vPrev; layout(location = 6) out vec3 vLP; layout(location = 7) out vec3 vLN;
void main() {
  Inst I = inst[gl_InstanceIndex];
  vec4 wp = I.M * vec4(aPos, 1.0);
  vWP = wp.xyz; vN = normalize(transpose(inverse(mat3(I.M))) * aN); vUV = aUV * pc.uvXform.xy + pc.uvXform.zw; vCol = (pc.flags & 8) != 0 ? aC * I.tint : I.tint;
  vLP = aPos; vLN = aN;
#ifdef SHADOW
  gl_Position = uShadow[pc.cascade] * wp;
#else
  gl_Position = uViewProj * wp; vCur = uViewProjNJ * wp; vPrev = uPrevViewProj * (I.P * vec4(aPos, 1.0));
#endif
}
