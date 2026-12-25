#include "arms.h"
#include "life.h"
#include <algorithm>
#include <cmath>

void Arms::init() {
  auto mat = [](vec3 c, float rough, float metal, vec3 em = {0, 0, 0}) { return assets::flat(srgbToLin(c), rough, metal, em); };
  rnd::Material dark = mat({.17f, .18f, .2f}, .42f, .85f), steel = mat({.62f, .64f, .67f}, .3f, .95f), orange = mat({.92f, .46f, .08f}, .48f, .1f),
                suit = mat({.60f, .62f, .66f}, .86f, 0), glove = mat({1, 1, 1}, .78f, 0), tipMat = mat({.25f, .26f, .29f}, .75f, 0), rubber = mat({.09f, .095f, .1f}, .8f, 0), screen = mat({.01f, .04f, .05f}, .35f, 0, {.004f, .035f, .045f}),
                line = mat({.05f, .25f, .28f}, .4f, 0, {.01f, .12f, .14f}), led = mat({.1f, .5f, .2f}, .4f, 0, {.04f, .55f, .12f}), wood = mat({.36f, .22f, .12f}, .55f, 0);
  auto add = [&](int item, MeshData m, const rnd::Material& mt, const mat4& M = mat4()) {
    mg::finish(m); Part p; p.mesh = upload(m); p.mat = mt; p.M = M; items[item].push_back(std::move(p));
  };
  auto box = [&](int item, vec3 size, vec3 at, const rnd::Material& mt, float round = .008f, float pitch = 0) { add(item, mg::roundBox(size, std::min(round, std::min(size.x, std::min(size.y, size.z)) * .45f)), mt, translate(at) * rotX(pitch)); };
  auto rod = [&](int item, std::vector<vec3> path, std::vector<float> r, const rnd::Material& mt, int sides = 14) { add(item, mg::tube(path, r, sides), mt); };
  // рука в перчатке скафандра: пальцы обхватывают рукоять.
  // c — середина хвата, g — вдоль рукояти (в сторону большого пальца), n — куда смотрит ладонь, f — куда заворачиваются пальцы
  auto hand = [&](int item, vec3 c, vec3 g, vec3 n, vec3 f, float R, vec3 elbow) {
    g = normalize(g); n = normalize(n - g * dot(n, g)); f = normalize(f - g * dot(f, g) - n * dot(f, n));
    const float hs = 1.14f;
    auto at = [&](float u, float th, float rad) { return c + g * (u * hs) + (n * std::cos(th) + f * std::sin(th)) * rad; };
    std::vector<Bone> palm, tips; std::vector<vec3> knuckles, tipPts;
    vec3 wrist = c + n * (R + .024f * hs) - f * (.052f * hs) - g * (.012f * hs);
    const float u[4] = {.029f, .008f, -.013f, -.033f}, rr[4] = {.0099f, .0103f, .0097f, .0086f};
    for (int k = 0; k < 4; k++) {
      float r = rr[k] * hs;
      vec3 j0 = at(u[k], .12f, R + r + .006f), j1 = at(u[k], 1.2f, R + r * 1.02f), j2 = at(u[k], 2.2f, R + r * .9f), j3 = at(u[k], k == 3 ? 3.25f : 3.0f, R + r * .82f);
      palm.push_back({wrist + g * (u[k] * .35f), j0, .021f * hs, r * 1.28f});
      palm.push_back({j0, j1, r * 1.12f, r}); palm.push_back({j1, j2, r, r * .94f});
      tips.push_back({j2, j3, r * 1.02f, r * .9f}); knuckles.push_back(j0); tipPts.push_back(j3);
    }
    palm.push_back({wrist, c + n * (R + .016f * hs) - g * (.028f * hs), .025f * hs, .017f * hs});   // ребро ладони
    vec3 t0 = wrist + g * (.028f * hs) + f * (.008f * hs), t1 = at(.047f, -.5f, R + .019f * hs), t2 = at(.042f, -1.2f, R + .012f * hs), t3 = at(.033f, -1.75f, R + .01f * hs);
    palm.push_back({t0, t1, .019f * hs, .0135f * hs}); palm.push_back({t1, t2, .0128f * hs, .0115f * hs});
    tips.push_back({t2, t3, .0117f * hs, .0099f * hs}); tipPts.push_back(t3);
    // перчатка: ткань сверху, резиновые накладки там, где ладонь касается рукояти
    MeshData m = sdfMesh(palm, 120, .2f);
    vec3 cloth = srgbToLin({.66f, .68f, .72f}), grip = srgbToLin({.27f, .28f, .31f});
    for (Vertex& v : m.v) {
      vec3 q = vec3(v.px, v.py, v.pz) - c; q = q - g * dot(q, g);
      float inner = sstep(R + .0075f * hs, R + .0028f * hs, length(q)), seam = vnoise2(v.px * 900, v.py * 900 + v.pz * 700, 3);
      vec3 col = lerp(cloth, grip, inner) * (.9f + .2f * seam);
      v.col[0] = (uint8_t)(saturate(col.x) * 255); v.col[1] = (uint8_t)(saturate(col.y) * 255); v.col[2] = (uint8_t)(saturate(col.z) * 255);
    }
    add(item, std::move(m), glove);
    add(item, sdfMesh(tips, 90, .2f), tipMat);
    // щитки на костяшках и пластина на тыльной стороне
    auto basis = [](vec3 o, vec3 x, vec3 y, vec3 z) { mat4 M; M.m[0] = x.x; M.m[1] = x.y; M.m[2] = x.z; M.m[4] = y.x; M.m[5] = y.y; M.m[6] = y.z; M.m[8] = z.x; M.m[9] = z.y; M.m[10] = z.z; M.m[12] = o.x; M.m[13] = o.y; M.m[14] = o.z; return M; };
    for (int k = 0; k < 4; k++) {
      vec3 out = normalize(knuckles[(size_t)k] - (c + g * (u[k] * hs))), along_ = normalize(cross(g, out));
      add(item, mg::ellipsoid({.0082f * hs, .0048f * hs, .0105f * hs}, 12, 8), orange, basis(knuckles[(size_t)k] + out * (.0098f * hs), g, out, along_));
    }
    { vec3 mid = (knuckles[1] + knuckles[2]) * .5f, centre = lerp(wrist, mid, .5f) + n * (.0165f * hs), x = normalize(mid - wrist), y = normalize(n - x * dot(n, x)), z = cross(x, y);
      add(item, mg::roundBox({.036f * hs, .008f * hs, .046f * hs}, .0035f), dark, basis(centre, x, y, z)); }
    // предплечье: ткань со складками, манжета и кольцо герметизации
    vec3 d = elbow - wrist; float len = length(d); vec3 dir = d * (1 / len);
    std::vector<vec3> path; std::vector<float> rad;
    for (int i = 0; i <= 26; i++) {
      float t = i / 26.f; path.push_back(wrist + d * t + vec3(0, -.018f, 0) * std::sin(t * PI));
      rad.push_back((.027f + .019f * sstep(0.f, .75f, t) + (t > .18f ? .0042f * std::sin(t * 52) * (1 - t * .4f) : 0)) * hs);
    }
    rod(item, path, rad, suit, 20);
    auto band = [&](float from, float to, float r, const rnd::Material& mt) { rod(item, {wrist + dir * from, wrist + dir * ((from + to) * .5f), wrist + dir * to}, {r * .96f, r, r * .96f}, mt, 22); };
    band(.026f, .046f, .0325f * hs, orange); band(.046f, .078f, .034f * hs, dark);
    { vec3 y = normalize(vec3(0, 1, 0) - dir * dir.y), x = dir, z = cross(x, y), o = wrist + dir * .062f + y * (.036f * hs);
      add(item, mg::roundBox({.026f, .009f, .022f}, .003f), rubber, basis(o, x, y, z)); add(item, mg::roundBox({.014f, .0015f, .011f}, .0006f), line, basis(o + y * .0048f, x, y, z)); }
  };
  // бур
  box(H_DRILL, {.085f, .095f, .22f}, {0, 0, 0}, orange, .02f); box(H_DRILL, {.092f, .045f, .09f}, {0, .03f, .02f}, dark, .012f);
  box(H_DRILL, {.04f, .11f, .05f}, {0, -.085f, .06f}, rubber, .014f, .28f);
  rod(H_DRILL, {{0, -.05f, .0f}, {0, -.082f, .002f}, {0, -.09f, .025f}, {0, -.086f, .045f}}, {.0045f, .0045f, .0045f, .0045f}, dark, 8); box(H_DRILL, {.008f, .026f, .009f}, {0, -.06f, .028f}, steel, .003f, .3f); box(H_DRILL, {.012f, .018f, .05f}, {.047f, .012f, -.04f}, led, .003f);
  rod(H_DRILL, {{0, 0, -.11f}, {0, 0, -.165f}, {0, 0, -.19f}}, {.045f, .04f, .026f}, dark);
  rod(H_DRILL, {{0, 0, -.19f}, {0, 0, -.27f}, {0, 0, -.36f}}, {.024f, .017f, .002f}, steel);
  { std::vector<vec3> sp; std::vector<float> r; for (int i = 0; i <= 40; i++) { float u = i / 40.f, a = u * TAU * 4, rr = lerpf(.025f, .006f, u); sp.push_back({std::cos(a) * rr, std::sin(a) * rr, lerpf(-.19f, -.34f, u)}); r.push_back(lerpf(.005f, .0015f, u)); } rod(H_DRILL, sp, r, steel, 6); }
  hand(H_DRILL, {0, -.092f, .058f}, {0, .961f, .276f}, {1, 0, 0}, {0, 0, -1}, .025f, {.17f, -.29f, .36f});
  // копьё
  rod(H_SPEAR, {{0, 0, .42f}, {0, 0, -.62f}}, {.014f, .014f}, dark);
  rod(H_SPEAR, {{0, 0, .13f}, {0, 0, -.07f}}, {.019f, .019f}, rubber);
  rod(H_SPEAR, {{0, 0, -.6f}, {0, 0, -.66f}}, {.021f, .021f}, orange);
  rod(H_SPEAR, {{0, 0, -.66f}, {0, 0, -.74f}, {0, 0, -.93f}}, {.014f, .033f, .001f}, steel, 4);
  for (int s = -1; s <= 1; s += 2) rod(H_SPEAR, {{s * .018f, 0, -.76f}, {s * .05f, 0, -.69f}}, {.01f, .001f}, steel, 4);
  hand(H_SPEAR, {0, 0, .05f}, {0, 0, -1}, {.6f, -.8f, 0}, {-.8f, -.6f, 0}, .019f, {.2f, -.2f, .34f});
  hand(H_SPEAR, {0, 0, -.22f}, {0, 0, -1}, {-.55f, -.83f, 0}, {.83f, -.55f, 0}, .015f, {-.27f, -.22f, .12f});
  // гвоздемёт
  box(H_NAILER, {.066f, .09f, .27f}, {0, 0, -.02f}, dark, .014f); box(H_NAILER, {.07f, .028f, .2f}, {0, .052f, -.05f}, orange, .008f);
  rod(H_NAILER, {{0, .008f, -.15f}, {0, .008f, -.33f}}, {.019f, .019f}, steel); rod(H_NAILER, {{0, .008f, -.3f}, {0, .008f, -.345f}}, {.026f, .026f}, dark);
  box(H_NAILER, {.038f, .13f, .056f}, {0, -.095f, -.085f}, steel, .007f, -.12f); box(H_NAILER, {.04f, .11f, .05f}, {0, -.085f, .065f}, rubber, .014f, .3f);
  box(H_NAILER, {.008f, .012f, .012f}, {-.036f, .02f, .07f}, led, .002f);
  for (int i = 0; i < 4; i++) box(H_NAILER, {.072f, .006f, .008f}, {0, .022f, -.02f - i * .03f}, rubber, .001f);
  rod(H_NAILER, {{0, -.045f, .0f}, {0, -.08f, .004f}, {0, -.088f, .028f}, {0, -.084f, .048f}}, {.0045f, .0045f, .0045f, .0045f}, dark, 8); box(H_NAILER, {.008f, .026f, .009f}, {0, -.056f, .033f}, orange, .003f, .3f);
  hand(H_NAILER, {0, -.094f, .063f}, {0, .955f, .296f}, {1, 0, 0}, {0, 0, -1}, .025f, {.17f, -.29f, .36f});
  // картечница
  for (int s = -1; s <= 1; s += 2) { rod(H_SHOTGUN, {{s * .022f, .018f, -.06f}, {s * .022f, .018f, -.56f}}, {.021f, .021f}, dark); rod(H_SHOTGUN, {{s * .022f, .018f, -.54f}, {s * .022f, .018f, -.57f}}, {.024f, .024f}, steel); }
  box(H_SHOTGUN, {.095f, .085f, .2f}, {0, -.004f, .03f}, steel, .016f); box(H_SHOTGUN, {.082f, .052f, .15f}, {0, -.028f, -.26f}, orange, .016f);
  for (int i = 0; i < 4; i++) box(H_SHOTGUN, {.086f, .056f, .01f}, {0, -.028f, -.31f + i * .032f}, rubber, .003f);
  box(H_SHOTGUN, {.05f, .1f, .09f}, {0, -.05f, .17f}, wood, .018f, .5f); box(H_SHOTGUN, {.055f, .09f, .13f}, {0, -.075f, .27f}, wood, .02f, .25f);
  box(H_SHOTGUN, {.008f, .016f, .012f}, {0, .046f, -.53f}, orange, .002f);
  rod(H_SHOTGUN, {{0, -.045f, .05f}, {0, -.078f, .066f}, {0, -.082f, .1f}, {0, -.07f, .13f}}, {.005f, .005f, .005f, .005f}, dark, 8); box(H_SHOTGUN, {.008f, .026f, .01f}, {0, -.058f, .09f}, steel, .003f, .3f);
  hand(H_SHOTGUN, {0, -.07f, .185f}, {0, .878f, .479f}, {1, 0, 0}, {0, 0, -1}, .029f, {.16f, -.25f, .42f});
  hand(H_SHOTGUN, {0, -.018f, -.25f}, {0, 0, -1}, {-.5f, -.87f, 0}, {.87f, -.5f, 0}, .037f, {-.25f, -.24f, .08f});
  // сканер
  box(H_SCANNER, {.19f, .128f, .032f}, {0, 0, 0}, dark, .014f); box(H_SCANNER, {.198f, .136f, .016f}, {0, 0, -.008f}, orange, .014f);
  box(H_SCANNER, {.158f, .098f, .004f}, {-.008f, .002f, .016f}, screen, .002f);
  for (int i = -1; i <= 1; i++) box(H_SCANNER, {.156f, .0007f, .001f}, {-.008f, .002f + i * .025f, .0185f}, line, .0001f);
  for (int i = -2; i <= 2; i++) box(H_SCANNER, {.0007f, .096f, .001f}, {-.008f + i * .03f, .002f, .0185f}, line, .0001f);
  for (int i = 0; i < 3; i++) box(H_SCANNER, {.012f, .012f, .008f}, {.082f, .035f - i * .028f, .017f}, i == 0 ? led : rubber, .003f);
  rod(H_SCANNER, {{.07f, .064f, 0}, {.07f, .12f, -.01f}}, {.006f, .004f}, dark, 8); add(H_SCANNER, mg::ellipsoid(vec3(.009f), 8, 6), led, translate({.07f, .123f, -.01f}));
  hand(H_SCANNER, {.092f, -.03f, -.002f}, {0, 1, 0}, {1, 0, 0}, {0, 0, -1}, .019f, {.2f, -.24f, .2f});

  MeshData n = mg::tube({{0, 0, -.06f}, {0, 0, .03f}, {0, 0, .05f}}, {.001f, .006f, .012f}, 8); mg::finish(n); nailMesh = upload(n); nailMat = steel;
  MeshData s = mg::tube({{0, 0, 0}, {0, .22f, 0}}, {.018f, .018f}, 10); mg::finish(s); stick = upload(s); stickMat = mat({.75f, .08f, .06f}, .5f, 0);
  MeshData b = mg::ellipsoid(vec3(1), 8, 6); mg::finish(b); ball = upload(b);
  fireMat = mat({1, .5f, .2f}, .5f, 0, {22, 7, 1.4f}); flashMat = mat({1, .75f, .35f}, .5f, 0, {26, 14, 4});
  blipMat[0] = led; blipMat[1] = mat({.6f, .1f, .08f}, .4f, 0, {1.1f, .05f, .02f}); blipMat[2] = mat({.6f, .45f, .1f}, .4f, 0, {.8f, .45f, .02f});
}
void Arms::clear() { nails.clear(); stuck.clear(); }

