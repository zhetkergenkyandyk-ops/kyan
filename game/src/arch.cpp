#include "arch.h"
#include <algorithm>

namespace arch {
bool fine = true;
static float hashF(uint32_t x) { return (hashU(x) >> 8) / 16777216.f; }
static vec3 tone(Rng& r, float lo = .72f) { float k = r.range(lo, 1.f); return vec3(k, k * r.range(.94f, 1.f), k * r.range(.88f, 1.f)); }

// брусок с фаской: рисунок текстуры идёт вдоль оси grain; у каждого куска свой сдвиг, чтобы доски не повторялись
static MeshData slab(vec3 s, float r, int grain, vec2 off = {0, 0}) {
  MeshData m = mg::roundBox(s, std::min(r, std::min(s.x, std::min(s.y, s.z)) * .4f), 1);
  size_t per = m.v.size() / 6;
  for (size_t i = 0; i < m.v.size(); i++) {
    int axis = (int)(i / per) / 2, a = (axis + 1) % 3, b = (axis + 2) % 3; vec3 p{m.v[i].px, m.v[i].py, m.v[i].pz};
    float u, v; if (grain == axis) { u = p[a]; v = p[b]; } else { u = p[grain == a ? b : a]; v = -p[grain]; }
    m.v[i].u = u + off.x; m.v[i].v = v + off.y;
  }
  return m;
}
static vec2 anyOff(Rng& r) { return {r.range(0, 7), r.range(0, 7)}; }
static void put(MeshData& d, const MeshData& s, const mat4& M, vec3 c = {1, 1, 1}) { mg::append(d, s, M, c); }

// тёсаный камень: углы сбиты, грани неровные
static MeshData stone(vec3 s, Rng& r) {
  MeshData m = slab(s, .035f, 1, anyOff(r)); uint32_t sd = r.next();
  float amp = std::min(.03f, std::min(s.x, std::min(s.y, s.z)) * .09f);
  for (Vertex& v : m.v) {
    auto h = [&](int k) { return (hashU((uint32_t)(int)std::lround(v.px * 500) * 73856093u ^ (uint32_t)(int)std::lround(v.py * 500) * 19349663u ^ (uint32_t)(int)std::lround(v.pz * 500) * 83492791u ^ (sd + k)) >> 16) / 65535.f - .5f; };
    float a = h(1), b = h(2), c = h(3); v.px += a * amp * 2; v.py += b * amp * 1.4f; v.pz += c * amp * 2;
  }
  return m;
}
static const MeshData& rivet() { static const MeshData m = mg::lathe({{.017f, 0}, {.013f, .008f}, {0, .011f}}, 6); return m; }
static const MeshData& nail() { static const MeshData m = mg::lathe({{.009f, 0}, {.007f, .003f}, {0, .004f}}, 5); return m; }

// матрица, у которой ось Y детали смотрит по axis (для заклёпок и гвоздей на гранях)
static mat4 facing(int axis, float sgn) { return axis == 1 ? (sgn > 0 ? mat4() : rotX(PI)) : axis == 0 ? rotZ(-sgn * PI * .5f) : rotX(sgn * PI * .5f); }

// щит из досок: тонкая ось t, доски вдоль L, набор вдоль W
static void planked(Kit& k, int mat, const mat4& M, vec3 size, int t, int L, int W, Rng& r) {
  float bw = size[W] > 1.2f ? .24f : .17f; int n = std::max(1, (int)std::lround(size[W] / bw)); float w = size[W] / n;
  for (int i = 0; i < n; i++) {
    vec3 s = size, at(0); s[W] = w - r.range(.006f, .016f); s[t] = size[t] * r.range(.84f, 1.f); s[L] = size[L] - r.range(0, .012f);
    at[W] = -size[W] * .5f + w * (i + .5f);
    // длинные доски — с разбежкой стыков
    int cuts = size[L] > 2.9f && r.chance(.55f) ? 2 : 1; float cut = cuts == 2 ? r.range(.32f, .68f) : 1;
    for (int c = 0; c < cuts; c++) {
      vec3 s1 = s, a1 = at; float from = c ? cut : 0, to = c || cuts == 1 ? 1 : cut; s1[L] = s[L] * (to - from) - (cuts == 2 ? .006f : 0); a1[L] = s[L] * ((from + to) * .5f - .5f);
      put(k.d[mat], slab(s1, .01f, L, anyOff(r)), M * translate(a1) * (t == 1 ? rotY(r.range(-.002f, .002f)) : mat4()), tone(r, .62f));
      if (fine) for (int e = -1; e <= 1; e += 2) for (int f = -1; f <= 1; f += 2) for (int h = -1; h <= 1; h += 2) {
        vec3 p = a1; p[L] += e * (s1[L] * .5f - .07f); p[W] += h * s1[W] * .27f; p[t] += f * s1[t] * .5f;
        put(k.d[M_FRAME], nail(), M * translate(p) * facing(t, (float)f), {.8f, .8f, .8f});
      }
    }
  }
}
// клёпаный стальной щит: лист, рама по краю, рёбра через метр
static void plated(Kit& k, int mat, const mat4& M, vec3 size, int t, Rng& r) {
  int a = (t + 1) % 3, b = (t + 2) % 3; vec3 core = size; core[t] *= .72f; core[a] -= .02f; core[b] -= .02f;
  put(k.d[mat], slab(core, .01f, b, anyOff(r)), M, {.9f, .9f, .9f});
  float rim = std::min(.11f, std::min(size[a], size[b]) * .16f);
  auto bar = [&](int along, float at, float len) {
    int over = along == a ? b : a; vec3 s; s[t] = size[t]; s[along] = len; s[over] = rim; vec3 p(0); p[over] = at;
    put(k.d[mat], slab(s, .012f, along, anyOff(r)), M * translate(p), tone(r, .9f));
    int n = std::max(2, (int)(len / .26f));
    if (fine) for (int i = 0; i < n; i++) for (int f = -1; f <= 1; f += 2) { vec3 q = p; q[along] = -len * .5f + len * (i + .5f) / n; q[t] = f * size[t] * .5f; put(k.d[M_FRAME], rivet(), M * translate(q) * facing(t, (float)f)); }
  };
  for (int s = -1; s <= 1; s += 2) { bar(a, s * (size[b] - rim) * .5f, size[a]); bar(b, s * (size[a] - rim) * .5f, size[b] - rim * 2); }
  int long_ = size[a] > size[b] ? a : b, short_ = long_ == a ? b : a, ribs = (int)(size[long_] / 1.25f);
  for (int i = 1; i < ribs; i++) bar(short_, -size[long_] * .5f + size[long_] * i / ribs, size[short_] - rim * 2);
}
// кладка: лист с фактурой настоящей стены, по торцам и сверху — отдельные камни
static void masonry(Kit& k, const mat4& M, vec3 size, int t, Rng& r) {
  vec3 core = size; core[t] *= .86f; put(k.d[M_BLOCK], slab(core, .01f, t == 1 ? 0 : 1, anyOff(r)), M);
  if (t == 1) return;
  int W = t == 0 ? 2 : 0;
  for (int s = -1; s <= 1; s += 2) for (float y = -size.y * .5f; y < size.y * .5f - .05f;) {
    float h = std::min(r.range(.2f, .32f), size.y * .5f - y); vec3 q; q[t] = size[t] * r.range(.98f, 1.06f); q[W] = r.range(.22f, .42f); q.y = h - .012f;
    vec3 p(0); p[W] = s * (size[W] * .5f - q[W] * .5f); p.y = y + h * .5f; put(k.d[M_STONE], stone(q, r), M * translate(p), tone(r, .7f)); y += h;
  }
  for (float x = -size[W] * .5f; x < size[W] * .5f - .05f;) {
    float w = std::min(r.range(.3f, .6f), size[W] * .5f - x); vec3 q; q[t] = size[t] * r.range(1.04f, 1.12f); q[W] = w - .012f; q.y = r.range(.1f, .14f);
    vec3 p(0); p[W] = x + w * .5f; p.y = size.y * .5f - q.y * .4f; put(k.d[M_STONE], stone(q, r), M * translate(p), tone(r, .7f)); x += w;
  }
}
// мягкое: перина, полотно, ковёр — складки и провисшие края
static MeshData soft(vec3 s, Rng& r) {
  int nx = clampi((int)(s.x / .07f), 3, 40), nz = clampi((int)(s.z / .07f), 3, 40), ny = clampi((int)(s.y / .07f), 1, 24);
  MeshData m = meshes::box(s, nx, ny, nz); uint32_t sd = r.next(); vec3 h = s * .5f; float amp = std::min(.02f, std::min(s.x, std::min(s.y, s.z)) * .28f);
  float rad = std::min(h.x, std::min(h.y, h.z)) * .85f;
  for (Vertex& v : m.v) {
    vec3 p{v.px, v.py, v.pz}; vec3 in{clampf(p.x, -h.x + rad, h.x - rad), clampf(p.y, -h.y + rad, h.y - rad), clampf(p.z, -h.z + rad, h.z - rad)}; vec3 d = p - in; float l = length(d);
    if (l > rad) p = in + d * (rad / l);
    float w = std::sin(p.x * 9 + p.z * 4 + (sd % 17)) * std::sin(p.z * 7 - p.x * 3 + (sd % 11)) + .6f * std::sin(p.x * 21 + p.y * 13 + p.z * 17);
    p += vec3(v.nx, v.ny, v.nz) * (w * amp);
    v.px = p.x; v.py = p.y; v.pz = p.z; v.u = p.x + p.y * std::fabs(v.nx); v.v = p.z + p.y * std::fabs(v.nz);
  }
  mg::computeNormals(m); return m;
}
static void leaves(MeshData& d, const mat4& M, vec3 rad, int n, float size, Rng& r) {
  for (int i = 0; i < n; i++) {
    float z = r.range(-.55f, 1.f), a = r.range(0, TAU), q = std::sqrt(std::max(0.f, 1 - z * z)); vec3 out{q * std::cos(a), z, q * std::sin(a)};
    float depth = std::pow(r.f(), .35f); vec3 p = out * rad * depth; float s = size * r.range(.65f, 1.3f);
    vec3 dir = normalize(out + vec3(r.range(-.8f, .8f), r.range(-.9f, .5f), r.range(-.8f, .8f))), side = normalize(cross(dir, vec3(r.range(-1, 1), r.range(-1, 1), r.range(-1, 1)))), up = cross(side, dir);
    MeshData l; vec3 n_ = normalize(out + up * .35f); float k = (.35f + .65f * depth) * r.range(.75f, 1.f);
    vec3 pt[5] = {p, p + dir * (s * .45f) + side * (s * .27f) + up * (s * .07f), p + dir * s, p + dir * (s * .45f) - side * (s * .27f) + up * (s * .07f), p + dir * (s * .5f)};
    for (int j = 0; j < 5; j++) { Vertex v; v.px = pt[j].x; v.py = pt[j].y; v.pz = pt[j].z; v.nx = n_.x; v.ny = n_.y; v.nz = n_.z; l.v.push_back(v); }
    l.i = {0, 1, 4, 1, 2, 4, 2, 3, 4, 3, 0, 4}; put(d, l, M, vec3(k * r.range(.75f, 1.f), k, k * r.range(.6f, .9f)));
  }
}
static void tuft(MeshData& d, const mat4& M, float rad, float h, int n, Rng& r) {
  for (int i = 0; i < n; i++) {
    float a = r.range(0, TAU), b = r.range(0, rad * .5f), H = h * r.range(.65f, 1.08f), w = .012f + h * .012f; vec3 o{std::cos(a) * b, -h * .5f, std::sin(a) * b}, lean{std::cos(a) * rad * r.range(.2f, .8f), 0, std::sin(a) * rad * r.range(.2f, .8f)}, side{-std::sin(a) * w, 0, std::cos(a) * w};
    MeshData l; for (int j = 0; j <= 3; j++) { float u = j / 3.f; vec3 c = o + vec3(0, H * (u - .12f * u * u), 0) + lean * (u * u); float q = j == 3 ? .1f : 1 - u * .5f; for (int s = -1; s <= 1; s += 2) { Vertex v; v.px = c.x + side.x * s * q; v.py = c.y; v.pz = c.z + side.z * s * q; vec3 nn = normalize(vec3(std::cos(a) * .5f, .8f, std::sin(a) * .5f)); v.nx = nn.x; v.ny = nn.y; v.nz = nn.z; l.v.push_back(v); } }
    for (uint32_t j = 0; j < 3; j++) l.i.insert(l.i.end(), {j * 2, j * 2 + 1, j * 2 + 3, j * 2, j * 2 + 3, j * 2 + 2});
    float c = r.range(.65f, 1.f); put(d, l, M, {c, c, c * .9f});
  }
}

void box(Kit& k, int mat, const mat4& M, vec3 s, uint32_t seed) {
  Rng r(seed * 2654435761u + 7); int t = s.x < s.y ? (s.x < s.z ? 0 : 2) : (s.y < s.z ? 1 : 2), a = (t + 1) % 3, b = (t + 2) % 3;
  int L = s[a] > s[b] ? a : b, W = L == a ? b : a; float thin = s[t], wide = s[W], len = s[L];
  switch (mat) {
    case M_WOOD: case M_WOODDARK:
      if (thin > .42f) {   // короб: обшит досками со всех сторон, углы — брусками
        put(k.d[M_WOODDARK], slab(s - vec3(.06f), .01f, 1, anyOff(r)), M, {.5f, .5f, .5f});
        for (int ax = 0; ax < 3; ax++) for (int f = -1; f <= 1; f += 2) { vec3 q = s; q[ax] = .04f; vec3 p(0); p[ax] = f * (s[ax] * .5f - .02f); int u = (ax + 1) % 3, w = (ax + 2) % 3; if (ax != 1) { u = 1; w = ax == 0 ? 2 : 0; if (s.y < s[w]) std::swap(u, w); } planked(k, mat, M * translate(p), q, ax, u, w, r); }
        for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) put(k.d[M_WOODDARK], slab({.09f, s.y + .02f, .09f}, .012f, 1, anyOff(r)), M * translate({i * (s.x * .5f - .035f), 0, j * (s.z * .5f - .035f)}), tone(r));
      } else if (wide > .5f) { if (t != 1 && s.y > .9f) { L = 1; W = t == 0 ? 2 : 0; } planked(k, mat, M, s, t, L, W, r); }
      else put(k.d[mat], slab(s, .018f, L, anyOff(r)), M, tone(r, .75f));
      break;
    case M_STONE:
      if (wide > .9f && thin < .7f) { if (t == 1 && thin < .35f && len > 2) { put(k.d[M_FLAG], slab(s, .03f, 0, anyOff(r)), M); break; } masonry(k, M, s, t, r); }
      else if (len > .8f && t != 1) {   // ряд камней
        int n = std::max(1, (int)std::lround(len / .45f)); for (int i = 0; i < n; i++) { vec3 q = s, p(0); q[L] = len / n - .012f; p[L] = -len * .5f + len * (i + .5f) / n; put(k.d[M_STONE], stone(q, r), M * translate(p), tone(r, .7f)); }
      } else put(k.d[M_STONE], stone(s, r), M, tone(r, .8f));
      break;
    case M_HULL: case M_METAL:
      if (t == 1 && len > 2.5f && mat == M_METAL) { put(k.d[mat], slab(s, .015f, 0, anyOff(r)), M); break; }
      if (wide > .55f && thin < .4f) plated(k, mat, M, s, t, r);
      else if (thin >= .4f) {   // корпус машины: шкаф со швами, утопленной дверцей, решёткой и болтами
        put(k.d[mat], slab(s, .035f, 1, anyOff(r)), M);
        for (int ax = 0; ax < 3; ax += 2) for (int f = -1; f <= 1; f += 2) {
          int w = ax == 0 ? 2 : 0; vec3 q; q[ax] = .014f; q[w] = s[w] * .8f; q.y = s.y * .74f; vec3 p(0); p[ax] = f * s[ax] * .5f; put(k.d[mat], slab(q, .006f, 1, anyOff(r)), M * translate(p), {.82f, .84f, .86f});
          for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) { vec3 e = p; e[w] += i * q[w] * .45f; e.y += j * q.y * .44f; e[ax] += f * .007f; put(k.d[M_FRAME], rivet(), M * translate(e) * facing(ax, (float)f)); }
          if (s.y > .55f && r.chance(.6f)) for (int g = 0; g < 5; g++) { vec3 gq; gq[ax] = .02f; gq[w] = q[w] * .5f; gq.y = .016f; vec3 e = p; e.y += -q.y * .28f + g * .04f; e[ax] += f * .006f; put(k.d[M_DARK], slab(gq, .003f, w), M * translate(e)); }
          else { vec3 gq; gq[ax] = .035f; gq[w] = .03f; gq.y = .13f; vec3 e = p; e[w] += q[w] * .36f; e[ax] += f * .015f; put(k.d[M_FRAME], slab(gq, .008f, 1), M * translate(e)); }
        }
        put(k.d[M_FRAME], slab({s.x + .03f, .05f, s.z + .03f}, .01f, 0), M * translate({0, -s.y * .5f + .025f, 0}));
      } else put(k.d[mat], slab(s, .02f, L, anyOff(r)), M);
      break;
    case M_SOLAR: {   // панель: рама, ячейки с просветами
      put(k.d[M_FRAME], slab(s, .012f, L), M); vec3 in = s - vec3(.08f); int nu = std::max(2, (int)(in[a] / .19f)), nv = std::max(2, (int)(in[b] / .19f));
      for (int i = 0; i < nu; i++) for (int j = 0; j < nv; j++) { vec3 q; q[t] = s[t] + .008f; q[a] = in[a] / nu - .008f; q[b] = in[b] / nv - .008f; vec3 p(0); p[a] = -in[a] * .5f + in[a] * (i + .5f) / nu; p[b] = -in[b] * .5f + in[b] * (j + .5f) / nv; put(k.d[M_SOLAR], slab(q, .003f, L), M * translate(p), tone(r, .75f)); }
    } break;
    case M_GLASS: {   // стекло в переплёте
      vec3 q = s; q[t] = std::min(s[t], .02f); put(k.d[M_GLASS], slab(q, .002f, L), M); if (len < .9f) break;
      for (int ax : {a, b}) { int o = ax == a ? b : a, n = (int)std::lround(s[ax] / .78f); for (int i = 0; i <= n; i++) { vec3 e; e[t] = .055f; e[ax] = i == 0 || i == n ? .07f : .035f; e[o] = s[o]; vec3 p(0); p[ax] = -s[ax] * .5f + s[ax] * i / n; put(k.d[M_FRAME], slab(e, .008f, o), M * translate(p)); } }
    } break;
    case M_CLOTH: case M_BLANKET: put(k.d[mat], soft(s, r), M); break;
    case M_STRAW: put(k.d[mat], soft(s, r), M); for (int i = 0; i < 26; i++) { vec3 p{r.range(-.5f, .5f) * s.x, s.y * .5f, r.range(-.5f, .5f) * s.z}; tuft(k.d[mat], M * translate(p + vec3(0, .02f, 0)), .16f, .09f, 5, r); } break;
    case M_SOIL: {
      MeshData m = meshes::box(s, clampi((int)(s.x / .09f), 2, 40), 1, clampi((int)(s.z / .09f), 2, 40)); uint32_t sd = r.next();
      for (Vertex& v : m.v) if (v.py > 0) { float e = std::min(s.x * .5f - std::fabs(v.px), s.z * .5f - std::fabs(v.pz)); v.py += saturate(e * 8) * (.035f * std::sin(v.pz * 13) + .05f * ((hashU((uint32_t)(int)std::lround(v.px * 300) * 7919u ^ (uint32_t)(int)std::lround(v.pz * 300) * 104729u ^ sd) >> 16) / 65535.f)); v.u = v.px; v.v = v.pz; }
      mg::computeNormals(m); put(k.d[mat], m, M);
    } break;
    case M_LAMP: case M_FIRE:
      put(k.d[mat], slab(s, .015f, L), M);
      if (thin > .1f) for (int f = -1; f <= 1; f += 2) for (int g = -1; g <= 1; g += 2) { vec3 q; q[t] = s[t] + .03f; q[a] = q[b] = .022f; vec3 p(0); p[a] = f * s[a] * .5f; p[b] = g * s[b] * .5f; put(k.d[M_FRAME], slab(q, .005f, t), M * translate(p)); }
      break;
    case M_BRICK: case M_CONCRETE: case M_PLASTER: case M_SHEET: case M_DECK: case M_FLAG:
      put(k.d[mat], slab(s, mat == M_BRICK ? .008f : .015f, mat == M_DECK && t == 1 ? 0 : t == 1 ? 2 : 1, anyOff(r)), M); break;
    default: put(k.d[mat], slab(s, .014f, L, anyOff(r)), M);
  }
}

