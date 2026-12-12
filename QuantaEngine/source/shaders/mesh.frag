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
void main() {
  gFlags = inst[vI].flags.x; gUV = inst[vI].uvXform; uvec4 tx = inst[vI].tex; vec4 rmac = inst[vI].rmac;
  vec4 a = samp(tx.x) * inst[vI].albedo;
  a *= vCol;
  if ((gFlags & 1) != 0 && a.a < rmac.z) discard;
#ifdef FORWARD
  vec3 N = normalize(vN); if (!gl_FrontFacing) N = -N;
  vec4 em4 = inst[vI].emission;
  int kind = inst[vI].flags.z;
  if (kind == 1) {   // вода: две бегущие ряби (процедурные нормали)
    float t = uCamPos.w; vec2 p = vWP.xz;
    vec2 g = vec2(0);
    g += vec2(cos(dot(p, vec2(0.83, 0.55)) * 1.7 + t * 1.3), cos(dot(p, vec2(-0.47, 0.88)) * 2.3 + t * 1.7)) * 0.08;
    g += vec2(cos(dot(p, vec2(0.21, -0.97)) * 5.1 + t * 2.9), cos(dot(p, vec2(0.95, 0.31)) * 6.7 + t * 3.3)) * 0.035;
    g += vec2(sin(dot(p, vec2(-0.71, -0.7)) * 13.0 + t * 4.1), sin(dot(p, vec2(0.6, -0.8)) * 17.0 + t * 5.0)) * 0.012;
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
  vec3 em = (tx.w != 0u ? samp(tx.w).rgb : vec3(1)) * em4.rgb;
  vec3 body = (lit + diffC * irr * uMisc.x) * op + em;   // свет, рассеянный самим материалом (матовая часть)
  float Fv = luma(fss);
  vec4 res;
  if (refr > 0.0) {
    // преломление: сдвиг выборки фона по нормали (в экранных координатах), только если фон дальше поверхности
    vec3 nV = mat3(uView) * N; vec2 o = nV.xy * vec2(1.0, -1.0) * refr * 0.08 / max(vd * 0.15, 1.0) * vec2(uRes.y * uRes.z, 1.0);
    vec2 ruv = clamp(suv + o, vec2(0.001), vec2(0.999));
    vec4 bg = textureLod(tScene, ruv, 0.0); if (bg.a < vd) bg = textureLod(tScene, suv, 0.0);
    float thick = max(bg.a - vd, 0.0);
    vec3 tint = mix(vec3(1.0), a.rgb, saturate(op * 1.5));
    vec3 absorb = kind == 1 ? exp(-thick * (1.0 - a.rgb) * 0.35 * (0.3 + op)) : vec3(1.0);   // вода темнеет с глубиной
    vec3 trans = bg.rgb * tint * absorb * (1.0 - op);
    if (kind == 1) trans += diffC * irr * uMisc.x * (1.0 - absorb) * 0.25;   // мутность глубины
    res = vec4((trans + body) * (1.0 - Fv) + spec + envS, 1.0);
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
  vec3 em = (tx.w != 0u ? samp(tx.w).rgb : vec3(1)) * inst[vI].emission.rgb;
  float metal = saturate(samp(tx.z).b * rmac.y);
  vec3 alb = a.rgb * (1.0 - 0.75 * metal);   // металл почти не рассеивает
  if ((gFlags & 2) != 0) { em += a.rgb; alb = vec3(0); }   // без освещения — светится своим цветом
  imageStore(vxAlb, c, vec4(alb, 1.0));
  vec3 n = normalize(vN); uint bits = (n.x > 0.3 ? 1u : 0u) | (n.x < -0.3 ? 2u : 0u) | (n.y > 0.3 ? 4u : 0u) | (n.y < -0.3 ? 8u : 0u) | (n.z > 0.3 ? 16u : 0u) | (n.z < -0.3 ? 32u : 0u);
  if ((gFlags & (64 | 128)) != 0) bits |= ((bits & 21u) << 1) | ((bits & 42u) >> 1);   // листва и двусторонние — светят в обе стороны
  imageAtomicOr(vxMask, c, bits);
  imageStore(vxEm, c, vec4(em, 1.0));
#elif !defined(SHADOW)
  vec4 em4 = inst[vI].emission;
  vec3 N = normalize(vN); if (!gl_FrontFacing && (gFlags & 64) == 0) N = -N;   // листва: нормаль «объёма кроны» одна для обеих сторон
  if (em4.w > 0.0 && tx.y != 0u) {
    vec3 tn = samp(tx.y).xyz * 2.0 - 1.0; tn.xy *= em4.w;
    N = normalize(cotangent(N, vWP, (gFlags & 4) != 0 ? vWP.xz : vUV) * normalize(tn));
  }
  vec4 orm = samp(tx.z);   // glTF: R — AO, G — шероховатость, B — металл
  float rough = clamp(orm.g * rmac.x, 0.03, 1.0), metal = saturate(orm.b * rmac.y);
  float ao = mix(1.0, orm.r, rmac.w);
  // геометрическое сглаживание бликов (меньше мерцания на мелких деталях)
  vec3 dn = fwidth(N); rough = max(rough, min(sqrt(dot(dn, dn)) * 0.35, 0.6));
  bool dbgC = int(uMisc.w + 0.5) == 7;   // отладка «Кластеры»: у каждого кластера свой цвет, обычные сетки — серые
  if (dbgC) { float h = fract(float(vK) * 0.618034); a.rgb = vK == 0u ? vec3(0.3) : clamp(abs(fract(h + vec3(0.0, 2.0, 1.0) / 3.0) * 6.0 - 3.0) - 1.0, 0.0, 1.0) * 0.7 + 0.22; }
  o0 = vec4(a.rgb, ao);
  o1 = vec4(encodeN(N), rough, metal);
  vec2 c = vCur.xy / vCur.w, pr = vPrev.xy / vPrev.w; o2 = (c - pr) * 0.5;
  vec3 em = (tx.w != 0u ? samp(tx.w).rgb : vec3(1)) * em4.rgb;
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
