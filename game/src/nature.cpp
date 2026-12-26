// Погода и исполинские природные объекты.
#include "planet.h"
#include <cmath>

// ---------------- погода ----------------
void Planet::tickWeather(float time, float dt, vec3 eye) {
  float flash = wx.flash * std::exp(-dt * 7); vec3 bolt = wx.bolt; int kind = wx.boltKind;
  wx = Weather(); wx.flash = flash; wx.bolt = bolt; wx.boltKind = kind;
  setSeason(time);
  if (desc.pressure < .12f) { wx.name = "вакуум"; return; }
  float front = forceFront >= 0 ? forceFront : sstep(.02f, .45f, fbm2(time / 170.f + (float)(desc.seed % 97), 3.7f, 3, desc.seed + 70)) * sstep(60.f, 150.f, time);
  bool wet = desc.humidity > .12f, dusty = desc.biome == B_DESERT || desc.biome == B_STEPPE || (desc.biome == B_BARREN && !wet);
  wx.cloud = sstep(0.f, .5f, front);
  if (desc.biome == B_VOLCANIC) { wx.ash = sstep(.2f, .8f, front); if (wx.ash > .5f) wx.name = "пеплопад"; }
  else if (dusty && desc.wind > 1.2f) { wx.sand = sstep(.45f, .9f, front); if (wx.sand > .5f) wx.name = "песчаная буря"; else if (wx.sand > .05f) wx.name = "пыльный ветер"; }
  else if (wet && tempNow() > 1) { wx.rain = sstep(.22f, .8f, front); wx.storm = sstep(.72f, .93f, front); if (wx.storm > .3f) wx.name = desc.biome == B_TOXIC ? "кислотная гроза" : "гроза"; else if (wx.rain > .05f) wx.name = desc.biome == B_TOXIC ? "кислотный дождь" : "дождь"; }
  else if (wet || desc.biome == B_ICE) { wx.snow = sstep(.2f, .8f, front); if (wx.snow > .6f && desc.wind > 2) wx.name = "метель"; else if (wx.snow > .05f) wx.name = "снег"; }
  if (std::string(wx.name) == "ясно" && wx.cloud > .5f) wx.name = "пасмурно";
  if (wx.storm > .1f) {
    nextBolt -= dt * wx.storm;
    if (nextBolt <= 0) {
      Rng r((uint64_t)(time * 1000) ^ desc.seed);
      nextBolt = r.range(3.5f, 11); wx.flash = 1; wx.struck = true; wx.boltKind = r.irange(0, 2);
      float a = r.range(0, TAU), d = r.range(90, 520); float x = eye.x + std::cos(a) * d, z = eye.z + std::sin(a) * d;
      wx.bolt = {x, height(x, z), z};
    }
  }
}

float Planet::airTemp(float x, float z, float dayT) const {
  // сухой и разреженный воздух не держит тепло: днём пекло, ночью мороз
  float swing = lerpf(30.f, 8.f, saturate(desc.humidity * 1.2f + desc.water * .4f)) + (desc.pressure < .3f ? 16.f : 0.f);
  return temperature(x, z) + swing * .5f * std::sin((dayT - .3f) * TAU) - 5 * wx.rain - 4 * wx.snow - 2 * wx.ash;
}

// ---------------- исполины ----------------
const char* Planet::landmarkName(int type) {
  static const char* n[] = {"Каменная арка", "Столбовые скалы", "Кристаллы", "Гигантский гриб", "Парящие глыбы"};
  return type >= 0 && type < LM_COUNT ? n[type] : "";
}

static void lump(MeshData& d, float amount, float freq, uint32_t seed) {   // неровная порода
  for (auto& v : d.v) {
    float n = fbm2(v.px * freq + v.py * freq * .7f, v.pz * freq - v.py * freq, 3, seed), m = vnoise2(v.py * freq * 3.5f + 11, (v.px + v.pz) * freq * .6f, seed + 5) - .5f;
    float k = (n + m * .45f) * amount;
    v.px += v.nx * k; v.py += v.ny * k * .5f; v.pz += v.nz * k;
  }
  mg::computeNormals(d);
}
static std::unique_ptr<GpuMesh> done(MeshData& d) { for (auto& v : d.v) v.col[0] = v.col[1] = v.col[2] = v.col[3] = 255; mg::finish(d); return upload(d); }

