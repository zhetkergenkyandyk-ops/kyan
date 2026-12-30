// Шумоподавление непрямого света и AO лучами (à-trous): несколько проходов 3×3 с шагом 1, 2, 4, 8 — ширина большая, выборок мало.
// Соседи — той же поверхности: веса по глубине и нормали. Яркость сравнивается с шумом этого пикселя (разброс и число накопленных кадров):
// где накоплено много, размытие почти не трогает картинку; только что открывшееся место размывается сильно.
#include "common.glsl"
layout(push_constant) uniform PC { float step; float ao; float sharp; float last; } pc;   // ao — размывать ли AO в этом проходе
// расстояние точки соседа до плоскости этого пикселя (по глубине и месту на экране): на косых стенах и потолке соседи не теряются, а чужие поверхности не примешиваются
vec3 plK; void plInit(vec3 N) { plK = vec3(dot(N, uInvView[0].xyz) / uProj[0][0], dot(N, uInvView[1].xyz) / uProj[1][1], -dot(N, uInvView[2].xyz)); }
float plD(vec2 uv, float z) { vec2 n = uv * 2.0 - 1.0; return uJitter.w > 0.5 ? dot(plK.xy, n) + plK.z * z : z * (plK.z + dot(plK.xy, n)); }
#ifdef REFL   // отражения: та же очистка, ширина — по шероховатости (зеркало не трогаем)
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tSrc; layout(set = 1, binding = 2) uniform sampler2D tAux; layout(set = 1, binding = 5) uniform sampler2D gNrm;
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy), sz = textureSize(tSrc, 0), mx = sz - 1; vec4 c0 = texelFetch(tSrc, p, 0), x = texelFetch(tAux, p, 0); float rough = x.z;
  if (c0.a > 1e5 || rough < 0.08 || pc.step > 1.0 + rough * 24.0 || (x.x > 24.0 && sqrt(x.y / x.x) < luma(c0.rgb) * 0.03)) { oCol = c0; return; }
  vec2 inv = 1.0 / vec2(sz); vec3 N = decodeN(textureLod(gNrm, vUV, 0.0).xy); float l0 = luma(c0.rgb), n = max(x.x, 1.0), st = pc.step;
  float sl = n < 4.0 ? 1e3 : (sqrt(x.y / n) * 6.0 + l0 * 0.04) / pc.sharp + 1e-4, zk = 1.0 / (0.004 * c0.a * sqrt(st) + 0.005), pw = mix(128.0, 16.0, saturate(rough * 2.0)); vec3 s = c0.rgb; float w = 1.0; plInit(N); float z0 = plD(vUV, c0.a);
  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { if ((i | j) == 0) continue;
    ivec2 q = clamp(p + ivec2(i, j) * int(st), ivec2(0), mx); vec2 uq = (vec2(q) + 0.5) * inv; vec4 c = texelFetch(tSrc, q, 0), m = textureLod(gNrm, uq, 0.0); if (abs(m.z - rough) > 0.1) continue;
    float k = (i != 0 && j != 0 ? 0.36 : 0.6) * exp(-abs(plD(uq, c.a) - z0) * zk) * pow(max(dot(N, decodeN(m.xy)), 1e-4), pw) * exp(-abs(luma(c.rgb) - l0) / sl); s += c.rgb * k; w += k; }
  oCol = vec4(s / w, c0.a);
}
#else
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oAO; layout(location = 1) out vec4 oGI;
layout(set = 1, binding = 0) uniform sampler2D tGI; layout(set = 1, binding = 1) uniform sampler2D tAO; layout(set = 1, binding = 2) uniform sampler2D tGuide; layout(set = 1, binding = 5) uniform sampler2D gNrm;
void main() {
  ivec2 p = ivec2(gl_FragCoord.xy), sz = textureSize(tGI, 0), mx = sz - 1; vec4 g = texelFetch(tGuide, p, 0), c0 = texelFetch(tGI, p, 0); float a0 = texelFetch(tAO, p, 0).r;
  if (g.g > 1e5) { oAO = vec4(a0, g.g, 0, 0); oGI = c0; return; }
  vec2 inv = 1.0 / vec2(sz); vec3 N = decodeN(textureLod(gNrm, vUV, 0.0).xy); float l0 = luma(c0.rgb), n = max(g.b, 1.0);
  float sl = n < 4.0 ? 1e3 : (sqrt(g.a / n) * 6.0 + l0 * 0.04 * sqrt(pc.step)) / pc.sharp + 1e-4, st = pc.step, zk = 1.0 / (0.004 * g.g * sqrt(st) + 0.005); plInit(N); float z0 = plD(vUV, g.g);
  if (pc.step > 3.0 && n > 24.0 && sqrt(g.a / n) < l0 * 0.02) { oAO = vec4(a0, g.g, 0, 0); oGI = c0; return; }   // уже чисто — дальние проходы не нужны
  vec4 s = c0; float w = 1.0, sa = a0, wa = 1.0;
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { if ((x | y) == 0) continue;
    ivec2 q = clamp(p + ivec2(x, y) * int(st), ivec2(0), mx); vec2 az = texelFetch(tAO, q, 0).rg, uq = (vec2(q) + 0.5) * inv; vec4 c = texelFetch(tGI, q, 0);
    float k = (x != 0 && y != 0 ? 0.36 : 0.6) * exp(-abs(plD(uq, az.y) - z0) * zk), nn = max(dot(N, decodeN(textureLod(gNrm, uq, 0.0).xy)), 0.0); nn *= nn; nn *= nn; k *= nn * nn;
    if (pc.ao > 0.5) { sa += az.x * k; wa += k; }
    k *= exp(-abs(luma(c.rgb) - l0) / sl); s += c * k; w += k; }
  oAO = vec4(sa / wa, g.g, 0, 0); oGI = s / w;
}
#endif
