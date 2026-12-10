// Отложенное освещение Quanta: направленный свет с каскадными тенями (PCSS), точечные и прожекторные огни,
// окружение (предфильтрованная кубкарта неба: рассеянный свет и отражения), SSAO, SSR, туман, фон.
#include "common.glsl"
#include "atmosphere.glsl"
#include "sky.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 4) uniform sampler2D gAlb; layout(set = 1, binding = 5) uniform sampler2D gNrm; layout(set = 1, binding = 6) uniform sampler2D gEm;
layout(set = 1, binding = 7) uniform sampler2D gDepth; layout(set = 1, binding = 8) uniform sampler2DArrayShadow tShadow; layout(set = 1, binding = 9) uniform sampler2DArray tShadowD;
layout(set = 1, binding = 10) uniform samplerCube tEnv; layout(set = 1, binding = 11) uniform sampler2D tAO; layout(set = 1, binding = 12) uniform sampler2D tSSR;
struct Light { vec4 posRange; vec4 color; vec4 dirCos; vec4 params; };   // params: x cos внутр., y тип (0 точечный, 1 прожектор), z затухание, w размер
layout(std430, set = 1, binding = 26) readonly buffer Lights { Light lights[]; };

const vec2 POISSON[16] = vec2[](vec2(-0.94201624, -0.39906216), vec2(0.94558609, -0.76890725), vec2(-0.094184101, -0.92938870), vec2(0.34495938, 0.29387760),
  vec2(-0.91588581, 0.45771432), vec2(-0.81544232, -0.87912464), vec2(-0.38277543, 0.27676845), vec2(0.97484398, 0.75648379), vec2(0.44323325, -0.97511554),
  vec2(0.53742981, -0.47373420), vec2(-0.26496911, -0.41893023), vec2(0.79197514, 0.19090188), vec2(-0.24188840, 0.99706507), vec2(-0.81409955, 0.91437590),
  vec2(0.19984126, 0.78641367), vec2(0.14383161, -0.14100790));

float shadowAt(vec3 P, vec3 N, float vd, vec2 px) {
  int ci = vd < uSplits.x ? 0 : vd < uSplits.y ? 1 : vd < uSplits.z ? 2 : vd < uSplits.w ? 3 : 4;
  if (ci > 3) return 1.0;
  float texel = uShadowP.x; float wsTex = 2.0 / length(vec3(uShadow[ci][0][0], uShadow[ci][1][0], uShadow[ci][2][0]));
  float nlS = saturate(dot(N, uSunDir.xyz));
  float slopeB = 1.0 + 3.0 * (1.0 - nlS);
  vec3 Pb = P + N * wsTex * texel * 1.8 * slopeB * uShadowP.z + uSunDir.xyz * wsTex * texel * 1.2 * uShadowP.z;
  vec4 s = uShadow[ci] * vec4(Pb, 1.0); vec3 sc = s.xyz / s.w; sc.xy = sc.xy * 0.5 + 0.5;
  if (any(lessThan(sc.xy, vec2(0.002))) || any(greaterThan(sc.xy, vec2(0.998)))) return 1.0;
  float ang = ign(px) * 6.2831; mat2 rot = mat2(cos(ang), sin(ang), -sin(ang), cos(ang));
  float rad = 1.5 * texel;
  if (uShadowP.y > 0.5) {   // PCSS: ширина полутени по средней глубине заслоняющих
    float sum = 0.0, cnt = 0.0; float sr = uShadowP.w * 4.0 / wsTex;
    for (int i = 0; i < 8; i++) { float d = texture(tShadowD, vec3(sc.xy + rot * POISSON[i] * sr, float(ci))).r; if (d < sc.z) { sum += d; cnt += 1.0; } }
    if (cnt < 0.5) return 1.0;
    float zr = (sc.z - sum / cnt) / length(vec3(uShadow[ci][0][2], uShadow[ci][1][2], uShadow[ci][2][2]));
    rad = clamp(zr * uShadowP.w / wsTex, texel * 1.2, texel * 14.0);
  }
  float acc = 0.0;
  for (int i = 0; i < 16; i++) acc += texture(tShadow, vec4(sc.xy + rot * POISSON[i] * rad, float(ci), sc.z));
  float sh = acc / 16.0;
  if (ci == 3) sh = mix(sh, 1.0, smoothstep(uSplits.w * 0.85, uSplits.w, vd));
  return sh;
}
float D_GGX(float nh, float a) { float a2 = a * a; float d = nh * nh * (a2 - 1.0) + 1.0; return a2 / (PI * d * d); }
float V_SmithJ(float nv, float nl, float a) { float a2 = a * a; float gv = nl * sqrt(nv * nv * (1.0 - a2) + a2), gl = nv * sqrt(nl * nl * (1.0 - a2) + a2); return 0.5 / max(gv + gl, 1e-5); }
vec2 envBRDF(float nv, float r) { vec4 c0 = vec4(-1, -0.0275, -0.572, 0.022), c1 = vec4(1, 0.0425, 1.04, -0.04); vec4 rr = r * c0 + c1; float a004 = min(rr.x * rr.x, exp2(-9.28 * nv)) * rr.x + rr.y; return vec2(-1.04, 1.04) * a004 + rr.zw; }
// диффузный Бёрли (шероховатые поверхности темнеют по краям, гладкие — нет)
float burley(float nv, float nl, float vh, float r) { float f90 = 0.5 + 2.0 * r * vh * vh; float l = 1.0 + (f90 - 1.0) * pow(1.0 - nl, 5.0), v = 1.0 + (f90 - 1.0) * pow(1.0 - nv, 5.0); return l * v; }

