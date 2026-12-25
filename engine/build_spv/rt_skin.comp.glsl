#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Скелетные сетки для лучей: положения вершин по костям кадра → плотный буфер (3 числа на вершину), из него строится BLAS.
// Вершина — 11 чисел по 4 байта: положение (0–2), нормаль, UV, номера костей (8, байты), веса (9, байты 0..1), цвет.
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
layout(local_size_x = 64) in;
layout(std430, set = 1, binding = 29) readonly buffer Bones { mat4 bones[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer SrcV { float f[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) writeonly buffer DstV { float f[]; };
layout(push_constant) uniform PC { uvec2 src; uvec2 dst; uint n; uint boneOff; uint nBones; uint pad1; } pc;
void main() {
  uint i = gl_GlobalInvocationID.x; if (i >= pc.n) return;
  SrcV s = SrcV(pc.src); DstV d = DstV(pc.dst); uint b = i * 11u;
  vec3 p = vec3(s.f[b], s.f[b + 1u], s.f[b + 2u]);
  uint jw = floatBitsToUint(s.f[b + 8u]); vec4 w = unpackUnorm4x8(floatBitsToUint(s.f[b + 9u])); w /= max(dot(w, vec4(1)), 1e-4);
  uvec4 j = min(uvec4(jw & 255u, (jw >> 8u) & 255u, (jw >> 16u) & 255u, jw >> 24u), uvec4(max(pc.nBones, 1u) - 1u)); uint o = pc.boneOff;   // хвост до выровненных индексов — не вершины
  mat4 S = bones[o + j.x] * w.x + bones[o + j.y] * w.y + bones[o + j.z] * w.z + bones[o + j.w] * w.w;
  vec3 q = (S * vec4(p, 1.0)).xyz;
  d.f[i * 3u] = q.x; d.f[i * 3u + 1u] = q.y; d.f[i * 3u + 2u] = q.z;
}