mat4 Arms::along(vec3 p, vec3 dir) {   // −Z вдоль направления
  vec3 z = normalize(dir * -1.f), x = normalize(cross(std::fabs(z.y) > .95f ? vec3(1, 0, 0) : vec3(0, 1, 0), z)), y = cross(z, x);
  mat4 M; M.m[0] = x.x; M.m[1] = x.y; M.m[2] = x.z; M.m[4] = y.x; M.m[5] = y.y; M.m[6] = y.z; M.m[8] = z.x; M.m[9] = z.y; M.m[10] = z.z; M.m[12] = p.x; M.m[13] = p.y; M.m[14] = p.z; return M;
}

mat4 Arms::hand(const Pose& p) const {
  static const vec3 at[H_COUNT] = {{.17f, -.13f, -.48f}, {.19f, -.15f, -.42f}, {.16f, -.13f, -.47f}, {.15f, -.135f, -.47f}, {.12f, -.09f, -.42f}};
  vec3 o = at[p.item];
  o.x += std::sin(p.bob) * .008f; o.y += std::fabs(std::cos(p.bob)) * -.008f + std::sin(p.time * 1.7f) * .002f - (1 - p.raise) * .28f;
  o.z += p.kick * .09f; o.y += p.kick * .02f;
  float pitch = p.kick * .28f, yaw = 0, roll = 0;
  float sw = p.swing > 0 ? std::sin(PI * (1 - p.swing)) : 0;
  if (p.item == H_SPEAR) { o.z -= sw * .36f; o.x -= sw * .12f; o.y += sw * .06f; pitch += .04f; yaw += .08f; }
  if (p.item == H_DRILL) { o.z -= sw * .1f; if (p.working) { o.x += std::sin(p.time * 90) * .003f; o.y += std::cos(p.time * 77) * .003f; o.z -= .05f; } yaw += .06f; }
  if (p.item == H_SHOTGUN) yaw += .03f;
  if (p.item == H_SCANNER) { yaw -= .32f; pitch -= .1f; roll += .03f; }
  return along(p.eye, p.dir) * translate(o) * rotY(yaw) * rotX(pitch) * rotZ(roll) * scale(vec3(p.item == H_SCANNER ? .9f : .82f));
}

