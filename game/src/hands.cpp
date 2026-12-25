#include "hands.h"
#include "life.h"
#include <algorithm>
#include <cmath>

namespace {
struct Seg { vec3 a, b; float ra, rb; bool finger, tip; };

mat4 basis(vec3 o, vec3 x, vec3 y, vec3 z) {
  mat4 M; M.m[0] = x.x; M.m[1] = x.y; M.m[2] = x.z; M.m[4] = y.x; M.m[5] = y.y; M.m[6] = y.z; M.m[8] = z.x; M.m[9] = z.y; M.m[10] = z.z; M.m[12] = o.x; M.m[13] = o.y; M.m[14] = o.z; return M;
}
void paint(Vertex& v, vec3 srgb) {   // цвет вершины множится на белый материал — пишем линейный
  vec3 c = srgbToLin(srgb);
  v.col[0] = (uint8_t)(saturate(c.x) * 255); v.col[1] = (uint8_t)(saturate(c.y) * 255); v.col[2] = (uint8_t)(saturate(c.z) * 255); v.col[3] = 255;
}
float grain(vec3 p, float k, uint32_t seed) { return vnoise2(p.x * k + p.z * k * .37f, p.y * k - p.z * k * .61f, seed); }
void add(MeshData& dst, const MeshData& src, const mat4& M) { mg::append(dst, src, M); }
}

