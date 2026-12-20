// AO в половинном разрешении — GTAO с битовой маской видимости (Jimenez 2016 «Practical Real-Time Strategies for Accurate
// Indirect Occlusion»; Therrien, Levesque, Gilet 2023 «Screen Space Indirect Lighting with Visibility Bitmask»).
// Каждый пиксель режет полусферу над точкой на срезы (плоскости, проходящие через луч камеры). В срезе по буферу глубины
// идут шаги в обе стороны; каждая точка экрана — это поверхность толщиной «thick», она закрывает угловой отрезок
// [передний горизонт, задний горизонт]. Отрезки отмечаются в 32-битной маске секторов, сектора равны по косинусной мере
// (u = (1 + sin t) / 2, t — угол от нормали в срезе), поэтому доля занятых битов — это и есть затенение рассеянного света
// с законом Ламберта. В отличие от «горизонтов» GTAO, за тонкими предметами (колонна, ножка стола) свет проходит.
// r — видимость (AO), g — линейная глубина (для размытия и масштабирования).
// Вариант GI — непрямой свет (SSIL) тем же проходом: точка, которая открывает НОВЫЕ сектора маски, светит в нашу точку
// своим светом прошлого кадра на долю этих секторов (закрытое ближними предметами второй раз не светит — нет «двойного» света).
#include "common.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 5) uniform sampler2D gNrm; layout(set = 1, binding = 7) uniform sampler2D gDepth;
#ifdef GI
layout(set = 1, binding = 0) uniform sampler2D tPrev; layout(location = 1) out vec4 oGI;
#endif
const float HPI = 1.5707963;
// сектора маски, занятые отрезком углов [t0, t1] (углы от нормали в срезе, −π/2..π/2), косинусная мера
uint sectors(float t0, float t1) {
  float u0 = 0.5 + 0.5 * sin(clamp(t0, -HPI, HPI)), u1 = 0.5 + 0.5 * sin(clamp(t1, -HPI, HPI));
  uint a = uint(round(u0 * 32.0)), b = uint(round(u1 * 32.0));   // сектор занят, если закрыт больше чем наполовину
  if (b <= a || a >= 32u) return 0u; uint n = b - a;
  return (n >= 32u ? 0xFFFFFFFFu : ((1u << n) - 1u)) << a;
}
void main() {
  float dz = texture(gDepth, vUV).r; if (dz <= 0.0) { oCol = vec4(1, 1e6, 0, 0);
#ifdef GI
    oGI = vec4(0);
#endif
    return; }
#ifdef DEPTHONLY
  oCol = vec4(1, linDepth(dz), 0, 0); return;   // AO выключено: только глубина половинного разрешения (для отражений)
#endif
  vec3 P = worldFromDepth(vUV, dz); vec3 N = decodeN(texture(gNrm, vUV).xy); float vd0 = linDepth(dz);
  bool ortho = uJitter.w > 0.5;
  vec3 V = ortho ? -viewRay(vUV) : normalize(uCamPos.xyz - P);
  if (dot(N, V) < 0.02) N = normalize(N + V * (0.02 - dot(N, V)));   // нормаль от камеры (карта нормалей у края) — к видимой стороне
  float R = max(uSSAO.x, 0.05);
#ifdef GI
  float RT = max(uGI.z, R);
#else
  float RT = R;
#endif
  // радиус в пикселях полного разрешения на этой глубине (не больше четверти экрана — дальше выборки бесполезны для кэша)
  float pxPerM = 0.5 * uRes.y * abs(uProj[1][1]) / (ortho ? 1.0 : max(vd0, 1e-3));
  float rPx = min(RT * pxPerM, uRes.y * 0.25);
  if (rPx < 1.5) { oCol = vec4(1, vd0, 0, 0);   // точка дальше, чем видно затенение: меньше пикселя
#ifdef GI
    oGI = vec4(0);
#endif
    return; }
  vec3 Pb = P + N * (0.01 + vd0 * 0.002);   // точка чуть над поверхностью: своя плоскость не затеняет (и шум глубины)
  float thick = max(0.12, 0.45 * R) + vd0 * 0.004;   // толщина поверхностей за буфером глубины (м)
  float fr = float(int(uJitter.z) % 8);
  float jA = ign(gl_FragCoord.xy + fr * 7.1), jS = ign(gl_FragCoord.yx * 1.37 + fr * 3.3);   // поворот срезов и сдвиг шагов — новые каждый кадр (TAA копит)
  const int SL = 2, ST = 8;
  float vis = 0.0, wsum = 0.0; vec3 gi = vec3(0);
  for (int s = 0; s < SL; s++) {
    float phi = (float(s) + jA) * (3.14159265 / float(SL)); vec2 om = vec2(cos(phi), sin(phi));
    // базис среза в мире: V (к камере) и T (вдоль направления на экране на той же глубине)
    vec3 Pt = worldFromDepth(vUV + om * uRes.zw * 8.0, dz) - P; vec3 T = Pt - V * dot(Pt, V); float tl = length(T); if (tl < 1e-7) continue; T /= tl;
    vec3 ax = cross(T, V); vec3 pN = N - ax * dot(N, ax); float pl = length(pN); if (pl < 1e-4) continue;
    float n = atan(dot(pN, T), dot(pN, V));   // угол нормали в срезе от направления на камеру
    uint occAO = 0u, occGI = 0u;
    for (int side = 0; side < 2; side++) {
      vec2 d = (side == 0 ? om : -om) * uRes.zw;
      for (int i = 0; i < ST; i++) {
        float f = (float(i) + jS) / float(ST); float off = max(f * f * rPx, 1.0 + float(i));   // ближе — чаще (квадратично), не меньше пикселя на шаг
        vec2 uv = vUV + d * off; if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1)))) break;
        float sd = textureLod(gDepth, uv, 0.0).r; if (sd <= 0.0) continue;   // небо ничего не закрывает
        vec3 Ps = worldFromDepth(uv, sd); vec3 dl = Ps - Pb; float dist = length(dl);
        if (dist > RT || dist < 1e-4) continue;
        vec3 db = dl - V * thick;   // задняя сторона поверхности
        float tF = atan(dot(dl, T), dot(dl, V)) - n, tB = atan(dot(db, T), dot(db, V)) - n;
        uint bits = sectors(min(tF, tB), max(tF, tB));
        if (dist <= R) occAO |= bits;
