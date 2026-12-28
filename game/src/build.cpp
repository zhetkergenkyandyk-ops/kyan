#include "build.h"
#include "build_extra.h"
#include "arch.h"
#include "gfx/res.h"
#include <algorithm>
#include <map>
#include <set>
#include <sstream>

const ModuleDef& moduleDef(int t) {
  static const ModuleDef d[MD_BASE_COUNT] = {
    {"Платформа", "пол на сваях: основание для всего остального", {{R_IRON, 2}, {0, 0}, {0, 0}}, 0},
    {"Жилой отсек", "воздух, тепло и защита от зверей", {{R_IRON, 4}, {R_SILICON, 2}, {0, 0}}, -.35f},
    {"Ограда", "стена на краю клетки: зверь не пройдёт", {{R_IRON, 1}, {0, 0}, {0, 0}}, 0},
    {"Солнечная панель", "даёт энергию базе днём", {{R_SILICON, 2}, {R_COPPER, 1}, {0, 0}}, 1.4f},
    {"Кислородная станция", "заправляет скафандр и баки корабля рядом", {{R_IRON, 2}, {R_COPPER, 2}, {0, 0}}, -.6f},
    {"Водосборник", "копит воду из воздуха — сырой климат быстрее", {{R_IRON, 1}, {R_CARBON, 2}, {0, 0}}, -.3f},
    {"Теплица", "растит зелень; E — поесть", {{R_IRON, 2}, {R_SILICON, 2}, {R_CARBON, 2}}, -.4f},
    {"Прожектор", "свет ночью; хищники держатся подальше", {{R_COPPER, 1}, {R_SILICON, 1}, {0, 0}}, -.2f},
    {"Костёр", "тепло, свет, жареное мясо; звери боятся огня", {{R_WOOD, 4}, {0, 0}, {0, 0}}, 0},
    {"Лежанка", "E — поспать до утра: здоровье и силы", {{R_WOOD, 3}, {R_FIBER, 4}, {0, 0}}, 0},
    {"Грядка", "сама растит плоды; E — собрать урожай", {{R_WOOD, 2}, {R_BERRY, 2}, {0, 0}}, 0},
    {"Хижина", "деревянный дом: тепло и защита от зверей без энергии", {{R_WOOD, 12}, {R_FIBER, 6}, {0, 0}}, 0},
    {"Частокол", "деревянная стена на краю клетки", {{R_WOOD, 2}, {0, 0}, {0, 0}}, 0},
    {"Колья", "острая стена: хищник, что лезет, ранит себя", {{R_WOOD, 3}, {R_BONE, 2}, {0, 0}}, 0},
    {"Колодец", "копит воду без энергии; E — набрать", {{R_WOOD, 6}, {R_FIBER, 2}, {0, 0}}, 0},
    {"Костяной тотем", "хищники обходят это место", {{R_BONE, 6}, {R_HIDE, 2}, {R_WOOD, 2}}, 0},
  };
  if (t < MD_BASE_COUNT) return d[std::max(t, 0)];
  // у добавленных описание собирается из того, что они делают
  static std::vector<ModuleDef> more; static std::vector<std::string> text;
  if (more.empty()) {
    for (int i = 0; i < MD_EXTRA; i++) {
      const BuildExtra& e = buildExtra(i); char b[160]; std::string s;
      switch (e.fn) {
        case FN_MAKE: snprintf(b, sizeof b, "сам добывает: %s, %.1f в минуту; E — забрать", resName(e.arg), e.value); s = b; break;
        case FN_WATER: snprintf(b, sizeof b, "копит воду: %.1f порции в минуту; E — набрать", e.value); s = b; break;
        case FN_AMMO: { static const char* n[] = {"гвозди", "картечь", "сигнальные огни", "аптечки"}; snprintf(b, sizeof b, "делает %s: %.1f в минуту; E — забрать", n[e.arg], e.value); s = b; } break;
        case FN_SOLAR: s = "даёт энергию днём"; break;
        case FN_WIND: s = "даёт энергию от ветра, и ночью тоже"; break;
        case FN_STEADY: s = "даёт энергию всегда"; break;
        case FN_BATTERY: snprintf(b, sizeof b, "запас энергии базы +%.0f", e.value); s = b; break;
        case FN_LIGHT: s = "свет ночью; хищники держатся подальше"; break;
        case FN_WARD: s = "хищники обходят это место"; break;
        case FN_THORN: s = "ранит хищника, что лезет через край"; break;
        case FN_TURRET: snprintf(b, sizeof b, "сама стреляет по хищникам рядом, урон %.0f", e.value); s = b; break;
        case FN_HEAL: snprintf(b, sizeof b, "E — лечиться: +%.0f здоровья", e.value); s = b; break;
        case FN_REST: s = "E — поспать до утра"; break;
        case FN_COOK: s = "E — приготовить и съесть мясо"; break;
        case FN_O2: s = "заправляет кислородом скафандр и корабль рядом"; break;
        case FN_REPAIR: s = "чинит корпус корабля, если стоит рядом с ним"; break;
        case FN_FUEL: s = "гонит топливо кораблю, если стоит рядом с ним"; break;
        case FN_COMFORT: s = "рядом быстрее возвращаются силы и здоровье"; break;
        case FN_HEAT: s = "греет всех вокруг"; break;
        case FN_COOL: s = "охлаждает всех вокруг"; break;
        default: s = e.look == LK_FLATROOF ? "крыша, по которой можно ходить" : e.shape == SH_ROOF ? "целься в стену: ляжет сверху; соседние сходятся в один конёк" : !e.parts.empty() && e.parts.back().kind == 'd' ? "E — открыть и закрыть" : e.shape == SH_FLOOR ? "пол: на него можно ставить другое" : e.shape == SH_EDGE ? "стена: закрытый со всех сторон дом под крышей греет и прячет" : "для уюта и вида";
      }
      text.push_back(s);
    }
    for (int i = 0; i < MD_EXTRA; i++) { const BuildExtra& e = buildExtra(i); more.push_back({e.name, text[(size_t)i].c_str(), {e.need[0], e.need[1], e.need[2]}, e.power}); }
  }
  return more[(size_t)clampi(t - MD_BASE_COUNT, 0, MD_EXTRA - 1)];
}
bool hangModule(int t) { const BuildExtra* e = extraOf(t); return e && e->shape == SH_HANG; }
bool roofModule(int t) { const BuildExtra* e = extraOf(t); return e && e->shape == SH_ROOF; }
static bool openModule(int t) { const BuildExtra* e = extraOf(t); return e && e->shape == SH_OPEN; }
// размер на полу невелик — можно ставить не только в середину клетки
bool looseModule(int t) {
  static std::vector<char> v; if (v.empty()) for (int i = 0; i < MD_EXTRA; i++) {
    const BuildExtra& e = buildExtra(i); float x = 0, z = 0; for (const PartDef& q : e.parts) { x = std::max(x, std::fabs(q.at.x) + q.size.x * .5f); z = std::max(z, std::fabs(q.at.z) + q.size.z * .5f); }
    v.push_back((e.shape == SH_SOLID && std::min(x, z) < 1.05f && std::max(x, z) < 1.45f && e.fn != FN_WIND) || e.shape == SH_OPEN); }
  return t >= MD_BASE_COUNT ? v[(size_t)(t - MD_BASE_COUNT)] != 0 : t == MD_BED || t == MD_CAMPFIRE || t == MD_O2GEN || t == MD_WATER || t == MD_LIGHT || t == MD_TOTEM || t == MD_WELL;
}
bool edgeModule(int t) { const BuildExtra* e = extraOf(t); return e ? e->shape == SH_EDGE || e->shape == SH_HANG : t == MD_WALL || t == MD_FENCE || t == MD_SPIKES; }
bool floorModule(int t) { const BuildExtra* e = extraOf(t); return e ? e->shape == SH_FLOOR : t == MD_FOUNDATION; }

float Base::capacity() const {
  float c = 60; for (const Piece& p : pieces) { if (p.type == MD_ROOM) c += 60; float v; if (moduleFn(p.type, nullptr, &v) == FN_BATTERY) c += v; }
  return c;
}

bool Builder::isRoom(const Base& b, int gx, int gy, int gz) const {
  for (const Piece& p : b.pieces) if (roomModule(p.type) && p.gx == gx && p.gy == gy && p.gz == gz) return true;
  return false;
}
bool Builder::has(const Base& b, const Piece& at, int type) const {
  for (const Piece& p : b.pieces) if (p.type == type && p.gx == at.gx && p.gy == at.gy && p.gz == at.gz) return true;
  return false;
}
int Builder::find(const Base& b, int gx, int gy, int gz) const {
  for (size_t i = 0; i < b.pieces.size(); i++) { const Piece& p = b.pieces[i]; if (!edgeModule(p.type) && !openModule(p.type) && p.gx == gx && p.gy == gy && p.gz == gz) return (int)i; }
  return -1;
}

