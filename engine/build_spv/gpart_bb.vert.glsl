#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Частицы на видеокарте: спрайты, повёрнутые к камере (6 вершин на частицу из gl_VertexIndex, без буфера вершин).
// Свет считается раз на частицу (здесь, а не в пикселях): небо, солнце с тенью каскада, туман. Растяжение по скорости — искры.
#include "common.glsl"
#include "gpart.glsl"
layout(std430, set = 1, binding = 30) readonly buffer Parts { Part parts[]; };
layout(std430, set = 1, binding = 31) readonly buffer Alive { uint alive[]; };
layout(set = 1, binding = 8) uniform sampler2DArrayShadow tShadow;
layout(set = 1, binding = 10) uniform samplerCube tEnv;
// свет частицы разделён на «всё, кроме солнца» (vBase) и солнце (vSun): солнце фрагментный шейдер освещает по сферической нормали спрайта —
// у клуба дыма светлая и тёмная сторона, а на просвет светятся края
layout(location = 0) out vec3 vBase;           // цвет без солнца (небо, свечение; у светящихся — весь свет)
layout(location = 1) out vec2 vUV;             // −1..1 по квадрату
layout(location = 2) out float vDepth;         // расстояние вдоль взгляда (мягкость у поверхностей)
layout(location = 3) flat out uint vTex;
layout(location = 4) flat out vec4 vSoftA;     // x — мягкость (м), y — непрозрачность, z — 1: свет складывается, w — зерно шума формы
layout(location = 5) out vec3 vSun;            // свет солнца на частицу (без поворота к солнцу)
layout(location = 6) flat out vec3 vLq;        // направление на солнце в осях квадрата (x, y — по спрайту, z — к камере)
layout(location = 7) out vec4 vFog;            // rgb — свет тумана перед частицей, a — пропускание
const vec2 CORNER[6] = vec2[](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(-1.0, 1.0), vec2(-1.0, 1.0), vec2(1.0, -1.0), vec2(1.0, 1.0));
float sunVis(vec3 P) {   // одна выборка каскада (2×2 сравнения в железе) — для мелких частиц хватает
  if (uSunDir.w < 0.5) return 1.0;
  float vd = viewDepth(P);
  int ci = vd < uSplits.x ? 0 : vd < uSplits.y ? 1 : vd < uSplits.z ? 2 : vd < uSplits.w ? 3 : 4;
  if (ci > 3) return 1.0;
  vec4 s = uShadow[ci] * vec4(P + uSunDir.xyz * 0.08, 1.0); vec3 sc = s.xyz / s.w; sc.xy = sc.xy * 0.5 + 0.5;
  if (any(lessThan(sc.xy, vec2(0.0))) || any(greaterThan(sc.xy, vec2(1.0)))) return 1.0;
  return texture(tShadow, vec4(sc.xy, float(ci), sc.z));
}
void main() {
  bool ordered = int(E.look.w + 0.5) == 1;   // спрайты с прозрачностью: все ячейки по порядку, пустые — за пределы экрана
  uint pi = ordered ? uint(gl_InstanceIndex) : alive[gl_InstanceIndex]; Part P = parts[pi];
  if (P.vl.w <= 0.0) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vBase = vSun = vLq = vec3(0.0); vUV = vec2(0.0); vDepth = 0.0; vTex = 0u; vSoftA = vec4(1.0, 0.0, 0.0, 0.0); vFog = vec4(0.0, 0.0, 0.0, 1.0); return; }
  vec2 q = CORNER[gl_VertexIndex];
  float t = clamp(P.pa.w / max(P.vl.w, 1e-4), 0.0, 1.0);
  uint h = partHash(pi, P);
  float size = mix(E.look.x, E.look.y, t) * (1.0 - E.look2.w * float(h & 0xFFFFu) / 65535.0);
  vec4 col = mix(E.col0, E.col1, t);
  vec3 C = P.pa.xyz;
  vec3 R = uInvView[0].xyz, U = uInvView[1].xyz, B = uInvView[2].xyz;   // вправо, вверх, назад (камера смотрит в −Z)
  float vd = max(viewDepth(C), 1e-3);
  // слишком мелкие (меньше полутора пикселей) — не мерцают: размер не меньше 1,5 пикселя, непрозрачность — по площади
  float pxPerM = abs(uProj[1][1]) * uRes.y * 0.5 / (uJitter.w > 0.5 ? 1.0 : vd);
  float px = size * pxPerM, cover = 1.0;
  if (px < 1.5) { cover = max(px / 1.5, 0.0); cover *= cover; size = 1.5 / pxPerM; }
  float ang = float(h >> 16) * (6.2831853 / 65536.0) + P.pa.w * E.look2.z * ((h & 0x100u) != 0u ? 1.0 : -1.0);
  vec2 cs = vec2(cos(ang), sin(ang));
  vec3 ax = R * cs.x + U * cs.y, ay = U * cs.x - R * cs.y;
  vec3 ctr = C; float hx = size * 0.5;
  if (E.look2.y > 0.0) {   // растяжение: хвост длиной |v|·растяжение позади частицы, поперёк — прежняя ширина
    vec3 v = P.vl.xyz - B * dot(P.vl.xyz, B); float L = length(v) * E.look2.y;
    if (L > size * 0.05) { ax = normalize(v); ay = normalize(cross(B, ax)); hx = (size + L) * 0.5; ctr = C - ax * (L * 0.5); }
  }
  vec3 wp = ctr + ax * (q.x * hx) + ay * (q.y * size * 0.5);
  gl_Position = uViewProj * vec4(wp, 1.0);
  vUV = q; vDepth = viewDepth(wp); vTex = uint(E.u2.x);
  // свет
  int mode = int(E.look.w + 0.5);
  float a = clamp(col.a, 0.0, 1.0) * cover;
  vec3 V = uJitter.w > 0.5 ? B : normalize(uCamPos.xyz - C);
  vSun = vec3(0.0); vLq = vec3(0.0, 0.0, 1.0);
  if (mode == 1 && E.u2.y != 0) {
    int ambMode = int(uAmb.w + 0.5);
    vec3 irr = ambMode == 1 ? uAmb.rgb : ambMode == 2 ? vec3(0.0) : (textureLod(tEnv, vec3(0.0, 1.0, 0.0), uAtmo.w).rgb * 0.65 + textureLod(tEnv, V, uAtmo.w).rgb * 0.35);
    vBase = col.rgb * (irr * uMisc.x + E.look.z);
    if (uSunCol.w > 0.5) {   // рассеяние вперёд: частица на фоне солнца светится сильнее
      float fwd = pow(saturate(dot(-V, uSunDir.xyz)), 6.0);
      vSun = col.rgb * uSunCol.rgb * (sunVis(C) * (0.9 + 1.6 * fwd) / PI);
      vec3 Lw = uSunDir.xyz; vLq = vec3(dot(Lw, ax), dot(Lw, ay), dot(Lw, B));
    }
  } else vBase = col.rgb * (mode == 0 ? max(E.look.z, 0.0) : 1.0 + E.look.z);
  // туман (как у непрозрачных): свет частиц со сложением гаснет, у прозрачных — смешивается с цветом тумана
  vFog = vec4(0.0, 0.0, 0.0, 1.0);
  if (uFogCol.w > 0.5) {
    vec3 d = C - uCamPos.xyz; float Ld = length(d); vec3 rd = d / max(Ld, 1e-4);
    float od = uFog.x * Ld;
    if (uFog.y > 0.0) { float b = uFog.y; float h0 = uCamPos.y - uFog.z; float dy = rd.y * Ld; float k = abs(dy) > 1e-3 ? (1.0 - exp(-b * dy)) / (b * dy) : 1.0; od += uFog.x * 4.0 * exp(-b * max(h0, -20.0)) * Ld * k; }
    float T = exp(-od);
    vec3 fc = uFogCol.rgb; if (uSunCol.w > 0.5) fc += uSunCol.rgb / PI * uFog.w * pow(saturate(dot(rd, uSunDir.xyz)), 8.0);
    vFog = vec4(mode == 0 ? vec3(0.0) : fc * (1.0 - T), T);
  }
  vSoftA = vec4(max(E.look2.x, 1e-3), a, mode == 0 ? 1.0 : 0.0, float(h & 1023u) * 0.731);
}
