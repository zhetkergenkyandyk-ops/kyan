// Физическая атмосфера (по Хиллэйру 2020): единицы — мегаметры. Рэлей, Ми (пыль), озон.
const float groundR = 6.360, atmoR = 6.460;
const vec3 rayleighB = vec3(5.802, 13.558, 33.1);
const float mieScatB = 3.996, mieAbsB = 4.4;
const vec3 ozoneB = vec3(0.650, 1.881, 0.085);
#define uMieK uAtmo.x
#define uMieH uAtmo.y
#define uCamH uAtmo.z
void scatterVals(vec3 pos, out vec3 ray, out float mie, out vec3 ext) {
  float altKm = (length(pos) - groundR) * 1000.0;
  float rd = exp(-altKm / 8.0), md = exp(-altKm / max(uMieH, .3));
  ray = rayleighB * rd; mie = mieScatB * md * uMieK;
  float mieA = mieAbsB * md * uMieK;
  vec3 oz = ozoneB * max(0.0, 1.0 - abs(altKm - 25.0) / 15.0);
  ext = ray + mie + mieA + oz;
}
float rayleighPhase(float c) { return 3.0 * (1.0 + c * c) / (16.0 * PI); }
float miePhase(float c) { const float g = 0.8; float s = 1.0 + g * g - 2.0 * g * c; return 3.0 / (8.0 * PI) * ((1.0 - g * g) * (1.0 + c * c)) / ((2.0 + g * g) * s * sqrt(s)); }
float raySphere(vec3 ro, vec3 rd, float r) {
  float b = dot(ro, rd), c = dot(ro, ro) - r * r; if (c > 0.0 && b > 0.0) return -1.0;
  float disc = b * b - c; if (disc < 0.0) return -1.0;
  if (disc > b * b) return -b + sqrt(disc); return -b - sqrt(disc);
}
vec3 sampleLUT(sampler2D lut, vec3 pos, vec3 sun) {
  float h = length(pos); vec3 up = pos / h; float c = dot(sun, up);
  vec2 uv = vec2(clamp(0.5 + 0.5 * c, 0.0, 1.0), max(0.0, min(1.0, (h - groundR) / (atmoR - groundR))));
  return texture(lut, uv).rgb;
}