// ---------------- формы для столкновений ----------------
static const int DIR[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};

static AABB box3(vec3 lo, vec3 hi) { AABB a; a.lo = lo; a.hi = hi; return a; }
// стенной участок стороны side отсека: lo/hi вдоль стены (u) и по высоте
static AABB sideBox(vec3 c, int side, float u0, float u1, float y0, float y1, float thick = .16f) {
  float d = Builder::CELL * .5f;
  float x = (float)DIR[side][0], z = (float)DIR[side][1];
  vec3 a = c + vec3(x * d, 0, z * d), t = {std::fabs(z), 0, std::fabs(x)}, n = {x, 0, z};
  vec3 p0 = a + t * u0 - n * thick + vec3(0, y0, 0), p1 = a + t * u1 + vec3(0, y1, 0);
  return box3({std::min(p0.x, p1.x), std::min(p0.y, p1.y), std::min(p0.z, p1.z)}, {std::max(p0.x, p1.x), std::max(p0.y, p1.y), std::max(p0.z, p1.z)});
}

// где кусок окажется в клетке с учётом поворота: у стен координаты — (вдоль края, высота, наружу)
static void partPlace(const BuildExtra& e, int rot, const PartDef& q, vec3& at, vec3& size) {
  size = q.size;
  if (e.shape == SH_EDGE || e.shape == SH_HANG) {
    float x = (float)DIR[rot & 3][0], z = (float)DIR[rot & 3][1];   // вдоль стены — (z, 0, −x), наружу — (x, 0, z)
    at = vec3(x * (1.9f + q.at.z) + z * q.at.x, q.at.y, z * (1.9f + q.at.z) - x * q.at.x);
    if (x != 0) std::swap(size.x, size.z);
    return;
  }
  at = q.at;
  for (int k = 0; k < (rot & 3); k++) { at = vec3(-at.z, at.y, at.x); std::swap(size.x, size.z); }
}

void Builder::boxes(const Base& b, const Piece& p, vec3 origin, std::vector<AABB>& out) const {
  vec3 c = cellPos(origin, p); float h = CELL * .5f;
  if (const BuildExtra* e = extraOf(p.type)) {
    if (e->shape == SH_OPEN) { out.push_back(box3(c + vec3(-.5f, 0, -.5f), c + vec3(.5f, .06f, .5f))); return; }
    for (const PartDef& q : e->parts) {
      if (q.kind == 'd' && p.stored > .5f) continue;   // дверь открыта
      vec3 at, size; partPlace(*e, p.rot, q, at, size); if (e->shape == SH_HANG && hangShift(b, p)) at += vec3(DIR[p.rot & 3][0] * .22f, 0, DIR[p.rot & 3][1] * .22f);
      out.push_back(box3(c + at - size * .5f, c + at + size * .5f));
    }
    return;
  }
  switch (p.type) {
    case MD_FOUNDATION: out.push_back(box3(c + vec3(-h, -.3f, -h), c + vec3(h, 0, h))); break;
    case MD_ROOM: case MD_HUT: {
      out.push_back(box3(c + vec3(-h, -.3f, -h), c + vec3(h, 0, h)));
      if (!isRoom(b, p.gx, p.gy + 1, p.gz)) out.push_back(box3(c + vec3(-h, FLOOR - .2f, -h), c + vec3(h, FLOOR - .02f, h)));
      for (int s = 0; s < 4; s++) {
        if (isRoom(b, p.gx + DIR[s][0], p.gy, p.gz + DIR[s][1])) continue;
        if (s == p.rot) {   // дверной проём
          out.push_back(sideBox(c, s, -h, -.85f, 0, FLOOR)); out.push_back(sideBox(c, s, .85f, h, 0, FLOOR)); out.push_back(sideBox(c, s, -.85f, .85f, 2.25f, FLOOR));
        } else out.push_back(sideBox(c, s, -h, h, 0, FLOOR));
      }
    } break;
    case MD_WALL: case MD_FENCE: case MD_SPIKES: out.push_back(sideBox(c, p.rot, -h, h, 0, 2.3f, .28f)); break;
    case MD_WELL: out.push_back(box3(c + vec3(-.8f, 0, -.8f), c + vec3(.8f, .9f, .8f))); break;
    case MD_TOTEM: out.push_back(box3(c + vec3(-.25f, 0, -.25f), c + vec3(.25f, 2.6f, .25f))); break;
    case MD_CAMPFIRE: out.push_back(box3(c + vec3(-.55f, 0, -.55f), c + vec3(.55f, .4f, .55f))); break;
    case MD_BED: out.push_back(box3(c + vec3(-.6f, 0, -1.1f), c + vec3(.6f, .42f, 1.1f))); break;
    case MD_PLOT: out.push_back(box3(c + vec3(-1.4f, 0, -1.1f), c + vec3(1.4f, .28f, 1.1f))); break;
    case MD_SOLAR: out.push_back(box3(c + vec3(-.18f, 0, -.18f), c + vec3(.18f, 1.2f, .18f))); break;
    case MD_O2GEN: out.push_back(box3(c + vec3(-.75f, 0, -.55f), c + vec3(.75f, 1.35f, .55f))); break;
    case MD_WATER: out.push_back(box3(c + vec3(-.55f, 0, -.55f), c + vec3(.55f, 1.3f, .55f))); break;
    case MD_GARDEN: out.push_back(box3(c + vec3(-1.3f, 0, -.9f), c + vec3(1.3f, .55f, .9f))); break;
    case MD_LIGHT: out.push_back(box3(c + vec3(-.12f, 0, -.12f), c + vec3(.12f, 3.1f, .12f))); break;
  }
}

float Builder::floorAt(int sx, int sy, int planet, vec3 p, vec3 shift) const {
  float best = -1e9f; std::vector<AABB> bx;
  for (const Base& b : bases) {
    if (!here(b, sx, sy, planet)) continue;
    vec3 o = origin(b, shift);
    for (const Piece& q : b.pieces) {
      vec3 c = cellPos(o, q); if (std::fabs(p.x - c.x) > CELL || std::fabs(p.z - c.z) > CELL) continue;
      bx.clear(); boxes(b, q, o, bx);
      for (const AABB& a : bx) if (p.x >= a.lo.x - .15f && p.x <= a.hi.x + .15f && p.z >= a.lo.z - .15f && p.z <= a.hi.z + .15f && a.hi.y <= p.y + .65f) best = std::max(best, a.hi.y);
    }
  }
  return best;
}

void Builder::collide(int sx, int sy, int planet, vec3& p, float r, float height, vec3 shift, vec3* vel) const {
  std::vector<AABB> bx;
  for (const Base& b : bases) {
    if (!here(b, sx, sy, planet)) continue;
    vec3 o = origin(b, shift);
    for (const Piece& q : b.pieces) {
      vec3 c = cellPos(o, q); if (std::fabs(p.x - c.x) > CELL || std::fabs(p.z - c.z) > CELL || std::fabs(p.y - c.y) > FLOOR + 2) continue;
      bx.clear(); boxes(b, q, o, bx);
      for (const AABB& a : bx) {
        if (p.y + height <= a.lo.y || p.y >= a.hi.y - .45f) continue;   // ниже макушки и выше щиколотки — мешает (низкое переступаем)
        float x0 = a.lo.x - r, x1 = a.hi.x + r, z0 = a.lo.z - r, z1 = a.hi.z + r;
        if (p.x <= x0 || p.x >= x1 || p.z <= z0 || p.z >= z1) continue;
        float l = p.x - x0, rt = x1 - p.x, d = p.z - z0, u = z1 - p.z, m = std::min(std::min(l, rt), std::min(d, u));
        float down = p.y + height - a.lo.y;
        if (down < m && down < .5f) { p.y = a.lo.y - height; if (vel) vel->y = std::min(vel->y, 0.f); continue; }   // потолок
        if (m == l) p.x = x0; else if (m == rt) p.x = x1; else if (m == d) p.z = z0; else p.z = z1;
        if (vel) { if (m == l || m == rt) vel->x = 0; else vel->z = 0; }
      }
    }
  }
}