HandModel handModel(vec3 c, vec3 g, vec3 n, vec3 f, float R, vec3 elbow) {
  HandModel H;
  g = normalize(g); n = normalize(n - g * dot(n, g)); f = normalize(f - g * dot(f, g) - n * dot(f, n));
  const float hs = 1.12f;
  auto at = [&](float u, float th, float rad) { return c + g * (u * hs) + (n * std::cos(th) + f * std::sin(th)) * rad; };

  // ---- скелет кисти ----
  std::vector<Bone> bones; std::vector<Seg> segs; std::vector<std::pair<vec3, vec3>> creases; std::vector<float> creaseR;
  auto seg = [&](vec3 a, vec3 b, float ra, float rb, bool finger, bool tip) { bones.push_back({a, b, ra, rb}); segs.push_back({a, b, ra, rb, finger, tip}); };
  auto joint = [&](vec3 j, vec3 along, float r) {   // утолщение сустава и складка на нём
    vec3 d = normalize(along); bones.push_back({j - d * (r * .2f), j + d * (r * .2f), r * 1.07f, r * 1.07f}); creases.push_back({j, d}); creaseR.push_back(r);
  };
  vec3 wrist = c + n * (R + .024f * hs) - f * (.054f * hs) - g * (.012f * hs);
  const float u[4] = {.0285f, .0085f, -.0118f, -.0312f}, rr[4] = {.0093f, .0097f, .0092f, .0080f};
  vec3 knuckle[4], mid[4], mid2[4];
  for (int k = 0; k < 4; k++) {
    float r = rr[k] * hs;
    vec3 j0 = at(u[k], .12f, R + r + .006f), j1 = at(u[k], 1.2f, R + r * 1.02f), j2 = at(u[k], 2.2f, R + r * .9f), j3 = at(u[k], k == 3 ? 3.2f : 3.0f, R + r * .8f);
    seg(wrist + g * (u[k] * .35f), j0, .019f * hs, r * 1.22f, false, false);
    seg(j0, j1, r * 1.1f, r * .98f, true, false); seg(j1, j2, r * .98f, r * .9f, true, false); seg(j2, j3, r * .92f, r * .84f, true, true);
    joint(j1, j2 - j0, r); joint(j2, j3 - j1, r * .9f);
    knuckle[k] = j0; mid[k] = j1; mid2[k] = (j0 + j1) * .5f;
  }
  seg(wrist, c + n * (R + .016f * hs) - g * (.028f * hs), .024f * hs, .016f * hs, false, false);   // ребро ладони
  vec3 t0 = wrist + g * (.027f * hs) + f * (.008f * hs), t1 = at(.047f, -.5f, R + .019f * hs), t2 = at(.042f, -1.2f, R + .012f * hs), t3 = at(.033f, -1.78f, R + .0098f * hs);
  seg(t0, t1, .019f * hs, .0130f * hs, false, false);   // бугор большого пальца
  seg(t1, t2, .0125f * hs, .0108f * hs, true, false); seg(t2, t3, .0110f * hs, .0090f * hs, true, true);
  joint(t2, t3 - t1, .0108f * hs);
  seg(wrist, t1, .016f * hs, .008f * hs, false, false);   // перепонка между большим и указательным

  // ---- перчатка: одна поверхность, поделённая на ткань и кожу ----
  MeshData glove = sdfMesh(bones, 132, .11f);
  std::vector<uint8_t> isLeather(glove.v.size());
  const vec3 fabric{.52f, .50f, .46f}, hide{.20f, .17f, .14f}, dirt{.27f, .21f, .15f};
  for (size_t i = 0; i < glove.v.size(); i++) {
    Vertex& v = glove.v[i]; vec3 p{v.px, v.py, v.pz};
    const Seg* near = &segs[0]; float best = 1e9f, along = 0; vec3 foot = p;
    for (const Seg& s : segs) {
      vec3 d = s.b - s.a; float t = saturate(dot(p - s.a, d) / std::max(dot(d, d), 1e-8f)); vec3 q = s.a + d * t;
      float e = length(p - q) - lerpf(s.ra, s.rb, t);
      if (e < best) { best = e; near = &s; along = t * length(d); foot = q; }
    }
    vec3 q = p - c; q = q - g * dot(q, g);
    bool inner = length(q) < R + .0062f * hs, tipPad = near->tip && along > .004f;
    bool leather = inner || tipPad; isLeather[i] = leather;
    vec3 col = leather ? hide : fabric;
    // боковые швы пальцев со строчкой
    if (near->finger) {
      vec3 w = normalize(p - foot); float side = std::fabs(dot(w, g));
      if (std::fabs(side - .80f) < .09f) col = col * (std::fmod(along + 1.f, .0042f) < .0026f ? .50f : .74f);
    }
    // складки на суставах: тёмная борозда и два валика рядом
    for (size_t k = 0; k < creases.size(); k++) {
      vec3 d = p - creases[k].first; if (dot(d, d) > creaseR[k] * creaseR[k] * 3.2f) continue;
      float s = dot(d, creases[k].second);
      float line = std::exp(-s * s / (.0011f * .0011f)) + .55f * std::exp(-(s - .0036f) * (s - .0036f) / (.0008f * .0008f)) + .45f * std::exp(-(s + .0034f) * (s + .0034f) / (.0008f * .0008f));
      col = col * (1 - .38f * saturate(line));
    }
    // потёртости и грязь: больше на кончиках и костяшках
    float wear = grain(p, 210, 7) * .6f + grain(p, 640, 8) * .4f;
    float soil = sstep(.46f, .82f, grain(p, 95, 9) * .65f + grain(p, 300, 10) * .35f) * (tipPad ? .9f : .55f);
    col = lerp(col, dirt, soil * (leather ? .2f : .34f)) * (.94f + .12f * wear);
    paint(v, col);
  }
  for (size_t k = 0; k + 2 < glove.i.size(); k += 3) {
    int votes = isLeather[glove.i[k]] + isLeather[glove.i[k + 1]] + isLeather[glove.i[k + 2]];
    MeshData& dst = votes >= 2 ? H.leather : H.cloth;
    for (int j = 0; j < 3; j++) dst.i.push_back(glove.i[k + j]);
  }
  // у обеих частей свои вершины: переносим только используемые
  for (MeshData* m : {&H.cloth, &H.leather}) {
    std::vector<int> id(glove.v.size(), -1); std::vector<uint32_t> idx = std::move(m->i); m->i.clear();
    for (uint32_t i : idx) {
      if (id[i] < 0) { id[i] = (int)m->v.size(); m->v.push_back(glove.v[i]); m->box.add({glove.v[i].px, glove.v[i].py, glove.v[i].pz}); }
      m->i.push_back((uint32_t)id[i]);
    }
  }

  // ---- щитки ----
  auto plate = [&](MeshData& dst, vec3 at_, vec3 x, vec3 out, vec3 size, float round) {
    vec3 y = normalize(out - x * dot(out, x)), xx = normalize(x), z = cross(xx, y);
    add(dst, mg::roundBox(size, round), basis(at_, xx, y, z));
  };
  for (int k = 0; k < 4; k++) {
    float r = rr[k] * hs;
    vec3 out = normalize(knuckle[k] - (c + g * (u[k] * hs))), fwd = normalize(mid[k] - knuckle[k]);
    add(H.rubber, mg::ellipsoid({r * .78f, r * .5f, r * 1.02f}, 14, 10), basis(knuckle[k] + out * (r * 1.02f), g, out, normalize(cross(g, out))));
    vec3 out2 = normalize(mid2[k] - (c + g * (u[k] * hs)));
    plate(H.rubber, mid2[k] + out2 * (r * 1.0f), fwd, out2, {length(mid[k] - knuckle[k]) * .52f, .0026f * hs, r * 1.15f}, .0012f);
  }
  {
    vec3 mk = (knuckle[1] + knuckle[2]) * .5f, centre = lerp(wrist, mk, .5f) + n * (.0158f * hs), x = normalize(mk - wrist);
    plate(H.dark, centre, x, n, {.036f * hs, .007f * hs, .044f * hs}, .0032f);
    vec3 y = normalize(n - x * dot(n, x));
    plate(H.accent, centre + y * (.0038f * hs), x, n, {.028f * hs, .0012f * hs, .0045f * hs}, .0005f);
  }

  // ---- рукав: ткань со складками, шов и усиление на внешней стороне ----
  vec3 d = elbow - wrist; float len = length(d); vec3 dir = d * (1 / len);
  vec3 up = normalize(vec3(0, 1, 0) - dir * dir.y), right = cross(dir, up);
  {
    const int N = 110, S = 64; MeshData m; std::vector<vec3> colour;
    for (int i = 0; i <= N; i++) {
      float t = i / (float)N; vec3 at_ = wrist + d * t + vec3(0, -.018f, 0) * std::sin(t * PI);
      float base = (.0255f + .0145f * sstep(0.f, .8f, t)) * hs;
      for (int k = 0; k < S; k++) {
        float a = TAU * k / S; vec3 radial = up * std::cos(a) + right * std::sin(a);
        float ca = std::cos(a), sa = std::sin(a);
        float warp = vnoise2(ca * 2.1f + t * 6, sa * 2.1f - t * 4, 21) - .5f;
        float cuff = std::exp(-(t - .21f) * (t - .21f) / .006f), elb = std::exp(-(t - .68f) * (t - .68f) / .045f);
        // складки: гармошка у манжеты, крупные заломы к локтю, мелкая мятость везде
        float s1 = std::sin(t * 175 + warp * 7 + sa * 1.3f), s2 = std::sin(t * 68 + ca * 2.2f + warp * 9);
        float fold = .0030f * cuff * (s1 > 0 ? std::sqrt(s1) : -std::sqrt(-s1) * .6f) + .0042f * elb * s2 * (.45f + warp + .5f * std::max(0.f, -ca))
                     + .0034f * (vnoise2(ca * 4 + t * 17, sa * 4 - t * 13, 22) - .5f) + .0012f * (vnoise2(ca * 11 + t * 46, sa * 11 + t * 31, 23) - .5f);
        float seamD = std::remainder(a - 5.6f, TAU) * base;   // шов вдоль рукава
        float seam = std::exp(-seamD * seamD / (.0012f * .0012f));
        float rad = base * (1 + .07f * std::cos(2 * (a - .5f))) + fold - .0014f * seam;
        vec3 p = at_ + radial * rad; Vertex v; v.px = p.x; v.py = p.y; v.pz = p.z; v.u = a; v.v = t * len; m.v.push_back(v); m.box.add(p);
        bool patch = t > .46f && t < .93f && std::fabs(std::remainder(a - .9f, TAU)) < 1.0f;
        bool edge = !patch && t > .45f && t < .94f && std::fabs(std::remainder(a - .9f, TAU)) < 1.07f;
        vec3 col = patch ? vec3(.34f, .33f, .31f) : fabric;
        if (edge) col = col * .62f;
        col = col * (1 - .55f * seam * (std::fmod(t * len, .006f) < .0038f ? 1.f : .35f));
        col = col * (1 + clampf(fold / .0045f, -1.f, .5f) * .22f);   // впадины темнее
        float soil = sstep(.48f, .85f, vnoise2(ca * 2.5f + t * 9, sa * 2.5f - t * 5, 24) * .6f + vnoise2(ca * 8 + t * 28, sa * 8 + t * 19, 25) * .4f);
        colour.push_back(lerp(col, dirt, soil * .32f) * (.96f + .08f * grain(p, 420, 26)));
      }
    }
    for (int i = 0; i < N; i++) for (int k = 0; k < S; k++) {
      uint32_t a = (uint32_t)(i * S + k), b = (uint32_t)(i * S + (k + 1) % S), cc = a + S, e = b + S;
      m.i.insert(m.i.end(), {a, b, e, a, e, cc});
    }
    mg::computeNormals(m);
    // обход должен смотреть наружу при любой ориентации рукава
    vec3 p0{m.v[0].px, m.v[0].py, m.v[0].pz};
    if (dot(vec3(m.v[0].nx, m.v[0].ny, m.v[0].nz), p0 - wrist) < 0) { for (size_t k = 0; k + 2 < m.i.size(); k += 3) std::swap(m.i[k + 1], m.i[k + 2]); mg::computeNormals(m); }
    for (size_t i = 0; i < m.v.size(); i++) paint(m.v[i], colour[i]);
    add(H.cloth, m, mat4());
  }

  // ---- манжета и кольцо герметизации ----
  auto band = [&](MeshData& dst, float from, float to, float r) {
    add(dst, mg::tube({wrist + dir * from, wrist + dir * (from + .0015f), wrist + dir * (to - .0015f), wrist + dir * to}, {r * .93f, r, r, r * .93f}, 36, true), mat4());
  };
  band(H.dark, .020f, .031f, .0298f * hs);
  band(H.metal, .031f, .047f, .0318f * hs);
  band(H.accent, .047f, .051f, .0308f * hs);
  band(H.dark, .051f, .066f, .0322f * hs);
  for (int i = 0; i < 16; i++) {   // насечки на кольце
    float a = TAU * i / 16; vec3 radial = up * std::cos(a) + right * std::sin(a);
    plate(H.dark, wrist + dir * .039f + radial * (.0318f * hs), dir, radial, {.009f, .0018f, .0036f}, .0006f);
  }
  {   // приборчик на запястье
    vec3 o = wrist + dir * .064f + up * (.0355f * hs);
    plate(H.rubber, o, dir, up, {.028f, .009f, .024f}, .0032f);
    plate(H.screen, o + up * .0046f, dir, up, {.017f, .0012f, .013f}, .0005f);
    plate(H.accent, o + dir * .0108f + up * .0048f, dir, up, {.0028f, .0012f, .012f}, .0004f);
  }
  for (MeshData* m : {&H.cloth, &H.leather, &H.rubber, &H.dark, &H.metal, &H.accent, &H.screen}) mg::finish(*m);
  return H;
}