void cylinder(Kit& k, int mat, const mat4& M, float d, float h, uint32_t seed) {
  Rng r(seed * 2654435761u + 31); float R = d * .5f, H = h * .5f;
  auto ring = [&](int m, float y, float rad, float hh) { put(k.d[m], mg::lathe({{rad - .02f, y - hh}, {rad, y - hh * .7f}, {rad, y + hh * .7f}, {rad - .02f, y + hh}}, 28), M); };
  auto flange = [&](float y) {   // опорный фланец с болтами
    float f = R * 1.3f + .05f; put(k.d[M_FRAME], mg::lathe({{f, y}, {f, y + .025f}, {R, y + .035f}}, 20), M);
    for (int i = 0; i < 6; i++) { float a = i * TAU / 6; put(k.d[M_METAL], slab({.03f, .03f, .03f}, .006f, 1), M * translate({std::cos(a) * (R + f) * .5f, y + .035f, std::sin(a) * (R + f) * .5f}) * rotY(a)); }
  };
  switch (mat) {
    case M_WOOD: case M_WOODDARK:
      if (d >= .5f && h > .2f) {   // бочка: клёпки и обручи
        int n = std::max(10, (int)(TAU * R / .16f)); for (int i = 0; i < n; i++) { float a = (i + .5f) * TAU / n; for (int j = 0; j < 3; j++) { float b0 = 1 + .05f * std::sin(PI * (j + .5f) / 3); put(k.d[mat], slab({.045f, h / 3 + .004f, TAU * R / n * b0 - .004f}, .006f, 1, {i * .37f, j * h / 3}), M * rotY(-a) * translate({R * b0 - .022f, -H + h * (j + .5f) / 3, 0}) * rotZ((1 - j) * -.07f), vec3(.7f + .3f * hashF((uint32_t)i + seed))); } }
        put(k.d[M_WOODDARK], mg::lathe({{0, H - .05f}, {R - .02f, H - .05f}}, 24), M, {.6f, .6f, .6f});
        for (float y : {-.38f, .38f}) ring(M_FRAME, y * h, R * 1.035f + .006f, .025f);
      } else {
        std::vector<vec3> p; std::vector<float> w; int n = std::max(2, (int)(h / .35f)); for (int i = 0; i <= n; i++) { float u = (float)i / n; p.push_back({r.range(-.05f, .05f) * d * (i && i < n), -H + h * u, r.range(-.05f, .05f) * d * (i && i < n)}); w.push_back(R * (1.05f - .12f * u) * r.range(.95f, 1.04f)); }
        MeshData m = mg::tube(p, w, 12); for (Vertex& v : m.v) { v.u *= .35f; v.v = v.v * .5f + (seed % 5) * .3f; } put(k.d[mat], m, M, tone(r, .8f));
      }
      break;
    case M_STONE: {
      put(k.d[M_CONCRETE], mg::lathe({{R - .04f, -H}, {R - .04f, H - .02f}, {0, H - .02f}}, 24), M, {.6f, .6f, .6f});
      if (h < .22f || d < .5f) { MeshData m = mg::lathe({{R * .96f, -H}, {R, -H + .02f}, {R, H - .02f}, {R * .96f, H}, {0, H}}, 26); for (Vertex& v : m.v) { v.u *= TAU * R * .5f; v.v = v.py; } put(k.d[M_STONE], m, M); break; }
      int rows = std::max(1, (int)std::lround(h / .24f)); for (int j = 0; j < rows; j++) { int n = std::max(6, (int)(TAU * R / .36f)); for (int i = 0; i < n; i++) { float a = (i + (j & 1) * .5f) * TAU / n; put(k.d[M_STONE], stone({.16f, h / rows - .01f, TAU * R / n - .012f}, r), M * rotY(a) * translate({R - .075f + r.range(-.01f, .015f), -H + h * (j + .5f) / rows, 0}), tone(r, .7f)); } }
    } break;
    case M_HULL: case M_METAL: case M_COPPER: case M_DARK: case M_FRAME: case M_ACCENT: {
      int sides = d > .6f ? 36 : 18; float c = std::min(.04f, std::min(R, H) * .4f);
      std::vector<vec2> pr = {{0, -H}, {R - c, -H}, {R, -H + c}}; int n = d > .55f ? std::max(1, (int)(h / .7f)) : 1;
      for (int i = 1; i < n; i++) { float y = -H + h * i / n; pr.insert(pr.end(), {{R, y - .03f}, {R - .012f, y - .018f}, {R - .012f, y + .018f}, {R, y + .03f}}); }
      if (d > .7f && h > .8f) pr.insert(pr.end(), {{R, H - c * 2}, {R * .9f, H - c * .6f}, {R * .5f, H + d * .05f}, {0, H + d * .07f}}); else pr.insert(pr.end(), {{R, H - c}, {R - c, H}, {0, H}});
      MeshData m = mg::lathe(pr, sides); for (Vertex& v : m.v) { v.u *= TAU * R * .5f; v.v = v.py; } put(k.d[mat], m, M);
      if (h > .7f && d < .5f) flange(-H);
      if (d > .7f && h > .8f) { ring(M_FRAME, -H + .1f, R + .015f, .05f); ring(M_FRAME, H - .16f, R + .015f, .04f); for (int i = 0; i < 14; i++) { float a = i * TAU / 14; put(k.d[M_METAL], rivet(), M * translate({std::cos(a) * (R + .015f), H - .16f, std::sin(a) * (R + .015f)}) * rotY(-a) * rotZ(-PI * .5f)); }
        put(k.d[M_METAL], mg::lathe({{.13f, 0}, {.13f, .03f}, {.1f, .04f}, {0, .04f}}, 16), M * rotY(r.range(0, TAU)) * translate({R, 0, 0}) * rotZ(-PI * .5f));   // смотровой лючок
      }
    } break;
    case M_LEAF: if (h > .15f) { leaves(k.d[mat], M, {R, H, R}, 90, .16f, r); break; } [[fallthrough]];
    default: { MeshData m = mg::lathe({{0, -H}, {R, -H}, {R, H}, {0, H}}, 30); for (Vertex& v : m.v) { v.u = v.px; v.v = v.pz + v.py; } put(k.d[mat], m, M); }
  }
}