bool Builder::doorAt(const Piece& p) const { const BuildExtra* e = extraOf(p.type); return e && !e->parts.empty() && e->parts.back().kind == 'd'; }
// стена от пола до потолка? 0 — нет, 1 — глухая (окно, закрытая дверь), 2 — с открытым проёмом
static int wallKind(const Piece& p) {
  if (p.type == MD_WALL || p.type == MD_FENCE || p.type == MD_SPIKES) return 0;
  const BuildExtra* e = extraOf(p.type); if (!e || e->shape != SH_EDGE || e->fn != FN_NONE) return 0;
  float top = 0, wide = 0; bool door = false, fill = false;
  for (const PartDef& q : e->parts) { top = std::max(top, q.at.y + q.size.y * .5f); if (q.kind == 'd') door = true; if (std::fabs(q.at.x) < .1f && q.at.y - q.size.y * .5f < .2f && q.size.x > 1.4f && q.size.y > .7f) fill = true; wide = std::max(wide, std::fabs(q.at.x) + q.size.x * .5f); }
  if (top < 2.55f || wide < 1.9f) return 0;
  return door ? (p.stored > .5f ? 2 : 1) : fill ? 1 : 2;
}
bool Builder::house(const Base& b, int gx, int gy, int gz, bool& closed) const {
  int lo[3] = {1 << 20, 1 << 20, 1 << 20}, hi[3] = {-(1 << 20), -(1 << 20), -(1 << 20)};
  for (const Piece& p : b.pieces) { int v[3] = {p.gx, p.gy, p.gz}; for (int i = 0; i < 3; i++) { lo[i] = std::min(lo[i], v[i]); hi[i] = std::max(hi[i], v[i]); } }
  closed = true; std::set<std::array<int, 3>> seen; std::vector<std::array<int, 3>> todo = {{gx, gy, gz}}; seen.insert(todo[0]);
  auto go = [&](int x, int y, int z) { if (seen.insert({x, y, z}).second) todo.push_back({x, y, z}); };
  while (!todo.empty()) {
    auto [x, y, z] = todo.back(); todo.pop_back();
    if (x < lo[0] || x > hi[0] || z < lo[2] || z > hi[2] || y > hi[1] || y < lo[1] || seen.size() > 160) return false;
    int wall[4] = {0, 0, 0, 0}; bool top = false, floor_ = false, room[4] = {false, false, false, false};
    for (const Piece& p : b.pieces) {
      if (p.gx == x && p.gz == z && !edgeModule(p.type)) { if (p.gy == y + 1 && (floorModule(p.type) || roofModule(p.type) || roomModule(p.type))) top = true; if (p.gy == y && floorModule(p.type)) floor_ = true; if (p.gy == y && roofModule(p.type)) top = true; if (p.gy == y - 1 && roomModule(p.type)) floor_ = true; }
      if (p.gy != y) continue;
      for (int s = 0; s < 4; s++) {
        int nx = x + DIR[s][0], nz = z + DIR[s][1];
        if (roomModule(p.type) && p.gx == nx && p.gz == nz) room[s] = true;
        if (edgeModule(p.type) && ((p.gx == x && p.gz == z && p.rot == s) || (p.gx == nx && p.gz == nz && p.rot == (s + 2) % 4))) if (int k = wallKind(p)) wall[s] = wall[s] ? std::min(wall[s], k) : k;
      }
    }
    for (int s = 0; s < 4; s++) { if (room[s]) continue; if (!wall[s]) { go(x + DIR[s][0], y, z + DIR[s][1]); } else if (wall[s] == 2) closed = false; }
    if (!top) go(x, y + 1, z);
    if (!floor_) { if (y > lo[1]) go(x, y - 1, z); else if (b.planet < 0) return false; else closed = false; }
  }
  return true;
}
// 0 — на своей стене, 1 — на соседской: сдвинуть к ней
int Builder::hangShift(const Base& b, const Piece& p) const {
  for (const Piece& q : b.pieces) if (edgeModule(q.type) && !hangModule(q.type) && q.gx == p.gx && q.gy == p.gy && q.gz == p.gz && q.rot == p.rot) return 0;
  return 1;
}
int Builder::openMask(const Base& b, const Piece& p) const {
  int m = 0;
  if (roomModule(p.type)) { for (int s = 0; s < 4; s++) if (isRoom(b, p.gx + DIR[s][0], p.gy, p.gz + DIR[s][1])) m |= 1 << s; if (isRoom(b, p.gx, p.gy + 1, p.gz)) m |= 16; return m; }
  const BuildExtra* e = extraOf(p.type); if (!e || (e->shape != SH_ROOF && e->look != LK_FLATROOF)) return 0;
  bool flat_ = e->look == LK_FLATROOF, shed = e->look == LK_SHED_SHINGLE || e->look == LK_SHED_SHEET || e->look == LK_SHED_TILE;
  auto turn = [&](int x, int z) { for (int k = 0; k < (p.rot & 3); k++) { int t = x; x = -z; z = t; } return std::array<int, 2>{x, z}; };
  std::array<int, 2> bk = turn(0, -1), fw = turn(0, 1), up = turn(1, 0);
  for (const Piece& q : b.pieces) {
    if (q.gy != p.gy) continue; int dx = q.gx - p.gx, dz = q.gz - p.gz; if (std::abs(dx) + std::abs(dz) != 1) continue;
    if (flat_) { if (floorModule(q.type) || roofModule(q.type) || roomModule(q.type)) for (int s = 0; s < 4; s++) if (DIR[s][0] == dx && DIR[s][1] == dz) m |= 1 << s; continue; }
    if (q.type != p.type) continue;
    bool same = shed ? q.rot == p.rot : (q.rot & 1) == (p.rot & 1);
    if (same && dx == bk[0] && dz == bk[1]) m |= 1; if (same && dx == fw[0] && dz == fw[1]) m |= 2;
    if (shed && (q.rot & 3) == ((p.rot + 2) & 3) && dx == up[0] && dz == up[1]) m |= 4;
  }
  if (!shed && !flat_ && (p.rot & 2)) m = ((m & 1) << 1) | ((m & 2) >> 1), m = ((m & 1) << 1) | ((m & 2) >> 1);
  return m;
}

int Builder::inside(int sx, int sy, int planet, vec3 eye, vec3 shift) const {
  inHut = sealedHouse = false;
  for (size_t i = 0; i < bases.size(); i++) {
    const Base& b = bases[i]; if (!here(b, sx, sy, planet)) continue;
    vec3 o = origin(b, shift);
    for (const Piece& q : b.pieces) if (roomModule(q.type)) {
      vec3 d = eye - cellPos(o, q); if (std::fabs(d.x) < CELL * .5f && std::fabs(d.z) < CELL * .5f && d.y > -.1f && d.y < FLOOR) { inHut = q.type == MD_HUT; return (int)i; }
    }
    vec3 d = eye - o; int x = (int)std::lround(d.x / CELL), y = (int)std::floor((d.y + .2f) / FLOOR), z = (int)std::lround(d.z / CELL); bool closed = false;
    if (house(b, x, y, z, closed)) {
      sealedHouse = closed; inHut = true;
      if (closed && b.powered) for (const Piece& q : b.pieces) if (q.type == MD_O2GEN || moduleFn(q.type) == FN_O2) { inHut = false; break; }   // свой воздух, как в отсеке
      return (int)i;
    }
  }
  return -1;
}

float Builder::nearestDist(int sx, int sy, int planet, vec3 p, vec3 shift) const {
  float best = 1e9f;
  for (const Base& b : bases) { if (!here(b, sx, sy, planet)) continue; vec3 o = origin(b, shift); for (const Piece& q : b.pieces) best = std::min(best, length(cellPos(o, q) + vec3(0, 1, 0) - p)); }
  return best;
}

// луч против ящика; t — расстояние до входа, n — нормаль грани
static bool rayBox(vec3 o, vec3 d, const AABB& a, float& t, vec3& n) {
  float t0 = 0, t1 = 1e9f; vec3 nn{0, 1, 0};
  for (int k = 0; k < 3; k++) {
    if (std::fabs(d[k]) < 1e-6f) { if (o[k] < a.lo[k] || o[k] > a.hi[k]) return false; continue; }
    float u = (a.lo[k] - o[k]) / d[k], v = (a.hi[k] - o[k]) / d[k]; float sign = -1;
    if (u > v) { std::swap(u, v); sign = 1; }
    if (u > t0) { t0 = u; nn = vec3(0); nn[k] = sign; }
    t1 = std::min(t1, v); if (t0 > t1) return false;
  }
  t = t0; n = nn; return true;
}

