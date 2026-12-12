// Огни сцены (буфер 26) — общие для освещения, прозрачных, тумана, вокселей GI и лучей.
//  posRange — положение (у площадного — центр) и охват, м (у площадного — дальность + полудиагональ);
//  color    — цвет·энергия·π, w — смещение тени;
//  dirCos   — куда светит (прожектор, площадной) и cos внешнего угла;
//  params   — x cos внутреннего угла, y тип (0 точечный, 1 прожектор, 2 площадной), z затухание (0 — физическое, > 0 — как в Godot: степень),
//             w место в атласе теней (−1 — без тени, −0.5 — тень лучами);
//  axX, axY — площадной: полуоси прямоугольника (м); axX.w — радиус источника (м), axY.w — 1: светит в обе стороны.
struct Light { vec4 posRange; vec4 color; vec4 dirCos; vec4 params; vec4 axX; vec4 axY; };
layout(std430, set = 1, binding = 26) readonly buffer Lights { Light lights[]; };
bool lampRect(Light Lt) { return Lt.params.y > 1.5; }
bool lampCube(Light Lt) { return Lt.params.y < 0.5 || Lt.params.y > 1.5; }   // тень — кубическая карта (прожектор — одна грань)
// плавное окно к границе дальности (как в Frostbite и UE): почти чистые обратные квадраты и мягкое угасание без «края пятна»
float lampWindow(float d2, float r) { float x = d2 / (r * r); float w = saturate(1.0 - x * x); return w * w; }
// дальность площадного — от его края (без полудиагонали)
float lampRange(Light Lt) { return lampRect(Lt) ? max(Lt.posRange.w - length(Lt.axX.xyz + Lt.axY.xyz), 0.01) : Lt.posRange.w; }
// затухание точечного и прожектора: физическое — обратные квадраты, но не ярче, чем у поверхности шара размером с источник;
// как в Godot — (1 − d/r)^k / d²
float lampFalloff(Light Lt, float d2) {
  float r = Lt.posRange.w;
  if (Lt.params.z > 0.0) return min(pow(max(1.0 - sqrt(d2) / r, 0.0), Lt.params.z) / max(d2, 1e-4), 1e4);
  float R = max(Lt.axX.w, 0.02); return lampWindow(d2, r) / max(d2, R * R);
}
// направленность: конус прожектора; площадной — как ламбертова площадка (по косинусу к её нормали)
float lampCone(Light Lt, vec3 l) {
  float c = dot(-l, Lt.dirCos.xyz);
  if (lampRect(Lt)) return Lt.axY.w > 0.5 ? abs(c) : max(c, 0.0);
  return Lt.params.y > 0.5 ? smoothstep(Lt.dirCos.w, Lt.params.x, c) : 1.0;
}
// упрощённо (туман, воксели GI, точки попадания лучей): площадной — точка в центре; вплотную не ярче самой панели
float lampAttSimple(Light Lt, vec3 l, float d2) {
  if (!lampRect(Lt)) return lampFalloff(Lt, d2) * lampCone(Lt, l);
  float A = 4.0 * length(Lt.axX.xyz) * length(Lt.axY.xyz);
  return lampWindow(d2, Lt.posRange.w) / max(d2, A / PI) * lampCone(Lt, l);
}