static void cone(Kit& k, int mat, const mat4& M, float d, float h, uint32_t seed) {
  Rng r(seed * 2654435761u + 77); float R = d * .5f, H = h * .5f;
  if (mat == M_LEAF || (mat == M_STRAW && h > .6f)) { tuft(k.d[mat], M, R * 1.3f, h * 1.15f, mat == M_LEAF ? 26 : 34, r); if (mat == M_LEAF) leaves(k.d[mat], M * translate({0, h * .1f, 0}), {R, H * .6f, R}, 26, .11f, r); return; }
  if (mat == M_STONE) { MeshData m = mg::lathe({{R, -H}, {R * .82f, -H * .4f}, {R * .45f, H * .35f}, {.015f, H}}, 7); for (Vertex& v : m.v) { float q = 1 + .22f * std::sin(v.py * 9 + seed + std::atan2(v.pz, v.px) * 3); v.px *= q; v.pz *= q; v.u = v.px + v.pz; v.v = v.py; } mg::computeNormals(m); put(k.d[mat], m, M, tone(r)); return; }
  if ((mat == M_WOOD || mat == M_STRAW || mat == M_THATCH) && d > .5f) {   // шатровая кровля
    for (int j = 0; j < 4; j++) { float a = j / 4.f, b = (j + 1.25f) / 4.f; b = std::min(b, 1.f); MeshData m = mg::lathe({{R * (1 - a) + .05f, -H + h * a - .03f}, {R * (1 - a) + .055f, -H + h * a}, {R * (1 - b) + .01f, -H + h * b}}, 24); for (Vertex& v : m.v) { v.u *= R * 2; v.v = -v.py; } put(k.d[M_THATCH], m, M, tone(r, .8f)); }
    return;
  }
  MeshData m = mg::lathe({{0, -H}, {R - .01f, -H}, {R, -H + .015f}, {R * .5f, 0}, {.02f, H}, {0, H}}, d > .8f ? 32 : 18); for (Vertex& v : m.v) { v.u *= R * 2; v.v = v.py; } put(k.d[mat], m, M);
}
static void ball(Kit& k, int mat, const mat4& M, float d, uint32_t seed) {
  Rng r(seed * 2654435761u + 91); float R = d * .5f;
  if (mat == M_LEAF) { MeshData core = mg::ellipsoid(vec3(R * .62f), 12, 8); put(k.d[M_LEAF], core, M, {.2f, .24f, .16f}); leaves(k.d[mat], M, vec3(R * 1.08f), clampi((int)(520 * d * d), 60, 620), .17f, r); return; }
  if (mat == M_STRAW) { put(k.d[M_THATCH], mg::ellipsoid(vec3(R), 18, 12), M); for (int i = 0; i < 10; i++) tuft(k.d[M_STRAW], M * rotY(i * .63f) * rotX(i * .5f) * translate({0, R * .9f, 0}), R * .6f, R * .7f, 7, r); return; }
  put(k.d[mat], mg::ellipsoid(vec3(R), d > .5f ? 40 : 18, d > .5f ? 28 : 12), M);
  if (d > .9f && (mat == M_HULL || mat == M_METAL)) for (int i = 0; i < 2; i++) { mat4 T = M * (i ? rotX(PI * .5f) : mat4()); put(k.d[M_FRAME], mg::lathe({{R, -.035f}, {R + .018f, -.03f}, {R + .018f, .03f}, {R, .035f}}, 40), T); }
}

void part(Kit& k, const PartDef& q, const mat4& M0, uint32_t seed) {
  mat4 M = M0 * translate(q.at);
  switch (q.kind) {
    case 'b': box(k, q.mat, M * rotX(q.tilt), q.size, seed); break;
    case 'c': cylinder(k, q.mat, M, q.size.x, q.size.y, seed); break;
    case 'n': cone(k, q.mat, M, q.size.x, q.size.y, seed); break;
    case 's': ball(k, q.mat, M, q.size.x, seed); break;
    default: break;   // роторы, стволы и двери подвижны — рисуются отдельно
  }
}

// ---------------- кровля ----------------
enum { RF_SHINGLE, RF_TILE, RF_THATCH, RF_SHEET };
// покрытие ската: x вдоль конька (ширина w), z вниз по скату от 0 до len; верх — по +y
static void covering(Kit& k, const mat4& M, float w, float len, int kind, Rng& r) {
  static const int mats[] = {M_SHINGLE, M_TILE, M_THATCH, M_SHEET}; MeshData& d = k.d[mats[kind]];
  float lap = kind == RF_SHINGLE ? .26f : kind == RF_TILE ? .36f : kind == RF_THATCH ? .62f : len; int rows = std::max(1, (int)std::lround(len / lap)); lap = len / rows;
  float wave = kind == RF_TILE ? .2f : .13f, amp = kind == RF_TILE ? .045f : kind == RF_SHEET ? .02f : 0, thick = kind == RF_THATCH ? .2f : kind == RF_TILE ? .035f : kind == RF_SHINGLE ? .03f : .012f;
  int seg = kind == RF_SHINGLE ? 0 : clampi((int)(w / (kind == RF_THATCH ? .12f : wave / 6)), 4, 240); float uo = r.range(0, 5), scale_ = kind == RF_TILE ? .42f : kind == RF_SHINGLE ? .5f : .5f;
  for (int j = 0; j < rows; j++) {
    float z0 = j * lap, z1 = (j + 1) * lap + (j + 1 < rows ? .05f : .06f);
    if (kind == RF_SHINGLE) {   // дранка: дощечки разной ширины и толщины
      for (float x = -w * .5f; x < w * .5f - .01f;) { float b = std::min(r.range(.1f, .2f), w * .5f - x); if (w * .5f - x - b < .05f) b = w * .5f - x; float dz = r.range(-.02f, .02f), t = thick * r.range(.7f, 1.2f);
        MeshData m = slab({b - .006f, t, z1 - z0}, .005f, 2, {x * 1.3f + uo, z0 * .7f + r.range(0, 1)}); put(k.d[M_WOOD], m, M * translate({x + b * .5f, t * .5f + .012f, (z0 + z1) * .5f + dz}) * rotX(-.035f - .075f), vec3(r.range(.42f, .8f)) * vec3(.92f, .95f, 1.f)); x += b; }
      continue;
    }
    MeshData m; for (int s = 0; s < 3; s++) for (int i = 0; i <= seg; i++) {   // верх ряда и нижний торец
      float x = -w * .5f + w * i / seg, h = amp > 0 ? amp * (kind == RF_TILE ? 2 * std::fabs(std::sin(PI * x / wave)) - .6f : std::sin(TAU * x / wave)) : .05f * std::sin(x * 7 + j * 2.1f) * std::sin(x * 17 + j);
      float jag = kind == RF_THATCH ? .05f * std::sin(x * 31 + j * 7) + .03f * std::sin(x * 67 + j) : 0;
      Vertex v; v.px = x; v.py = s == 0 ? h + thick * .35f : s == 1 ? h + thick : h * .7f - (kind == RF_THATCH ? .02f : .01f); v.pz = s == 0 ? z0 : z1 + jag; v.u = x * scale_ + uo; v.v = (s == 2 ? z1 + thick : v.pz) * scale_; m.v.push_back(v); }
    uint32_t W = (uint32_t)seg + 1; for (uint32_t s = 0; s < 2; s++) for (uint32_t i = 0; i < (uint32_t)seg; i++) { uint32_t a = s * W + i; m.i.insert(m.i.end(), {a, a + W, a + W + 1, a, a + W + 1, a + 1}); }
    mg::computeNormals(m); float c = r.range(.85f, 1.f); put(d, m, M, {c, c, c});
  }
}
// треугольный (или трапециевидный) щит из вертикальных досок: высота от y0 до h(x)
template <class F> static void gable(Kit& k, const mat4& M, float x0, float x1, float y0, F top, Rng& r) {
  int n = std::max(2, (int)std::lround((x1 - x0) / .2f)); float w = (x1 - x0) / n;
  for (int i = 0; i < n; i++) { float a = x0 + i * w, h0 = top(a), h1 = top(a + w); if (std::max(h0, h1) - y0 < .03f) continue; h0 = std::max(h0, y0 + .005f); h1 = std::max(h1, y0 + .005f);
    MeshData m = slab({w - .008f, 1, .05f}, .008f, 1, anyOff(r)); for (Vertex& v : m.v) { float u = saturate((v.px + w * .5f) / w), H = lerpf(h0, h1, u) - y0, y = (v.py + .5f) * H; v.v += (1 - H) * (v.py + .5f); v.py = y; } put(k.d[M_WOOD], m, M * translate({a + w * .5f, y0, 0}), tone(r, .62f)); }
}
constexpr float WALLTOP = -.24f;   // верх стен нижнего этажа относительно пола верхнего
static void slope(Kit& k, vec3 hi, vec3 lo, float w, int kind, Rng& r) {   // скат от hi к lo, ширина w вдоль z
  vec3 d = lo - hi; float len = length(d); d = d * (1 / len); vec3 up = normalize(vec3(-d.y * (d.x > 0 ? 1 : -1), std::fabs(d.x), 0)); if (up.y < 0) up = -up; vec3 x = cross(up, d);
  mat4 M; for (int i = 0; i < 3; i++) { M(i, 0) = x[i]; M(i, 1) = up[i]; M(i, 2) = d[i]; M(i, 3) = hi[i]; }
  int fr = kind == RF_SHEET ? M_FRAME : M_WOOD;
  if (kind != RF_SHEET) planked(k, M_WOOD, M * translate({0, -.03f, len * .5f}), {w - .02f, .04f, len - .02f}, 1, 0, 2, r);
  for (int i = -2; i <= 2; i++) put(k.d[fr == M_WOOD ? M_WOODDARK : fr], slab({.09f, .15f, len - .04f}, .012f, 2, anyOff(r)), M * translate({i * (w * .5f - .1f) * .5f, -.12f, len * .5f}), tone(r));   // стропила
  put(k.d[fr == M_WOOD ? M_WOODDARK : fr], slab({w, .17f, .035f}, .008f, 0, anyOff(r)), M * translate({0, -.04f, len}), tone(r));   // лобовая доска
  covering(k, M, w, len, kind, r);
}
static void ridge(Kit& k, vec3 at, float w, int kind, Rng& r) {
  int n = std::max(1, (int)std::lround(w / (kind == RF_SHEET ? 2.f : .42f))); static const int mats[] = {M_WOOD, M_TILE, M_THATCH, M_FRAME}; float R = kind == RF_THATCH ? .2f : kind == RF_TILE ? .13f : .11f;
  for (int i = 0; i < n; i++) { MeshData m = mg::tube({{0, 0, -w / n * .54f}, {0, .012f, w / n * .54f}}, {R, R * 1.06f}, kind == RF_SHINGLE ? 6 : 12); for (Vertex& v : m.v) { v.u *= .3f; v.v *= .3f; } put(k.d[mats[kind]], m, translate(at + vec3(0, 0, -w * .5f + w * (i + .5f) / n)), kind == RF_SHINGLE ? vec3(.5f) : tone(r, .85f)); }
}
static void gableRoof(Kit& k, int kind, int open, Rng& r) {   // конёк вдоль z; open: 1 — продолжается к −z, 2 — к +z
  float z0 = open & 1 ? -2.f : -2.35f, z1 = open & 2 ? 2.f : 2.35f, w = z1 - z0, zc = (z0 + z1) * .5f, top = 1.5f, e = 2.38f, low = WALLTOP - .13f;
  Kit t; for (int s = -1; s <= 1; s += 2) slope(t, {0, top, 0}, {s * e, low, 0}, w, kind, r); ridge(t, {0, top + .02f, 0}, w, kind, r);
  for (int m = 0; m < M_COUNT; m++) if (!t.d[m].v.empty()) put(k.d[m], t.d[m], translate({0, 0, zc}));
  int fr = kind == RF_SHEET ? M_FRAME : M_WOODDARK;
  put(k.d[fr], slab({.14f, .2f, w - .1f}, .015f, 2), translate({0, top - .22f, zc}));
  for (int s = -1; s <= 1; s += 2) put(k.d[fr], slab({.16f, .16f, 4}, .015f, 2, anyOff(r)), translate({s * 1.9f, WALLTOP + .08f, 0}));
  for (int s = -1; s <= 1; s += 2) {
    if (open & (s < 0 ? 1 : 2)) continue; float sl = (top - low) / e;
    gable(k, translate({0, 0, s * 1.93f}), -2, 2, WALLTOP, [&](float x) { return top - .1f - sl * std::fabs(x); }, r);
    put(k.d[fr], slab({4, .16f, .16f}, .015f, 0, anyOff(r)), translate({0, WALLTOP + .08f, s * 1.9f}));
    float len = std::sqrt(e * e + (top - low) * (top - low)); for (int q = -1; q <= 1; q += 2) put(k.d[fr], slab({len, .16f, .04f}, .008f, 0, anyOff(r)), translate({q * e * .5f, (top + low) * .5f, s * 2.36f}) * rotZ(-q * std::atan2(top - low, e)));   // ветровая доска
    put(k.d[M_GLASS], mg::lathe({{0, 0}, {.26f, 0}, {.26f, .02f}, {0, .02f}}, 20), translate({0, .62f, s * 1.965f}) * rotX(PI * .5f)); put(k.d[fr], mg::lathe({{.25f, -.02f}, {.33f, -.02f}, {.33f, .05f}, {.25f, .05f}}, 20), translate({0, .62f, s * 1.965f}) * rotX(s * PI * .5f));
  }
  put(k.d[fr], slab({3.9f, .14f, .12f}, .012f, 0, anyOff(r)), translate({0, WALLTOP + .1f, 0}));   // затяжка
}
static void shedRoof(Kit& k, int kind, int open, Rng& r) {   // поднимается к +x; open: 1 и 2 — вдоль z, 4 — у высокой стороны
  float z0 = open & 1 ? -2.f : -2.35f, z1 = open & 2 ? 2.f : 2.35f, w = z1 - z0, zc = (z0 + z1) * .5f, top = 1.62f, low = WALLTOP - .11f; Kit t;
  slope(t, {2.02f, top, 0}, {-2.38f, low, 0}, w, kind, r); if (open & 4) ridge(t, {2.0f, top + .03f, 0}, w, kind, r);
  for (int m = 0; m < M_COUNT; m++) if (!t.d[m].v.empty()) put(k.d[m], t.d[m], translate({0, 0, zc}));
  int fr = kind == RF_SHEET ? M_FRAME : M_WOODDARK; float sl = (top - low) / 4.4f;
  for (int s = -1; s <= 1; s += 2) if (!(open & (s < 0 ? 1 : 2))) { gable(k, translate({0, 0, s * 1.93f}), -2, 2, WALLTOP, [&](float x) { return low + (x + 2.38f) * sl - .1f; }, r); put(k.d[fr], slab({4.5f, .16f, .04f}, .008f, 0, anyOff(r)), translate({-.18f, (top + low) * .5f, s * 2.36f}) * rotZ(std::atan(sl))); }
  if (!(open & 4)) { gable(k, translate({1.93f, 0, 0}) * rotY(PI * .5f), -2, 2, WALLTOP, [&](float) { return top - .12f; }, r); put(k.d[fr], slab({.14f, .14f, 4}, .012f, 2), translate({1.9f, WALLTOP + .07f, 0})); }
  put(k.d[fr], slab({.16f, .16f, 4}, .015f, 2), translate({-1.9f, WALLTOP + .08f, 0}));
}