bool Builder::pick(int sx, int sy, int planet, vec3 eye, vec3 look, float reach, vec3 shift, int& base, int& piece, vec3* normal, float* dist) const {
  float best = reach; bool got = false; std::vector<AABB> bx;
  for (size_t i = 0; i < bases.size(); i++) {
    const Base& b = bases[i]; if (!here(b, sx, sy, planet)) continue;
    vec3 o = origin(b, shift);
    for (size_t k = 0; k < b.pieces.size(); k++) {
      const Piece& q = b.pieces[k]; vec3 c = cellPos(o, q);
      if (length(c - eye) > reach + CELL * 2) continue;
      bx.clear(); boxes(b, q, o, bx);
      for (const AABB& a : bx) { float t; vec3 n; if (rayBox(eye, look, a, t, n) && t < best && t > .05f) { best = t; base = (int)i; piece = (int)k; got = true; if (normal) *normal = n; if (dist) *dist = t; } }
    }
  }
  return got;
}

Spot Builder::aim(const Query& q) const {
  Spot s; s.p.type = q.type; s.p.rot = q.rot; bool loose = looseModule(q.type), roof = roofModule(q.type) || (extraOf(q.type) && extraOf(q.type)->look == LK_FLATROOF);
  bool space = q.ground == nullptr;
  // 1) смотрим на уже построенное — модуль пристыковывается к грани
  int bi = -1, pi = -1; vec3 n, spotAt; float t = 0; bool onFloor = false; bool hit = pick(q.sx, q.sy, q.planet, q.eye, q.look, 9, q.spaceShift, bi, pi, &n, &t);
  vec3 point = q.eye + q.look * (space ? 6.5f : 7.f);
  if (!hit && !space) {   // луч по земле
    for (float d = 1; d < 9; d += .25f) { vec3 c = q.eye + q.look * d; float g = q.ground(q.ctx, c.x, c.z); if (c.y <= g) { point = c; t = d; break; } }
  }
  // 2) в какой базе
  if (hit) { s.base = bi; }
  else {
    float best = REACH_NEW;
    for (size_t i = 0; i < bases.size(); i++) {
      if (!here(bases[i], q.sx, q.sy, q.planet)) continue;
      vec3 o = origin(bases[i], q.spaceShift);
      for (const Piece& p : bases[i].pieces) { float d = length(cellPos(o, p) - point); if (d < best) { best = d; s.base = (int)i; } }
    }
    if (s.base >= 0 && best > CELL * 4) s.base = -1;
  }
  if (s.base < 0) {   // новая база
    s.fresh = true; s.p.gx = s.p.gy = s.p.gz = 0;
    if (space) { vec3 a = point - vec3(0, 1.5f, 0); s.anchor = a + q.spaceShift; }
    else {
      float top = -1e9f; for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++) top = std::max(top, q.ground(q.ctx, point.x + i * 1.8f, point.z + j * 1.8f));
      s.anchor = {point.x, std::max(top, q.liquid) + .12f, point.z};
    }
  } else {
    const Base& b = bases[(size_t)s.base]; s.anchor = b.anchor; vec3 o = origin(b, q.spaceShift);
    if (hit) {
      const Piece& at = b.pieces[(size_t)pi]; vec3 hp = q.eye + q.look * t;
      s.p.gx = at.gx; s.p.gy = at.gy; s.p.gz = at.gz;
      if (edgeModule(q.type)) {   // стена — на ту сторону клетки, куда смотрим
        vec3 d = hp - cellPos(o, at); s.p.gx = at.gx; s.p.gz = at.gz;
        if (std::fabs(d.x) > std::fabs(d.z)) s.p.rot = d.x > 0 ? 0 : 2; else s.p.rot = d.z > 0 ? 1 : 3;
        s.p.gy = at.gy;
        if (edgeModule(at.type)) {
          s.p.rot = at.rot;
          if (hangModule(q.type)) { if (dot(vec3((float)DIR[at.rot][0], 0, (float)DIR[at.rot][1]), n) > .5f) { s.p.gx += DIR[at.rot][0]; s.p.gz += DIR[at.rot][1]; s.p.rot = (at.rot + 2) % 4; } }   // снаружи — на внешнюю сторону
          else if (hp.y - cellPos(o, at).y > 1.9f) s.p.gy++;   // целимся в верх стены — следующий этаж
          else {   // в низ стены: продолжить её вбок
            vec3 al{(float)std::abs(DIR[at.rot][1]), 0, (float)std::abs(DIR[at.rot][0])}; float e = dot(d, al); s.p.gx += (int)al.x * (e > 0 ? 1 : -1); s.p.gz += (int)al.z * (e > 0 ? 1 : -1);
          }
        }
      } else if (roof && !roofModule(at.type) && !(floorModule(at.type) && std::fabs(n.y) < .5f)) s.p.gy = at.gy + 1;   // крыша — сверху
      else if (roof && roofModule(at.type)) {   // продолжить крышу в сторону взгляда
        vec3 d = hp - cellPos(o, at); if (std::fabs(d.x) > std::fabs(d.z)) s.p.gx += d.x > 0 ? 1 : -1; else s.p.gz += d.z > 0 ? 1 : -1;
      } else if (loose && n.y > .5f && !roofModule(at.type)) { onFloor = true; spotAt = hp; if (!floorModule(at.type) && !roomModule(at.type)) { onFloor = false; s.p.gy = at.gy; s.ok = false; } }
      else if (edgeModule(at.type)) {   // в стену: пол — следующий этаж, прочее — к этой стене изнутри
        if (floorModule(q.type) && hp.y - cellPos(o, at).y > 1.5f) s.p.gy++;
        else if (dot(vec3((float)DIR[at.rot][0], 0, (float)DIR[at.rot][1]), n) > .5f) { s.p.gx += DIR[at.rot][0]; s.p.gz += DIR[at.rot][1]; }
        if (loose) { onFloor = true; spotAt = hp + n * .9f; }
      } else if (std::fabs(n.y) > .5f) {
        if (n.y > 0 && floorModule(at.type) && !floorModule(q.type)) s.p.gy = at.gy;   // устройства и отсеки — на платформу
        else s.p.gy = at.gy + (n.y > 0 ? 1 : -1);
      } else { s.p.gx += (int)std::round(n.x); s.p.gz += (int)std::round(n.z); }
      if (loose && !onFloor && n.y <= .5f && !edgeModule(at.type) && !floorModule(at.type)) { onFloor = true; s.p.gx = at.gx; s.p.gz = at.gz; spotAt = hp + n * .8f; }   // вплотную к другой мебели
    } else {
      vec3 d = point - o; if (loose && !space) { onFloor = true; spotAt = point; }
      s.p.gx = (int)std::lround(d.x / CELL); s.p.gz = (int)std::lround(d.z / CELL); s.p.gy = space ? (int)std::lround((d.y - 1) / FLOOR) : std::max(0, (int)std::floor((d.y + .8f) / FLOOR));
    }
  }
  if (onFloor && !s.fresh) {   // мебель: своя точка внутри клетки, шаг четверть метра
    vec3 o = space ? s.anchor - q.spaceShift : s.anchor, d = spotAt - o; s.p.gx = (int)std::lround(d.x / CELL); s.p.gz = (int)std::lround(d.z / CELL); if (hit) s.p.gy = roomModule(bases[(size_t)bi].pieces[(size_t)pi].type) ? bases[(size_t)bi].pieces[(size_t)pi].gy : (int)std::floor((spotAt.y - o.y + .5f) / FLOOR);
    AABB a; Piece c = s.p; std::vector<AABB> bx; Base none; boxes(none, c, vec3(-c.gx * CELL, -c.gy * FLOOR, -c.gz * CELL), bx); for (const AABB& k : bx) { a.add(k.lo); a.add(k.hi); }
    float lx = std::max(0.f, 1.78f - std::max(-a.lo.x, a.hi.x)), lz = std::max(0.f, 1.78f - std::max(-a.lo.z, a.hi.z));
    s.p.ox = clampf(std::round((d.x - s.p.gx * CELL) * 4) * .25f, -lx, lx); s.p.oz = clampf(std::round((d.z - s.p.gz * CELL) * 4) * .25f, -lz, lz);
  }
  // 3) можно ли
  s.ok = true;
  vec3 o = space ? s.anchor - q.spaceShift : s.anchor; vec3 c = cellPos(o, s.p);
  if (!s.fresh) {
    const Base& b = bases[(size_t)s.base];
    int occ = -1; bool floored = false;
    auto cell = [&](const Piece& p) { return p.gx == s.p.gx && p.gy == s.p.gy && p.gz == s.p.gz; };
    for (size_t i = 0; i < b.pieces.size(); i++) if (cell(b.pieces[i]) && !edgeModule(b.pieces[i].type)) { occ = (int)i; if (floorModule(b.pieces[i].type)) floored = true; }
    if (edgeModule(q.type)) {
      for (const Piece& p : b.pieces) {
        if (edgeModule(p.type) && hangModule(p.type) == hangModule(q.type) && cell(p) && p.rot == s.p.rot) s.ok = false;
        if (!hangModule(q.type) && !hangModule(p.type) && edgeModule(p.type) && p.gy == s.p.gy && p.gx == s.p.gx + DIR[s.p.rot][0] && p.gz == s.p.gz + DIR[s.p.rot][1] && p.rot == (s.p.rot + 2) % 4) s.ok = false;   // стена уже есть с той стороны
        if (cell(p) && roomModule(p.type) && !hangModule(q.type)) s.ok = false;
      }
    } else if (loose) {   // мебели можно много: лишь бы не сквозь другое
      std::vector<AABB> mine, other; boxes(b, s.p, vec3(0), mine); bool deco = openModule(q.type);
      for (const Piece& p : b.pieces) {
        if (std::abs(p.gx - s.p.gx) > 1 || std::abs(p.gz - s.p.gz) > 1 || p.gy != s.p.gy || floorModule(p.type) || hangModule(p.type) || openModule(p.type) != deco) continue;
        if (roofModule(p.type)) { if (cell(p)) s.ok = false; continue; }
        if (doorAt(p) && p.gx == s.p.gx && p.gz == s.p.gz) {   // проход у двери держим свободным
          vec3 d = cellPos(vec3(0), s.p) - vec3(p.gx * CELL + DIR[p.rot][0] * 1.4f, s.p.gy * FLOOR, p.gz * CELL + DIR[p.rot][1] * 1.4f); if (std::fabs(d.x) < .7f && std::fabs(d.z) < .7f) s.ok = false; }
        if (deco && p.type != q.type) continue;
        other.clear(); boxes(b, p, vec3(0), other);
        for (const AABB& A : mine) for (const AABB& B : other) { bool in = true; for (int k = 0; k < 3; k++) if (std::min(A.hi[k], B.hi[k]) - std::max(A.lo[k], B.lo[k]) < (k == 1 ? .02f : .05f)) in = false; if (in && !(roomModule(p.type) && B.hi.y <= s.p.gy * FLOOR + .05f)) s.ok = false; }
      }
    } else for (const Piece& p : b.pieces) {
      if (!cell(p) || edgeModule(p.type) || openModule(p.type)) continue;
      if (floorModule(p.type) != floorModule(q.type)) { if (floorModule(p.type) && roofModule(q.type)) s.ok = false; continue; }
      s.ok = false;
    }
    if (!s.ok) s.why = "Здесь уже занято";
    // опора: модуль должен касаться базы
    bool touch = occ >= 0 || floored;
    if (edgeModule(q.type)) for (const Piece& p : b.pieces) if (p.gy <= s.p.gy && p.gy >= s.p.gy - 1 && std::abs(p.gx - s.p.gx) + std::abs(p.gz - s.p.gz) <= 1) touch = true;
    for (const Piece& p : b.pieces) if (std::abs(p.gx - s.p.gx) + std::abs(p.gy - s.p.gy) + std::abs(p.gz - s.p.gz) == 1) touch = true;
    if (!space && s.p.gy == 0) for (const Piece& p : b.pieces) if (std::abs(p.gx - s.p.gx) <= 2 && std::abs(p.gz - s.p.gz) <= 2) touch = true;
    if (s.ok && !touch) { s.ok = false; s.why = "Нет опоры: стройте вплотную"; }
  } else if (edgeModule(q.type)) { s.ok = false; s.why = "Стене нужно основание: начните с пола"; }
  if (s.ok && hit && !s.fresh) {
    const Base& b = bases[(size_t)s.base]; const Piece& at = b.pieces[(size_t)pi]; vec3 hp = q.eye + q.look * t;
    if (roomModule(at.type) && !edgeModule(q.type) && !loose && hp.y < cellPos(o, at).y + 1 && std::fabs(n.y) > .5f) { s.ok = false; s.why = "Внутри отсека не ставится: цельтесь в стену или крышу снаружи"; }
  }
  if (s.ok && !space && s.p.gy == 0) {
    float g = q.ground(q.ctx, c.x, c.z);
    if (g > c.y + .45f) { s.ok = false; s.why = "Земля слишком высоко"; }
    else if (c.y - g > 7) { s.ok = false; s.why = "Слишком высоко над землёй"; }
  }
  return s;
}

