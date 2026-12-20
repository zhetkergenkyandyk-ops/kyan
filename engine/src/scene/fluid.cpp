#include "fluid.h"
#include "../render/mesh.h"
#include "../core/jobs.h"
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <chrono>
#include "../core/util.h"

namespace fluid {
static const float kPi = 3.14159265f;
static const int K = 64;   // соседей на частицу (с запасом: в плотной решётке их 26)

struct Cfg {   // свойства узла — читаются раз за шаг
  bool gas = false; float d = .1f; int maxN = 4000; float dens = 1000, visc = .02f, gscale = 1; vec3 g{0, -9.8f, 0};
  bool fill = true; vec3 fillSize{1, 1, 1}, fillOff;
  bool src = false; float rate = 200, srcR = .15f, life = 6, lifeRand = .3f; vec3 srcVel, srcOff;
  float rise = 3, cool = .4f, turb = 2, turbF = 1, drag = .6f, spread = .6f; vec3 wind;
  float tension = .3f;
  bool box = false; vec3 boxSize{4, 3, 4}; bool bodies = true; float push = 1, killY = -60, friction = .1f;
  mat4 G;
};
static Cfg cfgOf(Node* n) {
  Cfg c; c.gas = n->i("medium") == 1; c.d = std::max(n->f("particle_size"), .01f); c.maxN = std::min(std::max(n->i("max_particles"), 1), 60000);
  c.dens = std::max(n->f("density"), .001f); c.visc = clampf(n->f("viscosity"), 0, 1); c.tension = clampf(n->f("surface_tension"), 0, 1); c.gscale = n->f("gravity_scale");
  c.fill = n->b("fill_enabled") && !c.gas; c.fillSize = n->v3("fill_size"); c.fillOff = n->v3("fill_offset");
  c.src = n->b("source_enabled"); c.rate = std::max(n->f("source_rate"), 0.f); c.srcR = std::max(n->f("source_radius"), 0.f);
  c.srcVel = n->v3("source_velocity"); c.srcOff = n->v3("source_offset");
  c.life = std::max(n->f("lifetime"), .05f); c.lifeRand = clampf(n->f("lifetime_randomness"), 0, 1);
  c.rise = n->f("rise"); c.cool = std::max(n->f("cooling"), 0.f); c.turb = std::max(n->f("turbulence"), 0.f); c.turbF = 1.f / std::max(n->f("turbulence_size"), .01f);
  c.drag = std::max(n->f("wind_drag"), 0.f); c.spread = clampf(n->f("expansion"), 0, 1); c.wind = n->v3("wind");
  c.box = n->b("container_enabled"); c.boxSize = n->v3("container_size"); c.bodies = n->b("collide_bodies"); c.push = std::max(n->f("push_bodies"), 0.f);
  c.killY = n->f("kill_height"); c.friction = clampf(n->f("friction"), 0, 1);
  c.G = n->global();
  return c;
}

struct St {
  std::vector<vec3> x, v, p, dp; std::vector<float> age, life, heat, lam, rho; std::vector<int> cb; std::vector<vec3> cn;
  std::vector<uint32_t> nb; std::vector<uint8_t> nbc; std::vector<uint32_t> tStart, order, key;
  float acc = 0; uint32_t seed = 1; uint64_t sig = 0; bool started = false, stepped = false; uint32_t stepNo = 1; float lastDt = 1 / 60.f; double time = 0;
  uint64_t seen = 0;
  float h = 0, rho0 = 1, eps = 1, w0 = 0;   // ядро для текущего размера частиц
  // поверхность и спрайты
  uint64_t meshFrame = ~0ull; gpu::Buffer ring[gpu::FRAMES + 1]; uint32_t idxCount = 0; VkDeviceSize iOff = 0; int slot = -1; AABB box;
  std::vector<float> field; std::vector<int> cellV; std::vector<Vertex> verts; std::vector<uint32_t> idx; std::vector<float> ext; uint64_t extFrame = ~0ull; std::vector<uint32_t> spray;
  std::vector<float> hgt; int hx = 0, hz = 0; float hx0 = 0, hz0 = 0, hcell = 1, hcellR = 0;   // высота поверхности по столбцам (давление на тела)
};
static std::unordered_map<uint64_t, St> s_st;   // по Node::serial: у копии сцены в игре — своё состояние

static float frand(St& s) { s.seed = s.seed * 1664525u + 1013904223u; return (s.seed >> 8) * (1.f / 16777216.f); }
static void freeSt(St& s) { for (auto& b : s.ring) if (b.buf) { rnd::rtForget(b.buf); gpu::destroy(b); } }

// ядра SPH (Müller 2003): плотность — poly6, градиент давления — spiky
struct Ker {
  float h, h2, p6, sp;
  explicit Ker(float hh) : h(hh), h2(hh * hh), p6(315.f / (64.f * kPi * std::pow(hh, 9.f))), sp(-45.f / (kPi * std::pow(hh, 6.f))) {}
  float W(float r2) const { if (r2 >= h2) return 0; float t = h2 - r2; return p6 * t * t * t; }
  vec3 grad(vec3 r, float len) const { if (len >= h || len < 1e-9f) return vec3(); float t = h - len; return r * (sp * t * t / len); }
};
static void setupKernel(St& s, float d) {
  float h = 2 * d; if (std::fabs(s.h - h) < 1e-7f) return; s.h = h; Ker k(h);
  float rho = 0, gs = 0; vec3 gsum;
  for (int i = -2; i <= 2; i++) for (int j = -2; j <= 2; j++) for (int l = -2; l <= 2; l++) {
    vec3 r((float)i * d, (float)j * d, (float)l * d); float r2 = dot(r, r); rho += k.W(r2);
    if (r2 > 0) { vec3 g = k.grad(r, std::sqrt(r2)); gs += dot(g, g); gsum = gsum + g; } }
  s.rho0 = rho; s.w0 = k.W(0); s.eps = std::max(gs / (rho * rho), 1e-12f) * .2f;   // смягчение λ — доля от «решётки»: не зависит от размера частиц
}

static void addParticle(St& s, const Cfg& c, vec3 x, vec3 v, float life) {
  if ((int)s.x.size() >= c.maxN) return;
  s.x.push_back(x); s.v.push_back(v); s.age.push_back(0); s.life.push_back(life); s.heat.push_back(1);
}
static void removeAt(St& s, size_t i) {
  size_t L = s.x.size() - 1;
  if (i != L) { s.x[i] = s.x[L]; s.v[i] = s.v[L]; s.age[i] = s.age[L]; s.life[i] = s.life[L]; s.heat[i] = s.heat[L]; }
  s.x.pop_back(); s.v.pop_back(); s.age.pop_back(); s.life.pop_back(); s.heat.pop_back();
}
static uint64_t sigOf(const Cfg& c) {
  uint64_t h = 1469598103934665603ull; auto mixf = [&](float f) { uint32_t u; std::memcpy(&u, &f, 4); h = (h ^ u) * 1099511628211ull; };
  mixf(c.gas ? 1.f : 0.f); mixf(c.d); mixf((float)c.maxN); mixf(c.fill ? 1.f : 0.f); mixf(c.fillSize.x); mixf(c.fillSize.y); mixf(c.fillSize.z);
  mixf(c.fillOff.x); mixf(c.fillOff.y); mixf(c.fillOff.z); for (int i = 0; i < 16; i++) mixf(c.G.m[i]);
  return h;
}
static void initState(St& s, const Cfg& c, uint64_t serial) {
  s.x.clear(); s.v.clear(); s.age.clear(); s.life.clear(); s.heat.clear(); s.acc = 0; s.time = 0; s.stepNo++;
  s.seed = (uint32_t)(serial * 2654435761u) | 1u; s.started = true; s.sig = sigOf(c);
  if (!c.fill) return;
  // начальный объём: решётка с шагом d в осях узла (чуть сдвинута случайно — без идеальной симметрии)
  vec3 sz = c.fillSize; int nx = std::max(1, (int)(sz.x / c.d)), ny = std::max(1, (int)(sz.y / c.d)), nz = std::max(1, (int)(sz.z / c.d));
  for (int j = 0; j < ny; j++) for (int k = 0; k < nz; k++) for (int i = 0; i < nx; i++) {
    if ((int)s.x.size() >= c.maxN) return;
    vec3 l{(i + .5f) * c.d - sz.x * .5f, (j + .5f) * c.d - sz.y * .5f, (k + .5f) * c.d - sz.z * .5f};
    l = l + c.fillOff + vec3(frand(s) - .5f, frand(s) - .5f, frand(s) - .5f) * (c.d * .02f);
    addParticle(s, c, xformPoint(c.G, l), vec3(), 1e9f);
  }
}

// соседи: хеш-сетка с ячейкой h (сортировка подсчётом), до K соседей на частицу
static void neighbors(St& s, const std::vector<vec3>& P, float h) {
  size_t n = P.size(); uint32_t T = 64; while (T < n * 2) T <<= 1; float inv = 1 / h;
  auto cellKey = [&](int x, int y, int z) { return ((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u) & (T - 1); };
  s.key.resize(n); s.tStart.assign(T + 1, 0); s.order.resize(n);
  for (size_t i = 0; i < n; i++) { uint32_t k = cellKey((int)std::floor(P[i].x * inv), (int)std::floor(P[i].y * inv), (int)std::floor(P[i].z * inv)); s.key[i] = k; s.tStart[k + 1]++; }
  for (uint32_t t = 0; t < T; t++) s.tStart[t + 1] += s.tStart[t];
  { std::vector<uint32_t> fillp(s.tStart.begin(), s.tStart.end() - 1); for (size_t i = 0; i < n; i++) s.order[fillp[s.key[i]]++] = (uint32_t)i; }
  s.nb.resize(n * K); s.nbc.assign(n, 0); float h2 = h * h;
  jobs::parallelFor(n, 256, [&](size_t a, size_t b) {
    for (size_t i = a; i < b; i++) {
      int cx = (int)std::floor(P[i].x * inv), cy = (int)std::floor(P[i].y * inv), cz = (int)std::floor(P[i].z * inv);
      uint32_t seenK[27]; int ns = 0; uint32_t* out = &s.nb[i * K]; int cnt = 0;
      for (int dz = -1; dz <= 1; dz++) for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) {
        uint32_t k = cellKey(cx + dx, cy + dy, cz + dz); bool dup = false; for (int q = 0; q < ns; q++) if (seenK[q] == k) { dup = true; break; }
        if (dup) continue; seenK[ns++] = k;
        for (uint32_t t = s.tStart[k]; t < s.tStart[k + 1] && cnt < K; t++) { uint32_t j = s.order[t]; if (j == i) continue;
          vec3 r = P[i] - P[j]; if (dot(r, r) < h2) out[cnt++] = j; }
      }
      s.nbc[i] = (uint8_t)cnt;
    }
  });
}
// вихри без расхождения: у каждой составляющей нет зависимости от «своей» оси — поле не сжимает и не разрежает газ
static vec3 curlNoise(vec3 p, float t) {
  return {std::sin(p.y + t * .7f + 1.3f) * std::cos(p.z * 1.3f + t * .3f) + .5f * std::sin(p.z * 2.1f - t * .9f),
          std::sin(p.z + t * .5f + 2.1f) * std::cos(p.x * 1.1f - t * .4f) + .5f * std::sin(p.x * 1.9f + t * .8f),
          std::sin(p.x + t * .6f + .4f) * std::cos(p.y * .9f + t * .2f) + .5f * std::sin(p.y * 2.3f - t * .6f)};
}
static void containerClamp(const Cfg& c, const mat4& inv, vec3& p, float r) {
  vec3 l = xformPoint(inv, p), hb = c.boxSize * .5f - vec3(r);
  vec3 q{clampf(l.x, -hb.x, hb.x), clampf(l.y, -hb.y, hb.y), clampf(l.z, -hb.z, hb.z)};
  if (q.x != l.x || q.y != l.y || q.z != l.z) p = xformPoint(c.G, q);
}
static void buildHeights(St& s, const std::vector<vec3>& P, float d) {
  if (P.empty()) { s.hx = s.hz = 0; return; }
  float x0 = 1e30f, x1 = -1e30f, z0 = 1e30f, z1 = -1e30f; for (auto& p : P) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); z0 = std::min(z0, p.z); z1 = std::max(z1, p.z); }
  float cell = d; int nx = (int)((x1 - x0) / cell) + 1, nz = (int)((z1 - z0) / cell) + 1;
  while ((size_t)nx * nz > 262144) { cell *= 1.5f; nx = (int)((x1 - x0) / cell) + 1; nz = (int)((z1 - z0) / cell) + 1; }
  s.hx = nx; s.hz = nz; s.hx0 = x0; s.hz0 = z0; s.hcell = cell; s.hcellR = d * .5f;   // поверхность — на полчастицы выше верхних центров
  s.hgt.assign((size_t)nx * nz, -1e30f);
  for (auto& p : P) { int i = std::min(nx - 1, (int)((p.x - x0) / cell)), k = std::min(nz - 1, (int)((p.z - z0) / cell)); float& H = s.hgt[(size_t)k * nx + i]; H = std::max(H, p.y); }
  // под телом (лодка, ящик) воды сверху нет, а давление — как у воды вокруг на той же глубине: уровень берётся по соседним столбцам
  int R = std::min(32, std::max(2, (int)std::ceil(1.5f / cell))); std::vector<float> tmp(s.hgt.size());
  for (int k = 0; k < nz; k++) for (int i = 0; i < nx; i++) { float m = -1e30f; for (int q = std::max(0, i - R); q <= std::min(nx - 1, i + R); q++) m = std::max(m, s.hgt[(size_t)k * nx + q]); tmp[(size_t)k * nx + i] = m; }
  for (int k = 0; k < nz; k++) for (int i = 0; i < nx; i++) { float m = -1e30f; for (int q = std::max(0, k - R); q <= std::min(nz - 1, k + R); q++) m = std::max(m, tmp[(size_t)q * nx + i]); s.hgt[(size_t)k * nx + i] = m; }
}
static float depthAt(const St& s, vec3 p) {
  if (!s.hx) return 0; int i = (int)((p.x - s.hx0) / s.hcell), k = (int)((p.z - s.hz0) / s.hcell);
  if (i < 0 || k < 0 || i >= s.hx || k >= s.hz) return 0; float H = s.hgt[(size_t)k * s.hx + i]; return H > -1e29f ? std::max(H + s.hcellR - p.y, 0.f) : 0.f;
}

