#include "gore.h"
#include <algorithm>
#include <cmath>

// пятно жидкости: плавный неровный край, выпуклый мениск по кромке и вытянутые капли вокруг
static MeshData blotch(uint32_t seed) {
  Rng r(seed); MeshData m;
  auto disc = [&](vec2 c, float rad, int n, float rough, vec2 along, float stretch) {
    uint32_t base = (uint32_t)m.v.size();
    auto vert = [&](vec2 q, float y, vec2 out, float tilt, int shade) {
      Vertex v{}; v.px = q.x; v.py = y; v.pz = q.y; v.nx = out.x * tilt; v.nz = out.y * tilt; v.ny = std::sqrt(std::max(0.f, 1 - tilt * tilt));
      v.u = q.x; v.v = q.y; v.col[0] = v.col[1] = v.col[2] = (uint8_t)shade; v.col[3] = 255; m.v.push_back(v); m.box.add({q.x, y, q.y});
    };
    float ph1 = r.range(0, TAU), ph2 = r.range(0, TAU), ph3 = r.range(0, TAU);
    float tongue = r.range(0, TAU), tongueLen = rough > .2f ? r.range(.35f, .8f) : 0;
    std::vector<vec2> edge((size_t)n), dir((size_t)n);
    for (int i = 0; i < n; i++) {
      float a = i * TAU / n, off = std::remainder(a - tongue, TAU);
      float k = 1 + rough * (.5f * std::sin(a * 2 + ph1) + .32f * std::sin(a * 3 + ph2) + .16f * std::sin(a * 5 + ph3)) + tongueLen * std::exp(-off * off * 14);
      vec2 d{std::cos(a), std::sin(a)}, q{d.x * rad * k, d.y * rad * k};
      float t = q.x * along.x + q.y * along.y; q.x += along.x * t * (stretch - 1); q.y += along.y * t * (stretch - 1);
      edge[(size_t)i] = {c.x + q.x, c.y + q.y}; dir[(size_t)i] = d;
    }
    vert(c, .03f, {0, 0}, 0, 255);
    for (int i = 0; i < n; i++) vert({c.x + (edge[(size_t)i].x - c.x) * .78f, c.y + (edge[(size_t)i].y - c.y) * .78f}, .028f, dir[(size_t)i], .06f, 235);
    for (int i = 0; i < n; i++) vert(edge[(size_t)i], 0, dir[(size_t)i], .3f, 170);
    for (int i = 0; i < n; i++) {
      uint32_t j = (uint32_t)((i + 1) % n), in = base + 1, out = base + 1 + (uint32_t)n, k = (uint32_t)i;
      m.i.insert(m.i.end(), {base, in + j, in + k, in + k, out + j, out + k, in + k, in + j, out + j});
    }
  };
  disc({0, 0}, .72f, 48, .26f, {1, 0}, 1);
  int sats = 4 + (int)(r.next() % 6);
  for (int i = 0; i < sats; i++) {   // брызги тянутся от середины пятна
    float a = r.range(0, TAU), d = r.range(.95f, 1.8f); vec2 u{std::cos(a), std::sin(a)};
    disc({u.x * d, u.y * d}, r.range(.035f, .12f), 14, .08f, u, r.range(1.2f, 2.4f));
  }
  return m;
}

void Gore::init() {
  for (int i = 0; i < 5; i++) shape[i] = upload(blotch(911u + i * 7));
  MeshData d = mg::ellipsoid({1, 1, 1}, 8, 6); mg::finish(d); dropMesh = upload(d);
  wet = assets::flat(srgbToLin({.24f, .012f, .0f}), .52f);
  dry = assets::flat(srgbToLin({.17f, .016f, .004f}), .6f);
}
void Gore::clear() { drops.clear(); mist.clear(); splats.clear(); pools.clear(); pooled.clear(); }