void Builder::place(const Spot& s, const Query& q) {
  int bi = s.base;
  if (s.fresh) { Base b; b.sx = q.sx; b.sy = q.sy; b.planet = q.planet; b.anchor = s.anchor; bases.push_back(b); bi = (int)bases.size() - 1; }
  bases[(size_t)bi].pieces.push_back(s.p); bases[(size_t)bi].pieces.back().born = 0;
  puffT = 2; puffAt = cellPos(vec3(0), s.p) + s.anchor + (edgeModule(s.p.type) ? vec3(DIR[s.p.rot][0] * 1.9f, .2f, DIR[s.p.rot][1] * 1.9f) : vec3(0, .2f, 0));
  puffWood = false; for (const Cost& c : moduleDef(s.p.type).need) if (c.n > 0 && (c.res == R_WOOD || c.res == R_FIBER)) puffWood = true;
}

void Builder::remove(int base, int piece) {
  Base& b = bases[(size_t)base]; b.pieces.erase(b.pieces.begin() + piece);
  if (b.pieces.empty()) bases.erase(bases.begin() + base);
}

// ---------------- жизнь базы ----------------
void Builder::tick(float dt, float sun, float humidity, int sx, int sy, int planet, float wind) {
  puffT = std::max(0.f, puffT - dt);
  for (Base& b : bases) {
    if (b.sx != sx || b.sy != sy) continue;
    for (Piece& p : b.pieces) { if (p.born < 1) p.born = std::min(1.f, p.born + dt * 1.9f); if (doorAt(p)) p.aim += clampf((p.stored > .5f ? 1.f : 0.f) - p.aim, -dt * 2.6f, dt * 2.6f); }
    bool live = b.planet == planet;
    b.gen = b.use = 0; bool rainwater = false;
    for (const Piece& p : b.pieces) {
      float pw = moduleDef(p.type).power;
      int fn = moduleFn(p.type);
      if (p.type == MD_SOLAR || fn == FN_SOLAR) b.gen += pw * sun; else if (fn == FN_WIND) b.gen += pw * clampf(.3f + wind * .12f, .3f, 1.6f); else if (pw < 0) b.use -= pw; else b.gen += pw;
      if (p.type == MD_WATER) rainwater = true;
    }
    b.charge = clampf(b.charge + (b.gen - b.use) * dt, 0, b.capacity());
    b.powered = b.charge > .5f || b.gen >= b.use;
    for (Piece& p : b.pieces) {
      float v; int fn = moduleFn(p.type, nullptr, &v);
      if ((fn == FN_MAKE || fn == FN_WATER || fn == FN_AMMO) && (b.powered || moduleDef(p.type).power >= 0)) p.stored = std::min(fn == FN_WATER ? 10.f : fn == FN_AMMO ? std::max(12.f, v * 10) : 30.f, p.stored + dt * v / 60);
      if (fn == FN_HEAL) p.stored = std::min(1.f, p.stored + dt / 90);
      if (p.type == MD_PLOT) p.stored = std::min(6.f, p.stored + dt / 120.f * (.6f + std::max(0.f, humidity)));
      if (p.type == MD_WELL) p.stored = std::min(8.f, p.stored + dt / 90.f * (.5f + std::max(0.f, humidity)));
      if (!b.powered) continue;
      if (p.type == MD_WATER && live) p.stored = std::min(4.f, p.stored + dt * std::max(0.f, humidity) / 90.f);
      if (p.type == MD_GARDEN) p.stored = std::min(4.f, p.stored + dt / 220.f * (rainwater ? 1.6f : 1.f));
    }
  }
}

