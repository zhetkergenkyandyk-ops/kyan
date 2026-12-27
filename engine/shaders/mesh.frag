// GBuffer: 0 — альбедо + AO, 1 — нормаль (окт) + шероховатость + металл, 2 — скорость, 3 — свечение + флаги
// Вариант SHADOW — только отсечение по альфе (непрозрачные тени рисуются вовсе без фрагментного шейдера).
// Вариант PICK (вьюпорт редактора) — ещё одна цель: номер рисунка + 1 и глубина (выбор мышью, как hit proxies в UE).
// Вариант SHADOW + SELMASK (вьюпорт редактора) — маска выделенных и наведённых без заслоняющих объектов (как CustomDepth в UE5): по ней — обводка.
#include "common.glsl"
#include "pc_mesh.glsl"
layout(location = 0) in vec3 vWP; layout(location = 1) in vec3 vN; layout(location = 2) in vec2 vUV; layout(location = 3) in vec4 vCol;
layout(location = 4) in vec4 vCur; layout(location = 5) in vec4 vPrev; layout(location = 6) in vec3 vLP; layout(location = 7) in vec3 vLN;
layout(location = 8) flat in uint vI; layout(location = 9) flat in uint vK;
#if defined(FORWARD)
// прозрачные (стекло, вода): прямое освещение поверх готовой картинки; фон для преломления — копия HDR (a — линейная глубина)
layout(location = 0) out vec4 oCol;
#ifdef PICK
layout(location = 1) out uvec2 oPick;
#endif
layout(set = 1, binding = 0) uniform sampler2D tScene; layout(set = 1, binding = 10) uniform samplerCube tEnv;
#include "lighting.glsl"
#elif defined(VOXEL)
// вокселизация для GI: альбедо (a — занято), нормаль, свечение; уровень — в pc.lightPos.x
layout(set = 1, binding = 20, rgba8) uniform writeonly image3D vxAlb; layout(set = 1, binding = 21, r32ui) uniform uimage3D vxMask;   // маска граней: куда смотрят поверхности
layout(set = 1, binding = 22, rgba16f) uniform writeonly image3D vxEm;
#elif !defined(SHADOW)
layout(location = 0) out vec4 o0; layout(location = 1) out vec4 o1; layout(location = 2) out vec2 o2; layout(location = 3) out vec4 o3;
#ifdef PICK
layout(location = 4) out uvec2 oPick;
#endif
#endif
#ifdef SELMASK
layout(location = 0) out vec2 oMask;   // r — выделен, g — наведён (смешивание MAX объединяет объекты)
layout(std430, set = 1, binding = 26) readonly buffer SelF { uint selF[]; };   // флаги по номеру рисунка: 1 — выделен, 2 — наведён
#endif
int gFlags; vec4 gUV;
mat3 cotangent(vec3 N, vec3 p, vec2 uv) {
  vec3 dp1 = dFdx(p), dp2 = dFdy(p); vec2 du1 = dFdx(uv), du2 = dFdy(uv);
  vec3 dp2p = cross(dp2, N), dp1p = cross(N, dp1);
  vec3 T = dp2p * du1.x + dp1p * du2.x, B = dp2p * du1.y + dp1p * du2.y;
  float inv = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-12); return mat3(T * inv, B * inv, N);
}
// трипланарная выборка (по локальным координатам, масштаб UV)
vec4 tri(uint t, vec3 p, vec3 n) {
  vec3 w = pow(abs(n), vec3(4.0)); w /= (w.x + w.y + w.z);
  vec2 s = gUV.xy; vec2 o = gUV.zw;
  return texture(TEX(t), p.zy * s + o, uTune.x) * w.x + texture(TEX(t), p.xz * s + o, uTune.x) * w.y + texture(TEX(t), p.xy * s + o, uTune.x) * w.z;
}
vec4 samp(uint t) { if (t == 0u) return vec4(1); return (gFlags & 4) != 0 ? tri(t, vLP, vLN) : texture(TEX(t), vUV, uTune.x); }
// ---- ландшафт (вид материала 2): четыре слоя по весам в цвете вершин ----
// tex: x — альбедо слоёв 1|2, y — 3|4, z — нормали 1|2, w — 3|4 (по 16 бит); uvXform — 1/плитка слоя; rmac — шероховатость слоёв;
// albedo: x — слой склонов (0 — нет), y — косинус угла склона, z — ширина перехода, w — сила нормалей; emission.xyz и .w — оттенки слоёв (по байту на канал)
uint tHalf(uint v, int l) { return (l & 1) == 0 ? (v & 0xFFFFu) : (v >> 16u); }
// оттенок упакован целым < 2^24: round, а не +0.5 (16777215 + 0.5 во float — уже 2^24, белый стал бы чёрным)
vec3 tUnpack(float f) { uint u = uint(round(clamp(f, 0.0, 16777215.0))); return pow(vec3(float(u & 255u), float((u >> 8u) & 255u), float((u >> 16u) & 255u)) / 255.0, vec3(2.2)); }
vec4 tWeights(vec3 N) {
  vec4 w = max(vCol, vec4(0.0)); w /= max(w.x + w.y + w.z + w.w, 1e-4);
  int sl = int(inst[vI].albedo.x + 0.5);
  if (sl > 0) { float t = 1.0 - smoothstep(inst[vI].albedo.y - inst[vI].albedo.z, inst[vI].albedo.y + inst[vI].albedo.z, N.y);
    vec4 one = vec4(sl == 1 ? 1.0 : 0.0, sl == 2 ? 1.0 : 0.0, sl == 3 ? 1.0 : 0.0, sl == 4 ? 1.0 : 0.0); w = mix(w, one, t); }
  return w;
}
vec4 tSample(uint t, float sc, vec3 N) {   // слой: сверху — по XZ, на крутых склонах — трипланарно
  vec3 p = vLP; vec3 w = pow(abs(N), vec3(4.0)); w /= (w.x + w.y + w.z);
  if (w.y > 0.98) return texture(TEX(t), p.xz * sc, uTune.x);
  return texture(TEX(t), p.zy * sc, uTune.x) * w.x + texture(TEX(t), p.xz * sc, uTune.x) * w.y + texture(TEX(t), p.xy * sc, uTune.x) * w.z;
}
float tNoise(vec2 p) {
  vec2 i = floor(p), f = p - i, u = f * f * (3.0 - 2.0 * f);
  vec4 h = fract(sin(vec4(dot(i, vec2(127.1, 311.7)), dot(i + vec2(1, 0), vec2(127.1, 311.7)), dot(i + vec2(0, 1), vec2(127.1, 311.7)), dot(i + vec2(1, 1), vec2(127.1, 311.7)))) * 43758.5453);
  return mix(mix(h.x, h.y, u.x), mix(h.z, h.w, u.x), u.y);
}
// слои смешиваются «по высоте» (светлое выступает над тёмным: камни торчат из земли, трава — из грязи);
// вторая выборка с другим масштабом и поворотом ломает повтор плитки, крупные пятна разбивают однотонность
vec4 tAlbedo(uvec4 tx, inout vec4 w, vec3 N) {
  vec4 uvs = inst[vI].uvXform; vec4 em = inst[vI].emission;
  vec3 tint[4] = vec3[4](tUnpack(em.x), tUnpack(em.y), tUnpack(em.z), tUnpack(em.w));
  float break1 = smoothstep(0.35, 0.65, tNoise(vLP.xz * 0.11)); vec3 col[4]; vec4 h = vec4(-10.0);
  float near = 1.0 - smoothstep(6.0, 22.0, length(vWP - uCamPos.xyz));
  for (int l = 0; l < 4; l++) { col[l] = vec3(0); if (w[l] < 0.004) continue; uint t = tHalf(l < 2 ? tx.x : tx.y, l);
    vec3 s = vec3(0.5);
    if (t != 0u) {
      s = tSample(t, uvs[l], N).rgb;
      vec2 q = mat2(0.73, -0.68, 0.68, 0.73) * vLP.xz * uvs[l] * 0.31 + 0.37;
      vec3 big = texture(TEX(t), q, uTune.x).rgb;
      s = mix(s, big, 0.18 + 0.34 * break1);
      if (near > 0.01) { float d = dot(texture(TEX(t), vLP.xz * uvs[l] * 5.3 + 0.11, uTune.x).rgb, vec3(0.33)); s *= mix(1.0, clamp(d / max(dot(big, vec3(0.33)), 0.02), 0.55, 1.6), 0.45 * near); }
    }
    col[l] = s * tint[l];
    h[l] = w[l] + sqrt(max(dot(s, vec3(0.3, 0.55, 0.15)), 0.0)) * 0.55;
  }
  float top = max(max(h.x, h.y), max(h.z, h.w)) - 0.14;
  vec4 nw = max(h - top, vec4(0.0)) * step(vec4(0.004), w); float sum = nw.x + nw.y + nw.z + nw.w; if (sum > 1e-4) w = nw / sum;
  vec3 c = col[0] * w.x + col[1] * w.y + col[2] * w.z + col[3] * w.w;
  float m1 = tNoise(vLP.xz * 0.017 + 5.3), m2 = tNoise(vLP.xz * 0.071 + 1.7);
  c *= 0.72 + 0.56 * (m1 * 0.65 + m2 * 0.35);
  c *= mix(vec3(1.06, 1.0, 0.90), vec3(0.93, 1.02, 1.05), tNoise(vLP.xz * 0.033 + 9.1));
  int style = int(float(inst[vI].flags.y) * 0.01 + 0.5);
  if ((style & 2) != 0) {   // осадочные пласты на обрывах
    float steep = smoothstep(0.12, 0.45, 1.0 - normalize(vN).y);
    if (steep > 0.0) {
      float yy = vLP.y + tNoise(vLP.xz * 0.045) * 4.0 + tNoise(vLP.xz * 0.23) * 0.7;
      float band = tNoise(vec2(yy * 0.19, 3.7)) * 0.6 + tNoise(vec2(yy * 0.67, 8.2)) * 0.3 + tNoise(vec2(yy * 2.3, 1.4)) * 0.1;
      float crack = smoothstep(0.62, 0.9, tNoise(vec2((vLP.x + vLP.z) * 0.55, yy * 0.07)));
      c *= mix(1.0, (0.45 + 1.15 * band) * (1.0 - 0.3 * crack), steep);
      c *= mix(vec3(1.0), mix(vec3(1.10, 0.93, 0.82), vec3(0.95, 1.03, 1.08), tNoise(vec2(yy * 0.11, 0.5))), steep);
    }
  }
  return vec4(c, 1.0);
}
vec3 tNormal(uvec4 tx, vec4 w, vec3 N) {
  vec4 uvs = inst[vI].uvXform; vec3 tn = vec3(0); float k = 0.0;
  for (int l = 0; l < 4; l++) { if (w[l] < 0.004) continue; uint t = tHalf(l < 2 ? tx.z : tx.w, l);
    vec3 s = t != 0u ? texture(TEX(t), vLP.xz * uvs[l], uTune.x).xyz * 2.0 - 1.0 : vec3(0, 0, 1); tn += s * w[l]; k += w[l]; }
  if (k <= 0.0) return N;
  tn.xy *= inst[vI].albedo.w; vec3 res = normalize(cotangent(N, vWP, vLP.xz) * normalize(tn + vec3(0, 0, 1e-4)));
  int style = int(float(inst[vI].flags.y) * 0.01 + 0.5);
  if ((style & 1) != 0) {   // ветровая рябь: гребни поперёк ветра, изогнутые шумом; вдали гаснет, чтобы не мерцать
    float fade = (1.0 - smoothstep(12.0, 45.0, length(vWP - uCamPos.xyz))) * smoothstep(0.90, 0.975, N.y) * smoothstep(0.3, 0.6, tNoise(vLP.xz * 0.06 + 4.0));
    if (fade > 0.0) {
      vec2 d = vec2(0.86, 0.51);
      float ph = dot(vLP.xz, d) * 14.0 + tNoise(vLP.xz * 0.35) * 7.0 + tNoise(vLP.xz * 1.3) * 2.0;
      float amp = (style & 4) != 0 ? 0.11 * smoothstep(0.35, 0.7, tNoise(vLP.xz * 0.21 + 11.0)) : 0.30;
      if ((style & 4) != 0) ph += tNoise(vLP.xz * 0.9) * 5.0;
      res = normalize(res + vec3(d.x, 0.0, d.y) * (cos(ph) + 0.35 * cos(ph * 2.0)) * amp * fade);
    }
  }
  return res;
}
float tRough(vec4 w) { return dot(w, inst[vI].rmac); }
// лава (вид 3): две выборки в разных масштабах, искривлённые шумом и медленно текущие, — плитка не читается
vec4 lavaSamp(uint t) {
  if (t == 0u) return vec4(1);
  float tm = inst[vI].emission.r > 0.0 ? uCamPos.w : 0.0; vec2 w = vec2(tNoise(vWP.xz * 0.045), tNoise(vWP.xz * 0.045 + 31.0)) - 0.5;
  vec4 a = texture(TEX(t), vUV + w * 1.6 + vec2(tm * 0.004, 0.0), uTune.x);
  vec4 b = texture(TEX(t), mat2(0.73, -0.68, 0.68, 0.73) * vUV * 0.43 + w * 0.7 - vec2(0.0, tm * 0.002) + 0.31, uTune.x);
  return mix(a, b, smoothstep(0.35, 0.65, tNoise(vWP.xz * 0.019 + 7.0)));
}
// ---- кожа животных (вид 4): чешуя, мех, влажная кожа или морщинистая шкура из объёмного шума в позе привязки ----
#if !defined(FORWARD) && !defined(VOXEL) && !defined(SHADOW)
float sHash(vec3 p) { p = fract(p * 0.3183099 + vec3(0.71, 0.113, 0.419)); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float sNoise(vec3 x) {
  vec3 i = floor(x), f = fract(x); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(mix(sHash(i), sHash(i + vec3(1,0,0)), f.x), mix(sHash(i + vec3(0,1,0)), sHash(i + vec3(1,1,0)), f.x), f.y),
             mix(mix(sHash(i + vec3(0,0,1)), sHash(i + vec3(1,0,1)), f.x), mix(sHash(i + vec3(0,1,1)), sHash(i + vec3(1,1,1)), f.x), f.y), f.z);
}
float sScales(vec3 q) {   // выпуклые чешуйки: расстояние между двумя ближайшими точками Вороного
  vec3 i = floor(q - 0.5); float f1 = 9.0, f2 = 9.0;
  for (int k = 0; k < 8; k++) {
    vec3 c = i + vec3(float(k & 1), float((k >> 1) & 1), float((k >> 2) & 1));
    vec3 d = c + 0.2 + 0.6 * vec3(sHash(c), sHash(c + 7.1), sHash(c + 13.7)) - q; float l = dot(d, d);
    if (l < f1) { f2 = f1; f1 = l; } else if (l < f2) f2 = l;
  }
  float a = sqrt(f1), b = sqrt(f2); return smoothstep(0.0, 0.28, b - a) * (1.0 - a * 0.45);
}
void skinDetail(inout vec3 N, inout vec3 alb, inout float rough) {
  int code = inst[vI].flags.y; int style = code / 250; float size = max(float(code - style * 250) * 0.01, 0.15);
  vec3 p = vLP / size; float h = 0.5, amp = 0.0; vec3 fq;
  if (style == 0) fq = vec3(34.0); else if (style == 1) fq = vec3(95.0, 95.0, 22.0); else if (style == 2) fq = vec3(24.0); else if (style == 4) fq = vec3(70.0); else fq = vec3(44.0);
  float fade = 1.0 - smoothstep(0.35, 1.1, length(fwidth(p * fq)));
  if (fade <= 0.0) return;
  if (style == 0) { h = sScales(p * fq); amp = 0.0085; }
  else if (style == 1) { h = sNoise(p * fq) * 0.62 + sNoise(p * fq * 2.1) * 0.38; amp = 0.0075; }
  else if (style == 2) { float r = 1.0 - abs(sNoise(p * fq) * 2.0 - 1.0); h = sNoise(p * fq * 0.45) * 0.75 + (1.0 - r * r * r * r) * 0.25; amp = 0.0045; }
  else if (style == 4) {   // ткань: переплетение нитей поверх мягких заломов
    vec3 q = p * fq; float weave = 0.5 + 0.5 * sin(q.x * 3.14159) * sin((q.y + q.z) * 3.14159);
    h = weave * 0.45 + sNoise(q * 0.8) * 0.2 + sNoise(q * 0.14) * 0.35; amp = 0.0036;
  }
  else { float r = 1.0 - abs(sNoise(p * fq + sNoise(p * fq * 0.5) * 1.5) * 2.0 - 1.0); h = (1.0 - pow(r, 6.0)) * 0.6 + sNoise(p * fq * 2.7) * 0.4; amp = 0.0048; }
  h = mix(0.5, h, fade);
  // нормаль из высоты по экранным производным (не требует касательных, переживает скелетную анимацию)
  float soft = style == 4 ? 1.0 : 0.3;   // на шкуре рельеф едва заметный, иначе зверь рассыпается на шарики
  float H = h * amp * size * soft; vec3 sx = dFdx(vWP), sy = dFdy(vWP), r1 = cross(sy, N), r2 = cross(N, sx); float det = dot(sx, r1);
  N = normalize(abs(det) * N - sign(det) * (dFdx(H) * r1 + dFdy(H) * r2));
  alb *= style == 4 ? 0.84 + 0.32 * h : 0.9 + 0.2 * h;
  rough = clamp(rough * (1.0 + (0.18 - 0.36 * h) * soft), 0.08, 1.0);
}
#endif
void main() {
  gFlags = inst[vI].flags.x; gUV = inst[vI].uvXform; uvec4 tx = inst[vI].tex; vec4 rmac = inst[vI].rmac;
  bool terr = inst[vI].flags.z == 2;
  vec3 tN0 = normalize(vN); vec4 tw = terr ? tWeights(tN0) : vec4(0);
  vec4 a = terr ? tAlbedo(tx, tw, tN0) : (inst[vI].flags.z == 3 ? lavaSamp(tx.x) : samp(tx.x)) * inst[vI].albedo;
  if (!terr) a *= vCol;
  if ((gFlags & 1) != 0 && a.a < rmac.z) discard;
#ifdef FORWARD
  vec3 N = normalize(vN); if (!gl_FrontFacing) N = -N;
  vec4 em4 = inst[vI].emission;
  int kind = inst[vI].flags.z;
  if (kind == 1) {   // вода: несколько октав бегущего шума (без видимой решётки); мелкая рябь вдали гаснет
    float t = uCamPos.w, far = length(vWP - uCamPos.xyz); vec2 p = vWP.xz, g = vec2(0);
    float len = 7.0, amp = 0.055; mat2 R = mat2(0.80, 0.60, -0.60, 0.80); vec2 dir = vec2(1.0, 0.3);
    for (int o = 0; o < 5; o++) {
      vec2 q = p / len + dir * t * (0.9 / sqrt(len));
      vec2 i = floor(q), f = q - i, u = f * f * (3.0 - 2.0 * f), du = 6.0 * f * (1.0 - f);
      vec4 h = fract(sin(vec4(dot(i, vec2(127.1, 311.7)), dot(i + vec2(1, 0), vec2(127.1, 311.7)), dot(i + vec2(0, 1), vec2(127.1, 311.7)), dot(i + vec2(1, 1), vec2(127.1, 311.7)))) * 43758.5453);
      vec2 d = du * vec2(mix(h.y - h.x, h.w - h.z, u.y), mix(h.z - h.x, h.w - h.y, u.x));
      g += d * amp * clamp(len * 90.0 / max(far, 1.0), 0.0, 1.0);
      len *= 0.52; amp *= 0.82; p = R * p + vec2(17.3, 9.1); dir = R * dir;
    }
    N = normalize(N + vec3(g.x, 0.0, g.y));
  }
  if (em4.w > 0.0 && tx.y != 0u) {
    vec3 tn = samp(tx.y).xyz * 2.0 - 1.0; tn.xy *= em4.w;
    N = normalize(cotangent(N, vWP, (gFlags & 4) != 0 ? vWP.xz : vUV) * normalize(tn));
  }
  vec4 orm = samp(tx.z);
  float rough = clamp(orm.g * rmac.x, 0.02, 1.0), metal = saturate(orm.b * rmac.y);
  vec3 P = vWP, cam = uCamPos.xyz; vec3 V = uJitter.w > 0.5 ? vec3(uInvView[2]) : normalize(cam - P);
  float vd = viewDepth(P); vec2 px = gl_FragCoord.xy; vec2 suv = px * uRes.zw;
  float op = saturate(a.a);
  float refr = float(inst[vI].flags.y) * 0.001;
  float aa = max(rough * rough, 0.002); float nv = max(dot(N, V), 1e-3);
  vec3 f0 = mix(vec3(0.04), a.rgb, metal), diffC = a.rgb * (1.0 - metal);
  // прямой свет: солнце (с каскадными тенями) и лампы своего кластера
  vec3 lit = vec3(0), spec = vec3(0);
  if (uSunCol.w > 0.5) {
    float sh = (uSunDir.w > 0.5 && dot(N, uSunDir.xyz) > 0.0) ? shadowAt(P, N, vd, px) : 1.0;
    lit += shade(N, V, uSunDir.xyz, diffC, vec3(0), aa, rough, uSunCol.rgb) * sh; spec += shade(N, V, uSunDir.xyz, vec3(0), f0, aa, rough, uSunCol.rgb) * sh;
  }
  int tX = int(uCluster.x), tY = int(uCluster.y);
  int cx = min(int(px.x) / 32, tX - 1), cy = min(int(px.y) / 32, tY - 1), cs = clamp(int(log2(max(vd, 1e-4)) * uCluster.z + uCluster.w), 0, 15);
  uint hd = clu[(cs * tY + cy) * tX + cx]; uint off = hd >> 8u, cnt = hd & 255u;
  for (uint k = 0u; k < cnt; k++) {
    Light Lt = lights[clu[off + k]]; vec3 dl = Lt.posRange.xyz - P; float d2 = dot(dl, dl); float r = Lt.posRange.w; if (d2 > r * r) continue;
    float d = sqrt(d2); vec3 l = dl / max(d, 1e-4); vec3 all, sp;   // блик отдельно: он не гаснет на прозрачном
    if (lampRect(Lt)) { all = rectLight(Lt, P, N, V, diffC, f0, rough, 1.0); sp = rectLight(Lt, P, N, V, vec3(0), f0, rough, 1.0); }
    else { float att = lampFalloff(Lt, d2) * lampCone(Lt, l); if (att <= 0.0) continue;
      all = shadeSphere(N, V, dl, Lt.axX.w, diffC, f0, aa, rough, Lt.color.rgb * att, vec3(1), 1.0); sp = shadeSphere(N, V, dl, Lt.axX.w, vec3(0), f0, aa, rough, Lt.color.rgb * att, vec3(1), 1.0); }
    lit += max(all - sp, 0.0); spec += sp;
  }
  // окружение: рассеянный свет и отражение неба (Френель — по углу взгляда)
  float mips = uAtmo.w; int ambMode = int(uAmb.w + 0.5);
  vec3 irr = ambMode == 1 ? uAmb.rgb : ambMode == 2 ? vec3(0) : textureLod(tEnv, N, mips).rgb;
  vec2 ab = envBRDF(nv, rough); vec3 fss = f0 * ab.x + ab.y;
  vec3 R = reflect(-V, N);
  vec3 envS = textureLod(tEnv, R, sqrt(rough) * mips).rgb * uMisc.y * fss;
  if (kind == 1 && V.y > 0.0) {
    // луч отражения по экрану: берега, деревья и горы отражаются в воде, чего нет в кубкарте неба
    vec3 Nr = normalize(mix(vec3(0, 1, 0), N, 0.45)); vec3 rd = reflect(-V, Nr); rd.y = max(rd.y, 0.004); rd = normalize(rd);
    float tPrev = 0.0, t = 0.6 + vd * 0.02; bool hit = false; vec2 hitUV = vec2(0);
    float jit = fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715))));
    for (int k = 0; k < 44; k++) {
      vec3 q = P + rd * (t * (0.92 + 0.16 * jit)); vec4 h = uViewProj * vec4(q, 1.0); if (h.w <= 0.05) break;
      vec2 u = h.xy / h.w * 0.5 + 0.5; if (any(lessThan(u, vec2(0.0))) || any(greaterThan(u, vec2(1.0)))) break;
      float sd = textureLod(tScene, u, 0.0).a, qd = viewDepth(q);
      if (sd < qd - 0.05 && sd < 3000.0) {
        float lo = tPrev, hi = t;
        for (int j = 0; j < 5; j++) { float m = (lo + hi) * 0.5; vec3 qm = P + rd * m; vec4 hm = uViewProj * vec4(qm, 1.0); vec2 um = hm.xy / hm.w * 0.5 + 0.5;
          if (textureLod(tScene, um, 0.0).a < viewDepth(qm)) { hi = m; u = um; } else lo = m; }
        float gap = viewDepth(P + rd * hi) - textureLod(tScene, u, 0.0).a;
        if (gap < 2.0 + hi * 0.12) { hit = true; hitUV = u; }
        break;
      }
      tPrev = t; t = t * 1.16 + 0.45;
    }
    if (hit) {
      vec2 e = min(hitUV, 1.0 - hitUV); float edge = saturate(min(e.x, e.y) * 12.0);
      envS = mix(envS, textureLod(tScene, hitUV, 0.0).rgb * fss, edge);
    }
  }
  vec3 em = (tx.w != 0u ? (inst[vI].flags.z == 3 ? lavaSamp(tx.w).rgb * (0.35 + 1.3 * tNoise(vWP.xz * 0.012 + 3.0)) : samp(tx.w).rgb) : vec3(1)) * em4.rgb;
  vec3 body = (lit + diffC * irr * uMisc.x) * op + em;   // свет, рассеянный самим материалом (матовая часть)
  float Fv = luma(fss);
  vec4 res;
  if (refr > 0.0) {
    // преломление: сдвиг выборки фона по нормали (в экранных координатах), только если фон дальше поверхности
    vec3 nV = mat3(uView) * N; vec2 o = nV.xy * vec2(1.0, -1.0) * refr * 0.08 / max(vd * 0.15, 1.0) * vec2(uRes.y * uRes.z, 1.0);
    vec2 ruv = clamp(suv + o, vec2(0.001), vec2(0.999));
    vec4 bg = textureLod(tScene, ruv, 0.0); if (bg.a < vd) bg = textureLod(tScene, suv, 0.0);
    float thick = max(bg.a - vd, 0.0);
    bool below = kind == 1 && V.y < 0.0;   // смотрим на гладь из-под воды: за ней воздух, а не толща
    if (below) thick = 0.0;
    vec3 tint = mix(vec3(1.0), a.rgb, saturate(op * 1.5));
    vec3 absorb = kind == 1 ? exp(-thick * (1.0 - a.rgb) * 0.35 * (0.3 + op)) : vec3(1.0);   // вода темнеет с глубиной
    vec3 trans = bg.rgb * tint * absorb * (1.0 - op);
    if (kind == 1) trans += diffC * irr * uMisc.x * (1.0 - absorb) * 0.25;   // мутность глубины
    res = vec4((trans + body) * (1.0 - Fv) + spec + envS, 1.0);
    if (kind == 1 && !below) {
      float depthUp = thick * clamp(V.y, 0.04, 1.0);   // глубина под поверхностью по вертикали
      float shallow = 1.0 - smoothstep(0.0, 0.55, depthUp);
      if (shallow > 0.0) {
        float t = uCamPos.w;
        float n1 = fract(sin(dot(floor(vWP.xz * 9.0), vec2(12.9898, 78.233))) * 43758.5453);
        float wave = 0.5 + 0.5 * sin(depthUp * 24.0 - t * 1.8 + sin(vWP.x * 1.3) + sin(vWP.z * 1.1));
        float foam = shallow * smoothstep(0.45, 0.95, wave * 0.75 + n1 * 0.35 + shallow * 0.25);
        res.rgb = mix(res.rgb, (irr * 0.9 + uSunCol.rgb * 0.22 * max(uSunDir.y, 0.0)) * 0.75, foam * 0.8 * saturate(depthUp * 14.0));
      }
    }
  } else {
    float al = saturate(op + Fv * (1.0 - op));
    res = vec4(body * (1.0 - Fv) + spec + envS, al);   // предумноженная альфа: блики не гаснут на прозрачном
  }
  // туман и объёмный туман — как у непрозрачных
  if (uFogCol.w > 0.5) { vec3 c = res.rgb / max(res.a, 1e-3); res.rgb = applyFog(c, P, cam) * res.a; }
  if (uVolZ.w > 0.5) { vec4 vl = volAt(suv, vd); res.rgb = res.rgb * vl.a + vl.rgb * res.a; }
  oCol = res;
