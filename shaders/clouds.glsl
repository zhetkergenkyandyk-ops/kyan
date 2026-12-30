// Объёмные облака: слой над сферической Землёй (радиус 6360 км, центр — (0, −R, 0)), плотность — из бесшовного шума 3D
// (R — Перлин–Уорли для формы, G/B/A — Уорли для размывания краёв). uCloud0: покрытие, плотность, высота нижней кромки (м), толщина (м);
// uCloud1: xy — смещение ветром (м), z — тени от облаков, w — облака включены. Подключающий шейдер объявляет tNoise (sampler3D).
const float CLOUD_R = 6360000.0;
float cloudH(vec3 p) { vec3 q = p + vec3(0.0, CLOUD_R, 0.0); return (length(q) - CLOUD_R - uCloud0.z) / uCloud0.w; }   // 0..1 внутри слоя
float cloudDens(vec3 p, float h, bool detail) {
  if (h <= 0.0 || h >= 1.0) return 0.0;
  vec3 q = p + vec3(uCloud1.x, 0.0, uCloud1.y);
  float weather = texture(tNoise, vec3(q.xz * 1.6e-5, 0.37)).r;                 // крупные пятна облачности
  float cov = saturate(uCloud0.x * (0.5 + weather));
  float grad = saturate(h / 0.1) * saturate((1.0 - h) / 0.55);                   // плоское дно, круглые шапки
  float base = texture(tNoise, q * vec3(7e-5, 1.1e-4, 7e-5)).r * grad;
  float d = saturate((base - (1.0 - cov)) / max(cov, 0.05));
  if (detail && d > 0.0) {   // края размываются клубами: крупные и мелкие (мелкие слабее вверху — там клочья крупнее)
    const vec3 W = vec3(0.625, 0.25, 0.125); float e = dot(texture(tNoise, q * 3.6e-4).gba, W), f = dot(texture(tNoise, q.zyx * 1.7e-3 + 0.31).gba, W);
    d = saturate(d - (1.0 - mix(e, f, 0.38)) * 0.5 * (1.0 - d));
  }
  return d * uCloud0.y * 0.012;   // коэффициент ослабления, 1/м
}
// расстояние до выхода из сферы радиуса R + hl изнутри (устойчиво при больших R)
float cloudShell(float camH, float rdy, float hl) {
  float b = (CLOUD_R + camH) * rdy, q = (hl - camH) * (2.0 * CLOUD_R + hl + camH);
  return q / (b + sqrt(max(b * b + q, 0.0)));
}
// тень облаков на точке P (по направлению на солнце, две выборки в слое)
float cloudShadow(vec3 P) {
  if (uCloud1.z < 0.5 || uCloud1.w < 0.5 || uSunDir.y < 0.03) return 1.0;
  float od = 0.0;
  for (int i = 0; i < 2; i++) {
    float hl = uCloud0.z + uCloud0.w * (0.25 + 0.4 * float(i)); float t = (hl - P.y) / uSunDir.y; if (t <= 0.0) continue;
    vec3 q = P + uSunDir.xyz * t; od += cloudDens(q, cloudH(q), false) * uCloud0.w * 0.5;
  }
  return mix(1.0, exp(-od), 0.85);
}
#include "clouds_uv.glsl"