// ---------------- сетки ----------------
struct Fire { vec3 at; float size, d; bool smoke; };
struct Set { std::vector<std::pair<int, std::unique_ptr<GpuMesh>>> v; };
struct Builder::Meshes {
  std::map<uint64_t, Set> sets;            // постройка целиком: вид, соседи, вариант, подробность
  std::unique_ptr<GpuMesh> airlock, leg, cube, flame, sprout, blade[2], barrel, ghostLine, ghostArrow;
  Set leafW, leafS; std::vector<Fire> fires; int lights = 0;
  rnd::Material mat[M_COUNT], ghostOk, ghostBad, field, off, lineMat;
  Particles fire[3], smoke[3], dust, chips;
  const assets::Model* barrelM = nullptr; const assets::Model* compressor = nullptr; const assets::Model* crate = nullptr;
};
static Set toSet(arch::Kit& k) { Set s; for (int i = 0; i < M_COUNT; i++) if (!k.d[i].i.empty()) { mg::finish(k.d[i]); s.v.emplace_back(i, upload(k.d[i])); } return s; }

void Builder::init() {
  if (m) return;
  m = std::make_unique<Meshes>(); Meshes& g = *m;
  auto up = [](MeshData d) { mg::finish(d); return upload(d); }; auto bx = [](vec3 at, vec3 s, float r = .01f) { MeshData d; mg::append(d, mg::roundBox(s, r, 1), translate(at)); return d; };
  for (int i = 0; i < M_COUNT; i++) g.mat[i] = arch::material(i);
  g.airlock = up(bx({0, 1.13f, CELL * .5f - .09f}, {1.68f, 2.24f, .01f}, .002f)); g.cube = up(bx({0, 0, 0}, {1, 1, 1}, .02f)); g.leg = up(bx({0, -.5f, 0}, {.17f, 1.0f, .17f}, .02f));
  g.flame = up(mg::ellipsoid({1, 1, 1}, 14, 10)); { MeshData d; arch::sprout(d); g.sprout = up(d); }
  for (int i = 0; i < 2; i++) { MeshData d; if (i) d = bx({.5f, 0, 0}, {1, .1f, .035f}); else arch::blade(d, 1); g.blade[i] = up(d); }
  { MeshData d; mg::append(d, mg::lathe({{.05f, 0}, {.065f, .02f}, {.065f, .34f}, {.04f, .38f}, {.04f, .92f}, {.055f, .93f}, {.055f, 1.0f}, {.03f, 1.0f}, {.028f, .9f}}, 18), rotX(PI * .5f)); g.barrel = up(d); }
  { arch::Kit k; arch::leaf(k, false, {1.5f, 2.28f, .055f}); g.leafW = toSet(k); } { arch::Kit k; arch::leaf(k, true, {1.5f, 2.28f, .08f}); g.leafS = toSet(k); }
  { MeshData d; float h = CELL * .5f; for (int s = 0; s < 4; s++) { mg::append(d, mg::roundBox({CELL, .02f, .03f}, .004f, 1), arch::side(s) * translate({0, .02f, h})); mg::append(d, mg::roundBox({.03f, .5f, .03f}, .004f, 1), arch::side(s) * translate({h, .25f, h})); } g.ghostLine = up(d); }
  { MeshData d; mg::append(d, mg::roundBox({.09f, .015f, .7f}, .004f, 1), translate({0, .04f, 1.5f})); for (int s = -1; s <= 1; s += 2) mg::append(d, mg::roundBox({.09f, .015f, .4f}, .004f, 1), translate({s * .12f, .04f, 1.74f}) * rotY(-s * .75f)); g.ghostArrow = up(d); }
  g.off = g.mat[M_DARK]; g.field.flags = 16 | 2; g.field.albedo = {.25f, .65f, 1.f, .06f}; g.field.doubleSided = true;
  g.ghostOk.flags = 16 | 2; g.ghostOk.albedo = {.25f, .95f, .75f, .22f}; g.ghostBad = g.ghostOk; g.ghostBad.albedo = {1.f, .22f, .14f, .26f}; g.lineMat = g.ghostOk; g.lineMat.albedo = {.7f, .95f, 1.f, .55f};
  g.barrelM = assets::model("barrel"); g.compressor = assets::model("compressor"); g.crate = assets::model("crate");
}

Builder::Builder() = default;
Builder::~Builder() { release(); }
void Builder::release() {
  if (!m) return;
  auto drop = [](std::unique_ptr<GpuMesh>& u) { if (u) meshes::release(u.release()); };
  for (auto* u : {&m->airlock, &m->leg, &m->cube, &m->flame, &m->sprout, &m->blade[0], &m->blade[1], &m->barrel, &m->ghostLine, &m->ghostArrow}) drop(*u);
  for (auto& [k, s] : m->sets) for (auto& q : s.v) drop(q.second);
  for (Set* s : {&m->leafW, &m->leafS}) for (auto& q : s->v) drop(q.second);
  m.reset();
}

// модель, подогнанная по высоте и поставленная на пол
static void prop(Frame& f, const assets::Model* mdl, vec3 at, float height, float yaw) {
  if (!mdl) return;
  float h = mdl->height(); if (h < 1e-3f) return;
  f.addModel(mdl, 0, translate(at) * rotY(yaw) * scale(vec3(height / h)), {1, 1, 1}, 1, true);
}
// постройка одного вида: собирается при первой встрече и хранится
static const Set& setOf(std::map<uint64_t, Set>& all, int type, int rot, int mask, uint32_t var, bool fine) {
  const BuildExtra* e = extraOf(type); if (e) rot = 0;
  uint64_t key = (uint64_t)type | (uint64_t)(rot & 3) << 10 | (uint64_t)mask << 12 | (uint64_t)var << 20 | (uint64_t)fine << 24;
  auto it = all.find(key); if (it != all.end()) return it->second;
  arch::Kit k; arch::fine = fine; uint32_t seed = var * 101 + (uint32_t)type * 7 + 1;
  if (!e) arch::module(k, type, rot, mask, seed);
  else if (e->look != LK_NONE) arch::look(k, e->look, mask, seed);
  else for (size_t i = 0; i < e->parts.size(); i++) arch::part(k, e->parts[i], mat4(), seed + (uint32_t)i * 17);
  arch::fine = true; return all[key] = toSet(k);
}
// где стоит сетка: у первого набора поворот стен уже внутри, у таблицы — здесь
static mat4 place3(const Piece& p, vec3 c, bool shifted) {
  const BuildExtra* e = extraOf(p.type);
  if (!e) return translate(c) * (edgeModule(p.type) || roomModule(p.type) || floorModule(p.type) ? mat4() : rotY(-(p.rot & 3) * PI * .5f));
  if (e->shape == SH_EDGE || e->shape == SH_HANG) return translate(c) * arch::side(p.rot & 3) * translate({0, 0, 1.9f + (shifted ? .22f : 0.f)});
  if (e->look == LK_FLATROOF) return translate(c);
  return translate(c) * rotY(-(p.rot & 3) * PI * .5f);
}

