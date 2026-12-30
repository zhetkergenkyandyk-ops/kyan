#include "live_anim.h"
#include "world.h"
#include <algorithm>
#include <cmath>
#include <functional>

namespace live {
static float wave(double t, float seed) { return (float)(std::sin(t + seed) * .6 + std::sin(t * 2.31 + seed * 3.7) * .3 + std::sin(t * 4.79 + seed * 7.1) * .1); }
static vec3 noise(double t, float seed) { return {wave(t, seed + 1.3f), wave(t, seed + 4.1f), wave(t, seed + 7.7f)}; }

// пружина с подшагами (устойчива при любой частоте кадров)
static void spring(vec3& x, vec3& v, vec3 target, float stiff, float damp, float dt) {
  float fastest = std::max(std::sqrt(stiff), damp);
  int n = clampi((int)std::ceil(dt * std::max(240.f, fastest * 4)), 1, 200); float h = dt / n;
  for (int i = 0; i < n; i++) { v += ((target - x) * stiff - v * damp) * h; x += v * h; }
}
static vec3 limit(vec3 a, float m) { float l = length(a); return l > m && l > 1e-6f ? a * (m / l) : a; }
// мировой вектор → в оси матрицы (без масштаба)
static vec3 toLocal(const mat4& G, vec3 w) {
  vec3 r; for (int i = 0; i < 3; i++) { vec3 a = G.col(i); float l = length(a); r[i] = l > 1e-6f ? dot(w, a) / l : 0; }
  return r;
}
static vec3 stretchY(float sy) { sy = clampf(sy, .35f, 2.2f); float side = 1 / std::sqrt(sy); return {side, sy, side}; }   // объём сохраняется

void kick(State& s, vec3 velocity) { s.kv += velocity; }

void step(Node* n, State& s, float dt) {
  s.dPos = {0, 0, 0}; s.dRot = {0, 0, 0}; s.sMul = {1, 1, 1};
  Node* P = n->parent; if (!P || !P->spatial()) return;
  if (!n->b("active")) { s.init = false; s.k = s.kv = vec3(0, 0, 0); return; }
  dt = clampf(dt, 0, .1f);
  mat4 G = P->global(); vec3 pos = G.pos();
  float stiff = std::max(n->f("stiffness"), 1.f), damp = std::max(n->f("damping"), 0.f);
  if (!s.init || length(pos - s.x) > 6.f) {   // первый кадр или телепорт
    if (!s.init) { s.t = 0; s.seed = n->b("random_phase") ? (float)((n->serial * 2654435761u) % 6283) * .001f : 0.f; }
    s.init = true; s.x = pos; s.v = {0, 0, 0};
  }
  spring(s.x, s.v, pos, stiff, damp, dt);
  spring(s.k, s.kv, vec3(0, 0, 0), stiff, damp, dt);
  s.t += dt;

  int style = n->i("style"); float A = n->f("amount"), speed = n->f("speed");
  double ph = n->f("phase") + s.seed; double tau = s.t * speed * TAU + ph;
  vec3 world = s.k;                 // добавка в мировых координатах
  vec3 rot(0, 0, 0), scl(1, 1, 1);
  const float D = PI / 180;
  switch (style) {
    case FLOAT:
      world.y += std::sin((float)std::fmod(tau * .5, (double)TAU)) * .25f * A;
      rot = {wave(tau * .31, s.seed) * 5 * D * A, 0, wave(tau * .23, s.seed + 1.7f) * 5 * D * A}; break;
    case BREATHE: scl = stretchY(1 + (float)std::sin(tau * .4) * .05f * A); break;
    case HOP: {
      double u = s.t * speed + ph / TAU; u -= std::floor(u);
      if (u < .7) { float a = (float)(u / .7); world.y += 4 * a * (1 - a) * .8f * A; scl = stretchY(1 + .18f * A * std::fabs(std::sin(a * TAU))); }
      else { float w = (float)((u - .7) / .3); scl = stretchY(1 - .3f * A * std::sin(w * PI)); }
      break; }
    case SWAY: rot = {wave(tau * .27, s.seed + 2.f) * 4 * D * A, 0, wave(tau * .4, s.seed) * 9 * D * A}; break;
    case JITTER: world += noise(tau * 3, s.seed) * (.05f * A); rot = noise(tau * 3, s.seed + 11) * (3 * D * A); break;
    case JELLY: {
      vec3 lag = limit(s.x - pos, 1.5f) + s.k;
      vec3 l = toLocal(G, lag);
      scl = stretchY(1 - lag.y * .9f * A);
      rot = {clampf(l.z * .5f * A, -.7f, .7f), 0, clampf(-l.x * .5f * A, -.7f, .7f)};
      world = vec3(0, 0, 0); break; }
    case INERTIA: world = (limit(s.x - pos, 3.f) + s.k) * A; break;
    case CUSTOM: {
      float a = std::sin((float)std::fmod(tau, (double)TAU)), b = std::cos((float)std::fmod(tau, (double)TAU));
      world += n->v3("position_amplitude") * (a * A);
      rot = n->v3("rotation_amplitude") * (b * A);
      vec3 sa = n->v3("scale_amplitude"); for (int i = 0; i < 3; i++) scl[i] = std::max(1 + sa[i] * a * A, .01f); break; }
  }
  s.dRot = rot; s.sMul = scl;
  // сдвиг — в оси того, внутри кого лежит родитель (свойство position задано в них)
  Node* PP = P->parent;
  if (PP && PP->spatial()) s.dPos = xformDir(inverse(PP->global()), world); else s.dPos = world;
  // растяжение не должно топить объект в полу: низ остаётся на месте
  if (n->b("keep_bottom") && scl.y != 1) {
    AABB b = world::localBox(P);
    if (b.valid()) s.dPos.y += b.lo.y * P->v3("scale").y * (1 - scl.y);
  }
}

void Layer::apply(Node* n, const State& s, std::unordered_map<const Node*, mat4>* interp) {
  Node* P = n->parent; if (!P || !P->spatial()) return;
  bool moved = s.dPos.x != 0 || s.dPos.y != 0 || s.dPos.z != 0, turned = s.dRot.x != 0 || s.dRot.y != 0 || s.dRot.z != 0,
       scaled = s.sMul.x != 1 || s.sMul.y != 1 || s.sMul.z != 1;
  if (!moved && !turned && !scaled) return;
  if (interp) { auto it = interp->find(P); if (it != interp->end()) {   // физика рисуется по промежуточной матрице — добавка идёт поверх неё
    mat4 M = it->second * eulerTRS(vec3(0, 0, 0), s.dRot, s.sMul); M.m[12] += s.dPos.x; M.m[13] += s.dPos.y; M.m[14] += s.dPos.z; it->second = M; return; } }
  static const char* key[3] = {"position", "rotation", "scale"};
  Saved sv; sv.node = P;
  for (int i = 0; i < 3; i++) { auto it = P->p.find(key[i]); sv.had[i] = it != P->p.end(); if (sv.had[i]) sv.val[i] = it->second; }
  if (moved) P->set("position", Var::Vec3(P->v3("position") + s.dPos));
  if (turned) P->set("rotation", Var::Vec3(P->v3("rotation") + s.dRot));
  if (scaled) { vec3 c = P->v3("scale"); P->set("scale", Var::Vec3({c.x * s.sMul.x, c.y * s.sMul.y, c.z * s.sMul.z})); }
  saved.push_back(sv);
}
void Layer::restore() {
  static const char* key[3] = {"position", "rotation", "scale"};
  for (size_t j = saved.size(); j-- > 0;) {
    Saved& sv = saved[j];
    for (int i = 0; i < 3; i++) { if (sv.had[i]) sv.node->p[key[i]] = sv.val[i]; else { auto it = sv.node->p.find(key[i]); if (it != sv.node->p.end()) sv.node->p.erase(it); } }
    sv.node->tver++; sv.node->mark();
  }
  saved.clear();
}

// ---- предпросмотр в редакторе ----
static std::unordered_map<uint64_t, State> s_preview;
static bool wantsPreview(const Node* n) { return n->type == "LiveAnimation3D" && !n->freed && n->b("preview") && n->b("active"); }
void previewStep(Node* root, float dt) {
  if (!root) return;
  root->walk([&](Node* n) { if (n->type != "LiveAnimation3D") return;
    if (!wantsPreview(n)) { s_preview.erase(n->id); return; }
    step(n, s_preview[n->id], dt); });
}
void previewApply(Node* root, Layer& layer) {
  if (!root) return;
  root->walk([&](Node* n) { if (!wantsPreview(n)) return; auto it = s_preview.find(n->id); if (it != s_preview.end()) layer.apply(n, it->second); });
}
const State* previewState(uint64_t id) { auto it = s_preview.find(id); return it == s_preview.end() ? nullptr : &it->second; }
bool previewActive(Node* root) { bool any = false; if (root) root->walk([&](Node* n) { if (wantsPreview(n)) any = true; }); return any; }
void previewReset() { s_preview.clear(); }
}
