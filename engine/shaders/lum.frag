// автоэкспозиция: LOG — логарифм яркости в 128×128 (с весом к центру), ADAPT — гистограмма и плавное привыкание глаза
#include "common.glsl"
layout(push_constant) uniform PC { float uDt; int uReset; float uMip; } pc;
#define uDt pc.uDt
#define uReset pc.uReset
#define uMip pc.uMip
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tSrc; layout(set = 1, binding = 1) uniform sampler2D tPrev;
#ifdef LOG
void main() {
  vec3 c = texture(tSrc, vUV).rgb; float w = exp(-dot(vUV - 0.5, vUV - 0.5) * 4.0);
  oCol = vec4(log2(max(luma(c), 1e-4)) * w, w, 0, 1);
}
#else
// гистограмма яркости (как в UE): 1024 участка кадра (мип 32×32, в каждом — среднее логарифма с весом к центру) по 64 корзинам;
// экспозиция — по среднему между процентилями: самые тёмные 10% (чёрные щели, провалы) и самые яркие 10% (солнце, блики, лампы)
// не тянут замер на себя, поэтому одно яркое пятно в кадре больше не «гасит» всю картинку
const int NB = 64; const float LMIN = -10.0, LMAX = 12.0, P_LO = 0.10, P_HI = 0.90;
void main() {
  int lv = max(int(uMip + 0.5) - 5, 0); ivec2 sz = textureSize(tSrc, lv);
  float hw[NB], hl[NB]; for (int i = 0; i < NB; i++) { hw[i] = 0.0; hl[i] = 0.0; }
  float W = 0.0;
  for (int y = 0; y < sz.y; y++) for (int x = 0; x < sz.x; x++) {
    vec2 s = texelFetch(tSrc, ivec2(x, y), lv).rg; if (s.y <= 1e-5) continue;
    float l = clamp(s.x / s.y, LMIN, LMAX); int b = clamp(int((l - LMIN) / (LMAX - LMIN) * float(NB)), 0, NB - 1);
    hw[b] += s.y; hl[b] += l * s.y; W += s.y;
  }
  float avg;
  if (W <= 1e-5) avg = textureLod(tSrc, vec2(0.5), uMip).r;
  else {
    float lo = W * P_LO, hi = W * P_HI, acc = 0.0, sw = 0.0, sl = 0.0;
    for (int i = 0; i < NB; i++) {
      float w = hw[i]; if (w <= 0.0) continue;
      float a = max(acc, lo), b = min(acc + w, hi); acc += w;
      if (b > a) { float k = (b - a) / w; sw += w * k; sl += hl[i] * k; }   // доля корзины внутри окна процентилей
    }
    avg = sw > 1e-6 ? sl / sw : (hl[NB / 2] / max(hw[NB / 2], 1e-6));
  }
  float prev = texture(tPrev, vec2(0.5)).r;
  float tgt = clamp(avg, -6.0, 9.0);
  float k = uReset == 1 ? 1.0 : 1.0 - exp(-uDt * (tgt > prev ? 1.6 : 0.9));
  oCol = vec4(mix(prev, tgt, k), 0, 0, 1);
}
#endif