void Builder::draw(Frame& f, const Base& b, vec3 o, float time, float (*ground)(const void*, float, float), const void* ctx, float night) {
  init(); Meshes& g = *m;
  std::map<std::array<int, 3>, int> cells;   // 1 — пол, 2 — отсек
  for (const Piece& p : b.pieces) { if (floorModule(p.type)) cells[{p.gx, p.gy, p.gz}] |= 1; if (roomModule(p.type)) cells[{p.gx, p.gy, p.gz}] |= 2; }
  int& lights = g.lights; std::vector<Fire>& fires = g.fires;
  auto lamp = [&](vec3 at, vec3 col, float energy, float range, float seen) { float d = length(at - f.cam.pos); if (lights >= 10 || d > seen) return; f.light(at, col, energy, range, false, 700 + lights); lights++; };
  auto add = [&](const GpuMesh* mesh, const mat4& M, rnd::Material mat, bool shadow = true) { if (f.snow && !(mat.flags & 16) && mat.emission.x < .1f) mat.flags |= 512; f.add(mesh, M, mat, shadow); };
  for (size_t k = 0; k < b.pieces.size(); k++) {
    const Piece& p = b.pieces[k]; vec3 c = cellPos(o, p); float dist = length(c - f.cam.pos);
    if (dist > 600) continue;
    int in = 0; if (auto it = cells.find({p.gx, p.gy, p.gz}); it != cells.end()) in = it->second;
    if (floorModule(p.type) && (in & 2)) continue;   // у отсека свой пол
    const BuildExtra* e = extraOf(p.type); bool on = e ? e->power >= 0 || b.powered : b.powered;
    // сваи под полом и отсеком; одиночное устройство — на своих опорах
    bool floor_ = floorModule(p.type) || roomModule(p.type);
    if (ground && p.gy == 0 && !edgeModule(p.type) && !roofModule(p.type) && !openModule(p.type) && (floor_ || !in)) {
      bool woody = p.type == MD_HUT || (e && (e->parts[0].mat == M_WOOD || e->parts[0].mat == M_DECK || e->parts[0].mat == M_WOODDARK)) || p.type == MD_PLOT || p.type == MD_BED, rocky = e && (e->parts[0].mat == M_STONE || e->parts[0].mat == M_FLAG || e->parts[0].mat == M_CONCRETE);
      float spread = floor_ ? 1.78f : .38f;
      if (p.type != MD_CAMPFIRE) for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) {
        vec3 foot = c + vec3(i * spread, floor_ ? -.2f : 0.f, j * spread); float len = foot.y - ground(ctx, foot.x, foot.z) + .3f;
        if (len > .05f) add(g.leg.get(), translate(foot) * scale(vec3(rocky ? 2.2f : 1.15f, len, rocky ? 2.2f : 1.15f)), g.mat[rocky ? M_STONE : woody ? M_WOODDARK : M_FRAME]);
      }
    }
    uint32_t var = hashU((uint32_t)(p.gx * 73 + p.gy * 19 + p.gz * 179 + p.rot * 7)) % 3; if (e && e->shape == SH_SOLID) var = 0; if (p.type == MD_HUT || p.type == MD_ROOM) var = 0;
    const Set& set = setOf(g.sets, p.type, p.rot, openMask(b, p), var, dist < 26);
    mat4 T = place3(p, c, e && e->shape == SH_HANG && hangShift(b, p));
    int n = (int)set.v.size(), i = 0;
    for (const auto& [mi, mesh] : set.v) {
      mat4 M = T; float q = 1;
      if (p.born < 1) {   // слои садятся на место один за другим
        q = saturate(p.born * 1.7f - .7f * (float)i / std::max(n, 1)); i++; if (q <= 0) continue; float e1 = 1 - (1 - q) * (1 - q) * (1 - q); M = translate(vec3(0, (1 - e1) * .55f, 0)) * T * scale(vec3(.86f + .14f * e1));
      }
      bool glow = mi == M_LAMP || mi == M_FIRE; if (mi == M_FIRE && p.type == MD_CAMPFIRE && !fire) glow = false, on = false;
      add(mesh.get(), M, glow && !on ? g.off : g.mat[mi], mi != M_GLASS && !glow);
    }
    if (p.born < 1) continue;
    if (e) {
      for (const PartDef& q : e->parts) {
        if (q.kind == 'r') {   // лопасти: у ветряка и охладителя — стоймя, у машин — плашмя
          bool up_ = e->fn == FN_WIND || e->fn == FN_COOL; float a = on ? time * (e->fn == FN_WIND ? 1.7f : 5.f) : .4f; int nb = e->fn == FN_WIND ? 3 : 4; mat4 R = T * translate(q.at);
          for (int j = 0; j < nb; j++) { float ph = a + j * TAU / nb; add(g.blade[0].get(), R * (up_ ? rotZ(ph) : rotY(ph) * rotX(PI * .5f)) * scale(vec3(q.size.x * .5f)), g.mat[q.mat]); }
          add(g.flame.get(), R * scale(up_ ? vec3(q.size.x * .055f, q.size.x * .055f, q.size.x * .09f) : vec3(q.size.x * .07f)), g.mat[M_FRAME]);
        } else if (q.kind == 'g') { mat4 R = translate(c + q.at) * rotY(p.aim); float l = q.size.z; add(g.barrel.get(), R * translate({.09f, 0, 0}) * scale(vec3(1, 1, l)), g.mat[M_DARK]); add(g.barrel.get(), R * translate({-.09f, 0, 0}) * scale(vec3(1, 1, l)), g.mat[M_DARK]); add(g.cube.get(), R * translate({0, 0, .28f}) * scale(vec3(.34f, .22f, .5f)), g.mat[M_HULL]); }
        else if (q.kind == 'd') { mat4 R = T * translate({-q.size.x * .5f, q.at.y, 0}) * rotY(p.aim * p.aim * (3 - 2 * p.aim) * 1.75f); for (const auto& [mi, mesh] : (q.mat == M_WOOD ? g.leafW : g.leafS).v) add(mesh.get(), R, g.mat[mi], mi != M_GLASS); }
      }
      if (on) {
        if (e->fn == FN_LIGHT && night > .15f) { vec3 at = e->look == LK_LANTERN ? (T * vec4(0, 1.7f, -.55f, 1)).xyz() : c + vec3(0, e->look == LK_CHANDELIER ? 2.0f : e->look == LK_STREETLAMP ? 2.95f : e->parts.back().at.y + .2f, 0); lamp(at, {1.f, .82f, .56f}, (e->look == LK_LANTERN || e->look == LK_CHANDELIER ? 7.f : 13.f) * night, 18, 70); }
        else if (e->look == LK_CHANDELIER) lamp(c + vec3(0, 2.0f, 0), {1.f, .78f, .5f}, 2.6f, 6, 30);
        if (e->fn == FN_HEAT) { lamp((T * vec4(0, .7f, .75f, 1)).xyz(), {1.f, .5f, .2f}, 5.f + .8f * std::sin(time * 9) + .6f * std::sin(time * 23), 9, 60); if (e->look == LK_HEARTH && fire) fires.push_back({(T * vec4(0, .16f, .02f, 1)).xyz(), .75f, dist, false}); }
        if (e->fn == FN_MAKE && e->arg == R_CARBON) fires.push_back({(T * vec4(.35f, 2.55f, 0, 1)).xyz(), 0, dist, true});
      }
      continue;
    }
    switch (p.type) {
      case MD_ROOM: if (!(openMask(b, p) & (1 << (p.rot & 3)))) f.add(g.airlock.get(), translate(c) * arch::side(p.rot), g.field, false);
        if (b.powered) lamp(c + vec3(0, 2.3f, 0), {.95f, .93f, .86f}, 4.2f, 6, 40);
        prop(f, g.crate, c + vec3(-1.4f, 0, -1.4f), .6f, .4f + (float)(p.gx * 3 + p.gz)); break;
      case MD_HUT: lamp(c + vec3(0, 2.3f, 0), {1.f, .78f, .5f}, 3.2f, 6, 40); break;
      case MD_CAMPFIRE: if (fire) { fires.push_back({c + vec3(0, .12f, 0), 1, dist, true}); lamp(c + vec3(0, 1.05f, 0), {1.f, .47f, .15f}, 4.f + 1.4f * std::sin(time * 11) + std::sin(time * 23) + .8f * std::sin(time * 5.3f), 15, 90); } break;
      case MD_PLOT: { float grow = .45f + .75f * saturate(p.stored / 2); mat4 T0 = T;
        for (int j = 0; j < 12; j++) { vec3 at{-.95f + (j % 4) * .63f, .19f, -.62f + (j / 4) * .62f}; add(g.sprout.get(), T0 * translate(at) * rotY((float)(j * 53 + p.gx)) * scale(vec3(grow * 1.25f)), g.mat[M_LEAF]);
          if (j < (int)(p.stored * 2)) for (int q = 0; q < 3; q++) add(g.flame.get(), T0 * translate(at + vec3(.11f * std::cos(q * 2.1f + j), (.18f + .07f * q) * grow, .11f * std::sin(q * 2.1f + j))) * scale(vec3(.038f)), g.mat[M_BERRY], false); } } break;
      case MD_O2GEN: { prop(f, g.compressor, (T * vec4(1.25f, 0, -.7f, 1)).xyz(), .7f, 1.2f); float pulse = b.powered ? .6f + .4f * std::sin(time * 3.f) : 0; f.add(g.cube.get(), T * translate({.48f, .95f, .365f}) * scale(vec3(.2f, .1f, .02f)), assets::flat({.02f, .1f, .05f}, .3f, 0, {0.f, 3.f * pulse, 1.2f * pulse}), false); } break;
      case MD_WATER: prop(f, g.barrelM, (T * vec4(1.0f, 0, .6f, 1)).xyz(), .95f, .3f); if (p.stored > .2f) f.add(g.flame.get(), T * translate({0, 1.12f + p.stored * .045f, 0}) * scale(vec3(.32f + p.stored * .07f, .006f, .32f + p.stored * .07f)), g.mat[M_WATER], false); break;
      case MD_GARDEN: { float grow = .35f + .85f * saturate(p.stored); for (int j = 0; j < 14; j++) add(g.sprout.get(), T * translate({-1.1f + (j % 7) * .37f, .38f, j < 7 ? -.68f : .68f}) * rotY((float)(j * 37 + p.gx)) * scale(vec3(grow * 1.2f)), g.mat[M_LEAF]); if (b.powered) f.add(g.cube.get(), T * translate({0, 2.13f, 0}) * scale(vec3(2.3f, .03f, .1f)), assets::flat({.3f, .1f, .3f}, .3f, 0, {2.2f, .6f, 2.6f}), false); } break;
      case MD_LIGHT: if (b.powered && night > .15f) lamp(c + vec3(0, 2.8f, 0), {1.f, .95f, .82f}, 14.f * night, 18, 90); break;
      default: break;
    }
  }
}

