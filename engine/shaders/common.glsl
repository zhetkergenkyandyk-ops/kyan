// Quanta: общее для шейдеров. Набор 0: блок кадра (привязка 0) + все текстуры (bindless, привязка 1).
#extension GL_EXT_nonuniform_qualifier : require
layout(std140, set = 0, binding = 0) uniform Frame {
  mat4 uView, uProj, uViewProj, uInvViewProj, uPrevViewProj, uViewProjNJ, uInvView;
  mat4 uShadow[4];
  vec4 uSplits;      // дальности каскадов теней (м)
  vec4 uCamPos;      // xyz, w — время (с)
  vec4 uSunDir;      // xyz — направление НА солнце, w — 1: тени есть
  vec4 uSunCol;      // rgb — цвет·энергия, w — 1: солнце есть
  vec4 uRes;         // ширина, высота, 1/ш, 1/в
  vec4 uJitter;      // xy — сдвиг TAA (NDC), z — номер кадра, w — 1: ортографическая камера
  vec4 uFog;         // x плотность, y плотность по высоте, z высота, w рассеяние солнца
  vec4 uFogCol;      // rgb — цвет тумана, w — 1: туман включён
  vec4 uAmb;         // rgb — цвет окружающего света, w — 0: от неба, 1: цвет, 2: отключён
  vec4 uSkyTop;      // процедурное небо: цвет зенита, w — фон: 0 физическое небо, 1 процедурное, 2 цвет
  vec4 uSkyHor;      // цвет горизонта, w — энергия неба
  vec4 uGroundBot;   // цвет земли внизу, w — изгиб неба
  vec4 uGroundHor;   // цвет земли у горизонта, w — размер диска солнца
  vec4 uShadowP;     // x 1/разрешение тени, y PCSS, z смещение, w угловой размер солнца
  vec4 uAtmo;        // x множитель Ми, y высота шкалы Ми (км), z высота камеры (Мм), w мипы кубкарты
  vec4 uSSAO;        // x радиус, y сила, z степень, w включено
  vec4 uSSR;         // x включено, y шагов, z толщина, w затухание к краю
  vec4 uMisc;        // x энергия окружающего, y энергия отражений, z число огней, w режим отладки
  vec4 uClear;       // rgb — цвет фона (режим «цвет»), w — 1: редактор
  vec4 uCluster;     // кластеры света: x плиток по X, y по Y, z/w — срез глубины = log2(глубина)·z + w
  vec4 uVol;         // лучи в тумане: x плотность, y анизотропия, z длина (м), w сила (0 — выключены)
  vec4 uFx;          // x контактные тени, y хром. аберрация, z зерно, w — AO в половинном разрешении
  vec4 uPShadow;     // тени ламп: x 1/разрешение, y число мест
  vec4 uVolZ;        // объёмный туман (фроксели): x ближняя граница, y log2(дальняя/ближняя), z срезов, w включён
  vec4 uCloud0;      // облака: покрытие, плотность, высота нижней кромки (м), толщина (м)
  vec4 uCloud1;      // облака: xy — смещение ветром (м), z — тени от облаков, w — включены
  vec4 uGI;          // непрямой свет: x включён, y сила, z радиус (м)
  vec4 uWind;        // ветер: xy — направление·сила, z — скорость порывов, w — время прошлого кадра (с)
  vec4 uVxL[4];      // объёмный GI: уровни вокселей вокруг камеры — xyz угол уровня (м), w размер вокселя (м)
  vec4 uVx;          // x вокселей по стороне, y уровней, z сила отражённого света, w — 1: включён
  mat4 uVsmV;        // виртуальные тени солнца: поворот в пространство света
  vec4 uVsmW[10];    // окна уровней: xy — угол окна относительно камеры в пространстве света (м), zw — угол окна в страницах по модулю 32
  vec4 uVsm;         // x — тексель уровня 0 (м), y — размер пикселя на 1 м глубины (орто — размер пикселя), z — смещение уровня, w — 1: включены
  vec4 uVsmZ;        // x — ближняя граница глубины относительно камеры (м), y — 1/(дальняя − ближняя), z — уровней, w — страниц атласа на сторону
  vec4 uVsmD;        // карта подвижных объектов (каждый кадр): xy — угол относительно камеры в пространстве света (м), z — 1/сторона (1/м), w — 1: есть
  vec4 uRT;          // аппаратные лучи: x — тени, y — отражения, z — непрямой свет и AO, w — дальность лучей непрямого света (м)
  vec4 uLtc;         // bindless: x, y — таблицы LTC (площадной свет), z — первый слой глубины атласа теней ламп, w — 1: мягкие тени ламп по размеру (PCSS)
  vec4 uTune;        // x — сдвиг мип-уровней текстур материалов (при апскейле — резче, как советуют DLSS/FSR), y, z, w — запас
};
layout(set = 0, binding = 1) uniform sampler2D gTex[];
#define TEX(i) gTex[nonuniformEXT(i)]
const float PI = 3.14159265;
float saturate(float x) { return clamp(x, 0.0, 1.0); }
vec3 saturate(vec3 x) { return clamp(x, 0.0, 1.0); }
float sq(float x) { return x * x; }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
vec2 octWrap(vec2 v) { return (1.0 - abs(v.yx)) * vec2(v.x >= 0.0 ? 1.0 : -1.0, v.y >= 0.0 ? 1.0 : -1.0); }
vec2 encodeN(vec3 n) { n /= (abs(n.x) + abs(n.y) + abs(n.z)); n.xy = n.z >= 0.0 ? n.xy : octWrap(n.xy); return n.xy; }
vec3 decodeN(vec2 f) { vec3 n = vec3(f.x, f.y, 1.0 - abs(f.x) - abs(f.y)); float t = saturate(-n.z); n.xy += vec2(n.x >= 0.0 ? -t : t, n.y >= 0.0 ? -t : t); return normalize(n); }
float hash12(vec2 p) { vec3 p3 = fract(vec3(p.xyx) * .1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y) * p3.z); }
float hash13(vec3 p3) { p3 = fract(p3 * .1031); p3 += dot(p3, p3.zyx + 31.32); return fract((p3.x + p3.y) * p3.z); }
float ign(vec2 px) { return fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715)))); }
// мировая позиция по глубине (обратный Z; uv — от верхнего левого угла)
vec3 worldFromDepth(vec2 uv, float d) { vec4 p = uInvViewProj * vec4(uv * 2.0 - 1.0, d, 1.0); return p.xyz / p.w; }
// расстояние вдоль оси взгляда (перспектива и орто)
float viewDepth(vec3 P) { return -(uView * vec4(P, 1.0)).z; }
// то же прямо из буфера глубины (без обратной матрицы): работает и для перспективы, и для орто
float linDepth(float d) { return (uProj[3][2] - d * uProj[3][3]) / (uProj[2][2] - d * uProj[2][3]); }
// направление луча камеры через пиксель
vec3 viewRay(vec2 uv) {
  if (uJitter.w > 0.5) return -vec3(uInvView[2]);
  return normalize(worldFromDepth(uv, 1e-6) - uCamPos.xyz);
}
