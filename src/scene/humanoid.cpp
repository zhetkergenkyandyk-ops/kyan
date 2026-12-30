#include "humanoid.h"
#include <cmath>
#include <algorithm>

namespace humanoid {
// суставы в позе покоя (рост 1.8 м); слева — x < 0 (персонаж смотрит в −Z)
enum { HIP, SPINE, CHEST, HEAD, LUA, LFA, LHA, RUA, RFA, RHA, LTH, LSH, LFT, RTH, RSH, RFT };
static const int kParent[NB] = {-1, HIP, SPINE, CHEST, CHEST, LUA, LFA, CHEST, RUA, RFA, HIP, LTH, LSH, HIP, RTH, RSH};
static const vec3 kJoint[NB] = {
  {0, .95f, 0}, {0, 1.07f, 0}, {0, 1.27f, 0}, {0, 1.5f, 0},
  {-.2f, 1.44f, 0}, {-.23f, 1.16f, 0}, {-.245f, .9f, 0},
  {.2f, 1.44f, 0}, {.23f, 1.16f, 0}, {.245f, .9f, 0},
  {-.1f, .91f, 0}, {-.1f, .5f, 0}, {-.1f, .085f, 0},
  {.1f, .91f, 0}, {.1f, .5f, 0}, {.1f, .085f, 0}};

const vec3* restJoints() { return kJoint; }

static void append(MeshData& m, const MeshData& part, const mat4& X, int bone, vec3 col) {
  uint32_t base = (uint32_t)m.v.size();
  auto c8 = [](float x) { return (uint8_t)std::lround(std::min(std::max(x, 0.f), 1.f) * 255.f); };
  for (Vertex v : part.v) {
    vec3 p = xformPoint(X, {v.px, v.py, v.pz}), n = normalize(xformDir(X, {v.nx, v.ny, v.nz}));
    v.px = p.x; v.py = p.y; v.pz = p.z; v.nx = n.x; v.ny = n.y; v.nz = n.z;
    v.j[0] = (uint8_t)bone; v.j[1] = v.j[2] = v.j[3] = 0; v.w[0] = 255; v.w[1] = v.w[2] = v.w[3] = 0;
    v.col[0] = c8(col.x); v.col[1] = c8(col.y); v.col[2] = c8(col.z); v.col[3] = 255;
    m.v.push_back(v); m.box.add(p);
  }
  for (uint32_t i : part.i) m.i.push_back(base + i);
}
// капсула между двумя точками
static void limb(MeshData& m, vec3 a, vec3 b, float r, int bone, vec3 col) {
  vec3 d = b - a; float len = length(d); vec3 y = d / std::max(len, 1e-5f);
  vec3 x = std::fabs(y.y) > .9f ? normalize(cross({0, 0, 1}, y)) : normalize(cross({0, 1, 0}, y)); vec3 z = cross(x, y);
  mat4 X; X.m[0] = x.x; X.m[1] = x.y; X.m[2] = x.z; X.m[4] = y.x; X.m[5] = y.y; X.m[6] = y.z; X.m[8] = z.x; X.m[9] = z.y; X.m[10] = z.z;
  vec3 c = (a + b) * .5f; X.m[12] = c.x; X.m[13] = c.y; X.m[14] = c.z;
  append(m, meshes::capsule(r, len + 2 * r, 16, 6), X, bone, col);
}
// скруглённая «коробка» — сжатая сфера (мягкие формы манекена)
static void blob(MeshData& m, vec3 c, vec3 size, int bone, vec3 col) {
  mat4 X = translate(c) * scale(size * .5f); append(m, meshes::sphere(1, 2, 20, 10), X, bone, col);
}
// туловище — один гладкий «лофт» по эллиптическим кольцам; веса плавно переходят таз → живот → грудь
static void torso(MeshData& m, const Style& st) {
  struct Ring { float y, w, d, z; int col; };   // высота, ширина, глубина, сдвиг вперёд; col: 0 брюки, 1 кофта
  static const Ring R[] = {
    {.815f, 0, 0, 0, 0}, {.83f, .23f, .15f, .01f, 0}, {.87f, .33f, .2f, .008f, 0}, {.94f, .352f, .212f, .004f, 0}, {1.0f, .33f, .2f, 0, 0},
    {1.0f, .338f, .207f, 0, 1}, {1.09f, .305f, .192f, -.004f, 1}, {1.2f, .345f, .212f, -.008f, 1}, {1.31f, .39f, .228f, -.01f, 1},
    {1.39f, .405f, .212f, -.004f, 1}, {1.43f, .385f, .19f, 0, 1}, {1.455f, .32f, .16f, .004f, 1}, {1.475f, .17f, .1f, .006f, 1}, {1.482f, 0, 0, .006f, 1}};
  const int NR = (int)(sizeof R / sizeof R[0]), SEG = 28;
  auto c8 = [](float x) { return (uint8_t)std::lround(std::min(std::max(x, 0.f), 1.f) * 255.f); };
  auto sm = [](float a, float b, float x) { float t = std::min(std::max((x - a) / (b - a), 0.f), 1.f); return t * t * (3 - 2 * t); };
  // наклон профиля (da/dy, db/dy) по соседним кольцам другой высоты — для нормалей
  auto slope = [&](int i, int comp) {
    int lo = i, hi = i; while (lo > 0 && R[lo - 1].y == R[i].y) lo--; while (hi < NR - 1 && R[hi + 1].y == R[i].y) hi++;
    int a0 = lo > 0 ? lo - 1 : i, a1 = hi < NR - 1 ? hi + 1 : i; if (R[a1].y == R[a0].y) return 0.f;
    float va = comp ? R[a0].d : R[a0].w, vb = comp ? R[a1].d : R[a1].w; return (vb - va) * .5f / (R[a1].y - R[a0].y); };
  uint32_t base = (uint32_t)m.v.size();
  for (int i = 0; i < NR; i++) {
    const Ring& r = R[i]; float a = r.w * .5f, b = r.d * .5f, da = slope(i, 0), db = slope(i, 1);
    // кости: таз до пояса, дальше плавно — живот, грудь
    float wS = sm(.97f, 1.13f, r.y), wC = sm(1.15f, 1.3f, r.y); int j0, j1; float w1;
    if (wC <= 0) { j0 = 0; j1 = 1; w1 = wS; } else { j0 = 1; j1 = 2; w1 = wC; }
    vec3 col = r.col ? st.shirt : st.pants;
    for (int k = 0; k <= SEG; k++) {
      float th = k * 6.2831853f / SEG, c = std::cos(th), s = std::sin(th);
      Vertex v; v.px = a * c; v.py = r.y; v.pz = b * s + r.z;
      vec3 n = a < 1e-4f ? vec3(0, i == 0 ? -1.f : 1.f, 0) : normalize(vec3(c / std::max(a, 1e-4f), -(c * c * da / std::max(a, 1e-4f) + s * s * db / std::max(b, 1e-4f)), s / std::max(b, 1e-4f)));
      v.nx = n.x; v.ny = n.y; v.nz = n.z; v.u = (float)k / SEG; v.v = r.y;
      v.j[0] = (uint8_t)j0; v.j[1] = (uint8_t)j1; v.w[1] = c8(w1); v.w[0] = (uint8_t)(255 - v.w[1]); v.w[2] = v.w[3] = 0;
      v.col[0] = c8(col.x); v.col[1] = c8(col.y); v.col[2] = c8(col.z); v.col[3] = 255;
      m.v.push_back(v); m.box.add({v.px, v.py, v.pz});
    }
  }
  for (int i = 0; i + 1 < NR; i++) {
    // кольца одной высоты (шов цвета у пояса) соединяются узким уступом — получается ремень
    for (int k = 0; k < SEG; k++) {
      uint32_t a0 = base + i * (SEG + 1) + k, a1 = a0 + 1, b0 = a0 + SEG + 1, b1 = b0 + 1;
      m.i.insert(m.i.end(), {a0, b0, a1, a1, b0, b1});
    }
  }
}
MeshData mesh(const Style& s) {
  MeshData m; const vec3* J = kJoint;
  torso(m, s);
  limb(m, {0, 1.43f, .005f}, {0, 1.55f, .01f}, .052f, HEAD, s.skin);   // шея
  blob(m, {0, 1.655f, -.005f}, {.19f, .245f, .215f}, HEAD, s.skin);      // голова
  blob(m, {0, 1.648f, -.112f}, {.03f, .05f, .04f}, HEAD, s.skin);        // нос
  for (float sx : {-1.f, 1.f}) {
    blob(m, {sx * .041f, 1.682f, -.1f}, {.032f, .03f, .022f}, HEAD, {.02f, .02f, .025f});    // глаза — видно, куда смотрит
    blob(m, {sx * .097f, 1.655f, .005f}, {.025f, .055f, .038f}, HEAD, s.skin);              // уши
  }
  blob(m, {0, 1.705f, .018f}, {.212f, .2f, .23f}, HEAD, s.hair);         // волосы: макушка и затылок
  for (int side = 0; side < 2; side++) {
    int ua = side ? RUA : LUA, fa = side ? RFA : LFA, ha = side ? RHA : LHA, th = side ? RTH : LTH, sh = side ? RSH : LSH, ft = side ? RFT : LFT;
    blob(m, J[ua] + vec3(side ? -.02f : .02f, -.03f, 0), {.12f, .105f, .12f}, ua, s.shirt);   // плечо
    limb(m, J[ua], J[fa], .056f, ua, s.shirt);
    limb(m, J[fa], J[ha], .044f, fa, s.skin);
    blob(m, J[fa], {.1f, .1f, .1f}, fa, s.shirt * .92f);                    // манжета-локоть
    blob(m, J[ha] + vec3(0, -.07f, -.005f), {.065f, .14f, .09f}, ha, s.skin);   // кисть
    blob(m, J[ha] + vec3(side ? -.025f : .025f, -.045f, -.035f), {.03f, .07f, .03f}, ha, s.skin);   // большой палец
    limb(m, J[th], J[sh], .082f, th, s.pants);
    limb(m, J[sh], J[ft], .063f, sh, s.pants);
    blob(m, J[ft] + vec3(0, -.035f, -.055f), {.115f, .09f, .275f}, ft, s.shoes);
    blob(m, J[ft] + vec3(0, -.068f, -.06f), {.12f, .03f, .29f}, ft, s.shoes * .5f + vec3(.25f, .25f, .25f));   // подошва
  }
  return m;
}

// ---- позы: углы суставов (x — вперёд/назад, y — поворот, z — в стороны) ----
struct Pose { vec3 a[NB]; float bob = 0; };
static void addw(Pose& d, const Pose& p, float w) { if (w <= 0) return; for (int i = 0; i < NB; i++) d.a[i] += p.a[i] * w; d.bob += p.bob * w; }
static float sm(float a, float b, float x) { float t = std::min(std::max((x - a) / (b - a), 0.f), 1.f); return t * t * (3 - 2 * t); }
// руки опущены вдоль тела: небольшой отвод в стороны (левая рука — отрицательный угол z)
static void armsDown(Pose& p, float out) { p.a[LUA].z += -out; p.a[RUA].z += out; }
static Pose idle(float t) {
  Pose p; float b = std::sin(t * 1.8f);
  p.a[CHEST].x = .025f * b; p.a[SPINE].x = -.01f * b; armsDown(p, .1f + .015f * b);
  p.a[LFA].x = .12f; p.a[RFA].x = .12f; p.a[HIP].z = .025f * std::sin(t * .6f); p.a[SPINE].z = -.02f * std::sin(t * .6f);
  p.a[HEAD].y = .22f * std::sin(t * .37f) * sm(.3f, 1.f, std::sin(t * .21f)); p.a[HEAD].x = .04f * std::sin(t * .5f);
  p.a[LTH].x = .04f; p.a[LSH].x = -.07f; p.a[LFT].x = .03f; p.a[RTH].x = .04f; p.a[RSH].x = -.07f; p.a[RFT].x = .03f;
  p.bob = -.004f + .003f * b; return p;
}
static Pose gait(float ph, bool run) {
  Pose p; float w = ph * 6.2831853f, s = std::sin(w), c = std::cos(w);
  float th = run ? .78f : .42f, kn = run ? 1.55f : .95f, arm = run ? .62f : .32f;
  p.a[LTH].x = th * s; p.a[RTH].x = -th * s;
  auto knee = [&](float x) { return -(run ? .25f : .08f) - kn * std::pow(std::max(x, 0.f), 1.4f); };
  p.a[LSH].x = knee(c); p.a[RSH].x = knee(-c);
  p.a[LFT].x = -(p.a[LTH].x + p.a[LSH].x) * .75f; p.a[RFT].x = -(p.a[RTH].x + p.a[RSH].x) * .75f;
  p.a[LUA].x = -arm * s; p.a[RUA].x = arm * s; armsDown(p, run ? .14f : .09f);
  float el = run ? 1.35f : .22f; p.a[LFA].x = el + (run ? .25f : .2f) * std::max(-s, 0.f); p.a[RFA].x = el + (run ? .25f : .2f) * std::max(s, 0.f);
  p.a[HIP].y = (run ? .12f : .08f) * s; p.a[CHEST].y = -(run ? .2f : .12f) * s; p.a[HEAD].y = .06f * s;
  p.a[HIP].z = (run ? .03f : .04f) * std::cos(w * 2.f) * (s > 0 ? 1.f : -1.f) * 0.f;
  if (run) { p.a[SPINE].x = -.2f; p.a[CHEST].x = -.05f; p.a[HEAD].x = .18f; }
  p.bob = run ? (.045f * std::cos(w * 2.f) - .03f) : (.022f * std::cos(w * 2.f) - .012f);
  return p;
}
static Pose air(float vy) {
  Pose p; float up = sm(-1.f, 2.f, vy);   // взлёт → падение
  p.a[LTH].x = .55f + .25f * up; p.a[LSH].x = -.9f - .3f * up; p.a[RTH].x = .2f + .1f * up; p.a[RSH].x = -.5f - .2f * up;
  p.a[LFT].x = .25f; p.a[RFT].x = .2f;
  armsDown(p, .55f + .5f * (1 - up)); p.a[LUA].x = .5f * up; p.a[RUA].x = .5f * up; p.a[LFA].x = .5f; p.a[RFA].x = .5f;
  p.a[SPINE].x = -.08f; p.bob = -.02f; return p;
}
// присед с упором в землю: бёдра вперёд, голени назад, стопы ровно; таз опускается на (L1+L2)(1 − cos α)
static Pose crouch(float k) {
  Pose p; float al = .95f * k;
  p.a[LTH].x = al; p.a[RTH].x = al; p.a[LSH].x = -2 * al; p.a[RSH].x = -2 * al; p.a[LFT].x = al; p.a[RFT].x = al;
  p.a[SPINE].x = -.35f * k; p.a[HEAD].x = .25f * k; p.a[LUA].x = -.7f * k; p.a[RUA].x = -.7f * k; p.a[LFA].x = .3f * k; p.a[RFA].x = .3f * k; armsDown(p, .12f);
  p.bob = -.825f * (1 - std::cos(al)); return p;
}
static Pose wave(float t) {
  Pose p = idle(t); p.a[RUA].z = 2.55f; p.a[RUA].x = .15f; p.a[RFA].z = .35f * std::sin(t * 7.f); p.a[RFA].x = .25f; p.a[RHA].z = .2f * std::sin(t * 7.f + 1.f);
  p.a[HEAD].y = .1f; return p;
}
static Pose dance(float t) {
  Pose p; float w = t * 6.2831853f * 1.05f, s = std::sin(w), c = std::cos(w);
  p.a[HIP].z = .12f * s; p.a[SPINE].z = -.1f * s; p.a[CHEST].z = -.06f * s; p.a[HEAD].z = .08f * s; p.a[HIP].y = .2f * std::sin(w * .5f);
  p.a[LUA].z = -(1.3f + .5f * c); p.a[RUA].z = 1.3f - .5f * c; p.a[LFA].z = -.6f; p.a[RFA].z = .6f; p.a[LFA].x = .4f; p.a[RFA].x = .4f;
  p.a[LTH].x = .15f + .15f * std::max(s, 0.f); p.a[LSH].x = -.3f * std::max(s, 0.f) - .1f; p.a[RTH].x = .15f + .15f * std::max(-s, 0.f); p.a[RSH].x = -.3f * std::max(-s, 0.f) - .1f;
  p.bob = -.03f + .03f * std::fabs(c); return p;
}
void pose(int anim, float speed, float vy, float t, float dt, float& phase, mat4 out[NB]) {
  Pose P;
  if (anim == 0) {   // авто: по скорости и вертикальному движению
    if (std::fabs(vy) > 2.2f) P = air(vy);
    else {
      float wRun = sm(2.6f, 4.6f, speed), wMove = sm(.15f, .9f, speed), wWalk = wMove * (1 - wRun), wIdle = 1 - wMove;
      float cycle = 1.45f + (2.7f - 1.45f) * wRun;                 // длина цикла (два шага), м
      phase += dt * std::max(speed, .7f) / cycle; phase -= std::floor(phase);
      addw(P, idle(t), wIdle); addw(P, gait(phase, false), wWalk); addw(P, gait(phase, true), wMove * wRun);
    }
  } else if (anim == 1) P = idle(t);
  else if (anim == 2 || anim == 3) { phase += dt * (anim == 2 ? 1.3f / 1.45f : 4.f / 2.7f); phase -= std::floor(phase); P = gait(phase, anim == 3); }
  else if (anim == 4) {   // прыжок на месте: присед → полёт → приземление
    float c = std::fmod(t, 1.4f);
    if (c < .3f) P = crouch(sm(0, .3f, c));
    else if (c < 1.0f) { float u = (c - .3f) / .7f; P = air((1 - 2 * u) * 3.2f); P.bob += 4 * .4f * u * (1 - u); }
    else P = crouch(.8f * (1 - sm(1.0f, 1.4f, c)));
  }
  else if (anim == 5) P = wave(t);
  else P = dance(t);
  // глобальные матрицы костей: родитель × сдвиг сустава × поворот; кость = глобальная × обратная поза покоя
  mat4 G[NB];
  for (int i = 0; i < NB; i++) {
    vec3 a = P.a[i]; mat4 R = rotY(a.y) * rotX(a.x) * rotZ(a.z);
    vec3 off = kParent[i] < 0 ? kJoint[i] + vec3(0, P.bob, 0) : kJoint[i] - kJoint[kParent[i]];
    mat4 L = translate(off) * R;
    G[i] = kParent[i] < 0 ? L : G[kParent[i]] * L;
    out[i] = G[i] * translate(-kJoint[i]);
  }
}
}
