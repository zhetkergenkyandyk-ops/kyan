#include "bvh.h"
#include <algorithm>
#include <cmath>

namespace bvh {
bool rayTri(vec3 ro, vec3 rd, vec3 a, vec3 b, vec3 c, float& t) {
  vec3 e1 = b - a, e2 = c - a, p = cross(rd, e2); float det = dot(e1, p); if (std::fabs(det) < 1e-12f) return false;
  float inv = 1 / det; vec3 s = ro - a; float u = dot(s, p) * inv; if (u < 0 || u > 1) return false;
  vec3 q = cross(s, e1); float v = dot(rd, q) * inv; if (v < 0 || u + v > 1) return false;
  t = dot(e2, q) * inv; return t > 0;
}

// разбиение пополам по самой длинной оси центров (nth_element): строится быстро даже для миллиона треугольников
void Tree::build(const vec3* p, const uint32_t* ix, uint32_t n) {
  pos = p; idx = ix; ntri = n; nodes.clear(); order.resize(n); box = AABB();
  if (!n) return;
  std::vector<vec3> cen(n); std::vector<AABB> tb(n);
  for (uint32_t t = 0; t < n; t++) { order[t] = t; vec3 a = v(t, 0), b = v(t, 1), c = v(t, 2); AABB bb; bb.add(a); bb.add(b); bb.add(c); tb[t] = bb; cen[t] = (a + b + c) * (1.f / 3.f); box.add(bb.lo); box.add(bb.hi); }
  nodes.reserve(n / 2 + 2);
  struct Job { int node; uint32_t first, count; };
  std::vector<Job> stack; nodes.push_back(N()); stack.push_back({0, 0, n});
  while (!stack.empty()) {
    Job j = stack.back(); stack.pop_back();
    AABB b, cb; for (uint32_t i = j.first; i < j.first + j.count; i++) { const AABB& q = tb[order[i]]; b.add(q.lo); b.add(q.hi); cb.add(cen[order[i]]); }
    N& nd = nodes[j.node]; nd.b = b; nd.first = j.first; nd.count = j.count;
    if (j.count <= 4) continue;
    vec3 ext = cb.hi - cb.lo; int ax = ext.x > ext.y ? (ext.x > ext.z ? 0 : 2) : (ext.y > ext.z ? 1 : 2);
    if (ext[ax] <= 0) continue;   // все центры в одной точке — лист
    uint32_t mid = j.first + j.count / 2;
    std::nth_element(order.begin() + j.first, order.begin() + mid, order.begin() + j.first + j.count, [&](uint32_t a, uint32_t c) { return cen[a][ax] < cen[c][ax]; });
    int l = (int)nodes.size(); nodes.push_back(N()); int r = (int)nodes.size(); nodes.push_back(N());
    nodes[j.node].l = l; nodes[j.node].r = r; nodes[j.node].count = 0;
    stack.push_back({r, mid, j.first + j.count - mid}); stack.push_back({l, j.first, mid - j.first});
  }
}

static inline bool slab(const AABB& b, vec3 ro, vec3 inv, float tmax, float& tn) {
  float t0 = 0, t1 = tmax;
  for (int i = 0; i < 3; i++) { float a = (b.lo[i] - ro[i]) * inv[i], c = (b.hi[i] - ro[i]) * inv[i]; if (a > c) std::swap(a, c);
    t0 = std::max(t0, a); t1 = std::min(t1, c); if (t0 > t1) return false; }
  tn = t0; return true;
}
bool Tree::ray(vec3 ro, vec3 rd, float tmax, float& tOut, uint32_t* triOut) const {
  if (nodes.empty()) return false;
  vec3 inv; for (int i = 0; i < 3; i++) inv[i] = 1.f / (std::fabs(rd[i]) < 1e-12f ? (rd[i] < 0 ? -1e-12f : 1e-12f) : rd[i]);
  float best = tmax; uint32_t bt = ~0u; float tn;
  if (!slab(nodes[0].b, ro, inv, best, tn)) return false;
  struct E { int n; float t; }; E st[64]; int sp = 0; st[sp++] = {0, tn};
  while (sp) {
    E e = st[--sp]; if (e.t > best) continue;
    const N& n = nodes[e.n];
    if (n.l < 0) {
      for (uint32_t i = n.first; i < n.first + n.count; i++) { uint32_t t = order[i]; float th;
        if (rayTri(ro, rd, v(t, 0), v(t, 1), v(t, 2), th) && th < best) { best = th; bt = t; } }
      continue;
    }
    float tl, tr; bool hl = slab(nodes[n.l].b, ro, inv, best, tl), hr = slab(nodes[n.r].b, ro, inv, best, tr);
    if (sp > 60) { if (hl) st[sp++] = {n.l, tl}; continue; }   // не бывает: глубина дерева ~ log2(n)
    if (hl && hr) { if (tl < tr) { st[sp++] = {n.r, tr}; st[sp++] = {n.l, tl}; } else { st[sp++] = {n.l, tl}; st[sp++] = {n.r, tr}; } }   // ближний — сверху стека
    else if (hl) st[sp++] = {n.l, tl}; else if (hr) st[sp++] = {n.r, tr};
  }
  if (bt == ~0u) return false;
  tOut = best; if (triOut) *triOut = bt; return true;
}
}