static void stepOne(Node* n, St& s, float dt, Solids* sol) {
  Cfg c = cfgOf(n);
  if (!s.started || (!s.stepped && s.sig != sigOf(c))) initState(s, c, n->serial);
  s.stepped = true; setupKernel(s, c.d);
  // источник
  if (c.src && n->b("emitting")) {
    s.acc += c.rate * dt; int k = 0;
    while (s.acc >= 1 && (int)s.x.size() < c.maxN && k++ < 4096) { s.acc -= 1;
      float a = frand(s) * 6.2831853f, r = c.srcR * std::sqrt(frand(s)); vec3 l = c.srcOff + vec3(std::cos(a) * r, (frand(s) - .5f) * c.d * .5f, std::sin(a) * r);
      vec3 vel = c.G.col(0) * c.srcVel.x + c.G.col(1) * c.srcVel.y + c.G.col(2) * c.srcVel.z; vel = vel + vec3(frand(s) - .5f, frand(s) - .5f, frand(s) - .5f) * (length(vel) * .04f + .02f);
      addParticle(s, c, xformPoint(c.G, l), vel, c.gas ? c.life * (1 - c.lifeRand * frand(s)) : 1e9f); }
    if ((int)s.x.size() >= c.maxN) s.acc = std::min(s.acc, 1.f);
  }
  size_t N = s.x.size(); s.time += dt; s.lastDt = dt; s.stepNo++;
  if (!N) return;
  int sub = std::min(4, std::max(1, (int)std::ceil(dt * 120.f - 1e-3f))); float h = dt / sub;
  Ker ker(s.h); const float r = c.d * .5f, mP = c.dens * c.d * c.d * c.d; mat4 inv = inverse(c.G);
  const int iters = c.gas ? 1 : 3; const float stiff = c.gas ? c.spread : 1.f, tension = c.gas ? 0.f : c.tension * .25f;
  // тела рядом
  AABB q; for (auto& x : s.x) q.add(x); q.lo = q.lo - vec3(c.d * 4 + 1); q.hi = q.hi + vec3(c.d * 4 + 1);
  bool useB = sol && c.bodies; if (useB) sol->begin(q);
  for (int ss = 0; ss < sub; ss++) {
    N = s.x.size(); s.p.resize(N); s.dp.resize(N); s.lam.resize(N); s.rho.resize(N); s.cb.assign(N, -1); s.cn.resize(N);
    // силы и предсказание
    // газ: вверх его несёт «всплытие» (тёплый), вниз — отрицательное всплытие (тяжёлый газ)
    vec3 g = c.gas ? vec3() : c.g * c.gscale; float coolK = std::exp(-c.cool * h), dragK = 1 - std::exp(-c.drag * h); float t = (float)s.time;
    jobs::parallelFor(N, 512, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) {
      vec3 v = s.v[i] + g * h;
      if (c.gas) { v = v + vec3(0, c.rise * s.heat[i], 0) * h + (c.wind - v) * dragK; if (c.turb > 0) v = v + curlNoise(s.x[i] * c.turbF, t) * (c.turb * h); s.heat[i] *= coolK; }
      float sp = length(v); if (sp > 40) v = v * (40 / sp);
      s.v[i] = v; s.p[i] = s.x[i] + v * h; } });
    neighbors(s, s.p, s.h);
    // плотность: ограничение «не плотнее покоя» (расталкивает, не слипается)
    for (int it = 0; it < iters; it++) {
      jobs::parallelFor(N, 256, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) {
        float rho = s.w0; vec3 gi; float g2 = 0; const uint32_t* nb = &s.nb[i * K];
        for (int k = 0; k < s.nbc[i]; k++) { vec3 rv = s.p[i] - s.p[nb[k]]; float r2 = dot(rv, rv); rho += ker.W(r2);
          vec3 gj = ker.grad(rv, std::sqrt(r2)) * (1 / s.rho0); g2 += dot(gj, gj); gi = gi + gj; }
        s.rho[i] = rho; float C = rho / s.rho0 - 1; if (C < 0) C = s.nbc[i] >= 3 && s.nbc[i] < 16 ? std::max(C, -.25f) * tension : 0.f;   // натяжение: только у поверхности (мало соседей) и слабое — внутри вода не «желе»
        s.lam[i] = -C / (g2 + dot(gi, gi) + s.eps); } });
      jobs::parallelFor(N, 256, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) {
        vec3 d; const uint32_t* nb = &s.nb[i * K];
        for (int k = 0; k < s.nbc[i]; k++) { uint32_t j = nb[k]; vec3 rv = s.p[i] - s.p[j]; d = d + ker.grad(rv, length(rv)) * (s.lam[i] + s.lam[j]); }
        d = d * (stiff / s.rho0); float L = length(d); if (L > c.d * .5f) d = d * (c.d * .5f / L);   // не больше полчастицы за проход
        s.dp[i] = d; } });
      for (size_t i = 0; i < N; i++) { s.p[i] = s.p[i] + s.dp[i]; if (c.box) containerClamp(c, inv, s.p[i], r); }
    }
    // столкновения с телами и обмен импульсом
    if (useB) {
      if (!c.gas) buildHeights(s, s.p, c.d);
      for (size_t i = 0; i < N; i++) {
        vec3 nn; float dep = 0; int b = -1;
        if (!sol->push(s.p[i], r + c.d * .25f, nn, dep, b)) continue;
        s.cb[i] = b; s.cn[i] = nn; float pen = dep - c.d * .25f;
        if (pen > 0) { s.p[i] = s.p[i] + nn * pen; s.x[i] = s.x[i] + nn * pen; }   // выталкивание из тела не разгоняет частицу (рождённые в стене не «выстреливают»)
        if (c.push > 0 && sol->movable(b)) {
          vec3 vb = sol->velocity(b, s.p[i]), vr = s.v[i] - vb; float vn = dot(vr, nn);
          float jd = mP * std::max(-vn, 0.f), jp = c.gas ? 0.f : c.dens * length(g) * depthAt(s, s.p[i]) * c.d * c.d * h;
          vec3 J = nn * (-std::max(jd, jp)) + (vr - nn * vn) * (mP * .1f);
          sol->impulse(b, J * c.push, s.p[i] - nn * r);
        }
      }
    }
    // скорость по сдвигу, вязкость, трение о тела
    float invH = 1 / h;
    jobs::parallelFor(N, 512, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) s.dp[i] = (s.p[i] - s.x[i]) * invH; } );
    jobs::parallelFor(N, 256, [&](size_t a, size_t b) { for (size_t i = a; i < b; i++) {
      vec3 v = s.dp[i];
      if (c.visc > 0 && s.nbc[i]) { vec3 acc; float ws = s.w0; const uint32_t* nb = &s.nb[i * K];
        for (int k = 0; k < s.nbc[i]; k++) { uint32_t j = nb[k]; vec3 rv = s.p[i] - s.p[j]; float w = ker.W(dot(rv, rv)); acc = acc + (s.dp[j] - s.dp[i]) * w; ws += w; }
        v = v + acc * (c.visc / ws); }
      s.v[i] = v; } });
    for (size_t i = 0; i < N; i++) {
      if (s.cb[i] >= 0 && sol) { vec3 vb = sol->velocity(s.cb[i], s.p[i]), vr = s.v[i] - vb, nn = s.cn[i]; float vn = dot(vr, nn); if (vn < 0) vr = vr - nn * vn;
        vec3 vt = vr - nn * dot(vr, nn); vr = vr - vt * c.friction; s.v[i] = vb + vr; }
      if (c.gas) s.v[i] = s.v[i] * (1 - std::min(.5f * h, 1.f));
      s.x[i] = s.p[i];
    }
    // возраст, уход
    for (size_t i = N; i-- > 0;) { s.age[i] += h;
      bool dead = !std::isfinite(s.x[i].x + s.x[i].y + s.x[i].z) || s.x[i].y < c.killY || s.age[i] >= s.life[i];
      if (dead) removeAt(s, i); }
    if (s.x.empty()) break;
  }
  if (useB) sol->end();
}