void look(Kit& k, int id, int open, uint32_t seed) {
  Rng r(seed * 7919u + 5);
  switch (id) {
    case LK_GABLE_SHINGLE: gableRoof(k, RF_SHINGLE, open, r); break;
    case LK_GABLE_TILE: gableRoof(k, RF_TILE, open, r); break;
    case LK_GABLE_THATCH: gableRoof(k, RF_THATCH, open, r); break;
    case LK_SHED_SHINGLE: shedRoof(k, RF_SHINGLE, open, r); break;
    case LK_SHED_SHEET: shedRoof(k, RF_SHEET, open, r); break;
    case LK_SHED_TILE: shedRoof(k, RF_TILE, open, r); break;
    case LK_LOGS: {   // сруб: брёвна в лапу, мох в пазах
      const int n = 12; float h = 2.76f / n;
      for (int i = 0; i < n; i++) {
        std::vector<vec3> p; std::vector<float> w; float len = 4.24f + r.range(-.05f, .05f); for (int j = 0; j <= 8; j++) { p.push_back({-len * .5f + len * j / 8, h * (i + .5f) + r.range(-.004f, .004f), r.range(-.008f, .008f)}); w.push_back(h * .54f * r.range(.97f, 1.04f)); }
        MeshData m = mg::tube(p, w, 14); for (Vertex& v : m.v) { v.u = v.u * .4f + i * .37f; v.v = v.v * .5f + i * .61f; } put(k.d[M_WOOD], m, mat4(), tone(r, .7f));
        if (i) put(k.d[M_THATCH], slab({4, .035f, .13f}, .01f, 0), translate({0, h * i, 0}), {.5f, .62f, .4f});
        for (int s = -1; s <= 1; s += 2) put(k.d[M_DECK], mg::lathe({{0, 0}, {h * .5f, 0}, {h * .48f, .012f}, {0, .014f}}, 14), translate({s * len * .5f, h * (i + .5f), 0}) * rotZ(-s * PI * .5f), {1.f, .95f, .8f});
      }
    } break;
    case LK_TIMBER: case LK_TIMBER_WIN: {   // фахверк: побелка в дубовой раме
      bool win = id == LK_TIMBER_WIN; auto beam = [&](float x, float y, float sx, float sy, float a = 0) { put(k.d[M_WOODDARK], slab({sx, sy, .22f}, .015f, sx > sy ? 0 : 1, anyOff(r)), translate({x, y, 0}) * rotZ(a), tone(r)); };
      if (!win) box(k, M_PLASTER, translate({0, 1.38f, 0}), {3.9f, 2.7f, .15f}, seed);
      else { for (int s = -1; s <= 1; s += 2) box(k, M_PLASTER, translate({s * 1.35f, 1.38f, 0}), {1.2f, 2.7f, .15f}, seed + s); box(k, M_PLASTER, translate({0, .45f, 0}), {1.6f, .85f, .15f}, seed); box(k, M_PLASTER, translate({0, 2.45f, 0}), {1.6f, .55f, .15f}, seed + 3); box(k, M_GLASS, translate({0, 1.55f, 0}), {1.5f, 1.25f, .03f}, seed); }
      for (float x : {-1.91f, 1.91f}) beam(x, 1.38f, .18f, 2.76f); for (float x : {-.8f, .8f}) beam(x, 1.38f, .15f, 2.7f);
      beam(0, .09f, 4, .18f); beam(0, 2.67f, 4, .18f); beam(-1.36f, 1.4f, 1.0f, .13f); beam(1.36f, 1.4f, 1.0f, .13f);
      if (win) { beam(0, .88f, 1.6f, .14f); beam(0, 2.2f, 1.6f, .14f); put(k.d[M_WOODDARK], slab({1.8f, .05f, .36f}, .01f, 0), translate({0, .96f, .06f})); } else beam(0, 1.4f, 1.6f, .13f);
      for (int s = -1; s <= 1; s += 2) { beam(s * 1.36f, .72f, .12f, 1.42f, s * .72f); beam(s * 1.36f, 2.03f, .12f, 1.32f, -s * .78f); }
    } break;
    case LK_STAIR_WOOD: case LK_STAIR_STONE: {
      bool st = id == LK_STAIR_STONE; float len = 4; int n = 12; float rise = 3.f / n, run = len / n;
      for (int i = 0; i < n; i++) { vec3 at{0, rise * (i + 1), -2 + run * (i + .5f)};
        if (st) { put(k.d[M_BLOCK], slab({1.7f, at.y - .08f, run + .002f}, .01f, 1), translate({0, at.y * .5f - .04f, at.z})); put(k.d[M_STONE], stone({1.84f, .09f, run + .05f}, r), translate(at - vec3(0, .045f, .02f)), tone(r, .8f)); }
        else put(k.d[M_WOOD], slab({1.6f, .055f, run + .04f}, .012f, 0, anyOff(r)), translate(at - vec3(0, .03f, 0)), tone(r, .7f)); }
      float L = std::sqrt(len * len + 9), a = -std::atan2(3.f, len);
      if (!st) for (int s = -1; s <= 1; s += 2) { put(k.d[M_WOODDARK], slab({.08f, .28f, L}, .015f, 2, anyOff(r)), translate({s * .8f, 1.42f, 0}) * rotX(a), tone(r)); put(k.d[M_WOODDARK], slab({.07f, .07f, L}, .02f, 2, anyOff(r)), translate({s * .84f, 2.55f, 0}) * rotX(a), tone(r));
        for (int i = 0; i < 6; i++) { float z = -1.8f + i * .72f; put(k.d[M_WOODDARK], slab({.06f, 1.02f, .06f}, .01f, 1, anyOff(r)), translate({s * .84f, (z + 2) * .75f + .6f, z}), tone(r)); } }
    } break;
    case LK_FLATROOF: {
      box(k, M_CONCRETE, translate({0, WALLTOP + .13f, 0}), {4, .26f, 4}, seed); put(k.d[M_DARK], slab({3.7f, .02f, 3.7f}, .005f, 0), translate({0, .03f, 0}));
      for (int s = 0; s < 4; s++) if (!(open & (1 << s))) { mat4 R = rotY(s == 0 ? PI * .5f : s == 1 ? 0 : s == 2 ? -PI * .5f : PI); box(k, M_CONCRETE, R * translate({0, .17f, 1.92f}), {4, .34f, .16f}, seed + s); put(k.d[M_FRAME], slab({4.04f, .04f, .22f}, .008f, 0), R * translate({0, .36f, 1.92f})); }
    } break;
    case LK_HEARTH: {   // камин: кирпичный портал, труба, поленья
      box(k, M_BRICK, translate({-.62f, .6f, 0}), {.36f, 1.2f, .8f}, seed); box(k, M_BRICK, translate({.62f, .6f, 0}), {.36f, 1.2f, .8f}, seed + 1); box(k, M_BRICK, translate({0, 1.32f, 0}), {1.6f, .36f, .8f}, seed + 2); box(k, M_BRICK, translate({0, .6f, -.34f}), {.9f, 1.2f, .12f}, seed + 3);
      put(k.d[M_BRICK], slab({.95f, 1.3f, .6f}, .01f, 1), translate({0, 2.12f, -.08f})); put(k.d[M_WOODDARK], slab({1.9f, .11f, .98f}, .02f, 0), translate({0, 1.55f, .03f})); put(k.d[M_FLAG], slab({1.9f, .07f, 1.4f}, .015f, 0), translate({0, .035f, .25f}));
      for (int i = 0; i < 4; i++) cylinder(k, M_WOODDARK, translate({0, .14f + (i / 2) * .11f, -.05f + (i % 2) * .16f}) * rotY(.15f * (i - 1)) * rotZ(PI * .5f), .11f, .62f, seed + 10 + i);
      for (int s = -1; s <= 1; s += 2) put(k.d[M_FRAME], slab({.03f, .26f, .4f}, .006f, 1), translate({s * .3f, .16f, .05f})); put(k.d[M_FIRE], mg::ellipsoid({.24f, .03f, .15f}, 14, 6), translate({0, .1f, .02f}));
      put(k.d[M_COPPER], mg::lathe({{0, 0}, {.06f, 0}, {.07f, .1f}, {.03f, .16f}, {.045f, .2f}}, 14), translate({-.6f, 1.61f, .1f})); box(k, M_BLANKET, translate({.45f, 1.67f, .1f}), {.26f, .12f, .18f}, seed);
    } break;
    case LK_SHELF: {
      for (int s = -1; s <= 1; s += 2) box(k, M_WOODDARK, translate({s * .78f, 1.0f, 0}), {.06f, 2.0f, .38f}, seed + s); for (int i = 0; i < 5; i++) put(k.d[M_WOOD], slab({1.52f, .035f, .37f}, .006f, 0, anyOff(r)), translate({0, .06f + i * .47f, 0}), tone(r));
      put(k.d[M_WOODDARK], slab({1.52f, 1.95f, .02f}, .004f, 1), translate({0, 1.0f, -.17f}), {.6f, .6f, .6f});
      static const int cols[] = {M_BLANKET, M_TERRA, M_CLOTH, M_DARK, M_WOOD, M_HULL};
      for (int i = 0; i < 4; i++) for (float x = -.7f; x < .62f;) { float y = .08f + i * .47f; if (r.chance(.16f)) { put(k.d[r.chance(.5f) ? M_COPPER : M_STONE], mg::lathe({{0, 0}, {.06f, 0}, {.085f, .08f}, {.05f, .17f}, {.06f, .2f}}, 14), translate({x + .1f, y, 0})); x += .24f; continue; }
          float w = r.range(.03f, .065f), h = r.range(.2f, .34f); put(k.d[cols[r.irange(0, 5)]], slab({w, h, .22f}, .006f, 1), translate({x + w * .5f, y + h * .5f, -.02f}) * rotZ(r.chance(.12f) ? .12f : 0), tone(r, .5f)); x += w + .004f; }
    } break;
    case LK_CHANDELIER: {
      put(k.d[M_FRAME], mg::tube({{0, 2.74f, 0}, {0, 2.1f, 0}}, {.012f, .012f}, 6), mat4()); put(k.d[M_FRAME], mg::lathe({{.46f, 2.02f}, {.5f, 2.02f}, {.5f, 2.08f}, {.46f, 2.08f}}, 30), mat4());
      for (int i = 0; i < 6; i++) { float a = i * TAU / 6; vec3 p{std::cos(a) * .48f, 2.08f, std::sin(a) * .48f}; put(k.d[M_FRAME], mg::tube({{0, 2.45f, 0}, p}, {.008f, .008f}, 5), mat4()); put(k.d[M_COPPER], mg::lathe({{0, 0}, {.05f, 0}, {.055f, .025f}}, 12), translate(p)); put(k.d[M_CLOTH], mg::lathe({{.02f, 0}, {.02f, .11f}, {0, .115f}}, 8), translate(p)); put(k.d[M_LAMP], mg::ellipsoid({.014f, .035f, .014f}, 8, 6), translate(p + vec3(0, .15f, 0))); }
    } break;
    case LK_CHAIR: {
      for (int x = -1; x <= 1; x += 2) for (int z = -1; z <= 1; z += 2) put(k.d[M_WOODDARK], slab({.05f, z < 0 ? .98f : .44f, .05f}, .01f, 1, anyOff(r)), translate({x * .2f, z < 0 ? .49f : .22f, z * .2f}), tone(r));
      planked(k, M_WOOD, translate({0, .46f, 0}), {.48f, .035f, .47f}, 1, 2, 0, r); for (int i = 0; i < 3; i++) put(k.d[M_WOOD], slab({.36f, .07f, .025f}, .008f, 0, anyOff(r)), translate({0, .62f + i * .14f, -.2f}), tone(r)); box(k, M_BLANKET, translate({0, .5f, .01f}), {.42f, .06f, .4f}, seed);
    } break;
    case LK_CHEST: {
      box(k, M_WOOD, translate({0, .24f, 0}), {1.1f, .48f, .6f}, seed); MeshData lid = mg::tube({{-.55f, 0, 0}, {.55f, 0, 0}}, {.3f, .3f}, 18); for (Vertex& v : lid.v) { v.py = std::max(0.f, v.py) * .7f; v.u *= .5f; v.v *= .5f; } put(k.d[M_WOOD], lid, translate({0, .48f, 0}), {.8f, .8f, .8f});
      for (float x : {-.4f, 0.f, .4f}) { MeshData b = mg::tube({{x - .035f, 0, 0}, {x + .035f, 0, 0}}, {.312f, .312f}, 18); for (Vertex& v : b.v) v.py = std::max(0.f, v.py) * .71f; put(k.d[M_FRAME], b, translate({0, .48f, 0})); put(k.d[M_FRAME], slab({.07f, .48f, .625f}, .006f, 1), translate({x, .24f, 0})); } put(k.d[M_COPPER], slab({.12f, .15f, .04f}, .01f, 1), translate({0, .45f, .32f}));
    } break;
    case LK_LANTERN: {   // настенный фонарь
      put(k.d[M_FRAME], slab({.12f, .3f, .03f}, .01f, 1), translate({0, 1.75f, -.14f})); put(k.d[M_FRAME], mg::tube({{0, 1.85f, -.14f}, {0, 2.0f, -.3f}, {0, 1.95f, -.42f}}, {.014f, .014f, .012f}, 8), mat4());
      put(k.d[M_LAMP], mg::lathe({{0, 1.6f}, {.05f, 1.6f}, {.06f, 1.8f}, {0, 1.82f}}, 10), translate({0, 0, -.42f})); put(k.d[M_FRAME], mg::lathe({{.13f, 1.84f}, {.12f, 1.87f}, {.02f, 1.95f}}, 6), translate({0, 0, -.42f})); put(k.d[M_FRAME], mg::lathe({{0, 1.55f}, {.1f, 1.55f}, {.1f, 1.585f}, {0, 1.585f}}, 6), translate({0, 0, -.42f}));
      for (int i = 0; i < 6; i++) { float a = i * TAU / 6; put(k.d[M_FRAME], slab({.012f, .27f, .012f}, .002f, 1), translate({std::cos(a) * .095f, 1.71f, -.42f + std::sin(a) * .095f})); }
    } break;
    case LK_STREETLAMP: {
      put(k.d[M_FRAME], mg::lathe({{0, 0}, {.2f, 0}, {.2f, .06f}, {.1f, .16f}, {.075f, .5f}, {.05f, .54f}, {.045f, 2.7f}, {.07f, 2.72f}, {.07f, 2.78f}, {0, 2.78f}}, 14), mat4()); put(k.d[M_LAMP], mg::lathe({{0, 2.8f}, {.1f, 2.8f}, {.15f, 3.12f}, {0, 3.14f}}, 12), mat4()); put(k.d[M_FRAME], mg::lathe({{.26f, 3.14f}, {.24f, 3.18f}, {.06f, 3.34f}, {.02f, 3.46f}, {0, 3.46f}}, 6), mat4());
      for (int i = 0; i < 6; i++) { float a = i * TAU / 6; put(k.d[M_FRAME], mg::tube({{std::cos(a) * .1f, 2.78f, std::sin(a) * .1f}, {std::cos(a) * .19f, 3.15f, std::sin(a) * .19f}}, {.009f, .009f}, 5), mat4()); }
    } break;
    case LK_POTPLANT: {
      put(k.d[M_TERRA], mg::lathe({{0, 0}, {.17f, 0}, {.25f, .36f}, {.28f, .37f}, {.28f, .44f}, {.23f, .44f}, {.21f, .38f}, {0, .38f}}, 24), mat4()); put(k.d[M_SOIL], mg::ellipsoid({.21f, .03f, .21f}, 14, 6), translate({0, .38f, 0}));
      for (int i = 0; i < 13; i++) { float a = i * 2.4f, l = r.range(.5f, .95f); vec3 d{std::cos(a), 0, std::sin(a)}; vec3 p0{0, .38f, 0}, p1 = d * (l * .25f) + vec3(0, .38f + l * .75f, 0), p2 = d * (l * .62f) + vec3(0, .38f + l * .7f, 0); MeshData m; vec3 s{-d.z, 0, d.x};
        for (int j = 0; j <= 6; j++) { float u = j / 6.f; vec3 c = lerp(lerp(p0, p1, u), lerp(p1, p2, u), u); float w = .075f * std::sin(PI * std::pow(u, .7f)) + .004f; for (int e = -1; e <= 1; e++) { Vertex v; vec3 q = c + s * (e * w) + vec3(0, std::abs(e) * w * .3f, 0); v.px = q.x; v.py = q.y; v.pz = q.z; v.ny = 1; m.v.push_back(v); } }
        for (uint32_t j = 0; j < 6; j++) for (uint32_t e = 0; e < 2; e++) { uint32_t b = j * 3 + e; m.i.insert(m.i.end(), {b, b + 1, b + 4, b, b + 4, b + 3}); } mg::computeNormals(m); for (Vertex& v : m.v) if (v.ny < 0) { v.nx = -v.nx; v.ny = -v.ny; v.nz = -v.nz; } float c = r.range(.6f, 1.f); put(k.d[M_LEAF], m, mat4(), {c * .85f, c, c * .8f}); }
    } break;
    case LK_CRATES: { box(k, M_WOOD, translate({-.35f, .36f, 0}), {.72f, .72f, .72f}, seed); box(k, M_WOOD, translate({.42f, .29f, .1f}) * rotY(.25f), {.58f, .58f, .58f}, seed + 1); box(k, M_WOOD, translate({-.28f, .98f, .02f}) * rotY(-.18f), {.5f, .5f, .5f}, seed + 2); cylinder(k, M_WOOD, translate({.45f, .42f, -.65f}), .58f, .84f, seed + 3); } break;
    default: break;
  }
}

