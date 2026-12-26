#include "ship.h"
#include "gfx/res.h"
#include <map>

// ---------------- рисованные текстуры: экраны приборов и солнечные ячейки ----------------
static uint32_t screenTexture(int kind) {
  const int W = 256, H = 192; std::vector<uint8_t> px(W * H * 4, 0); Rng r(77 + kind);
  auto put = [&](int x, int y, vec3 c) { if (x < 0 || y < 0 || x >= W || y >= H) return; uint8_t* p = &px[(size_t)(y * W + x) * 4]; p[0] = (uint8_t)(c.x * 255); p[1] = (uint8_t)(c.y * 255); p[2] = (uint8_t)(c.z * 255); p[3] = 255; };
  auto rect = [&](int x, int y, int w, int h, vec3 c) { for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) put(x + i, y + j, c); };
  vec3 ink = kind == 1 ? vec3(1.f, .62f, .16f) : kind == 2 ? vec3(.35f, 1.f, .55f) : vec3(.30f, .80f, 1.f);
  rect(0, 0, W, H, {.01f, .025f, .04f});
  for (int x = 0; x < W; x += 24) rect(x, 0, 1, H, ink * .10f);
  for (int y = 0; y < H; y += 24) rect(0, y, W, 1, ink * .10f);
  rect(8, 8, W - 16, 2, ink * .7f); rect(8, H - 10, W - 16, 2, ink * .4f);
  auto words = [&](int x, int y, int n) { for (int k = 0; k < n; k++) { int w = r.irange(6, 26); rect(x, y, w, 4, ink * r.range(.45f, .9f)); x += w + 5; } };
  words(12, 16, 4);
  if (kind == 0) {   // круговая схема системы
    for (int k = 1; k <= 4; k++) for (int a = 0; a < 500; a++) { float t = a * TAU / 500; put((int)(96 + std::cos(t) * k * 17), (int)(108 + std::sin(t) * k * 15), ink * .45f); }
    for (int k = 1; k <= 4; k++) { float t = r.range(0, TAU); rect((int)(96 + std::cos(t) * k * 17) - 3, (int)(108 + std::sin(t) * k * 15) - 3, 6, 6, ink); }
    rect(91, 103, 10, 10, {1.f, .85f, .4f});
    for (int i = 0; i < 9; i++) words(180, 40 + i * 14, 2);
  } else if (kind == 1) {   // графики реактора
    for (int g = 0; g < 2; g++) { float ph = r.range(0, 9); for (int x = 12; x < W - 12; x++) { float v = std::sin(x * .07f + ph) * 10 + std::sin(x * .19f + ph * 2) * 5 + r.range(-2, 2); int y = 62 + g * 62 + (int)v; rect(x, y, 1, 2, ink); rect(x, y + 2, 1, 62 + g * 62 + 24 - y, ink * .12f); } words(12, 36 + g * 62, 5); }
  } else if (kind == 2) {   // столбики жизнеобеспечения
    for (int i = 0; i < 8; i++) { int h = r.irange(30, 110); rect(18 + i * 29, 160 - h, 18, h, ink * .55f); rect(18 + i * 29, 160 - h, 18, 4, ink); words(16 + i * 29, 168, 1); }
    words(12, 30, 6);
  } else {
    for (int i = 0; i < 10; i++) { words(12, 32 + i * 14, r.irange(2, 7)); rect(W - 30, 32 + i * 14, 14, 5, r.chance(.2f) ? vec3(1, .3f, .2f) : vec3(.2f, .9f, .4f)); }
  }
  for (int y = 0; y < H; y += 3) for (int x = 0; x < W; x++) { uint8_t* p = &px[(size_t)(y * W + x) * 4]; for (int k = 0; k < 3; k++) p[k] = (uint8_t)(p[k] * .75f); }
  return texFromRGBA(px.data(), W, H, true);
}
static uint32_t solarTexture() {
  const int S = 512; std::vector<uint8_t> px(S * S * 4); Rng r(5);
  for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
    int cx = x % 128, cy = y % 128; bool gap = cx < 4 || cy < 4, bus = (cx % 40) == 20, finger = (cy % 8) == 4;
    vec3 c{.035f, .06f, .17f}; c = c * (.85f + .3f * vnoise2(x / 37.f, y / 37.f, 3) + .15f * vnoise2(x / 6.f, y / 6.f, 4));
    if (finger) c = lerp(c, vec3(.4f), .25f);
    if (bus) c = {.6f, .62f, .66f};
    if (gap) c = {.5f, .5f, .52f};
    uint8_t* p = &px[(size_t)(y * S + x) * 4]; p[0] = (uint8_t)(saturate(c.x) * 255); p[1] = (uint8_t)(saturate(c.y) * 255); p[2] = (uint8_t)(saturate(c.z) * 255); p[3] = 255;
  }
  return texFromRGBA(px.data(), S, S, true);
}

// ---------------- металл корабля: краска с царапинами, шлифованная сталь, рифлёный пол ----------------
struct PTex { uint32_t col = 0, nrm = 0, orm = 0; };
static float pnoise(float x, float y, int period, uint32_t seed) {
  int ix = (int)std::floor(x), iy = (int)std::floor(y); float u = x - ix, v = y - iy; u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
  auto h = [&](int a, int b) { return hash2(((a % period) + period) % period, ((b % period) + period) % period, seed); };
  return lerpf(lerpf(h(ix, iy), h(ix + 1, iy), u), lerpf(h(ix, iy + 1), h(ix + 1, iy + 1), u), v);
}
static float pfbm(float u, float v, int base, int oct, uint32_t seed) { float a = .5f, s = 0, n = 0; for (int o = 0; o < oct; o++) { int p = base << o; s += a * pnoise(u * p, v * p, p, seed + o); n += a; a *= .5f; } return s / n; }
static PTex metalTexture(int kind) {
  const int S = 512; std::vector<float> h((size_t)S * S, 0), rough((size_t)S * S), metal((size_t)S * S), lum((size_t)S * S), warm((size_t)S * S, 0);
  Rng r(40 + kind);
  for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
    size_t k = (size_t)y * S + x; float u = x / (float)S, v = y / (float)S;
    float big = pfbm(u, v, 4, 5, 11 + kind), fine = pfbm(u, v, 64, 3, 21 + kind), grime = sstep(.55f, .85f, pfbm(u, v, 6, 5, 31 + kind)) * .55f;
    if (kind == 0) { lum[k] = .86f + .14f * big - .22f * grime; rough[k] = .42f + .3f * grime + .1f * fine; metal[k] = 0; h[k] = fine * .35f; warm[k] = grime * .08f; }
    else if (kind == 1) { float br = pnoise(u * 4, v * 400, 400, 5) * .5f + pnoise(u * 16, v * 200, 200, 6) * .5f; lum[k] = .72f + .2f * br + .1f * big - .25f * grime; rough[k] = .32f + .22f * br + .25f * grime; metal[k] = 1 - grime * .6f; h[k] = br * .25f; }
    else {
      int cx = x % 64, cy = y % 64; bool alt = ((x / 64) + (y / 64)) & 1; float dx = (cx - 32) / 32.f, dy = (cy - 32) / 32.f; float a = alt ? dx + dy : dx - dy, b = alt ? dx - dy : dx + dy;
      float d = std::sqrt(a * a / (1.15f * 1.15f) + b * b / (.22f * .22f)); float bump = sstep(1.f, .6f, d);
      h[k] = bump * 3.2f + fine * .4f; lum[k] = .62f + .18f * big + .22f * bump - .25f * grime * (1 - bump); rough[k] = .55f - .22f * bump + .25f * grime; metal[k] = .9f - grime * .5f; warm[k] = grime * .1f;
    }
  }
  auto wrap = [&](int x, int y) { return (size_t)((y + S) % S) * S + (size_t)((x + S) % S); };
  // царапины и сколы
  for (int n = 0; n < (kind == 0 ? 55 : 180); n++) {
    float x = r.f() * S, y = r.f() * S, a = r.range(0, TAU), L = r.range(4, kind == 0 ? 26.f : 40.f), deep = r.range(.15f, .6f);
    for (float t = 0; t < L; t += .7f) { size_t k = wrap((int)(x + std::cos(a) * t), (int)(y + std::sin(a) * t)); h[k] -= .5f * deep; lum[k] = lerpf(lum[k], kind == 0 ? .55f : 1.f, .5f * deep); if (kind == 0) metal[k] = std::max(metal[k], .8f * deep); rough[k] = lerpf(rough[k], .28f, .6f); }
  }
  if (kind == 0) {   // стыки листов и ряды заклёпок
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
      size_t k = wrap(x, y); int mx = x % 256, my = y % 256; int dx = std::min(mx, 256 - mx), dy = std::min(my, 256 - my);
      if (dx < 2 || dy < 2) { h[k] -= 2.5f; lum[k] *= .45f; rough[k] = .7f; }
      else if (std::min(dx, dy) < 12) lum[k] *= .93f + .07f * (std::min(dx, dy) / 12.f);
    }
    for (int g = 0; g < 2; g++) for (int i = 0; i < 16; i++) for (int side = 0; side < 2; side++) for (int j = 0; j < 2; j++) {
      int px = g * 256 + 12 + i * 15, py = j * 256 + (side ? 246 : 10); int qx = side ? j * 256 + 246 : j * 256 + 10, qy = g * 256 + 12 + i * 15;
      for (auto c : {std::pair<int, int>{px, py}, {qx, qy}}) for (int y = -4; y <= 4; y++) for (int x = -4; x <= 4; x++) { float d = std::sqrt((float)(x * x + y * y)) / 4; if (d > 1) continue; size_t k = wrap(c.first + x, c.second + y); h[k] += 2.2f * std::sqrt(1 - d * d); lum[k] *= .92f; }
    }
  }
  std::vector<uint8_t> col((size_t)S * S * 4), nrm((size_t)S * S * 4), orm((size_t)S * S * 4);
  auto b8 = [](float v) { return (uint8_t)(saturate(v) * 255 + .5f); };
  for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
    size_t k = wrap(x, y);
    vec3 n = normalize(vec3((h[wrap(x - 1, y)] - h[wrap(x + 1, y)]) * .7f, (h[wrap(x, y + 1)] - h[wrap(x, y - 1)]) * .7f, 2));
    float l = lum[k], w = warm[k];
    uint8_t* c = &col[k * 4]; c[0] = b8(l); c[1] = b8(l * (1 - w * .5f)); c[2] = b8(l * (1 - w)); c[3] = 255;
    uint8_t* q = &nrm[k * 4]; q[0] = b8(n.x * .5f + .5f); q[1] = b8(n.y * .5f + .5f); q[2] = b8(n.z * .5f + .5f); q[3] = 255;
    uint8_t* o = &orm[k * 4]; o[0] = b8(.8f + .2f * saturate(h[k] + 1)); o[1] = b8(rough[k]); o[2] = b8(metal[k]); o[3] = 255;
  }
  return {texFromRGBA(col.data(), S, S, true), texFromRGBA(nrm.data(), S, S, false), texFromRGBA(orm.data(), S, S, false)};
}

