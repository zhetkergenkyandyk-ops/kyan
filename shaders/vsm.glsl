// Виртуальные тени солнца: 10 уровней-окон вокруг камеры (каждый вдвое крупнее), в окне 32×32 страницы по 128² текселей.
// Настоящие страницы живут в атласе 4096² (1024 места) и рисуются, только когда их попросили пиксели экрана (vsm_mark.comp);
// готовые страницы хранятся между кадрами и перерисовываются, только если изменились объекты в них.
// Таблица страниц (привязка 30): на уровень 32×32 записей по модулю 32 (окно сдвигается — записи остаются), 0 — страницы нет.
const int VSM_P = 128, VSM_W = 32, VSM_NL = 10;
float vsmTexel(int l) { return uVsm.x * exp2(float(l)); }
// точка в пространстве света относительно камеры: xy — м, z — глубина вдоль луча солнца (больше — дальше от солнца)
vec3 vsmLS(vec3 P) { vec3 q = mat3(uVsmV) * (P - uCamPos.xyz); return vec3(q.xy, -q.z); }
vec2 vsmWin(vec2 xy, int l) { return (xy - uVsmW[l].xy) / (vsmTexel(l) * float(VSM_P)); }   // координаты в окне уровня (страницы)
// уровень: тексель не крупнее пикселя экрана (с учётом смещения); точка с запасом на ядро фильтра должна быть в окне
int vsmLevel(vec2 xy, float vd) {
  float fp = uJitter.w > 0.5 ? uVsm.y : vd * uVsm.y; int nl = int(uVsmZ.z + 0.5);
  int l = clamp(int(floor(log2(max(fp / uVsm.x, 1e-8)) + uVsm.z)), 0, nl - 1);
  for (; l < nl - 1; l++) { vec2 g = vsmWin(xy, l); if (all(greaterThanEqual(g, vec2(0.5))) && all(lessThan(g, vec2(float(VSM_W) - 0.5)))) break; }
  return l;
}
#ifndef VSM_MARK
layout(set = 1, binding = 2) uniform sampler2D tVsmD;             // атлас страниц: глубина (поиск заслоняющих)
layout(set = 1, binding = 3) uniform sampler2DShadow tVsm;        // он же со сравнением
layout(set = 1, binding = 1) uniform sampler2D tDynD;             // карта подвижных объектов у камеры (рисуется каждый кадр)
layout(set = 1, binding = 0) uniform sampler2DShadow tDyn;
layout(std430, set = 1, binding = 30) readonly buffer VsmPT { uint vpt[]; };
// место точки в атласе (uv) или −1, если страница не готова; uv не выходит за свою страницу (билинейное сравнение не задевает соседей)
vec2 vsmUV(vec2 xy, int l) {
  vec2 g = vsmWin(xy, l); vec2 pg = floor(g);
  if (any(lessThan(pg, vec2(0.0))) || any(greaterThanEqual(pg, vec2(float(VSM_W))))) return vec2(-1.0);
  ivec2 t = (ivec2(pg) + ivec2(uVsmW[l].zw)) & (VSM_W - 1);
  uint e = vpt[l * VSM_W * VSM_W + t.y * VSM_W + t.x];
  if (e == 0u) return vec2(-1.0);
  e -= 1u; uint na = uint(uVsmZ.w + 0.5);
  vec2 loc = clamp((g - pg) * float(VSM_P), vec2(0.5), vec2(float(VSM_P) - 0.5));
  return (vec2(float(e % na), float(e / na)) * float(VSM_P) + loc) / (uVsmZ.w * float(VSM_P));
}
// выборки: m = 0 — страницы (уровень l), m = 1 — карта подвижных объектов
vec2 vsmTapUV(int m, vec2 xy, int l) {
  if (m == 0) return vsmUV(xy, l);
  vec2 uv = (xy - uVsmD.xy) * uVsmD.z; return any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) ? vec2(-1.0) : uv;
}
float vsmTapD(int m, vec2 uv) { return m == 0 ? textureLod(tVsmD, uv, 0.0).r : textureLod(tDynD, uv, 0.0).r; }
float vsmTapC(int m, vec2 uv, float z) { return m == 0 ? textureLod(tVsm, vec3(uv, z), 0.0) : textureLod(tDyn, vec3(uv, z), 0.0); }
// мягкая тень по карте m с текселем t (м): 1 — свет, 0 — тень, −1 — данных нет.
// Глубина приёмника для каждой выборки — по его плоскости (наклон из нормали): широкое ядро не затеняет саму поверхность.
float vsmFilter(int m, vec3 P, vec3 N, float t, int l, vec2 px) {
  float bias = uShadowP.z;
  vec3 nL = mat3(uVsmV) * N; vec2 grad = clamp(nL.xy / max(nL.z, 0.08), vec2(-6.0), vec2(6.0));
  vec3 qb = vsmLS(P + N * t * 1.5 * bias); vec2 c = qb.xy; float s0 = qb.z - t * (0.6 + 0.25 * length(grad)) * bias;
  float zn = uVsmZ.x, zs = uVsmZ.y;
  float ang = ign(px + float(m) * 7.3 + float(int(uJitter.z) % 8) * 5.588) * 6.2831; mat2 rot = mat2(cos(ang), sin(ang), -sin(ang), cos(ang));
  float rad = 1.5 * t;
  if (uShadowP.y > 0.5) {   // PCSS: ширина полутени — по расстоянию до заслоняющих (солнце не точка)
    float sr = clamp(uShadowP.w * 4.0, 2.0 * t, 48.0 * t), sum = 0.0, cnt = 0.0, got = 0.0;
    for (int i = 0; i < 8; i++) {
      vec2 o = rot * POISSON[i * 2] * sr; vec2 uv = vsmTapUV(m, c + o, l); if (uv.x < 0.0) continue;
      got += 1.0; float d = vsmTapD(m, uv);
      if (d < min((s0 + dot(grad, o) - zn) * zs, 0.99999)) { sum += d; cnt += 1.0; }
    }
    if (got < 0.5) return -1.0;
    if (cnt < 0.5) return 1.0;
    float zr = max(s0 - (sum / cnt) / zs - zn, 0.0);   // от приёмника до заслоняющих (м)
    rad = clamp(zr * uShadowP.w, 1.2 * t, 48.0 * t);
  }
  float acc = 0.0, n = 0.0;
  for (int i = 0; i < 16; i++) {
    vec2 o = rot * POISSON[i] * rad; vec2 uv = vsmTapUV(m, c + o, l); if (uv.x < 0.0) continue;
    acc += vsmTapC(m, uv, min((s0 + dot(grad, o) - zn) * zs, 1.0)); n += 1.0;
  }
  return n < 0.5 ? -1.0 : acc / n;
}
// тень неподвижного из страниц (−1 — страниц нет: тогда каскады)
float vsmShadow(vec3 P, vec3 N, float vd, vec2 px, out int lvl) {
  vec3 q = vsmLS(P); int l = vsmLevel(q.xy, vd); lvl = l;
  float s = vsmFilter(0, P, N, vsmTexel(l), l, px);
  return s < 0.0 ? s : mix(s, 1.0, smoothstep(uSplits.w * 0.85, uSplits.w, vd));
}
// тень подвижных объектов у камеры (карта на этот кадр; вне её — свет)
float vsmDynShadow(vec3 P, vec3 N, vec2 px) {
  if (uVsmD.w < 0.5) return 1.0;
  vec2 uv = (vsmLS(P).xy - uVsmD.xy) * uVsmD.z; if (any(lessThan(uv, vec2(-0.03))) || any(greaterThan(uv, vec2(1.03)))) return 1.0;   // далеко от подвижных
  float s = vsmFilter(1, P, N, 1.0 / (uVsmD.z * float(textureSize(tDyn, 0).x)), 0, px);
  return s < 0.0 ? 1.0 : s;
}
#endif