void leaf(Kit& k, bool steel, vec3 s) {
  Rng r(77); mat4 C = translate({s.x * .5f, s.y * .5f, 0});
  if (steel) { plated(k, M_HULL, C, s, 2, r); box(k, M_ACCENT, C * translate({0, .1f, 0}), {s.x * .7f, .12f, s.z + .01f}, 3); box(k, M_GLASS, C * translate({0, .55f, 0}), {.4f, .3f, s.z + .02f}, 1); }
  else { planked(k, M_WOOD, C, s, 2, 1, 0, r); for (float y : {.3f, 1.8f}) for (int f = -1; f <= 1; f += 2) { put(k.d[M_WOODDARK], slab({s.x - .06f, .14f, .03f}, .008f, 0, anyOff(r)), translate({s.x * .5f, y, f * (s.z * .5f + .012f)})); put(k.d[M_FRAME], slab({s.x * .72f, .045f, .012f}, .004f, 0), translate({s.x * .36f, y, f * (s.z * .5f + .032f)})); }
    for (int f = -1; f <= 1; f += 2) put(k.d[M_WOODDARK], slab({1.62f, .12f, .028f}, .008f, 0, anyOff(r)), translate({s.x * .5f, 1.05f, f * (s.z * .5f + .012f)}) * rotZ(.98f)); }
  for (int f = -1; f <= 1; f += 2) { vec3 h{s.x - .12f, 1.05f, f * (s.z * .5f + .03f)}; put(k.d[M_FRAME], mg::lathe({{0, 0}, {.045f, 0}, {.04f, .012f}, {0, .014f}}, 14), translate(h - vec3(0, 0, f * .012f)) * rotX(f * PI * .5f)); put(k.d[M_FRAME], mg::tube({h, h + vec3(0, 0, f * .05f), h + vec3(-.12f, 0, f * .055f)}, {.013f, .013f, .011f}, 8), mat4()); }
}
void blade(MeshData& d, float len) {   // профиль крыла, сужается и закручен
  MeshData m; const int n = 10, s = 10; for (int i = 0; i <= n; i++) { float u = (float)i / n, c = len * (.02f + .15f * std::sin(PI * std::min(1.f, .22f + u * .72f)) * (1.05f - u * .6f)), tw = .75f * (1 - u) + .08f, x = len * (.05f + .95f * u); for (int j = 0; j <= s; j++) { float a = TAU * j / s, y = std::cos(a) * c * .5f, z = std::sin(a) * c * .09f * (1.3f - .5f * std::cos(a)); Vertex v; v.px = x; v.py = y * std::cos(tw) - z * std::sin(tw); v.pz = y * std::sin(tw) + z * std::cos(tw); v.u = x; v.v = y; m.v.push_back(v); } }
  for (uint32_t i = 0; i < n; i++) for (uint32_t j = 0; j < s; j++) { uint32_t a = i * (s + 1) + j, b = a + s + 1; m.i.insert(m.i.end(), {a, b, b + 1, a, b + 1, a + 1}); }
  mg::computeNormals(m); // нормали наружу
  for (size_t i = 0; i < m.v.size(); i++) { size_t row = i / (s + 1); vec3 c(0); for (size_t j = 0; j < s; j++) { const Vertex& q = m.v[row * (s + 1) + j]; c += vec3(q.px, q.py, q.pz) * (1.f / s); } Vertex& v = m.v[i]; if (dot(vec3(v.nx, v.ny, v.nz), vec3(v.px, v.py, v.pz) - c) < 0) { v.nx = -v.nx; v.ny = -v.ny; v.nz = -v.nz; } }
  put(d, m, mat4());
}