#ifdef PICK
  oPick = uvec2(vI + 1u, floatBitsToUint(gl_FragCoord.z));
#endif
#elif defined(VOXEL)
  int lv = int(pc.lightPos.x + 0.5); vec4 L = uVxL[lv]; int R = int(uVx.x + 0.5);
  ivec3 c = ivec3(floor((vWP - L.xyz) / L.w));
  if (any(lessThan(c, ivec3(0))) || any(greaterThanEqual(c, ivec3(R)))) return;
  c.z += lv * R;   // уровни лежат друг над другом по Z
  vec3 em = terr ? vec3(0) : (tx.w != 0u ? (inst[vI].flags.z == 3 ? lavaSamp(tx.w).rgb * (0.35 + 1.3 * tNoise(vWP.xz * 0.012 + 3.0)) : samp(tx.w).rgb) : vec3(1)) * inst[vI].emission.rgb;
  float metal = terr ? 0.0 : saturate(samp(tx.z).b * rmac.y);
  vec3 alb = a.rgb * (1.0 - 0.75 * metal);   // металл почти не рассеивает
  if ((gFlags & 2) != 0) { em += a.rgb; alb = vec3(0); }   // без освещения — светится своим цветом
  imageStore(vxAlb, c, vec4(alb, 1.0));
  vec3 n = normalize(vN); uint bits = (n.x > 0.3 ? 1u : 0u) | (n.x < -0.3 ? 2u : 0u) | (n.y > 0.3 ? 4u : 0u) | (n.y < -0.3 ? 8u : 0u) | (n.z > 0.3 ? 16u : 0u) | (n.z < -0.3 ? 32u : 0u);
  if ((gFlags & (64 | 128)) != 0) bits |= ((bits & 21u) << 1) | ((bits & 42u) >> 1);   // листва и двусторонние — светят в обе стороны
  imageAtomicOr(vxMask, c, bits);
  imageStore(vxEm, c, vec4(em, 1.0));
