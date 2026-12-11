// Обводка во вьюпорте редактора (как в UE5): выделенное — оранжевая линия по силуэту, наведённое — светлая линия и лёгкая подсветка.
// Берётся из буфера номеров рисунков (PICK) — поэтому видна только видимая часть объекта, а части одного объекта не разделяются линией.
// Линия идёт только по настоящему силуэту: граница, где выделенный объект заслонён чем-то ближе к камере, не обводится
// (иначе при выделенном поле обводились бы все ящики, стоящие на нём).
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform usampler2D tPick;
layout(std430, set = 1, binding = 26) readonly buffer Sel { uint sel[]; };   // по номеру рисунка: 1 — выделен, 2 — наведён
layout(push_constant) uniform PC { vec4 colSel; vec4 colHov; vec2 texel; int count; int pad; } pc;
ivec2 gSz;
// x — номер рисунка + 1 (0 — небо), y — глубина (обратный Z: больше — ближе)
uvec2 pickAt(vec2 uv) { return texelFetch(tPick, clamp(ivec2(uv * vec2(gSz)), ivec2(0), gSz - 1), 0).xy; }
uint flagOf(uint id) { return (id == 0u || id > uint(pc.count)) ? 0u : sel[id - 1u]; }
// граница между пикселями a и b по признаку bit — силуэт (а не заслонение): невыделенный — небо, дальше или почти там же
bool silhouette(uvec2 a, uint fa, uvec2 b, uint fb, uint bit) {
  if (((fa ^ fb) & bit) == 0u) return false;
  bool aIn = (fa & bit) != 0u; uvec2 s = aIn ? a : b, u = aIn ? b : a;
  if (u.x == 0u) return true;
  return uintBitsToFloat(u.y) <= uintBitsToFloat(s.y) * 1.02;
}
void main() {
  gSz = textureSize(tPick, 0);
  uvec2 c = pickAt(vUV); uint fc = flagOf(c.x);
  float eS = 0.0, eH = 0.0;
  const vec2 dirs[8] = vec2[](vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1), vec2(0.7071, 0.7071), vec2(-0.7071, 0.7071), vec2(0.7071, -0.7071), vec2(-0.7071, -0.7071));
  for (int r = 1; r <= 2; r++) {
    float w = r == 1 ? 1.0 : 0.55;
    for (int k = 0; k < 8; k++) {
      uvec2 n = pickAt(vUV + dirs[k] * pc.texel * float(r)); uint fn = flagOf(n.x);
      if (silhouette(c, fc, n, fn, 1u)) eS = max(eS, w);
      if (silhouette(c, fc, n, fn, 2u)) eH = max(eH, w);
    }
  }
  vec4 o = vec4(0.0);
  if ((fc & 2u) != 0u && (fc & 1u) == 0u) o = vec4(pc.colHov.rgb, 0.10);   // наведённое — чуть светлее
  if (eH > 0.0 && (fc & 1u) == 0u) o = vec4(pc.colHov.rgb, pc.colHov.a * eH);
  if (eS > 0.0) o = vec4(pc.colSel.rgb, pc.colSel.a * eS);
  if (o.a < 0.003) discard;
  oCol = o;
}