// ---------------- построение ----------------
enum { M_WALL, M_TRIM, M_FLOOR, M_GRATE, M_ACCENT, M_RUBBER, M_LEATHER, M_DARK, M_PIPE, M_COPPER, M_STEEL, M_STRIP, M_HULL, M_HULL2, M_HULLDARK, M_SOLAR, M_WHITE, M_HULL3, M_YELLOW, M_NAVR, M_NAVG, M_NAVW, M_GLOW, M_COUNT };

void Ship::release() {
  if (inner.empty() && outer.empty()) return;
  gpu::waitIdle();
  auto rel = [](std::unique_ptr<GpuMesh>& m) { if (m) meshes::release(m.release()); };
  for (auto& b : inner) rel(b.mesh);
  for (auto& b : outer) rel(b.mesh);
  for (auto* m : {&door, &lampMesh, &ledBox, &glass, &ramp, &flame, &breach, &crack, &patch, &screen}) rel(*m);
  inner.clear(); outer.clear(); solid.clear(); props.clear(); stations.clear();
}

void Ship::build() {
  release();
  std::vector<MeshData> in(M_COUNT), out(M_COUNT);
  auto box = [](MeshData& d, vec3 c, vec3 size, float r = .015f, const mat4& R = mat4(), vec3 color = {1, 1, 1}) { mg::append(d, mg::roundBox(size, r, 2), translate(c) * R, color); };
  auto pipe = [](MeshData& d, std::vector<vec3> path, float r, int sides = 10) { std::vector<float> rr(path.size(), r); mg::append(d, mg::tube(path, rr, sides), mat4()); };
  // трубу со скруглёнными поворотами
  auto bent = [&](MeshData& d, std::vector<vec3> pts, float r) {
    std::vector<vec3> path{pts[0]};
    for (size_t i = 1; i + 1 < pts.size(); i++) {
      vec3 a = normalize(pts[i] - pts[i - 1]), b = normalize(pts[i + 1] - pts[i]); float k = r * 3;
      vec3 p0 = pts[i] - a * k, p1 = pts[i] + b * k;
      for (int s = 0; s <= 6; s++) { float t = s / 6.f; path.push_back(p0 * ((1 - t) * (1 - t)) + pts[i] * (2 * t * (1 - t)) + p1 * (t * t)); }
    }
    path.push_back(pts.back()); pipe(d, path, r);
  };
  auto solidBox = [&](vec3 c, vec3 s) { AABB b; b.add(c - s * .5f); b.add(c + s * .5f); solid.push_back(b); };
  auto prop = [&](const char* name, vec3 pos, float yaw, float sc = 1, int variant = 0) { const assets::Model* m = assets::model(name); if (m) props.push_back({m, translate(pos) * rotY(yaw) * scale(vec3(sc)), variant}); };

  // --- пол ---
  box(in[M_DARK], {0, -.2f, 0}, {6.3f, .14f, 10.3f});
  for (int i = 0; i < 5; i++) {
    float z = -4 + i * 2.f;
    box(in[M_GRATE], {0, -.05f, z}, {1.5f, .1f, 1.97f}, .008f);
    for (int s = -1; s <= 1; s += 2) { box(in[M_FLOOR], {s * 1.9f, -.05f, z}, {2.2f, .1f, 1.97f}, .012f); box(in[M_ACCENT], {s * .775f, .0f, z}, {.035f, .012f, 1.9f}, .004f); box(in[M_STRIP], {s * .83f, .002f, z}, {.018f, .006f, 1.5f}, .002f); }
  }
  // --- боковые стены: панели, рёбра, плинтус ---
  for (int s = -1; s <= 1; s += 2) {
    for (int i = 0; i < 6; i++) {
      float z = -4.17f + i * 1.667f;
      bool window = i == 0;   // боковые окна у пилота
      if (!window) { box(in[M_WALL], {s * 3.06f, .62f, z}, {.12f, 1.22f, 1.63f}, .03f); box(in[M_WALL], {s * 3.07f, 1.76f, z}, {.1f, 1.0f, 1.63f}, .03f); }
      else { box(in[M_WALL], {s * 3.06f, .55f, z}, {.12f, 1.1f, 1.63f}, .03f); box(in[M_WALL], {s * 3.06f, 2.27f, z}, {.12f, .12f, 1.63f}, .02f); for (float dz : {-.74f, .74f}) box(in[M_TRIM], {s * 3.03f, 1.66f, z + dz}, {.14f, 1.16f, .16f}, .03f); box(in[M_TRIM], {s * 3.02f, 1.12f, z}, {.16f, .08f, 1.6f}, .02f); box(in[M_TRIM], {s * 3.02f, 2.19f, z}, {.16f, .08f, 1.6f}, .02f); }
      box(in[M_TRIM], {s * 3.0f, .09f, z}, {.08f, .18f, 1.66f}, .02f);
      box(in[M_ACCENT], {s * 2.995f, 1.245f, z}, {.02f, .03f, 1.55f}, .006f);
      // заклёпки и лючки
      for (float dz : {-.7f, .7f}) for (float y : {.3f, 1.1f}) mg::append(in[M_STEEL], mg::ellipsoid({.012f, .012f, .012f}, 8, 5), translate({s * 2.995f, y, z + dz}));
      if (i == 1 || i == 4) box(in[M_TRIM], {s * 2.99f, .55f, z}, {.03f, .42f, .6f}, .01f);
    }
    // наклонный свод
    for (int i = 0; i < 6; i++) { float z = -4.17f + i * 1.667f; box(in[M_WALL], {s * 2.72f, 2.56f, z}, {.9f, .1f, 1.63f}, .03f, rotZ(-s * .72f)); }
    for (int i = 0; i <= 6; i++) {
      float z = -5.0f + i * 1.667f; z = clampf(z, -4.95f, 4.95f);
      box(in[M_TRIM], {s * 2.98f, 1.13f, z}, {.12f, 2.26f, .12f}, .03f);
      box(in[M_TRIM], {s * 2.68f, 2.54f, z}, {.92f, .1f, .12f}, .03f, rotZ(-s * .72f));
    }
    bent(in[M_PIPE], {{s * 2.9f, 2.22f, -4.6f}, {s * 2.9f, 2.22f, 4.6f}}, .035f);
    bent(in[M_COPPER], {{s * 2.93f, 2.12f, -3.2f}, {s * 2.93f, 2.12f, 4.4f}, {s * 2.93f, .3f, 4.4f}}, .018f);
  }
  // --- потолок ---
  for (int i = 0; i < 6; i++) {
    float z = -4.17f + i * 1.667f;
    box(in[M_WALL], {-1.45f, 2.92f, z}, {1.85f, .1f, 1.63f}, .03f); box(in[M_WALL], {1.45f, 2.92f, z}, {1.85f, .1f, 1.63f}, .03f);
    box(in[M_DARK], {0, 3.0f, z}, {1.06f, .08f, 1.63f}, .01f);
    for (float x : {-.24f, .24f}) pipe(in[M_PIPE], {{x, 2.91f, z - .82f}, {x, 2.91f, z + .82f}}, .03f, 8);
  }
  for (int i = 0; i <= 6; i++) { float z = clampf(-5.0f + i * 1.667f, -4.95f, 4.95f); box(in[M_TRIM], {0, 2.87f, z}, {4.75f, .09f, .12f}, .025f); }
  // --- нос: окно ---
  box(in[M_WALL], {0, .5f, -5.04f}, {6.1f, 1.0f, .14f}, .03f);
  box(in[M_WALL], {0, 2.74f, -5.04f}, {6.1f, .46f, .14f}, .03f);
  for (int s = -1; s <= 1; s += 2) {
    box(in[M_TRIM], {s * 2.72f, 1.75f, -5.02f}, {.66f, 1.6f, .2f}, .05f);
    box(in[M_TRIM], {s * .9f, 1.76f, -5.03f}, {.09f, 1.56f, .12f}, .025f, rotZ(s * .1f));
  }
  box(in[M_TRIM], {0, 1.02f, -4.99f}, {4.9f, .09f, .2f}, .03f); box(in[M_TRIM], {0, 2.52f, -4.99f}, {4.9f, .09f, .2f}, .03f);
  // --- корма с дверью ---
  for (int s = -1; s <= 1; s += 2) { box(in[M_WALL], {s * 1.93f, 1.45f, 5.06f}, {2.4f, 2.95f, .14f}, .03f); box(in[M_TRIM], {s * .76f, 1.15f, 5.0f}, {.14f, 2.3f, .2f}, .04f); }
  box(in[M_WALL], {0, 2.62f, 5.06f}, {1.6f, .62f, .14f}, .03f); box(in[M_TRIM], {0, 2.33f, 5.0f}, {1.66f, .14f, .2f}, .04f);
  box(in[M_ACCENT], {0, 2.46f, 4.97f}, {.5f, .06f, .05f}, .012f);

  // --- пульт пилота ---
  box(in[M_TRIM], {0, .42f, -4.55f}, {3.5f, .84f, .55f}, .06f);
  box(in[M_DARK], {0, .93f, -4.42f}, {3.6f, .09f, .78f}, .03f, rotX(.28f));
  for (int s = -1; s <= 1; s += 2) { box(in[M_TRIM], {s * 2.15f, .43f, -4.1f}, {.62f, .86f, 1.1f}, .06f, rotY(s * .42f)); box(in[M_DARK], {s * 2.13f, .9f, -4.1f}, {.66f, .06f, 1.14f}, .02f, rotY(s * .42f)); }
  for (int i = 0; i < 60; i++) {   // тумблеры и кнопки
    Rng r(1000 + i); float x = -1.6f + (i % 30) * .11f, zz = -4.22f + (i / 30) * .1f; if (std::fabs(x) < .3f) continue;
    float y = .985f - (zz + 4.42f) * .29f;
    if (r.chance(.6f)) box(in[r.chance(.25f) ? M_ACCENT : M_STEEL], {x, y + .018f, zz}, {.035f, .03f, .045f}, .008f);
    else pipe(in[M_STEEL], {{x, y, zz}, {x, y + .065f, zz + r.range(-.02f, .02f)}}, .008f, 6);
  }
  bent(in[M_RUBBER], {{.0f, .84f, -4.12f}, {0, 1.02f, -4.0f}}, .025f); mg::append(in[M_RUBBER], mg::ellipsoid({.045f, .06f, .045f}, 12, 8), translate({0, 1.07f, -3.98f}));
  solidBox({0, .5f, -4.55f}, {4.2f, 1.2f, .8f}); solidBox({-2.2f, .5f, -4.1f}, {.8f, 1.1f, 1.2f}); solidBox({2.2f, .5f, -4.1f}, {.8f, 1.1f, 1.2f});
  // кресло
  box(in[M_STEEL], {0, .14f, -3.3f}, {.14f, .3f, .14f}, .03f); box(in[M_TRIM], {0, .03f, -3.3f}, {.62f, .06f, .62f}, .02f);
  box(in[M_DARK], {0, .34f, -3.3f}, {.62f, .1f, .6f}, .04f); box(in[M_LEATHER], {0, .44f, -3.32f}, {.56f, .13f, .54f}, .055f);
  box(in[M_DARK], {0, .9f, -2.99f}, {.6f, .92f, .1f}, .05f, rotX(.14f)); box(in[M_LEATHER], {0, .9f, -3.05f}, {.5f, .82f, .09f}, .04f, rotX(.14f));
  box(in[M_LEATHER], {0, 1.44f, -2.99f}, {.34f, .2f, .12f}, .055f, rotX(.14f));
  for (int s = -1; s <= 1; s += 2) { box(in[M_LEATHER], {s * .36f, .66f, -3.26f}, {.11f, .08f, .44f}, .035f); box(in[M_STEEL], {s * .36f, .52f, -3.14f}, {.04f, .22f, .06f}, .012f); box(in[M_ACCENT], {s * .2f, .9f, -3.09f}, {.05f, .7f, .02f}, .006f, rotX(.14f)); }
  solidBox({0, .7f, -3.2f}, {.7f, 1.4f, .65f});

  // --- силовой щит (левая стена, z=−1) ---
  box(in[M_TRIM], {-2.9f, 1.25f, -1}, {.2f, 1.5f, 1.3f}, .04f);
  box(in[M_DARK], {-2.79f, 1.25f, -1}, {.03f, 1.36f, 1.16f}, .01f);
  for (int i = 0; i < 24; i++) { float z = -1.45f + (i % 8) * .128f, y = .75f + (i / 8) * .17f; box(in[M_STEEL], {-2.76f, y, z}, {.05f, .1f, .06f}, .012f); box(in[i % 5 == 0 ? M_ACCENT : M_RUBBER], {-2.72f, y + .02f, z}, {.035f, .035f, .035f}, .01f); }
  for (int i = 0; i < 6; i++) bent(in[i % 2 ? M_RUBBER : M_COPPER], {{-2.78f, 1.9f, -1.5f + i * .2f}, {-2.72f, 2.12f, -1.45f + i * .19f}, {-2.9f, 2.45f, -1.3f + i * .12f}}, .016f);
  prop("power_box", {-2.86f, .45f, -2.1f}, PI * .5f);
  prop("cables", {-2.6f, .0f, -1.9f}, .4f, .8f);
  // --- аккумуляторы у щита ---
  for (int i = 0; i < 3; i++) { box(in[M_HULL2], {-2.65f, .3f, -.05f + i * .34f}, {.5f, .6f, .3f}, .04f); box(in[M_COPPER], {-2.65f, .63f, -.05f + i * .34f}, {.1f, .06f, .1f}, .015f); }
  solidBox({-2.75f, .7f, -.9f}, {.5f, 1.4f, 2.3f});

  // --- кислородный блок (правая стена, z=−1) ---
  box(in[M_TRIM], {2.82f, .45f, -1}, {.36f, .9f, 1.6f}, .05f);
  for (int i = 0; i < 3; i++) {
    float z = -1.5f + i * .5f;
    mg::append(in[M_HULL], mg::lathe({{0, 0}, {.17f, .02f}, {.18f, .1f}, {.18f, .9f}, {.15f, 1.0f}, {.05f, 1.06f}, {.045f, 1.14f}, {0, 1.14f}}, 24), translate({2.76f, .9f, z}));
    box(in[M_ACCENT], {2.76f, 1.55f, z}, {.37f, .08f, .37f}, .17f);
    bent(in[M_COPPER], {{2.76f, 2.04f, z}, {2.76f, 2.2f, z}, {2.93f, 2.2f, z}}, .02f);
  }
  box(in[M_DARK], {2.62f, .55f, -1}, {.04f, .5f, 1.3f}, .01f);
  for (float z : {-1.4f, -1.0f, -.6f}) { mg::append(in[M_STEEL], mg::lathe({{0, 0}, {.09f, 0}, {.09f, .035f}, {.075f, .045f}, {0, .045f}}, 24), translate({2.6f, .62f, z}) * rotZ(PI * .5f)); }
  prop("gas_mask", {2.62f, .95f, -.2f}, -PI * .5f, .34f);
  solidBox({2.75f, 1.0f, -1}, {.55f, 2.0f, 1.7f});

  // --- двигательный отсек (слева сзади, z=3.5) ---
  box(in[M_TRIM], {-2.6f, .55f, 3.6f}, {.7f, 1.1f, 1.7f}, .08f);
  mg::append(in[M_PIPE], mg::lathe({{0, -.7f}, {.3f, -.66f}, {.34f, -.55f}, {.34f, .55f}, {.3f, .66f}, {0, .7f}}, 28), translate({-2.5f, 1.45f, 3.6f}) * rotX(PI * .5f));
  for (float dz : {-.45f, 0.f, .45f}) mg::append(in[M_STEEL], mg::lathe({{.33f, -.035f}, {.37f, -.02f}, {.37f, .02f}, {.33f, .035f}}, 28), translate({-2.5f, 1.45f, 3.6f + dz}) * rotX(PI * .5f));
  bent(in[M_COPPER], {{-2.5f, 1.75f, 3.1f}, {-2.5f, 2.3f, 3.1f}, {-2.5f, 2.3f, 4.6f}, {-2.93f, 2.3f, 4.8f}}, .05f);
  bent(in[M_PIPE], {{-2.2f, 1.45f, 4.1f}, {-1.95f, 1.45f, 4.5f}, {-1.95f, .1f, 4.7f}, {-1.95f, .1f, 5.0f}}, .06f);
  bent(in[M_COPPER], {{-2.3f, 1.2f, 3.0f}, {-2.1f, .8f, 2.7f}, {-2.6f, .6f, 2.4f}, {-2.93f, .6f, 2.2f}}, .03f);
  prop("aircon", {-2.75f, 2.0f, 2.3f}, PI * .5f, .8f);
  prop("propane", {-2.55f, 0, 4.65f}, 0);
  solidBox({-2.6f, 1.0f, 3.6f}, {.8f, 2.0f, 1.8f});

  // --- верстак (справа сзади, z=2.5) ---
  box(in[M_STEEL], {2.5f, .88f, 2.5f}, {.95f, .06f, 1.9f}, .012f);
  for (float z : {1.62f, 3.38f}) for (float x : {2.1f, 2.9f}) box(in[M_TRIM], {x, .43f, z}, {.07f, .86f, .07f}, .012f);
  box(in[M_TRIM], {2.55f, .3f, 2.5f}, {.85f, .04f, 1.8f}, .008f);
  box(in[M_DARK], {2.95f, 1.55f, 2.5f}, {.05f, 1.1f, 1.8f}, .01f);
  prop("vise", {2.25f, .91f, 1.85f}, -PI * .5f);
  prop("toolbox", {2.65f, .91f, 3.1f}, -PI * .5f);
  prop("multimeter", {2.3f, .91f, 2.55f}, -1.9f);
  prop("wrench", {2.3f, .93f, 2.95f}, .5f);
  prop("lightbulb", {2.55f, .91f, 2.3f}, 0);
  prop("tool_chest", {2.55f, .02f, 2.9f}, -PI * .5f);
  prop("crate", {2.55f, .32f, 1.95f}, .1f, .45f);
  prop("wrench", {2.9f, 1.6f, 2.0f}, 1.57f, 1.1f);
  solidBox({2.5f, .6f, 2.5f}, {1.0f, 1.2f, 2.0f});

  // --- склад ---
  prop("shelves", {2.7f, 0, .65f}, -PI * .5f, .092f);
  solidBox({2.75f, 1.0f, .65f}, {.55f, 2.0f, 1.0f});
  for (int i = 0; i < 3; i++) prop("crate", {-2.5f, i * .16f, 1.75f}, .12f - i * .11f, .52f);
  prop("jerrycan", {-2.7f, 0, 1.1f}, 1.4f); prop("jerrycan", {-2.45f, 0, 1.15f}, 1.7f);
  solidBox({-2.5f, .6f, 1.5f}, {.9f, 1.2f, 1.3f});
  prop("barrel", {2.5f, 0, 4.45f}, .3f);
  solidBox({2.5f, .6f, 4.45f}, {.75f, 1.2f, .75f});
  prop("extinguisher", {-1.25f, .35f, 4.82f}, PI);
  prop("radio", {-1.35f, .9f, -4.35f}, .35f);
  prop("instrument", {1.35f, .98f, -4.42f}, -.3f, .8f);
  prop("utility_box", {1.7f, 1.3f, 4.93f}, PI);
  prop("sconce", {-1.15f, 1.95f, 4.93f}, PI, .28f); prop("sconce", {1.15f, 1.95f, 4.93f}, PI, .28f);

  // --- корпус снаружи: сечение-суперэллипс вдоль оси, вырезы под окна и дверь ---
  {
    struct Sec { float z, w, hUp, hDn, cy; };
    static const Sec sec[] = {{-7.7f, .25f, .12f, .14f, .35f}, {-7.2f, 1.3f, .42f, .45f, .4f}, {-6.3f, 2.4f, .62f, .72f, .35f}, {-5.3f, 3.22f, .68f, .9f, .42f}, {-5.14f, 3.38f, 1.95f, 1.85f, 1.4f},
                              {-3.6f, 3.45f, 2.05f, 1.9f, 1.42f}, {1.5f, 3.5f, 2.1f, 1.92f, 1.42f}, {4.4f, 3.42f, 2.02f, 1.85f, 1.42f}, {5.22f, 3.22f, 1.85f, 1.72f, 1.42f}};
    const int NS = (int)(sizeof(sec) / sizeof(sec[0])), NA = 96;
    auto secAt = [&](float z) { int i = 0; while (i < NS - 2 && z > sec[i + 1].z) i++; float t = saturate((z - sec[i].z) / (sec[i + 1].z - sec[i].z)); return Sec{z, lerpf(sec[i].w, sec[i + 1].w, t), lerpf(sec[i].hUp, sec[i + 1].hUp, t), lerpf(sec[i].hDn, sec[i + 1].hDn, t), lerpf(sec[i].cy, sec[i + 1].cy, t)}; };
    std::vector<float> zs; for (int i = 0; i < NS; i++) { zs.push_back(sec[i].z); if (i + 1 < NS) { int n = std::max(1, (int)((sec[i + 1].z - sec[i].z) / .34f)); for (int k = 1; k < n; k++) zs.push_back(lerpf(sec[i].z, sec[i + 1].z, (float)k / n)); } }
    auto pt = [&](float z, float a) { Sec s = secAt(z); float c = std::cos(a), sn = std::sin(a); float e = 2.f / 5.f; return vec3(s.w * std::copysign(std::pow(std::fabs(c), e), c), s.cy + (sn > 0 ? s.hUp : s.hDn) * std::copysign(std::pow(std::fabs(sn), e), sn), z); };
    auto vtx = [&](MeshData& d, float z, float a, float u) {
      vec3 p = pt(z, a), dz = pt(z + .03f, a) - pt(z - .03f, a), da = pt(z, a + .01f) - pt(z, a - .01f); vec3 n = normalize(cross(da, dz));
      Vertex v; v.px = p.x; v.py = p.y; v.pz = p.z; v.nx = n.x; v.ny = n.y; v.nz = n.z; v.u = u; v.v = z; d.v.push_back(v); d.box.add(p);
    };
    for (size_t i = 0; i + 1 < zs.size(); i++) for (int k = 0; k < NA; k++) {
      float a0 = k * TAU / NA, a1 = (k + 1) * TAU / NA; vec3 m = pt((zs[i] + zs[i + 1]) * .5f, (a0 + a1) * .5f);
      float zm = (zs[i] + zs[i + 1]) * .5f;
      if (std::fabs(m.x) > 2.9f && zm > -4.92f && zm < -3.45f && m.y > 1.1f && m.y < 2.22f) continue;   // боковые окна
      int mat = m.y < .1f ? M_HULLDARK : (std::fabs(zm - 3.6f) < .34f || std::fabs(zm + 2.4f) < .17f) ? M_HULL2 : M_HULL;
      if (zm < -6.2f) mat = M_HULLDARK;
      MeshData& d = out[mat]; uint32_t base = (uint32_t)d.v.size();
      float u0 = a0 * 3.f, u1 = a1 * 3.f;
      vtx(d, zs[i], a0, u0); vtx(d, zs[i], a1, u1); vtx(d, zs[i + 1], a1, u1); vtx(d, zs[i + 1], a0, u0);
      d.i.insert(d.i.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    // нижняя и верхняя кромки перед окном
    box(out[M_HULL], {0, .86f, -5.22f}, {6.3f, .28f, .28f}, .1f);
    box(out[M_HULL], {0, 2.86f, -5.2f}, {6.0f, .5f, .36f}, .16f);
    for (int s = -1; s <= 1; s += 2) box(out[M_HULL], {s * 2.92f, 1.78f, -5.2f}, {.72f, 1.75f, .26f}, .1f);
    // корма
    for (int s = -1; s <= 1; s += 2) box(out[M_HULL], {s * 2.0f, 1.4f, 5.22f}, {2.4f, 3.0f, .14f}, .06f);
    box(out[M_HULL], {0, 2.8f, 5.22f}, {1.62f, .95f, .14f}, .06f); box(out[M_HULLDARK], {0, -.36f, 5.2f}, {1.62f, .5f, .16f}, .05f);
    for (int s = -1; s <= 1; s += 2) { box(out[M_HULLDARK], {s * .84f, 1.1f, 5.3f}, {.16f, 2.45f, .16f}, .05f); box(out[M_ACCENT], {s * 1.02f, 1.1f, 5.3f}, {.05f, 2.3f, .05f}, .015f); }
    box(out[M_HULLDARK], {0, 2.36f, 5.3f}, {1.85f, .16f, .16f}, .05f);

    // ---- детали поверхности ----
    auto norm = [&](float z, float a) { vec3 dz = pt(z + .03f, a) - pt(z - .03f, a), da = pt(z, a + .01f) - pt(z, a - .01f); return normalize(cross(da, dz)); };
    // угол сечения для точки борта на высоте y (side: +1 правый, −1 левый)
    auto ang = [&](float z, float y, int side) { Sec sc = secAt(z); float t = clampf((y - sc.cy) / (y > sc.cy ? sc.hUp : sc.hDn), -.97f, .97f); float a = std::asin(std::copysign(std::pow(std::fabs(t), 2.5f), t)); return side > 0 ? a : PI - a; };
    auto onSide = [&](float z, float y, int side, float off) { float a = ang(z, y, side); return pt(z, a) + norm(z, a) * off; };
    auto topY = [&](float z, float x) { Sec sc = secAt(z); float t = clampf(std::fabs(x) / sc.w, 0.f, .98f); return sc.cy + sc.hUp * std::pow(1 - std::pow(t, 5.f), .2f); };
    auto quad = [&](MeshData& d, vec3 a, vec3 b, vec3 c, vec3 e, vec3 want) {
      vec3 n = normalize(cross(b - a, c - a)); uint32_t base = (uint32_t)d.v.size(); bool flip = dot(n, want) < 0; if (flip) n = -n;
      for (vec3 p : {a, b, c, e}) { Vertex v; v.px = p.x; v.py = p.y; v.pz = p.z; v.nx = n.x; v.ny = n.y; v.nz = n.z; v.u = p.z; v.v = p.y; d.v.push_back(v); d.box.add(p); }
      if (!flip) d.i.insert(d.i.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
      else d.i.insert(d.i.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
    };
    // накладной бронелист, повторяющий форму корпуса
    auto plate = [&](int mat, float z0, float z1, float a0, float a1, float off) {
      const int NZ = 6, NA2 = 14; MeshData& d = out[mat];
      auto P = [&](int i, int k, float o) { float z = lerpf(z0, z1, (float)i / NZ), a = lerpf(a0, a1, (float)k / NA2); return pt(z, a) + norm(z, a) * o; };
      for (int i = 0; i < NZ; i++) for (int k = 0; k < NA2; k++) quad(d, P(i, k, off), P(i, k + 1, off), P(i + 1, k + 1, off), P(i + 1, k, off), norm(lerpf(z0, z1, (i + .5f) / NZ), lerpf(a0, a1, (k + .5f) / NA2)));
      for (int i = 0; i < NZ; i++) for (int e = 0; e < 2; e++) { int k = e ? NA2 : 0; vec3 m = P(i, k, 0); quad(d, P(i, k, -.01f), P(i + 1, k, -.01f), P(i + 1, k, off), P(i, k, off), m - P(i, NA2 / 2, 0)); }
      for (int k = 0; k < NA2; k++) for (int e = 0; e < 2; e++) { int i = e ? NZ : 0; quad(d, P(i, k, -.01f), P(i, k + 1, -.01f), P(i, k + 1, off), P(i, k, off), vec3(0, 0, e ? 1.f : -1.f)); }
    };
    auto sidePlate = [&](int mat, float z0, float z1, float y0, float y1, int side, float off) { float zm = (z0 + z1) * .5f, a0 = ang(zm, y0, side), a1 = ang(zm, y1, side); plate(mat, z0, z1, std::min(a0, a1), std::max(a0, a1), off); };
    // швы: кольца по сечению и два продольных
    for (float z : {-6.3f, -5.34f, -3.34f, -.92f, .92f, 2.42f, 4.28f, 5.05f}) { std::vector<vec3> path; for (int k = 0; k <= 120; k++) { float a = k * TAU / 120; path.push_back(pt(z, a) + norm(z, a) * .004f); } pipe(out[M_HULLDARK], path, .014f, 6); }
    for (int s = -1; s <= 1; s += 2) for (float y : {.52f, 2.42f}) { std::vector<vec3> path; for (float z = -3.3f; z <= 5.0f; z += .25f) path.push_back(onSide(z, y, s, .004f)); pipe(out[M_HULLDARK], path, .012f, 6); }
    for (int s = -1; s <= 1; s += 2) {
      sidePlate(M_HULL3, -.75f, .75f, .62f, 1.55f, s, .06f);
      sidePlate(M_HULL, 1.1f, 2.25f, .65f, 2.28f, s, .05f);
      sidePlate(M_HULL, -3.2f, -2.55f, .65f, 2.2f, s, .05f);
      if (s > 0) { sidePlate(M_HULL, -2.4f, -1.1f, .62f, 1.7f, s, .045f); sidePlate(M_HULL3, -2.25f, -1.25f, .75f, 1.55f, s, .075f); }
      sidePlate(M_HULLDARK, 3.95f, 4.2f, .6f, 2.35f, s, .07f);
      // жалюзи радиатора
      sidePlate(M_HULLDARK, 2.6f, 3.3f, 1.55f, 2.32f, s, .02f);
      for (int i = 0; i < 6; i++) { float y = 1.63f + i * .12f; vec3 p = onSide(2.95f, y, s, .045f); box(out[M_STEEL], p, {.05f, .025f, .62f}, .006f, rotZ(s * -.5f)); }
      // круглые иллюминаторы кормового отсека
      for (float z : {1.45f, 1.9f}) { vec3 p = onSide(z, 1.85f, s, .06f); mat4 R = translate(p) * rotZ(-s * PI * .5f); mg::append(out[M_STEEL], mg::lathe({{.17f, -.02f}, {.17f, .03f}, {.12f, .045f}, {.11f, .0f}}, 24), R); mg::append(out[M_GLOW], mg::lathe({{.115f, -.01f}, {.09f, .012f}, {0, .02f}}, 24), R); }
      // двигатели ориентации
      for (float z : {-4.95f, 4.75f}) {
        vec3 p = onSide(z, 2.55f, s, .06f); box(out[M_HULLDARK], p, {.2f, .3f, .36f}, .05f);
        auto noz = [&](vec3 at, const mat4& R) { mg::append(out[M_STEEL], mg::lathe({{.03f, 0}, {.045f, .05f}, {.075f, .14f}, {.06f, .135f}, {0, .05f}}, 16), translate(at) * R); };
        noz(p + vec3(s * .08f, 0, 0), rotZ(-s * PI * .5f)); noz(p + vec3(s * .02f, .13f, 0), mat4()); noz(p + vec3(s * .02f, 0, z < 0 ? -.17f : .17f), rotX(z < 0 ? -PI * .5f : PI * .5f));
      }
      // бортовой номер «ДРФ-07», пиксельный шрифт 5×7
      static const char* const GLYPH[6][7] = {
        {"..##.", ".#.#.", ".#.#.", ".#.#.", "#..#.", "#####", "#...#"}, {"####.", "#...#", "#...#", "####.", "#....", "#....", "#...."},
        {"..#..", ".###.", "#.#.#", "#.#.#", ".###.", "..#..", "..#.."}, {".....", ".....", ".....", ".###.", ".....", ".....", "....."},
        {".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."}, {"#####", "....#", "...#.", "..#..", "..#..", "..#..", "..#.."}};
      const float cell = .05f;
      sidePlate(M_WHITE, -3.13f, -1.05f, 1.86f, 2.4f, s, .052f);   // белая табличка под номером
      for (int ch = 0; ch < 6; ch++) for (int row = 0; row < 7; row++) for (int col = 0; col < 5; col++) if (GLYPH[ch][row][col] == '#') {
        float u = (ch * 6 + col) * cell, z = s > 0 ? -1.2f - u : -2.98f + u, y = 2.28f - row * cell;
        box(out[M_DARK], onSide(z, y, s, .06f), {.012f, cell * 1.02f, cell * 1.02f}, .003f);
      }
    }
    // листы на крыше, брюхе и носу
    plate(M_HULL3, -4.7f, -3.45f, PI * .5f - .7f, PI * .5f + .7f, .05f);
    plate(M_HULL, 3.05f, 4.75f, PI * .5f - .75f, PI * .5f + .75f, .05f);
    plate(M_HULL3, -3.0f, -.95f, -PI * .5f - .7f, -PI * .5f + .7f, .06f);
    plate(M_HULL3, -.85f, 2.35f, -PI * .5f - .55f, -PI * .5f + .55f, .09f);
    plate(M_HULL3, -7.05f, -6.4f, PI * .5f - .6f, PI * .5f + .6f, .05f);
    // мелочь на крыше: блоки, лючки, трубы
    {
      Rng r(19);
      for (int i = 0; i < 70; i++) {
        float x = r.range(-2.6f, 2.6f), z = r.range(-4.4f, 4.7f);
        if (std::fabs(x) < 1.25f && z > -.8f && z < 2.8f) continue;
        vec3 sz{r.range(.1f, .5f), r.range(.04f, .16f), r.range(.1f, .7f)};
        box(out[r.chance(.4f) ? M_HULLDARK : r.chance(.5f) ? M_HULL3 : M_STEEL], {x, topY(z, x) + sz.y * .35f, z}, sz, .02f);
      }
      for (int s = -1; s <= 1; s += 2) for (float x : {1.55f, 1.78f}) { std::vector<vec3> path; for (float z = -4.2f; z <= 4.4f; z += .3f) path.push_back({s * x, topY(z, x) + .09f, z}); pipe(out[x > 1.6f ? M_COPPER : M_PIPE], path, .04f, 8); }
    }
    // козырёк над окном, фары и датчики носа
    box(out[M_HULL3], {0, 3.14f, -5.42f}, {5.5f, .1f, .5f}, .04f, rotX(-.12f));
    for (int s = -1; s <= 1; s += 2) {
      vec3 p{s * 1.25f, .2f, -7.12f}; box(out[M_HULLDARK], p + vec3(0, -.02f, .12f), {.42f, .24f, .3f}, .07f);
      mg::append(out[M_STEEL], mg::lathe({{.1f, 0}, {.12f, .1f}, {.09f, .12f}}, 20), translate(p) * rotX(-PI * .5f));
      mg::append(out[M_NAVW], mg::lathe({{.09f, .07f}, {.06f, .1f}, {0, .11f}}, 20), translate(p) * rotX(-PI * .5f));
      bent(out[M_STEEL], {{s * .6f, .3f, -7.3f}, {s * .7f, .25f, -8.1f}}, .018f);
    }
    mg::append(out[M_HULLDARK], mg::ellipsoid({.45f, .3f, .55f}, 24, 16), translate({0, -.12f, -6.4f}));
    mg::append(out[M_GLOW], mg::ellipsoid({.09f, .09f, .06f}, 16, 10), translate({0, -.2f, -6.93f}));
  }
  // двигатели
  for (int s = -1; s <= 1; s += 2) {
    vec3 c{s * 3.45f, .65f, 4.5f};
    mg::append(out[M_HULL], mg::lathe({{0, -2.0f}, {.3f, -1.85f}, {.62f, -1.2f}, {.72f, 0}, {.68f, .7f}, {.55f, .95f}}, 36), translate(c) * rotX(PI * .5f));
    mg::append(out[M_HULLDARK], mg::lathe({{.54f, .9f}, {.66f, 1.55f}, {.62f, 1.56f}, {.42f, .95f}, {0, .9f}}, 36), translate(c) * rotX(PI * .5f));
    for (float dz : {-.9f, .1f, .65f}) mg::append(out[M_ACCENT], mg::lathe({{.69f, -.05f}, {.755f, -.03f}, {.755f, .03f}, {.69f, .05f}}, 36), translate(c + vec3(0, 0, dz)) * rotX(PI * .5f));
    box(out[M_HULL], {s * 3.3f, .7f, 3.6f}, {.5f, .4f, 1.6f}, .1f);
  }
  // хвостовые кили
  for (int s = -1; s <= 1; s += 2) {
    mat4 B = translate({s * 2.15f, 3.25f, 4.0f}) * rotZ(-s * .5f);
    static const float prof[6][2] = {{-1.3f, 0}, {.25f, 1.45f}, {.95f, 1.5f}, {.85f, 0}, {0, 0}, {0, 0}};
    auto fin = [&](int mat, float half, float inset) {
      MeshData f;
      auto V = [&](int i, float x) { float z = prof[i][0], y = prof[i][1]; if (inset > 0) { z = lerpf(z, .2f, inset); y = lerpf(y, .72f, inset); } return vec3(x, y, z); };
      auto face = [&](vec3 a, vec3 b, vec3 c, vec3 e, vec3 n) {
        uint32_t base = (uint32_t)f.v.size(); bool flip = dot(cross(b - a, c - a), n) < 0; n = normalize(n);
        for (vec3 p : {a, b, c, e}) { Vertex v; v.px = p.x; v.py = p.y; v.pz = p.z; v.nx = n.x; v.ny = n.y; v.nz = n.z; v.u = p.z; v.v = p.y; f.v.push_back(v); f.box.add(p); }
        if (!flip) f.i.insert(f.i.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        else f.i.insert(f.i.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
      };
      face(V(0, half), V(1, half), V(2, half), V(3, half), vec3(1, 0, 0)); face(V(0, -half), V(1, -half), V(2, -half), V(3, -half), vec3(-1, 0, 0));
      for (int i = 0; i < 4; i++) { int j = (i + 1) % 4; vec3 m = (V(i, 0) + V(j, 0)) * .5f - vec3(0, .72f, .2f); face(V(i, -half), V(j, -half), V(j, half), V(i, half), m); }
      mg::append(out[mat], f, B);
    };
    fin(M_HULL, .06f, 0); fin(M_HULL2, .075f, .35f);
    mg::append(out[s < 0 ? M_NAVR : M_NAVG], mg::ellipsoid({.06f, .06f, .09f}, 12, 8), B * translate({0, 1.55f, .6f}));
    bent(out[M_STEEL], {(B * vec4(0, 1.5f, .95f, 1)).xyz(), (B * vec4(0, 1.55f, 1.55f, 1)).xyz()}, .02f);
  }
  // баки и трубопроводы под брюхом
  for (int s = -1; s <= 1; s += 2) {
    vec3 c{s * 1.75f, -.52f, -.3f};
    mg::append(out[M_HULL], mg::lathe({{0, -1.55f}, {.2f, -1.48f}, {.3f, -1.25f}, {.3f, 1.25f}, {.2f, 1.48f}, {0, 1.55f}}, 28), translate(c) * rotX(PI * .5f));
    for (float dz : {-.85f, 0.f, .85f}) mg::append(out[M_HULLDARK], mg::lathe({{.295f, -.07f}, {.325f, -.05f}, {.325f, .05f}, {.295f, .07f}}, 28), translate(c + vec3(0, 0, dz)) * rotX(PI * .5f));
    bent(out[M_COPPER], {c + vec3(0, 0, 1.5f), {s * 1.75f, -.55f, 2.4f}, {s * 2.6f, -.2f, 3.3f}, {s * 3.3f, .3f, 3.6f}}, .045f);
    bent(out[M_PIPE], {c + vec3(0, 0, -1.5f), {s * 1.6f, -.5f, -2.5f}, {s * 1.0f, -.45f, -3.2f}}, .06f);
  }
  // посадочные фары и датчики на брюхе
  for (int s = -1; s <= 1; s += 2) for (float z : {-2.6f, 2.6f}) { mg::append(out[M_STEEL], mg::lathe({{.14f, 0}, {.17f, .1f}, {.12f, .12f}}, 20), translate({s * .9f, -.5f, z}) * rotX(PI)); mg::append(out[M_NAVW], mg::lathe({{.12f, .08f}, {.08f, .115f}, {0, .125f}}, 20), translate({s * .9f, -.5f, z}) * rotX(PI)); }
  // подвижные сегменты сопел, свечение камеры, магистрали
  for (int s = -1; s <= 1; s += 2) {
    vec3 c{s * 3.45f, .65f, 4.5f};
    for (int k = 0; k < 18; k++) { float a = k * TAU / 18; box(out[M_STEEL], c + vec3(std::cos(a) * .655f, std::sin(a) * .655f, 1.3f), {.035f, .17f, .5f}, .012f, rotZ(a)); }
    for (int k = 0; k < 8; k++) { float a = k * TAU / 8 + .2f; bent(out[k % 2 ? M_PIPE : M_COPPER], {c + vec3(std::cos(a) * .74f, std::sin(a) * .74f, -1.0f), c + vec3(std::cos(a) * .77f, std::sin(a) * .77f, .2f), c + vec3(std::cos(a) * .68f, std::sin(a) * .68f, .95f)}, .022f); }
    mg::append(out[M_GLOW], mg::lathe({{.34f, 0}, {.3f, .04f}, {.24f, .0f}}, 32), translate(c + vec3(0, 0, .93f)) * rotX(PI * .5f));
    mg::append(out[M_HULLDARK], mg::lathe({{0, 0}, {.17f, .02f}, {.1f, .18f}, {0, .3f}}, 24), translate(c + vec3(0, 0, .9f)) * rotX(PI * .5f));
  }
  // предупредительная разметка над шлюзом
  for (int i = 0; i < 14; i++) box(out[i % 2 ? M_DARK : M_YELLOW], {-.845f + i * .13f, 2.52f, 5.33f}, {.13f, .09f, .04f}, .008f);
  // крылья с солнечными панелями
  for (int s = -1; s <= 1; s += 2) {
    bent(out[M_STEEL], {{s * 3.3f, 2.1f, .5f}, {s * 8.6f, 2.45f, .5f}}, .09f);
    for (float dz : {-1.3f, 1.3f}) bent(out[M_STEEL], {{s * 3.45f, 1.7f, .5f}, {s * 6.0f, 2.2f, .5f + dz}}, .04f);
    for (int k = 0; k < 2; k++) {
      vec3 c{s * (4.85f + k * 2.55f), 2.36f + k * .16f, .5f};
      box(out[M_HULLDARK], c, {2.35f, .08f, 3.4f}, .025f, rotZ(s * .06f));
      box(out[M_SOLAR], c + vec3(0, .05f, 0), {2.2f, .02f, 3.24f}, .004f, rotZ(s * .06f));
    }
  }
  // надстройки, антенна, огни
  box(out[M_HULL], {0, 3.62f, 1.0f}, {2.2f, .34f, 3.2f}, .15f); box(out[M_HULL2], {0, 3.86f, 1.6f}, {1.4f, .2f, 1.4f}, .08f);
  for (float x : {-.6f, 0.f, .6f}) box(out[M_HULLDARK], {x, 3.82f, .2f}, {.32f, .08f, .8f}, .02f);
  bent(out[M_STEEL], {{1.1f, 3.4f, -2.2f}, {1.1f, 5.0f, -1.7f}}, .03f);
  mg::append(out[M_HULL], mg::lathe({{0, 0}, {.25f, .05f}, {.55f, .22f}, {.6f, .28f}, {.55f, .26f}, {0, .08f}}, 30), translate({-1.3f, 3.6f, -1.4f}) * rotX(-.5f));
  for (int s = -1; s <= 1; s += 2) { bent(out[M_PIPE], {{s * 3.46f, .5f, -3.2f}, {s * 3.55f, .5f, -1.0f}, {s * 3.55f, .5f, 1.6f}, {s * 3.3f, .3f, 2.4f}}, .07f); }
  // опоры
  for (int sx = -1; sx <= 1; sx += 2) for (float z : {-3.6f, 3.0f}) {
    vec3 top{sx * 2.3f, -.15f, z}, foot{sx * 3.5f, GROUND + .1f, z + (z < 0 ? -.7f : .5f)};
    vec3 mid = lerp(top, foot, .55f);
    bent(out[M_HULLDARK], {top, mid}, .16f); bent(out[M_STEEL], {mid, foot}, .1f);
    bent(out[M_STEEL], {{sx * 1.2f, -.3f, z}, mid}, .05f);
    bent(out[M_STEEL], {{sx * 2.3f, -.3f, z + (z < 0 ? .8f : -.8f)}, mid}, .05f);
    bent(out[M_PIPE], {top + vec3(sx * .2f, 0, 0), mid + vec3(sx * .2f, .08f, 0), lerp(mid, foot, .6f) + vec3(sx * .1f, .05f, 0)}, .018f);
    mg::append(out[M_ACCENT], mg::lathe({{.165f, -.08f}, {.19f, -.05f}, {.19f, .05f}, {.165f, .08f}}, 20), translate(mid) * rotZ(sx * std::atan2(foot.x * sx - top.x * sx, top.y - foot.y)) );
    for (int k = 0; k < 4; k++) { float a = k * PI * .5f + PI * .25f; box(out[M_HULLDARK], foot + vec3(std::cos(a) * .52f, -.07f, std::sin(a) * .52f), {.3f, .07f, .14f}, .025f, rotY(-a)); }
    mg::append(out[M_HULLDARK], mg::lathe({{0, -.1f}, {.5f, -.1f}, {.46f, -.02f}, {.18f, .06f}, {0, .1f}}, 24), translate(foot + vec3(0, -.02f, 0)));
  }

  // --- сетки и материалы ---
  static PTex paint, steel, tread; static bool made = false;
  if (!made) { paint = metalTexture(0); steel = metalTexture(1); tread = metalTexture(2); made = true; }
  auto metalMat = [](const PTex& t, vec3 tint, float tile, float rough = 1) { rnd::Material m; m.tAlb = t.col; m.tNrm = t.nrm; m.tORM = t.orm; m.albedo = vec4(tint, 1); m.rough = rough; m.metal = 1; m.normalScale = 1; m.uv = {1 / tile, 1 / tile, 0, 0}; m.flags = 8; return m; };
  auto mats = [&](int k) {
    switch (k) {
      case M_WALL: return metalMat(paint, {.50f, .52f, .54f}, 2.2f);
      case M_TRIM: return metalMat(steel, {.16f, .17f, .19f}, 1.3f);
      case M_FLOOR: return metalMat(steel, {.14f, .14f, .15f}, 1.6f);
      case M_GRATE: return metalMat(tread, {.24f, .25f, .27f}, .9f);
      case M_ACCENT: return assets::flat(srgbToLin({.93f, .45f, .10f}), .42f, .1f);
      case M_RUBBER: return assets::pbr("rubber", {.5f, .5f, .5f}, .9f, 0, {2, 2});
      case M_LEATHER: return assets::pbr("leather", {.75f, .6f, .5f}, .75f, 0, {2, 2});
      case M_DARK: return assets::flat({.018f, .02f, .024f}, .55f, .3f);
      case M_PIPE: return metalMat(steel, {.36f, .38f, .40f}, .8f);
      case M_COPPER: return assets::flat(srgbToLin({.85f, .50f, .32f}), .3f, 1);
      case M_STEEL: return assets::flat({.45f, .46f, .48f}, .32f, 1);
      case M_STRIP: return assets::flat({.1f, .5f, .9f}, .5f, 0, {.25f, 1.1f, 2.0f});
      case M_HULL: return metalMat(paint, {.66f, .63f, .57f}, 2.4f);
      case M_HULL2: return metalMat(paint, {.05f, .16f, .26f}, 2.4f, .8f);
      case M_HULLDARK: return metalMat(steel, {.10f, .11f, .12f}, 1.6f);
      case M_HULL3: return metalMat(paint, {.33f, .34f, .36f}, 1.9f, .85f);
      case M_WHITE: return assets::flat({.75f, .74f, .7f}, .45f, .1f);
      case M_YELLOW: return assets::flat(srgbToLin({.95f, .72f, .06f}), .45f, .1f);
      case M_NAVR: return assets::flat({.2f, .01f, .01f}, .3f, 0, {5.f, .15f, .1f});
      case M_NAVG: return assets::flat({.01f, .2f, .05f}, .3f, 0, {.1f, 5.f, .9f});
      case M_NAVW: return assets::flat({.3f, .3f, .28f}, .2f, 0, {3.2f, 3.0f, 2.6f});
      case M_GLOW: return assets::flat({.02f, .08f, .15f}, .3f, 0, {.35f, 1.5f, 2.8f});
      case M_SOLAR: { rnd::Material m = assets::flat({1, 1, 1}, .12f, .55f); m.tAlb = solarTexture(); m.uv = {.45f, .45f, 0, 0}; return m; }
      default: return assets::flat({.7f, .72f, .75f}, .4f, .2f);
    }
  };
  for (int k = 0; k < M_COUNT; k++) {
    rnd::Material m = mats(k);
    if (!in[k].i.empty()) inner.push_back({upload(in[k]), m, k != M_STRIP});
    if (!out[k].i.empty()) outer.push_back({upload(out[k]), m, k < M_NAVR});
  }

  // дверь, лампы, стекло, экраны, огоньки, пламя, поломки
  {
    MeshData d; box(d, {0, 0, 0}, {1.4f, 2.28f, .12f}, .04f); box(d, {0, .35f, -.07f}, {1.0f, .7f, .03f}, .012f); box(d, {0, -.55f, -.07f}, {1.0f, .55f, .03f}, .012f);
    mg::append(d, mg::lathe({{.14f, 0}, {.2f, .02f}, {.2f, .06f}, {.14f, .07f}}, 28), translate({0, .35f, -.08f}) * rotX(-PI * .5f));
    door = upload(d); doorMat = metalMat(paint, {.34f, .36f, .40f}, 2.0f);
    MeshData l; box(l, {0, 0, 0}, {.62f, .05f, 1.1f}, .02f); lampMesh = upload(l);
    MeshData b = mg::roundBox({1, 1, 1}, .08f, 1); ledBox = upload(b);
    MeshData g; box(g, {0, 1.77f, -5.08f}, {4.9f, 1.5f, .012f}, .003f); for (int s = -1; s <= 1; s += 2) box(g, {s * 3.1f, 1.66f, -4.17f}, {.012f, 1.04f, 1.36f}, .003f);
    glass = upload(g);
    glassMat = rnd::Material(); glassMat.flags = 16 | 2; glassMat.albedo = {.12f, .2f, .3f, .035f}; glassMat.doubleSided = true;
    MeshData q; for (int k = 0; k < 4; k++) { Vertex v; v.px = (k == 1 || k == 2) ? .5f : -.5f; v.py = k >= 2 ? .5f : -.5f; v.nz = 1; v.u = v.px + .5f; v.v = .5f - v.py; q.v.push_back(v); q.box.add({v.px, v.py, 0}); } q.i = {0, 1, 2, 0, 2, 3}; screen = upload(q);
    for (int k = 0; k < 4; k++) { screenMat[k] = assets::flat({.01f, .012f, .015f}, .12f, 0, {1.5f, 1.5f, 1.5f}); screenMat[k].tEm = screenTexture(k); }
    vec3 lc[4] = {{.1f, 1.f, .3f}, {1.f, .55f, .05f}, {1.f, .08f, .05f}, {.2f, .6f, 1.f}};
    for (int k = 0; k < 4; k++) ledMat[k] = assets::flat(lc[k] * .2f, .3f, 0, lc[k] * 4.f);
    MeshData fl = mg::lathe({{.46f, 0}, {.5f, .25f}, {.36f, 1.1f}, {.18f, 2.2f}, {0, 3.2f}}, 24); flame = upload(fl);
    MeshData rp; box(rp, {0, 0, 0}, {1.5f, .1f, 3.9f}, .025f); for (int i = 0; i < 11; i++) box(rp, {0, .065f, -1.75f + i * .35f}, {1.3f, .035f, .06f}, .01f); for (int s = -1; s <= 1; s += 2) box(rp, {s * .72f, .09f, 0}, {.08f, .14f, 3.9f}, .02f); ramp = upload(rp);
    MeshData br; Rng r(3); for (int i = 0; i < 14; i++) { float a = i * TAU / 14, L = r.range(.2f, .65f); std::vector<vec3> path = {{0, 0, 0}, {0, std::sin(a) * L * .55f + r.range(-.05f, .05f), std::cos(a) * L * .55f}, {0, std::sin(a) * L, std::cos(a) * L}}; mg::append(br, mg::tube(path, {.05f, .03f, .004f}, 6), mat4()); } mg::append(br, mg::ellipsoid({.05f, .22f, .26f}, 16, 10), mat4()); breach = upload(br);
    MeshData cr; for (int i = 0; i < 16; i++) { vec3 p{r.range(-.4f, .4f), 0, r.range(-.5f, .5f)}; std::vector<vec3> path{p}; float a = r.range(0, TAU); for (int k = 0; k < 4; k++) { a += r.range(-1, 1); p += vec3(std::cos(a) * .18f, 0, std::sin(a) * .18f); path.push_back(p); } mg::append(cr, mg::tube(path, {.012f, .01f, .008f, .006f, .002f}, 5), mat4()); } crack = upload(cr);
  }
  stations = {
    {ST_SEAT, {0, 1.0f, -4.0f}, .8f, false, "Пульт пилота"},
    {ST_POWER, {-2.75f, 1.3f, -1.0f}, .75f, false, "Силовой щит"},
    {ST_O2, {2.65f, 1.0f, -1.0f}, .75f, false, "Кислородный блок"},
    {ST_ENGINE, {-2.35f, 1.3f, 3.5f}, .8f, false, "Трубы двигателя"},
    {ST_BENCH, {2.35f, 1.0f, 2.5f}, .85f, false, "Верстак"},
    {ST_DOOR, {0, 1.2f, 4.95f}, .8f, false, "Шлюз"},
    {ST_LAMP, {0, 2.82f, .5f}, .55f, false, "Лампа кабины"},
    {ST_PANEL, {5.2f, 2.3f, .5f}, 2.2f, true, "Солнечная панель"},
    {ST_NOZZLE, {-3.45f, .65f, 5.9f}, 1.1f, true, "Сопло двигателя"},
    {ST_BREACH, {-3.55f, 1.1f, -1.8f}, .9f, true, "Обшивка борта"},
    {ST_DOOR_OUT, {0, 1.0f, 5.35f}, 1.0f, true, "Шлюз"},
  };
}

// ---------------- рисование ----------------
void Ship::draw(Frame& f, const mat4& W, const ShipLook& k) {
  const Systems& s = *k.sys;
  for (auto& b : inner) f.add(b.mesh.get(), W, b.mat, b.shadow);
  for (auto& b : outer) f.add(b.mesh.get(), W, b.mat, b.shadow);
  for (auto& p : props) f.addModel(p.m, p.variant, W * p.M, {1, 1, 1}, 1, true);
  f.add(door.get(), W * translate({k.door * 1.42f, 1.14f, 5.1f}), doorMat);
  f.add(glass.get(), W, glassMat, false);
  if (k.ramp) { float len = 3.9f, ang = std::asin(clampf(-GROUND / len, 0, 1)); f.add(ramp.get(), W * translate({0, GROUND * .5f - .04f, 5.2f + std::cos(ang) * len * .5f}) * rotX(ang), outer.front().mat); }

  if (k.dents > 0 && !k.inside) {
    rnd::Material hot = assets::flat({.03f, .012f, .006f}, .8f, .3f, vec3(1.3f, .32f, .05f) * (.7f + .3f * std::sin(k.time * 4)));
    rnd::Material soot = assets::flat({.012f, .011f, .01f}, .95f, .1f);
    for (int i = 0; i < std::min(k.dents, DENTS); i++) {
      Dent d = dent(i); mat4 turn = d.n.y > .5f ? rotZ(PI * .5f) : d.n.z > .5f ? rotY(PI * .5f) : mat4();
      mat4 M = W * translate(d.pos) * turn * rotX((float)i * 1.7f);
      f.add(ledBox.get(), M * scale(vec3(.03f, .46f, .34f)), soot, false); f.add(ledBox.get(), M * rotX(.8f) * scale(vec3(.028f, .34f, .5f)), soot, false);
      f.add(breach.get(), M * translate({d.n.x < 0 || d.n.y < 0 ? -.012f : .012f, 0, 0}) * scale(vec3(.45f)), hot, false);
    }
  }
  auto P = [&](vec3 p) { return (W * vec4(p, 1)).xyz(); };
  // свет кабины
  bool power = s.power > 1, lampOk = !s.fault[F_LAMP] && power;
  float flick = s.fault[F_WIRING] ? (vnoise2(k.time * 9, 0, 4) > .35f ? 1.f : .15f) : 1.f;
  rnd::Material lm = assets::flat({.7f, .72f, .75f}, .3f, 0, lampOk ? vec3(1.f, .92f, .8f) * (5.f * flick) : vec3(0));
  for (float z : {.5f, -2.8f, 3.3f}) {
    bool main = z == .5f; bool on = main ? lampOk : power;
    f.add(lampMesh.get(), W * translate({0, 2.84f, z}), main ? lm : assets::flat({.6f, .62f, .66f}, .3f, 0, on ? vec3(.75f, .85f, 1.f) * (1.3f * flick) : vec3(0)), false);
    if (k.inside && on) f.light(P({0, 2.6f, z}), main ? vec3{1.f, .88f, .72f} : vec3{.7f, .82f, 1.f}, (main ? 9.f : 2.2f) * flick, main ? 8.f : 5.f, main, 100 + (uint64_t)(z * 10 + 50));
  }
  if (!power || s.fault[F_LAMP]) if (k.inside) f.light(P({0, 2.4f, 3.8f}), {1.f, .12f, .06f}, 1.4f + std::sin(k.time * 2.4f) * .6f, 7, false, 130);
  // экраны
  if (power && k.screensOn) {
    struct Sc { vec3 p; float yaw, pitch, w, h; int tex; };
    const Sc sc[] = {{{-.72f, 1.135f, -4.52f}, 0, -.42f, .62f, .4f, 0}, {{.72f, 1.135f, -4.52f}, 0, -.42f, .62f, .4f, 2}, {{-2.14f, 1.16f, -4.2f}, .5f, -.3f, .48f, .36f, 1}, {{2.14f, 1.16f, -4.2f}, -.5f, -.3f, .48f, .36f, 3}, {{-2.765f, 1.68f, -1.0f}, PI * .5f, 0, .8f, .34f, 1}, {{2.6f, 1.02f, -1.0f}, -PI * .5f, 0, .7f, .3f, 2}, {{2.915f, 1.72f, 2.5f}, -PI * .5f, 0, .9f, .55f, 3}};
    for (const Sc& q : sc) {
      mat4 M = W * translate(q.p) * rotY(q.yaw) * rotX(q.pitch);
      f.add(screen.get(), M * translate({0, 0, .012f}) * scale({q.w, q.h, 1}), screenMat[q.tex], false);
      f.add(ledBox.get(), M * scale({q.w + .05f, q.h + .05f, .02f}), assets::flat({.02f, .022f, .026f}, .4f, .5f), false);
    }
    if (k.inside) { f.light(P({-.9f, 1.35f, -4.1f}), {.3f, .7f, 1.f}, .6f * flick, 2.6f, false, 140); f.light(P({.9f, 1.35f, -4.1f}), {.35f, 1.f, .6f}, .5f * flick, 2.6f, false, 141); }
  }
  // индикаторы состояний
  auto led = [&](vec3 p, int color, float size = .028f) { f.add(ledBox.get(), W * translate(p) * scale(vec3(size)), ledMat[color], false); };
  auto status = [&](vec3 p, int fa) { led(p, s.fault[fa] ? (std::sin(k.time * 6) > 0 ? 2 : 1) : 0, .04f); };
  if (power) {
    status({-2.74f, 1.98f, -1.4f}, F_WIRING); status({-2.74f, 1.98f, -1.25f}, F_REGULATOR);
    status({2.58f, .84f, -1.45f}, F_PUMP); status({2.58f, .84f, -1.3f}, F_FILTER);
    status({-2.14f, 1.62f, 3.3f}, F_COOLANT); status({-2.14f, 1.62f, 3.45f}, F_NOZZLE);
    for (int i = 0; i < 26; i++) { Rng r(500 + i); float x = -1.5f + i * .12f; if (std::fabs(x) < .28f) continue; if (std::sin(k.time * r.range(.3f, 2.f) + r.range(0, 9)) > -.4f) led({x, .99f, -4.36f}, r.chance(.6f) ? 3 : r.chance(.5f) ? 0 : 1, .018f); }
    if (s.fault[F_BREACH] && k.inside) f.light(P({0, 2.5f, -1}), {1, .1f, .05f}, std::sin(k.time * 5) > 0 ? 2.f : 0.f, 8, false, 131);
  }
  // свет у шлюза и габаритные огни
  led({-.95f, 2.45f, 5.36f}, 2, .07f); led({.95f, 2.45f, 5.36f}, 0, .07f);
  led({-9.0f, 2.55f, .5f}, 2, .1f); led({9.0f, 2.55f, .5f}, 0, .1f);
  if (std::fmod(k.time, 1.6f) < .12f) { led({1.1f, 5.05f, -1.7f}, 2, .1f); }
  if (!k.inside && power) { f.light(P({0, 2.6f, 5.9f}), {1.f, .85f, .65f}, 5, 8, false, 150); for (int sx = -1; sx <= 1; sx += 2) f.light(P({sx * 2.6f, -.35f, 3.4f}), {.6f, .75f, 1.f}, 2, 6, false, 151 + sx); }
  // двигатели
  if (k.thrust > .01f) for (int sx = -1; sx <= 1; sx += 2) {
    float j = .9f + .2f * vnoise2(k.time * 23, (float)sx, 8);
    rnd::Material fm = assets::flat({.01f, .01f, .02f}, 1, 0, vec3(.35f, .65f, 1.f) * (7.f * k.thrust)); fm.flags = 16 | 2; fm.albedo = {.18f, .5f, 1.6f, .32f * k.thrust}; fm.doubleSided = true;
    f.add(flame.get(), W * translate({sx * 3.45f, .65f, 5.95f}) * rotX(PI * .5f) * scale({k.thrust * j, k.thrust * j * 1.2f, k.thrust * j}), fm, false);
    f.light(P({sx * 3.45f, .65f, 7.0f}), {.4f, .65f, 1.f}, 14 * k.thrust, 12, false, 160 + sx);
  }
  // видимые следы поломок
  if (s.fault[F_BREACH]) { rnd::Material bm = assets::flat({.015f, .012f, .01f}, .9f, .2f); f.add(breach.get(), W * translate({-3.47f, 1.15f, -1.8f}), bm, false); if (k.inside) f.add(breach.get(), W * translate({-2.985f, 1.75f, -2.55f}) * scale(vec3(.55f)), bm, false); }
  if (s.fault[F_PANEL]) f.add(crack.get(), W * translate({4.85f, 2.43f, .5f}) * scale(vec3(1.9f)), assets::flat({.6f, .65f, .7f}, .4f, .4f), false);
  if (s.fault[F_NOZZLE]) f.add(breach.get(), W * translate({-4.05f, .65f, 5.7f}) * scale({1, .9f, .9f}), assets::flat({.3f, .08f, .02f}, .8f, .2f, {2.f * (.6f + .4f * std::sin(k.time * 7)), .35f, .04f}), false);
  if (s.fault[F_COOLANT] && k.inside) led({-2.02f, .06f, 4.55f}, 3, .1f);
}

Ship::Dent Ship::dent(int i) {
  static const Dent d[DENTS] = {
    {{-3.48f, 1.2f, -1.8f}, {-1, 0, 0}}, {{3.48f, 1.5f, -.6f}, {1, 0, 0}}, {{-3.48f, 1.8f, 1.6f}, {-1, 0, 0}}, {{3.48f, .9f, 2.0f}, {1, 0, 0}},
    {{.0f, 3.86f, .9f}, {0, 1, 0}}, {{-1.5f, 3.5f, -2.6f}, {0, 1, 0}}, {{1.6f, 3.5f, 2.6f}, {0, 1, 0}}, {{3.48f, 1.6f, -3.4f}, {1, 0, 0}},
    {{-3.48f, 1.0f, -3.6f}, {-1, 0, 0}}, {{.0f, 1.2f, 5.4f}, {0, 0, 1}}};
  return d[clampi(i, 0, DENTS - 1)];
}

// ---------------- столкновения ----------------
void Ship::collideInside(vec3& p, float r) const {
  p.x = clampf(p.x, -2.92f + r, 2.92f - r); p.z = clampf(p.z, -4.9f + r, 4.95f - r);
  for (const AABB& b : solid) {
    float x0 = b.lo.x - r, x1 = b.hi.x + r, z0 = b.lo.z - r, z1 = b.hi.z + r;
    if (p.x <= x0 || p.x >= x1 || p.z <= z0 || p.z >= z1) continue;
    float a = p.x - x0, c = x1 - p.x, d = p.z - z0, e = z1 - p.z, m = std::min(std::min(a, c), std::min(d, e));
    if (m == a) p.x = x0; else if (m == c) p.x = x1; else if (m == d) p.z = z0; else p.z = z1;
  }
}
float Ship::rampHeight(vec3 p) const {
  if (std::fabs(p.x) > .75f || p.z < 4.9f || p.z > 8.75f) return -1e9f;
  float len = 3.9f, ang = std::asin(clampf(-GROUND / len, 0, 1)); float t = saturate((p.z - 5.2f) / (std::cos(ang) * len));
  return GROUND * t + .03f;
}
void Ship::collideOutside(vec3& p, float r) const {
  // p.y — ноги; корпус (вместе с двигателями) мешает только тем, кто на его высоте
  float head = p.y + 1.8f;
  auto push = [&](float x0, float x1, float z0, float z1) {
    x0 -= r; x1 += r; z0 -= r; z1 += r; if (p.x <= x0 || p.x >= x1 || p.z <= z0 || p.z >= z1) return;
    float a = p.x - x0, c = x1 - p.x, d = p.z - z0, e = z1 - p.z, m = std::min(std::min(a, c), std::min(d, e));
    if (m == a) p.x = x0; else if (m == c) p.x = x1; else if (m == d) p.z = z0; else p.z = z1;
  };
  bool onRamp = rampHeight(p) > -1e8f && p.y >= rampHeight(p) - .5f;
  if (head > -.3f && p.y < 3.6f && !onRamp) push(-3.5f, 3.5f, -5.4f, 5.3f);
  if (head > 0 && p.y < 1.4f) { push(-4.2f, -2.75f, 2.4f, 5.9f); push(2.75f, 4.2f, 2.4f, 5.9f); }
}
