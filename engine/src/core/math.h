// Волнорез Native — математика: векторы, матрицы (столбцами, как в GLSL), кватернионы
#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>

constexpr float PI = 3.14159265358979f, TAU = 6.28318530717959f;

struct vec2 { float x = 0, y = 0; vec2() {} vec2(float a, float b) : x(a), y(b) {} };
struct vec3 {
  float x = 0, y = 0, z = 0;
  vec3() {}
  vec3(float a) : x(a), y(a), z(a) {}
  vec3(float a, float b, float c) : x(a), y(b), z(c) {}
  float& operator[](int i) { return (&x)[i]; }
  float operator[](int i) const { return (&x)[i]; }
};
struct vec4 {
  float x = 0, y = 0, z = 0, w = 0;
  vec4() {}
  vec4(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
  vec4(const vec3& v, float d) : x(v.x), y(v.y), z(v.z), w(d) {}
  vec3 xyz() const { return {x, y, z}; }
  float& operator[](int i) { return (&x)[i]; }
  float operator[](int i) const { return (&x)[i]; }
};
inline vec2 operator+(vec2 a, vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline vec2 operator-(vec2 a, vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline vec2 operator*(vec2 a, float k) { return {a.x * k, a.y * k}; }
inline vec3 operator+(vec3 a, vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline vec3 operator-(vec3 a, vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline vec3 operator-(vec3 a) { return {-a.x, -a.y, -a.z}; }
inline vec3 operator*(vec3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline vec3 operator*(float k, vec3 a) { return {a.x * k, a.y * k, a.z * k}; }
inline vec3 operator*(vec3 a, vec3 b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
inline vec3 operator/(vec3 a, float k) { return {a.x / k, a.y / k, a.z / k}; }
inline vec3& operator+=(vec3& a, vec3 b) { a.x += b.x; a.y += b.y; a.z += b.z; return a; }
inline vec3& operator-=(vec3& a, vec3 b) { a.x -= b.x; a.y -= b.y; a.z -= b.z; return a; }
inline vec3& operator*=(vec3& a, float k) { a.x *= k; a.y *= k; a.z *= k; return a; }
inline vec4 operator+(vec4 a, vec4 b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
inline vec4 operator*(vec4 a, float k) { return {a.x * k, a.y * k, a.z * k, a.w * k}; }
inline float dot(vec3 a, vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float dot(vec4 a, vec4 b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
inline vec3 cross(vec3 a, vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(vec3 a) { return std::sqrt(dot(a, a)); }
inline float length(vec2 a) { return std::sqrt(a.x * a.x + a.y * a.y); }
inline vec3 normalize(vec3 a) { float l = length(a); return l > 1e-8f ? a / l : vec3(0, 1, 0); }
inline int clampi(int x, int a, int b) { return x < a ? a : x > b ? b : x; }
inline float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
inline float saturate(float v) { return clampf(v, 0.f, 1.f); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline vec3 lerp(vec3 a, vec3 b, float t) { return a + (b - a) * t; }
inline float sstep(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0.f, 1.f); return t * t * (3 - 2 * t); }
inline float wrapAngle(float a) { while (a > PI) a -= TAU; while (a < -PI) a += TAU; return a; }
inline float hypot2(float a, float b) { return std::sqrt(a * a + b * b); }

struct quat {
  float x = 0, y = 0, z = 0, w = 1;
  quat() {}
  quat(float a, float b, float c, float d) : x(a), y(b), z(c), w(d) {}
  static quat axisAngle(vec3 ax, float a) { float s = std::sin(a * .5f); return {ax.x * s, ax.y * s, ax.z * s, std::cos(a * .5f)}; }
};
inline quat operator*(quat a, quat b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline quat conj(quat q) { return {-q.x, -q.y, -q.z, q.w}; }
inline quat qnorm(quat q) { float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); if (l < 1e-8f) return {}; return {q.x / l, q.y / l, q.z / l, q.w / l}; }
inline vec3 rotate(quat q, vec3 v) { vec3 u{q.x, q.y, q.z}; vec3 t = cross(u, v) * 2.f; return v + t * q.w + cross(u, t); }
inline quat nlerp(quat a, quat b, float t) {
  float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; float s = d < 0 ? -1.f : 1.f;
  return qnorm({a.x + (b.x * s - a.x) * t, a.y + (b.y * s - a.y) * t, a.z + (b.z * s - a.z) * t, a.w + (b.w * s - a.w) * t});
}
inline quat slerp(quat a, quat b, float t) {
  float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; float s = 1;
  if (d < 0) { d = -d; s = -1; }
  if (d > .9995f) return nlerp(a, b, t);
  float th = std::acos(d), sn = std::sin(th), wa = std::sin((1 - t) * th) / sn, wb = std::sin(t * th) / sn * s;
  return {a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb};
}

// mat4: m[столбец*4+строка], как в OpenGL
struct mat4 {
  float m[16];
  mat4() { for (int i = 0; i < 16; i++) m[i] = (i % 5 == 0) ? 1.f : 0.f; }
  static mat4 zero() { mat4 r; for (float& v : r.m) v = 0; return r; }
  float& operator()(int r, int c) { return m[c * 4 + r]; }
  float operator()(int r, int c) const { return m[c * 4 + r]; }
  vec3 pos() const { return {m[12], m[13], m[14]}; }
  vec3 col(int c) const { return {m[c * 4], m[c * 4 + 1], m[c * 4 + 2]}; }
};
inline mat4 operator*(const mat4& a, const mat4& b) {
  mat4 r = mat4::zero();
  for (int c = 0; c < 4; c++)
    for (int k = 0; k < 4; k++) {
      float bk = b.m[c * 4 + k];
      for (int rr = 0; rr < 4; rr++) r.m[c * 4 + rr] += a.m[k * 4 + rr] * bk;
    }
  return r;
}
inline vec4 operator*(const mat4& a, vec4 v) {
  return {a.m[0] * v.x + a.m[4] * v.y + a.m[8] * v.z + a.m[12] * v.w, a.m[1] * v.x + a.m[5] * v.y + a.m[9] * v.z + a.m[13] * v.w,
          a.m[2] * v.x + a.m[6] * v.y + a.m[10] * v.z + a.m[14] * v.w, a.m[3] * v.x + a.m[7] * v.y + a.m[11] * v.z + a.m[15] * v.w};
}
inline vec3 xformPoint(const mat4& a, vec3 v) { vec4 r = a * vec4(v, 1); return {r.x, r.y, r.z}; }
inline vec3 xformDir(const mat4& a, vec3 v) { vec4 r = a * vec4(v, 0); return {r.x, r.y, r.z}; }
inline mat4 translate(vec3 t) { mat4 r; r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r; }
inline mat4 scale(vec3 s) { mat4 r; r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z; return r; }
inline mat4 fromQuat(quat q) {
  mat4 r; float x = q.x, y = q.y, z = q.z, w = q.w;
  r.m[0] = 1 - 2 * (y * y + z * z); r.m[1] = 2 * (x * y + z * w); r.m[2] = 2 * (x * z - y * w);
  r.m[4] = 2 * (x * y - z * w); r.m[5] = 1 - 2 * (x * x + z * z); r.m[6] = 2 * (y * z + x * w);
  r.m[8] = 2 * (x * z + y * w); r.m[9] = 2 * (y * z - x * w); r.m[10] = 1 - 2 * (x * x + y * y);
  return r;
}
inline mat4 TRS(vec3 t, quat q, vec3 s) {
  mat4 r = fromQuat(q);
  for (int i = 0; i < 3; i++) { r.m[i] *= s.x; r.m[4 + i] *= s.y; r.m[8 + i] *= s.z; }
  r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z; return r;
}
// поворот вокруг вертикали: вперёд = (sin yaw, 0, cos yaw), как в JS-движке
inline mat4 rotY(float a) { mat4 r; float c = std::cos(a), s = std::sin(a); r.m[0] = c; r.m[2] = -s; r.m[8] = s; r.m[10] = c; return r; }
inline mat4 rotX(float a) { mat4 r; float c = std::cos(a), s = std::sin(a); r.m[5] = c; r.m[6] = s; r.m[9] = -s; r.m[10] = c; return r; }
inline mat4 rotZ(float a) { mat4 r; float c = std::cos(a), s = std::sin(a); r.m[0] = c; r.m[1] = s; r.m[4] = -s; r.m[5] = c; return r; }
inline mat4 transpose(const mat4& a) { mat4 r; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) r.m[i * 4 + j] = a.m[j * 4 + i]; return r; }
mat4 inverse(const mat4& a);
// камера: правая система, смотрит в −Z вида. Обратный Z (ближе = 1, бесконечность = 0), glClipControl(LOWER_LEFT, ZERO_TO_ONE)
inline mat4 perspectiveRevZ(float fovy, float aspect, float zn) {
  float f = 1.f / std::tan(fovy * .5f); mat4 r = mat4::zero();
  r.m[0] = f / aspect; r.m[5] = f; r.m[11] = -1; r.m[14] = zn; return r;
}
inline mat4 orthoZO(float l, float rr, float b, float t, float n, float f) {   // глубина 0..1 (для теней — обычный Z)
  mat4 r; r.m[0] = 2 / (rr - l); r.m[5] = 2 / (t - b); r.m[10] = -1 / (f - n); r.m[12] = -(rr + l) / (rr - l); r.m[13] = -(t + b) / (t - b); r.m[14] = -n / (f - n); return r;
}
inline mat4 lookAt(vec3 eye, vec3 at, vec3 up) {
  vec3 f = normalize(at - eye), s = normalize(cross(f, up)), u = cross(s, f); mat4 r;
  r.m[0] = s.x; r.m[4] = s.y; r.m[8] = s.z; r.m[1] = u.x; r.m[5] = u.y; r.m[9] = u.z; r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
  r.m[12] = -dot(s, eye); r.m[13] = -dot(u, eye); r.m[14] = dot(f, eye); return r;
}
quat quatFromMat(const mat4& m);   // поворот из матрицы (масштаб снимается)

// базис из направления вперёд f и подсказки «вверх»: x — вправо, y — вверх, z — вперёд
inline mat4 basisFromForward(vec3 f, vec3 upHint, vec3 p, float s) {
  f = normalize(f); vec3 r = cross(upHint, f); if (length(r) < 1e-4f) r = {1, 0, 0}; r = normalize(r); vec3 u = cross(f, r); mat4 m;
  m.m[0] = r.x * s; m.m[1] = r.y * s; m.m[2] = r.z * s; m.m[4] = u.x * s; m.m[5] = u.y * s; m.m[6] = u.z * s; m.m[8] = f.x * s; m.m[9] = f.y * s; m.m[10] = f.z * s;
  m.m[12] = p.x; m.m[13] = p.y; m.m[14] = p.z; return m;
}

struct AABB { vec3 lo{1e30f}, hi{-1e30f}; void add(vec3 p) { lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)}; hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)}; } bool valid() const { return lo.x <= hi.x; } };

struct Frustum {
  vec4 pl[6];
  void fromVP(const mat4& vp);        // для обратного Z: ближняя плоскость z≤w, дальняя — нет
  bool sphere(vec3 c, float r) const { for (int i = 0; i < 5; i++) if (pl[i].x * c.x + pl[i].y * c.y + pl[i].z * c.z + pl[i].w < -r) return false; return true; }
  bool box(const AABB& b) const;
};
