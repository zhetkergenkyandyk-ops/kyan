// Quanta: столкновения выпуклых форм. Любая форма — «ядро» с опорной функцией и радиус скругления, поэтому пара форм
// решается одним и тем же кодом: расстояние — GJK, глубокое проникновение — EPA, точки касания — отсечение опорных граней.
#pragma once
#include "../core/math.h"
#include "../core/bvh.h"
#include <memory>
#include <vector>

struct Node;
namespace phys {
struct m3 { vec3 c[3]; vec3 operator*(vec3 v) const { return c[0] * v.x + c[1] * v.y + c[2] * v.z; } };   // 3×3 по столбцам
inline m3 m3diag(vec3 d) { return {{{d.x, 0, 0}, {0, d.y, 0}, {0, 0, d.z}}}; }
inline m3 m3T(const m3& a) { return {{{a.c[0].x, a.c[1].x, a.c[2].x}, {a.c[0].y, a.c[1].y, a.c[2].y}, {a.c[0].z, a.c[1].z, a.c[2].z}}}; }
inline m3 operator*(const m3& a, const m3& b) { return {{a * b.c[0], a * b.c[1], a * b.c[2]}}; }
inline m3 operator+(const m3& a, const m3& b) { return {{a.c[0] + b.c[0], a.c[1] + b.c[1], a.c[2] + b.c[2]}}; }
inline m3 operator*(const m3& a, float k) { return {{a.c[0] * k, a.c[1] * k, a.c[2] * k}}; }
inline m3 m3outer(vec3 a, vec3 b) { return {{a * b.x, a * b.y, a * b.z}}; }                                 // a·bᵀ
inline m3 m3inv(const m3& a) {   // вырожденная — нулевая
  vec3 x = cross(a.c[1], a.c[2]), y = cross(a.c[2], a.c[0]), z = cross(a.c[0], a.c[1]); float d = dot(a.c[0], x);
  return std::fabs(d) < 1e-20f ? m3diag({}) : m3T({{x / d, y / d, z / d}});
}
inline m3 rotOf(const mat4& R) { return {{R.col(0), R.col(1), R.col(2)}}; }
inline mat4 rigid(const m3& R, vec3 p) { mat4 r; for (int c = 0; c < 3; c++) for (int k = 0; k < 3; k++) r.m[c * 4 + k] = R.c[c][k]; r.m[12] = p.x; r.m[13] = p.y; r.m[14] = p.z; return r; }
inline mat4 rigidInv(const mat4& R) { m3 t = m3T(rotOf(R)); return rigid(t, -(t * R.pos())); }          // обратная к повороту со сдвигом

struct TriMesh {                       // треугольники с BVH (по 3 вершины, в осях тела); после build() не меняется
  std::vector<vec3> v; bvh::Tree tree; AABB box;
  void build() { tree.build(v.data(), nullptr, (uint32_t)v.size() / 3); box = tree.box; }
};
struct Hull {                          // выпуклая оболочка в осях тела (масштаб учтён)
  struct Face { vec3 n; int first, count; };
  std::vector<vec3> v, core; std::vector<Face> f; std::vector<int> idx;   // core — вершины, сдвинутые внутрь на радиус скругления
  float cr = 0, vol = 0; vec3 com; m3 I;   // I — инерция единичной массы относительно com
  bool build(std::vector<vec3> pts, int maxVerts = 64);
};
struct Shape {
  int type = 0;                        // 0 коробка, 1 сфера, 2 капсула (ось Y), 3 цилиндр (ось Y), 4 треугольники, 5 выпуклая оболочка
  mat4 L, R;                           // положение и поворот (без масштаба): относительно тела и в мире
  vec3 half{.5f, .5f, .5f}; float r = .5f, h = 2;   // размеры с учётом масштаба
  AABB box; std::shared_ptr<TriMesh> tm; std::shared_ptr<Hull> hull; Node* node = nullptr;
  bool round() const { return type >= 1 && type <= 3; }
};
vec3 closestSeg(vec3 a, vec3 b, vec3 p);
inline AABB grow(AABB b, float m) { b.lo -= vec3(m); b.hi += vec3(m); return b; }
inline bool boxHit(const AABB& a, const AABB& b) { return bvh::Tree::overlap(a, b); }
struct Contact { vec3 p, n; float s; };   // точка, нормаль от A к B, расстояние (минус — проникновение)

void fitBox(Shape& s);                    // коробка формы в мире
void unitInertia(const Shape& s, float& vol, vec3& com, m3& I);   // объём, центр и инерция единичной массы в осях формы
// точки касания A с B не дальше margin; B может быть сеткой. hint — нормаль прошлого шага (быстрее сходится)
// Возвращает зазор, меньше которого формы точно не сближены (0 — неизвестен): пока они сдвинулись меньше, искать заново не нужно
float collide(const Shape& A, const Shape& B, float margin, std::vector<Contact>& out, vec3 hint = {});
bool deepest(const Shape& A, const Shape& B, vec3& n, float& depth);          // самое глубокое касание: нормаль от B к A, глубина > 0
// форма A летит на d: доля пути до касания с B (0 — уже касается), нормаль от B к A и точка
bool castShape(const Shape& A, vec3 d, const Shape& B, float& t, vec3& n, vec3& p);
bool castRay(vec3 o, vec3 d, const Shape& B, float& t, vec3& n);              // то же для луча
}
