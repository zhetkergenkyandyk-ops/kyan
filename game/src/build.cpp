#include "build.h"
#include "build_extra.h"
#include "gfx/res.h"
#include <algorithm>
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
        default: s = e.shape == SH_FLOOR ? "пол: на него можно ставить другое" : e.shape == SH_EDGE ? "стена на краю клетки" : "для уюта и вида";
      }
      text.push_back(s);
    }
    for (int i = 0; i < MD_EXTRA; i++) { const BuildExtra& e = buildExtra(i); more.push_back({e.name, text[(size_t)i].c_str(), {e.need[0], e.need[1], e.need[2]}, e.power}); }
  }
  return more[(size_t)clampi(t - MD_BASE_COUNT, 0, MD_EXTRA - 1)];
}
bool edgeModule(int t) { const BuildExtra* e = extraOf(t); return e ? e->shape == SH_EDGE : t == MD_WALL || t == MD_FENCE || t == MD_SPIKES; }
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
  for (size_t i = 0; i < b.pieces.size(); i++) { const Piece& p = b.pieces[i]; if (!edgeModule(p.type) && p.gx == gx && p.gy == gy && p.gz == gz) return (int)i; }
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
  if (e.shape == SH_EDGE) {
    float x = (float)DIR[rot & 3][0], z = (float)DIR[rot & 3][1];
    at = vec3(x * (1.9f + q.at.z) + std::fabs(z) * q.at.x, q.at.y, z * (1.9f + q.at.z) + std::fabs(x) * q.at.x);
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
      vec3 at, size; partPlace(*e, p.rot, q, at, size);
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
    case MD_WALL: case MD_FENCE: case MD_SPIKES: out.push_back(sideBox(c, p.rot, -h, h, 0, 2.3f, .25f)); break;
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

int Builder::inside(int sx, int sy, int planet, vec3 eye, vec3 shift) const {
  inHut = false;
  for (size_t i = 0; i < bases.size(); i++) {
    const Base& b = bases[i]; if (!here(b, sx, sy, planet)) continue;
    vec3 o = origin(b, shift);
    for (const Piece& q : b.pieces) if (roomModule(q.type)) {
      vec3 d = eye - cellPos(o, q); if (std::fabs(d.x) < CELL * .5f && std::fabs(d.z) < CELL * .5f && d.y > -.1f && d.y < FLOOR) { inHut = q.type == MD_HUT; return (int)i; }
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
  Spot s; s.p.type = q.type; s.p.rot = q.rot;
  bool space = q.ground == nullptr;
  // 1) смотрим на уже построенное — модуль пристыковывается к грани
  int bi = -1, pi = -1; vec3 n; float t = 0; bool hit = pick(q.sx, q.sy, q.planet, q.eye, q.look, 9, q.spaceShift, bi, pi, &n, &t);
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
      } else if (std::fabs(n.y) > .5f) {
        if (n.y > 0 && floorModule(at.type) && !floorModule(q.type)) s.p.gy = at.gy;   // устройства и отсеки — на платформу
        else s.p.gy = at.gy + (n.y > 0 ? 1 : -1);
      } else { s.p.gx += (int)std::round(n.x); s.p.gz += (int)std::round(n.z); }
    } else {
      vec3 d = point - o;
      s.p.gx = (int)std::lround(d.x / CELL); s.p.gz = (int)std::lround(d.z / CELL); s.p.gy = space ? (int)std::lround((d.y - 1) / FLOOR) : std::max(0, (int)std::floor((d.y + .8f) / FLOOR));
    }
  }
  // 3) можно ли
  s.ok = true;
  vec3 o = space ? s.anchor - q.spaceShift : s.anchor; vec3 c = cellPos(o, s.p);
  if (!s.fresh) {
    const Base& b = bases[(size_t)s.base];
    int occ = find(b, s.p.gx, s.p.gy, s.p.gz);
    if (edgeModule(q.type)) {
      for (const Piece& p : b.pieces) if (edgeModule(p.type) && p.gx == s.p.gx && p.gy == s.p.gy && p.gz == s.p.gz && p.rot == s.p.rot) s.ok = false;
      if (occ >= 0 && roomModule(b.pieces[(size_t)occ].type)) s.ok = false;
    } else if (occ >= 0 && !(floorModule(b.pieces[(size_t)occ].type) && !floorModule(q.type))) s.ok = false;
    else if (occ >= 0) {
      for (const Piece& p : b.pieces) if (!floorModule(p.type) && !edgeModule(p.type) && p.gx == s.p.gx && p.gy == s.p.gy && p.gz == s.p.gz) s.ok = false;
    }
    if (!s.ok) s.why = "Здесь уже занято";
    // опора: модуль должен касаться базы
    bool touch = occ >= 0 || edgeModule(q.type);
    for (const Piece& p : b.pieces) if (std::abs(p.gx - s.p.gx) + std::abs(p.gy - s.p.gy) + std::abs(p.gz - s.p.gz) == 1) touch = true;
    if (!space && s.p.gy == 0) for (const Piece& p : b.pieces) if (std::abs(p.gx - s.p.gx) <= 2 && std::abs(p.gz - s.p.gz) <= 2) touch = true;
    if (s.ok && !touch) { s.ok = false; s.why = "Нет опоры: стройте вплотную"; }
  } else if (edgeModule(q.type)) { s.ok = false; s.why = "Ограде нужна база: начните с платформы"; }
  if (s.ok && hit && !s.fresh) {
    const Base& b = bases[(size_t)s.base]; const Piece& at = b.pieces[(size_t)pi]; vec3 hp = q.eye + q.look * t;
    if (roomModule(at.type) && !edgeModule(q.type) && hp.y < cellPos(o, at).y + 1 && std::fabs(n.y) > .5f) { s.ok = false; s.why = "Внутри отсека не ставится: цельтесь в стену или крышу снаружи"; }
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
  bases[(size_t)bi].pieces.push_back(s.p);
}

void Builder::remove(int base, int piece) {
  Base& b = bases[(size_t)base]; b.pieces.erase(b.pieces.begin() + piece);
  if (b.pieces.empty()) bases.erase(bases.begin() + base);
}

// ---------------- жизнь базы ----------------
void Builder::tick(float dt, float sun, float humidity, int sx, int sy, int planet, float wind) {
  for (Base& b : bases) {
    if (b.sx != sx || b.sy != sy) continue;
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
struct Builder::Meshes {
  std::unique_ptr<GpuMesh> floor, ceil, win, door, trim, glass, wall, post, panel, panelFrame, tank, funnel, planter, sprout, lamp, lampHead, ghostCube, leg, rim, airlock, light, flame, ucyl, ucone, uball;
  rnd::Material water, copper;
  rnd::Material wood, woodDark, stone, straw, cloth, blanket, fireA, fireB, berry;
  rnd::Material hull, frame, floorMat, glassMat, solar, accent, soil, leaf, lampGlow, ghostOk, ghostBad, dark, field;
  const assets::Model* generator = nullptr; const assets::Model* barrel = nullptr; const assets::Model* compressor = nullptr; const assets::Model* crate = nullptr; const assets::Model* sconce = nullptr;
};

static void addBox(MeshData& d, vec3 c, vec3 size, float r = .03f, mat4 rot = mat4()) { mg::append(d, mg::roundBox(size, std::min(r, std::min(size.x, std::min(size.y, size.z)) * .45f), 1), translate(c) * rot); }

void Builder::init() {
  if (m) return;
  m = std::make_unique<Meshes>(); Meshes& g = *m;
  float h = CELL * .5f;
  auto up = [](MeshData& d) { mg::finish(d); return upload(d); };
  { MeshData d; addBox(d, {0, -.15f, 0}, {CELL, .3f, CELL}, .05f); for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) addBox(d, {i * (h - .2f), .01f, j * (h - .2f)}, {.3f, .03f, .3f}); g.floor = up(d); }
  { MeshData d; addBox(d, {0, FLOOR - .11f, 0}, {CELL, .18f, CELL}, .05f); addBox(d, {0, FLOOR + .03f, 0}, {2.4f, .1f, 2.4f}, .04f); g.ceil = up(d); }
  { MeshData d;   // стена с окном (в местных: вдоль X, плоскость z = +h)
    addBox(d, {0, .45f, h - .08f}, {CELL, .9f, .16f}); addBox(d, {0, 2.55f, h - .08f}, {CELL, .9f, .16f});
    for (int s = -1; s <= 1; s += 2) addBox(d, {s * (h - .25f), 1.5f, h - .08f}, {.5f, 1.2f, .16f});
    addBox(d, {0, .93f, h - .02f}, {3.1f, .06f, .08f}); addBox(d, {0, 2.07f, h - .02f}, {3.1f, .06f, .08f}); g.win = up(d); }
  { MeshData d;
    for (int s = -1; s <= 1; s += 2) addBox(d, {s * (h - .575f), 1.5f, h - .08f}, {1.15f, 3, .16f});
    addBox(d, {0, 2.62f, h - .08f}, {1.7f, .76f, .16f}); g.door = up(d); }
  { MeshData d; for (int s = -1; s <= 1; s += 2) { addBox(d, {s * .9f, 1.12f, h}, {.13f, 2.25f, .24f}); addBox(d, {s * (h - .05f), 1.5f, h - .02f}, {.14f, 3.0f, .14f}); }
    addBox(d, {0, 2.3f, h}, {1.93f, .13f, .24f}); g.trim = up(d); }
  { MeshData d; addBox(d, {0, 1.5f, h - .09f}, {3.0f, 1.2f, .02f}, .005f); g.glass = up(d); }
  { MeshData d; addBox(d, {0, 1.5f, h - .09f}, {1.6f, 2.25f, .01f}, .002f); g.airlock = up(d); }
  { MeshData d; for (int i = -4; i <= 4; i++) { float x = i * .47f; addBox(d, {x, 1.05f, h - .12f}, {.2f, 2.1f, .18f}, .05f); addBox(d, {x, 2.2f, h - .12f}, {.12f, .24f, .12f}, .04f, rotY(PI * .25f)); } addBox(d, {0, .55f, h - .02f}, {CELL, .14f, .08f}); addBox(d, {0, 1.55f, h - .02f}, {CELL, .14f, .08f}); g.wall = up(d); }
  { MeshData d; addBox(d, {0, .6f, 0}, {.16f, 1.2f, .16f}); addBox(d, {0, .04f, 0}, {.8f, .08f, .8f}); g.post = up(d); }
  { MeshData d; addBox(d, {0, 0, 0}, {3.2f, .05f, 2.2f}, .01f); g.panel = up(d); }
  { MeshData d; for (int s = -1; s <= 1; s += 2) { addBox(d, {s * 1.62f, 0, 0}, {.08f, .09f, 2.3f}); addBox(d, {0, 0, s * 1.12f}, {3.3f, .09f, .08f}); } addBox(d, {0, -.06f, 0}, {.1f, .08f, 2.2f}); g.panelFrame = up(d); }
  { MeshData d; mg::append(d, mg::lathe({{0, .15f}, {.45f, .18f}, {.5f, .3f}, {.5f, 1.1f}, {.42f, 1.24f}, {0, 1.28f}}, 28), translate({-.28f, 0, 0})); addBox(d, {.45f, .55f, 0}, {.55f, 1.1f, .7f}, .08f); addBox(d, {0, .07f, 0}, {1.5f, .14f, 1.1f}, .04f); g.tank = up(d); }
  { MeshData d; mg::append(d, mg::lathe({{.12f, 0}, {.16f, .9f}, {.65f, 1.3f}, {.6f, 1.32f}, {.1f, 1.0f}}, 28), mat4()); addBox(d, {0, .08f, 0}, {1.0f, .16f, 1.0f}, .04f); g.funnel = up(d); }
  { MeshData d; for (int s = -1; s <= 1; s += 2) { addBox(d, {0, .2f, s * .48f}, {2.6f, .4f, .06f}); addBox(d, {0, .2f, s * .88f}, {2.6f, .4f, .06f}); addBox(d, {s * 1.29f, .2f, -.68f}, {.06f, .4f, .46f}); addBox(d, {s * 1.29f, .2f, .68f}, {.06f, .4f, .46f}); addBox(d, {0, .34f, s * .68f}, {2.52f, .04f, .36f}); } for (int s = -1; s <= 1; s += 2) for (int z = -1; z <= 1; z += 2) addBox(d, {s * 1.25f, 1.0f, z * .9f}, {.06f, 1.6f, .06f}); addBox(d, {0, 1.82f, 0}, {2.6f, .06f, 1.86f}, .01f); g.planter = up(d); }
  { MeshData d; Rng r(9); for (int i = 0; i < 14; i++) { vec3 a{r.range(-.12f, .12f), 0, r.range(-.12f, .12f)}; vec3 top = a + vec3(r.range(-.2f, .2f), r.range(.2f, .45f), r.range(-.2f, .2f)); mg::append(d, mg::tube({a, lerp(a, top, .6f) + vec3(0, .08f, 0), top}, {.012f, .008f, .004f}, 5), mat4()); mg::append(d, mg::ellipsoid({.07f, .018f, .045f}, 8, 5), translate(top) * rotY(r.range(0, TAU)) * rotZ(r.range(-.5f, .5f))); } g.sprout = up(d); }
  { MeshData d; addBox(d, {0, 1.5f, 0}, {.12f, 3.0f, .12f}); addBox(d, {0, .05f, 0}, {.6f, .1f, .6f}); g.lamp = up(d); }
  { MeshData d; addBox(d, {0, 3.05f, 0}, {.5f, .22f, .36f}, .07f); g.lampHead = up(d); }
  { MeshData d; addBox(d, {0, 0, 0}, {1, 1, 1}, .02f); g.ghostCube = up(d); }
  { MeshData d; addBox(d, {0, -.5f, 0}, {.16f, 1.0f, .16f}); g.leg = up(d); }
  { MeshData d; for (int s = -1; s <= 1; s += 2) { addBox(d, {0, -.15f, s * (h - .06f)}, {CELL + .04f, .34f, .12f}); addBox(d, {s * (h - .06f), -.15f, 0}, {.12f, .34f, CELL + .04f}); } g.rim = up(d); }
  { MeshData d; addBox(d, {0, FLOOR - .24f, 0}, {1.2f, .06f, .25f}, .01f); g.light = up(d); }

  { MeshData d = mg::ellipsoid({1, 1, 1}, 8, 6); mg::finish(d); g.flame = upload(d); }
  { MeshData d = meshes::cylinder(.5f, .5f, 1, 18, 1); g.ucyl = up(d); }
  { MeshData d = meshes::cylinder(.02f, .5f, 1, 18, 1); g.ucone = up(d); }
  { MeshData d = meshes::sphere(.5f, 1, 18, 12); g.uball = up(d); }
  g.water = assets::flat({.03f, .16f, .28f}, .06f, .3f, {.01f, .06f, .1f}); g.copper = assets::flat(srgbToLin({.8f, .48f, .28f}), .35f, .9f);
  g.wood = assets::flat(srgbToLin({.52f, .36f, .21f}), .85f); g.woodDark = assets::flat(srgbToLin({.32f, .21f, .12f}), .9f);
  g.stone = assets::flat(srgbToLin({.4f, .39f, .37f}), .95f); g.straw = assets::flat(srgbToLin({.72f, .62f, .34f}), .95f);
  g.cloth = assets::flat(srgbToLin({.8f, .78f, .7f}), .95f); g.blanket = assets::flat(srgbToLin({.45f, .2f, .15f}), .95f);
  g.fireA = assets::flat({1.f, .35f, .05f}, .5f, 0, {9.f, 2.4f, .25f}); g.fireB = assets::flat({1.f, .6f, .1f}, .5f, 0, {12.f, 6.f, .9f});
  g.berry = assets::flat(srgbToLin({.85f, .12f, .35f}), .35f, 0, {.25f, .02f, .08f});
  // настоящая фактура дерева — с отсканированных брёвен
  if (const assets::Model* logs = assets::model("stump")) if (!logs->vars.empty() && !logs->vars[0].parts.empty()) {
    rnd::Material bark = logs->vars[0].parts[0].mat;
    g.wood = bark; g.wood.albedo = {1.5f, 1.15f, .82f, 1}; g.wood.uv = {.9f, .3f, 0, 0};
    g.woodDark = bark; g.woodDark.albedo = {.8f, .6f, .45f, 1}; g.woodDark.uv = {1.2f, .4f, 0, 0};
  }
  g.hull = assets::pbr("metal_painted", {.92f, .93f, .95f}, .75f, .25f, {.45f, .45f});
  g.floorMat = assets::pbr("metal_plate", {.4f, .42f, .46f}, .85f, .7f, {.8f, .8f});
  g.frame = assets::flat({.07f, .09f, .11f}, .45f, .85f);
  g.dark = assets::flat({.02f, .025f, .03f}, .6f, .4f);
  g.accent = assets::flat(srgbToLin({.93f, .5f, .1f}), .45f, .1f);
  g.glassMat.flags = 16; g.glassMat.albedo = {.35f, .55f, .7f, .12f}; g.glassMat.rough = .05f; g.glassMat.doubleSided = true;
  g.field.flags = 16 | 2; g.field.albedo = {.25f, .65f, 1.f, .06f}; g.field.doubleSided = true;
  g.solar = assets::flat({.04f, .08f, .22f}, .12f, .7f);
  g.soil = assets::flat(srgbToLin({.22f, .15f, .09f}), .95f);
  g.leaf = assets::flat(srgbToLin({.25f, .62f, .18f}), .7f);
  g.lampGlow = assets::flat({.9f, .95f, 1.f}, .3f, 0, {7.f, 6.6f, 5.6f});
  g.ghostOk.flags = 16 | 2; g.ghostOk.albedo = {.2f, 1.f, .55f, .28f}; g.ghostOk.doubleSided = true;
  g.ghostBad = g.ghostOk; g.ghostBad.albedo = {1.f, .25f, .18f, .28f};
  g.generator = assets::model("generator"); g.barrel = assets::model("barrel"); g.compressor = assets::model("compressor"); g.crate = assets::model("crate"); g.sconce = assets::model("sconce");
}

Builder::Builder() = default;
Builder::~Builder() { release(); }
void Builder::release() {
  if (!m) return;
  for (auto* u : {&m->floor, &m->ceil, &m->win, &m->door, &m->trim, &m->glass, &m->wall, &m->post, &m->panel, &m->panelFrame, &m->tank, &m->funnel, &m->planter, &m->sprout, &m->lamp, &m->lampHead, &m->ghostCube, &m->leg, &m->rim, &m->airlock, &m->light, &m->flame, &m->ucyl, &m->ucone, &m->uball})
    if (*u) meshes::release(u->release());
  m.reset();
}

// модель, подогнанная по высоте и поставленная на пол
static void prop(Frame& f, const assets::Model* mdl, vec3 at, float height, float yaw) {
  if (!mdl) return;
  float h = mdl->height(); if (h < 1e-3f) return;
  f.addModel(mdl, 0, translate(at) * rotY(yaw) * scale(vec3(height / h)), {1, 1, 1}, 1, true);
}

void Builder::draw(Frame& f, const Base& b, vec3 o, float time, float (*ground)(const void*, float, float), const void* ctx, float night) {
  init(); Meshes& g = *m;
  int lights = 0;
  for (size_t k = 0; k < b.pieces.size(); k++) {
    const Piece& p = b.pieces[k]; vec3 c = cellPos(o, p); mat4 T = translate(c);
    if (length(c - f.cam.pos) > 500) continue;
    if (floorModule(p.type) && (has(b, p, MD_ROOM) || has(b, p, MD_HUT))) continue;   // у отсека свой пол
    // сваи под платформой и отсеком; одиночное устройство — на своих опорах
    bool floor_ = floorModule(p.type) || roomModule(p.type);
    bool based = false; for (const Piece& q : b.pieces) if (floorModule(q.type) && q.gx == p.gx && q.gy == p.gy && q.gz == p.gz) based = true;
    if (ground && p.gy == 0 && !edgeModule(p.type) && (floor_ || (!based && !has(b, p, MD_ROOM) && !has(b, p, MD_HUT)))) {
      float spread = floor_ ? 1.75f : .45f;
      for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) {
        vec3 foot = c + vec3(i * spread, floor_ ? -.3f : 0.f, j * spread); float len = foot.y - ground(ctx, foot.x, foot.z) + .2f;
        if (len > .05f) f.add(g.leg.get(), translate(foot) * scale(vec3(1, len, 1)), p.type >= MD_CAMPFIRE ? g.woodDark : g.frame);
      }
    }
    if (const BuildExtra* e = extraOf(p.type)) {
      bool on = e->power >= 0 || b.powered;
      const rnd::Material* mats[M_COUNT] = {&g.hull, &g.frame, &g.wood, &g.woodDark, &g.stone, &g.floorMat, &g.glassMat, &g.soil, &g.leaf, &g.straw, &g.cloth, &g.blanket, &g.solar, &g.accent,
                                            on ? &g.lampGlow : &g.dark, on ? &g.fireA : &g.dark, &g.water, &g.berry, &g.copper, &g.dark};
      mat4 turn = e->shape == SH_EDGE ? mat4() : rotY(-(p.rot & 3) * PI * .5f);
      for (const PartDef& q : e->parts) {
        vec3 at = q.at, size = q.size; if (e->shape == SH_EDGE) partPlace(*e, p.rot, q, at, size);
        mat4 M = T * turn * translate(at); const rnd::Material& mat = *mats[q.mat];
        bool solid = q.mat != M_GLASS;
        if (q.kind == 'c') f.add(g.ucyl.get(), M * scale(size), mat, solid);
        else if (q.kind == 'n') f.add(g.ucone.get(), M * scale(size), mat, solid);
        else if (q.kind == 's') f.add(g.uball.get(), M * scale(size), mat, solid);
        else if (q.kind == 'r') {   // лопасти: у ветряка и охладителя — стоймя, у машин — плашмя
          bool up_ = e->fn == FN_WIND || e->fn == FN_COOL; float a = on ? time * (e->fn == FN_WIND ? 2.2f : 5.f) : .4f;
          for (int i = 0; i < (e->fn == FN_WIND ? 3 : 2); i++) {
            float ph = a + i * PI / (e->fn == FN_WIND ? 3 : 2);
            f.add(g.ghostCube.get(), M * (up_ ? rotZ(ph) : rotY(ph)) * scale(vec3(size.x, up_ ? size.y : .06f, up_ ? .05f : size.y)), mat);
          }
        } else if (q.kind == 'g') f.add(g.ghostCube.get(), M * rotY(p.aim - (-(p.rot & 3) * PI * .5f)) * translate(vec3(0, 0, size.z * .5f)) * scale(size), mat);
        else f.add(g.ghostCube.get(), M * rotX(q.tilt) * scale(size), mat, solid);
      }
      if (on && lights < 7 && length(c - f.cam.pos) < 60) {
        if (e->fn == FN_LIGHT && night > .15f) { f.light(c + vec3(0, e->parts.back().at.y + .2f, 0), {1.f, .94f, .8f}, 14.f * night, 20, false, 700 + lights); lights++; }
        if (e->fn == FN_HEAT) { f.light(c + vec3(0, 1.0f, 0), {1.f, .5f, .2f}, 5.f, 9, false, 700 + lights); lights++; }
      }
      continue;
    }
    switch (p.type) {
      case MD_FOUNDATION: f.add(g.floor.get(), T, g.floorMat); f.add(g.rim.get(), T, g.frame); break;
      case MD_ROOM: {
        f.add(g.floor.get(), T, g.floorMat); f.add(g.rim.get(), T, g.frame);
        if (!isRoom(b, p.gx, p.gy + 1, p.gz)) f.add(g.ceil.get(), T, g.hull);
        for (int s = 0; s < 4; s++) {
          if (isRoom(b, p.gx + DIR[s][0], p.gy, p.gz + DIR[s][1])) continue;
          mat4 R = T * rotY(s == 0 ? PI * .5f : s == 1 ? 0 : s == 2 ? -PI * .5f : PI);
          if (s == p.rot) { f.add(g.door.get(), R, g.hull); f.add(g.trim.get(), R, g.accent); f.add(g.airlock.get(), R, g.field, false); }
          else { f.add(g.win.get(), R, g.hull); f.add(g.glass.get(), R, g.glassMat, false); }
        }
        f.add(g.light.get(), T, b.powered ? g.lampGlow : g.dark, false);
        if (b.powered && lights < 6 && length(c - f.cam.pos) < 40) { f.light(c + vec3(0, 2.4f, 0), {.95f, .93f, .86f}, 4.5f, 6, false, 700 + lights); lights++; }
        prop(f, g.crate, c + vec3(-1.4f, 0, -1.4f), .6f, .4f + (float)(p.gx * 3 + p.gz));
        break;
      }
      case MD_WALL: {
        mat4 R = T * rotY(p.rot == 0 ? PI * .5f : p.rot == 1 ? 0 : p.rot == 2 ? -PI * .5f : PI);
        f.add(g.wall.get(), R, g.hull); break;
      }
      case MD_HUT: {
        f.add(g.floor.get(), T, g.wood); f.add(g.rim.get(), T, g.woodDark);
        for (int s = 0; s < 4; s++) {
          if (isRoom(b, p.gx + DIR[s][0], p.gy, p.gz + DIR[s][1])) continue;
          mat4 R = T * rotY(s == 0 ? PI * .5f : s == 1 ? 0 : s == 2 ? -PI * .5f : PI);
          if (s == p.rot) { f.add(g.door.get(), R, g.wood); f.add(g.trim.get(), R, g.woodDark); }
          else { f.add(g.win.get(), R, g.wood); f.add(g.glass.get(), R, g.glassMat, false); }
        }
        if (!isRoom(b, p.gx, p.gy + 1, p.gz)) {   // двускатная крыша
          f.add(g.ceil.get(), T, g.woodDark);
          for (int e = -1; e <= 1; e += 2) for (int i = 0; i < 4; i++) f.add(g.ghostCube.get(), translate(c + vec3(0, FLOOR + .1f + i * .27f, e * 1.9f)) * scale(vec3(3.5f - i * .95f, .27f, .1f)), g.wood);   // фронтоны
          for (int s = -1; s <= 1; s += 2) f.add(g.ghostCube.get(), translate(c + vec3(s * 1.05f, FLOOR + .62f, 0)) * rotZ(-s * .48f) * scale(vec3(2.45f, .12f, CELL + .5f)), g.woodDark);
        }
        if (lights < 6 && length(c - f.cam.pos) < 40) { f.light(c + vec3(0, 2.3f, 0), {1.f, .78f, .5f}, 3.5f, 6, false, 700 + lights); lights++; }
        break;
      }
      case MD_FENCE: {
        mat4 R = T * rotY(p.rot == 0 ? PI * .5f : p.rot == 1 ? 0 : p.rot == 2 ? -PI * .5f : PI);
        f.add(g.wall.get(), R, g.wood); break;
      }
      case MD_SPIKES: {
        float x = (float)DIR[p.rot][0], z = (float)DIR[p.rot][1]; vec3 along_{std::fabs(z), 0, std::fabs(x)};
        for (int i = 0; i < 12; i++) {
          vec3 at = c + vec3(x * 1.85f, 0, z * 1.85f) + along_ * (-1.83f + i * .333f);
          mat4 M = translate(at) * rotX(z * .5f) * rotZ(-x * .5f);   // наклонены наружу
          f.add(g.ghostCube.get(), M * translate(vec3(0, .6f, 0)) * scale(vec3(.11f, 1.2f, .11f)), g.woodDark);
          f.add(g.ghostCube.get(), M * translate(vec3(0, 1.32f, 0)) * scale(vec3(.055f, .26f, .055f)), g.stone);
        }
        f.add(g.ghostCube.get(), translate(c + vec3(x * 1.85f, .45f, z * 1.85f)) * scale(vec3(x != 0 ? .12f : 3.9f, .12f, z != 0 ? .12f : 3.9f)), g.wood);
        break;
      }
      case MD_WELL: {
        for (int i = 0; i < 12; i++) { float a = i * TAU / 12; for (int row = 0; row < 3; row++) f.add(g.ghostCube.get(), translate(c + vec3(std::cos(a + row * .26f) * .68f, .13f + row * .25f, std::sin(a + row * .26f) * .68f)) * rotY(-a - row * .26f) * scale(vec3(.24f, .24f, .34f)), g.stone); }
        for (int s = -1; s <= 1; s += 2) f.add(g.ghostCube.get(), translate(c + vec3(s * .72f, .95f, 0)) * scale(vec3(.12f, 1.9f, .12f)), g.woodDark);
        for (int s = -1; s <= 1; s += 2) f.add(g.ghostCube.get(), translate(c + vec3(0, 2.0f, s * .3f)) * rotX(s * .55f) * scale(vec3(1.8f, .07f, .72f)), g.wood);
        f.add(g.ghostCube.get(), translate(c + vec3(0, 1.55f, 0)) * scale(vec3(1.45f, .1f, .1f)), g.woodDark);
        break;
      }
      case MD_TOTEM: {
        f.add(g.ghostCube.get(), translate(c + vec3(0, 1.2f, 0)) * scale(vec3(.22f, 2.4f, .22f)), g.woodDark);
        for (int i = 0; i < 3; i++) { float y = .9f + i * .55f; for (int s = -1; s <= 1; s += 2) f.add(g.ghostCube.get(), translate(c + vec3(s * (.34f - i * .03f), y + .12f, 0)) * rotZ(s * .7f) * scale(vec3(.55f, .08f, .08f)), g.stone); }
        f.add(g.ghostCube.get(), translate(c + vec3(0, 2.55f, .03f)) * scale(vec3(.42f, .38f, .34f)), g.stone);
        for (int s = -1; s <= 1; s += 2) { f.add(g.ghostCube.get(), translate(c + vec3(s * .1f, 2.6f, .21f)) * scale(vec3(.09f, .09f, .02f)), g.woodDark); f.add(g.ghostCube.get(), translate(c + vec3(s * .34f, 2.82f, 0)) * rotZ(-s * .8f) * scale(vec3(.4f, .09f, .09f)), g.stone); }
        break;
      }
      case MD_CAMPFIRE: {
        for (int i = 0; i < 9; i++) { float a = i * TAU / 9; f.add(g.ghostCube.get(), translate(c + vec3(std::cos(a) * .52f, .08f, std::sin(a) * .52f)) * rotY(-a) * scale(vec3(.2f, .17f + .03f * (i % 3), .26f)), g.stone); }
        for (int i = 0; i < 4; i++) f.add(g.ghostCube.get(), translate(c + vec3(0, .17f, 0)) * rotY(i * PI * .25f) * rotZ(.3f) * scale(vec3(.78f, .1f, .11f)), g.woodDark);
        if (fire) {
          for (int i = 0; i < 6; i++) {   // языки пламени
            float t = time * (3.1f + i * .37f) + i * 2.1f, h = .32f + .16f * std::sin(t) + (i == 0 ? .22f : 0);
            vec3 at = c + vec3(std::sin(t * .7f + i) * .13f * (i > 0), .2f + h * .5f, std::cos(t * .9f + i * 2) * .13f * (i > 0));
            f.add(g.flame.get(), translate(at) * rotY(t) * scale(vec3(.09f, h * .6f, .09f)), i % 2 ? g.fireA : g.fireB, false);
          }
          if (length(c - f.cam.pos) < 70 && lights < 8) { f.light(c + vec3(0, .9f, 0), {1.f, .55f, .2f}, 9.f + 2.f * std::sin(time * 11) + std::sin(time * 23), 14, false, 700 + lights); lights++; }
        }
        break;
      }
      case MD_BED: {
        f.add(g.ghostCube.get(), translate(c + vec3(0, .14f, 0)) * scale(vec3(1.15f, .2f, 2.2f)), g.wood);
        f.add(g.ghostCube.get(), translate(c + vec3(0, .31f, .08f)) * scale(vec3(1.0f, .16f, 1.95f)), g.straw);
        f.add(g.ghostCube.get(), translate(c + vec3(0, .43f, -.72f)) * scale(vec3(.72f, .14f, .4f)), g.cloth);
        f.add(g.ghostCube.get(), translate(c + vec3(0, .41f, .42f)) * rotY(.03f) * scale(vec3(1.04f, .07f, 1.2f)), g.blanket);
        break;
      }
      case MD_PLOT: {
        f.add(g.ghostCube.get(), translate(c + vec3(0, .09f, 0)) * scale(vec3(2.6f, .16f, 2.0f)), g.soil);
        for (int s = -1; s <= 1; s += 2) { f.add(g.ghostCube.get(), translate(c + vec3(0, .13f, s * 1.05f)) * scale(vec3(2.8f, .24f, .12f)), g.wood); f.add(g.ghostCube.get(), translate(c + vec3(s * 1.36f, .13f, 0)) * scale(vec3(.12f, .24f, 2.1f)), g.wood); }
        float grow = .4f + .6f * saturate(p.stored / 2);
        for (int i = 0; i < 12; i++) {
          vec3 at = c + vec3(-.95f + (i % 4) * .63f, .17f, -.62f + (i / 4) * .62f);
          f.add(g.sprout.get(), translate(at) * rotY((float)(i * 53 + p.gx)) * scale(vec3(grow * 1.1f)), g.leaf, true);
          if (i < (int)(p.stored * 2)) f.add(g.flame.get(), translate(at + vec3(.05f, .3f * grow, .03f)) * scale(vec3(.055f)), g.berry, false);
        }
        break;
      }
      case MD_SOLAR: {
        f.add(g.post.get(), T, g.frame);
        mat4 P = translate(c + vec3(0, 1.35f, 0)) * rotX(-.45f);
        f.add(g.panel.get(), P * translate({0, .03f, 0}), g.solar); f.add(g.panelFrame.get(), P, g.frame); break;
      }
      case MD_O2GEN: {
        f.add(g.tank.get(), T, g.hull);
        prop(f, g.compressor, c + vec3(1.2f, 0, -.9f), .7f, 1.2f);
        float pulse = b.powered ? .6f + .4f * std::sin(time * 3.f) : 0;
        f.add(g.ghostCube.get(), translate(c + vec3(.45f, .9f, .36f)) * scale(vec3(.2f, .1f, .03f)), assets::flat({.02f, .1f, .05f}, .3f, 0, {0.f, 3.f * pulse, 1.2f * pulse}), false);
        break;
      }
      case MD_WATER: {
        f.add(g.funnel.get(), T, g.hull);
        prop(f, g.barrel, c + vec3(.95f, 0, .6f), .95f, .3f);
        if (p.stored > .2f) f.add(g.ghostCube.get(), translate(c + vec3(0, 1.0f + p.stored * .04f, 0)) * scale(vec3(.4f, .03f, .4f)), assets::flat({.05f, .25f, .4f}, .08f, .3f, {.02f, .12f, .2f}), false);
        break;
      }
      case MD_GARDEN: {
        f.add(g.planter.get(), T, g.frame);
        for (int s = -1; s <= 1; s += 2) f.add(g.ghostCube.get(), translate(c + vec3(0, .33f, s * .68f)) * scale(vec3(2.5f, .06f, .34f)), g.soil, false);
        float grow = .25f + .75f * saturate(p.stored);
        for (int i = 0; i < 12; i++) f.add(g.sprout.get(), translate(c + vec3(-1.05f + (i % 6) * .42f, .36f, i < 6 ? -.68f : .68f)) * rotY((float)(i * 37 + p.gx)) * scale(vec3(grow)), g.leaf, true);
        if (b.powered) f.add(g.ghostCube.get(), translate(c + vec3(0, 1.77f, 0)) * scale(vec3(2.3f, .03f, .1f)), assets::flat({.3f, .1f, .3f}, .3f, 0, {2.2f, .6f, 2.6f}), false);
        break;
      }
      case MD_LIGHT: {
        f.add(g.lamp.get(), T, g.frame); f.add(g.lampHead.get(), T, g.frame);
        f.add(g.ghostCube.get(), translate(c + vec3(0, 2.93f, 0)) * scale(vec3(.34f, .03f, .24f)), b.powered ? g.lampGlow : g.dark, false);
        prop(f, g.sconce, c + vec3(0, 2.2f, .1f), .35f, 0);
        if (b.powered && lights < 6 && night > .15f && length(c - f.cam.pos) < 80) { f.light(c + vec3(0, 2.8f, 0), {1.f, .95f, .82f}, 14.f * night, 17, false, 700 + lights); lights++; }
        break;
      }
    }
  }
}

void Builder::ghost(Frame& f, const Spot& s, vec3 o, float time) {
  init(); Meshes& g = *m;
  vec3 c = cellPos(o, s.p); const rnd::Material& mat = s.ok ? g.ghostOk : g.ghostBad;
  float k = 1 + .01f * std::sin(time * 6);
  auto cube = [&](vec3 at, vec3 size) { f.add(g.ghostCube.get(), translate(at) * scale(size * k), mat, false); };
  if (const BuildExtra* e = extraOf(s.p.type)) {
    for (const PartDef& q : e->parts) { vec3 at, size; partPlace(*e, s.p.rot, q, at, size); cube(c + at, size); }
    return;
  }
  switch (s.p.type) {
    case MD_FOUNDATION: cube(c + vec3(0, -.15f, 0), {CELL, .3f, CELL}); break;
    case MD_ROOM: case MD_HUT: cube(c + vec3(0, FLOOR * .5f, 0), {CELL, FLOOR, CELL}); break;
    case MD_CAMPFIRE: cube(c + vec3(0, .25f, 0), {1.1f, .5f, 1.1f}); break;
    case MD_BED: cube(c + vec3(0, .25f, 0), {1.2f, .5f, 2.2f}); break;
    case MD_PLOT: cube(c + vec3(0, .15f, 0), {2.8f, .3f, 2.2f}); break;
    case MD_WELL: cube(c + vec3(0, 1.0f, 0), {1.7f, 2.0f, 1.7f}); break;
    case MD_TOTEM: cube(c + vec3(0, 1.35f, 0), {.8f, 2.7f, .5f}); break;
    case MD_WALL: case MD_FENCE: case MD_SPIKES: { float x = (float)DIR[s.p.rot][0], z = (float)DIR[s.p.rot][1]; cube(c + vec3(x * 1.88f, 1.15f, z * 1.88f), {x != 0 ? .25f : CELL, 2.3f, z != 0 ? .25f : CELL}); break; }
    case MD_SOLAR: cube(c + vec3(0, 1.35f, 0), {3.2f, .15f, 2.2f}); cube(c + vec3(0, .6f, 0), {.2f, 1.2f, .2f}); break;
    case MD_O2GEN: cube(c + vec3(0, .68f, 0), {1.5f, 1.35f, 1.1f}); break;
    case MD_WATER: cube(c + vec3(0, .65f, 0), {1.1f, 1.3f, 1.1f}); break;
    case MD_GARDEN: cube(c + vec3(0, .9f, 0), {2.6f, 1.8f, 1.8f}); break;
    case MD_LIGHT: cube(c + vec3(0, 1.55f, 0), {.3f, 3.1f, .3f}); break;
  }
  // где будет дверь
  if (roomModule(s.p.type)) { float x = (float)DIR[s.p.rot][0], z = (float)DIR[s.p.rot][1]; f.add(g.ghostCube.get(), translate(c + vec3(x * 2.02f, 1.1f, z * 2.02f)) * scale(vec3(x != 0 ? .05f : 1.7f, 2.2f, z != 0 ? .05f : 1.7f)), g.ghostOk, false); }
}

// ---------------- сохранение ----------------
std::string Builder::save() const {
  std::ostringstream o;
  for (const Base& b : bases) {
    o << "base " << b.sx << ' ' << b.sy << ' ' << b.planet << ' ' << b.anchor.x << ' ' << b.anchor.y << ' ' << b.anchor.z << ' ' << b.charge << '\n';
    for (const Piece& p : b.pieces) o << "piece " << p.type << ' ' << p.gx << ' ' << p.gy << ' ' << p.gz << ' ' << p.rot << ' ' << p.stored << '\n';
  }
  return o.str();
}
bool Builder::loadLine(const std::string& k, std::istream& r) {
  if (k == "base") { Base b; if (r >> b.sx >> b.sy >> b.planet >> b.anchor.x >> b.anchor.y >> b.anchor.z >> b.charge) bases.push_back(b); return true; }
  if (k == "piece") { Piece p; if (!bases.empty() && (r >> p.type >> p.gx >> p.gy >> p.gz >> p.rot >> p.stored) && p.type >= 0 && p.type < MD_COUNT) bases.back().pieces.push_back(p); return true; }
  return false;
}