#ifdef GI
        uint nb = bits & ~occGI;
        if (nb != 0u) {
          vec3 Ns = decodeN(textureLod(gNrm, uv, 0.0).xy); float face = saturate(dot(Ns, -dl / dist));   // поверхность смотрит на нашу точку
          vec4 pc = uPrevViewProj * vec4(Ps, 1.0); vec2 puv = pc.xy / pc.w * 0.5 + 0.5;
          if (face > 0.0 && pc.w > 0.0 && all(greaterThanEqual(puv, vec2(0))) && all(lessThanEqual(puv, vec2(1))))
            gi += min(textureLod(tPrev, puv, 0.0).rgb, vec3(16.0)) * (face * float(bitCount(nb)) / 32.0 * pl);
        }
        occGI |= bits;
#endif
      }
    }
    vis += (1.0 - float(bitCount(occAO)) / 32.0) * pl; wsum += pl;   // вес среза — длина проекции нормали (как в GTAO)
  }
  vis = wsum > 0.0 ? vis / wsum : 1.0;
  oCol = vec4(uSSAO.w > 0.5 ? pow(saturate(1.0 - (1.0 - vis) * uSSAO.y), uSSAO.z) : 1.0, vd0, 0, 0);
#ifdef GI
  oGI = vec4(wsum > 0.0 ? gi / wsum * uGI.y : vec3(0), 1.0);
#endif
}
