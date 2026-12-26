// Карта миров: система сверху-сбоку (орбиты, планеты, корабль, базы) и соседние звёзды со своими планетами.
#include "game.h"
#include "space.h"
#include "uikit.h"
#include <algorithm>
#include <map>

using namespace kit;

namespace {

const float TILT = .56f;   // наклон плоскости орбит к зрителю

vec3 mix3(vec3 a, vec3 b, float t) { return a + (b - a) * saturate(t); }
ImU32 col(vec3 c, float a = 1) { return rgba(saturate(c.x), saturate(c.y), saturate(c.z), a); }

// цвет поверхности в точке шара (s — единичный вектор), emit — что светится и ночью
vec3 surface(const PlanetDesc& p, vec3 s, vec3& emit) {
  float a = fbm2(s.x * 2.3f + s.z * 1.7f + 5, s.y * 2.6f - s.z * 1.3f, 4, p.seed), b = fbm2(s.x * 5.1f - s.z * 3.3f, s.y * 5.7f + s.z * 2.9f, 3, p.seed + 41);
  vec3 c; emit = vec3(0);
  float pole = sstep(.72f, .9f, std::fabs(s.y) + b * .12f);
  if (p.biome == B_GAS) {
    float band = std::sin(s.y * 11 + a * 2.5f + b * 1.2f);
    c = mix3(p.colA, p.colB, .5f + .5f * band); c = c * (1 + .18f * std::sin(s.y * 29 + b * 4));
    vec3 storm = normalize(vec3(.55f, -.28f, .78f)); float d = length(vec3((s.x - storm.x) * .7f, (s.y - storm.y) * 1.6f, (s.z - storm.z) * .7f));
    c = mix3(c, p.colB * vec3(1.35f, .7f, .55f), sstep(.3f, .12f, d));
  } else if (p.biome == B_FOREST || p.biome == B_OCEAN || (p.water > .35f && p.tempC > -5 && p.tempC < 70 && p.biome != B_TOXIC)) {
    float land = a - (p.water - .5f) * .75f;
    vec3 sea = mix3(vec3(.03f, .14f, .32f), vec3(.08f, .36f, .50f), sstep(-.18f, .02f, land));
    vec3 ground = mix3(p.colA, p.colB * vec3(.8f, .9f, .7f), .5f + b); ground = mix3(ground, vec3(.55f, .47f, .32f), sstep(.28f, .45f, a + b * .3f));
    c = land > .03f ? ground : sea; c = mix3(c, vec3(.92f, .95f, .98f), p.tempC < 30 ? pole : 0);
  } else if (p.biome == B_ICE) {
    c = mix3(vec3(.80f, .87f, .94f), vec3(.52f, .66f, .82f), .5f + a * 1.4f); c = mix3(c, vec3(.34f, .50f, .72f), sstep(.82f, .95f, 1 - std::fabs(b)));
  } else if (p.biome == B_VOLCANIC) {
    c = mix3(vec3(.11f, .09f, .09f), vec3(.27f, .2f, .17f), .5f + a);
    float lava = sstep(.86f, .97f, 1 - std::fabs(b)) * sstep(-.1f, .2f, a);
    emit = vec3(1.f, .38f, .05f) * lava; c = mix3(c, vec3(.9f, .3f, .05f), lava);
  } else if (p.biome == B_TOXIC) {
    c = mix3(p.colA, p.colB, .5f + 1.6f * fbm2(s.x * 2 + a * 2.5f, s.y * 4 + b, 3, p.seed + 9)); emit = vec3(.25f, .5f, .05f) * sstep(.3f, .55f, b) * .5f;
  } else {
    c = mix3(p.colA, p.colB, .5f + a * 1.5f);
    float crater = vnoise2(s.x * 6 + s.z * 3, s.y * 6 - s.z * 4, p.seed + 3);
    if (p.biome == B_BARREN) c = c * (1 - .35f * sstep(.72f, .8f, crater) + .25f * sstep(.66f, .72f, crater) * sstep(.76f, .72f, crater));
    else c = c * (1 + .12f * std::sin((s.y + a * .25f) * 23));
    if (p.tempC < -20) c = mix3(c, vec3(.9f, .93f, .97f), pole);
  }
  return c;
}

// шар с освещением; light — откуда светит звезда (экранные оси, z — к зрителю)
void sphere(ImDrawList* d, ImVec2 o, float R, const PlanetDesc& p, vec3 light, float spin, bool fine = false) {
  if (R < 1.5f) return;
  int nr = fine ? 36 : R > 20 ? 14 : 7, na = fine ? 108 : R > 20 ? 40 : 20;
  light = normalize(light);
  float air = p.biome == B_GAS ? .8f : clampf(p.pressure * .7f, 0, 1);
  vec3 sky = p.co2 > .3f ? vec3(1.f, .66f, .42f) : p.biome == B_TOXIC ? vec3(.75f, .85f, .25f) : p.biome == B_VOLCANIC ? vec3(1.f, .4f, .2f) : p.biome == B_GAS ? mix3(p.colA, vec3(1), .3f) : vec3(.42f, .68f, 1.f);
  float cloud = p.biome == B_GAS ? 0 : saturate(p.humidity * 1.3f - .25f) * saturate(p.pressure);
  if (air > .05f) for (int i = 4; i >= 1; i--) d->AddCircleFilled(o, R * (1 + .045f * i), col(sky, air * .055f), 48);
  auto shade = [&](float x, float y) {
    float z = std::sqrt(std::max(0.f, 1 - x * x - y * y)); vec3 n{x, y, z};
    // осевой наклон и вращение
    vec3 s{x * .95f - y * .31f, -(x * .31f + y * .95f), z};
    float cs = std::cos(spin), sn = std::sin(spin); s = {s.x * cs + s.z * sn, s.y, -s.x * sn + s.z * cs};
    vec3 emit; vec3 c = surface(p, s, emit);
    if (cloud > 0) { float k = fbm2(s.x * 3.1f + s.y * 1.3f + spin, s.y * 4.3f + s.z * 2.2f, 4, p.seed + 500); c = mix3(c, p.biome == B_TOXIC ? vec3(.8f, .82f, .45f) : vec3(.95f), sstep(.3f - cloud * .45f, .55f, k) * .85f); }
    float diff = std::max(0.f, dot(n, light)); float lit = .055f + .98f * std::pow(diff, .85f);
    vec3 out = c * lit + emit * (1 - diff * .7f);
    out = mix3(out, sky * (.15f + diff), air * std::pow(1 - z, 2.2f) * .9f);
    return col(out);
  };
  const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
  int verts = 1 + nr * na, idx = na * 3 + (nr - 1) * na * 6;
  d->PrimReserve(idx, verts);
  unsigned base = d->_VtxCurrentIdx;
  d->PrimWriteVtx(o, uv, shade(0, 0));
  for (int i = 1; i <= nr; i++) {
    float r = std::sin(i / (float)nr * PI * .5f);
    for (int k = 0; k < na; k++) { float a = k * TAU / na; float x = std::cos(a) * r, y = std::sin(a) * r; d->PrimWriteVtx({o.x + x * R, o.y + y * R}, uv, shade(x, y)); }
  }
  for (int k = 0; k < na; k++) { d->PrimWriteIdx((ImDrawIdx)base); d->PrimWriteIdx((ImDrawIdx)(base + 1 + k)); d->PrimWriteIdx((ImDrawIdx)(base + 1 + (k + 1) % na)); }
  for (int i = 1; i < nr; i++) for (int k = 0; k < na; k++) {
    unsigned a = base + 1 + (i - 1) * na + k, b = base + 1 + (i - 1) * na + (k + 1) % na, c = a + na, e = b + na;
    for (unsigned v : {a, c, e, a, e, b}) d->PrimWriteIdx((ImDrawIdx)v);
  }
  d->AddCircle(o, R, col(mix3(vec3(.0f), sky, air), .35f), 64, 1.2f);
}

void ringArc(ImDrawList* d, ImVec2 o, float R, float a0, float a1, vec3 tint) {
  for (int k = 0; k < 7; k++) {
    float r = R * (1.45f + k * .12f), al = k == 3 ? .12f : .5f - k * .035f; ImVec2 prev;
    for (int i = 0; i <= 40; i++) {
      float a = a0 + (a1 - a0) * i / 40.f; float x = std::cos(a) * r, y = std::sin(a) * r * .3f;
      ImVec2 q{o.x + x * .96f - y * .27f, o.y + x * .27f + y * .96f};
      if (i) d->AddLine(prev, q, col(tint * (1 - k * .04f), al), R * .1f + .5f); prev = q;
    }
  }
}
void globe(ImDrawList* d, ImVec2 o, float R, const PlanetDesc& p, vec3 light, float spin, bool fine = false) {
  vec3 tint = mix3(vec3(.8f, .74f, .64f), p.colA, .4f);
  if (p.rings) ringArc(d, o, R, PI, TAU, tint);
  sphere(d, o, R, p, light, spin, fine);
  if (p.rings) ringArc(d, o, R, 0, PI, tint);
}

void star(ImDrawList* d, ImVec2 o, float r, vec3 c, float time) {
  for (int i = 9; i >= 1; i--) d->AddCircleFilled(o, r * (1 + i * .28f), col(c, .028f + .004f * (9 - i)), 48);
  for (int i = 0; i < 12; i++) { float a = i * TAU / 12 + time * .02f, l = r * (2.2f + .9f * vnoise2(i * 3.1f, time * .5f, 8)); d->AddLine(o, {o.x + std::cos(a) * l, o.y + std::sin(a) * l}, col(c, .1f), r * .09f); }
  d->AddCircleFilled(o, r, col(mix3(c, vec3(1), .35f)), 48); d->AddCircleFilled(o, r * .65f, col(mix3(c, vec3(1), .7f)), 48);
}

const SystemDesc& cached(int x, int y) {
  static std::map<std::pair<int, int>, SystemDesc> c; static uint32_t seed = 0;
  if (seed != galaxy::seed || c.size() > 400) { c.clear(); seed = galaxy::seed; }
  auto it = c.find({x, y});
  if (it == c.end()) it = c.emplace(std::make_pair(x, y), galaxy::system(x, y)).first;
  return it->second;
}

bool nearTo(ImVec2 a, ImVec2 b, float r) { float x = a.x - b.x, y = a.y - b.y; return x * x + y * y < r * r; }

}  // namespace