void Planet::freeMarks() {
  auto rel = [](std::unique_ptr<GpuMesh>& m) { if (m) meshes::release(m.release()); };
  for (int t = 0; t < LM_COUNT; t++) for (int v = 0; v < 3; v++) { rel(mark[t][v]); rel(glow[t][v]); }
  for (auto& b : boltMesh) rel(b);
  marks.clear();
}

void Planet::buildMarks() {
  freeMarks();
  markTypes.clear();
  switch (desc.biome) {
    case B_DESERT: case B_STEPPE: markTypes = {LM_ARCH, LM_SPIRES}; break;
    case B_BARREN: markTypes = {LM_SPIRES, LM_CRYSTAL, LM_ARCH}; break;
    case B_VOLCANIC: markTypes = {LM_SPIRES, LM_CRYSTAL}; break;
    case B_ICE: markTypes = {LM_CRYSTAL, LM_ARCH, LM_CRYSTAL}; break;
    case B_TOXIC: markTypes = {LM_SHROOM, LM_SPIRES, LM_SHROOM}; break;
    case B_OCEAN: markTypes = {LM_ARCH, LM_SPIRES, LM_SHROOM}; break;
    default: markTypes = desc.life > .5f ? std::vector<int>{LM_SHROOM, LM_ARCH, LM_SPIRES} : std::vector<int>{LM_ARCH, LM_SPIRES}; break;
  }
  if (Rng(desc.seed ^ 0xF10A7u).chance(.3f) || desc.volcanism > .6f) markTypes.push_back(LM_FLOAT);
  for (int v = 0; v < 3; v++) {
    Rng r(desc.seed * 7 + (uint32_t)v * 977);
    {   // арка: опоры шириной в ступню, пролёт тоньше
      MeshData d; std::vector<vec3> path; std::vector<float> rad; int n = 40; float tall = r.range(.7f, 1.25f), lean = r.range(-.15f, .15f);
      for (int i = 0; i <= n; i++) {
        float t = (float)i / n, a = PI * t;
        path.push_back({-std::cos(a) * (1 + lean * t), std::sin(a) * tall - .12f, (vnoise2(t * 4, (float)v, desc.seed) - .5f) * .25f});
        rad.push_back((.13f + .17f * std::pow(std::fabs(std::cos(a)), 2.f)) * (.8f + .5f * vnoise2(t * 9, 3.f + v, desc.seed)));
      }
      d = mg::tube(path, rad, 18); lump(d, .11f, 5, desc.seed + v); mark[LM_ARCH][v] = done(d);
    }
    {   // столбы: слоистые, с «шапками»
      MeshData d;
      for (int c = 0; c < 7; c++) {
        float h = c == 0 ? r.range(1.3f, 1.8f) : r.range(.25f, 1.1f), w = c == 0 ? .2f : r.range(.07f, .17f), a = r.range(0, TAU), q = c == 0 ? 0 : r.range(.22f, .75f);
        std::vector<vec2> pr{{w * 1.9f, -.12f}}; int n = 22;
        for (int i = 0; i <= n; i++) {
          float t = (float)i / n, layer = vnoise2(t * h * 13, (float)c * 3.1f, desc.seed + v);
          float cap = t > .86f ? 1.25f : t > .74f ? .72f : 1;
          pr.push_back({w * (1.25f - .55f * t) * (.72f + .6f * layer) * cap, t * h});
        }
        pr.push_back({w * .2f, h * 1.02f}); pr.push_back({.001f, h * 1.025f});
        MeshData one = mg::lathe(pr, 14); lump(one, w * .45f, 9, desc.seed + c * 17 + v);
        mg::append(d, one, translate({std::cos(a) * q, 0, std::sin(a) * q}) * rotY(r.range(0, TAU)));
      }
      mark[LM_SPIRES][v] = done(d);
    }
    {   // кристаллы: шестигранники пучком
      MeshData d, core;
      for (int c = 0; c < 9; c++) {
        float h = c == 0 ? 1.5f : r.range(.3f, 1.f), w = c == 0 ? .17f : r.range(.05f, .12f), a = r.range(0, TAU), tilt = c == 0 ? r.range(-.12f, .12f) : r.range(.25f, .95f);
        MeshData one = mg::lathe({{w * .7f, -.15f}, {w, h * .25f}, {w * .92f, h * .78f}, {.001f, h}}, 6); mg::computeNormals(one);
        // плоские грани
        MeshData flatOne; for (size_t k = 0; k + 2 < one.i.size(); k += 3) {
          Vertex va = one.v[one.i[k]], vb = one.v[one.i[k + 1]], vc = one.v[one.i[k + 2]];
          vec3 A{va.px, va.py, va.pz}, B{vb.px, vb.py, vb.pz}, C{vc.px, vc.py, vc.pz}, nn = cross(B - A, C - A); if (length(nn) < 1e-7f) continue; nn = normalize(nn);
          for (Vertex* p : {&va, &vb, &vc}) { p->nx = nn.x; p->ny = nn.y; p->nz = nn.z; flatOne.i.push_back((uint32_t)flatOne.v.size()); flatOne.v.push_back(*p); flatOne.box.add({p->px, p->py, p->pz}); }
        }
        mat4 M = rotY(a) * rotZ(tilt);
        mg::append(c % 3 == 0 ? core : d, flatOne, M);
      }
      mark[LM_CRYSTAL][v] = done(d); glow[LM_CRYSTAL][v] = done(core);
    }
    {   // гриб: кривая ножка, купол и светящиеся пластинки
      float H = r.range(1.1f, 1.6f), R = r.range(.55f, .85f), bx = r.range(-.25f, .25f), bz = r.range(-.25f, .25f);
      std::vector<vec3> path; std::vector<float> rad; int n = 20;
      for (int i = 0; i <= n; i++) { float t = (float)i / n; path.push_back({bx * t * t, t * H - .1f, bz * t * t}); rad.push_back(.16f * (1.6f - 1.f * std::sqrt(t)) + (t > .9f ? .04f : 0)); }
      MeshData d = mg::tube(path, rad, 16, false); lump(d, .03f, 8, desc.seed + v);
      std::vector<vec2> cap{{R * .97f, -.02f}}; for (int i = 0; i <= 10; i++) { float a = (float)i / 10 * PI * .5f; cap.push_back({R * std::cos(a) + .001f, .38f * R * std::sin(a)}); }
      MeshData top = mg::lathe(cap, 40); lump(top, .11f, 5, desc.seed + 3 + v);
      vec3 head = path.back(); mg::append(d, top, translate(head));
      mg::append(d, mg::lathe({{.14f, -.06f}, {R * .55f, -.022f}, {R * .96f, -.018f}}, 40), translate(head));   // испод шляпки
      mark[LM_SHROOM][v] = done(d);
      MeshData gills;
      for (int i = 0; i < 44; i++) {   // светящиеся пластинки лучами
        float a = TAU * i / 44; vec3 u{std::cos(a), 0, std::sin(a)};
        mg::append(gills, mg::tube({head + u * .15f + vec3(0, -.075f, 0), head + u * (R * .55f) + vec3(0, -.036f, 0), head + u * (R * (i & 1 ? .93f : .76f)) + vec3(0, -.026f, 0)}, {.009f, .007f, .002f}, 4, false), mat4());
      }
      for (int i = 0; i < 26; i++) {   // пятна на куполе
        float a = r.range(0, TAU), e = r.range(.15f, 1.35f), s = r.range(.018f, .05f);
        mg::append(gills, mg::ellipsoid({s, s * .55f, s}, 8, 6), translate(head + vec3(R * std::cos(e) * std::cos(a), .38f * R * std::sin(e) + .012f, R * std::cos(e) * std::sin(a))));
      }
      glow[LM_SHROOM][v] = done(gills);
    }
    {   // парящие глыбы: плоская макушка, клинья вниз
      MeshData d, g;
      for (int c = 0; c < 6; c++) {
        float s = c == 0 ? .55f : r.range(.08f, .22f), a = r.range(0, TAU), q = c == 0 ? 0 : r.range(.7f, 1.6f), y = c == 0 ? 0 : r.range(-.6f, .7f);
        MeshData one = mg::lathe({{.001f, -1.5f}, {.25f, -1.05f}, {.5f, -.7f}, {.8f, -.3f}, {1.f, -.02f}, {.93f, .12f}, {.5f, .17f}, {.001f, .2f}}, 18);
        lump(one, .34f, 3.2f, desc.seed + c * 31 + v);
        vec3 at{std::cos(a) * q, y, std::sin(a) * q};
        mg::append(d, one, translate(at) * rotY(a) * scale(vec3(s)));
        mg::append(g, mg::lathe({{.001f, -.55f}, {.07f, -.2f}, {.001f, .1f}}, 6), translate(at + vec3(0, -s * 1.45f, 0)) * scale(vec3(s * 1.4f)));
      }
      mark[LM_FLOAT][v] = done(d); glow[LM_FLOAT][v] = done(g);
    }
    {   // молния: ломаная сверху вниз с ветвями (высота 1)
      MeshData d; std::vector<vec3> main{{0, 0, 0}}; int n = 16;
      for (int i = 1; i <= n; i++) main.push_back({r.range(-.05f, .05f) * (i < n), (float)i / n, r.range(-.05f, .05f) * (i < n)});
      mg::append(d, mg::tube(main, std::vector<float>(main.size(), .0028f), 4, false), mat4());
      for (int b = 0; b < 5; b++) {
        std::vector<vec3> br{main[(size_t)r.irange(4, n - 1)]}; vec3 dir{r.range(-1, 1), -.7f, r.range(-1, 1)}; dir = normalize(dir);
        for (int i = 0; i < 6; i++) br.push_back(br.back() + dir * .035f + vec3(r.range(-.015f, .015f), r.range(-.01f, .01f), r.range(-.015f, .015f)));
        mg::append(d, mg::tube(br, std::vector<float>(br.size(), .0012f), 3, false), mat4());
      }
      boltMesh[v] = done(d);
    }
  }
}