static uint64_t s_tick = 0;
static void gc() {
  for (auto it = s_st.begin(); it != s_st.end();) if (it->second.seen + 600 < s_tick) { freeSt(it->second); it = s_st.erase(it); } else ++it;
}
void step(Node* root, float dt, Solids* s) {
  if (!root || dt <= 0) return;
  s_tick = std::max(s_tick, meshes::frameNo());
  root->walk([&](Node* q) { if (q->freed || q->type != "Fluid3D") return; if (!s && q->i("medium") != 1) return;   // редактор: жидкость стоит в начальном объёме, газ идёт
    St& st = s_st[q->serial]; st.seen = s_tick;
    static const bool lg = getenv("QUANTA_FLUIDLOG") != nullptr; auto t0 = std::chrono::steady_clock::now();
    stepOne(q, st, std::min(dt, .05f), s);
    if (lg) { static double acc = 0; static int n = 0; acc += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      if (++n == 60) { logf("Жидкость: %.2f мс на шаг (%zu частиц)", acc / n, st.x.size()); acc = 0; n = 0; } } });
}
void restart(Node* n) { auto it = s_st.find(n->serial); if (it == s_st.end()) return; it->second.started = false; it->second.stepped = false; }
int count(Node* n) { auto it = s_st.find(n->serial); return it == s_st.end() ? 0 : (int)it->second.x.size(); }
int pour(Node* n, vec3 pos, vec3 vel, int amount, float radius) {
  St& s = s_st[n->serial]; Cfg c = cfgOf(n); if (!s.started) initState(s, c, n->serial);
  // решётка с шагом частицы — ближайшие к центру узлы (не плотнее покоя, иначе давление «взорвёт» облако)
  amount = std::max(0, std::min(amount, c.maxN - (int)s.x.size())); if (!amount) return 0;
  float need = c.d * std::cbrt(amount * 3.f / (4.f * kPi)) + c.d, R = std::max(radius, need); int k = (int)std::ceil(R / c.d);
  std::vector<std::pair<float, vec3>> pts;
  for (int z = -k; z <= k; z++) for (int y = -k; y <= k; y++) for (int x = -k; x <= k; x++) { vec3 o((float)x * c.d, (float)y * c.d, (float)z * c.d); float l2 = dot(o, o); if (l2 <= R * R) pts.push_back({l2, o}); }
  std::sort(pts.begin(), pts.end(), [](const std::pair<float, vec3>& a, const std::pair<float, vec3>& b) { return a.first < b.first; });
  int added = 0;
  for (auto& q : pts) { if (added >= amount) break; vec3 j = vec3(frand(s) - .5f, frand(s) - .5f, frand(s) - .5f) * (c.d * .05f);
    addParticle(s, c, pos + q.second + j, vel, c.gas ? c.life * (1 - c.lifeRand * frand(s)) : 1e9f); added++; }
  return added;
}
void forgetAll() { for (auto& e : s_st) freeSt(e.second); s_st.clear(); }