mat4 side(int s) { return rotY(s == 0 ? PI * .5f : s == 1 ? 0 : s == 2 ? -PI * .5f : PI); }
void sprout(MeshData& d) {
  Rng r(9); leaves(d, translate({0, .16f, 0}), {.13f, .2f, .13f}, 34, .13f, r); tuft(d, translate({0, .12f, 0}), .1f, .24f, 7, r);
}
static void bar(Kit& k, int mat, const mat4& M, vec3 at, vec3 s, Rng& r) { int L = s.x > s.y ? (s.x > s.z ? 0 : 2) : (s.y > s.z ? 1 : 2); put(k.d[mat], slab(s, .016f, L, anyOff(r)), M * translate(at), mat == M_WOOD || mat == M_WOODDARK ? tone(r) : vec3(1)); }
static void pipe(Kit& k, int mat, const mat4& M, std::vector<vec3> p, float rad, int sides = 12) { std::vector<float> w(p.size(), rad); put(k.d[mat], mg::tube(p, w, sides), M); }

void module(Kit& k, int type, int rot, int mask, uint32_t seed) {
  Rng r(seed * 6151u + (uint32_t)type * 97 + 3); const float h = 2, F = 3; mat4 I;
  auto steelFloor = [&] {
    put(k.d[M_METAL], slab({3.96f, .1f, 3.96f}, .012f, 0, anyOff(r)), translate({0, -.05f, 0}));
    for (int s = 0; s < 4; s++) { mat4 R = side(s); bar(k, M_FRAME, R, {0, -.17f, h - .07f}, {4, .28f, .05f}, r); bar(k, M_FRAME, R, {0, -.045f, h - .06f}, {4, .1f, .13f}, r); bar(k, M_FRAME, R, {0, -.29f, h - .08f}, {4, .03f, .16f}, r); if (fine) for (int i = 0; i < 9; i++) put(k.d[M_METAL], rivet(), R * translate({-1.8f + i * .45f, -.17f, h - .045f}) * rotX(PI * .5f)); }
    for (int i = -1; i <= 1; i++) bar(k, M_FRAME, I, {i * 1.2f, -.17f, 0}, {.08f, .2f, 3.8f}, r);
  };
  switch (type) {
    case MD_FOUNDATION: steelFloor(); break;
    case MD_ROOM: {
      steelFloor();
      if (!(mask & 16)) {
        box(k, M_HULL, translate({0, F - .1f, 0}), {4, .2f, 4}, seed); box(k, M_METAL, translate({.7f, F + .2f, -.6f}), {1.1f, .42f, .9f}, seed + 1);
        put(k.d[M_DARK], mg::lathe({{0, 0}, {.34f, 0}, {.36f, .05f}, {.3f, .07f}, {.28f, .02f}, {0, .02f}}, 24), translate({.7f, F + .41f, -.6f})); for (int i = 0; i < 4; i++) bar(k, M_FRAME, translate({.7f, F + .46f, -.6f}) * rotY(i * PI / 4), {0, 0, 0}, {.68f, .012f, .02f}, r);
        pipe(k, M_COPPER, I, {{-1.5f, F, 1.2f}, {-1.5f, F + .22f, 1.2f}, {-1.5f, F + .24f, .9f}, {-1.5f, F + .24f, -1.3f}, {-1.5f, F, -1.4f}}, .04f);
        pipe(k, M_FRAME, I, {{-.7f, F, 1.5f}, {-.7f, F + 1.5f, 1.5f}}, .02f, 6); put(k.d[M_FRAME], mg::lathe({{.02f, 0}, {.16f, .05f}, {.25f, .14f}, {.24f, .14f}, {0, .06f}}, 18), translate({-.7f, F + 1.05f, 1.5f}) * rotX(-.9f));
      }
      for (int s = 0; s < 4; s++) {
        if (mask & (1 << s)) continue; mat4 R = side(s); uint32_t q = seed + 11 * s;
        if (s == rot) {
          for (int e = -1; e <= 1; e += 2) { box(k, M_HULL, R * translate({e * 1.42f, 1.5f, h - .09f}), {1.16f, 3, .17f}, q + e); bar(k, M_ACCENT, R, {e * .89f, 1.13f, h - .06f}, {.11f, 2.27f, .27f}, r); bar(k, M_FRAME, R, {e * 1.25f, 1.25f, h + .015f}, {.03f, .5f, .05f}, r); }
          box(k, M_HULL, R * translate({0, 2.64f, h - .09f}), {1.7f, .72f, .17f}, q); bar(k, M_ACCENT, R, {0, 2.31f, h - .06f}, {1.9f, .11f, .27f}, r); put(k.d[M_LAMP], slab({.7f, .06f, .04f}, .01f, 0), R * translate({0, 2.52f, h + .02f})); bar(k, M_FRAME, R, {0, .015f, h}, {1.7f, .04f, .4f}, r);
          put(k.d[M_LAMP], slab({.09f, .14f, .02f}, .006f, 1), R * translate({1.12f, 1.3f, h + .005f}));
        } else {
          box(k, M_HULL, R * translate({0, .46f, h - .09f}), {4, .92f, .17f}, q); box(k, M_HULL, R * translate({0, 2.57f, h - .09f}), {4, .86f, .17f}, q + 1);
          for (int e = -1; e <= 1; e += 2) box(k, M_HULL, R * translate({e * 1.75f, 1.53f, h - .09f}), {.5f, 1.22f, .17f}, q + 2 + e);
          box(k, M_GLASS, R * translate({0, 1.53f, h - .09f}), {3, 1.2f, .02f}, q); bar(k, M_FRAME, R, {0, .94f, h - .04f}, {3.16f, .07f, .24f}, r); bar(k, M_FRAME, R, {0, 2.12f, h - .04f}, {3.16f, .07f, .24f}, r); put(k.d[M_ACCENT], slab({3.5f, .05f, .02f}, .006f, 0), R * translate({0, .78f, h + .002f}));
          for (int e = -1; e <= 1; e += 2) bar(k, M_FRAME, R, {e * 1.53f, 1.53f, h - .04f}, {.07f, 1.2f, .24f}, r);
          if ((s + seed) & 1) { pipe(k, M_FRAME, R, {{1.6f, .1f, h - .24f}, {1.6f, .7f, h - .24f}, {1.45f, .8f, h - .24f}, {-1.6f, .8f, h - .24f}}, .025f, 8); bar(k, M_METAL, R, {-.9f, .42f, h - .28f}, {1.2f, .5f, .2f}, r); put(k.d[M_LAMP], slab({.05f, .03f, .01f}, .003f, 0), R * translate({-.45f, .58f, h - .385f})); }
        }
      }
      for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) bar(k, M_FRAME, I, {i * (h - .06f), 1.5f, j * (h - .06f)}, {.17f, 3.02f, .17f}, r);
      for (int i = -1; i <= 1; i += 2) { bar(k, M_FRAME, I, {i * .75f, F - .23f, 0}, {.3f, .05f, 2.6f}, r); put(k.d[M_LAMP], slab({.18f, .03f, 2.45f}, .01f, 2), translate({i * .75f, F - .26f, 0})); }
    } break;
    case MD_HUT: {
      box(k, M_WOOD, translate({0, -.06f, 0}), {3.96f, .12f, 3.96f}, seed);
      for (int s = 0; s < 4; s++) { bar(k, M_WOODDARK, side(s), {0, -.17f, h - .1f}, {4, .24f, .2f}, r); }
      for (int s = 0; s < 4; s++) {
        if (mask & (1 << s)) continue; mat4 R = side(s); uint32_t q = seed + 13 * s;
        if (s == rot) {
          for (int e = -1; e <= 1; e += 2) { box(k, M_WOOD, R * translate({e * 1.42f, 1.42f, h - .1f}), {1.16f, 2.84f, .1f}, q + e); bar(k, M_WOODDARK, R, {e * .9f, 1.15f, h - .08f}, {.14f, 2.3f, .26f}, r); }
          box(k, M_WOOD, R * translate({0, 2.6f, h - .1f}), {1.7f, .5f, .1f}, q); bar(k, M_WOODDARK, R, {0, 2.35f, h - .08f}, {2.1f, .15f, .3f}, r); put(k.d[M_STONE], stone({1.5f, .16f, .6f}, r), R * translate({0, -.1f, h + .32f}));
        } else {
          box(k, M_WOOD, R * translate({0, .48f, h - .1f}), {3.8f, .96f, .1f}, q); box(k, M_WOOD, R * translate({0, 2.48f, h - .1f}), {3.8f, .72f, .1f}, q + 1); for (int e = -1; e <= 1; e += 2) box(k, M_WOOD, R * translate({e * 1.32f, 1.54f, h - .1f}), {1.18f, 1.18f, .1f}, q + 3 + e);
          box(k, M_GLASS, R * translate({0, 1.54f, h - .1f}), {1.46f, 1.16f, .02f}, q); bar(k, M_WOODDARK, R, {0, .94f, h - .05f}, {1.8f, .08f, .34f}, r); bar(k, M_WOODDARK, R, {0, 2.15f, h - .07f}, {1.8f, .11f, .22f}, r);
          for (int e = -1; e <= 1; e += 2) { bar(k, M_WOODDARK, R, {e * .77f, 1.54f, h - .07f}, {.1f, 1.2f, .2f}, r); box(k, M_WOOD, R * translate({e * 1.12f, 1.54f, h - .02f}), {.56f, 1.16f, .035f}, q + 9 + e); }   // ставни
        }
        bar(k, M_WOODDARK, R, {0, 2.78f, h - .1f}, {4, .18f, .2f}, r);
      }
      for (int i = -1; i <= 1; i += 2) for (int j = -1; j <= 1; j += 2) bar(k, M_WOODDARK, I, {i * (h - .1f), 1.4f, j * (h - .1f)}, {.2f, 2.8f, .2f}, r);
      if (!(mask & 16)) { Kit t; gableRoof(t, RF_THATCH, (mask & 8 ? 1 : 0) | (mask & 2 ? 2 : 0), r); for (int m = 0; m < M_COUNT; m++) if (!t.d[m].v.empty()) put(k.d[m], t.d[m], translate({0, F, 0})); }
      for (int e = -1; e <= 1; e += 2) bar(k, M_WOODDARK, side(rot), {e * .55f, 2.52f, h + .02f}, {.02f, .02f, .02f}, r);
    } break;
    case MD_WALL: {
      mat4 R = side(rot);
      for (int i = -1; i <= 1; i++) { bar(k, M_FRAME, R, {i * 1.92f, 1.15f, h - .12f}, {.13f, 2.3f, .16f}, r); if (i < 1) { box(k, M_HULL, R * translate({-.96f + (i + 1) * 1.92f, 1.0f, h - .12f}), {1.78f, 1.8f, .09f}, seed + i); pipe(k, M_METAL, R, {{-1.86f + (i + 1) * 1.92f, 2.0f, h - .12f}, {-.06f + (i + 1) * 1.92f, 2.0f, h - .12f}}, .03f, 8); } }
      for (int i = 0; i < 13; i++) put(k.d[M_METAL], mg::lathe({{.03f, 0}, {.025f, .16f}, {.002f, .34f}}, 6), R * translate({-1.8f + i * .3f, 2.0f, h - .12f}));
    } break;
    case MD_FENCE: {
      mat4 R = side(rot);
      for (int i = 0; i < 15; i++) {
        float x = -1.87f + i * .267f, H = r.range(2.05f, 2.4f), w = r.range(.12f, .142f); std::vector<vec3> p; std::vector<float> q; float a = r.range(-.02f, .02f), b = r.range(-.03f, .03f);
        for (int j = 0; j <= 6; j++) { float u = j / 6.f; p.push_back({x + a * u + std::sin(u * 5 + i) * .008f, -.35f + (H + .1f) * u, h - .14f + b * u}); q.push_back(w * (1.04f - .1f * u) * (j == 6 ? .82f : 1)); }
        vec3 t = p.back(); p.push_back(t + vec3(a * .1f, .26f, 0)); q.push_back(.012f); MeshData m = mg::tube(p, q, 11); for (Vertex& v : m.v) { v.u = v.u * .35f + i * .31f; v.v = v.v * .5f + i * .47f; } put(k.d[M_WOOD], m, R, tone(r, .6f));
      }
      for (float y : {.62f, 1.62f}) { MeshData m = mg::tube({{-2, y, h - .32f}, {0, y + .03f, h - .33f}, {2, y, h - .32f}}, {.07f, .075f, .07f}, 10); for (Vertex& v : m.v) { v.u *= .3f; v.v *= .5f; } put(k.d[M_WOODDARK], m, R);
        for (int i = 0; i < 5; i++) for (int j = 0; j < 3; j++) put(k.d[M_CLOTH], mg::lathe({{.085f, -.012f}, {.1f, 0}, {.085f, .012f}}, 12), R * translate({-1.6f + i * .8f + j * .025f, y, h - .325f}) * rotZ(PI * .5f)); }
    } break;
    case MD_SPIKES: {
      mat4 R = side(rot);
      for (int i = 0; i < 13; i++) { bool lowr = i & 1; float x = -1.85f + i * .308f, H = lowr ? 1.15f : 1.6f; MeshData m = mg::tube({{0, -.3f, 0}, {.01f, H * .5f, 0}, {0, H * .8f, 0}, {0, H, 0}}, {.075f, .07f, .062f, .006f}, 9); for (Vertex& v : m.v) { v.u *= .3f; v.v = v.v * .5f + i * .4f; } put(k.d[M_WOOD], m, R * translate({x, 0, h - .3f}) * rotX((lowr ? .95f : .6f) + r.range(-.06f, .06f)) * rotZ(r.range(-.06f, .06f)), tone(r, .65f));
        if (!lowr) put(k.d[M_BONE], mg::lathe({{.03f, 0}, {.026f, .08f}, {.002f, .26f}}, 7), R * translate({x, 0, h - .3f}) * rotX(.6f) * translate({0, H - .12f, 0})); }
      for (int e = -1; e <= 1; e += 2) cylinder(k, M_WOODDARK, R * translate({e * 1.0f, .42f, h - .12f}) * rotZ(PI * .5f), .15f, 2.0f, seed + e);
      for (int i = 0; i < 4; i++) cylinder(k, M_WOODDARK, R * translate({-1.7f + i * 1.13f, .2f, h - .14f}), .13f, .7f, seed + 5 + i);
    } break;
    case MD_WELL: {
      cylinder(k, M_STONE, translate({0, .42f, 0}), 1.6f, .84f, seed); put(k.d[M_WATER], mg::lathe({{.58f, 0}, {.58f, .012f}, {0, .012f}}, 24), translate({0, .835f, 0}));
      for (int i = 0; i < 12; i++) { float a = i * TAU / 12; put(k.d[M_STONE], stone({.28f, .1f, .4f}, r), rotY(a) * translate({.69f, .89f, 0}), tone(r, .7f)); }
      for (int s = -1; s <= 1; s += 2) { bar(k, M_WOODDARK, I, {s * .78f, 1.1f, 0}, {.13f, 2.2f, .13f}, r); box(k, M_WOOD, translate({0, 2.2f, s * .32f}) * rotX(s * .62f), {1.95f, .05f, .82f}, seed + s); }
      bar(k, M_WOODDARK, I, {0, 2.42f, 0}, {1.98f, .1f, .12f}, r); cylinder(k, M_WOOD, translate({0, 1.62f, 0}) * rotZ(PI * .5f), .2f, 1.4f, seed);
      for (int i = 0; i < 7; i++) put(k.d[M_CLOTH], mg::lathe({{.1f, -.016f}, {.125f, 0}, {.1f, .016f}}, 14), translate({-.12f + i * .036f, 1.62f, 0}) * rotZ(PI * .5f)); pipe(k, M_CLOTH, I, {{.02f, 1.62f, .11f}, {.02f, 1.24f, .11f}}, .012f, 6);
      pipe(k, M_FRAME, I, {{.84f, 1.62f, 0}, {.96f, 1.62f, 0}, {.96f, 1.38f, 0}, {1.1f, 1.38f, 0}}, .016f, 8); cylinder(k, M_WOOD, translate({.02f, 1.05f, .11f}), .24f, .26f, seed + 4); put(k.d[M_FRAME], mg::lathe({{.12f, 0}, {.128f, .01f}, {.12f, .02f}}, 14), translate({.02f, 1.1f, .11f}));
    } break;
    case MD_TOTEM: {
      MeshData m = mg::lathe({{.17f, 0}, {.16f, .4f}, {.12f, .44f}, {.12f, .5f}, {.16f, .56f}, {.15f, 1.1f}, {.11f, 1.14f}, {.11f, 1.2f}, {.15f, 1.27f}, {.13f, 1.8f}, {.1f, 1.84f}, {.12f, 1.9f}, {.1f, 2.4f}, {0, 2.42f}}, 14); for (Vertex& v : m.v) { v.u *= .35f; v.v = v.py; } put(k.d[M_WOODDARK], m, I);
      for (int i = 0; i < 7; i++) put(k.d[M_STONE], stone({.24f, .2f, .3f}, r), rotY(i * TAU / 7) * translate({.27f, .06f, 0}), tone(r, .7f));
      for (int i = 0; i < 3; i++) for (int s = -1; s <= 1; s += 2) { float y = .85f + i * .5f; put(k.d[M_BONE], mg::tube({{0, y, 0}, {s * .25f, y + .03f, .06f}, {s * .42f, y + .18f, .08f}, {s * .46f, y + .36f, .02f}}, {.035f, .034f, .026f, .005f}, 8), I); for (int j = 0; j < 4; j++) put(k.d[M_CLOTH], mg::lathe({{.16f, -.012f}, {.175f, 0}, {.16f, .012f}}, 14), translate({0, y - .04f + j * .025f, 0})); }
      mat4 H = translate({0, 2.55f, .04f}); put(k.d[M_BONE], mg::ellipsoid({.17f, .17f, .2f}, 20, 14), H); put(k.d[M_BONE], mg::ellipsoid({.1f, .09f, .22f}, 16, 10), H * translate({0, -.09f, .19f}) * rotX(.18f)); for (int s = -1; s <= 1; s += 2) { put(k.d[M_DARK], mg::ellipsoid({.05f, .055f, .03f}, 12, 8), H * translate({s * .085f, .0f, .165f})); put(k.d[M_DARK], mg::ellipsoid({.014f, .03f, .012f}, 8, 6), H * translate({s * .028f, -.08f, .39f})); put(k.d[M_BONE], mg::tube({{s * .1f, .1f, 0}, {s * .34f, .22f, -.02f}, {s * .5f, .46f, .04f}, {s * .44f, .7f, .1f}}, {.045f, .038f, .024f, .004f}, 9), H); for (int i = 0; i < 4; i++) put(k.d[M_BONE], mg::lathe({{.012f, 0}, {.002f, -.045f}}, 5), H * translate({s * (.055f - i * .004f), -.16f, .2f + i * .045f})); }
      for (int i = 0; i < 5; i++) { float a = i * 1.3f + .4f; pipe(k, M_CLOTH, I, {{std::cos(a) * .12f, 1.84f, std::sin(a) * .12f}, {std::cos(a) * .2f, 1.55f, std::sin(a) * .2f}}, .006f, 4); put(k.d[M_BLANKET], mg::ellipsoid({.03f, .11f, .008f}, 8, 6), translate({std::cos(a) * .2f, 1.46f, std::sin(a) * .2f}) * rotY(-a + PI * .5f)); }
    } break;
    case MD_CAMPFIRE: {
      for (int i = 0; i < 11; i++) { float a = i * TAU / 11; put(k.d[M_STONE], stone({r.range(.2f, .28f), r.range(.16f, .24f), r.range(.24f, .32f)}, r), rotY(-a) * translate({.56f, .07f, 0}) * rotZ(r.range(-.2f, .2f)), tone(r, .6f)); }
      { MeshData m = mg::ellipsoid({.48f, .06f, .48f}, 22, 6); for (Vertex& v : m.v) { v.u = v.px; v.v = v.pz; } put(k.d[M_SOIL], m, I, {.35f, .34f, .34f}); }
      for (int i = 0; i < 6; i++) { float a = i * TAU / 6 + .2f; MeshData m = mg::tube({{0, -.02f, .44f}, {.01f, .2f, .2f}, {0, .44f, -.02f}}, {.055f, .05f, .03f}, 9); for (Vertex& v : m.v) { v.u *= .3f; v.v = v.v * .6f + i * .3f; } put(k.d[M_WOODDARK], m, rotY(a), vec3(r.range(.35f, .9f))); }
      for (int i = 0; i < 9; i++) { float a = r.range(0, TAU), q = r.range(0, .26f); put(k.d[M_FIRE], stone({.07f, .05f, .06f}, r), translate({std::cos(a) * q, .07f, std::sin(a) * q}) * rotY(a), vec3(.35f)); }
      for (int s = -1; s <= 1; s += 2) { MeshData m = mg::tube({{s * .78f, -.2f, 0}, {s * .76f, .5f, 0}, {s * .78f, 1.02f, 0}}, {.035f, .03f, .026f}, 8); put(k.d[M_WOOD], m, I); pipe(k, M_WOOD, I, {{s * .77f, .9f, 0}, {s * .86f, 1.08f, 0}}, .02f, 7); } pipe(k, M_WOODDARK, I, {{-.95f, 1.0f, 0}, {0, .985f, 0}, {.95f, 1.0f, 0}}, .022f, 8);
      pipe(k, M_FRAME, I, {{0, .98f, 0}, {0, .82f, 0}}, .006f, 5); put(k.d[M_FRAME], mg::lathe({{0, .52f}, {.1f, .53f}, {.15f, .6f}, {.14f, .72f}, {.155f, .73f}, {.13f, .73f}, {.12f, .62f}, {0, .56f}}, 18), I); pipe(k, M_FRAME, I, {{-.14f, .72f, 0}, {-.09f, .81f, 0}, {0, .84f, 0}, {.09f, .81f, 0}, {.14f, .72f, 0}}, .007f, 5);
    } break;
    case MD_BED: {
      for (int s = -1; s <= 1; s += 2) { cylinder(k, M_WOODDARK, translate({s * .58f, .2f, 0}) * rotX(PI * .5f), .13f, 2.3f, seed + s); cylinder(k, M_WOODDARK, translate({0, .2f, s * 1.08f}) * rotZ(PI * .5f), .12f, 1.3f, seed + s + 4); for (int j = -1; j <= 1; j += 2) cylinder(k, M_WOODDARK, translate({s * .58f, .16f, j * 1.08f}), .14f, .42f, seed + s * j + 9); }
      for (int i = 0; i < 9; i++) bar(k, M_WOOD, I, {0, .22f, -.95f + i * .238f}, {1.12f, .035f, .13f}, r);
      box(k, M_STRAW, translate({0, .32f, 0}), {1.08f, .18f, 2.1f}, seed); put(k.d[M_CLOTH], soft({1.06f, .1f, 2.04f}, r), translate({0, .4f, 0})); put(k.d[M_CLOTH], soft({.78f, .17f, .42f}, r), translate({0, .5f, -.76f}) * rotY(.05f)); put(k.d[M_BLANKET], soft({1.16f, .11f, 1.3f}, r), translate({.01f, .45f, .4f}) * rotY(.02f)); put(k.d[M_BLANKET], soft({1.18f, .09f, .24f}, r), translate({.01f, .52f, -.2f}), {.7f, .7f, .7f});
    } break;
    case MD_PLOT: {
      box(k, M_SOIL, translate({0, .09f, 0}), {2.64f, .18f, 2.04f}, seed);
      for (int s = -1; s <= 1; s += 2) { for (int j = 0; j < 2; j++) { bar(k, M_WOOD, I, {0, .02f + j * .15f, s * 1.06f}, {2.86f, .145f, .05f}, r); bar(k, M_WOOD, I, {s * 1.38f, .02f + j * .15f, 0}, {.05f, .145f, 2.1f}, r); } for (int j = -1; j <= 1; j++) bar(k, M_WOODDARK, I, {j * 1.36f, .1f, s * 1.11f}, {.09f, .5f, .07f}, r); }
    } break;
    case MD_SOLAR: {
      cylinder(k, M_FRAME, translate({0, .62f, 0}), .17f, 1.24f, seed); mat4 P = translate({0, 1.35f, 0}) * rotX(-.45f); box(k, M_SOLAR, P * translate({0, .02f, 0}), {3.3f, .06f, 2.2f}, seed);
      for (int s = -1; s <= 1; s += 2) bar(k, M_METAL, P, {s * .8f, -.06f, 0}, {.08f, .08f, 2.0f}, r); bar(k, M_FRAME, P, {0, -.1f, 0}, {2.0f, .09f, .12f}, r); pipe(k, M_COPPER, I, {{.5f, 1.25f, 0}, {.25f, .95f, 0}, {.12f, .5f, 0}, {.12f, .02f, 0}}, .014f, 6); box(k, M_HULL, translate({0, .55f, .16f}), {.3f, .42f, .16f}, seed);
    } break;
    case MD_O2GEN: {
      cylinder(k, M_HULL, translate({-.3f, .74f, 0}), .92f, 1.16f, seed); put(k.d[M_METAL], slab({1.6f, .12f, 1.14f}, .02f, 0), translate({0, .06f, 0})); box(k, M_HULL, translate({.48f, .62f, 0}), {.52f, 1.0f, .72f}, seed + 1); put(k.d[M_ACCENT], mg::lathe({{.465f, -.05f}, {.475f, -.045f}, {.475f, .045f}, {.465f, .05f}}, 36), translate({-.3f, .9f, 0}));
      pipe(k, M_COPPER, I, {{-.3f, 1.34f, 0}, {-.3f, 1.5f, 0}, {-.2f, 1.58f, 0}, {.4f, 1.58f, 0}, {.5f, 1.48f, 0}, {.5f, 1.1f, 0}}, .038f); put(k.d[M_METAL], mg::lathe({{.05f, 0}, {.05f, .05f}, {.13f, .05f}, {.13f, .08f}, {0, .08f}}, 16), translate({.12f, 1.58f, 0})); put(k.d[M_DARK], slab({.02f, .34f, .5f}, .006f, 1), translate({.745f, .8f, 0}));
    } break;
    case MD_WATER: {
      put(k.d[M_HULL], mg::lathe({{.12f, 0}, {.17f, .85f}, {.3f, 1.05f}, {.72f, 1.36f}, {.75f, 1.36f}, {.73f, 1.39f}, {.28f, 1.09f}, {.1f, .95f}, {0, .93f}}, 34), I); put(k.d[M_METAL], slab({1.0f, .14f, 1.0f}, .02f, 0), translate({0, .07f, 0})); for (int i = 0; i < 4; i++) pipe(k, M_FRAME, rotY(i * PI * .5f + PI * .25f), {{.5f, .1f, 0}, {.6f, 1.24f, 0}}, .022f, 8);
      for (int i = 0; i < 5; i++) put(k.d[M_COPPER], mg::lathe({{.17f + i * .002f, 0}, {.2f, .012f}, {.17f, .024f}}, 18), translate({0, .28f + i * .1f, 0})); pipe(k, M_COPPER, I, {{.16f, .3f, .1f}, {.5f, .3f, .32f}, {.8f, .32f, .5f}}, .025f, 8);
    } break;
    case MD_GARDEN: {
      for (int s = -1; s <= 1; s += 2) {
        put(k.d[M_SOIL], slab({2.5f, .1f, .38f}, .03f, 0), translate({0, .34f, s * .68f})); for (int q = -1; q <= 1; q += 2) box(k, M_WOOD, translate({0, .2f, s * .68f + q * .22f}), {2.6f, .4f, .05f}, seed + s + q); for (int q = -1; q <= 1; q += 2) bar(k, M_WOOD, I, {q * 1.28f, .2f, s * .68f}, {.05f, .4f, .46f}, r);
        box(k, M_GLASS, translate({0, 1.12f, s * .93f}), {2.6f, 1.38f, .02f}, seed); mat4 T = translate({0, 1.98f, s * .47f}) * rotX(s * .42f); box(k, M_GLASS, T, {2.7f, .02f, 1.06f}, seed); box(k, M_GLASS, translate({s * 1.3f, 1.12f, 0}), {.02f, 1.38f, 1.8f}, seed);
        for (int q = -1; q <= 1; q += 2) bar(k, M_FRAME, I, {q * 1.3f, .95f, s * .93f}, {.07f, 1.8f, .07f}, r);
      }
      bar(k, M_FRAME, I, {0, 2.2f, 0}, {2.7f, .07f, .08f}, r);
    } break;
    case MD_LIGHT: {
      put(k.d[M_FRAME], mg::lathe({{0, 0}, {.3f, 0}, {.3f, .07f}, {.12f, .12f}, {.09f, .4f}, {.06f, .46f}, {.05f, 2.85f}, {0, 2.86f}}, 16), I); for (int i = 0; i < 6; i++) put(k.d[M_METAL], slab({.04f, .04f, .04f}, .008f, 1), rotY(i * TAU / 6) * translate({.22f, .1f, 0})); bar(k, M_FRAME, I, {0, 2.84f, 0}, {1.2f, .08f, .08f}, r);
      for (int s = -1; s <= 1; s += 2) { mat4 H = translate({s * .42f, 3.02f, 0}) * rotX(.35f); put(k.d[M_METAL], slab({.48f, .32f, .2f}, .05f, 0), H); put(k.d[M_LAMP], slab({.4f, .24f, .02f}, .01f, 0), H * translate({0, 0, .105f})); for (int i = 0; i < 6; i++) put(k.d[M_FRAME], slab({.012f, .28f, .09f}, .003f, 1), H * translate({-.18f + i * .072f, 0, -.13f})); for (int q = -1; q <= 1; q += 2) bar(k, M_FRAME, H, {0, q * .165f, .13f}, {.5f, .015f, .1f}, r); }
      box(k, M_HULL, translate({0, 1.2f, .1f}), {.26f, .4f, .14f}, seed);
    } break;
    default: break;
  }
}