vec3 Arms::muzzle(const Pose& p) const {
  float z = p.item == H_SHOTGUN ? -.58f : p.item == H_NAILER ? -.36f : -.34f;
  return (hand(p) * vec4(0, p.item == H_SHOTGUN ? .018f : .008f, z, 1)).xyz();
}

void Arms::drawHeld(Frame& f, const Pose& p, const std::vector<Blip>& blips) {
  mat4 H = hand(p);
  for (Part& q : items[p.item]) {
    mat4 M = H * q.M;
    rnd::Draw& d = f.add(q.mesh.get(), M, q.mat, false); d.prevM = q.prev.m[15] == 1 && length(q.prev.pos() - M.pos()) < .3f ? q.prev : M; q.prev = M;
  }
  if (p.item == H_SCANNER) for (const Blip& b : blips) {
    mat4 M = H * translate({-.008f + b.x * .074f, .002f + b.y * .045f, .0205f}) * scale(vec3(b.kind == 1 ? .0042f : .0032f, b.kind == 1 ? .0042f : .0032f, .0015f));
    rnd::Draw& d = f.add(ball.get(), M, blipMat[clampi(b.kind, 0, 2)], false); d.prevM = M;
  }
  if (p.flash > 0) {
    vec3 m = muzzle(p);
    if (p.item == H_SHOTGUN) { mat4 M = along(m, p.dir) * scale(vec3(.035f, .035f, .09f) * (p.flash / .07f)); rnd::Draw& d = f.add(ball.get(), M, flashMat, false); d.prevM = M; }
    f.light(m, {1, .7f, .4f}, p.item == H_SHOTGUN ? 14.f : 3.f, 9, false, 520);
  }
}

