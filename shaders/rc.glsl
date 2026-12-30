// Мировой кэш света (как radiance cache в Lumen): хеш-таблица ячеек «место + сторона поверхности» вокруг камеры, привязка 30.
// Луч непрямого света или отражения, попав в поверхность, берёт готовый свет из ячейки, а не считает солнце и лампы заново.
// Ячейки обновляет rc.comp: солнце и одна лампа — лучами тени (все лампы — с тенями), плюс один луч отскока, который сам читает кэш,
// поэтому отскоков бесконечно много, в том числе за кадром. Свет хранится без цвета поверхности: текстура берётся из точки попадания.
// Настройки: uTune.y — ячейка у камеры, м (0 — кэш выключен), uTune.w — сколько кадров копится свет в ячейке.
// Ячейка 0 — счётчик: в seen — сколько ячеек просили обновления (читает процессор).
struct RcCell { vec3 P; uint key; vec3 dir; uint seen; vec3 ind; uint nc; };   // nc: число накоплений (8 бит) и нормаль (12 + 12 бит)
layout(std430, set = 1, binding = 30) buffer RcBuf { RcCell rc[]; };
uint rcMix(uint x) { x = x * 747796405u + 2891336453u; x = ((x >> ((x >> 28u) + 4u)) ^ x) * 277803737u; return (x >> 22u) ^ x; }
uint rcPackN(vec3 n) { uvec2 q = uvec2(clamp(encodeN(n) * 0.5 + 0.5, 0.0, 1.0) * 4095.0 + 0.5); return (q.x << 8u) | (q.y << 20u); }
vec3 rcN(uint nc) { return decodeN(vec2((nc >> 8u) & 4095u, nc >> 20u) / 4095.0 * 2.0 - 1.0); }
bool rcOn() { return uTune.y > 0.0 && rc.length() > 1; }
float rcSize(vec3 P) { return uTune.y * exp2(floor(log2(max(distance(P, uCamPos.xyz) / (uTune.y * 24.0), 1.0)))); }   // ячейка — примерно одинаковый угол на экране
// место ячейки в таблице; create — занять, если её ещё нет; −1 — места нет
int rcSlot(vec3 P, vec3 N, bool create) {
  float s = rcSize(P); ivec3 q = ivec3(floor(P / s + N * 0.15)); vec3 a = abs(N); int f = a.x > a.y ? (a.x > a.z ? 0 : 2) : (a.y > a.z ? 1 : 2); if (N[f] < 0.0) f += 3;
  uint h = rcMix(uint(q.x) + rcMix(uint(q.y) + rcMix(uint(q.z) + rcMix(uint(f) + 8u * uint(int(log2(s / uTune.y) + 0.5)))))), key = rcMix(h ^ 0x9e3779b9u) | 1u, m = uint(rc.length()) - 1u; int e = -1;
  for (uint i = 0u; i < 8u; i++) { uint j = (h + i) & m; if (j == 0u) continue; uint k = rc[j].key; if (k == key) return int(j); if (k == 0u && e < 0) e = int(j); }
  if (!create || e < 0) return -1; uint old = atomicCompSwap(rc[e].key, 0u, key); return old == 0u || old == key ? e : -1;
}
// ячейка точки попадания: отметить, что она нужна, и вернуть её номер (−1 — нет места)
int rcTouch(vec3 P, vec3 N, vec2 xi) {
  vec3 T = normalize(abs(N.y) < 0.99 ? cross(N, vec3(0, 1, 0)) : cross(N, vec3(1, 0, 0))), B = cross(N, T); vec2 j = (xi - 0.5) * rcSize(P);   // сдвиг на полъячейки вдоль поверхности: вместо квадратов — ровный переход
  int i = rcSlot(P + T * j.x + B * j.y, N, true); if (i < 0) return -1; uint fr = uint(uJitter.z);
  if (rc[i].seen != fr) { rc[i].seen = fr; rc[i].P = P; rc[i].nc = (rc[i].nc & 255u) | rcPackN(N); } return i;
}
bool rcReady(int i) { return i >= 0 && (rc[i].nc & 255u) > 1u; }
