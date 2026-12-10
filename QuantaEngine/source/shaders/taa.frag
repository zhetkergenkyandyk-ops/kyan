// TAA: репроекция по скорости (небо — по направлению), ограничение истории по дисперсии соседей в YCoCg
#include "common.glsl"
layout(push_constant) uniform PC { int uReset; } pc;
#define uReset pc.uReset
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tCur; layout(set = 1, binding = 1) uniform sampler2D tHist; layout(set = 1, binding = 2) uniform sampler2D gVel; layout(set = 1, binding = 7) uniform sampler2D gDepth;
vec3 toY(vec3 c) { return vec3(0.25 * c.r + 0.5 * c.g + 0.25 * c.b, 0.5 * c.r - 0.5 * c.b, -0.25 * c.r + 0.5 * c.g - 0.25 * c.b); }
vec3 fromY(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
vec3 tm(vec3 c) { return c / (1.0 + luma(c)); } vec3 itm(vec3 c) { return c / max(1.0 - luma(c), 1e-4); }
void main() {
  vec2 ts = uRes.zw; vec3 cur = tm(max(texture(tCur, vUV).rgb, 0.0));
  if (uReset == 1) { oCol = vec4(itm(cur), 1); return; }
  // ближайшая по глубине скорость в окрестности 3×3 (края объектов)
  float best = -1.0; vec2 bv = vec2(0); float dz0 = 0.0;
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec2 o = vec2(x, y) * ts; float d = texture(gDepth, vUV + o).r; if (d > best) { best = d; bv = texture(gVel, vUV + o).xy; } }
  vec2 prevUV;
  if (best <= 0.0) {   // небо
    vec3 rd = viewRay(vUV); vec4 pc = uPrevViewProj * vec4(uCamPos.xyz + rd * 1e5, 1.0);
    prevUV = pc.xy / pc.w * 0.5 + 0.5;
  } else prevUV = vUV - bv;
  vec3 m1 = vec3(0), m2 = vec3(0);
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec3 c = toY(tm(max(texture(tCur, vUV + vec2(x, y) * ts).rgb, 0.0))); m1 += c; m2 += c * c; }
  m1 /= 9.0; m2 /= 9.0; vec3 sd = sqrt(max(m2 - m1 * m1, 0.0)); float g = 1.1;
  vec3 h = toY(tm(max(texture(tHist, prevUV).rgb, 0.0)));
  vec3 lo = m1 - sd * g, hi = m1 + sd * g; vec3 cen = (lo + hi) * 0.5, ext = (hi - lo) * 0.5 + 1e-5; vec3 v = h - cen; vec3 r = abs(v / ext); float mx = max(r.x, max(r.y, r.z));
  if (mx > 1.0) h = cen + v / mx;
  float wgt = 0.9;
  if (any(lessThan(prevUV, vec2(0))) || any(greaterThan(prevUV, vec2(1)))) wgt = 0.0;
  float speed = length(bv * uRes.xy); wgt *= mix(1.0, 0.8, saturate(speed / 30.0));
  vec3 res = mix(toY(cur), h, wgt);
  oCol = vec4(itm(fromY(res)), 1);
}