void Gore::burst(vec3 pos, vec3 dir, float amount) {
  dir = normalize(dir + vec3(0, 1e-4f, 0));
  bool drip = amount < .2f;
  int n = drip ? 2 : (int)(16 + amount * 34);
  for (int i = 0; i < n && drops.size() < 700; i++) {
    Drop d; d.p = pos + rng.onSphere() * .04f;
    if (drip) d.v = vec3(rng.range(-.2f, .2f), rng.range(-.3f, .1f), rng.range(-.2f, .2f));
    else {
      bool back = rng.chance(.25f);   // часть летит назад, из входной раны
      d.v = dir * (back ? -rng.range(.4f, 2.0f) : rng.range(.8f, 3.0f + amount * 2.2f)) + rng.onSphere() * rng.range(.3f, 1.7f) + vec3(0, rng.range(.2f, 2.2f), 0);
    }
    d.r = drip ? rng.range(.009f, .016f) : rng.range(.005f, .014f) * (rng.chance(.1f) ? 2.2f : 1);
    drops.push_back(d);
  }
  if (drip) return;
  int m = (int)(8 + amount * 14);
  for (int i = 0; i < m && mist.size() < 500; i++) { Mist s; s.p = pos + rng.onSphere() * .06f; s.v = dir * rng.range(.2f, 1.8f) + rng.onSphere() * .7f; s.life = rng.range(.25f, .65f); mist.push_back(s); }
}

mat4 Gore::ground(const Planet& p, vec3 at, float lift, float angle) const {
  vec3 n = p.normal(at.x, at.z), t = normalize(cross(n, vec3(0, 0, 1))), b = cross(t, n);
  vec3 x = t * std::cos(angle) + b * std::sin(angle), z = cross(x, n), o = vec3(at.x, p.height(at.x, at.z), at.z) + n * lift;
  mat4 M; M.m[0] = x.x; M.m[1] = x.y; M.m[2] = x.z; M.m[4] = n.x; M.m[5] = n.y; M.m[6] = n.z; M.m[8] = z.x; M.m[9] = z.y; M.m[10] = z.z; M.m[12] = o.x; M.m[13] = o.y; M.m[14] = o.z; return M;
}

void Gore::splat(const Planet& p, vec3 at, float radius) {
  float h = p.height(at.x, at.z); if (p.water && h < p.waterLevel) return;
  Splat s; s.p = {at.x, h, at.z}; s.shape = (int)(rng.next() % 5);
  float lift = .025f + rng.f() * .025f, angle = rng.range(0, TAU);   // чуть выше земли — видно и в траве
  s.M = ground(p, at, lift, angle) * scale(vec3(radius));
  splats.push_back(s);
  while (splats.size() > 650) splats.pop_front();
}

void Gore::update(const Planet& p, const Ecosystem& eco, float dt) {
  for (const auto& b : eco.blood) burst(b.pos, b.dir, b.amount);
  // под свежей тушей растекается лужа
  for (int i = 0; i < (int)eco.beasts.size(); i++) {
    const Beast& b = eco.beasts[i]; if (b.gone || b.state != BS_DEAD || b.deadFor < 1.4f) continue;   // ждём, пока тело уляжется
    if (eco.kinds[b.kind].diet == 3 || (eco.kinds[b.kind].diet == 2 && b.pos.y > p.height(b.pos.x, b.pos.z) + 1)) continue;
    uint64_t key = ((uint64_t)i << 32) | b.life;
    if (!pooled.insert(key).second) continue;
    Pool q; q.p = b.pos; q.radius = clampf(eco.kinds[b.kind].bodyR * b.scale() * 3.6f, .4f, 1.9f); q.shape = (int)(rng.next() % 5);
    q.M = ground(p, b.pos, .045f, rng.range(0, TAU)); if (!(p.water && p.height(b.pos.x, b.pos.z) < p.waterLevel)) pools.push_back(q);
  }
  for (Pool& q : pools) {
    q.t += dt; q.next -= dt;
    if (q.next <= 0 && q.t < 8) {   // рваный край лужи
      q.next = .5f; float k = std::sqrt(q.t / 9), a = rng.range(0, TAU), d = q.radius * k * rng.range(.5f, .95f);
      splat(p, q.p + vec3(std::cos(a) * d, 0, std::sin(a) * d), q.radius * rng.range(.14f, .3f));
    }
  }
  pools.erase(std::remove_if(pools.begin(), pools.end(), [](const Pool& q) { return q.t > 240; }), pools.end());

  float g = p.desc.gravity, drag = std::exp(-dt * .5f * std::min(p.desc.pressure, 2.f));
  for (Drop& d : drops) {
    d.age += dt; d.v.y -= g * dt; d.v *= drag; d.p += d.v * dt;
    float h = p.height(d.p.x, d.p.z);
    if (d.p.y <= h) { if (rng.chance(.75f)) splat(p, d.p, d.r * rng.range(3.5f, 8.f)); d.age = 99; }
  }
  drops.erase(std::remove_if(drops.begin(), drops.end(), [](const Drop& d) { return d.age > 6; }), drops.end());
  for (Mist& m : mist) { m.age += dt; m.v *= std::exp(-dt * 4); m.v.y -= g * .15f * dt; m.p += m.v * dt; }
  mist.erase(std::remove_if(mist.begin(), mist.end(), [](const Mist& m) { return m.age >= m.life; }), mist.end());
  for (Splat& s : splats) s.age += dt;
  while (!splats.empty() && splats.front().age > 240) splats.pop_front();
}

