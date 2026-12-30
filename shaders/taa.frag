// TAA: репроекция по скорости (небо — по направлению), ограничение истории по дисперсии соседей в YCoCg.
// Если картинка считается в меньшем разрешении (масштаб рендера < 100%), проход восстанавливает полное разрешение
// (временное масштабирование, как TAAU/FSR 2): выборки текущего кадра с учётом дрожания взвешиваются по расстоянию
// до пикселя выхода, а вес накопленной истории хранится в альфе.
// Если в большем (масштаб > 100%, суперсэмплинг), пиксели входа под пикселем выхода сводятся фильтром (до 5×5),
// рамка истории считается по тем же выборкам, накопление — как у обычного TAA.
#include "common.glsl"
layout(push_constant) uniform PC { int uReset; float uHist; vec2 uOut; float uClamp; } pc;   // uOut — размер выхода (пиксели)
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tCur; layout(set = 1, binding = 1) uniform sampler2D tHist; layout(set = 1, binding = 2) uniform sampler2D gVel; layout(set = 1, binding = 7) uniform sampler2D gDepth;
vec3 toY(vec3 c) { return vec3(0.25 * c.r + 0.5 * c.g + 0.25 * c.b, 0.5 * c.r - 0.5 * c.b, -0.25 * c.r + 0.5 * c.g - 0.25 * c.b); }
vec3 fromY(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
vec3 tm(vec3 c) { return c / (1.0 + luma(c)); } vec3 itm(vec3 c) { return c / max(1.0 - luma(c), 1e-4); }
// история — бикубически (Катмулл — Ром, 5 выборок): картинка не «мылится» от кадра к кадру
vec4 histCR(vec2 uv) {
  vec2 sz = pc.uOut; vec2 sp = uv * sz; vec2 tc = floor(sp - 0.5) + 0.5; vec2 f = sp - tc;
  vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
  vec2 w12 = w1 + w2; vec2 t0 = (tc - 1.0) / sz, t3 = (tc + 2.0) / sz, t12 = (tc + w2 / w12) / sz;
  vec4 r = texture(tHist, vec2(t12.x, t0.y)) * (w12.x * w0.y) + texture(tHist, vec2(t0.x, t12.y)) * (w0.x * w12.y) + texture(tHist, t12) * (w12.x * w12.y)
         + texture(tHist, vec2(t3.x, t12.y)) * (w3.x * w12.y) + texture(tHist, vec2(t12.x, t3.y)) * (w12.x * w3.y);
  float ws = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
  return max(r / ws, 0.0);
}
// скорость ближайшего к камере соседа (края объектов): центр и диагонали
vec2 closestVel(vec2 uv, vec2 ts, out float best) {
  const vec2 X5[5] = vec2[](vec2(0), vec2(-1, -1), vec2(1, -1), vec2(-1, 1), vec2(1, 1));
  best = -1.0; vec2 bo = vec2(0);
  for (int k = 0; k < 5; k++) { float d = texture(gDepth, uv + X5[k] * ts).r; if (d > best) { best = d; bo = X5[k] * ts; } }
  return texture(gVel, uv + bo).xy;
}
vec2 reproject(vec2 uv, vec2 bv, float best) {
  if (best <= 0.0) { vec3 rd = viewRay(uv); vec4 c = uPrevViewProj * vec4(uCamPos.xyz + rd * 1e5, 1.0); return c.xy / c.w * 0.5 + 0.5; }   // небо
  return uv - bv;
}
vec3 clipBox(vec3 h, vec3 m1, vec3 sd, float g) {
  vec3 lo = m1 - sd * g, hi = m1 + sd * g; vec3 cen = (lo + hi) * 0.5, ext = (hi - lo) * 0.5 + 1e-5; vec3 v = h - cen; vec3 r = abs(v / ext); float mx = max(r.x, max(r.y, r.z));
  return mx > 1.0 ? cen + v / mx : h;
}
void main() {
  vec2 ts = uRes.zw;
  if (pc.uOut.x < uRes.x - 0.5) {   // ---- суперсэмплинг: вход больше выхода ----
    vec2 uv = gl_FragCoord.xy / pc.uOut;                 // центр пикселя выхода (сцена без дрожания)
    vec2 pIn = (uv - uJitter.xy * 0.5) * uRes.xy - 0.5;  // где он во входной картинке: дрожание сдвигает картинку на −j/2 (w = −z у проекции)
    ivec2 ip = ivec2(floor(pIn + 0.5)), mxI = ivec2(uRes.xy) - 1; float kin = uRes.x / pc.uOut.x;   // kin — пикселей входа на пиксель выхода (1..2)
    vec3 m1 = vec3(0), m2 = vec3(0); float wsum = 0.0;
    for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) {
      ivec2 q = clamp(ip + ivec2(x, y), ivec2(0), mxI);
      vec3 cy = toY(tm(max(texelFetch(tCur, q, 0).rgb, 0.0)));
      vec2 d = (vec2(q) - pIn) / kin; float w = exp(-2.2 * dot(d, d));   // вес — по расстоянию в пикселях выхода (тот же, что у масштабирования)
      m1 += cy * w; m2 += cy * cy * w; wsum += w;
    }
    m1 /= max(wsum, 1e-6); m2 /= max(wsum, 1e-6); vec3 cur = m1;   // отфильтрованный кадр (YCoCg) — он же среднее для рамки истории
    if (pc.uReset == 1) { oCol = vec4(itm(fromY(cur)), 1); return; }
    float best; vec2 bv = closestVel((vec2(ip) + 0.5) * ts, ts, best); vec2 prevUV = reproject(uv, bv, best);
    vec3 sd = sqrt(max(m2 - m1 * m1, 0.0));
    vec3 h = clipBox(toY(tm(histCR(prevUV).rgb)), m1, sd, 1.25 * pc.uClamp);
    float wgt = pc.uHist;
    if (any(lessThan(prevUV, vec2(0))) || any(greaterThan(prevUV, vec2(1)))) wgt = 0.0;
    float speed = length(bv * pc.uOut); wgt *= mix(1.0, 0.8, saturate(speed / 30.0));
    oCol = vec4(itm(fromY(mix(cur, h, wgt))), 1);
    return;
  }
  if (pc.uOut.x <= uRes.x + 0.5) {   // ---- полное разрешение: классический TAA ----
    vec3 cur = tm(max(texture(tCur, vUV).rgb, 0.0));
    if (pc.uReset == 1) { oCol = vec4(itm(cur), 1); return; }
    float best; vec2 bv = closestVel(vUV, ts, best); vec2 prevUV = reproject(vUV, bv, best);
    vec3 m1 = vec3(0), m2 = vec3(0);
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec3 c = toY(tm(max(texture(tCur, vUV + vec2(x, y) * ts).rgb, 0.0))); m1 += c; m2 += c * c; }
    m1 /= 9.0; m2 /= 9.0; vec3 sd = sqrt(max(m2 - m1 * m1, 0.0));
    vec3 h = clipBox(toY(tm(histCR(prevUV).rgb)), m1, sd, 1.1 * pc.uClamp);
    float wgt = pc.uHist;
    if (any(lessThan(prevUV, vec2(0))) || any(greaterThan(prevUV, vec2(1)))) wgt = 0.0;
    float speed = length(bv * uRes.xy); wgt *= mix(1.0, 0.8, saturate(speed / 30.0));
    oCol = vec4(itm(fromY(mix(toY(cur), h, wgt))), 1);
    return;
  }
  // ---- временное масштабирование ----
  vec2 uv = gl_FragCoord.xy / pc.uOut;                 // центр пикселя выхода (сцена без дрожания)
  vec2 pIn = (uv - uJitter.xy * 0.5) * uRes.xy - 0.5;  // где он во входной картинке: дрожание сдвигает картинку на −j/2 (w = −z у проекции)
  ivec2 ip = ivec2(floor(pIn + 0.5)), mxI = ivec2(uRes.xy) - 1; float k = pc.uOut.x * uRes.z;   // k — пикселей выхода на пиксель входа
  vec3 sum = vec3(0), m1 = vec3(0), m2 = vec3(0); float wsum = 0.0, wmax = 0.0, msum = 0.0;
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
    ivec2 q = clamp(ip + ivec2(x, y), ivec2(0), mxI);
    vec3 c = tm(max(texelFetch(tCur, q, 0).rgb, 0.0));
    vec2 di = vec2(q) - pIn; vec2 d = di * k; float w = exp(-5.0 * dot(d, d));   // вес восстановления — по расстоянию в пикселях выхода (узкий: не «мылит»)
    sum += c * w; wsum += w; wmax = max(wmax, w);
    float wm = exp(-dot(di, di)); vec3 cy = toY(c); m1 += cy * wm; m2 += cy * cy * wm; msum += wm;   // рамка истории — по ближайшим выборкам (меньше шлейфов)
  }
  vec3 cur = sum / max(wsum, 1e-6);
  vec2 iuv = (vec2(ip) + 0.5) * ts;
  if (pc.uReset == 1) { oCol = vec4(itm(cur), 1.0); return; }
  float best; vec2 bv = closestVel(iuv, ts, best); vec2 prevUV = reproject(uv, bv, best);
  m1 /= msum; m2 /= msum; vec3 sd = sqrt(max(m2 - m1 * m1, 0.0));
  vec4 H = histCR(prevUV); float hw = clamp(H.a, 0.0, 16.0);
  vec3 h = clipBox(toY(tm(H.rgb)), m1, sd, pc.uClamp);
  if (any(lessThan(prevUV, vec2(0))) || any(greaterThan(prevUV, vec2(1)))) hw = 0.0;
  float speed = length(bv * pc.uOut); float cap = mix(1.0 / max(1.0 - pc.uHist, 0.01), 2.5, saturate(speed / 16.0));
  float wc = clamp(wsum, 0.02, 1.0); hw = min(hw, cap);   // доверие текущему кадру — сколько его выборок рядом с пикселем выхода
  vec3 res = (h * hw + toY(cur) * wc) / (hw + wc);
  oCol = vec4(itm(fromY(res)), min(hw + wc, cap));
}