const Planet::Landmark& Planet::landmark(int rx, int rz) const {
  uint64_t id = key(rx, rz); auto it = marks.find(id); if (it != marks.end()) return it->second;
  Landmark m; Rng r((uint64_t)desc.seed * 2654435761u ^ id * 0x9E3779B97F4A7C15ull);
  float x = (rx + r.range(.18f, .82f)) * REGION, z = (rz + r.range(.18f, .82f)) * REGION;
  bool first = rx == (int)std::floor(landing.x / REGION) && rz == (int)std::floor(landing.z / REGION);
  if (first) {   // один такой виден прямо от места первой посадки
    for (int k = 0; k < 24; k++) { float a = r.range(0, TAU), d = r.range(130, 230); x = landing.x + std::cos(a) * d; z = landing.z + std::sin(a) * d; if (!water || height(x, z) > waterLevel + 1) break; }
  }
  if (!markTypes.empty() && (first || r.chance(.55f))) {
    int type = markTypes[(size_t)r.irange(0, (int)markTypes.size() - 1)];
    static const float lo[LM_COUNT] = {22, 24, 13, 13, 16}, hi[LM_COUNT] = {52, 55, 30, 30, 30};
    float size = r.range(lo[type], hi[type]), h = height(x, z);
    bool under = water && h < waterLevel + .5f;
    if (type == LM_ARCH) { float yaw = r.range(0, TAU); h = std::min(h, std::min(height(x + std::cos(yaw) * size, z - std::sin(yaw) * size), height(x - std::cos(yaw) * size, z + std::sin(yaw) * size))); m.yaw = yaw; }
    else m.yaw = r.range(0, TAU);
    bool ok = !under || (desc.biome == B_OCEAN && (type == LM_ARCH || type == LM_SPIRES) && !lava) || type == LM_FLOAT;
    if (ok && std::hypot(x - landing.x, z - landing.z) > 70) {
      if (type == LM_FLOAT) h = std::max(h, water ? waterLevel : h) + r.range(38, 85);
      m.p = {x, h - size * .02f, z}; m.size = size; m.type = type; m.variant = r.irange(0, 2);
    }
  }
  return marks.emplace(id, m).first->second;
}