void Gore::draw(Frame& f, float dt, vec3 eye) {
  for (const Splat& s : splats) {
    if (length(s.p - eye) > 70) continue;
    rnd::Draw& d = f.add(shape[s.shape].get(), s.M, s.age < 50 ? wet : dry, false); d.prevM = s.M;
  }
  for (const Pool& q : pools) {   // лужа расползается первые секунды
    if (length(q.p - eye) > 70) continue;
    float r = q.radius * (.25f + .75f * std::sqrt(saturate(q.t / 9)));
    mat4 M = q.M * scale(vec3(r, r * .5f, r)); rnd::Draw& d = f.add(shape[q.shape].get(), M, q.t < 60 ? wet : dry, false); d.prevM = M;
  }
  for (const Drop& q : drops) {
    float sp = length(q.v); vec3 y = sp > .1f ? q.v * (1 / sp) : vec3(0, 1, 0), x = normalize(cross(y, std::fabs(y.y) > .9f ? vec3(1, 0, 0) : vec3(0, 1, 0))), z = cross(x, y);
    float len = q.r * (1 + std::min(sp, 6.f) * .5f);   // быстрая капля вытянута по полёту
    mat4 M; M.m[0] = x.x * q.r; M.m[1] = x.y * q.r; M.m[2] = x.z * q.r; M.m[4] = y.x * len; M.m[5] = y.y * len; M.m[6] = y.z * len; M.m[8] = z.x * q.r; M.m[9] = z.y * q.r; M.m[10] = z.z * q.r; M.m[12] = q.p.x; M.m[13] = q.p.y; M.m[14] = q.p.z;
    rnd::Draw& d = f.add(dropMesh.get(), M, wet, false); d.prevM = M; d.prevM.m[12] -= q.v.x * dt; d.prevM.m[13] -= q.v.y * dt; d.prevM.m[14] -= q.v.z * dt;
  }
  ext.clear();
  for (const Mist& m : mist) ext.insert(ext.end(), {m.p.x, m.p.y, m.p.z, m.age, m.v.x, m.v.y, m.v.z, m.life});
  rnd::Emitter& e = spray.e;
  e.amount = 512; e.lifetime = 1; e.mode = 1; e.scale0 = .045f; e.scale1 = .22f; e.col0 = {.09f, .002f, .001f, .75f}; e.col1 = {.05f, .001f, .001f, 0};
  e.lit = true; e.emission = 0; e.softness = .15f; e.ext = ext.empty() ? nullptr : ext.data(); e.extCount = (uint32_t)mist.size();
  if (!mist.empty()) spray.tick(f, dt, translate(mist[0].p));
}