void Arms::shoot(vec3 from, vec3 vel) { nails.push_back({from, vel, 0, false}); if (nails.size() > 60) nails.erase(nails.begin()); }

bool Arms::update(const Planet& p, Ecosystem& eco, float dt, const Prey& me, bool* killed) {
  bool any = false;
  for (size_t i = 0; i < nails.size();) {
    Nail& n = nails[i]; n.age += dt;
    if (n.stuck) { if (n.age > 90) nails.erase(nails.begin() + (long)i); else i++; continue; }
    n.v.y -= p.desc.gravity * .15f * dt;
    float len = length(n.v) * dt; vec3 dir = normalize(n.v);
    Ecosystem::Hit h;
    if (len > 0 && eco.raycast(n.p, dir, len, h, .03f)) {
      const Beast& b = eco.beasts[h.beast]; int bone = h.bone < (int)b.bones.size() / 2 ? h.bone : 0;
      mat4 W = eco.drawMatrix(b) * (b.bones.empty() ? mat4() : b.bones[bone]);
      stuck.push_back({h.beast, b.life, bone, inverse(W) * along(h.point - dir * .01f, dir)}); if (stuck.size() > 40) stuck.erase(stuck.begin());
      if (eco.wound(h, dir, 18, .2f, true, me) && killed) *killed = true;
      any = true; nails.erase(nails.begin() + (long)i); continue;
    }
    n.p += n.v * dt;
    if (n.p.y <= p.height(n.p.x, n.p.z) + .01f) { n.stuck = true; n.age = 0; }
    if (n.age > 6 && !n.stuck) { nails.erase(nails.begin() + (long)i); continue; }
    i++;
  }
  return any;
}

