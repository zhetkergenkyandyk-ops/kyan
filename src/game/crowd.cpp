#include "crowd.h"
#include "runtime.h"
#include <algorithm>
#include <cmath>

namespace crowd {
using game::Runtime;
static uint64_t mix(uint64_t x) { x ^= x >> 31; x *= 0x7fb5d329728ea185ull; x ^= x >> 27; x *= 0x81dadef4bc2dd44dull; return x ^ (x >> 33); }
Soul soulOf(uint64_t id, const Config& c) {
  const uint64_t h = mix(id * 0x9e3779b97f4a7c15ull + 1); auto u = [&](int k) { return (float)((h >> (k * 12)) & 4095) / 4095.f; }; const float v = c.variety;
  return {c.reaction * v * u(0) * 2, 1 + (u(1) - .5f) * .3f * v, (u(2) - .5f) * v, u(3) * TAU, u(4)};
}
uint64_t keyOf(vec3 p) { return mix(((uint64_t)(uint32_t)(int)std::floor(p.x / 2) << 32 | (uint32_t)(int)std::floor(p.z / 2)) + 77); }

// ---------------- карта проходимости: клетки проверяются по мере надобности и живут fresh секунд ----------------
static const float H = 3;   // этажи по 3 м
static Cell& cellRef(State& S, int x, int z, float y) {
  const int l = (int)std::floor((y + .5f) / H); const uint64_t k = mix((uint64_t)(uint32_t)(x >> 5) << 32 | (uint32_t)(z >> 5)) ^ (uint64_t)(uint32_t)l * 0x9e3779b97f4a7c15ull;
  if (S.near.empty()) S.near.resize(1024); State::Near& q = S.near[k & 1023]; if (q.k != k || !q.c) { auto& c = S.chunks[k]; if (!c) c = std::make_unique<Chunk>(); q = {k, c.get()}; }
  return q.c->c[(z & 31) * 32 + (x & 31)];
}
static const Cell* probe(Runtime& R, int x, int z, float y) {   // nullptr — ещё не известно, а бюджет лучей кончился
  State& S = R.crowd; Cell& c = cellRef(S, x, z, y); const float age = (float)S.now - c.at; if (age < R.cfg.crowd.fresh * (1 + ((x * 7 + z * 13) & 15) * .06f)) return &c;
  if (S.probesLeft <= 0) return age < 1e6f ? &c : nullptr; S.probesLeft--; S.rays++;   // устаревшая лучше, чем никакой
  const float s = R.cfg.crowd.cell; const vec3 p{(x + .5f) * s, y, (z + .5f) * s}; phys::Hit h; c.at = (float)S.now; c.ok = c.low = false; c.y = y - 100; R.world.ghosts = true;   // персонажи карте не мешают: они уйдут
  if (R.world.raycast(p + vec3(0, 1.3f, 0), p - vec3(0, 3.2f, 0), h)) { c.y = h.pos.y; mat4 M; M.m[12] = p.x; M.m[13] = c.y + .85f; M.m[14] = p.z;
    c.ok = R.world.overlapBox(M, vec3(s * .5f, .6f, s * .5f)).empty(); if (!c.ok) { M.m[13] = c.y + 1.15f; c.low = R.world.overlapBox(M, vec3(s * .5f, .3f, s * .5f)).empty(); } }
  R.world.ghosts = false; return &c;
}
bool open(Runtime& R, vec3 feet, vec3 dir, float dist) {
  if (!R.cfg.crowd.on) return false; const float s = R.cfg.crowd.cell; float y = feet.y; int px = 1 << 30, pz = 0;
  for (float t = 0; t <= dist + s * .5f; t += s * .7f) { const vec3 p = feet + dir * t; const int x = (int)std::floor(p.x / s), z = (int)std::floor(p.z / s); if (x == px && z == pz) continue; px = x; pz = z;
    const Cell* c = probe(R, x, z, y); if (!c || !c->ok || std::fabs(c->y - y) > .4f) return false; y = c->y; }
  return true;
}
void slide(Runtime& R, vec3 feet, vec3& walk) {
  const float s = R.cfg.crowd.cell; const int x = (int)std::floor(feet.x / s), z = (int)std::floor(feet.z / s); const vec3 p = feet + walk * .1f; const int a = (int)std::floor(p.x / s), b = (int)std::floor(p.z / s); if (a == x && b == z) return;
  auto ok = [&](int i, int k) { const Cell* c = probe(R, i, k, feet.y); return !c || (c->ok && c->y - feet.y < .45f); }; if (ok(a, b) || !ok(x, z)) return;   // уже в занятой клетке — пусть выходит
  const float L = length(walk); if (a != x && b != z && ok(a, z)) { walk.z = 0; return; } if (a != x && b != z && ok(x, b)) { walk.x = 0; return; }
  const bool ax = a != x; const float t = ax ? feet.z / s - z : feet.x / s - x; const int q = t > .5f ? 1 : -1;   // упёрся в угол — соскальзывает в ту сторону, где свободно
  for (int k : {q, -q}) if (ax ? ok(x, z + k) && ok(a, z + k) : ok(x + k, z) && ok(x + k, b)) { walk = ax ? vec3(0, 0, k * L) : vec3(k * L, 0, 0); return; } walk = {};
}
bool flat(Runtime& R, vec3 p, float& y) {
  if (!R.cfg.crowd.on) return false; const float s = R.cfg.crowd.cell, fx = p.x / s - .5f, fz = p.z / s - .5f; const int x = (int)std::floor(fx), z = (int)std::floor(fz); float lo = 1e9f, hi = -1e9f;
  for (int i = 0; i < 4; i++) { const Cell* c = probe(R, x + (i & 1), z + (i >> 1), p.y); if (!c || !c->ok) return false; lo = std::min(lo, c->y); hi = std::max(hi, c->y); } y = lo; return hi - lo < .004f;
}
// ---------------- поле путей: волна от цели (Дейкстра на корзинах), кусками по steps клеток за шаг ----------------
static const int DX[8] = {1, 0, -1, 0, 1, -1, -1, 1}, DZ[8] = {0, 1, 0, -1, 1, 1, -1, -1};
static void start(Runtime& R, Field& f) {
  const Config& c = R.cfg.crowd; const float s = c.cell; Grid& g = f.back; const int r = std::min((int)(std::min(c.reach, std::max(f.want * 1.3f, f.need) + 6) / s), 400); g.w = 2 * r + 1; g.target = f.goal; g.ox = (int)std::floor(f.goal.x / s) - r; g.oz = (int)std::floor(f.goal.z / s) - r;
  const size_t n = (size_t)g.w * g.w; g.d.assign(n, 1e9f); g.y.resize(n); g.next.assign(n, 8); g.flag.assign(n, 0); f.q.assign(64, {}); f.level = 0; f.building = true;
  const int c0 = r * g.w + r; const Cell* fl = probe(R, g.ox + r, g.oz + r, f.goal.y); g.d[c0] = 0; g.y[c0] = fl && fl->y > f.goal.y - 5 ? fl->y : f.goal.y; f.q[0].push_back(c0);
}
static void grow(Runtime& R, Field& f, int& budget) {
  const Config& c = R.cfg.crowd; const float s = c.cell; Grid& g = f.back; int idle = 0;
  while (budget > 0 && idle < 64) {
    auto& Q = f.q[f.level & 63]; if (Q.empty()) { f.level++; idle++; continue; } idle = 0; const int i = Q.back(); Q.pop_back(); if (g.flag[i] & 1 || (size_t)(g.d[i] * 4) < f.level) continue;
    const int x = i % g.w, z = i / g.w; const float y = g.y[i]; const Cell* n[8]; float cy[8]; bool jam = false;
    for (int k = 0; k < 8; k++) { const int a = x + DX[k], b = z + DZ[k]; n[k] = nullptr; if (a < 0 || b < 0 || a >= g.w || b >= g.w) continue; if (!(n[k] = probe(R, g.ox + a, g.oz + b, y))) { jam = true; break; } cy[k] = n[k]->y; }
    if (jam) { Q.push_back(i); budget = 0; return; }   // клетки ещё не проверены — продолжим на следующем шаге
    g.flag[i] |= 1; budget--; g.cost = g.d[i]; int walls = 0; for (int k = 0; k < 4; k++) walls += !n[k] || !n[k]->ok;
    for (int k = 0; k < 8; k++) { if (!n[k] || (!n[k]->ok && !n[k]->low)) continue; if (k > 3) { const Cell *a = n[k - 4], *b = n[(k - 3) & 3]; if (!a || !b || !a->ok || !b->ok) continue; }   // по диагонали — только если не задеть угол
      const int j = i + DX[k] + DZ[k] * g.w; if (g.flag[j] & 1) continue; const float up = y - cy[k]; bool hop = !n[k]->ok; if (up > .4f) { if (up > f.jump) continue; hop = true; } else if (up < -3) continue; if (hop && f.jump < .5f) continue;
      const float d = g.d[i] + (k > 3 ? 1.414f : 1.f) + (hop ? 5.f : 0.f) + walls * .35f; if (d < g.d[j]) { g.d[j] = d; g.y[j] = cy[k]; g.next[j] = (uint8_t)(k ^ (k > 3 ? 2 : 0)); if (k < 4) g.next[j] = (uint8_t)((k + 2) & 3); g.flag[j] = hop ? 2 : 0; f.q[(size_t)(d * 4) & 63].push_back(j); } }
  }
  if (budget > 0) { std::swap(f.front, f.back); f.ready = true; f.building = false; f.builtAt = R.crowd.now; R.crowd.thoughts++; }
}
void begin(Runtime& R, float h) {
  State& S = R.crowd; const Config& c = R.cfg.crowd; S.now += h; S.probesLeft = c.probes; if (!c.on) return;
  if (S.now - S.statAt >= 1) { S.perSecond = (float)(S.thoughts / (S.now - S.statAt)); S.thoughts = S.rays = 0; S.statAt = S.now; }
  int budget = c.steps;
  for (auto it = S.fields.begin(); it != S.fields.end();) { Field& f = it->second; const double win = std::max(.4, c.think * 2.0);
    if (S.now - f.countAt >= win) { f.members = (int)std::lround(f.asked * std::max(c.think, h) / win); f.want = f.need; f.asked = 0; f.need = 0; f.countAt = S.now; }   // каждый спрашивает раз в think секунд — считаем за окно
    if (S.now - f.usedAt > 5) { it = S.fields.erase(it); continue; }
    const float moved = length(f.goal - (f.building ? f.back : f.front).target); if (!f.building && (!f.ready || (S.now - f.builtAt > c.every && (moved > c.cell || S.now - f.builtAt > c.fresh)))) start(R, f);
    if (f.building && budget > 0) grow(R, f, budget); ++it; }
  if (S.chunks.size() > 4096) S.chunks.clear(), S.near.clear();
}
int steer(Runtime& R, uint64_t key, vec3 target, vec3 feet, float jump, bool alone, vec3& dir, bool& hop) {
  State& S = R.crowd; const Config& c = R.cfg.crowd; hop = false; if (!c.on) return 0; const float s = c.cell; const int jb = jump >= 1 ? 2 : jump >= .5f ? 1 : 0;
  Field& f = S.fields[key * 4 + jb]; f.asked++; f.goal = target; f.jump = jb == 2 ? 1.f : jb == 1 ? .5f : 0; vec3 to = target - feet; to.y = 0; f.need = std::max(f.need, length(to));
  f.want = std::max(f.want, f.need); if (alone || std::max(f.members, f.asked) >= c.minGroup) f.usedAt = S.now; if (!f.ready) return 0;
  const Grid& g = f.front; int i = g.at(feet, s); if (i < 0) return 0;
  if (!(g.flag[i] & 1) || std::fabs(g.y[i] - feet.y) > 1.5f) {   // стоит в «занятой» клетке (вплотную к стене) — ближайшая хорошая
    int best = -1; float bd = 1e9f; const int x = i % g.w, z = i / g.w; for (int b = -2; b <= 2; b++) for (int a = -2; a <= 2; a++) { const int X = x + a, Z = z + b; if (X < 0 || Z < 0 || X >= g.w || Z >= g.w) continue; const int j = Z * g.w + X; if (!(g.flag[j] & 1) || std::fabs(g.y[j] - feet.y) > 1.5f) continue;
        const float d = (float)(a * a + b * b) + g.d[j] * .02f; if (d < bd) bd = d, best = j; } if (best < 0) return 0; i = best; }
  auto centre = [&](int j) { return vec3((g.ox + j % g.w + .5f) * s, g.y[j], (g.oz + j / g.w + .5f) * s); };
  auto clear = [&](vec3 a, vec3 b) { vec3 d = b - a; d.y = 0; const float L = length(d); const int k = std::max(1, (int)std::ceil(L / (s * .25f))); float y = a.y; for (int q = 1; q <= k; q++) { const int j = g.at(a + d * ((float)q / k), s); if (j < 0 || (g.flag[j] & 3) != 1 || std::fabs(g.y[j] - y) > .4f) return false; y = g.y[j]; } return true; };
  // самая дальняя точка пути, до которой видно по прямой: идёт ровно, а не ступеньками по клеткам
  int path[33], n = 0, j = i; path[n++] = i; while (n < 33 && g.next[j] < 8) { hop |= n <= 2 && (g.flag[j] & 2); j += DX[g.next[j]] + DZ[g.next[j]] * g.w; path[n++] = j; }
  vec3 aim = centre(path[std::min(n - 1, 1)]); if (length(to) < 12 && clear(feet, target)) aim = target; else for (int k = n - 1; k > 1; k = k * 2 / 3) if (clear(feet, centre(path[k]))) { aim = centre(path[k]); break; }
  vec3 d = aim - feet; d.y = 0; const float L = length(d); if (L < 1e-3f) return 0; dir = d / L; return 1;
}
std::vector<vec3> reach(Runtime& R, vec3 from, float radius) {
  std::vector<vec3> out; State& S = R.crowd; const float s = R.cfg.crowd.cell; const int r = (int)(radius / s), w = 2 * r + 1, ox = (int)std::floor(from.x / s) - r, oz = (int)std::floor(from.z / s) - r, step = std::max(1, (int)(2 / s)); std::vector<uint8_t> was((size_t)w * w); std::vector<std::pair<int, float>> q = {{r * w + r, from.y}}; was[q[0].first] = 1; const int keep = S.probesLeft; S.probesLeft = 1 << 30;
  for (size_t h = 0; h < q.size(); h++) { const int i = q[h].first, x = i % w, z = i / w; const float y = q[h].second; if (x % step == 0 && z % step == 0) out.push_back({(ox + x + .5f) * s, y, (oz + z + .5f) * s});
    for (int k = 0; k < 4; k++) { const int a = x + DX[k], b = z + DZ[k]; if (a < 0 || b < 0 || a >= w || b >= w || was[b * w + a]) continue; const Cell* c = probe(R, ox + a, oz + b, y); if (!c || !c->ok || std::fabs(c->y - y) > .5f) continue; was[b * w + a] = 1; q.push_back({b * w + a, c->y}); } }
  S.probesLeft = keep; return out;
}
// ---------------- личное пространство ----------------
static void hash(Runtime& R) {
  State& S = R.crowd; if (S.hashedAt == R.physFrames) return; S.hashedAt = R.physFrames; S.bodies.clear(); S.heads.assign(4096, -1);
  for (const beh::Unit& u : R.beh.units) if (u.n && !u.doze && u.kind == beh::CHARACTER && u.n->inTree && !u.n->freed) { const vec3 p = u.n->globalRef().pos(); const size_t h = mix((uint64_t)(uint32_t)(int)std::floor(p.x) << 32 | (uint32_t)(int)std::floor(p.z)) & 4095; S.bodies.push_back({p, u.id, S.heads[h], u.s->arrived}); S.heads[h] = (int)S.bodies.size() - 1; }
  S.agents = (int)S.bodies.size();
}
vec3 push(Runtime& R, const Node* n, vec3 feet, vec3 dir, bool& queue) {
  queue = false; const Config& c = R.cfg.crowd; if (!c.on || !c.push) return {}; hash(R); State& S = R.crowd; vec3 out; const float r = std::min(c.space, 1.f);
  const int x = (int)std::floor(feet.x), z = (int)std::floor(feet.z);
  for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) for (int i = S.heads[mix((uint64_t)(uint32_t)(x + a) << 32 | (uint32_t)(z + b)) & 4095]; i >= 0; i = S.bodies[i].next) { const Body& o = S.bodies[i]; if (o.id == n->id) continue;
    vec3 d = feet - o.p; if (std::fabs(d.y) > 1.5f) continue; d.y = 0; float l = length(d); if (l < 1e-3f) { const float w = (float)(n->id % 628) * .01f; d = {std::cos(w), 0, std::sin(w)}; l = 1e-3f; } else d = d / l;
    if (l < r) out = out + d * (1 - l / r); if (o.still && l < r * 1.6f && dot(d, dir) < -.6f) queue = true; }
  const float l = length(out); return l > 1 ? out / l : out;
}
}
