// Финал: экспозиция (ручная/авто), свечение (bloom), тонмаппинг (Linear/Reinhard/Filmic/ACES/AgX), коррекция, sRGB
#include "common.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tCol; layout(set = 1, binding = 1) uniform sampler2D tBloom; layout(set = 1, binding = 2) uniform sampler2D tExp;
layout(set = 1, binding = 3) uniform sampler2D gVel; layout(set = 1, binding = 7) uniform sampler2D gDepth; layout(set = 1, binding = 4) uniform sampler2D tDof;
layout(push_constant) uniform PC { float bloomK, exposure, white; int tonemap; float bright, contrast, satur; int autoExp; float sharpen; float vignette; vec2 texel; float chromatic, grain, motionBlur, dof; } pc;
// картинка после TAA (+ размытая глубиной резкости там, где она не в фокусе)
vec3 src(vec2 uv) { vec3 c = texture(tCol, uv).rgb; if (pc.dof > 0.5) { vec4 d = texture(tDof, uv); c = mix(c, d.rgb, d.a); } return c; }
// размытие движения: 8 выборок вдоль скорости пикселя (у неба — скорость от поворота камеры)
vec3 motionBlur(vec3 c) {
  float d = texture(gDepth, vUV).r; vec2 v;
  if (d <= 0.0) { vec3 rd = viewRay(vUV); vec4 p = uPrevViewProj * vec4(uCamPos.xyz + rd * 1e5, 1.0); v = vUV - (p.xy / p.w * 0.5 + 0.5); }
  else v = texture(gVel, vUV).xy;
  v *= pc.motionBlur; float L = length(v / pc.texel); if (L < 0.75) return c;
  v *= min(1.0, 48.0 / L);   // не длиннее 48 пикселей
  float j = ign(gl_FragCoord.xy + fract(uCamPos.w * 13.1) * 97.0) - 0.5; vec3 acc = c; float w = 1.0;
  for (int i = 0; i < 8; i++) { float t = (float(i) + j) / 7.0 - 0.5; acc += src(vUV + v * t); w += 1.0; }
  return acc / w;
}
vec3 agxContrast(vec3 x) { vec3 x2 = x * x, x4 = x2 * x2; return 15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232; }
vec3 agx(vec3 c) {
  const mat3 m = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051, 0.0784335999999992, 0.878468636469772, 0.0784336, 0.0792237451477643, 0.0791661274605434, 0.879142973793104);
  const float mn = -12.47393, mx = 4.026069; c = m * c; c = clamp(log2(max(c, 1e-10)), mn, mx); c = (c - mn) / (mx - mn); return agxContrast(c);
}
vec3 agxEotf(vec3 c) { const mat3 mi = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438, -0.0980208811401368, 1.15190312990417, -0.0980434501171241, -0.0990297440797205, -0.0989611768448433, 1.15107367264116); return pow(max(mi * c, 0.0), vec3(2.2)); }
vec3 filmicU2(vec3 x) { const float A = 0.22, B = 0.3, C = 0.1, D = 0.2, E = 0.01, F = 0.3; return ((x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F)) - E / F; }
vec3 acesFit(vec3 c) {   // ACES (Хилл): RRT + ODT
  const mat3 i = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777);
  const mat3 o = mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602);
  c = i * c; vec3 a = c * (c + 0.0245786) - 0.000090537; vec3 b = c * (0.983729 * c + 0.4329510) + 0.238081; return o * (a / b);
}
vec3 tonemap(vec3 c) {
  float W = max(pc.white, 1e-3);
  if (pc.tonemap == 0) return c;
  if (pc.tonemap == 1) return c * (1.0 + c / (W * W)) / (1.0 + c);
  if (pc.tonemap == 2) return filmicU2(c * 2.0) / filmicU2(vec3(W));
  if (pc.tonemap == 3) return saturate(acesFit(c * 1.8)) / max(acesFit(vec3(W * 1.8)).g, 1e-3) * 1.0;
  vec3 a = agx(c);
  if (pc.tonemap == 5) {   // «сочный» AgX: больше контраста и насыщенности (как Punchy в Blender)
    a = pow(max(a, 0.0), vec3(1.25)); float l = dot(a, vec3(0.2126, 0.7152, 0.0722)); a = l + (a - l) * 1.4;
  }
  return agxEotf(a);
}
vec3 toSRGB(vec3 c) { c = saturate(c); return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c)); }
void main() {
  vec3 c = src(vUV);
  if (pc.motionBlur > 0.0) c = motionBlur(c);
  if (pc.chromatic > 0.0) {   // хроматическая аберрация: красный и синий расходятся к краям кадра
    vec2 dd = (vUV - 0.5) * pc.chromatic * 0.012;
    c.r = src(vUV + dd).r; c.b = src(vUV - dd).b;
  }
  if (pc.sharpen > 0.0) {   // лёгкая резкость после TAA
    vec3 a = src(vUV + vec2(0, -pc.texel.y)), b = src(vUV + vec2(-pc.texel.x, 0)), e = src(vUV + vec2(pc.texel.x, 0)), f = src(vUV + vec2(0, pc.texel.y));
    vec3 mn = min(c, min(min(a, b), min(e, f))), mx = max(c, max(max(a, b), max(e, f)));
    vec3 amp = sqrt(saturate(min(mn, 2.0 - mx) / max(mx, 1e-4))); float pk = -1.0 / mix(8.0, 5.0, pc.sharpen); vec3 w = amp * pk;
    c = max((c + (a + b + e + f) * w) / (1.0 + 4.0 * w), 0.0);
  }
  c += texture(tBloom, vUV).rgb * pc.bloomK;
  float ev = pc.exposure;
  if (pc.autoExp == 1) { float avg = texture(tExp, vec2(0.5)).r; ev *= clamp(exp2(-avg) * 0.18, 0.03, 30.0); }
  c *= ev;
  c = tonemap(max(c, 0.0));
  // коррекция (как «Adjustments» в Godot): яркость, контраст, насыщенность
  c *= pc.bright;
  c = mix(vec3(0.5), c, pc.contrast);
  c = mix(vec3(luma(c)), c, pc.satur);
  if (pc.grain > 0.0) {   // зерно плёнки: сильнее в средних тонах, меняется каждый кадр
    float n = hash12(gl_FragCoord.xy * 0.73 + fract(uCamPos.w * 7.31) * 517.0) + hash12(gl_FragCoord.yx * 1.31 + fract(uCamPos.w * 3.17) * 211.0) - 1.0;
    float l = luma(c); c += c * n * pc.grain * 0.35 * (1.0 - smoothstep(0.6, 1.0, l)) + n * pc.grain * 0.015;
  }
  if (pc.vignette > 0.0) { vec2 d = vUV - 0.5; c *= mix(1.0, smoothstep(0.95, 0.25, length(d * vec2(1.25, 1.0))), pc.vignette); }
  c = toSRGB(max(c, 0.0));
  c += (hash12(gl_FragCoord.xy + fract(uCamPos.w) * 731.0) - 0.5) / 255.0;   // против полос
  oCol = vec4(c, 1.0);
}
