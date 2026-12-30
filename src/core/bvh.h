// Quanta: BVH по треугольникам — лучи (выбор мышью, перетаскивание на поверхность, бросание файлов) и запросы коробкой (физика).
// Дерево не хранит вершины: держит указатели на чужие массивы (сетка, модель, форма столкновений) — они должны жить дольше дерева.
#pragma once
#include "math.h"
#include <vector>
#include <cstdint>

namespace bvh {
struct Tree {
  struct N { AABB b; int l = -1, r = -1; uint32_t first = 0, count = 0; };   // лист: l < 0, треугольники order[first .. first+count)
  std::vector<N> nodes; std::vector<uint32_t> order; AABB box;
  const vec3* pos = nullptr; const uint32_t* idx = nullptr; uint32_t ntri = 0;   // idx == nullptr — треугольники подряд, по 3 вершины
  vec3 v(uint32_t t, int k) const { return pos[idx ? idx[t * 3 + k] : t * 3 + k]; }
  bool empty() const { return nodes.empty(); }
  void build(const vec3* p, const uint32_t* ix, uint32_t n);   // n — число треугольников
  // ближнее пересечение луча (обе стороны треугольника) не дальше tmax; t — в единицах rd (rd не обязан быть единичным)
  bool ray(vec3 ro, vec3 rd, float tmax, float& t, uint32_t* tri = nullptr) const;
  template <class F> void query(const AABB& q, F&& f) const {   // f(номер треугольника) для всех, чья коробка листа пересекает q
    if (nodes.empty()) return;
    int st[64]; int sp = 0; st[sp++] = 0;
    while (sp) { const N& n = nodes[st[--sp]]; if (!overlap(n.b, q)) continue;
      if (n.l < 0) { for (uint32_t i = n.first; i < n.first + n.count; i++) f(order[i]); } else if (sp < 62) { st[sp++] = n.l; st[sp++] = n.r; } }
  }
  static bool overlap(const AABB& a, const AABB& b) { return a.lo.x <= b.hi.x && a.hi.x >= b.lo.x && a.lo.y <= b.hi.y && a.hi.y >= b.lo.y && a.lo.z <= b.hi.z && a.hi.z >= b.lo.z; }
};
bool rayTri(vec3 ro, vec3 rd, vec3 a, vec3 b, vec3 c, float& t);   // Мёллер — Трумбор, обе стороны
}