#elif !defined(SHADOW)
  vec4 em4 = terr ? vec4(0) : inst[vI].emission;
  vec3 N = normalize(vN); if (!gl_FrontFacing && (gFlags & 64) == 0) N = -N;   // листва: нормаль «объёма кроны» одна для обеих сторон
  if (terr) N = tNormal(tx, tw, N);
  else if (em4.w > 0.0 && tx.y != 0u) {
    vec3 tn = samp(tx.y).xyz * 2.0 - 1.0; tn.xy *= em4.w;
    N = normalize(cotangent(N, vWP, (gFlags & 4) != 0 ? vWP.xz : vUV) * normalize(tn));
  }
  vec4 orm = terr ? vec4(1, 1, 0, 1) : samp(tx.z);   // glTF: R — AO, G — шероховатость, B — металл
  float rough = clamp(terr ? tRough(tw) : orm.g * rmac.x, 0.03, 1.0), metal = terr ? 0.0 : saturate(orm.b * rmac.y);
  float ao = terr ? 1.0 : mix(1.0, orm.r, rmac.w);
  // геометрическое сглаживание бликов (меньше мерцания на мелких деталях)
  vec3 dn = fwidth(N); rough = max(rough, min(sqrt(dot(dn, dn)) * 0.35, 0.6));
  if (inst[vI].flags.z == 4) {
    skinDetail(N, a.rgb, rough);
    float wet = clamp(1.0 - vCol.a, 0.0, 1.0);   // свежая кровь на шкуре: гладкая и блестящая
    rough = mix(rough, 0.11, wet); N = normalize(mix(N, normalize(vN), wet * 0.6));
  }
  if ((gFlags & 512) != 0) {   // снег лежит на всём, что смотрит вверх
    float sn = smoothstep(0.30, 0.72, N.y + (tNoise(vWP.xz * 5.0) - 0.5) * 0.55 + (tNoise(vWP.xz * 23.0) - 0.5) * 0.25);
    a.rgb = mix(a.rgb, vec3(0.72, 0.77, 0.86), sn * 0.92); rough = mix(rough, 0.65, sn); metal *= 1.0 - sn;
  }
  bool dbgC = int(uMisc.w + 0.5) == 7;   // отладка «Кластеры»: у каждого кластера свой цвет, обычные сетки — серые
  if (dbgC) { float h = fract(float(vK) * 0.618034); a.rgb = vK == 0u ? vec3(0.3) : clamp(abs(fract(h + vec3(0.0, 2.0, 1.0) / 3.0) * 6.0 - 3.0) - 1.0, 0.0, 1.0) * 0.7 + 0.22; }
  o0 = vec4(a.rgb, ao);
  o1 = vec4(encodeN(N), rough, metal);
  vec2 c = vCur.xy / vCur.w, pr = vPrev.xy / vPrev.w; o2 = (c - pr) * 0.5;
  vec3 em = terr ? vec3(0) : (tx.w != 0u ? (inst[vI].flags.z == 3 ? lavaSamp(tx.w).rgb * (0.35 + 1.3 * tNoise(vWP.xz * 0.012 + 3.0)) : samp(tx.w).rgb) : vec3(1)) * em4.rgb;
  if ((gFlags & 256) != 0) em *= vCol.rgb;   // частицы: свечение — своего цвета у каждой
  float fl = (gFlags & 2) != 0 ? 1.0 : (gFlags & 64) != 0 ? 0.25 : 0.0;   // 1 — без освещения, ¼ — листва (свет просвечивает)
  if (fl > 0.5) em = a.rgb;   // без освещения: цвет как есть
  o3 = dbgC ? vec4(0.0) : vec4(em, fl);
#ifdef PICK
  oPick = uvec2(vI + 1u, floatBitsToUint(gl_FragCoord.z));
#endif
#endif
#ifdef SELMASK
  uint sf = selF[vI]; oMask = vec2(float(sf & 1u), float((sf >> 1u) & 1u));
#endif
}