// ---------------- отрисовка ----------------
static float lin(float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); }
// поверхность жидкости: поле частиц на сетке → «surface nets» (вершина в каждой ячейке, где поле пересекает порог; четырёхугольник на каждое ребро)
static void buildSurface(St& s, float d) {
  s.verts.clear(); s.idx.clear(); size_t N = s.x.size(); if (!N) return;
  const float R = 2 * d, R2 = R * R, iso = .55f;
  // брызги: у частицы почти нет соседей — рисуется каплей (сферой), а не куском поверхности
  const bool sprayOK = s.stepped && s.nbc.size() == N; s.spray.clear();
  auto isSpray = [&](size_t i) { return sprayOK && s.nbc[i] < 3; };
  AABB b; size_t nIn = 0; for (size_t i = 0; i < N; i++) { if (isSpray(i)) { s.spray.push_back((uint32_t)i); continue; } b.add(s.x[i]); nIn++; }
  if (!nIn) return;
  b.lo = b.lo - vec3(R + d); b.hi = b.hi + vec3(R + d);
  float cell = d * .5f; vec3 ext = b.hi - b.lo;
  auto dims = [&](float cl, int& nx, int& ny, int& nz) { nx = (int)std::ceil(ext.x / cl) + 1; ny = (int)std::ceil(ext.y / cl) + 1; nz = (int)std::ceil(ext.z / cl) + 1; };
  int nx, ny, nz; dims(cell, nx, ny, nz);
  while ((size_t)nx * ny * nz > 2500000) { cell *= 1.25f; dims(cell, nx, ny, nz); }
  s.field.assign((size_t)nx * ny * nz, 0.f); float inv = 1 / cell;
  auto at = [&](int i, int j, int k) -> float& { return s.field[((size_t)k * ny + j) * nx + i]; };
  // раскладка по слоям z (каждый поток — свои слои: без гонок)
  int slabs = std::max(1, std::min(nz, jobs::threads() * 4)), per = (nz + slabs - 1) / slabs;
  jobs::parallelFor((size_t)slabs, 1, [&](size_t a, size_t bb) { for (size_t sl = a; sl < bb; sl++) {
    int z0 = (int)sl * per, z1 = std::min(nz, z0 + per);
    for (size_t p = 0; p < N; p++) { if (isSpray(p)) continue; vec3 l = (s.x[p] - b.lo) * inv; int k0 = std::max(z0, (int)std::ceil(l.z - R * inv)), k1 = std::min(z1 - 1, (int)std::floor(l.z + R * inv)); if (k0 > k1) continue;
      int i0 = std::max(0, (int)std::ceil(l.x - R * inv)), i1 = std::min(nx - 1, (int)std::floor(l.x + R * inv));
      int j0 = std::max(0, (int)std::ceil(l.y - R * inv)), j1 = std::min(ny - 1, (int)std::floor(l.y + R * inv));
      for (int k = k0; k <= k1; k++) { float dz = (k - l.z) * cell; for (int j = j0; j <= j1; j++) { float dy = (j - l.y) * cell, yz = dz * dz + dy * dy; if (yz >= R2) continue;
        for (int i = i0; i <= i1; i++) { float dx = (i - l.x) * cell, r2 = yz + dx * dx; if (r2 >= R2) continue; float t = 1 - r2 / R2; at(i, j, k) += t * t * t; } } } }
  } });
  // вершины ячеек
  int cx = nx - 1, cy = ny - 1, cz = nz - 1; s.cellV.assign((size_t)cx * cy * cz, -1);
  static const int E[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
  for (int k = 0; k < cz; k++) for (int j = 0; j < cy; j++) for (int i = 0; i < cx; i++) {
    float f[8]; int in = 0; for (int c = 0; c < 8; c++) { f[c] = at(i + (c & 1), j + ((c >> 1) & 1), k + ((c >> 2) & 1)); if (f[c] > iso) in++; }
    if (in == 0 || in == 8) continue;
    vec3 sum; int cnt = 0;
    for (auto& e : E) { float a = f[e[0]], bb = f[e[1]]; if ((a > iso) == (bb > iso)) continue; float t = (iso - a) / (bb - a);
      vec3 pa((float)(e[0] & 1), (float)((e[0] >> 1) & 1), (float)((e[0] >> 2) & 1)), pb((float)(e[1] & 1), (float)((e[1] >> 1) & 1), (float)((e[1] >> 2) & 1));
      sum = sum + pa + (pb - pa) * t; cnt++; }
    vec3 lp = sum * (1.f / cnt); vec3 wp = b.lo + (vec3((float)i, (float)j, (float)k) + lp) * cell;
    vec3 gr{(f[1] - f[0]) + (f[3] - f[2]) + (f[5] - f[4]) + (f[7] - f[6]), (f[2] - f[0]) + (f[3] - f[1]) + (f[6] - f[4]) + (f[7] - f[5]), (f[4] - f[0]) + (f[5] - f[1]) + (f[6] - f[2]) + (f[7] - f[3])};
    float gl = length(gr); vec3 nr = gl > 1e-8f ? gr * (-1 / gl) : vec3(0, 1, 0);
    Vertex v; v.px = wp.x; v.py = wp.y; v.pz = wp.z; v.nx = nr.x; v.ny = nr.y; v.nz = nr.z; v.u = wp.x * .25f; v.v = wp.z * .25f;
    s.cellV[((size_t)k * cy + j) * cx + i] = (int)s.verts.size(); s.verts.push_back(v);
  }
  auto cv = [&](int i, int j, int k) { return s.cellV[((size_t)k * cy + j) * cx + i]; };
  auto quad = [&](int a, int bq, int c, int dq) {
    if (a < 0 || bq < 0 || c < 0 || dq < 0) return;
    const Vertex &A = s.verts[a], &B = s.verts[bq], &C = s.verts[c];
    vec3 tn = cross(vec3(B.px - A.px, B.py - A.py, B.pz - A.pz), vec3(C.px - A.px, C.py - A.py, C.pz - A.pz)); vec3 vn(A.nx + B.nx + C.nx, A.ny + B.ny + C.ny, A.nz + B.nz + C.nz);
    if (dot(tn, vn) >= 0) { uint32_t t[6] = {(uint32_t)a, (uint32_t)bq, (uint32_t)c, (uint32_t)a, (uint32_t)c, (uint32_t)dq}; s.idx.insert(s.idx.end(), t, t + 6); }
    else { uint32_t t[6] = {(uint32_t)a, (uint32_t)c, (uint32_t)bq, (uint32_t)a, (uint32_t)dq, (uint32_t)c}; s.idx.insert(s.idx.end(), t, t + 6); } };
  for (int k = 1; k < cz; k++) for (int j = 1; j < cy; j++) for (int i = 0; i < cx; i++)   // рёбра вдоль x
    if ((at(i, j, k) > iso) != (at(i + 1, j, k) > iso)) quad(cv(i, j - 1, k - 1), cv(i, j, k - 1), cv(i, j, k), cv(i, j - 1, k));
  for (int k = 1; k < cz; k++) for (int j = 0; j < cy; j++) for (int i = 1; i < cx; i++)   // вдоль y
    if ((at(i, j, k) > iso) != (at(i, j + 1, k) > iso)) quad(cv(i - 1, j, k - 1), cv(i, j, k - 1), cv(i, j, k), cv(i - 1, j, k));
  for (int k = 0; k < cz; k++) for (int j = 1; j < cy; j++) for (int i = 1; i < cx; i++)   // вдоль z
    if ((at(i, j, k) > iso) != (at(i, j, k + 1) > iso)) quad(cv(i - 1, j - 1, k), cv(i, j - 1, k), cv(i, j, k), cv(i - 1, j, k));
  s.box = b;
}
static bool uploadSurface(St& s) {
  if (s.idx.empty()) return false;
  int slot = (int)(meshes::frameNo() % (gpu::FRAMES + 1)); gpu::Buffer& B = s.ring[slot];
  VkDeviceSize vb = s.verts.size() * sizeof(Vertex), io = (vb + 15) & ~(VkDeviceSize)15, need = io + s.idx.size() * 4;
  if (!B.buf || B.size < need) { if (B.buf) { rnd::rtForget(B.buf); gpu::destroy(B); }
    B = gpu::buffer(need + need / 2 + 4096, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true); if (!B.buf || !B.map) return false; }
  std::memcpy(B.map, s.verts.data(), vb); std::memcpy(B.map + io, s.idx.data(), s.idx.size() * 4);
  s.slot = slot; s.iOff = io; s.idxCount = (uint32_t)s.idx.size(); return true;
}

void draws(Node* n, const mat4& G, world::Frame& F) {
  (void)G; St& s = s_st[n->serial]; uint64_t fno = meshes::frameNo(); s.seen = std::max(s_tick, fno); s_tick = std::max(s_tick, fno);
  Cfg c = cfgOf(n);
  if (!s.started || (!s.stepped && s.sig != sigOf(c))) initState(s, c, n->serial);   // редактор: начальный объём следует за свойствами
  if ((fno & 255) == 0) gc();
  if (s.x.empty()) return;
  int look = n->i("render_mode");   // жидкость: 0 поверхность, 1 капли
  const bool surf = !c.gas && look == 0;
  if (surf) {
    if (s.meshFrame != fno) { s.meshFrame = fno; buildSurface(s, c.d); if (!uploadSurface(s)) s.idxCount = 0; }
    if (s.idxCount && s.slot >= 0) {
      rnd::Draw d; d.buf = s.ring[s.slot].buf; d.vOff = 0; d.iOff = s.iOff; d.count = s.idxCount; d.box = s.box; d.castShadow = n->b("cast_shadow");
      vec4 col = n->c("color"); rnd::Material& m = d.mat; m.albedo = {lin(col.x), lin(col.y), lin(col.z), col.w}; m.rough = n->f("roughness"); m.metal = 0;
      vec4 e = n->c("emission"); m.emission = vec3(lin(e.x), lin(e.y), lin(e.z)) * n->f("emission_energy");
      if (col.w < .99f) { m.flags = 16; m.refract = n->f("refraction"); m.kind = n->b("ripples") ? 1 : 0; }
      m.doubleSided = true;
      F.draws.push_back(d); F.drawNodes.push_back(n);
    }
    if (s.spray.empty()) return;
  }
  // капли (брызги у поверхности) и газ — частицы видеокарты с данными процессора
  size_t N = surf ? s.spray.size() : s.x.size();
  if (s.extFrame != fno) {   // раз за кадр: указатель уходит в рендер этого кадра (несколько видов — те же данные)
    s.extFrame = fno; s.ext.resize(N * 8);
    for (size_t k = 0; k < N; k++) { size_t i = surf ? s.spray[k] : k; float* o = &s.ext[k * 8]; o[0] = s.x[i].x; o[1] = s.x[i].y; o[2] = s.x[i].z; o[3] = s.age[i]; o[4] = s.v[i].x; o[5] = s.v[i].y; o[6] = s.v[i].z; o[7] = std::min(s.life[i], 1e6f); }
  }
  N = std::min(N, s.ext.size() / 8);
  AABB b; for (size_t i = 0; i < N; i++) b.add(vec3(s.ext[i * 8], s.ext[i * 8 + 1], s.ext[i * 8 + 2]));
  rnd::Emitter em; em.key = n->serial * 0x9E3779B97F4A7C15ull + 0xF1D; em.amount = (uint32_t)c.maxN; em.ext = s.ext.data(); em.extCount = (uint32_t)N;
  em.step = s.stepNo; em.gen = 1; em.dt = s.stepped ? s.lastDt : 0; em.time = (float)std::fmod(s.time, 3600.0); em.M = em.prevM = c.G; em.emitting = true; em.lifetime = c.gas ? c.life : 1e6f;
  em.seed = (uint32_t)(n->id * 2654435761u) | 1u; em.tex = 0; em.spin = c.gas ? .25f : 0; em.softness = c.gas ? .6f : .05f; em.lit = true;
  float grow = 0;
  if (c.gas) {
    em.mode = n->i("gas_look") == 1 ? 0 : 1; em.scale0 = n->f("size_start"); em.scale1 = n->f("size_end"); em.sizeRand = .3f;
    vec4 c0 = n->c("color_start"), c1 = n->c("color_end"); em.col0 = {lin(c0.x), lin(c0.y), lin(c0.z), c0.w}; em.col1 = {lin(c1.x), lin(c1.y), lin(c1.z), c1.w};
    em.emission = n->f("emission_energy"); grow = std::max(em.scale0, em.scale1);
  } else {
    em.mode = 2; em.scale0 = em.scale1 = surf ? c.d * .8f : c.d * 1.15f; vec4 col = n->c("color"); em.col0 = em.col1 = {lin(col.x), lin(col.y), lin(col.z), 1};
    em.emission = n->f("emission_energy"); grow = c.d;
    GpuMesh* m = meshes::get("pt_sphere", [] { return meshes::sphere(.5f, 1, 10, 6); }); if (m) em.mesh = {m->buf.buf, 0, m->iOff, m->count};
  }
  b.lo = b.lo - vec3(grow); b.hi = b.hi + vec3(grow); em.bounds = b;
  rnd::Draw d; d.count = 0; d.buf = em.mesh.buf; d.M = c.G; d.prevM = c.G; d.box = b; d.castShadow = false;
  vec4 col = n->c(c.gas ? "color_start" : "color"); d.mat.albedo = {lin(col.x), lin(col.y), lin(col.z), 1}; d.mat.rough = c.gas ? .8f : n->f("roughness");
  d.mat.emission = vec3(em.emission, em.emission, em.emission); d.mat.flags = 256;
  em.draw = (int)F.draws.size(); F.draws.push_back(d); F.drawNodes.push_back(n);
  F.emitters.push_back(em);
}
}