void Planet::drawMarks(Frame& f, float time) {
  vec3 eye = f.cam.pos; float reach = SPAN * VIEW;
  float night = saturate(1 - f.sun.energy * .7f);
  rnd::Material rock = assets::pbr(layers[1], tintB, .92f, 0);
  Rng c(desc.seed ^ 0xC01025u);
  vec3 hues[] = {{.25f, .9f, 1.f}, {.9f, .35f, 1.f}, {.35f, 1.f, .55f}, {1.f, .65f, .2f}};
  vec3 hue = desc.biome == B_VOLCANIC ? vec3(1.f, .34f, .06f) : desc.biome == B_ICE ? vec3(.35f, .75f, 1.f) : hues[c.irange(0, 3)];
  int n = (int)(reach / REGION) + 1, cx = (int)std::floor(eye.x / REGION), cz = (int)std::floor(eye.z / REGION);
  int lit = 0;
  for (int j = cz - n; j <= cz + n; j++) for (int i = cx - n; i <= cx + n; i++) {
    const Landmark& m = landmark(i, j); if (m.type < 0) continue;
    float d = std::hypot(m.p.x - eye.x, m.p.z - eye.z); if (d > reach) continue;
    vec3 at = m.p; float yaw = m.yaw;
    if (m.type == LM_FLOAT) { at.y += std::sin(time * .23f + m.yaw * 5) * 1.2f; yaw += time * .012f; }
    mat4 M = translate(at) * rotY(yaw) * scale(vec3(m.size));
    bool shadow = d < 260;
    if (m.type == LM_CRYSTAL) {
      rnd::Material g; g.flags = 8; g.albedo = vec4(lerp(hue, vec3(1), .35f) * .55f, 1); g.rough = .06f; g.metal = .35f; g.emission = hue * (.05f + .5f * night);
      f.add(mark[m.type][m.variant].get(), M, g, shadow);
      g.emission = hue * (.5f + 2.2f * night); f.add(glow[m.type][m.variant].get(), M, g, false);
    } else {
      rnd::Material mm = rock; mm.uv = {m.size / 9, m.size / 9, 0, 0};
      if (m.type == LM_SHROOM) mm = assets::pbr("moss_rock", lerp(vec3(.9f, .72f, .6f), hue * 1.3f, .4f), .75f, 0, {m.size / 5, m.size / 5});
      f.add(mark[m.type][m.variant].get(), M, mm, shadow);
      if (glow[m.type][m.variant]) {
        rnd::Material g; g.flags = 8; g.albedo = vec4(hue * .4f, 1); g.rough = .4f; g.emission = hue * (.2f + (m.type == LM_SHROOM ? 1.3f : 2.6f) * night);
        f.add(glow[m.type][m.variant].get(), M, g, false);
      }
    }
    if (night > .3f && d < 200 && lit < 4 && (m.type == LM_SHROOM || m.type == LM_CRYSTAL || m.type == LM_FLOAT)) {
      lit++; float up = m.type == LM_SHROOM ? m.size * .95f : m.type == LM_CRYSTAL ? m.size * .5f : -m.size * .9f;
      f.light(at + vec3(0, up, 0), hue, m.size * m.size * .22f * night, m.size * 2.2f, false);
    }
  }
  // молния
  if (wx.flash > .12f && boltMesh[wx.boltKind]) {
    rnd::Material g; g.flags = 2 | 8; g.albedo = vec4(vec3(.8f, .85f, 1.f) * (6 * wx.flash), 1); g.emission = vec3(.7f, .78f, 1.f) * (12 * wx.flash);
    f.add(boltMesh[wx.boltKind].get(), translate(wx.bolt) * rotY((float)wx.boltKind) * scale(vec3(330)), g, false);
    f.light(wx.bolt + vec3(0, 25, 0), {.7f, .78f, 1.f}, 4000 * wx.flash, 160, false);
  }
}

void Planet::collideMarks(vec3& p, float radius) const {
  int cx = (int)std::floor(p.x / REGION), cz = (int)std::floor(p.z / REGION);
  auto push = [&](float x, float z, float r) {
    float dx = p.x - x, dz = p.z - z, d = std::sqrt(dx * dx + dz * dz), m = r + radius;
    if (d < m && d > 1e-3f) { p.x += dx / d * (m - d); p.z += dz / d * (m - d); }
  };
  for (int j = cz - 1; j <= cz + 1; j++) for (int i = cx - 1; i <= cx + 1; i++) {
    const Landmark& m = landmark(i, j); if (m.type < 0 || m.type == LM_FLOAT) continue;
    if (m.type == LM_ARCH) for (float side : {-1.f, 1.f}) push(m.p.x + std::cos(m.yaw) * side * m.size, m.p.z - std::sin(m.yaw) * side * m.size, m.size * .27f);
    else push(m.p.x, m.p.z, m.size * (m.type == LM_SPIRES ? .24f : m.type == LM_CRYSTAL ? .2f : .17f));
  }
}
