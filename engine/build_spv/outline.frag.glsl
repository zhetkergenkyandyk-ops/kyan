#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// Обводка во вьюпорте редактора (как в UE5): выделенное — оранжевая линия по силуэту, наведённое — светлая линия и лёгкая подсветка.
// Силуэт берётся из маски, где нарисованы только выделенные и наведённые объекты, без остальных (как CustomDepth в UE5).
// Поэтому линия идёт только по внешнему краю: у выделенного пола не обводятся стоящие на нём колонны, а части одного объекта не разделяются.
// Где край выделенного заслонён другими объектами, линия видна сквозь них, но бледнее; у наведённого — только видимый край.
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tMask;    // r — выделено, g — наведено
layout(set = 1, binding = 1) uniform sampler2D tSelD;    // глубина маски (обратный Z: больше — ближе)
layout(set = 1, binding = 7) uniform sampler2D tDepth;   // глубина сцены
layout(push_constant) uniform PC { vec4 colSel; vec4 colHov; vec2 texel; int count; int pad; } pc;
ivec2 gSz;
uvec2 maskAt(ivec2 p) { vec2 m = texelFetch(tMask, p, 0).rg; return uvec2(m.r > 0.5 ? 1u : 0u, m.g > 0.5 ? 1u : 0u); }
// объект маски в пикселе виден: его глубина не дальше глубины сцены (допуск — на дрожание TAA: сцена нарисована со сдвигом на долю пикселя)
bool visibleAt(ivec2 p) { return texelFetch(tSelD, p, 0).r >= texelFetch(tDepth, p, 0).r * 0.985; }
void main() {
  gSz = textureSize(tMask, 0);
  ivec2 p0 = clamp(ivec2(vUV * vec2(gSz)), ivec2(0), gSz - 1);
  uvec2 m0 = maskAt(p0);
  float sVis = 0.0, sOcc = 0.0, hVis = 0.0;   // сила линии: выделенное видимое / заслонённое, наведённое видимое
  const ivec2 dirs[8] = ivec2[](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1), ivec2(1, 1), ivec2(-1, 1), ivec2(1, -1), ivec2(-1, -1));
  for (int r = 1; r <= 2; r++) {
    float w = r == 1 ? 1.0 : 0.55;
    for (int k = 0; k < 8; k++) {
      ivec2 pn = clamp(p0 + dirs[k] * r, ivec2(0), gSz - 1); uvec2 mn = maskAt(pn);
      if (mn.x != m0.x) { bool vis = visibleAt(m0.x != 0u ? p0 : pn); if (vis) sVis = max(sVis, w); else sOcc = max(sOcc, w); }   // край — по пикселю внутри
      if (mn.y != m0.y && visibleAt(m0.y != 0u ? p0 : pn)) hVis = max(hVis, w);
    }
  }
  vec4 o = vec4(0.0);
  if (m0.y != 0u && m0.x == 0u && visibleAt(p0)) o = vec4(pc.colHov.rgb, 0.10);   // наведённое — чуть светлее
  if (hVis > 0.0 && m0.x == 0u) o = vec4(pc.colHov.rgb, pc.colHov.a * hVis);
  if (sOcc > 0.0) o = vec4(pc.colSel.rgb, pc.colSel.a * 0.35 * sOcc);
  if (sVis > 0.0) o = vec4(pc.colSel.rgb, pc.colSel.a * sVis);
  if (o.a < 0.003) discard;
  oCol = o;
}