vec3 shade(vec3 N, vec3 V, vec3 L, vec3 diffC, vec3 f0, float a, float rough, vec3 radiance) {
  float nl = saturate(dot(N, L)); if (nl <= 0.0) return vec3(0);
  vec3 H = normalize(L + V); float nv = max(dot(N, V), 1e-3), nh = saturate(dot(N, H)), vh = saturate(dot(V, H));
  vec3 F = f0 + (1.0 - f0) * pow(1.0 - vh, 5.0);
  vec3 spec = D_GGX(nh, a) * V_SmithJ(nv, nl, a) * F;
  return (diffC / PI * burley(nv, nl, vh, rough) * (1.0 - F) + spec) * radiance * nl;
}
// туман как в Godot 4: экспоненциальный по расстоянию + по высоте, рассеяние солнца
vec3 applyFog(vec3 col, vec3 P, vec3 cam) {
  if (uFogCol.w < 0.5) return col;
  vec3 d = P - cam; float L = length(d); vec3 rd = d / max(L, 1e-4);
  float od = uFog.x * L;
  if (uFog.y > 0.0) {   // высотный: плотность растёт ниже uFog.z
    float b = uFog.y; float h0 = cam.y - uFog.z; float dy = rd.y * L;
    float k = abs(dy) > 1e-3 ? (1.0 - exp(-b * dy)) / (b * dy) : 1.0;
    od += uFog.x * 4.0 * exp(-b * max(h0, -20.0)) * L * k;
  }
  float T = exp(-od);
  vec3 fc = uFogCol.rgb;
  if (uSunCol.w > 0.5) fc += uSunCol.rgb / PI * uFog.w * pow(saturate(dot(rd, uSunDir.xyz)), 8.0);
  return col * T + fc * (1.0 - T);
}
void main() {
  vec2 px = gl_FragCoord.xy; float dz = texture(gDepth, vUV).r; vec3 cam = uCamPos.xyz;
  int dbg = int(uMisc.w + 0.5);
  if (dz <= 0.0) {   // фон
    vec3 rd = viewRay(vUV);
    vec3 c = skyColor(rd, true);
    if (uFogCol.w > 0.5) c = mix(c, applyFog(c, cam + rd * 3000.0, cam), 1.0 - smoothstep(-0.02, 0.32, rd.y));   // туман у горизонта, зенит чистый
    oCol = vec4(c, 1.0); return;
  }
  vec3 P = worldFromDepth(vUV, dz); vec3 V = uJitter.w > 0.5 ? -viewRay(vUV) : normalize(cam - P); float vd = viewDepth(P);
  vec4 A = texture(gAlb, vUV), Nn = texture(gNrm, vUV), E = texture(gEm, vUV);
  if (E.a > 0.5) { oCol = vec4(E.rgb, 1.0); return; }   // без освещения
  vec3 alb = A.rgb; float matAO = A.a; vec3 N = decodeN(Nn.xy); float rough = Nn.z, metal = Nn.w;
  if (dbg == 1) { oCol = vec4(alb, 1); return; }
  if (dbg == 2) { oCol = vec4(N * 0.5 + 0.5, 1); return; }
  { float nvR = dot(N, V); if (nvR < 0.05) N = normalize(N + V * (0.05 - nvR)); }
  float ao = (uSSAO.w > 0.5 ? texture(tAO, vUV).r : 1.0);
  float a = max(rough * rough, 0.002);
  vec3 f0 = mix(vec3(0.04), alb, metal); vec3 diffC = alb * (1.0 - metal);
  if (dbg == 3) { diffC = vec3(0.6); f0 = vec3(0.04); }
  float nv = max(dot(N, V), 1e-3);
  vec3 col = vec3(0);
  // солнце
  if (uSunCol.w > 0.5) {
    float sh = 1.0;
    if (uSunDir.w > 0.5 && dot(N, uSunDir.xyz) > 0.0) sh = shadowAt(P, N, vd, px);
    col += shade(N, V, uSunDir.xyz, diffC, f0, a, rough, uSunCol.rgb) * sh;
  }
  // огни
  int nL = int(uMisc.z + 0.5);
  for (int i = 0; i < nL; i++) {
    Light Lt = lights[i]; vec3 dl = Lt.posRange.xyz - P; float d2 = dot(dl, dl); float r = Lt.posRange.w; if (d2 > r * r) continue;
    float d = sqrt(d2); vec3 l = dl / max(d, 1e-4);
    float att = pow(max(1.0 - d / r, 0.0), Lt.params.z) / max(d2, 0.0001) * 1.0;   // как Godot: (1 - d/r)^k / d²
    att = min(att, 1e4);
    if (Lt.params.y > 0.5) { float cs = dot(-l, Lt.dirCos.xyz); float sp = smoothstep(Lt.dirCos.w, Lt.params.x, cs); att *= sp; }
    if (att <= 0.0) continue;
    col += shade(N, V, l, diffC, f0, a, rough, Lt.color.rgb * att);
  }
  // окружение
  vec3 R = reflect(-V, N);
  vec2 ab = envBRDF(nv, rough);
  vec3 aoMB = max(vec3(ao * matAO), ((ao * matAO * (2.0404 * alb - 0.3324) + (-4.7951 * alb + 0.6417)) * ao * matAO + (2.7552 * alb + 0.6903)) * ao * matAO);
  float mips = uAtmo.w;
  vec3 irr; int ambMode = int(uAmb.w + 0.5);
  if (ambMode == 1) irr = uAmb.rgb; else if (ambMode == 2) irr = vec3(0); else irr = textureLod(tEnv, N, mips).rgb;
  col += diffC * irr * uMisc.x * aoMB;
  vec3 envS = textureLod(tEnv, R, sqrt(rough) * mips).rgb * uMisc.y;
  float specOcc = saturate(pow(nv + ao * matAO, exp2(-16.0 * rough - 1.0)) - 1.0 + ao * matAO);
  vec3 fss = f0 * ab.x + ab.y;
  if (uSSR.x > 0.5) { vec4 s = texture(tSSR, vUV); envS = mix(envS, s.rgb, s.a * smoothstep(0.75, 0.35, rough)); }
  col += envS * fss * specOcc * (1.0 + f0 * (1.0 / max(ab.x + ab.y, 1e-3) - 1.0));   // многократное рассеяние (энергия не теряется на металлах)
  col += E.rgb;
  if (dbg == 4) { oCol = vec4(vec3(ao * matAO), 1); return; }
  col = applyFog(col, P, cam);
  oCol = vec4(col, 1.0);
}