// огонь, дым и пыль — один раз за кадр, на все базы вокруг; shift — где якорь мира в этом кадре
void Builder::effects(Frame& f, float time, vec3 shift) {
  if (!m) return; Meshes& g = *m; std::vector<Fire>& fires = g.fires;
  float dt = lastT < 0 ? 0 : clampf(time - lastT, 0, .1f); lastT = time;
  // огонь и дым — у трёх ближних очагов
  std::sort(fires.begin(), fires.end(), [](const Fire& a, const Fire& b) { return a.d < b.d; });
  int nf = 0, ns = 0;
  for (const Fire& q : fires) {
    if (q.d > 90) break;
    if (q.size > 0 && nf < 3) {
      rnd::Emitter& e = g.fire[nf].e; e.amount = 110; e.lifetime = .85f; e.lifeRand = .55f; e.mode = 0; e.shape = 1; e.radius = .17f * q.size; e.dir = {0, 1, 0}; e.spread = .16f; e.vmin = .7f * q.size; e.vmax = 1.7f * q.size; e.gravity = {0, 1.4f * q.size, 0}; e.damping = .6f; e.turbulence = .7f; e.turbScale = 1.6f;
      e.scale0 = .30f * q.size; e.scale1 = .05f; e.sizeRand = .5f; e.col0 = {1.f, .24f, .02f, .6f}; e.col1 = {1.f, .06f, .003f, .2f}; e.emission = 13.f; e.softness = .12f; e.spin = 1.5f; e.lit = false; g.fire[nf++].tick(f, dt, translate(q.at));
    }
    if (q.smoke && ns < 3) {
      rnd::Emitter& e = g.smoke[ns].e; e.amount = 60; e.lifetime = 4.5f; e.lifeRand = .3f; e.mode = 1; e.shape = 1; e.radius = .1f; e.dir = {0, 1, 0}; e.spread = .16f; e.vmin = .7f; e.vmax = 1.2f; e.gravity = {.12f, .16f, .05f}; e.damping = .25f; e.turbulence = .35f; e.turbScale = .7f;
      e.scale0 = .16f; e.scale1 = 1.25f; e.sizeRand = .4f; e.col0 = {.16f, .15f, .15f, .13f}; e.col1 = {.3f, .3f, .31f, 0}; e.emission = .05f; e.softness = .5f; e.spin = .4f; e.lit = true; g.smoke[ns++].tick(f, dt, translate(q.at + vec3(0, .55f * q.size, 0)));
    }
  }
  // пыль и щепки от только что поставленного
  if (puffT > 0 && dt > 0) {
    vec3 at = puffAt - shift; bool now = puffT > 1.75f; rnd::Emitter& d = g.dust.e; d.amount = 130; d.lifetime = 1.3f; d.lifeRand = .5f; d.mode = 1; d.shape = 3; d.radius = 1.5f; d.box = {1.6f, .1f, 1.6f}; d.dir = {0, 1, 0}; d.spread = 1.4f; d.vmin = .3f; d.vmax = 1.3f; d.gravity = {0, -.3f, 0}; d.damping = 1.6f; d.scale0 = .16f; d.scale1 = .8f; d.sizeRand = .5f; d.col0 = {.46f, .4f, .33f, .22f}; d.col1 = {.5f, .45f, .4f, 0}; d.emission = .05f; d.softness = .5f; g.dust.tick(f, dt, translate(at), now);
    rnd::Emitter& e = g.chips.e; e.amount = 150; e.lifetime = .9f; e.lifeRand = .5f; e.shape = 1; e.radius = .5f; e.dir = {0, 1, 0}; e.spread = 1.1f; e.vmin = 1.4f; e.vmax = 4.2f; e.gravity = {0, -9, 0}; e.damping = .5f;
    if (puffWood) { e.mode = 1; e.scale0 = .03f; e.scale1 = .02f; e.col0 = {.5f, .32f, .16f, 1}; e.col1 = {.42f, .28f, .15f, .6f}; e.emission = .08f; e.stretch = .012f; e.lit = true; } else { e.mode = 0; e.scale0 = .018f; e.scale1 = .004f; e.col0 = {1, .6f, .2f, 1}; e.col1 = {1, .15f, 0, 0}; e.emission = 14; e.stretch = .025f; }
    g.chips.tick(f, dt, translate(at + vec3(0, .6f, 0)), now);
  }
  fires.clear(); g.lights = 0;
}

void Builder::ghost(Frame& f, const Spot& s, vec3 o, float time) {
  init(); Meshes& g = *m;
  Base tmp; const Base& b = s.base >= 0 && s.base < (int)bases.size() ? bases[(size_t)s.base] : tmp; const BuildExtra* e = extraOf(s.p.type);
  vec3 c = cellPos(o, s.p); rnd::Material mat = s.ok ? g.ghostOk : g.ghostBad; mat.albedo.w *= .85f + .15f * std::sin(time * 5);
  mat4 T = place3(s.p, c, e && e->shape == SH_HANG && hangShift(b, s.p));
  for (const auto& [mi, mesh] : setOf(g.sets, s.p.type, s.p.rot, openMask(b, s.p), 0, false).v) f.add(mesh.get(), T, mat, false);
  if (e) for (const PartDef& q : e->parts) {
    if (q.kind == 'd') for (const auto& [mi, mesh] : (q.mat == M_WOOD ? g.leafW : g.leafS).v) f.add(mesh.get(), T * translate({-q.size.x * .5f, q.at.y, 0}) * rotY(.5f), mat, false);
    if (q.kind == 'r') { bool up_ = e->fn == FN_WIND || e->fn == FN_COOL; for (int j = 0; j < 3; j++) f.add(g.blade[0].get(), T * translate(q.at) * (up_ ? rotZ(j * TAU / 3) : rotY(j * TAU / 3) * rotX(PI * .5f)) * scale(vec3(q.size.x * .5f)), mat, false); }
  }
  Piece cell = s.p; cell.ox = cell.oz = 0; f.add(g.ghostLine.get(), translate(cellPos(o, cell)), g.lineMat, false);
  if (roomModule(s.p.type)) f.add(g.ghostArrow.get(), translate(c) * arch::side(s.p.rot) * translate({0, 0, .8f}), g.lineMat, false);   // где будет дверь
  else if (!edgeModule(s.p.type) && !floorModule(s.p.type)) f.add(g.ghostArrow.get(), translate(c) * rotY(-(s.p.rot & 3) * PI * .5f), g.lineMat, false);
}

// ---------------- сохранение ----------------
std::string Builder::save() const {
  std::ostringstream o;
  for (const Base& b : bases) {
    o << "base " << b.sx << ' ' << b.sy << ' ' << b.planet << ' ' << b.anchor.x << ' ' << b.anchor.y << ' ' << b.anchor.z << ' ' << b.charge << '\n';
    for (const Piece& p : b.pieces) if (p.ox != 0 || p.oz != 0) o << "item " << p.type << ' ' << p.gx << ' ' << p.gy << ' ' << p.gz << ' ' << p.rot << ' ' << p.stored << ' ' << p.ox << ' ' << p.oz << '\n'; else o << "piece " << p.type << ' ' << p.gx << ' ' << p.gy << ' ' << p.gz << ' ' << p.rot << ' ' << p.stored << '\n';
  }
  return o.str();
}
bool Builder::loadLine(const std::string& k, std::istream& r) {
  if (k == "base") { Base b; if (r >> b.sx >> b.sy >> b.planet >> b.anchor.x >> b.anchor.y >> b.anchor.z >> b.charge) bases.push_back(b); return true; }
  if (k == "piece") { Piece p; if (!bases.empty() && (r >> p.type >> p.gx >> p.gy >> p.gz >> p.rot >> p.stored) && p.type >= 0 && p.type < MD_COUNT) bases.back().pieces.push_back(p); return true; }
  if (k == "item") { Piece p; if (!bases.empty() && (r >> p.type >> p.gx >> p.gy >> p.gz >> p.rot >> p.stored >> p.ox >> p.oz) && p.type >= 0 && p.type < MD_COUNT) { p.ox = clampf(p.ox, -2, 2); p.oz = clampf(p.oz, -2, 2); bases.back().pieces.push_back(p); } return true; }
  return false;
}
