// Объёмный GI: уровни вокселей вокруг камеры лежат стопкой по Z (уровень l — слои [l·R, (l+1)·R)), каждый следующий вдвое крупнее.
// Излучение направленное: 6 полос по X (0 +x, 1 −x, 2 +y, 3 −y, 4 +z, 5 −z) — свет, уходящий из вокселя в эту сторону,
// и непрозрачность для взгляда с той стороны. Мипы собираются спереди назад вдоль своего направления:
// тонкая стена остаётся непрозрачной на любом масштабе, а свет с её внешней стороны не просачивается внутрь.
// Нужны: sampler3D tRad и samplerCube tEnv (небо).
const vec3 VX_CONES[6] = vec3[](vec3(0, 0, 1), vec3(0, 0.866025, 0.5), vec3(0.823639, 0.267617, 0.5), vec3(0.509037, -0.700629, 0.5),
                                vec3(-0.509037, -0.700629, 0.5), vec3(-0.823639, 0.267617, 0.5));
const float VX_W[6] = float[](0.25, 0.15, 0.15, 0.15, 0.15, 0.15);   // косинусные веса: центральный конус и пять под 60°
// самый мелкий уровень, внутри которого точка (с запасом margin вокселей), иначе −1
int vxLevel(vec3 p, float margin) {
  int NL = int(uVx.y + 0.5); float R = uVx.x;
  for (int l = 0; l < NL; l++) {
    vec3 q = (p - uVxL[l].xyz) / uVxL[l].w;
    if (all(greaterThan(q, vec3(margin))) && all(lessThan(q, vec3(R - margin)))) return l;
  }
  return -1;
}
vec4 vxFetch(int slot, vec3 q, float l, float mip, float m) {   // q — 0..1 внутри уровня, m — полтекселя мипа (не захватывать соседей в стопке)
  return textureLod(tRad, vec3((float(slot) + clamp(q.x, m, 1.0 - m)) / 6.0, q.y, (clamp(q.z, m, 1.0 - m) + l) / uVx.y), mip);
}
// свет, пришедший к точке по лучу d из пятна диаметром diam (м); уровень и мип — по размеру пятна, но не мельче уровня, где точка
vec4 vxSample(vec3 p, float diam, float minMip, vec3 d) {
  int lv = vxLevel(p, 1.0); if (lv < 0) return vec4(-1.0);
  float R = uVx.x, NL = uVx.y;
  float lod = log2(max(diam / uVxL[0].w, 1.0)) - 1.0;   // на ступень мельче пятна: меньше протечек через стены у крупных уровней
  float l = clamp(floor(max(lod, 0.0)), float(lv), NL - 1.0); int li = int(l);
  float mip = clamp(lod - l, minMip, log2(R) - 1.0);
  vec3 q = (p - uVxL[li].xyz) / (uVxL[li].w * R);
  float m = 0.5 * exp2(ceil(mip)) / R;
  vec3 w = d * d;   // луч идёт по d — видны грани, обращённые против d
  return vxFetch(d.x > 0.0 ? 1 : 0, q, l, mip, m) * w.x + vxFetch(d.y > 0.0 ? 3 : 2, q, l, mip, m) * w.y + vxFetch(d.z > 0.0 ? 5 : 4, q, l, mip, m) * w.z;
}
// конус: накопление спереди назад; шаг — половина диаметра пятна
vec4 vxCone(vec3 p, vec3 d, float tanH, float t, float maxT, float minMip) {
  vec3 col = vec3(0); float a = 0.0; float vs0 = uVxL[0].w;
  for (int i = 0; i < 48 && t < maxT && a < 0.96; i++) {
    float diam = max(2.0 * t * tanH, vs0);
    vec4 s = vxSample(p + d * t, diam, minMip, d);
    if (s.a < 0.0) break;   // вышли за все уровни
    col += (1.0 - a) * s.rgb; a += (1.0 - a) * s.a;   // без поправки на шаг: тонкую стену конус не перепрыгнет (лучше чуть темнее, чем свет сквозь стены)
    t += diam * 0.5;
  }
  return vec4(col, a);
}
// свет неба по направлению (как окружающий свет сцены: небо, свой цвет или выключен)
vec3 vxSky(vec3 d, float mip) {
  int m = int(uAmb.w + 0.5);
  return (m == 1 ? uAmb.rgb : m == 2 ? vec3(0) : textureLod(tEnv, d, mip).rgb) * uMisc.x;
}
mat3 vxBasis(vec3 n) {   // ортонормированный базис без особых точек (Duff и др. 2017)
  float s = n.z >= 0.0 ? 1.0 : -1.0; float a = -1.0 / (s + n.z), b = n.x * n.y * a;
  return mat3(vec3(1.0 + s * n.x * n.x * a, s * b, -s * n.x), vec3(b, s + n.y * n.y * a, -n.y), n);
}