void Game::uiMap() {
  ImGuiIO& io = ImGui::GetIO(); ImVec2 sz = io.DisplaySize;
  ImGui::SetNextWindowPos({0, 0}); ImGui::SetNextWindowSize(sz);
  ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(.006f, .012f, .028f, .98f));
  ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(.07f, .22f, .32f, 1));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(.12f, .42f, .56f, 1));
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(.02f, .05f, .09f, .85f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0}); ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4 * S); ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {10 * S, 8 * S});
  ImGui::PushFont(ui::fontHud);
  ImGui::Begin("##map", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
  ImGui::SetWindowFontScale(16 * S / 48);
  ImDrawList* d = ImGui::GetWindowDrawList();
  float side = 340 * S, w = sz.x - side, h = sz.y;
  // фон: звёзды и туманность
  for (int i = 0; i < 700; i++) { float x = hash2(i, 1, 91) * w, y = hash2(i, 2, 91) * h, b = hash2(i, 3, 91); d->AddCircleFilled({x, y}, (.4f + b * b * 1.3f) * S, rgba(.75f + .25f * hash2(i, 4, 91), .82f, 1.f, .18f + .6f * b * b), 6); }
  if (system.nebula > .05f) for (int i = 0; i < 26; i++) d->AddCircleFilled({hash2(i, 5, system.seed) * w, hash2(i, 6, system.seed) * h}, (60 + 150 * hash2(i, 7, system.seed)) * S, col(system.nebulaColor, .018f * system.nebula), 32);

  ImGui::SetCursorPos({0, 0}); ImGui::InvisibleButton("canvas", {w, h});
  bool hover = ImGui::IsItemHovered();
  if (hover && io.MouseWheel != 0) mapZoom = clampf(mapZoom * std::pow(1.18f, io.MouseWheel), .55f, 5.f);
  if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 4)) { mapPan.x += io.MouseDelta.x; mapPan.y += io.MouseDelta.y; }
  bool clicked = hover && ImGui::IsMouseReleased(0) && std::fabs(ImGui::GetMouseDragDelta(0, 0).x) + std::fabs(ImGui::GetMouseDragDelta(0, 0).y) < 5;
  ImVec2 mouse = io.MousePos;
  d->PushClipRect({0, 0}, {w, h}, true);
  ImVec2 c{w * .5f + mapPan.x, h * .52f + mapPan.y};
  char buf[200];

  if (mapLevel == 0) {
    int n = (int)system.planets.size();
    vec3 shipPos = spacePos; if (onPlanet()) shipPos = space::planetPos(system, pidx);
    float out = space::AU;
    for (int i = 0; i < n; i++) out = std::max(out, length(space::planetPos(system, i)));
    float maxR = std::min(w * .47f, h * .46f / TILT) * mapZoom;
    // расстояния чуть сжаты, чтобы ближние орбиты не слипались
    auto place = [&](vec3 p) { float r = std::sqrt(p.x * p.x + p.z * p.z), a = std::atan2(p.z, p.x), k = maxR * std::pow(std::min(r / out, 1.6f), .62f); return ImVec2{c.x + std::cos(a) * k, c.y + std::sin(a) * k * TILT}; };
    for (int i = 0; i < n; i++) {
      vec3 p = space::planetPos(system, i); float r = std::sqrt(p.x * p.x + p.z * p.z), k = maxR * std::pow(r / out, .62f);
      bool sel = mapSel == i;
      d->AddEllipse(c, {k, k * TILT}, sel ? rgba(.45f, .85f, 1.f, .7f) : rgba(.3f, .5f, .7f, .28f), 0, 128, (sel ? 2.f : 1.f) * S);
    }
    float sr = 22 * S * std::sqrt(clampf(system.starSize, .25f, 3.f)) * std::sqrt(mapZoom);
    struct Item { float y; int i; }; std::vector<Item> order;
    for (int i = 0; i < n; i++) order.push_back({place(space::planetPos(system, i)).y, i});
    order.push_back({c.y, -1});
    std::sort(order.begin(), order.end(), [](const Item& a, const Item& b) { return a.y < b.y; });
    std::vector<ImVec4> labels;   // подписи не налезают друг на друга и на планеты: ниже, выше или сбоку
    auto radius = [&](const PlanetDesc& p) { return clampf((9 + 9 * std::sqrt(p.radiusE)) * (p.biome == B_GAS ? 1.15f : 1.f), 8.f, 38.f) * S * std::sqrt(mapZoom); };
    for (int i = 0; i < n; i++) { ImVec2 q = place(space::planetPos(system, i)); float R = radius(system.planets[(size_t)i]); labels.push_back({q.x - R, q.y - R, q.x + R, q.y + R}); }
    if (loc == LOC_SPACE) { ImVec2 q = place(shipPos); labels.push_back({q.x - 40 * S, q.y - 36 * S, q.x + 40 * S, q.y + 16 * S}); }
    struct Caption { ImVec2 at; std::string name, sub; bool here; };
    std::vector<Caption> captions;   // подписи рисуются после всех шаров — их никто не закрывает
    for (const Item& it : order) {
      if (it.i < 0) {
        star(d, c, sr, system.starColor, time);
        if (system.compSize > 0) star(d, {c.x + sr * 2.4f, c.y - sr * .7f}, sr * .5f * std::sqrt(system.compSize), system.compColor, time);
        continue;
      }
      int i = it.i; const PlanetDesc& p = system.planets[(size_t)i];
      ImVec2 q = place(space::planetPos(system, i));
      float R = radius(p);
      vec3 light{c.x - q.x, c.y - q.y, 0}; light = normalize(light); light.z = .45f;
      globe(d, q, R, p, light, time * .06f + (float)i);
      int moons = space::moonCount(p);
      for (int m = 0; m < moons; m++) { float a = time * (.45f - m * .11f) + m * 2.3f + i, mr = R * (1.75f + m * .42f); d->AddCircleFilled({q.x + std::cos(a) * mr, q.y + std::sin(a) * mr * .42f}, (2.6f - m * .5f) * S * std::sqrt(mapZoom), rgba(.72f, .72f, .7f, .95f)); }
      if (navTarget == i) d->AddCircle(q, R + 9 * S, rgba(1.f, .75f, .25f), 40, 2 * S);
      if (mapSel == i) d->AddCircle(q, R + 5 * S, rgba(.45f, .9f, 1.f), 40, 1.5f * S);
      bool here_ = i == pidx && loc != LOC_JUMP;
      std::string sub = biomeName(p.biome);
      if (p.breathable()) sub += " · воздух";
      if (p.life > .25f) sub += " · жизнь";
      float half = std::max(textSize(14, p.name).x, textSize(11, sub).x) * .5f, lx = q.x, ly = q.y + R + 6 * S;
      const ImVec2 tries[] = {{q.x, q.y + R + 6 * S}, {q.x, q.y - R - 40 * S}, {q.x + R + 12 * S + half, q.y - 17 * S}, {q.x - R - 12 * S - half, q.y - 17 * S}};
      for (const ImVec2& t : tries) {
        bool free_ = true; for (const ImVec4& r : labels) if (t.x + half > r.x && t.x - half < r.z && t.y + 32 * S > r.y && t.y < r.w) { free_ = false; break; }
        if (free_) { lx = t.x; ly = t.y; break; }
      }
      labels.push_back({lx - half, ly, lx + half, ly + 34 * S});
      captions.push_back({{lx, ly}, p.name, sub, here_});
      if (visited.count((uint64_t)system.seed << 8 | (uint32_t)i)) d->AddCircleFilled({q.x + R * .85f, q.y - R * .85f}, 3.5f * S, rgba(.5f, 1.f, .65f));
      int bases = 0; for (const Base& b : base.bases) bases += Builder::here(b, gx, gy, i);
      if (bases) { ImVec2 m{q.x - R - 8 * S, q.y - R * .5f}; d->AddTriangleFilled({m.x, m.y - 7 * S}, {m.x - 6 * S, m.y}, {m.x + 6 * S, m.y}, rgba(1.f, .72f, .25f)); d->AddRectFilled({m.x - 4 * S, m.y}, {m.x + 4 * S, m.y + 6 * S}, rgba(1.f, .72f, .25f)); }
      if (clicked && nearTo(mouse, q, R + 12 * S)) { mapSel = i; audio::play(SFX_CLICK, .5f); }
      if (here_ && onPlanet()) text(d, {q.x, (ly > q.y - R ? q.y - R - 22 * S : q.y + R + 8 * S)}, 12, rgba(.6f, 1.f, .7f), "ВЫ ЗДЕСЬ", 1);
    }
    for (const Caption& k : captions) {
      text(d, k.at, 14, k.here ? rgba(.6f, 1.f, .7f) : rgba(.86f, .93f, 1.f), k.name, 1);
      text(d, {k.at.x, k.at.y + 17 * S}, 11, rgba(.62f, .74f, .86f, .9f), k.sub, 1, 0, false);
    }
    // станции в космосе
    for (const Base& b : base.bases) if (Builder::here(b, gx, gy, -1)) {
      ImVec2 q = place(b.anchor); q.y -= 8 * S;
      d->AddRect({q.x - 5 * S, q.y - 5 * S}, {q.x + 5 * S, q.y + 5 * S}, rgba(1.f, .72f, .25f), 1, 0, 2 * S); text(d, {q.x + 9 * S, q.y - 8 * S}, 11, rgba(1.f, .78f, .4f), "станция");
    }
    // корабль
    if (loc == LOC_SPACE) {
      ImVec2 q = place(shipPos); vec3 f = shipForward(); float a = std::atan2(f.z * TILT, f.x);
      auto at = [&](float ang, float r) { return ImVec2{q.x + std::cos(a + ang) * r * S, q.y + std::sin(a + ang) * r * S}; };
      d->AddCircle(q, 15 * S, rgba(.45f, 1.f, .65f, .35f + .3f * std::sin(time * 4)), 32, 1.5f * S);
      d->AddTriangleFilled(at(0, 13), at(2.5f, 9), at(-2.5f, 9), rgba(.5f, 1.f, .7f));
      text(d, {q.x, q.y - 34 * S}, 12, rgba(.6f, 1.f, .7f), "КОРАБЛЬ", 1);
    }
    if (courseSet) { vec3 v = courseDir(); float a = std::atan2(v.z * TILT, v.x); ImVec2 from = place(shipPos), to{from.x + std::cos(a) * 90 * S, from.y + std::sin(a) * 90 * S}; d->AddLine(from, to, rgba(1.f, .6f, .25f, .85f), 2 * S); text(d, {to.x, to.y}, 11, rgba(1.f, .65f, .3f), "прыжок: " + course.star, 1); }
  } else {
    float range = sys.warpRange(), view = std::max(range * 1.05f, 5.f) / mapZoom, k = std::min(w, h) * .5f / view;
    vec2 me = galaxy::starPos(gx, gy);
    d->AddCircle(c, range * k, rgba(.35f, .85f, 1.f, .5f), 128, 1.5f * S);
    text(d, {c.x, c.y - range * k - 18 * S}, 12, rgba(.4f, .85f, 1.f, .8f), "дальность прыжка", 1);
    float zk = std::sqrt(mapZoom);
    std::vector<std::pair<int, int>> stars = galaxy::neighbours(gx, gy, view * 1.7f);
    if (std::find(stars.begin(), stars.end(), std::make_pair(gx, gy)) == stars.end()) stars.push_back({gx, gy});
    for (auto& [x, y] : stars) {
      vec2 p = galaxy::starPos(x, y); ImVec2 q{c.x + (p.x - me.x) * k, c.y + (p.y - me.y) * k};
      if (q.x < -90 || q.y < -90 || q.x > w + 90 || q.y > h + 90) continue;
      const SystemDesc& sd = cached(x, y); bool in = galaxy::distance(gx, gy, x, y) <= range, mine = x == gx && y == gy, sel = haveStar && x == starX && y == starY;
      float sr = (4.5f + std::min(sd.lum, 3.f)) * S * zk;
      star(d, q, sr, sd.starColor, time + x * 3.f);
      if (sd.compSize > 0) d->AddCircleFilled({q.x + sr * 1.6f, q.y - sr}, sr * .5f, col(sd.compColor));
      for (int i = 0; i < (int)sd.planets.size(); i++) {
        const PlanetDesc& pl = sd.planets[(size_t)i];
        float orbit = (13 + 6.5f * i) * S * zk, a = hash2(i, 0, pl.seed) * TAU + time * .16f / (1 + i);
        d->AddEllipse(q, {orbit, orbit * TILT}, rgba(.4f, .6f, .8f, sel ? .45f : .15f), 0, 48, 1);
        ImVec2 at{q.x + std::cos(a) * orbit, q.y + std::sin(a) * orbit * TILT};
        float R = (pl.biome == B_GAS ? 5.f : 2.4f + std::sqrt(pl.radiusE)) * S * zk;
        globe(d, at, R, pl, {q.x - at.x, q.y - at.y, orbit * .5f}, time * .1f);
        if (visited.count((uint64_t)sd.seed << 8 | (uint32_t)i)) d->AddCircle(at, R + 2.5f * S, rgba(.5f, 1.f, .65f), 16, 1.3f * S);
      }
      float ext = (13 + 6.5f * std::max(0, (int)sd.planets.size() - 1)) * S * zk;
      if (sel) d->AddCircle(q, ext + 8 * S, rgba(1.f, .68f, .22f), 64, 2 * S);
      if (mine) d->AddCircle(q, ext + 8 * S, rgba(.45f, 1.f, .65f), 64, 2 * S);
      text(d, {q.x, q.y + ext * TILT + 8 * S}, 12, mine ? rgba(.6f, 1.f, .7f) : rgba(.85f, .92f, 1.f, in ? 1.f : .45f), mine ? sd.name + " — вы здесь" : sd.name, 1);
      if (clicked && nearTo(mouse, q, std::max(ext, 16 * S))) { haveStar = true; starX = x; starY = y; audio::play(SFX_CLICK, .5f); }
    }
  }
  d->PopClipRect();

  // заголовок и переключатель
  text(d, {24 * S, 18 * S}, 26, rgba(.92f, .97f, 1.f), mapLevel == 0 ? "Система " + system.name : "Соседние звёзды");
  if (mapLevel == 0) snprintf(buf, sizeof buf, "звезда класса %s · планет %d · %.1f св. лет от начала", system.starClass.c_str(), (int)system.planets.size(), system.distLy);
  else snprintf(buf, sizeof buf, "топливо %.0f · дальность катушек %.0f св. лет · посещено миров %d", sys.fuel, sys.warpRange(), (int)visited.size());
  text(d, {24 * S, 50 * S}, 13, rgba(.6f, .78f, .95f), buf, 0, 0, false);
  text(d, {24 * S, h - 30 * S}, 12, rgba(.6f, .7f, .82f, .8f), "колесо — приближение · тянуть мышью — сдвиг · щелчок — выбрать · M — закрыть", 0, 0, false);
  ImGui::SetCursorPos({24 * S, 76 * S});
  if (button("Эта система", 160, mapLevel != 0)) { mapLevel = 0; mapZoom = 1; mapPan = {0, 0}; }
  ImGui::SameLine(); if (button("Соседние звёзды", 200, mapLevel != 1)) { mapLevel = 1; mapZoom = 1.4f; mapPan = {0, 0}; }

  // панель справа
  ImGui::SetCursorPos({w, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {16 * S, 16 * S});
  ImGui::BeginChild("side", {side, h}, ImGuiChildFlags_AlwaysUseWindowPadding);
  ImDrawList* sd_ = ImGui::GetWindowDrawList();
  auto portrait = [&](const PlanetDesc& p) {
    ImVec2 o = ImGui::GetCursorScreenPos(); float R = 78 * S;
    globe(sd_, {o.x + side * .5f - 16 * S, o.y + R + 22 * S}, p.rings ? R * .72f : R, p, {-.7f, -.35f, .6f}, time * .09f, true);
    ImGui::Dummy({1, R * 2 + 46 * S});
  };
  auto facts = [&](const PlanetDesc& p) {
    ImGui::TextColored({.5f, .88f, 1, 1}, "%s — %s", p.name.c_str(), biomeName(p.biome));
    if (p.relief || p.theme) ImGui::TextColored({1, .82f, .5f, 1}, "%s%s%s", reliefName(p.relief), p.relief && p.theme ? " · " : "", themeName(p.theme));
    ImGui::Text("Орбита %.2f а.е. · лун %d%s", p.orbitAU, space::moonCount(p), p.rings ? " · кольца" : "");
    if (p.landable()) {
      ImGui::Text("Тяжесть %.2f g · %.0f °C · %.2f атм", p.gravity / 9.81f, p.tempC, p.pressure);
      ImGui::Text("Влажность %.0f%% · вода %.0f%%", p.humidity * 100, p.water * 100);
      ImGui::Text("Радиация %.0f%% · ветер %.0f м/с", p.radiation * 100, p.wind);
      ImGui::TextWrapped("Почва: %s, pH %.1f", p.soil.name.c_str(), p.soil.ph);
      ImGui::TextColored(p.breathable() ? ImVec4{.5f, 1, .6f, 1} : ImVec4{1, .65f, .4f, 1}, "%s", p.breathable() ? "Воздух пригоден" : p.toxin > .004f ? "Ядовитая атмосфера" : "Воздух непригоден");
      std::string res; for (int i = 0; i < R_COUNT; i++) if (p.res[i] > 0) { if (!res.empty()) res += ", "; res += resName(i); }
      ImGui::TextWrapped("Ресурсы: %s", res.empty() ? "нет" : res.c_str());
      ImGui::Text("Жизнь: %s", p.life <= .02f ? "нет сигналов" : p.life < .25f ? "слабые сигналы" : p.life < .6f ? "умеренная" : "буйная");
    } else ImGui::TextWrapped("Газовый гигант: садиться некуда, с орбиты можно зачерпнуть топливо.");
  };
  if (mapLevel == 0 && mapSel >= 0 && mapSel < (int)system.planets.size()) {
    const PlanetDesc& p = system.planets[(size_t)mapSel];
    portrait(p); facts(p);
    int bases = 0; for (const Base& b : base.bases) bases += Builder::here(b, gx, gy, mapSel);
    if (bases) ImGui::TextColored({1, .76f, .35f, 1}, "Ваших баз: %d", bases);
    if (loc == LOC_SPACE) ImGui::Text("Лететь: %.2f а.е.", length(space::planetPos(system, mapSel) - spacePos) / space::AU);
    ImGui::Separator();
    if (loc != LOC_JUMP && !(mapSel == pidx && onPlanet())) {
      if (button(navTarget == mapSel ? "Снять метку" : "Отметить меткой", 300)) navTarget = navTarget == mapSel ? -1 : mapSel;
      ImGui::TextWrapped(loc == LOC_SPACE ? "Наведите нос на метку и жмите W (Shift — суперскорость)." : "Взлетайте выше 600 м и летите по метке.");
    }
  } else if (mapLevel == 1 && haveStar) {
    const SystemDesc& s = cached(starX, starY); float ly = galaxy::distance(gx, gy, starX, starY); bool mine = starX == gx && starY == gy;
    ImGui::TextColored({.5f, .88f, 1, 1}, "%s · класс %s", s.name.c_str(), s.starClass.c_str());
    ImGui::Text("%.1f св. лет · топливо на прыжок %.0f", ly, sys.jumpFuel(ly));
    ImGui::Text("Опасность: %s", s.danger < .25f ? "низкая" : s.danger < .55f ? "средняя" : "высокая");
    ImGui::Separator();
    for (int i = 0; i < (int)s.planets.size(); i++) {
      const PlanetDesc& p = s.planets[(size_t)i]; ImVec2 o = ImGui::GetCursorScreenPos(); ImGui::PushID(i);
      bool can = !mine && ly <= sys.warpRange() && p.landable() && loc != LOC_JUMP;
      if (ImGui::InvisibleButton("row", {side - 32 * S, 52 * S}) && can) { panel = P_NONE; jumpTo(starX, starY, i); }   // из кресла щелчок сразу прыгает
      if (ImGui::IsItemHovered() && can) sd_->AddRectFilled(o, {o.x + side - 32 * S, o.y + 52 * S}, rgba(.12f, .42f, .56f, .45f), 5 * S);
      globe(sd_, {o.x + 30 * S, o.y + 26 * S}, (p.biome == B_GAS ? 19.f : 15.f) * S, p, {-.7f, -.35f, .6f}, time * .1f);
      text(sd_, {o.x + 66 * S, o.y + 8 * S}, 13, rgba(.9f, .95f, 1.f), p.name + " — " + biomeName(p.biome));
      std::string info = p.landable() ? std::string(p.breathable() ? "дышать можно" : "в скафандре") + (p.life > .25f ? " · жизнь" : "") + " · " + std::to_string((int)p.tempC) + " °C" : "газовый гигант";
      if (visited.count((uint64_t)s.seed << 8 | (uint32_t)i)) info += " · были";
      text(sd_, {o.x + 66 * S, o.y + 29 * S}, 11, rgba(.62f, .74f, .86f), info, 0, 0, false);
      ImGui::PopID();
    }
    ImGui::Separator();
    if (mine) ImGui::TextWrapped("Это ваша система.");
    else if (ly > sys.warpRange()) ImGui::TextWrapped("Слишком далеко для катушек: сначала прыгните поближе или усильте их.");
    else ImGui::TextWrapped(who == IN_SHIP ? "Щёлкните по миру — корабль сразу прыгнет к нему." : "Щёлкните по миру, чтобы проложить курс. Затем сядьте за штурвал и нажмите J.");
  } else ImGui::TextWrapped(mapLevel == 0 ? "Щёлкните по планете." : "Щёлкните по звезде. У каждой нарисованы её миры.");
  ImGui::Dummy({1, 6 * S});
  if (button("Закрыть (M)", 300)) panel = P_NONE;
  ImGui::EndChild(); ImGui::PopStyleVar();

  ImGui::End(); ImGui::PopFont(); ImGui::PopStyleVar(4); ImGui::PopStyleColor(4);
}
