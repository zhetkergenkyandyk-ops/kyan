#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Виртуальные тени: какие страницы нужны этому кадру. Пиксель экрана (через один, по кадрам — со сдвигом) → уровень
// по размеру пикселя → страницы под ним с запасом на ядро фильтра. Биты страниц: уровень × 32 строки по 32 бита (окно уровня).
// Процессор читает их через FRAMES кадров и рисует недостающие страницы.
#define VSM_MARK 1
#include "common.glsl"
#include "vsm.glsl"
layout(local_size_x = 8, local_size_y = 8) in;
layout(set = 1, binding = 5) uniform sampler2D gNrm; layout(set = 1, binding = 6) uniform sampler2D gEm; layout(set = 1, binding = 7) uniform sampler2D gDepth;
layout(std430, set = 1, binding = 31) buffer Req { uint req[]; };
layout(push_constant) uniform PC { ivec4 p; } pc;   // xy — сдвиг пикселя в квадрате 2×2, zw — размер кадра
shared uint sreq[VSM_NL * VSM_W];
void main() {
  uint li = gl_LocalInvocationIndex;
  for (uint i = li; i < uint(VSM_NL * VSM_W); i += 64u) sreq[i] = 0u;
  barrier();
  ivec2 pix = ivec2(gl_GlobalInvocationID.xy) * 2 + pc.p.xy;
  if (all(lessThan(pix, pc.p.zw))) {
    float dz = texelFetch(gDepth, pix, 0).r;
    vec4 E = texelFetch(gEm, pix, 0); vec3 N = decodeN(texelFetch(gNrm, pix, 0).xy);
    bool foliage = E.a > 0.1;
    if (dz > 0.0 && E.a <= 0.5 && (dot(N, uSunDir.xyz) > 0.0 || foliage)) {
      vec2 uv = (vec2(pix) + 0.5) / vec2(pc.p.zw);
      vec3 P = worldFromDepth(uv, dz); float vd = linDepth(dz);
      if (vd <= uSplits.w) {
        vec3 q = vsmLS(P); int l = vsmLevel(q.xy, vd);
        float r = 52.0 / float(VSM_P);   // ядро фильтра, поиск заслоняющих и смещения — в страницах уровня
        vec2 g = vsmWin(q.xy, l); ivec2 a = ivec2(floor(g - r)), b = ivec2(floor(g + r));
        a = max(a, ivec2(0)); b = min(b, ivec2(VSM_W - 1));
        for (int y = a.y; y <= b.y; y++) { uint bits = 0u; for (int x = a.x; x <= b.x; x++) bits |= 1u << uint(x); if (bits != 0u) atomicOr(sreq[l * VSM_W + y], bits); }
      }
    }
  }
  barrier();
  for (uint i = li; i < uint(VSM_NL * VSM_W); i += 64u) if (sreq[i] != 0u) atomicOr(req[i], sreq[i]);
}