void Arms::drawWorld(Frame& f, const Ecosystem& eco, float dt) {
  for (const Nail& n : nails) { mat4 M = along(n.p, n.v); rnd::Draw& d = f.add(nailMesh.get(), M, nailMat, false); d.prevM = M; }
  for (const Stuck& s : stuck) {
    if (s.beast >= (int)eco.beasts.size()) continue;
    const Beast& b = eco.beasts[s.beast]; if (b.gone || b.life != s.life || s.bone >= (int)b.bones.size()) continue;
    mat4 M = eco.drawMatrix(b) * b.bones[s.bone] * s.local; rnd::Draw& d = f.add(nailMesh.get(), M, nailMat, false); d.prevM = M;
  }
  for (size_t i = 0; i < eco.flares.size() && i < 4; i++) {
    const Flare& fl = eco.flares[i];
    float fade = saturate(fl.left / 3), flicker = .8f + .4f * vnoise2(fl.left * 17, (float)i, 5);
    mat4 S = translate(fl.pos) * rotZ(fl.landed ? 1.35f : fl.left * 9);
    rnd::Draw& a = f.add(stick.get(), S, stickMat, true); a.prevM = S;
    vec3 tip = (S * vec4(0, .23f, 0, 1)).xyz();
    mat4 T = translate(tip) * scale(vec3(.028f * flicker * fade + .004f)); rnd::Draw& g = f.add(ball.get(), T, fireMat, false); g.prevM = T;
    f.light(tip + vec3(0, .25f, 0), {1, .42f, .16f}, 24 * fade * flicker, 18, i == 0, 530 + i);
    rnd::Emitter& e = sparks[i].e;
    e.amount = 260; e.lifetime = .9f; e.lifeRand = .6f; e.mode = 0; e.shape = 1; e.radius = .03f; e.dir = {0, 1, 0}; e.spread = .9f; e.vmin = .6f; e.vmax = 2.4f;
    e.gravity = {0, -3.5f, 0}; e.damping = .8f; e.scale0 = .018f; e.scale1 = .004f; e.col0 = {1, .55f, .15f, 1}; e.col1 = {1, .1f, .0f, 0}; e.emission = 14; e.stretch = .02f;
    sparks[i].tick(f, dt, translate(tip), fade > .1f);
  }
}