rnd::Material material(int mat) {
  using namespace assets; rnd::Material m;
  switch (mat) {
    case M_HULL: return pbr("b_paint", {.86f, .88f, .9f}, .62f, .25f, {.5f, .5f});
    case M_METAL: return pbr("metal_plate", {.75f, .78f, .84f}, .8f, .75f, {.8f, .8f});
    case M_FRAME: return pbr("b_paint", {.10f, .10f, .102f}, .85f, .35f, {.7f, .7f});
    case M_DARK: return pbr("b_paint", {.03f, .034f, .04f}, .85f, .4f, {.7f, .7f});
    case M_ACCENT: return pbr("b_paint", srgbToLin({1.f, .55f, .12f}) * 1.35f, .6f, .1f, {.6f, .6f});
    case M_COPPER: return pbr("b_paint", srgbToLin({.98f, .6f, .38f}) * 1.4f, .45f, .95f, {.6f, .6f});
    case M_WOOD: return pbr("b_wood", {1.75f, 1.18f, .74f}, 1, 0, {.75f, .75f});
    case M_WOODDARK: return pbr("b_wood", {.95f, .62f, .4f}, 1, 0, {.75f, .75f});
    case M_STONE: return pbr("rock", {1.05f, 1.35f, 1.6f}, 1, 0, {.33f, .33f});
    case M_BLOCK: return pbr("b_block", {1.05f, 1.03f, 1.f}, 1, 0, {.4f, .4f});
    case M_FLAG: return pbr("b_flag", {1.05f, 1.05f, 1.1f}, 1, 0, {.35f, .35f});
    case M_BRICK: return pbr("b_brick", {1.15f, 1.1f, 1.08f}, 1, 0, {.75f, .75f});
    case M_CONCRETE: return pbr("b_concrete", {1.25f, 1.25f, 1.3f}, 1, 0, {.4f, .4f});
    case M_PLASTER: return pbr("b_concrete", {2.35f, 2.35f, 2.4f}, 1, 0, {.27f, .27f});
    case M_DECK: return pbr("b_deck", {.62f, .8f, 1.15f}, 1.15f, 0, {.42f, .42f});
    case M_SHINGLE: return pbr("b_shingle"); case M_TILE: m = pbr("b_tile", {1.05f, 1.f, 1.f}); m.doubleSided = true; m.flags |= 128; return m;
    case M_THATCH: m = pbr("b_thatch", {2.1f, 1.62f, .95f}, 1, 0, {1.1f, 1.1f}); m.doubleSided = true; m.flags |= 128; return m;
    case M_SHEET: m = pbr("b_sheet", {1.6f, 1.65f, 1.7f}, .75f, .6f, {.6f, .6f}); m.doubleSided = true; m.flags |= 128; return m;
    case M_CLOTH: return pbr("b_burlap", {1.7f, 1.75f, 1.85f}, 1, 0, {1.6f, 1.6f});
    case M_BLANKET: return pbr("fabric", srgbToLin({.95f, .32f, .22f}) * 3.2f, 1, 0, {1.4f, 1.4f});
    case M_STRAW: m = pbr("b_thatch", {3.1f, 2.4f, 1.15f}, 1, 0, {1.4f, 1.4f}); m.doubleSided = true; m.flags |= 128; return m;
    case M_SOIL: return pbr("mud", {.75f, .68f, .62f}, 1, 0, {.7f, .7f});
    case M_TERRA: return pbr("b_concrete", srgbToLin({.95f, .5f, .32f}) * 2.4f, 1, 0, {.8f, .8f});
    case M_LEAF: m = flat(srgbToLin({.42f, .68f, .22f}), .55f); m.doubleSided = true; m.flags |= 64; return m;
    case M_BONE: return pbr("b_concrete", {2.5f, 2.2f, 1.7f}, .8f, 0, {.9f, .9f});
    case M_BERRY: return flat(srgbToLin({.88f, .10f, .22f}), .25f);
    case M_SOLAR: return flat({.022f, .045f, .16f}, .12f, .55f);
    case M_WATER: return flat({.012f, .05f, .07f}, .05f, 0);
    case M_LAMP: return flat({1.f, .9f, .7f}, .3f, 0, {9.f, 7.2f, 4.6f});
    case M_FIRE: return flat({1.f, .4f, .08f}, .5f, 0, {11.f, 3.4f, .5f});
    case M_GLASS: m.flags = 16; m.albedo = {.72f, .84f, .88f, .13f}; m.rough = .04f; m.doubleSided = true; return m;
    default: return flat({.5f, .5f, .5f});
  }
}
}
