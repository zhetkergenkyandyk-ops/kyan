// Привязки Lua 5.4. Каждый объект со скриптом получает своё окружение (_ENV): переменные скрипта — поля объекта,
// свойства объекта доступны просто по имени (position, velocity, text…), методы — тоже (get_node(), queue_free()…).
#include "../scene/auto_char.h"
#include "lua_api.h"
#include "audio.h"
#include "behaviors.h"
#include "../scene/particles.h"
#include "../scene/fluid.h"
#include "../core/util.h"
#include "../platform/app.h"
#include <cstring>
#include <algorithm>
#include <unordered_map>
#include <chrono>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}

using game::Runtime;
namespace lapi {
static char K_R, K_API, K_NODES, K_SIG, K_ENVMT, K_EXPORT, K_TREE, K_MODULES, K_SCENES;
static const char* NODE_MT = "Quanta.Node";
static const char* VEC_MT = "Quanta.Vec";
static const char* EVENT_MT = "Quanta.InputEvent";
static const char* SCENE_MT = "Quanta.PackedScene";
static const char* TREE_MT = "Quanta.SceneTree";

static Runtime* RT(lua_State* L) { lua_rawgetp(L, LUA_REGISTRYINDEX, &K_R); Runtime* r = (Runtime*)lua_touserdata(L, -1); lua_pop(L, 1); return r; }
static Runtime* needRT(lua_State* L) { Runtime* r = RT(L); if (!r) luaL_error(L, "недоступно вне запущенной игры"); return r; }
static Node* lookup(lua_State* L, uint64_t id) { Runtime* r = RT(L); if (!r) return nullptr; auto it = r->nodes.find(id); return it == r->nodes.end() || it->second->freed ? nullptr : it->second; }

// ---------------- векторы и цвет ----------------
struct LVec { float v[4]; int n, kind; uint64_t node; char prop[48]; };   // kind: 2 Vector2, 3 Vector3, 4 Color
static LVec* toVec(lua_State* L, int i) { return (LVec*)luaL_testudata(L, i, VEC_MT); }
static LVec* pushVec(lua_State* L, int kind, vec4 v, uint64_t node = 0, const char* prop = nullptr) {
  LVec* p = (LVec*)lua_newuserdatauv(L, sizeof(LVec), 0); p->v[0] = v.x; p->v[1] = v.y; p->v[2] = v.z; p->v[3] = v.w; p->n = kind == 4 ? 4 : kind; p->kind = kind;
  p->node = node; p->prop[0] = 0; if (prop) { strncpy(p->prop, prop, sizeof p->prop - 1); p->prop[sizeof p->prop - 1] = 0; }
  luaL_setmetatable(L, VEC_MT); return p;
}
static void push3(lua_State* L, vec3 v) { pushVec(L, 3, vec4(v, 0)); }
static void push2(lua_State* L, vec2 v) { pushVec(L, 2, {v.x, v.y, 0, 0}); }
static vec4 vv(const LVec* p) { return {p->v[0], p->v[1], p->v[2], p->v[3]}; }
static vec3 check3(lua_State* L, int i) { LVec* p = toVec(L, i); if (!p) luaL_typeerror(L, i, "Vector3"); return {p->v[0], p->v[1], p->v[2]}; }
static vec3 opt3(lua_State* L, int i, vec3 d) { return lua_isnoneornil(L, i) ? d : check3(L, i); }
static vec2 check2(lua_State* L, int i) { LVec* p = toVec(L, i); if (!p) luaL_typeerror(L, i, "Vector2"); return {p->v[0], p->v[1]}; }
static vec4 hexColor(const char* s) {
  std::string h = s; if (!h.empty() && h[0] == '#') h = h.substr(1); unsigned v = (unsigned)strtoul(h.c_str(), nullptr, 16);
  if (h.size() == 6) return {((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f, 1};
  if (h.size() == 8) return {((v >> 24) & 255) / 255.f, ((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f};
  return {1, 1, 1, 1};
}
static void setNodeVar(lua_State* L, Node* n, const std::string& key, const Var& v);
static void writeBack(lua_State* L, LVec* p) {
  if (!p->node) return; Node* n = lookup(L, p->node); if (!n) return;
  Var v = p->kind == 2 ? Var::Vec2(p->v[0], p->v[1]) : p->kind == 3 ? Var::Vec3({p->v[0], p->v[1], p->v[2]}) : Var::Color(vv(p));
  setNodeVar(L, n, p->prop, v);
}
static int compIndex(const LVec* p, const char* k) {
  if (!k[0] || k[1]) return -1;
  switch (k[0]) { case 'x': case 'r': return 0; case 'y': case 'g': return 1; case 'z': case 'b': return p->n >= 3 ? 2 : -1; case 'w': case 'a': return p->n >= 4 ? 3 : -1; }
  return -1;
}
static int vecMethod(lua_State* L, const char* name);
static int vec_index(lua_State* L) {
  LVec* p = toVec(L, 1);
  if (lua_type(L, 2) == LUA_TNUMBER) { int i = (int)lua_tointeger(L, 2) - 1; if (i >= 0 && i < p->n) lua_pushnumber(L, p->v[i]); else lua_pushnil(L); return 1; }
  const char* k = luaL_checkstring(L, 2); int c = compIndex(p, k); if (c >= 0) { lua_pushnumber(L, p->v[c]); return 1; }
  if (p->kind == 4 && !strcmp(k, "h")) { vec4 q = vv(p); float mx = std::max(q.x, std::max(q.y, q.z)), mn = std::min(q.x, std::min(q.y, q.z)), d = mx - mn, h = 0;
    if (d > 0) { if (mx == q.x) h = std::fmod((q.y - q.z) / d, 6.f); else if (mx == q.y) h = (q.z - q.x) / d + 2; else h = (q.x - q.y) / d + 4; } h /= 6; if (h < 0) h += 1; lua_pushnumber(L, h); return 1; }
  return vecMethod(L, k);
}
static int vec_newindex(lua_State* L) {
  LVec* p = toVec(L, 1); int c = -1;
  if (lua_type(L, 2) == LUA_TNUMBER) c = (int)lua_tointeger(L, 2) - 1; else c = compIndex(p, luaL_checkstring(L, 2));
  if (c < 0 || c >= p->n) return luaL_error(L, "у %s нет поля %s", p->kind == 2 ? "Vector2" : p->kind == 3 ? "Vector3" : "Color", lua_tostring(L, 2));
  p->v[c] = (float)luaL_checknumber(L, 3); writeBack(L, p); return 0;
}
static int vec_tostring(lua_State* L) {
  LVec* p = toVec(L, 1); char b[160];
  if (p->kind == 2) snprintf(b, sizeof b, "(%g, %g)", p->v[0], p->v[1]);
  else if (p->kind == 3) snprintf(b, sizeof b, "(%g, %g, %g)", p->v[0], p->v[1], p->v[2]);
  else snprintf(b, sizeof b, "(%g, %g, %g, %g)", p->v[0], p->v[1], p->v[2], p->v[3]);
  lua_pushstring(L, b); return 1;
}
static int vec_concat(lua_State* L) { luaL_tolstring(L, 1, nullptr); luaL_tolstring(L, 2, nullptr); lua_concat(L, 2); return 1; }
static int arith(lua_State* L, int op) {
  LVec* a = toVec(L, 1); LVec* b = toVec(L, 2); LVec* t = a ? a : b; vec4 r;
  auto get = [&](int i, int k) -> float { LVec* q = toVec(L, i); if (q) return q->v[k]; return (float)luaL_checknumber(L, i); };
  for (int k = 0; k < 4; k++) { float x = get(1, k), y = get(2, k); (&r.x)[k] = op == 0 ? x + y : op == 1 ? x - y : op == 2 ? x * y : (y != 0 ? x / y : 0); }
  if (!a || !b) { (void)0; }
  pushVec(L, t->kind, r); return 1;
}
static int vec_add(lua_State* L) { return arith(L, 0); }
static int vec_sub(lua_State* L) { return arith(L, 1); }
static int vec_mul(lua_State* L) { return arith(L, 2); }
static int vec_div(lua_State* L) { return arith(L, 3); }
static int vec_unm(lua_State* L) { LVec* a = toVec(L, 1); vec4 v = vv(a); pushVec(L, a->kind, {-v.x, -v.y, -v.z, a->kind == 4 ? v.w : -v.w}); return 1; }
static int vec_eq(lua_State* L) { LVec* a = toVec(L, 1); LVec* b = toVec(L, 2); bool e = a && b && a->n == b->n; if (e) for (int i = 0; i < a->n; i++) if (a->v[i] != b->v[i]) e = false; lua_pushboolean(L, e); return 1; }
static int vec_len(lua_State* L) { LVec* a = toVec(L, 1); lua_pushinteger(L, a->n); return 1; }

static vec3 V3(LVec* p) { return {p->v[0], p->v[1], p->v[2]}; }
static float vlen(LVec* p) { float s = 0; for (int i = 0; i < p->n; i++) s += p->v[i] * p->v[i]; return std::sqrt(s); }
static int vm_length(lua_State* L) { lua_pushnumber(L, vlen(toVec(L, 1))); return 1; }
static int vm_length_squared(lua_State* L) { float l = vlen(toVec(L, 1)); lua_pushnumber(L, l * l); return 1; }
static int vm_normalized(lua_State* L) { LVec* a = toVec(L, 1); float l = vlen(a); vec4 v = vv(a); if (l > 1e-12f) v = v * (1 / l); pushVec(L, a->kind, v); return 1; }
static int vm_dot(lua_State* L) { LVec* a = toVec(L, 1); LVec* b = toVec(L, 2); if (!b) return luaL_typeerror(L, 2, "вектор"); float s = 0; for (int i = 0; i < a->n; i++) s += a->v[i] * b->v[i]; lua_pushnumber(L, s); return 1; }
static int vm_cross(lua_State* L) { LVec* a = toVec(L, 1); if (a->kind == 2) { vec2 b = check2(L, 2); lua_pushnumber(L, a->v[0] * b.y - a->v[1] * b.x); return 1; } push3(L, cross(V3(a), check3(L, 2))); return 1; }
static int vm_distance_to(lua_State* L) { LVec* a = toVec(L, 1); LVec* b = toVec(L, 2); if (!b) return luaL_typeerror(L, 2, "вектор"); float s = 0; for (int i = 0; i < a->n; i++) s += (a->v[i] - b->v[i]) * (a->v[i] - b->v[i]); lua_pushnumber(L, std::sqrt(s)); return 1; }
static int vm_distance_squared_to(lua_State* L) { LVec* a = toVec(L, 1); LVec* b = toVec(L, 2); if (!b) return luaL_typeerror(L, 2, "вектор"); float s = 0; for (int i = 0; i < a->n; i++) s += (a->v[i] - b->v[i]) * (a->v[i] - b->v[i]); lua_pushnumber(L, s); return 1; }
static int vm_direction_to(lua_State* L) { LVec* a = toVec(L, 1); LVec* b = toVec(L, 2); if (!b) return luaL_typeerror(L, 2, "вектор"); vec4 d = vv(b) + vv(a) * -1; float l = 0; for (int i = 0; i < a->n; i++) l += (&d.x)[i] * (&d.x)[i]; l = std::sqrt(l); pushVec(L, a->kind, l > 1e-12f ? d * (1 / l) : d); return 1; }
static int vm_lerp(lua_State* L) { LVec* a = toVec(L, 1); LVec* b = toVec(L, 2); if (!b) return luaL_typeerror(L, 2, "вектор"); float t = (float)luaL_checknumber(L, 3); pushVec(L, a->kind, vv(a) + (vv(b) + vv(a) * -1) * t); return 1; }
static int vm_move_toward(lua_State* L) { LVec* a = toVec(L, 1); LVec* b = toVec(L, 2); if (!b) return luaL_typeerror(L, 2, "вектор"); float d = (float)luaL_checknumber(L, 3);
  vec4 df = vv(b) + vv(a) * -1; float l = 0; for (int i = 0; i < a->n; i++) l += (&df.x)[i] * (&df.x)[i]; l = std::sqrt(l);
  pushVec(L, a->kind, l <= d || l < 1e-9f ? vv(b) : vv(a) + df * (d / l)); return 1; }
static int vm_abs(lua_State* L) { LVec* a = toVec(L, 1); vec4 v = vv(a); pushVec(L, a->kind, {std::fabs(v.x), std::fabs(v.y), std::fabs(v.z), std::fabs(v.w)}); return 1; }
static int vm_floor(lua_State* L) { LVec* a = toVec(L, 1); vec4 v = vv(a); pushVec(L, a->kind, {std::floor(v.x), std::floor(v.y), std::floor(v.z), std::floor(v.w)}); return 1; }
static int vm_ceil(lua_State* L) { LVec* a = toVec(L, 1); vec4 v = vv(a); pushVec(L, a->kind, {std::ceil(v.x), std::ceil(v.y), std::ceil(v.z), std::ceil(v.w)}); return 1; }
static int vm_round(lua_State* L) { LVec* a = toVec(L, 1); vec4 v = vv(a); pushVec(L, a->kind, {std::round(v.x), std::round(v.y), std::round(v.z), std::round(v.w)}); return 1; }
static int vm_sign(lua_State* L) { LVec* a = toVec(L, 1); vec4 v = vv(a); auto sg = [](float x) { return (float)((x > 0) - (x < 0)); }; pushVec(L, a->kind, {sg(v.x), sg(v.y), sg(v.z), sg(v.w)}); return 1; }
static int vm_limit_length(lua_State* L) { LVec* a = toVec(L, 1); float m = (float)luaL_optnumber(L, 2, 1); float l = vlen(a); vec4 v = vv(a); if (l > m && l > 0) v = v * (m / l); pushVec(L, a->kind, v); return 1; }
static int vm_rotated(lua_State* L) {
  LVec* a = toVec(L, 1);
  if (a->kind == 2) { float an = (float)luaL_checknumber(L, 2), c = std::cos(an), s = std::sin(an); push2(L, {a->v[0] * c - a->v[1] * s, a->v[0] * s + a->v[1] * c}); return 1; }
  vec3 ax = normalize(check3(L, 2)); float an = (float)luaL_checknumber(L, 3); push3(L, rotate(quat::axisAngle(ax, an), V3(a))); return 1;
}
static int vm_angle_to(lua_State* L) { LVec* a = toVec(L, 1); LVec* b = toVec(L, 2); if (!b) return luaL_typeerror(L, 2, "вектор");
  if (a->kind == 2) { lua_pushnumber(L, std::atan2(a->v[0] * b->v[1] - a->v[1] * b->v[0], a->v[0] * b->v[0] + a->v[1] * b->v[1])); return 1; }
  vec3 x = V3(a), y = V3(b); lua_pushnumber(L, std::atan2(length(cross(x, y)), dot(x, y))); return 1; }
static int vm_angle(lua_State* L) { LVec* a = toVec(L, 1); lua_pushnumber(L, std::atan2(a->v[1], a->v[0])); return 1; }
static int vm_slide(lua_State* L) { LVec* a = toVec(L, 1); vec3 n = check3(L, 2); vec3 v = V3(a); push3(L, v - n * dot(v, n)); return 1; }
static int vm_bounce(lua_State* L) { LVec* a = toVec(L, 1); vec3 n = check3(L, 2); vec3 v = V3(a); push3(L, v - n * (2 * dot(v, n))); return 1; }
static int vm_reflect(lua_State* L) { LVec* a = toVec(L, 1); vec3 n = check3(L, 2); vec3 v = V3(a); push3(L, n * (2 * dot(v, n)) - v); return 1; }
static int vm_project(lua_State* L) { LVec* a = toVec(L, 1); vec3 b = check3(L, 2); float bb = dot(b, b); push3(L, bb > 0 ? b * (dot(V3(a), b) / bb) : vec3(0, 0, 0)); return 1; }
static int vm_is_zero_approx(lua_State* L) { LVec* a = toVec(L, 1); bool z = true; for (int i = 0; i < a->n; i++) if (std::fabs(a->v[i]) > 1e-5f) z = false; lua_pushboolean(L, z); return 1; }
static int vm_is_equal_approx(lua_State* L) { LVec* a = toVec(L, 1); LVec* b = toVec(L, 2); bool z = b != nullptr; if (b) for (int i = 0; i < a->n; i++) if (std::fabs(a->v[i] - b->v[i]) > 1e-5f) z = false; lua_pushboolean(L, z); return 1; }
static int vm_copy(lua_State* L) { LVec* a = toVec(L, 1); pushVec(L, a->kind, vv(a)); return 1; }
static int vm_unpack(lua_State* L) { LVec* a = toVec(L, 1); for (int i = 0; i < a->n; i++) lua_pushnumber(L, a->v[i]); return a->n; }
static int vm_orthogonal(lua_State* L) { LVec* a = toVec(L, 1); push2(L, {a->v[1], -a->v[0]}); return 1; }
static int vm_clamp(lua_State* L) { LVec* a = toVec(L, 1); LVec* lo = toVec(L, 2); LVec* hi = toVec(L, 3); if (!lo || !hi) return luaL_error(L, "clamp(min, max): нужны векторы"); vec4 v = vv(a);
  for (int i = 0; i < a->n; i++) (&v.x)[i] = clampf((&v.x)[i], lo->v[i], hi->v[i]); pushVec(L, a->kind, v); return 1; }
static int cm_darkened(lua_State* L) { LVec* a = toVec(L, 1); float k = (float)luaL_checknumber(L, 2); pushVec(L, 4, {a->v[0] * (1 - k), a->v[1] * (1 - k), a->v[2] * (1 - k), a->v[3]}); return 1; }
static int cm_lightened(lua_State* L) { LVec* a = toVec(L, 1); float k = (float)luaL_checknumber(L, 2); pushVec(L, 4, {a->v[0] + (1 - a->v[0]) * k, a->v[1] + (1 - a->v[1]) * k, a->v[2] + (1 - a->v[2]) * k, a->v[3]}); return 1; }
static int cm_inverted(lua_State* L) { LVec* a = toVec(L, 1); pushVec(L, 4, {1 - a->v[0], 1 - a->v[1], 1 - a->v[2], a->v[3]}); return 1; }
static int cm_to_html(lua_State* L) { LVec* a = toVec(L, 1); char b[16]; auto c = [](float x) { return (int)std::lround(clampf(x, 0, 1) * 255); };
  snprintf(b, sizeof b, "%02x%02x%02x%02x", c(a->v[0]), c(a->v[1]), c(a->v[2]), c(a->v[3])); lua_pushstring(L, b); return 1; }
struct VM { const char* name; lua_CFunction f; int kinds; const char *sig, *desc; };   // kinds: бит 2 — Vector2, 3 — Vector3, 4 — Color
static const VM s_vm[] = {   // имя, функция, у кого есть (бит 2 — Vector2, 3 — Vector3, 4 — Color), подпись и описание для подсказок
  {"length", vm_length, 12, "length()", "Длина вектора."},
  {"length_squared", vm_length_squared, 12, "length_squared()", "Длина в квадрате: быстрее, если нужно только сравнить."},
  {"normalized", vm_normalized, 12, "normalized()", "То же направление с длиной 1."},
  {"dot", vm_dot, 12, "dot(вектор)", "Скалярное произведение: 1 — в одну сторону, 0 — под прямым углом, −1 — навстречу (для длины 1)."},
  {"cross", vm_cross, 12, "cross(вектор)", "Вектор, перпендикулярный обоим."},
  {"distance_to", vm_distance_to, 12, "distance_to(точка)", "Расстояние до точки."},
  {"distance_squared_to", vm_distance_squared_to, 12, "distance_squared_to(точка)", "Расстояние в квадрате: быстрее, если нужно только сравнить."},
  {"direction_to", vm_direction_to, 12, "direction_to(точка)", "Направление на точку, длина 1."},
  {"lerp", vm_lerp, 28, "lerp(к, доля)", "Плавный переход: доля 0 — сам вектор, 1 — «к»."},
  {"move_toward", vm_move_toward, 12, "move_toward(к, шаг)", "Приблизиться к точке не больше чем на шаг."},
  {"abs", vm_abs, 12, "abs()", "Каждое число без знака."},
  {"floor", vm_floor, 12, "floor()", "Округлить каждое число вниз."},
  {"ceil", vm_ceil, 12, "ceil()", "Округлить каждое число вверх."},
  {"round", vm_round, 12, "round()", "Округлить каждое число."},
  {"sign", vm_sign, 12, "sign()", "Знак каждого числа: −1, 0 или 1."},
  {"limit_length", vm_limit_length, 12, "limit_length(длина = 1)", "Укоротить, если длиннее."},
  {"rotated", vm_rotated, 12, "rotated(ось, угол)", "Повернуть вокруг оси, угол в радианах (у Vector2 — только угол)."},
  {"angle_to", vm_angle_to, 12, "angle_to(вектор)", "Угол между векторами, рад."},
  {"angle", vm_angle, 4, "angle()", "Угол вектора к оси X, рад."},
  {"slide", vm_slide, 8, "slide(нормаль)", "Скольжение вдоль поверхности."},
  {"bounce", vm_bounce, 8, "bounce(нормаль)", "Отскок от поверхности."},
  {"reflect", vm_reflect, 8, "reflect(нормаль)", "Отражение от плоскости."},
  {"project", vm_project, 8, "project(вектор)", "Проекция на другой вектор."},
  {"is_zero_approx", vm_is_zero_approx, 12, "is_zero_approx()", "Почти ноль?"},
  {"is_equal_approx", vm_is_equal_approx, 28, "is_equal_approx(другой)", "Почти равны?"},
  {"copy", vm_copy, 28, "copy()", "Независимая копия."},
  {"duplicate", vm_copy, 28, "duplicate()", "То же, что copy()."},
  {"unpack", vm_unpack, 28, "unpack()", "Числа по отдельности: local x, y, z = v:unpack()."},
  {"orthogonal", vm_orthogonal, 4, "orthogonal()", "Перпендикуляр."},
  {"clamp", vm_clamp, 12, "clamp(мин, макс)", "Ограничить каждое число."},
  {"darkened", cm_darkened, 16, "darkened(доля)", "Темнее: 0 — без изменений, 1 — чёрный."},
  {"lightened", cm_lightened, 16, "lightened(доля)", "Светлее: 0 — без изменений, 1 — белый."},
  {"inverted", cm_inverted, 16, "inverted()", "Обратный цвет."},
  {"to_html", cm_to_html, 16, "to_html(с_прозрачностью = true)", "Строка вида ff8800ff."},
};
static int vecMethod(lua_State* L, const char* name) {
  LVec* p = toVec(L, 1);
  for (auto& m : s_vm) if (!strcmp(m.name, name) && (m.kinds & (1 << p->kind))) { lua_pushcfunction(L, m.f); return 1; }
  lua_pushnil(L); return 1;
}
static float numOr(lua_State* L, int i, float d) { return lua_isnoneornil(L, i) ? d : (float)luaL_checknumber(L, i); }
static int new_vec3(lua_State* L) { int b = lua_istable(L, 1) ? 2 : 1;   // Vector3(x, y, z) и Vector3.new(...)
  if (LVec* s = toVec(L, b)) { pushVec(L, 3, vv(s)); return 1; }
  float x = numOr(L, b, 0); pushVec(L, 3, {x, numOr(L, b + 1, lua_isnoneornil(L, b + 1) && !lua_isnoneornil(L, b) ? x : 0), numOr(L, b + 2, lua_isnoneornil(L, b + 2) && !lua_isnoneornil(L, b) && lua_isnoneornil(L, b + 1) ? x : 0), 0}); return 1; }
static int new_vec2(lua_State* L) { int b = lua_istable(L, 1) ? 2 : 1; if (LVec* s = toVec(L, b)) { pushVec(L, 2, vv(s)); return 1; }
  float x = numOr(L, b, 0); pushVec(L, 2, {x, numOr(L, b + 1, lua_isnoneornil(L, b + 1) && !lua_isnoneornil(L, b) ? x : 0), 0, 0}); return 1; }
static int new_color(lua_State* L) { int b = lua_istable(L, 1) ? 2 : 1;
  if (lua_type(L, b) == LUA_TSTRING) { vec4 c = hexColor(lua_tostring(L, b)); if (!lua_isnoneornil(L, b + 1)) c.w = (float)luaL_checknumber(L, b + 1); pushVec(L, 4, c); return 1; }
  if (LVec* s = toVec(L, b)) { vec4 c = vv(s); if (!lua_isnoneornil(L, b + 1)) c.w = (float)luaL_checknumber(L, b + 1); pushVec(L, 4, c); return 1; }
  pushVec(L, 4, {numOr(L, b, 0), numOr(L, b + 1, 0), numOr(L, b + 2, 0), numOr(L, b + 3, 1)}); return 1; }
static int color_from_hsv(lua_State* L) { float h = (float)luaL_checknumber(L, 1), s = (float)luaL_checknumber(L, 2), v = (float)luaL_checknumber(L, 3), a = numOr(L, 4, 1);
  h = std::fmod(h, 1.f) * 6; if (h < 0) h += 6; int i = (int)h; float f = h - i, p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f)); vec4 c;
  switch (i % 6) { case 0: c = {v, t, p, a}; break; case 1: c = {q, v, p, a}; break; case 2: c = {p, v, t, a}; break; case 3: c = {p, q, v, a}; break; case 4: c = {t, p, v, a}; break; default: c = {v, p, q, a}; }
  pushVec(L, 4, c); return 1; }
// константы класса: Vector3.UP и т. п. — каждый раз новая копия
static int vec3_const(lua_State* L) { const char* k = luaL_checkstring(L, 2); vec3 v; bool ok = true;
  if (!strcmp(k, "ZERO")) v = {0, 0, 0}; else if (!strcmp(k, "ONE")) v = {1, 1, 1}; else if (!strcmp(k, "UP")) v = {0, 1, 0}; else if (!strcmp(k, "DOWN")) v = {0, -1, 0};
  else if (!strcmp(k, "LEFT")) v = {-1, 0, 0}; else if (!strcmp(k, "RIGHT")) v = {1, 0, 0}; else if (!strcmp(k, "FORWARD")) v = {0, 0, -1}; else if (!strcmp(k, "BACK")) v = {0, 0, 1};
  else if (!strcmp(k, "MODEL_FRONT")) v = {0, 0, 1}; else ok = false;
  if (!ok) { lua_pushnil(L); return 1; } push3(L, v); return 1; }
static int vec2_const(lua_State* L) { const char* k = luaL_checkstring(L, 2); vec2 v; bool ok = true;
  if (!strcmp(k, "ZERO")) v = {0, 0}; else if (!strcmp(k, "ONE")) v = {1, 1}; else if (!strcmp(k, "UP")) v = {0, -1}; else if (!strcmp(k, "DOWN")) v = {0, 1};
  else if (!strcmp(k, "LEFT")) v = {-1, 0}; else if (!strcmp(k, "RIGHT")) v = {1, 0}; else ok = false;
  if (!ok) { lua_pushnil(L); return 1; } push2(L, v); return 1; }
static int color_const(lua_State* L) { const char* k = luaL_checkstring(L, 2);
  static const std::pair<const char*, unsigned> named[] = {{"WHITE", 0xffffff}, {"BLACK", 0x000000}, {"RED", 0xff0000}, {"GREEN", 0x00ff00}, {"BLUE", 0x0000ff}, {"YELLOW", 0xffff00},
    {"CYAN", 0x00ffff}, {"MAGENTA", 0xff00ff}, {"ORANGE", 0xffa500}, {"GRAY", 0xbebebe}, {"PURPLE", 0xa020f0}, {"PINK", 0xffc0cb}, {"BROWN", 0xa52a2a}, {"GOLD", 0xffd700}, {"SKY_BLUE", 0x87ceeb}};
  for (auto& c : named) if (!strcmp(k, c.first)) { pushVec(L, 4, {((c.second >> 16) & 255) / 255.f, ((c.second >> 8) & 255) / 255.f, (c.second & 255) / 255.f, 1}); return 1; }
  if (!strcmp(k, "TRANSPARENT")) { pushVec(L, 4, {1, 1, 1, 0}); return 1; }
  lua_pushnil(L); return 1; }

// ---------------- значения ↔ Lua ----------------
static void pushNode(lua_State* L, Node* n);
static void pushVar(lua_State* L, const Var& v, uint64_t node = 0, const char* prop = nullptr) {
  switch (v.t) {
    case Var::NIL: lua_pushnil(L); break; case Var::BOOL: lua_pushboolean(L, v.b); break; case Var::INT: lua_pushinteger(L, (lua_Integer)v.i); break;
    case Var::FLOAT: lua_pushnumber(L, v.f); break; case Var::VEC2: pushVec(L, 2, v.v, node, prop); break; case Var::VEC3: pushVec(L, 3, v.v, node, prop); break;
    case Var::COLOR: pushVec(L, 4, v.v, node, prop); break; case Var::STRING: lua_pushlstring(L, v.s.data(), v.s.size()); break;
  }
}
static Var toVar(lua_State* L, int i) {
  switch (lua_type(L, i)) {
    case LUA_TBOOLEAN: return Var::Bool(lua_toboolean(L, i));
    case LUA_TNUMBER: return lua_isinteger(L, i) ? Var::Int(lua_tointeger(L, i)) : Var::Float(lua_tonumber(L, i));
    case LUA_TSTRING: return Var::Str(lua_tostring(L, i));
    case LUA_TUSERDATA: if (LVec* p = toVec(L, i)) return p->kind == 2 ? Var::Vec2(p->v[0], p->v[1]) : p->kind == 3 ? Var::Vec3({p->v[0], p->v[1], p->v[2]}) : Var::Color(vv(p)); break;
  }
  return Var();
}
static Var toPropVar(lua_State* L, int i, const PropDef* d) {
  if (d->type == PT::Enum && lua_type(L, i) == LUA_TSTRING) { auto items = classdb::enumItems(*d); std::string s = lua_tostring(L, i);
    auto alias = classdb::enumAliases(*d);
    for (size_t k = 0; k < items.size(); k++) if (items[k] == s || (k < alias.size() && !alias[k].empty() && alias[k] == s)) return Var::Int((int64_t)k); }
  if (d->type == PT::Color && lua_type(L, i) == LUA_TSTRING) return Var::Color(hexColor(lua_tostring(L, i)));
  Var v = toVar(L, i);
  bool ok = true;
  switch (d->type) {
    case PT::Bool: ok = v.t == Var::BOOL; break; case PT::Int: case PT::Enum: case PT::Float: ok = v.t == Var::INT || v.t == Var::FLOAT; break;
    case PT::Vec2: ok = v.t == Var::VEC2 || v.t == Var::VEC3; break; case PT::Vec3: ok = v.t == Var::VEC3 || v.t == Var::VEC2; break; case PT::Color: ok = v.t == Var::COLOR || v.t == Var::VEC3; break;
    default: if (v.t != Var::STRING) { v = Var::Str(luaL_tolstring(L, i, nullptr)); lua_pop(L, 1); } break;
  }
  if (!ok) luaL_error(L, "свойство %s: неверный тип значения (%s)", d->name.c_str(), luaL_typename(L, i));
  return v;
}

// ---------------- объекты ----------------
struct LNode { uint64_t id; };
static void pushNode(lua_State* L, Node* n) {
  if (!n) { lua_pushnil(L); return; }
  lua_rawgetp(L, LUA_REGISTRYINDEX, &K_NODES); lua_rawgeti(L, -1, (lua_Integer)n->id);
  if (!lua_isnil(L, -1)) { lua_remove(L, -2); return; }
  lua_pop(L, 1); LNode* u = (LNode*)lua_newuserdatauv(L, sizeof(LNode), 0); u->id = n->id; luaL_setmetatable(L, NODE_MT);
  lua_pushvalue(L, -1); lua_rawseti(L, -3, (lua_Integer)n->id); lua_remove(L, -2);
}
// спящий объект (ленивый мир) сначала приводится к нынешнему моменту; обращение к самому поведению его будит
static Node* fresh(lua_State* L, Node* n) { if (n) if (Runtime* R = RT(L)) if (!R->beh.lazy.groups.empty()) lazy::touch(*R, n); return n; }
static Node* toNode(lua_State* L, int i) { LNode* u = (LNode*)luaL_testudata(L, i, NODE_MT); return u ? fresh(L, lookup(L, u->id)) : nullptr; }
static Node* checkNode(lua_State* L, int i) {
  LNode* u = (LNode*)luaL_testudata(L, i, NODE_MT); if (!u) { luaL_typeerror(L, i, "объект (Node)"); return nullptr; }
  Node* n = lookup(L, u->id); if (!n) luaL_error(L, "объект уже удалён (проверяйте is_instance_valid(node))"); return fresh(L, n);
}
static void pushEnv(lua_State* L, Node* n) { if (n->luaEnv >= 0) lua_rawgeti(L, LUA_REGISTRYINDEX, n->luaEnv); else lua_pushnil(L); }

static mat4 basisOnly(const mat4& m) { mat4 r = m; r.m[12] = r.m[13] = r.m[14] = 0; return r; }
static bool getVirtual(lua_State* L, Node* n, const char* k) {
  if (!strcmp(k, "name")) { lua_pushstring(L, n->name.c_str()); return true; }
  if (n->spatial()) {
    if (!strcmp(k, "global_position")) { pushVec(L, 3, vec4(n->global().pos(), 0), n->id, "global_position"); return true; }
    if (!strcmp(k, "global_rotation")) { vec3 p, r, s; decompose(n->global(), p, r, s); pushVec(L, 3, vec4(r, 0), n->id, "global_rotation"); return true; }
    if (!strcmp(k, "global_basis") || !strcmp(k, "basis")) { mat4 M = k[0] == 'g' ? n->global() : n->local(); lua_createtable(L, 0, 3);
      push3(L, M.col(0)); lua_setfield(L, -2, "x"); push3(L, M.col(1)); lua_setfield(L, -2, "y"); push3(L, M.col(2)); lua_setfield(L, -2, "z"); return true; }
    if (!strcmp(k, "rotation_degrees")) { vec3 r = n->v3("rotation") * (180 / PI); pushVec(L, 3, vec4(r, 0), n->id, "rotation_degrees"); return true; }
  }
  if (n->type == "Timer" && !strcmp(k, "time_left")) { Runtime* R = RT(L); double t = 0; if (R) { auto it = R->timers.find(n->id); if (it != R->timers.end() && it->second.running) t = it->second.left; } lua_pushnumber(L, t); return true; }
  if (!strcmp(k, "script")) { lua_pushstring(L, n->script.c_str()); return true; }
  return false;
}
static void setNodeVar(lua_State* L, Node* n, const std::string& k, const Var& v) {
  if (k == "global_position") { mat4 G = n->global(); vec3 p = v.v3(); G.m[12] = p.x; G.m[13] = p.y; G.m[14] = p.z; n->setGlobal(G); return; }
  if (k == "global_rotation") { vec3 p, r, s; decompose(n->global(), p, r, s); n->setGlobal(eulerTRS(p, v.v3(), s)); return; }
  if (k == "rotation_degrees") { n->set("rotation", Var::Vec3(v.v3() * (PI / 180))); return; }
  if (k == "name") { std::string nm = v.t == Var::STRING ? v.s : v.text(); if (n->parent) { n->name = ""; n->parent->uniqueName(nm); } n->name = nm; return; }
  (void)L; n->set(k, v);
}
static bool isVirtualSettable(Node* n, const char* k) { return !strcmp(k, "name") || (n->spatial() && (!strcmp(k, "global_position") || !strcmp(k, "global_rotation") || !strcmp(k, "rotation_degrees"))); }

// методы объектов
struct Method { const char* name; const char* cls; lua_CFunction f; const char* sig; const char* desc; };
static std::vector<Method>& methods();
static const Method* findMethod(Node* n, const char* k) {
  static std::unordered_map<std::string, std::vector<const Method*>> idx;
  if (idx.empty()) for (auto& m : methods()) idx[m.name].push_back(&m);
  auto it = idx.find(k); if (it == idx.end()) return nullptr;
  for (auto* m : it->second) if (n->is(m->cls)) return m;
  return nullptr;
}
static int boundCall(lua_State* L) {   // upvalue 1 — объект, 2 — функция C; работает и node:f(), и node.f()
  if (lua_gettop(L) == 0 || !lua_rawequal(L, 1, lua_upvalueindex(1))) { lua_pushvalue(L, lua_upvalueindex(1)); lua_insert(L, 1); }
  lua_CFunction f = lua_tocfunction(L, lua_upvalueindex(2)); return f(L);
}
static int scriptCall(lua_State* L) {  // функция скрипта, вызванная через объект: other:take_damage(5) или other.take_damage(5)
  if (lua_gettop(L) >= 1 && lua_rawequal(L, 1, lua_upvalueindex(1))) lua_remove(L, 1);
  lua_pushvalue(L, lua_upvalueindex(2)); lua_insert(L, 1); lua_call(L, lua_gettop(L) - 1, LUA_MULTRET); return lua_gettop(L);
}
// значение по ключу у объекта (proxy — индекс userdata объекта на стеке)
static int nodeGet(lua_State* L, Node* n, const char* k, int proxy, bool env) {
  if (env && n->luaEnv >= 0) { pushEnv(L, n); lua_pushstring(L, k); lua_rawget(L, -2); lua_remove(L, -2);
    if (!lua_isnil(L, -1)) { if (lua_isfunction(L, -1)) { lua_pushvalue(L, proxy); lua_insert(L, -2); lua_pushcclosure(L, scriptCall, 2); } return 1; }
    lua_pop(L, 1); }
  if (const Method* m = findMethod(n, k)) { lua_pushvalue(L, proxy); lua_pushcfunction(L, m->f); lua_pushcclosure(L, boundCall, 2); return 1; }
  if (classdb::prop(n->type, k)) { pushVar(L, n->get(k), n->id, k); return 1; }
  if (getVirtual(L, n, k)) return 1;
  lua_pushnil(L); return 1;
}
static void nodeSet(lua_State* L, Node* n, const char* k, int vi, bool env) {
  if (env && n->luaEnv >= 0) { pushEnv(L, n); lua_pushstring(L, k); lua_rawget(L, -2); bool has = !lua_isnil(L, -1); lua_pop(L, 1);
    if (has) { lua_pushstring(L, k); lua_pushvalue(L, vi); lua_rawset(L, -3); lua_pop(L, 1); return; } lua_pop(L, 1); }
  if (const PropDef* d = classdb::prop(n->type, k)) { n->set(k, toPropVar(L, vi, d)); return; }
  if (isVirtualSettable(n, k)) { setNodeVar(L, n, k, toVar(L, vi)); return; }
  if (n->luaEnv >= 0) { pushEnv(L, n); lua_pushstring(L, k); lua_pushvalue(L, vi); lua_rawset(L, -3); lua_pop(L, 1); return; }
  luaL_error(L, "у объекта %s (%s) нет свойства «%s»", n->name.c_str(), n->type.c_str(), k);
}
static int node_index(lua_State* L) {
  LNode* u = (LNode*)luaL_checkudata(L, 1, NODE_MT); Node* n = fresh(L, lookup(L, u->id)); const char* k = luaL_checkstring(L, 2);
  if (!n) return luaL_error(L, "объект уже удалён: обращение к «%s» (проверяйте is_instance_valid(node))", k);
  return nodeGet(L, n, k, 1, true);
}
static int node_newindex(lua_State* L) { Node* n = checkNode(L, 1); nodeSet(L, n, luaL_checkstring(L, 2), 3, true); return 0; }
static int node_tostring(lua_State* L) { LNode* u = (LNode*)luaL_checkudata(L, 1, NODE_MT); Node* n = lookup(L, u->id);
  if (n) lua_pushfstring(L, "%s:<%s#%d>", n->name.c_str(), n->type.c_str(), (int)n->id); else lua_pushstring(L, "<удалённый объект>"); return 1; }
static int node_eq(lua_State* L) { LNode* a = (LNode*)luaL_testudata(L, 1, NODE_MT); LNode* b = (LNode*)luaL_testudata(L, 2, NODE_MT); lua_pushboolean(L, a && b && a->id == b->id); return 1; }

// окружение скрипта: API → свойства/методы self
static int env_index(lua_State* L) {
  lua_rawgetp(L, LUA_REGISTRYINDEX, &K_API); lua_pushvalue(L, 2); lua_rawget(L, -2); if (!lua_isnil(L, -1)) return 1; lua_pop(L, 2);
  if (lua_type(L, 2) != LUA_TSTRING) return 0;
  lua_pushliteral(L, "self"); lua_rawget(L, 1); int proxy = lua_gettop(L); Node* n = toNode(L, proxy); if (!n) return 0;
  return nodeGet(L, n, lua_tostring(L, 2), proxy, false);
}
static int env_newindex(lua_State* L) {
  if (lua_type(L, 2) == LUA_TSTRING) { lua_pushliteral(L, "self"); lua_rawget(L, 1); Node* n = toNode(L, -1); lua_pop(L, 1); const char* k = lua_tostring(L, 2);
    if (n && (classdb::prop(n->type, k) || isVirtualSettable(n, k))) { nodeSet(L, n, k, 3, false); return 0; } }
  lua_rawset(L, 1); return 0;
}

// ---------------- сторож зависших скриптов ----------------
// Бесконечный цикл в скрипте вешал игру вместе с редактором. Сторож — отдельный поток: он только смотрит, не стоит ли игра в одном и том же
// вызове дольше предела, и тогда ставит в скрипт проверку (lua_sethook). Пока всё в порядке, она не стоит ничего: постоянный счётчик команд замедлял бы все скрипты
static std::atomic<lua_State*> w_L{nullptr}; static std::atomic<uint32_t> w_beat{0}; static std::atomic<bool> w_armed{false}; static std::atomic<float> w_limit{0};
static std::mutex w_m; static std::thread w_th; static std::condition_variable w_cv; static bool w_quit = false; static int w_users = 0; static double w_first = 0;
static void hangHook(lua_State* L, lua_Debug*) {   // долгая загрузка уровня из скрипта — не зависание: считается только время, когда выполняются команды самого скрипта
  const double t = nowSec(); if (w_first == 0) { w_first = t; return; } if (t - w_first < .5) return;
  w_first = 0; lua_sethook(L, nullptr, 0, 0); luaL_error(L, "функция работает без остановки дольше %d с — похоже на бесконечный цикл (предел: настройки проекта, «Зависший скрипт»)", (int)std::ceil(w_limit.load()));
}
struct Busy {   // на время вызова функции скрипта
  lua_State *L, *prev; Busy(lua_State* l) : L(l), prev(w_L.load(std::memory_order_relaxed)) { w_beat.fetch_add(1, std::memory_order_relaxed); w_L.store(L); }
  ~Busy() { w_L.store(prev); w_beat.fetch_add(1, std::memory_order_relaxed); if (w_armed.load()) { std::lock_guard<std::mutex> g(w_m); lua_sethook(L, nullptr, 0, 0); w_armed = false; w_first = 0; } }
};
static void watchStart(float limit) {
  w_limit = limit; std::lock_guard<std::mutex> g(w_m); if (w_users++ || limit <= 0) return; w_quit = false;
  w_th = std::thread([] { uint32_t beat = 0; double since = nowSec(); std::unique_lock<std::mutex> g(w_m);
    while (!w_cv.wait_for(g, std::chrono::milliseconds(100), [] { return w_quit; })) {
      lua_State* L = w_L.load(); const uint32_t b = w_beat.load(); const double t = nowSec();
      if (!L || b != beat) { beat = b; since = t; continue; }
      if (t - since < w_limit.load() || w_armed.load()) continue;
      w_armed = true; if (w_L.load() == L && w_beat.load() == b) lua_sethook(L, hangHook, LUA_MASKCOUNT, 100000); else w_armed = false;   // сначала флаг, потом проверка: ~Busy увидит флаг и подождёт замок
      since = t; } });
}
static void watchStop() { std::thread th; { std::lock_guard<std::mutex> g(w_m); if (--w_users) return; w_quit = true; th.swap(w_th); } w_cv.notify_all(); if (th.joinable()) th.join(); }

// ---------------- запуск функций в сопрограммах (для wait) ----------------
static void report(Runtime* R, lua_State* co, lua_State* L) {
  const char* msg = lua_tostring(co, -1); luaL_traceback(L, co, msg ? msg : "ошибка", 0); std::string full = lua_tostring(L, -1); lua_pop(L, 1); R->error(full);
}
static void resumeThread(Runtime* R, lua_State* L, lua_State* co, int ref, int nargs, uint64_t node) {
  int nres = 0, st; { Busy busy(co); st = lua_resume(co, L, nargs, &nres); }
  if (st == LUA_OK) { lua_settop(co, 0); R->threadPool.push_back(ref); return; }
  if (st == LUA_YIELD) {
    LNode* u = nres >= 1 ? (LNode*)luaL_testudata(co, -nres, NODE_MT) : nullptr;
    if (u && nres >= 2 && lua_type(co, -nres + 1) == LUA_TSTRING) {   // ждать сигнала: wait(node, "timeout")
      std::string sig = lua_tostring(co, -nres + 1); lua_pop(co, nres);
      lua_rawgetp(L, LUA_REGISTRYINDEX, &K_SIG); lua_rawgeti(L, -1, (lua_Integer)u->id); if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_newtable(L); lua_pushvalue(L, -1); lua_rawseti(L, -3, (lua_Integer)u->id); }
      lua_getfield(L, -1, sig.c_str()); if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_newtable(L); lua_pushvalue(L, -1); lua_setfield(L, -3, sig.c_str()); }
      lua_createtable(L, 0, 2); lua_pushinteger(L, ref); lua_setfield(L, -2, "thread"); lua_pushinteger(L, (lua_Integer)node); lua_setfield(L, -2, "owner");
      lua_rawseti(L, -2, (lua_Integer)lua_rawlen(L, -2) + 1); lua_pop(L, 3); return;
    }
    double t = nres >= 1 ? lua_tonumber(co, -nres) : 0; lua_pop(co, nres); R->waiting.push_back({ref, R->time + t, node}); return;
  }
  report(R, co, L); lua_closethread(co, L); R->threadPool.push_back(ref);
}
// на стеке L: функция и nargs аргументов
static void runFn(Runtime* R, lua_State* L, int nargs, uint64_t node) {
  lua_State* co; int ref;
  if (!R->threadPool.empty()) { ref = R->threadPool.back(); R->threadPool.pop_back(); lua_rawgeti(L, LUA_REGISTRYINDEX, ref); co = lua_tothread(L, -1); lua_pop(L, 1); }
  else { co = lua_newthread(L); ref = luaL_ref(L, LUA_REGISTRYINDEX); }
  lua_xmove(L, co, nargs + 1); resumeThread(R, L, co, ref, nargs, node);
}

// ---------------- сигналы ----------------
static void sigList(lua_State* L, uint64_t id, const char* sig, bool create) {   // кладёт список (или nil)
  lua_rawgetp(L, LUA_REGISTRYINDEX, &K_SIG); lua_rawgeti(L, -1, (lua_Integer)id);
  if (lua_isnil(L, -1)) { lua_pop(L, 1); if (!create) { lua_pop(L, 1); lua_pushnil(L); return; } lua_newtable(L); lua_pushvalue(L, -1); lua_rawseti(L, -3, (lua_Integer)id); }
  lua_getfield(L, -1, sig);
  if (lua_isnil(L, -1) && create) { lua_pop(L, 1); lua_newtable(L); lua_pushvalue(L, -1); lua_setfield(L, -3, sig); }
  lua_replace(L, -3); lua_pop(L, 1);
}
static void emitArgs(Runtime* R, lua_State* L, Node* n, const char* sig, int argBase, int nargs) {
  sigList(L, n->id, sig, false); if (lua_isnil(L, -1)) { lua_pop(L, 1); return; }
  int list = lua_gettop(L); int cnt = (int)lua_rawlen(L, list);
  lua_createtable(L, cnt, 0); int copy = lua_gettop(L); for (int i = 1; i <= cnt; i++) { lua_rawgeti(L, list, i); lua_rawseti(L, copy, i); }
  // одноразовые ожидания (wait(объект, "сигнал")) убираем из списка
  { int kn = 0; for (int i = 1; i <= cnt; i++) { lua_rawgeti(L, copy, i); bool once = false;
      if (lua_istable(L, -1)) { once = lua_getfield(L, -1, "thread") != LUA_TNIL; lua_pop(L, 1); }
      if (!once) lua_rawseti(L, list, ++kn); else lua_pop(L, 1); }
    for (int i = kn + 1; i <= cnt; i++) { lua_pushnil(L); lua_rawseti(L, list, i); } }
  for (int i = 1; i <= cnt; i++) {
    lua_rawgeti(L, copy, i); int e = lua_gettop(L);
    if (lua_isfunction(L, e)) { lua_pushvalue(L, e); for (int a = 0; a < nargs; a++) lua_pushvalue(L, argBase + a); runFn(R, L, nargs, n->id); }
    else if (lua_istable(L, e)) {
      if (lua_getfield(L, e, "thread") != LUA_TNIL) { int ref = (int)lua_tointeger(L, -1); lua_pop(L, 1); lua_rawgeti(L, LUA_REGISTRYINDEX, ref); lua_State* co = lua_tothread(L, -1); lua_pop(L, 1);
        lua_getfield(L, e, "owner"); uint64_t owner = (uint64_t)lua_tointeger(L, -1); lua_pop(L, 1);
        if (co) { for (int a = 0; a < nargs; a++) lua_pushvalue(L, argBase + a); lua_xmove(L, co, nargs); resumeThread(R, L, co, ref, nargs, owner); } }
      else { lua_pop(L, 1); lua_getfield(L, e, "target"); Node* t = toNode(L, -1); int tp = lua_gettop(L); lua_getfield(L, e, "method"); const char* m = lua_tostring(L, -1);
        if (t && m) { nodeGet(L, t, m, tp, true);
          if (lua_isfunction(L, -1)) { for (int a = 0; a < nargs; a++) lua_pushvalue(L, argBase + a); runFn(R, L, nargs, t->id); }
          else { R->error(std::string("сигнал ") + sig + ": у объекта " + t->name + " нет функции " + m); lua_pop(L, 1); } }
        lua_pop(L, 2); }
    }
    lua_settop(L, e - 1);
  }
  lua_settop(L, list - 1);
}

// ---------------- методы Node ----------------
#define NODE Node* n = checkNode(L, 1)
static int m_get_node(lua_State* L) { NODE; const char* p = luaL_checkstring(L, 2); Node* t = n->find(p); if (!t) return luaL_error(L, "get_node: объект «%s» не найден (от %s)", p, n->name.c_str()); pushNode(L, t); return 1; }
static int m_get_node_or_null(lua_State* L) { NODE; pushNode(L, n->find(luaL_checkstring(L, 2))); return 1; }
static int m_has_node(lua_State* L) { NODE; lua_pushboolean(L, n->find(luaL_checkstring(L, 2)) != nullptr); return 1; }
static int m_find_child(lua_State* L) { NODE; pushNode(L, n->findChild(luaL_checkstring(L, 2), lua_isnoneornil(L, 3) ? true : lua_toboolean(L, 3))); return 1; }
static int m_get_parent(lua_State* L) { NODE; pushNode(L, n->parent); return 1; }
static int m_get_children(lua_State* L) { NODE; lua_newtable(L); int k = 0; for (auto& c : n->children) if (!c->freed) { pushNode(L, c.get()); lua_rawseti(L, -2, ++k); } return 1; }
static int m_get_child(lua_State* L) { NODE; int i = (int)luaL_checkinteger(L, 2); std::vector<Node*> v; for (auto& c : n->children) if (!c->freed) v.push_back(c.get()); if (i < 0) i += (int)v.size(); pushNode(L, i >= 0 && i < (int)v.size() ? v[i] : nullptr); return 1; }
static int m_get_child_count(lua_State* L) { NODE; int k = 0; for (auto& c : n->children) if (!c->freed) k++; lua_pushinteger(L, k); return 1; }
static int m_add_child(lua_State* L) { NODE; Node* c = checkNode(L, 2); Runtime* R = needRT(L); if (c->parent) return luaL_error(L, "add_child: у объекта %s уже есть родитель (используйте reparent)", c->name.c_str()); R->addChild(n, c); return 0; }
static int m_remove_child(lua_State* L) { NODE; Node* c = checkNode(L, 2); Runtime* R = needRT(L); if (c->parent != n) return luaL_error(L, "remove_child: %s не ребёнок %s", c->name.c_str(), n->name.c_str());
  lazy::wakeAll(*R, c); c->walk([&](Node* q) { if (q->inTree) lapi::call(R, q, "_exit_tree"); q->inTree = false; }); R->orphans.push_back(c->detach()); return 0; }
static int m_queue_free(lua_State* L) { NODE; needRT(L)->queueFree(n); return 0; }
static int m_is_inside_tree(lua_State* L) { NODE; lua_pushboolean(L, n->inTree); return 1; }
static int m_get_tree(lua_State* L) { checkNode(L, 1); lua_rawgetp(L, LUA_REGISTRYINDEX, &K_TREE); return 1; }
static int m_get_path(lua_State* L) { NODE; std::string p = "/root/" + n->root()->name; if (n->parent) p += "/" + n->path(); lua_pushstring(L, p.c_str()); return 1; }
static int m_duplicate(lua_State* L) { NODE; Runtime* R = needRT(L); auto c = cloneNode(n); c->walk([](Node* q) { q->luaEnv = -1; q->ready = q->inTree = q->freed = false; q->hasPrev = false; });
  Node* raw = c.get(); R->orphans.push_back(std::move(c)); R->registerNode(raw); pushNode(L, raw); return 1; }
static int m_reparent(lua_State* L) { NODE; Node* np = checkNode(L, 2); bool keep = lua_isnoneornil(L, 3) ? true : lua_toboolean(L, 3); if (!n->parent) return luaL_error(L, "reparent: у объекта нет родителя");
  for (Node* q = np; q; q = q->parent) if (q == n) return luaL_error(L, "reparent: нельзя сделать объект ребёнком своего потомка");
  lazy::wakeAll(*needRT(L), n); mat4 G = n->global(); auto u = n->detach(); np->add(std::move(u)); if (keep && n->spatial()) n->setGlobal(G); return 0; }
static int m_move_child(lua_State* L) { NODE; Node* c = checkNode(L, 2); int to = (int)luaL_checkinteger(L, 3); if (c->parent != n) return 0;
  auto u = c->detach(); int sz = (int)n->children.size(); if (to < 0) to += sz + 1; to = clampi(to, 0, sz); n->children.insert(n->children.begin() + to, std::move(u)); c->parent = n; return 0; }
static int m_get_index(lua_State* L) { NODE; lua_pushinteger(L, n->index()); return 1; }
static int m_add_to_group(lua_State* L) { NODE; std::string g = luaL_checkstring(L, 2); if (std::find(n->groups.begin(), n->groups.end(), g) == n->groups.end()) n->groups.push_back(g); return 0; }
static int m_remove_from_group(lua_State* L) { NODE; std::string g = luaL_checkstring(L, 2); n->groups.erase(std::remove(n->groups.begin(), n->groups.end(), g), n->groups.end()); return 0; }
static int m_is_in_group(lua_State* L) { NODE; std::string g = luaL_checkstring(L, 2); lua_pushboolean(L, std::find(n->groups.begin(), n->groups.end(), g) != n->groups.end()); return 1; }
static int m_get_groups(lua_State* L) { NODE; lua_newtable(L); for (size_t i = 0; i < n->groups.size(); i++) { lua_pushstring(L, n->groups[i].c_str()); lua_rawseti(L, -2, (lua_Integer)i + 1); } return 1; }
static int m_connect(lua_State* L) {
  NODE; const char* sig = luaL_checkstring(L, 2);
  if (lua_isfunction(L, 3)) { sigList(L, n->id, sig, true); lua_pushvalue(L, 3); lua_rawseti(L, -2, (lua_Integer)lua_rawlen(L, -2) + 1); lua_pop(L, 1); return 0; }
  Node* t = checkNode(L, 3); const char* m = luaL_checkstring(L, 4);
  sigList(L, n->id, sig, true); lua_createtable(L, 0, 2); pushNode(L, t); lua_setfield(L, -2, "target"); lua_pushstring(L, m); lua_setfield(L, -2, "method");
  lua_rawseti(L, -2, (lua_Integer)lua_rawlen(L, -2) + 1); lua_pop(L, 1); return 0;
}
static int m_disconnect(lua_State* L) {
  NODE; const char* sig = luaL_checkstring(L, 2); sigList(L, n->id, sig, false); if (lua_isnil(L, -1)) return 0; int list = lua_gettop(L);
  lua_newtable(L); int keep = lua_gettop(L), k = 0; int cnt = (int)lua_rawlen(L, list);
  for (int i = 1; i <= cnt; i++) { lua_rawgeti(L, list, i); bool match = lua_rawequal(L, -1, 3);
    if (!match && lua_istable(L, -1)) { lua_getfield(L, -1, "method"); const char* m = lua_tostring(L, -1); match = m && lua_type(L, 4) == LUA_TSTRING && !strcmp(m, lua_tostring(L, 4)); lua_pop(L, 1); }
    if (!match) lua_rawseti(L, keep, ++k); else lua_pop(L, 1); }
  lua_rawgetp(L, LUA_REGISTRYINDEX, &K_SIG); lua_rawgeti(L, -1, (lua_Integer)n->id); lua_pushvalue(L, keep); lua_setfield(L, -2, sig); return 0;
}
static int m_is_connected(lua_State* L) { NODE; const char* sig = luaL_checkstring(L, 2); sigList(L, n->id, sig, false); bool r = false;
  if (!lua_isnil(L, -1)) { int cnt = (int)lua_rawlen(L, -1); for (int i = 1; i <= cnt && !r; i++) { lua_rawgeti(L, -1, i); r = lua_rawequal(L, -1, 3); lua_pop(L, 1); } }
  lua_pushboolean(L, r); return 1; }
// brain(имя, ситуация, функция, раз_в): думает один, а решением пользуются все, у кого те же имя и ситуация. Новое решение каждый замечает со своей задержкой
static int m_brain(lua_State* L) {
  NODE; Runtime* R = needRT(L); std::string key = luaL_checkstring(L, 2); luaL_checktype(L, 4, LUA_TFUNCTION); const double every = luaL_optnumber(L, 5, .25); const crowd::Config& c = R->cfg.crowd;
  key += '|'; if (lua_istable(L, 3)) { lua_pushnil(L); while (lua_next(L, 3)) { key += luaL_tolstring(L, -1, nullptr); lua_pop(L, 2); key += ','; } } else { key += luaL_tolstring(L, 3, nullptr); lua_pop(L, 1); } if (!c.on) key += '#' + std::to_string(n->id);
  Runtime::Thought& t = R->thoughts[key];
  if (R->time - t.at >= every) { lua_pushvalue(L, 4); lua_pushvalue(L, 1); lua_call(L, 1, 1); Runtime::Thought& q = R->thoughts[key]; luaL_unref(L, LUA_REGISTRYINDEX, q.old); q.old = q.now == -1 ? LUA_NOREF : q.now; q.now = luaL_ref(L, LUA_REGISTRYINDEX); q.at = R->time; R->crowd.thoughts++; }
  const Runtime::Thought& q = R->thoughts[key]; const bool late = q.old >= 0 && R->time - q.at < std::min((double)crowd::soulOf(n->id, c).delay, every * .9); lua_rawgeti(L, LUA_REGISTRYINDEX, late ? q.old : q.now); return 1;
}
static int m_soul(lua_State* L) {
  NODE; const crowd::Soul s = crowd::soulOf(n->id, needRT(L)->cfg.crowd); lua_createtable(L, 0, 5);
  auto put = [&](const char* k, float v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); }; put("delay", s.delay); put("pace", s.pace); put("side", s.side); put("phase", s.phase); put("nerve", s.nerve); return 1;
}
static int m_way_to(lua_State* L) {   // куда шагать к цели в обход стен
  NODE; Runtime* R = needRT(L); vec3 to; uint64_t key; if (Node* t = toNode(L, 2)) { to = t->global().pos(); key = t->id; } else { LVec* v = toVec(L, 2); if (!v) return luaL_typeerror(L, 2, "объект или Vector3"); to = vec3(v->v[0], v->v[1], v->v[2]); key = crowd::keyOf(to); }
  const vec3 p = n->global().pos(); vec3 d = to - p; d.y = 0; bool hop = false; const float l = length(d); vec3 dir = l > 1e-3f ? d / l : vec3(); if (l > .3f) crowd::steer(*R, key, to, p, (float)luaL_optnumber(L, 3, 0), true, dir, hop);
  push3(L, dir); lua_pushboolean(L, hop); return 2;
}
static int m_emit_signal(lua_State* L) { NODE; const char* sig = luaL_checkstring(L, 2); Runtime* R = needRT(L); emitArgs(R, L, n, sig, 3, lua_gettop(L) - 2); return 0; }
static int m_call(lua_State* L) { NODE; const char* m = luaL_checkstring(L, 2); nodeGet(L, n, m, 1, true); if (!lua_isfunction(L, -1)) return luaL_error(L, "call: у %s нет функции %s", n->name.c_str(), m);
  lua_replace(L, 2); lua_remove(L, 1); lua_call(L, lua_gettop(L) - 1, LUA_MULTRET); return lua_gettop(L); }
static int m_has_method(lua_State* L) { NODE; const char* m = luaL_checkstring(L, 2); nodeGet(L, n, m, 1, true); lua_pushboolean(L, lua_isfunction(L, -1)); return 1; }
static int m_set(lua_State* L) { NODE; nodeSet(L, n, luaL_checkstring(L, 2), 3, true); return 0; }
static int m_get(lua_State* L) { NODE; return nodeGet(L, n, luaL_checkstring(L, 2), 1, true); }
static int m_get_class(lua_State* L) { NODE; lua_pushstring(L, n->type.c_str()); return 1; }
static int m_is_class(lua_State* L) { NODE; lua_pushboolean(L, n->is(luaL_checkstring(L, 2))); return 1; }
static int m_set_process(lua_State* L) { NODE; Runtime* R = needRT(L); if (lua_toboolean(L, 2)) R->noProcess.erase(n->id); else R->noProcess.insert(n->id); return 0; }
static int m_set_physics_process(lua_State* L) { NODE; Runtime* R = needRT(L); if (lua_toboolean(L, 2)) R->noPhysics.erase(n->id); else R->noPhysics.insert(n->id); return 0; }
static int m_is_processing(lua_State* L) { NODE; Runtime* R = needRT(L); lua_pushboolean(L, !R->noProcess.count(n->id)); return 1; }
static int m_get_process_delta_time(lua_State* L) { checkNode(L, 1); lua_pushnumber(L, needRT(L)->stepDt); return 1; }
static int m_set_script(lua_State* L) { NODE; n->script = luaL_optstring(L, 2, ""); if (n->inTree) { Runtime* R = needRT(L); lapi::forget(R, n); lapi::attach(R, n); } return 0; }
// Node3D
static void setLocalBasis(Node* n, const mat4& B) { mat4 L0 = n->local(); mat4 M = B; M.m[12] = L0.m[12]; M.m[13] = L0.m[13]; M.m[14] = L0.m[14]; n->setLocal(M); }
static int m_translate(lua_State* L) { NODE; vec3 d = check3(L, 2); mat4 M = n->local(); vec3 off = xformDir(M, d); n->set("position", Var::Vec3(n->v3("position") + off)); return 0; }
static int m_global_translate(lua_State* L) { NODE; vec3 d = check3(L, 2); mat4 G = n->global(); G.m[12] += d.x; G.m[13] += d.y; G.m[14] += d.z; n->setGlobal(G); return 0; }
static int m_rotate(lua_State* L) { NODE; vec3 ax = normalize(check3(L, 2)); float a = (float)luaL_checknumber(L, 3); setLocalBasis(n, fromQuat(quat::axisAngle(ax, a)) * basisOnly(n->local())); return 0; }
static int m_rotate_x(lua_State* L) { NODE; setLocalBasis(n, rotX((float)luaL_checknumber(L, 2)) * basisOnly(n->local())); return 0; }
static int m_rotate_y(lua_State* L) { NODE; setLocalBasis(n, rotY((float)luaL_checknumber(L, 2)) * basisOnly(n->local())); return 0; }
static int m_rotate_z(lua_State* L) { NODE; setLocalBasis(n, rotZ((float)luaL_checknumber(L, 2)) * basisOnly(n->local())); return 0; }
static int m_rotate_object_local(lua_State* L) { NODE; vec3 ax = normalize(check3(L, 2)); float a = (float)luaL_checknumber(L, 3); setLocalBasis(n, basisOnly(n->local()) * fromQuat(quat::axisAngle(ax, a))); return 0; }
static int m_look_at(lua_State* L) {
  NODE; vec3 t = check3(L, 2), up = opt3(L, 3, {0, 1, 0}); mat4 G = n->global(); vec3 p = G.pos(); vec3 s{length(G.col(0)), length(G.col(1)), length(G.col(2))};
  vec3 z = p - t; if (length(z) < 1e-6f) return 0; z = normalize(z); vec3 x = cross(up, z); if (length(x) < 1e-5f) x = cross(vec3(0, 0, 1), z); x = normalize(x); vec3 y = cross(z, x);
  mat4 M; for (int i = 0; i < 3; i++) { M.m[i] = x[i] * s.x; M.m[4 + i] = y[i] * s.y; M.m[8 + i] = z[i] * s.z; } M.m[12] = p.x; M.m[13] = p.y; M.m[14] = p.z; n->setGlobal(M); return 0;
}
static int m_to_global(lua_State* L) { NODE; push3(L, xformPoint(n->global(), check3(L, 2))); return 1; }
static int m_to_local(lua_State* L) { NODE; push3(L, xformPoint(inverse(n->global()), check3(L, 2))); return 1; }
static int m_show(lua_State* L) { NODE; n->set("visible", Var::Bool(true)); return 0; }
static int m_hide(lua_State* L) { NODE; n->set("visible", Var::Bool(false)); return 0; }
static int m_is_visible_in_tree(lua_State* L) { NODE; bool v = true; for (Node* q = n; q; q = q->parent) if ((q->spatial() || q->is("Control")) && !q->b("visible")) v = false; lua_pushboolean(L, v); return 1; }
// Camera3D
static int m_make_current(lua_State* L) { NODE; n->root()->walk([&](Node* q) { if (q->type == "Camera3D") q->set("current", Var::Bool(q == n)); }); return 0; }
static int m_is_current(lua_State* L) { NODE; Runtime* R = needRT(L); lua_pushboolean(L, R->currentCamera() == n); return 1; }
static void camRay(lua_State* L, Node* cam, vec2 sp, vec3& o, vec3& d) {
  Runtime* R = needRT(L); (void)cam; mat4 IVP = inverse(R->proj * R->view);
  float x = sp.x / std::max(R->vpSize.x, 1.f) * 2 - 1, y = sp.y / std::max(R->vpSize.y, 1.f) * 2 - 1;
  vec4 a = IVP * vec4(x, y, 1, 1), b = IVP * vec4(x, y, .001f, 1); vec3 pa = a.xyz() / a.w, pb = b.xyz() / b.w; o = pa; d = normalize(pb - pa);
}
static int m_project_ray_origin(lua_State* L) { NODE; vec3 o, d; camRay(L, n, check2(L, 2), o, d); push3(L, o); return 1; }
static int m_project_ray_normal(lua_State* L) { NODE; vec3 o, d; camRay(L, n, check2(L, 2), o, d); push3(L, d); return 1; }
static int m_unproject_position(lua_State* L) { checkNode(L, 1); Runtime* R = needRT(L); vec4 c = R->proj * R->view * vec4(check3(L, 2), 1); float w = std::fabs(c.w) > 1e-6f ? c.w : 1e-6f;
  push2(L, {(c.x / w * .5f + .5f) * R->vpSize.x, (c.y / w * .5f + .5f) * R->vpSize.y}); return 1; }
static int m_is_position_behind(lua_State* L) { NODE; mat4 G = n->global(); vec3 f = -G.col(2); lua_pushboolean(L, dot(check3(L, 2) - G.pos(), f) < 0); return 1; }
// CharacterBody3D
static int m_move_and_slide(lua_State* L) { NODE; Runtime* R = needRT(L); lua_pushboolean(L, R->world.moveAndSlide(n, R->stepDt)); return 1; }
static int m_is_on_floor(lua_State* L) { NODE; lua_pushboolean(L, needRT(L)->world.st(n).onFloor); return 1; }
static int m_is_on_wall(lua_State* L) { NODE; lua_pushboolean(L, needRT(L)->world.st(n).onWall); return 1; }
static int m_is_on_ceiling(lua_State* L) { NODE; lua_pushboolean(L, needRT(L)->world.st(n).onCeil); return 1; }
static int m_get_floor_normal(lua_State* L) { NODE; push3(L, needRT(L)->world.st(n).floorN); return 1; }
static int m_get_wall_normal(lua_State* L) { NODE; push3(L, needRT(L)->world.st(n).wallN); return 1; }
// RigidBody3D
static int m_reset_physics_interpolation(lua_State* L) { NODE; Runtime* R = needRT(L); n->walk([&](Node* q) { R->resetInterpolation(q); }); return 0; }
static int m_apply_impulse(lua_State* L) { NODE; Runtime* R = needRT(L); R->world.applyImpulse(n, check3(L, 2), opt3(L, 3, vec3())); return 0; }
static int m_apply_central_impulse(lua_State* L) { NODE; Runtime* R = needRT(L); R->world.applyImpulse(n, check3(L, 2)); return 0; }
static int m_apply_force(lua_State* L) { NODE; Runtime* R = needRT(L); R->world.applyImpulse(n, check3(L, 2) * R->stepDt, opt3(L, 3, vec3())); return 0; }
static int m_apply_central_force(lua_State* L) { NODE; Runtime* R = needRT(L); R->world.applyImpulse(n, check3(L, 2) * R->stepDt); return 0; }
static int m_apply_torque_impulse(lua_State* L) { NODE; Runtime* R = needRT(L); R->world.applyImpulse(n, {}, {}, check3(L, 2)); return 0; }
static int m_apply_torque(lua_State* L) { NODE; Runtime* R = needRT(L); R->world.applyImpulse(n, {}, {}, check3(L, 2) * R->stepDt); return 0; }
// Area3D
static int m_get_overlapping_bodies(lua_State* L) { NODE; auto v = needRT(L)->world.overlapping(n); lua_newtable(L); for (size_t i = 0; i < v.size(); i++) { pushNode(L, v[i]); lua_rawseti(L, -2, (lua_Integer)i + 1); } return 1; }
static int m_has_overlapping_bodies(lua_State* L) { NODE; lua_pushboolean(L, !needRT(L)->world.overlapping(n).empty()); return 1; }
static int m_overlaps_body(lua_State* L) { NODE; Node* b = checkNode(L, 2); auto v = needRT(L)->world.overlapping(n); lua_pushboolean(L, std::find(v.begin(), v.end(), b) != v.end()); return 1; }
// Timer
static int m_bplay(lua_State* L) { NODE; beh::play(*needRT(L), n, 1); return 0; }
static int m_bback(lua_State* L) { NODE; beh::play(*needRT(L), n, -1); return 0; }
static int m_btoggle(lua_State* L) { NODE; beh::play(*needRT(L), n, 0); return 0; }
static int m_bstop(lua_State* L) { NODE; beh::stop(*needRT(L), n); return 0; }
static int m_bplaying(lua_State* L) { NODE; lua_pushboolean(L, beh::isPlaying(*needRT(L), n)); return 1; }
static int m_bspawn(lua_State* L) { NODE; pushNode(L, beh::spawn(*needRT(L), n)); return 1; }
// 1.4: живая анимация
static int m_live_kick(lua_State* L) { NODE; vec3 v = check3(L, 2); lua_pushboolean(L, beh::liveKick(*needRT(L), n, v)); return 1; }
// 1.4: «Авто-персонаж»
static int m_ac_walk(lua_State* L) { NODE; vec3 p = check3(L, 2); lua_pushboolean(L, beh::autoWalk(*needRT(L), n, p, lua_toboolean(L, 3))); return 1; }
static int m_ac_stop(lua_State* L) { NODE; beh::autoStop(*needRT(L), n); return 0; }
static int m_ac_say(lua_State* L) { NODE; lua_pushboolean(L, beh::command(*needRT(L), n, luaL_checkstring(L, 2))); return 1; }
static int m_ac_doing(lua_State* L) { NODE; lua_pushstring(L, beh::commandStatus(*needRT(L), n).c_str()); return 1; }
// свои анимации: части тела задаются таблицей {рука_п = 90, голова = {поворот = 30}}
static void readPose(lua_State* L, int i, poses::Pose& out) {
  i = lua_absindex(L, i); std::string bad;
  lua_pushnil(L);
  while (lua_next(L, i)) {
    if (lua_type(L, -2) == LUA_TSTRING) {
      std::string part = lua_tostring(L, -2);
      if (part == "t" || part == "time") { lua_pop(L, 1); continue; }
      if (lua_isnumber(L, -1)) { if (!poses::add(out, part, "", (float)lua_tonumber(L, -1))) bad = part; }
      else if (lua_istable(L, -1)) {
        int sub = lua_gettop(L); lua_pushnil(L);
        while (lua_next(L, sub)) { if (lua_type(L, -2) == LUA_TSTRING && lua_isnumber(L, -1) && !poses::add(out, part, lua_tostring(L, -2), (float)lua_tonumber(L, -1))) bad = part + "." + lua_tostring(L, -2); lua_pop(L, 1); }
      } else bad = part;
    }
    lua_pop(L, 1);
    if (!bad.empty()) luaL_error(L, "нет такой части тела: «%s». Есть: корпус, голова, рука_п, рука_л, нога_п, нога_л, руки, ноги, присед, высота, кувырок, крен, кружение, хвост, крылья (по-английски: torso, head, arm_r, arm_l, leg_r, leg_l, arms, legs, crouch, lift, flip, roll, spin, tail, wings)", bad.c_str());
  }
}
// (имя, ключи [, по кругу]) или (имя, секунды, function(t) → части тела [, по кругу])
static std::shared_ptr<poses::Anim> readAnim(lua_State* L, int i) {
  auto a = std::make_shared<poses::Anim>();
  if (lua_type(L, i) == LUA_TNUMBER) {
    float len = clampf((float)lua_tonumber(L, i), .1f, 60.f); luaL_checktype(L, i + 1, LUA_TFUNCTION); a->loop = lua_toboolean(L, i + 2);
    int count = (int)std::ceil(len * 20);
    for (int k = 0; k <= count; k++) {
      poses::Key key; key.t = len * k / count;
      lua_pushvalue(L, i + 1); lua_pushnumber(L, key.t); lua_call(L, 1, 1);
      if (lua_istable(L, -1)) readPose(L, -1, key.values); else if (!lua_isnil(L, -1)) luaL_error(L, "функция анимации должна возвращать таблицу частей тела");
      lua_pop(L, 1); a->keys.push_back(std::move(key));
    }
    a->length = len;
  } else {
    luaL_checktype(L, i, LUA_TTABLE); a->loop = lua_toboolean(L, i + 1);
    int count = (int)lua_rawlen(L, i); if (count < 1 || count > 2000) luaL_error(L, "нужен список ключевых кадров: {{0}, {0.5, рука_п = 90}, {1}}");
    for (int k = 1; k <= count; k++) {
      lua_rawgeti(L, i, k); if (!lua_istable(L, -1)) luaL_error(L, "ключевой кадр №%d должен быть таблицей {время, часть = угол}", k);
      int kt = lua_gettop(L); poses::Key key; bool has = false;
      for (const char* f : {"t", "time"}) { if (lua_getfield(L, kt, f) == LUA_TNUMBER) key.t = (float)lua_tonumber(L, -1), has = true; lua_pop(L, 1); if (has) break; }
      if (!has) { if (lua_rawgeti(L, kt, 1) != LUA_TNUMBER) luaL_error(L, "в ключевом кадре №%d нет времени", k); key.t = (float)lua_tonumber(L, -1); lua_pop(L, 1); }
      readPose(L, kt, key.values); lua_pop(L, 1); a->keys.push_back(std::move(key));
    }
    std::stable_sort(a->keys.begin(), a->keys.end(), [](const poses::Key& x, const poses::Key& y) { return x.t < y.t; });
    a->length = std::max(a->keys.back().t, .1f);
  }
  return a;
}
static int m_ac_add_anim(lua_State* L) { NODE; const char* name = luaL_checkstring(L, 2); autochar::define(n, name, readAnim(L, 3)); return 0; }
static int g_define_anim(lua_State* L) { const char* name = luaL_checkstring(L, 1); autochar::define(nullptr, name, readAnim(L, 2)); return 0; }
static int m_ac_play(lua_State* L) { NODE; const char* name = luaL_checkstring(L, 2); int times = (int)luaL_optinteger(L, 3, 1); beh::cancelCommand(*needRT(L), n); lua_pushboolean(L, autochar::play(n, name, times)); return 1; }
static int m_ac_stop_anim(lua_State* L) { NODE; beh::cancelCommand(*needRT(L), n); autochar::stopAll(n); return 0; }
static int m_ac_pose(lua_State* L) { NODE; poses::Pose p; if (!lua_isnoneornil(L, 2)) { luaL_checktype(L, 2, LUA_TTABLE); readPose(L, 2, p); } autochar::setPose(n, std::move(p)); return 0; }
static int m_ac_teach(lua_State* L) { NODE; (void)n; const char* w = luaL_checkstring(L, 2); beh::teach(*needRT(L), w, luaL_optstring(L, 3, "")); return 0; }
static int m_ac_anims(lua_State* L) { NODE; auto v = autochar::animNames(n); lua_createtable(L, (int)v.size(), 0); for (size_t i = 0; i < v.size(); i++) { lua_pushstring(L, v[i].c_str()); lua_rawseti(L, -2, (lua_Integer)i + 1); } return 1; }
static int m_ac_busy(lua_State* L) { NODE; auto it = needRT(L)->beh.st.find(n->id); lua_pushboolean(L, (it != needRT(L)->beh.st.end() && it->second.prog.active()) || autochar::busy(n)); return 1; }
static int m_ac_kind(lua_State* L) { NODE; lua_pushstring(L, autochar::kindName(n).c_str()); return 1; }
// 1.2: AnimationPlayer и новые кирпичики
static int m_anplay(lua_State* L) { NODE; lua_pushboolean(L, beh::animPlay(*needRT(L), n, luaL_optstring(L, 2, ""), 1)); return 1; }
static int m_anback(lua_State* L) { NODE; lua_pushboolean(L, beh::animPlay(*needRT(L), n, luaL_optstring(L, 2, ""), -1)); return 1; }
static int m_anstop(lua_State* L) { NODE; beh::animStop(*needRT(L), n, true); return 0; }
static int m_anpause(lua_State* L) { NODE; beh::animStop(*needRT(L), n, false); return 0; }
static int m_anseek(lua_State* L) { NODE; beh::animSeek(*needRT(L), n, (float)luaL_checknumber(L, 2)); return 0; }
static int m_anplaying(lua_State* L) { NODE; lua_pushboolean(L, beh::animPlaying(*needRT(L), n)); return 1; }
static int m_anpos(lua_State* L) { NODE; lua_pushnumber(L, beh::animPosition(*needRT(L), n)); return 1; }
static int m_alist(lua_State* L) { NODE; auto v = beh::animList(*needRT(L), n); lua_newtable(L); for (size_t i = 0; i < v.size(); i++) { lua_pushstring(L, v[i].c_str()); lua_rawseti(L, -2, (lua_Integer)i + 1); } return 1; }
static int m_ahas(lua_State* L) { NODE; auto v = beh::animList(*needRT(L), n); lua_pushboolean(L, std::find(v.begin(), v.end(), std::string(luaL_checkstring(L, 2))) != v.end()); return 1; }
static int m_alen(lua_State* L) { NODE; auto v = anim::parse(n->s("animations")); const anim::Anim* a = anim::find(v, luaL_checkstring(L, 2)); lua_pushnumber(L, a ? a->length : 0); return 1; }
static int m_shake(lua_State* L) { NODE; beh::shake(*needRT(L), n, (float)luaL_optnumber(L, 2, .5)); return 0; }
static int m_respawn(lua_State* L) { NODE; beh::respawn(*needRT(L), n); return 0; }
static int m_tafire(lua_State* L) { NODE; beh::fireAction(*needRT(L), n); return 0; }
static int g_set_checkpoint(lua_State* L) { Runtime* R = needRT(L); Var v = toVar(L, 1); if (v.t != Var::VEC3) return luaL_error(L, "set_checkpoint(Vector3)"); R->beh.hasCheckpoint = true; R->beh.checkpoint = v.v.xyz(); return 0; }
// 1.1: суставы, колёса, здоровье, взрывы, переходы
static int m_joint_force(lua_State* L) { NODE; Runtime* R = needRT(L); auto it = R->world.joints.find(n->id); lua_pushnumber(L, it == R->world.joints.end() ? 0 : it->second.force); return 1; }
static int m_joint_torque(lua_State* L) { NODE; Runtime* R = needRT(L); auto it = R->world.joints.find(n->id); lua_pushnumber(L, it == R->world.joints.end() ? 0 : it->second.torque); return 1; }
static int m_joint_break(lua_State* L) { NODE; n->set("enabled", Var::Bool(false)); Runtime* R = needRT(L); R->world.joints.erase(n->id); R->emitSignal(n, "broken"); return 0; }
static int m_wheel_contact(lua_State* L) { NODE; Runtime* R = needRT(L); auto it = R->world.wheels.find(n->id); lua_pushboolean(L, it != R->world.wheels.end() && it->second.contact); return 1; }
static int m_wheel_rpm(lua_State* L) { NODE; Runtime* R = needRT(L); auto it = R->world.wheels.find(n->id); lua_pushnumber(L, it == R->world.wheels.end() ? 0 : it->second.rpm); return 1; }
static int m_wheel_skid(lua_State* L) { NODE; Runtime* R = needRT(L); auto it = R->world.wheels.find(n->id); lua_pushnumber(L, it == R->world.wheels.end() ? 0 : it->second.skid); return 1; }
static int m_wheel_ground(lua_State* L) { NODE; Runtime* R = needRT(L); auto it = R->world.wheels.find(n->id); pushNode(L, it == R->world.wheels.end() || !it->second.contact ? nullptr : it->second.ground); return 1; }
static int m_vehicle_speed(lua_State* L) { NODE; mat4 G = n->global(); vec3 f = -G.col(2); float l = length(f); lua_pushnumber(L, l > 0 ? dot(n->v3("linear_velocity"), f / l) : 0); return 1; }
static int m_damage(lua_State* L) { NODE; lua_pushboolean(L, beh::damage(*needRT(L), n, (float)luaL_checknumber(L, 2))); return 1; }
static int m_heal(lua_State* L) { NODE; lua_pushboolean(L, beh::damage(*needRT(L), n, -(float)luaL_checknumber(L, 2))); return 1; }
static int m_is_dead(lua_State* L) { NODE; Node* h = beh::healthOf(n); lua_pushboolean(L, h && h->f("health") <= 0); return 1; }
static int m_fire(lua_State* L) { NODE; lua_pushinteger(L, beh::fireImpulse(*needRT(L), n)); return 1; }
static int m_trigger(lua_State* L) { NODE; beh::trigger(*needRT(L), n); return 0; }
static int m_onscreen(lua_State* L) { NODE; Runtime* R = needRT(L); auto it = R->beh.st.find(n->id); lua_pushboolean(L, it != R->beh.st.end() && it->second.visible); return 1; }
static int m_start(lua_State* L) { NODE; Runtime* R = needRT(L); if (!lua_isnoneornil(L, 2)) n->set("wait_time", Var::Float(luaL_checknumber(L, 2))); R->timers[n->id] = {n->f("wait_time"), true}; return 0; }
static int m_stop(lua_State* L) { NODE; needRT(L)->timers[n->id].running = false; return 0; }
static int m_is_stopped(lua_State* L) { NODE; Runtime* R = needRT(L); auto it = R->timers.find(n->id); lua_pushboolean(L, it == R->timers.end() || !it->second.running); return 1; }

// звук, частицы, лучи
static int m_play(lua_State* L) { NODE; audio::play(needRT(L), n, (float)luaL_optnumber(L, 2, 0)); return 0; }
static int m_astop(lua_State* L) { NODE; audio::stop(n); return 0; }
static int m_is_playing(lua_State* L) { NODE; lua_pushboolean(L, audio::playing(n)); return 1; }
static int m_play_pos(lua_State* L) { NODE; lua_pushnumber(L, audio::position(n)); return 1; }
static int m_prestart(lua_State* L) { NODE; particles::restart(n); n->set("emitting", Var::Bool(true)); return 0; }
static int m_frestart(lua_State* L) { NODE; fluid::restart(n); return 0; }
static int m_fcount(lua_State* L) { NODE; lua_pushinteger(L, fluid::count(n)); return 1; }
static vec3 argV3(lua_State* L, int i, vec3 d) { LVec* q = toVec(L, i); return q ? vec3(q->v[0], q->v[1], q->v[2]) : d; }
static int m_fpour(lua_State* L) { NODE; vec3 at = argV3(L, 2, n->global().pos()), vel = argV3(L, 3, vec3());
  lua_pushinteger(L, fluid::pour(n, at, vel, (int)luaL_optinteger(L, 4, 50), (float)luaL_optnumber(L, 5, .2))); return 1; }
static const Runtime::RayRes* rayOf(lua_State* L, Node* n) { Runtime* R = needRT(L); auto it = R->rays.find(n->id); return it == R->rays.end() ? nullptr : &it->second; }
static int m_rc_colliding(lua_State* L) { NODE; auto r = rayOf(L, n); lua_pushboolean(L, r && r->hit); return 1; }
static int m_rc_point(lua_State* L) { NODE; auto r = rayOf(L, n); pushVec(L, 3, vec4(r ? r->pos : vec3(0, 0, 0), 0), 0, nullptr); return 1; }
static int m_rc_normal(lua_State* L) { NODE; auto r = rayOf(L, n); pushVec(L, 3, vec4(r ? r->normal : vec3(0, 0, 0), 0), 0, nullptr); return 1; }
static int m_rc_collider(lua_State* L) { NODE; auto r = rayOf(L, n); Runtime* R = needRT(L); Node* c = nullptr; if (r && r->hit) { auto it = R->nodes.find(r->collider); if (it != R->nodes.end() && !it->second->freed) c = it->second; } pushNode(L, c); return 1; }
static int m_rc_force(lua_State* L) { NODE; needRT(L)->updateRay(n); return 0; }

static std::vector<Method>& methods() {
  static std::vector<Method> m = {
    {"get_node", "Node", m_get_node, "get_node(путь)", "Объект по пути: \"Камера\", \"Игрок/Оружие\", \"../Враг\", \"/root/Главная/Счёт\"."},
    {"get_node_or_null", "Node", m_get_node_or_null, "get_node_or_null(путь)", "Как get_node, но вернёт nil, если объекта нет."},
    {"has_node", "Node", m_has_node, "has_node(путь)", "Есть ли объект по пути."},
    {"find_child", "Node", m_find_child, "find_child(имя, рекурсивно=true)", "Первый потомок с таким именем."},
    {"get_parent", "Node", m_get_parent, "get_parent()", "Родитель объекта."},
    {"get_children", "Node", m_get_children, "get_children()", "Таблица детей (массив)."},
    {"get_child", "Node", m_get_child, "get_child(индекс)", "Ребёнок по индексу (с 0; −1 — последний)."},
    {"get_child_count", "Node", m_get_child_count, "get_child_count()", "Число детей."},
    {"add_child", "Node", m_add_child, "add_child(объект)", "Добавить объект (созданный Node.new() или instantiate()) ребёнком. Вызовет его _ready."},
    {"remove_child", "Node", m_remove_child, "remove_child(объект)", "Убрать ребёнка из дерева (не удаляя)."},
    {"queue_free", "Node", m_queue_free, "queue_free()", "Удалить объект (со всеми детьми) в конце кадра."},
    {"is_inside_tree", "Node", m_is_inside_tree, "is_inside_tree()", "Находится ли объект в дереве сцены."},
    {"get_tree", "Node", m_get_tree, "get_tree()", "Дерево сцены (SceneTree): группы, смена сцены, пауза, выход."},
    {"get_path", "Node", m_get_path, "get_path()", "Абсолютный путь объекта."},
    {"duplicate", "Node", m_duplicate, "duplicate()", "Копия объекта со всеми детьми (добавьте через add_child)."},
    {"reparent", "Node", m_reparent, "reparent(новый_родитель, сохранить_положение=true)", "Перенести объект к другому родителю."},
    {"move_child", "Node", m_move_child, "move_child(ребёнок, индекс)", "Переставить ребёнка."},
    {"get_index", "Node", m_get_index, "get_index()", "Индекс среди братьев."},
    {"add_to_group", "Node", m_add_to_group, "add_to_group(группа)", "Добавить в группу."},
    {"remove_from_group", "Node", m_remove_from_group, "remove_from_group(группа)", "Убрать из группы."},
    {"is_in_group", "Node", m_is_in_group, "is_in_group(группа)", "Состоит ли в группе."},
    {"get_groups", "Node", m_get_groups, "get_groups()", "Список групп."},
    {"connect", "Node", m_connect, "connect(сигнал, функция) | connect(сигнал, объект, \"метод\")", "Подключить сигнал: connect(\"pressed\", on_pressed)."},
    {"disconnect", "Node", m_disconnect, "disconnect(сигнал, функция)", "Отключить сигнал."},
    {"is_connected", "Node", m_is_connected, "is_connected(сигнал, функция)", "Подключена ли функция."},
    {"emit_signal", "Node", m_emit_signal, "emit_signal(сигнал, ...)", "Послать сигнал (свой или встроенный) с аргументами."},
    {"call", "Node", m_call, "call(\"метод\", ...)", "Вызвать функцию скрипта по имени."},
    {"has_method", "Node", m_has_method, "has_method(\"метод\")", "Есть ли такая функция."},
    {"set", "Node", m_set, "set(\"свойство\", значение)", "Задать свойство по имени."},
    {"get", "Node", m_get, "get(\"свойство\")", "Прочитать свойство по имени."},
    {"get_class", "Node", m_get_class, "get_class()", "Тип объекта (\"MeshInstance3D\"…)."},
    {"is_class", "Node", m_is_class, "is_class(\"Тип\")", "Является ли объект типом (с учётом наследования)."},
    {"set_process", "Node", m_set_process, "set_process(вкл)", "Включить/выключить вызов _process."},
    {"set_physics_process", "Node", m_set_physics_process, "set_physics_process(вкл)", "Включить/выключить _physics_process."},
    {"is_processing", "Node", m_is_processing, "is_processing()", "Вызывается ли _process."},
    {"get_process_delta_time", "Node", m_get_process_delta_time, "get_process_delta_time()", "Длительность текущего шага, с."},
    {"get_physics_process_delta_time", "Node", m_get_process_delta_time, "get_physics_process_delta_time()", "Шаг физики, с."},
    {"set_script", "Node", m_set_script, "set_script(\"res://x.lua\")", "Сменить скрипт объекта."},
    {"translate", "Node3D", m_translate, "translate(смещение)", "Сдвиг в локальных осях объекта."},
    {"global_translate", "Node3D", m_global_translate, "global_translate(смещение)", "Сдвиг в мировых осях."},
    {"rotate", "Node3D", m_rotate, "rotate(ось, угол)", "Повернуть вокруг оси (в осях родителя), угол в радианах."},
    {"rotate_x", "Node3D", m_rotate_x, "rotate_x(угол)", "Повернуть вокруг X."},
    {"rotate_y", "Node3D", m_rotate_y, "rotate_y(угол)", "Повернуть вокруг Y."},
    {"rotate_z", "Node3D", m_rotate_z, "rotate_z(угол)", "Повернуть вокруг Z."},
    {"rotate_object_local", "Node3D", m_rotate_object_local, "rotate_object_local(ось, угол)", "Повернуть вокруг своей оси."},
    {"look_at", "Node3D", m_look_at, "look_at(цель, вверх=Vector3.UP)", "Развернуть −Z объекта на точку."},
    {"to_global", "Node3D", m_to_global, "to_global(точка)", "Из локальных координат в мировые."},
    {"to_local", "Node3D", m_to_local, "to_local(точка)", "Из мировых координат в локальные."},
    {"show", "Node3D", m_show, "show()", "Показать."}, {"hide", "Node3D", m_hide, "hide()", "Скрыть."},
    {"show", "Control", m_show, "show()", "Показать."}, {"hide", "Control", m_hide, "hide()", "Скрыть."},
    {"is_visible_in_tree", "Node", m_is_visible_in_tree, "is_visible_in_tree()", "Видим ли объект с учётом родителей."},
    {"make_current", "Camera3D", m_make_current, "make_current()", "Сделать камеру текущей."},
    {"is_current", "Camera3D", m_is_current, "is_current()", "Текущая ли камера."},
    {"project_ray_origin", "Camera3D", m_project_ray_origin, "project_ray_origin(точка_экрана)", "Начало луча из точки экрана (Vector2)."},
    {"project_ray_normal", "Camera3D", m_project_ray_normal, "project_ray_normal(точка_экрана)", "Направление луча из точки экрана."},
    {"unproject_position", "Camera3D", m_unproject_position, "unproject_position(точка)", "Точка мира → координаты на экране (Vector2)."},
    {"is_position_behind", "Camera3D", m_is_position_behind, "is_position_behind(точка)", "Находится ли точка позади камеры."},
    {"move_and_slide", "CharacterBody3D", m_move_and_slide, "move_and_slide()", "Двигать тело по velocity со скольжением вдоль стен и пола."},
    {"is_on_floor", "CharacterBody3D", m_is_on_floor, "is_on_floor()", "Стоит ли на полу (после move_and_slide)."},
    {"is_on_wall", "CharacterBody3D", m_is_on_wall, "is_on_wall()", "Касается ли стены."},
    {"is_on_ceiling", "CharacterBody3D", m_is_on_ceiling, "is_on_ceiling()", "Упёрся ли в потолок."},
    {"get_floor_normal", "CharacterBody3D", m_get_floor_normal, "get_floor_normal()", "Нормаль пола."},
    {"get_wall_normal", "CharacterBody3D", m_get_wall_normal, "get_wall_normal()", "Нормаль стены."},
    {"reset_physics_interpolation", "Node3D", m_reset_physics_interpolation, "reset_physics_interpolation()", "После телепорта: не сглаживать перемещение (объект и его дети сразу на новом месте)."},
    {"apply_impulse", "RigidBody3D", m_apply_impulse, "apply_impulse(импульс, [точка])", "Импульс в точке (смещение от начала тела в мировых осях): меняет линейную и угловую скорость."},
    {"apply_central_impulse", "RigidBody3D", m_apply_central_impulse, "apply_central_impulse(импульс)", "Импульс в центр масс."},
    {"apply_force", "RigidBody3D", m_apply_force, "apply_force(сила, [точка])", "Сила на текущий шаг физики, приложенная в точке."},
    {"apply_central_force", "RigidBody3D", m_apply_central_force, "apply_central_force(сила)", "Сила в центр масс на текущий шаг."},
    {"apply_torque", "RigidBody3D", m_apply_torque, "apply_torque(момент)", "Момент силы на текущий шаг (Н·м)."},
    {"apply_torque_impulse", "RigidBody3D", m_apply_torque_impulse, "apply_torque_impulse(импульс)", "Угловой импульс."},
    {"get_overlapping_bodies", "Area3D", m_get_overlapping_bodies, "get_overlapping_bodies()", "Тела внутри области."},
    {"has_overlapping_bodies", "Area3D", m_has_overlapping_bodies, "has_overlapping_bodies()", "Есть ли тела внутри."},
    {"overlaps_body", "Area3D", m_overlaps_body, "overlaps_body(тело)", "Находится ли тело внутри."},
    {"play", "Oscillator3D", m_bplay, "play()", "Ехать вперёд (к сдвигу)."}, {"play_backwards", "Oscillator3D", m_bback, "play_backwards()", "Ехать назад (к началу)."},
    {"toggle", "Oscillator3D", m_btoggle, "toggle()", "В другую сторону: дверь открыть / закрыть."}, {"stop", "Oscillator3D", m_bstop, "stop()", "Остановить."},
    {"is_playing", "Oscillator3D", m_bplaying, "is_playing()", "Едет ли сейчас."},
    {"play", "PathFollow3D", m_bplay, "play()", "Ехать по пути."}, {"play_backwards", "PathFollow3D", m_bback, "play_backwards()", "Ехать по пути назад."},
    {"stop", "PathFollow3D", m_bstop, "stop()", "Остановиться."}, {"is_playing", "PathFollow3D", m_bplaying, "is_playing()", "Едет ли сейчас."},
    {"brain", "Node", m_brain, "brain(имя, ситуация, функция, раз_в=0.25)", "Общее решение толпы: функция(объект) вызывается одна на всех, у кого совпали имя и ситуация, остальные получают её ответ. Например: brain(\"страж\", {ворота, вижу}, function(я) return \"атака\" end)."},
    {"soul", "Node", m_soul, "soul()", "Характер — свои постоянные числа у каждого объекта: delay (задержка реакции, с), pace (темп), side (−0.5…0.5), phase, nerve (0…1). Чтобы толпа не двигалась одинаково."},
    {"way_to", "Node3D", m_way_to, "way_to(цель, прыжок=0)", "Направление, куда шагнуть, чтобы дойти до объекта или точки в обход стен. Считается один раз на всех, кто идёт к той же цели. Второе значение — пора прыгать."},
    {"play", "OverTime", m_bplay, "play()", "Начать (после конца — заново)."}, {"stop", "OverTime", m_bstop, "stop()", "Остановить на месте."}, {"is_playing", "OverTime", m_bplaying, "is_playing()", "Идёт ли сейчас."},
    {"play", "Rotator3D", m_bplay, "play()", "Начать вращение."}, {"stop", "Rotator3D", m_bstop, "stop()", "Остановить вращение."},
    {"start", "Spawner3D", m_bplay, "start()", "Начать создавать копии."}, {"stop", "Spawner3D", m_bstop, "stop()", "Перестать создавать."},
    {"spawn", "Spawner3D", m_bspawn, "spawn()", "Создать одну копию прямо сейчас (возвращает её)."},
    {"start", "Lifetime", m_bplay, "start()", "Начать отсчёт заново."}, {"stop", "Lifetime", m_bstop, "stop()", "Остановить отсчёт."},
    {"is_on_screen", "VisibleOnScreenNotifier3D", m_onscreen, "is_on_screen()", "Видна ли коробка в кадре."},
    {"start", "Timer", m_start, "start(время=wait_time)", "Запустить таймер."},
    {"stop", "Timer", m_stop, "stop()", "Остановить таймер."},
    {"is_stopped", "Timer", m_is_stopped, "is_stopped()", "Остановлен ли таймер."},
    {"play", "AudioStreamPlayer", m_play, "play(с_секунды=0)", "Воспроизвести звук."}, {"stop", "AudioStreamPlayer", m_astop, "stop()", "Остановить звук."},
    {"is_playing", "AudioStreamPlayer", m_is_playing, "is_playing()", "Играет ли звук."}, {"get_playback_position", "AudioStreamPlayer", m_play_pos, "get_playback_position()", "Позиция воспроизведения, с."},
    {"play", "AudioStreamPlayer3D", m_play, "play(с_секунды=0)", "Воспроизвести звук в точке объекта."}, {"stop", "AudioStreamPlayer3D", m_astop, "stop()", "Остановить звук."},
    {"is_playing", "AudioStreamPlayer3D", m_is_playing, "is_playing()", "Играет ли звук."}, {"get_playback_position", "AudioStreamPlayer3D", m_play_pos, "get_playback_position()", "Позиция воспроизведения, с."},
    {"restart", "CPUParticles3D", m_prestart, "restart()", "Начать испускание заново (удобно для однократных взрывов)."},
    {"restart", "GPUParticles3D", m_prestart, "restart()", "Начать испускание заново (удобно для однократных взрывов)."},
    {"restart", "Fluid3D", m_frestart, "restart()", "Начать заново: начальный объём жидкости, газ — с нуля."},
    {"get_particle_count", "Fluid3D", m_fcount, "get_particle_count() → число", "Сколько частиц жидкости или газа сейчас."},
    {"pour", "Fluid3D", m_fpour, "pour(место, скорость, сколько = 50, радиус = 0.2) → добавлено", "Добавить частицы: вылить ведро воды, выпустить облако газа. Пример: self:pour(Vector3(0, 3, 0), Vector3(2, 0, 0), 100)."},
    {"is_colliding", "RayCast3D", m_rc_colliding, "is_colliding()", "Упирается ли луч во что-то."},
    {"get_collision_point", "RayCast3D", m_rc_point, "get_collision_point()", "Точка попадания (Vector3)."},
    {"get_collision_normal", "RayCast3D", m_rc_normal, "get_collision_normal()", "Нормаль поверхности в точке попадания."},
    {"get_collider", "RayCast3D", m_rc_collider, "get_collider()", "Объект, в который попал луч (или nil)."},
    {"force_raycast_update", "RayCast3D", m_rc_force, "force_raycast_update()", "Пересчитать луч прямо сейчас."},
    {"get_applied_force", "Joint3D", m_joint_force, "get_applied_force()", "Сила в суставе за прошлый шаг, Н (сравните с порогом разрушения)."},
    {"get_applied_torque", "Joint3D", m_joint_torque, "get_applied_torque()", "Крутящий момент в суставе за прошлый шаг, Н·м."},
    {"break_joint", "Joint3D", m_joint_break, "break_joint()", "Сломать сустав сейчас (сигнал broken)."},
    {"is_in_contact", "VehicleWheel3D", m_wheel_contact, "is_in_contact()", "Касается ли колесо земли."},
    {"get_rpm", "VehicleWheel3D", m_wheel_rpm, "get_rpm()", "Обороты колеса в минуту."},
    {"get_skidinfo", "VehicleWheel3D", m_wheel_skid, "get_skidinfo()", "Занос: 0 — сцепление, 1 — колесо полностью скользит."},
    {"get_contact_body", "VehicleWheel3D", m_wheel_ground, "get_contact_body()", "Тело под колесом (или nil)."},
    {"get_speed", "VehicleBody3D", m_vehicle_speed, "get_speed()", "Скорость вперёд, м/с (минус — назад). × 3,6 — км/ч."},
    {"damage", "Node", m_damage, "damage(урон)", "Нанести урон объекту со «Здоровьем» (сам Health или объект, в котором он лежит)."},
    {"heal", "Node", m_heal, "heal(сколько)", "Вылечить объект со «Здоровьем»."},
    {"is_dead", "Node", m_is_dead, "is_dead()", "Здоровье кончилось."},
    {"fire", "RadialImpulse3D", m_fire, "fire()", "Взрывная волна сейчас (возвращает число задетых тел)."},
    {"trigger", "SceneChanger", m_trigger, "trigger()", "Перейти на сцену (с задержкой из свойств)."},
    {"walk_to", "AutoCharacter3D", m_ac_walk, "walk_to(точка, бегом)", "Персонаж сам идёт в точку: обходит и перепрыгивает препятствия. По прибытии — сигнал arrived."},
    {"stop_walk", "AutoCharacter3D", m_ac_stop, "stop_walk()", "Остановиться."},
    {"say", "AutoCharacter3D", m_ac_say, "say(что_сделать)", "Команда словами: «подбеги к ящику и перепрыгни его», «сделай 3 шага назад, потом поклонись», «сядь и помаши». false — не понял (и сигнал unknown_command)."},
    {"teach", "AutoCharacter3D", m_ac_teach, "teach(слово, команды)", "Научить новому слову: teach(\"салтуха\", \"кувырок, потом прыжок\"). Без второго аргумента — забыть."},
    {"add_animation", "AutoCharacter3D", m_ac_add_anim, "add_animation(имя, ключи, по_кругу)", "Своя анимация по частям тела: {{0}, {0.4, рука_п = {вбок = 150}, голова = 15}, {1}} или (имя, секунды, function(t) … end). Потом play_animation(имя) или say(имя). Углы в градусах."},
    {"play_animation", "AutoCharacter3D", m_ac_play, "play_animation(имя, сколько_раз)", "Проиграть свою или готовую анимацию («поклон», «хлопки», «салют»…). false — такой нет."},
    {"stop_animation", "AutoCharacter3D", m_ac_stop_anim, "stop_animation()", "Прервать анимацию и команды."},
    {"pose", "AutoCharacter3D", m_ac_pose, "pose(части_тела)", "Держать позу: pose({рука_п = 90, голова = {поворот = 30}}). Можно менять каждый кадр; pose() — отпустить."},
    {"animations", "AutoCharacter3D", m_ac_anims, "animations()", "Список своих анимаций."},
    {"is_busy", "AutoCharacter3D", m_ac_busy, "is_busy()", "Ещё выполняет команду или анимацию. По окончании команд — сигнал command_finished."},
    {"doing", "AutoCharacter3D", m_ac_doing, "doing()", "Что персонаж делает сейчас (текст)."},
    {"kind_name", "AutoCharacter3D", m_ac_kind, "kind_name()", "Кем нейросеть считает модель: гуманоид, четвероногое, …"},
    {"kick", "LiveAnimation3D", m_live_kick, "kick(Vector3)", "Толкнуть живую анимацию: пружина качнётся в эту сторону (удар, выстрел, приземление)."},
    {"play", "AnimationPlayer", m_anplay, "play(имя)", "Проиграть анимацию с начала (или продолжить после pause)."},
    {"play_backwards", "AnimationPlayer", m_anback, "play_backwards(имя)", "Проиграть анимацию задом наперёд (дверь закрывается)."},
    {"stop", "AnimationPlayer", m_anstop, "stop()", "Остановить и вернуться в начало."},
    {"pause", "AnimationPlayer", m_anpause, "pause()", "Пауза: play() продолжит с того же места."},
    {"seek", "AnimationPlayer", m_anseek, "seek(секунды)", "Перейти к моменту анимации."},
    {"is_playing", "AnimationPlayer", m_anplaying, "is_playing()", "Идёт ли анимация."},
    {"get_current_animation_position", "AnimationPlayer", m_anpos, "get_current_animation_position()", "Текущее время анимации, с."},
    {"get_animation_list", "AnimationPlayer", m_alist, "get_animation_list()", "Имена всех анимаций (таблица)."},
    {"has_animation", "AnimationPlayer", m_ahas, "has_animation(имя)", "Есть ли анимация с таким именем."},
    {"get_animation_length", "AnimationPlayer", m_alen, "get_animation_length(имя)", "Длина анимации, с."},
    {"shake", "CameraShake", m_shake, "shake(сила)", "Тряхнуть камеру: 0.2 — слегка, 1 — сильно."},
    {"respawn", "Respawn", m_respawn, "respawn()", "Вернуть объект на контрольную точку сейчас."},
    {"fire", "TriggerAction", m_tafire, "fire()", "Выполнить действие, как будто кто-то вошёл."},
  };
  return m;
}

// ---------------- глобальные функции ----------------
static int g_print(lua_State* L) {
  std::string s; int n = lua_gettop(L); for (int i = 1; i <= n; i++) { size_t l; const char* t = luaL_tolstring(L, i, &l); if (i > 1) s += " "; s.append(t, l); lua_pop(L, 1); }
  logMsg(LogLevel::Script, s); return 0;
}
static int g_str(lua_State* L) { std::string s; int n = lua_gettop(L); for (int i = 1; i <= n; i++) { size_t l; const char* t = luaL_tolstring(L, i, &l); s.append(t, l); lua_pop(L, 1); } lua_pushstring(L, s.c_str()); return 1; }
static int g_push_error(lua_State* L) { luaL_where(L, 1); std::string w = lua_tostring(L, -1); Runtime* R = RT(L); std::string m = w + luaL_checkstring(L, 1); if (R) R->error(m); else loge("%s", m.c_str()); return 0; }
static int g_push_warning(lua_State* L) { luaL_where(L, 1); logw("%s%s", lua_tostring(L, -1), luaL_checkstring(L, 1)); return 0; }
static int g_lerp(lua_State* L) { if (toVec(L, 1)) return vm_lerp(L); float a = (float)luaL_checknumber(L, 1), b = (float)luaL_checknumber(L, 2), t = (float)luaL_checknumber(L, 3); lua_pushnumber(L, a + (b - a) * t); return 1; }
static int g_clamp(lua_State* L) { double x = luaL_checknumber(L, 1), a = luaL_checknumber(L, 2), b = luaL_checknumber(L, 3); lua_pushnumber(L, x < a ? a : x > b ? b : x); return 1; }
static int g_deg_to_rad(lua_State* L) { lua_pushnumber(L, luaL_checknumber(L, 1) * PI / 180); return 1; }
static int g_rad_to_deg(lua_State* L) { lua_pushnumber(L, luaL_checknumber(L, 1) * 180 / PI); return 1; }
static int g_sign(lua_State* L) { double x = luaL_checknumber(L, 1); lua_pushnumber(L, (x > 0) - (x < 0)); return 1; }
static int g_randf(lua_State* L) { lua_pushnumber(L, frand()); return 1; }
static int g_randf_range(lua_State* L) { double a = luaL_checknumber(L, 1), b = luaL_checknumber(L, 2); lua_pushnumber(L, a + (b - a) * frand()); return 1; }
static int g_randi(lua_State* L) { lua_pushinteger(L, (lua_Integer)(frand() * 2147483647.0)); return 1; }
static int g_randi_range(lua_State* L) { lua_Integer a = luaL_checkinteger(L, 1), b = luaL_checkinteger(L, 2); if (b < a) std::swap(a, b); lua_Integer r = a + (lua_Integer)(frand() * (double)(b - a + 1)); lua_pushinteger(L, std::min(r, b)); return 1; }
static int g_move_toward(lua_State* L) { if (toVec(L, 1)) return vm_move_toward(L); double f = luaL_checknumber(L, 1), t = luaL_checknumber(L, 2), d = luaL_checknumber(L, 3);
  lua_pushnumber(L, std::fabs(t - f) <= d ? t : f + (t > f ? d : -d)); return 1; }
static int g_lerp_angle(lua_State* L) { float a = (float)luaL_checknumber(L, 1), b = (float)luaL_checknumber(L, 2), t = (float)luaL_checknumber(L, 3); lua_pushnumber(L, a + wrapAngle(b - a) * t); return 1; }
static int g_wrapf(lua_State* L) { double x = luaL_checknumber(L, 1), a = luaL_checknumber(L, 2), b = luaL_checknumber(L, 3), r = b - a; if (r == 0) { lua_pushnumber(L, a); return 1; } double y = std::fmod(x - a, r); if (y < 0) y += r; lua_pushnumber(L, a + y); return 1; }
static int g_smoothstep(lua_State* L) { lua_pushnumber(L, sstep((float)luaL_checknumber(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3))); return 1; }
static int g_is_instance_valid(lua_State* L) { LNode* u = (LNode*)luaL_testudata(L, 1, NODE_MT); lua_pushboolean(L, u && lookup(L, u->id) != nullptr); return 1; }
static int g_export(lua_State* L) { luaL_checktype(L, 1, LUA_TTABLE); lua_pushvalue(L, 1); lua_rawsetp(L, LUA_REGISTRYINDEX, &K_EXPORT); lua_pushvalue(L, 1); return 1; }
static int g_go(lua_State* L) { luaL_checktype(L, 1, LUA_TFUNCTION); Runtime* R = needRT(L); runFn(R, L, lua_gettop(L) - 1, 0); return 0; }
static std::unique_ptr<Node> instantiate(lua_State* L, const std::string& path) {
  std::string text; std::string a = project::abs(path);
  lua_rawgetp(L, LUA_REGISTRYINDEX, &K_SCENES); lua_getfield(L, -1, path.c_str());
  if (lua_isstring(L, -1)) text = lua_tostring(L, -1); else { if (!fs::readText(a, text)) { lua_pop(L, 2); luaL_error(L, "не найдена сцена %s", path.c_str()); return nullptr; }
    lua_pushstring(L, text.c_str()); lua_setfield(L, -3, path.c_str()); }
  lua_pop(L, 2); std::string err; auto n = loadSceneText(text, &err); if (!n) luaL_error(L, "сцена %s: %s", path.c_str(), err.c_str()); return n;
}
static int ps_instantiate(lua_State* L) { luaL_checkudata(L, 1, SCENE_MT); lua_getiuservalue(L, 1, 1); std::string path = lua_tostring(L, -1); lua_pop(L, 1);
  Runtime* R = needRT(L); auto n = instantiate(L, path); Node* raw = n.get(); R->orphans.push_back(std::move(n)); R->registerNode(raw); pushNode(L, raw); return 1; }
static int g_require(lua_State* L);
static int g_load(lua_State* L) {
  std::string p = luaL_checkstring(L, 1); std::string e = fs::ext(p);
  if (e == ".tscn" || e == ".scn") { lua_newuserdatauv(L, 1, 1); lua_pushstring(L, p.c_str()); lua_setiuservalue(L, -2, 1); luaL_setmetatable(L, SCENE_MT); return 1; }
  if (e == ".lua") return g_require(L);
  return luaL_error(L, "load: поддерживаются сцены .tscn и модули .lua (%s)", p.c_str());
}
static void setEnvMeta(lua_State* L) { lua_rawgetp(L, LUA_REGISTRYINDEX, &K_ENVMT); lua_setmetatable(L, -2); }
static int g_require(lua_State* L) {
  std::string p = luaL_checkstring(L, 1); if (p.rfind("res://", 0) != 0) p = "res://" + p; if (fs::ext(p) != ".lua") p += ".lua";
  lua_rawgetp(L, LUA_REGISTRYINDEX, &K_MODULES); lua_getfield(L, -1, p.c_str()); if (!lua_isnil(L, -1)) return 1; lua_pop(L, 1);
  std::string code; if (!fs::readText(project::abs(p), code)) return luaL_error(L, "require: нет файла %s", p.c_str());
  if (luaL_loadbuffer(L, code.data(), code.size(), ("@" + p).c_str()) != LUA_OK) return lua_error(L);
  lua_newtable(L); setEnvMeta(L); lua_setupvalue(L, -2, 1);
  lua_call(L, 0, 1); if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_pushboolean(L, 1); }
  lua_pushvalue(L, -1); lua_setfield(L, -3, p.c_str()); return 1;
}
static int g_node_new(lua_State* L) { const char* t = luaL_checkstring(L, lua_istable(L, 1) ? 2 : 1); if (!classdb::get(t)) return luaL_error(L, "нет класса %s", t);
  Runtime* R = needRT(L); auto n = makeNode(t, luaL_optstring(L, lua_istable(L, 1) ? 3 : 2, t)); Node* raw = n.get(); R->orphans.push_back(std::move(n)); R->registerNode(raw); pushNode(L, raw); return 1; }
static int g_class_new(lua_State* L) { const char* t = lua_tostring(L, lua_upvalueindex(1)); Runtime* R = needRT(L);
  auto n = makeNode(t, luaL_optstring(L, lua_istable(L, 1) ? 2 : 1, t)); Node* raw = n.get(); R->orphans.push_back(std::move(n)); R->registerNode(raw); pushNode(L, raw); return 1; }
// Input
static int in_pressed(lua_State* L) { Runtime* R = needRT(L); lua_pushboolean(L, R->actionPressed(luaL_checkstring(L, 1))); return 1; }
static int in_just_pressed(lua_State* L) { Runtime* R = needRT(L); lua_pushboolean(L, R->actionJust(luaL_checkstring(L, 1), true)); return 1; }
static int in_just_released(lua_State* L) { Runtime* R = needRT(L); lua_pushboolean(L, R->actionJust(luaL_checkstring(L, 1), false)); return 1; }
static int in_strength(lua_State* L) { Runtime* R = needRT(L); float s = 0; R->actionPressed(luaL_checkstring(L, 1), &s); lua_pushnumber(L, s); return 1; }
static int in_axis(lua_State* L) { Runtime* R = needRT(L); float a = 0, b = 0; R->actionPressed(luaL_checkstring(L, 1), &a); R->actionPressed(luaL_checkstring(L, 2), &b); lua_pushnumber(L, b - a); return 1; }
static int in_vector(lua_State* L) { Runtime* R = needRT(L); float s[4] = {}; for (int i = 0; i < 4; i++) R->actionPressed(luaL_checkstring(L, i + 1), &s[i]);
  vec2 v{s[1] - s[0], s[3] - s[2]}; float l = length(v); if (l > 1) v = v * (1 / l); push2(L, v); return 1; }
static int in_key(lua_State* L) { Runtime* R = needRT(L); int c = lua_type(L, 1) == LUA_TNUMBER ? (int)lua_tointeger(L, 1) : game::keyCode(luaL_checkstring(L, 1)); lua_pushboolean(L, c >= 0 && R->keyDown(c)); return 1; }
static int in_mouse_btn(lua_State* L) { Runtime* R = needRT(L); int b = (int)luaL_checkinteger(L, 1); lua_pushboolean(L, b >= 1 && b <= 8 && R->keyDown(600 + b - 1)); return 1; }
static int in_mouse_pos(lua_State* L) { push2(L, needRT(L)->mouse); return 1; }
static int in_mouse_motion(lua_State* L) { push2(L, needRT(L)->motion); return 1; }
static int in_wheel(lua_State* L) { lua_pushnumber(L, needRT(L)->wheel); return 1; }
static int in_set_mode(lua_State* L) { needRT(L)->mouseMode = (int)luaL_checkinteger(L, 1); return 0; }
static int in_get_mode(lua_State* L) { lua_pushinteger(L, needRT(L)->mouseMode); return 1; }
static int in_index(lua_State* L) { const char* k = luaL_checkstring(L, 2); if (!strcmp(k, "mouse_mode")) { Runtime* R = RT(L); lua_pushinteger(L, R ? R->mouseMode : 0); return 1; } lua_pushnil(L); return 1; }
static int in_newindex(lua_State* L) { const char* k = luaL_checkstring(L, 2); if (!strcmp(k, "mouse_mode")) { needRT(L)->mouseMode = (int)luaL_checkinteger(L, 3); return 0; } lua_rawset(L, 1); return 0; }
// Engine / Time / Physics
static int en_fps(lua_State* L) { lua_pushnumber(L, needRT(L)->fps); return 1; }
static int en_frames(lua_State* L) { lua_pushinteger(L, (lua_Integer)needRT(L)->frames); return 1; }
static int en_pframes(lua_State* L) { lua_pushinteger(L, (lua_Integer)needRT(L)->physFrames); return 1; }
static int en_index(lua_State* L) { const char* k = luaL_checkstring(L, 2); if (!strcmp(k, "time_scale")) { Runtime* R = RT(L); lua_pushnumber(L, R ? R->timeScale : 1); return 1; } lua_pushnil(L); return 1; }
static int en_newindex(lua_State* L) { const char* k = luaL_checkstring(L, 2); if (!strcmp(k, "time_scale")) { needRT(L)->timeScale = (float)luaL_checknumber(L, 3); return 0; } lua_rawset(L, 1); return 0; }
// ProjectSettings: любая настройка проекта из скрипта — меню графики в игре, режим «слабый компьютер», замедление мира
static const game::Setting* psFind(lua_State* L) { const char* k = luaL_checkstring(L, 1); const game::Setting* d = game::findSetting(k); if (!d) luaL_error(L, "нет настройки «%s» (имя — правой кнопкой по строке в окне «Настройки проекта»)", k); return d; }
static int ps_get(lua_State* L) {
  const game::Setting* d = psFind(L); Var v = game::settingValue(needRT(L)->cfg, *d); pushVar(L, v);
  if (lua_type(L, -1) == LUA_TNUMBER && !lua_isinteger(L, -1)) { char b[32]; snprintf(b, sizeof b, "%.7g", lua_tonumber(L, -1)); lua_pushnumber(L, atof(b)); }   // 9.8, а не 9.8000001907349
  return 1; }
static int ps_set(lua_State* L) {
  const game::Setting* d = psFind(L); Runtime* R = needRT(L); if (!game::setSettingValue(R->cfg, *d, toVar(L, 2))) return luaL_error(L, "настройка «%s»: неподходящее значение", lua_tostring(L, 1));
  if (!strcmp(d->key, "time_scale")) R->timeScale = R->cfg.timeScale; if (!strcmp(d->sec, "physics")) R->applyWorld(); return 0;
}
static int ps_reset(lua_State* L) { const game::Setting* d = psFind(L); Runtime* R = needRT(L); game::resetSetting(R->cfg, *d); if (!strcmp(d->sec, "physics")) R->applyWorld(); return 0; }
static int ps_list(lua_State* L) { lua_newtable(L); int i = 0; for (auto& d : game::settingsTable()) { lua_pushstring(L, d.path().c_str()); lua_rawseti(L, -2, ++i); } return 1; }
static double s_t0 = nowSec();
static int tm_msec(lua_State* L) { lua_pushinteger(L, (lua_Integer)((nowSec() - s_t0) * 1000)); return 1; }
static int tm_usec(lua_State* L) { lua_pushinteger(L, (lua_Integer)((nowSec() - s_t0) * 1e6)); return 1; }
static int tm_unix(lua_State* L) { lua_pushnumber(L, (double)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count() / 1000.0); return 1; }
static int ph_raycast(lua_State* L) {
  Runtime* R = needRT(L); vec3 a = check3(L, 1), b = check3(L, 2); std::vector<uint64_t> ex;
  if (lua_istable(L, 3)) { int n = (int)lua_rawlen(L, 3); for (int i = 1; i <= n; i++) { lua_rawgeti(L, 3, i); if (Node* q = toNode(L, -1)) ex.push_back(q->id); lua_pop(L, 1); } }
  else if (Node* q = toNode(L, 3)) ex.push_back(q->id);
  phys::Hit h; if (!R->world.raycast(a, b, h, ex)) { lua_pushnil(L); return 1; }
  lua_createtable(L, 0, 4); push3(L, h.pos); lua_setfield(L, -2, "position"); push3(L, h.normal); lua_setfield(L, -2, "normal"); pushNode(L, h.collider); lua_setfield(L, -2, "collider");
  lua_pushnumber(L, h.t); lua_setfield(L, -2, "distance"); return 1;
}
static uint32_t optMask(lua_State* L, int i) { return lua_isnumber(L, i) ? (uint32_t)lua_tointeger(L, i) : 0xFFFFFFFFu; }
static void pushNodes(lua_State* L, const std::vector<Node*>& v) { lua_createtable(L, (int)v.size(), 0); for (size_t i = 0; i < v.size(); i++) { pushNode(L, v[i]); lua_rawseti(L, -2, (lua_Integer)i + 1); } }
static int ph_explode(lua_State* L) { Runtime* R = needRT(L); lua_pushinteger(L, R->world.explode(check3(L, 1), (float)luaL_checknumber(L, 2), (float)luaL_checknumber(L, 3), (float)luaL_optnumber(L, 4, .3), optMask(L, 5))); return 1; }
static int ph_overlap_sphere(lua_State* L) { Runtime* R = needRT(L); pushNodes(L, R->world.overlapSphere(check3(L, 1), (float)luaL_checknumber(L, 2), optMask(L, 3))); return 1; }
static int ph_overlap_box(lua_State* L) { Runtime* R = needRT(L); pushNodes(L, R->world.overlapBox(translate(check3(L, 1)), check3(L, 2), optMask(L, 3))); return 1; }
static int ph_sphere_cast(lua_State* L) {
  Runtime* R = needRT(L); vec3 a = check3(L, 1), b = check3(L, 2); float r = (float)luaL_checknumber(L, 3); std::vector<uint64_t> ex;
  if (lua_istable(L, 4)) { int n = (int)lua_rawlen(L, 4); for (int i = 1; i <= n; i++) { lua_rawgeti(L, 4, i); if (Node* q = toNode(L, -1)) ex.push_back(q->id); lua_pop(L, 1); } }
  else if (Node* q = toNode(L, 4)) ex.push_back(q->id);
  phys::Hit h; if (!R->world.sphereCast(a, b, r, h, ex)) { lua_pushnil(L); return 1; }
  lua_createtable(L, 0, 4); push3(L, h.pos); lua_setfield(L, -2, "position"); push3(L, h.normal); lua_setfield(L, -2, "normal"); pushNode(L, h.collider); lua_setfield(L, -2, "collider");
  lua_pushnumber(L, h.t); lua_setfield(L, -2, "distance"); return 1;
}
static int g_game_get(lua_State* L) { Runtime* R = needRT(L); auto it = R->vars.find(luaL_checkstring(L, 1)); if (it == R->vars.end()) { lua_settop(L, 2); return 1; } pushVar(L, it->second); return 1; }
static int g_game_set(lua_State* L) { Runtime* R = needRT(L); R->vars[luaL_checkstring(L, 1)] = toVar(L, 2); return 0; }
static int g_game_add(lua_State* L) { Runtime* R = needRT(L); Var& v = R->vars[luaL_checkstring(L, 1)]; v = Var::Float(v.num() + luaL_optnumber(L, 2, 1)); lua_pushnumber(L, v.f); return 1; }
static int g_tr(lua_State* L) { Runtime* R = RT(L); std::string k = luaL_checkstring(L, 1); lua_pushstring(L, R ? R->tr(k).c_str() : k.c_str()); return 1; }
static int g_set_locale(lua_State* L) { needRT(L)->locale = luaL_checkstring(L, 1); return 0; }
static int g_get_locale(lua_State* L) { Runtime* R = RT(L); lua_pushstring(L, R ? R->locale.c_str() : ""); return 1; }
static int g_get_locales(lua_State* L) { Runtime* R = needRT(L); lua_newtable(L); int i = 1; for (auto& kv : R->translations) { lua_pushstring(L, kv.first.c_str()); lua_rawseti(L, -2, i++); } return 1; }
static int g_damage(lua_State* L) { Node* n = toNode(L, 1); if (!n) return luaL_typeerror(L, 1, "Node"); lua_pushboolean(L, beh::damage(*needRT(L), n, (float)luaL_checknumber(L, 2))); return 1; }
static int ph_index(lua_State* L) { const char* k = luaL_checkstring(L, 2); if (!strcmp(k, "gravity")) { Runtime* R = RT(L); push3(L, R ? R->world.gravity : vec3(0, -9.8f, 0)); return 1; } lua_pushnil(L); return 1; }
static int ph_newindex(lua_State* L) { const char* k = luaL_checkstring(L, 2); if (!strcmp(k, "gravity")) { needRT(L)->world.gravity = check3(L, 3); return 0; } lua_rawset(L, 1); return 0; }
// SceneTree
static std::vector<Node*> inGroup(Runtime* R, const std::string& g) { std::vector<Node*> r; if (R->scene) R->scene->walk([&](Node* q) { if (!q->freed && std::find(q->groups.begin(), q->groups.end(), g) != q->groups.end()) r.push_back(q); }); return r; }
static int tr_nodes_in_group(lua_State* L) { Runtime* R = needRT(L); auto v = inGroup(R, luaL_checkstring(L, 2)); lua_newtable(L); for (size_t i = 0; i < v.size(); i++) { pushNode(L, v[i]); lua_rawseti(L, -2, (lua_Integer)i + 1); } return 1; }
static int tr_first_in_group(lua_State* L) { Runtime* R = needRT(L); auto v = inGroup(R, luaL_checkstring(L, 2)); pushNode(L, v.empty() ? nullptr : v[0]); return 1; }
static int tr_call_group(lua_State* L) { Runtime* R = needRT(L); auto v = inGroup(R, luaL_checkstring(L, 2)); const char* m = luaL_checkstring(L, 3); int na = lua_gettop(L) - 3;
  for (Node* q : v) { pushNode(L, q); int p = lua_gettop(L); nodeGet(L, q, m, p, true); if (lua_isfunction(L, -1)) { for (int a = 0; a < na; a++) lua_pushvalue(L, 4 + a); runFn(R, L, na, q->id); } else lua_pop(L, 1); lua_pop(L, 1); }
  return 0; }
static int tr_change_scene(lua_State* L) { needRT(L)->changeScene(luaL_checkstring(L, 2)); return 0; }
static int tr_reload(lua_State* L) { needRT(L)->reload = true; return 0; }
static int tr_quit(lua_State* L) { needRT(L)->quit = true; return 0; }
static int tr_create_timer(lua_State* L) { Runtime* R = needRT(L); double t = luaL_checknumber(L, 2); luaL_checktype(L, 3, LUA_TFUNCTION); lua_pushvalue(L, 3); int ref = luaL_ref(L, LUA_REGISTRYINDEX); R->delayed.push_back({R->time + t, ref}); return 0; }
static int tr_index(lua_State* L) {
  const char* k = luaL_checkstring(L, 2); Runtime* R = needRT(L);
  if (!strcmp(k, "paused")) { lua_pushboolean(L, R->paused); return 1; }
  if (!strcmp(k, "current_scene") || !strcmp(k, "root")) { pushNode(L, R->scene.get()); return 1; }
  static const luaL_Reg fns[] = {{"get_nodes_in_group", tr_nodes_in_group}, {"get_first_node_in_group", tr_first_in_group}, {"call_group", tr_call_group}, {"change_scene_to_file", tr_change_scene},
    {"reload_current_scene", tr_reload}, {"quit", tr_quit}, {"create_timer", tr_create_timer}, {nullptr, nullptr}};
  for (auto* f = fns; f->name; f++) if (!strcmp(f->name, k)) { lua_pushcfunction(L, f->func); return 1; }
  lua_pushnil(L); return 1;
}
static int tr_newindex(lua_State* L) { const char* k = luaL_checkstring(L, 2); if (!strcmp(k, "paused")) { needRT(L)->paused = lua_toboolean(L, 3); return 0; } return luaL_error(L, "SceneTree: нельзя задать %s", k); }
// InputEvent
static int ev_is_action(lua_State* L, int mode) {
  luaL_checktype(L, 1, LUA_TTABLE); std::string a = luaL_checkstring(L, 2); Runtime* R = needRT(L);
  lua_getfield(L, 1, "_code"); int code = (int)lua_tointeger(L, -1); lua_getfield(L, 1, "pressed"); bool pr = lua_toboolean(L, -1); lua_getfield(L, 1, "echo"); bool echo = lua_toboolean(L, -1); lua_pop(L, 3);
  bool match = false; for (auto& ac : R->cfg.actions) if (ac.first == a) for (auto& k : ac.second) if (game::keyCode(k) == code) match = true;
  lua_pushboolean(L, match && (mode == 0 || (mode == 1 && pr && !echo) || (mode == 2 && !pr))); return 1;
}
static int ev_is_action_pressed(lua_State* L) { return ev_is_action(L, 1); }
static int ev_is_action_released(lua_State* L) { return ev_is_action(L, 2); }
static int ev_is_action_any(lua_State* L) { return ev_is_action(L, 0); }
static int ev_is_pressed(lua_State* L) { lua_getfield(L, 1, "pressed"); return 1; }

static void reg(lua_State* L, const char* name, lua_CFunction f) { lua_pushcfunction(L, f); lua_setfield(L, -2, name); }
static char K_TWSTEP;
static const char* kTweenLua = R"LUA(
local api = ...
local list = {}
local Tw = {}; Tw.__index = Tw
local function ease(t, e)
  if e == "in" then return t * t elseif e == "out" then return 1 - (1 - t) * (1 - t)
  elseif e == "in_out" then if t < 0.5 then return 2 * t * t else return 1 - 2 * (1 - t) * (1 - t) end
  elseif e == "sine" then return 0.5 - math.cos(t * math.pi) * 0.5
  elseif e == "back" then local c = 1.70158; return 1 + (c + 1) * (t - 1) ^ 3 + c * (t - 1) ^ 2
  elseif e == "elastic" then if t == 0 or t == 1 then return t end return 2 ^ (-10 * t) * math.sin((t * 10 - 0.75) * (2 * math.pi) / 3) + 1
  elseif e == "bounce" then local n, d = 7.5625, 2.75
    if t < 1 / d then return n * t * t elseif t < 2 / d then t = t - 1.5 / d return n * t * t + 0.75
    elseif t < 2.5 / d then t = t - 2.25 / d return n * t * t + 0.9375 else t = t - 2.625 / d return n * t * t + 0.984375 end
  end
  return t
end
local function add(self, st) if self.par or self.nextPar then st.par = #self.steps > 0 end self.nextPar = false; table.insert(self.steps, st); self.last = st; return self end
function Tw:tween_property(obj, prop, to, dur) return add(self, {k = "p", obj = obj, prop = prop, to = to, dur = math.max(dur or 1, 1e-6), e = self.e}) end
function Tw:tween_interval(t) return add(self, {k = "i", dur = math.max(t or 0, 0)}) end
function Tw:tween_callback(f) return add(self, {k = "c", f = f, dur = 0}) end
function Tw:tween_method(f, a, b, dur) return add(self, {k = "m", f = f, a = a, b = b, dur = math.max(dur or 1, 1e-6), e = self.e}) end
function Tw:set_ease(e) if self.last then self.last.e = e end self.e = e return self end
function Tw:set_trans(e) return self:set_ease(e) end
function Tw:from(v) if self.last then self.last.from = v end return self end
function Tw:as_relative() if self.last then self.last.rel = true end return self end
function Tw:set_parallel(b) self.par = (b ~= false) return self end
function Tw:parallel() self.nextPar = true return self end
function Tw:set_loops(n) self.loops = n or 0 return self end
function Tw:on_finished(f) self.fin = f return self end
function Tw:kill() self.dead = true end
function Tw:pause() self.paused = true end
function Tw:play() self.paused = false end
function Tw:is_running() return not self.dead and not self.paused end
function api.create_tween() local t = setmetatable({steps = {}, i = 1, loops = 1, done = 0}, Tw); table.insert(list, t); return t end
function api.tween(obj, prop, to, dur, e, cb)   -- коротко: tween(self, "position", Vector3(0, 2, 0), 0.5, "out", function() ... end)
  if type(e) == "function" then cb, e = e, nil end
  local t = api.create_tween(); t:tween_property(obj, prop, to, dur); if e then t:set_ease(e) end; if cb then t:tween_callback(cb) end; return t
end
local function valid(o) return o == nil or type(o) ~= "userdata" or api.is_instance_valid(o) end
local function run(tw, st, dt)
  if not st.started then st.started = true; st.t = 0
    if st.k == "p" then if not valid(st.obj) then return true end st.a = st.from ~= nil and st.from or st.obj[st.prop]; st.b = st.rel and (st.a + st.to) or st.to end
    if st.k == "c" then st.f() return true end
  end
  st.t = st.t + dt; local k = math.min(st.t / math.max(st.dur, 1e-6), 1); local e = ease(k, st.e)
  if st.k == "p" then if not valid(st.obj) then return true end st.obj[st.prop] = st.a + (st.b - st.a) * e
  elseif st.k == "m" then st.f(st.a + (st.b - st.a) * e) end
  return k >= 1
end
return function(dt)
  local i = 1
  while i <= #list do
    local tw = list[i]; local ok, err = true, nil
    if not tw.dead and not tw.paused and #tw.steps > 0 then
      ok, err = pcall(function()
        local j = tw.i; local allDone = true
        repeat
          local st = tw.steps[j]; if not st.finished then if run(tw, st, dt) then st.finished = true else allDone = false end end
          j = j + 1
        until j > #tw.steps or not tw.steps[j].par
        if allDone then tw.i = j end
        if tw.i > #tw.steps then
          tw.done = tw.done + 1
          if tw.loops == 0 or tw.done < tw.loops then tw.i = 1; for _, st in ipairs(tw.steps) do st.finished = false; st.started = false end
          else tw.dead = true; if tw.fin then tw.fin() end end
        end
      end)
    end
    if not ok then tw.dead = true; api.push_error("Tween: " .. tostring(err)) end
    if tw.dead then table.remove(list, i) else i = i + 1 end
  end
end
)LUA";

static void buildAPI(lua_State* L) {
  luaL_openlibs(L);
  // метатаблицы
  luaL_newmetatable(L, VEC_MT); reg(L, "__index", vec_index); reg(L, "__newindex", vec_newindex); reg(L, "__tostring", vec_tostring); reg(L, "__concat", vec_concat);
  reg(L, "__add", vec_add); reg(L, "__sub", vec_sub); reg(L, "__mul", vec_mul); reg(L, "__div", vec_div); reg(L, "__unm", vec_unm); reg(L, "__eq", vec_eq); reg(L, "__len", vec_len); lua_pop(L, 1);
  luaL_newmetatable(L, NODE_MT); reg(L, "__index", node_index); reg(L, "__newindex", node_newindex); reg(L, "__tostring", node_tostring); reg(L, "__eq", node_eq);
  lua_pushliteral(L, "Node"); lua_setfield(L, -2, "__name"); lua_pop(L, 1);
  luaL_newmetatable(L, SCENE_MT); lua_newtable(L); reg(L, "instantiate", ps_instantiate); lua_setfield(L, -2, "__index"); lua_pop(L, 1);
  luaL_newmetatable(L, TREE_MT); reg(L, "__index", tr_index); reg(L, "__newindex", tr_newindex); lua_pop(L, 1);
  luaL_newmetatable(L, EVENT_MT); lua_newtable(L); reg(L, "is_action_pressed", ev_is_action_pressed); reg(L, "is_action_released", ev_is_action_released);
  reg(L, "is_action", ev_is_action_any); reg(L, "is_pressed", ev_is_pressed); lua_setfield(L, -2, "__index"); lua_pop(L, 1);
  lua_newtable(L); lua_newtable(L); lua_pushliteral(L, "v"); lua_setfield(L, -2, "__mode"); lua_setmetatable(L, -2); lua_rawsetp(L, LUA_REGISTRYINDEX, &K_NODES);
  lua_newtable(L); lua_rawsetp(L, LUA_REGISTRYINDEX, &K_SIG);
  lua_newtable(L); lua_rawsetp(L, LUA_REGISTRYINDEX, &K_MODULES);
  lua_newtable(L); lua_rawsetp(L, LUA_REGISTRYINDEX, &K_SCENES);
  lua_newuserdatauv(L, 1, 0); luaL_setmetatable(L, TREE_MT); lua_rawsetp(L, LUA_REGISTRYINDEX, &K_TREE);
  lua_newtable(L); reg(L, "__index", env_index); reg(L, "__newindex", env_newindex); lua_rawsetp(L, LUA_REGISTRYINDEX, &K_ENVMT);
  // таблица API: безопасная часть стандартной библиотеки + движок
  lua_newtable(L); int api = lua_gettop(L);
  static const char* base[] = {"assert", "error", "ipairs", "next", "pairs", "pcall", "xpcall", "rawequal", "rawget", "rawlen", "rawset", "select", "setmetatable",
    "getmetatable", "tonumber", "tostring", "type", "collectgarbage", "math", "string", "table", "utf8", "coroutine", nullptr};
  for (const char** b = base; *b; b++) { lua_getglobal(L, *b); lua_setfield(L, api, *b); }
  lua_getglobal(L, "table"); lua_getfield(L, -1, "unpack"); lua_setfield(L, api, "unpack"); lua_pop(L, 1);
  lua_newtable(L); lua_getglobal(L, "os"); for (const char* k : {"clock", "time", "date", "difftime"}) { lua_getfield(L, -1, k); lua_setfield(L, -3, k); } lua_pop(L, 1); lua_setfield(L, api, "os");
  static const luaL_Reg g[] = {{"print", g_print}, {"prints", g_print}, {"str", g_str}, {"push_error", g_push_error}, {"push_warning", g_push_warning}, {"lerp", g_lerp}, {"clamp", g_clamp},
    {"clampf", g_clamp}, {"clampi", g_clamp}, {"deg_to_rad", g_deg_to_rad}, {"rad_to_deg", g_rad_to_deg}, {"sign", g_sign}, {"randf", g_randf}, {"randf_range", g_randf_range},
    {"randi", g_randi}, {"randi_range", g_randi_range}, {"move_toward", g_move_toward}, {"lerp_angle", g_lerp_angle}, {"wrapf", g_wrapf}, {"smoothstep", g_smoothstep},
    {"is_instance_valid", g_is_instance_valid}, {"export", g_export}, {"go", g_go}, {"load", g_load}, {"preload", g_load}, {"require", g_require},
    {"game_get", g_game_get}, {"set_checkpoint", g_set_checkpoint}, {"game_set", g_game_set}, {"game_add", g_game_add}, {"tr", g_tr}, {"set_locale", g_set_locale}, {"get_locale", g_get_locale},
    {"get_locales", g_get_locales}, {"damage", g_damage}, {"define_animation", g_define_anim}, {nullptr, nullptr}};
  for (auto* f = g; f->name; f++) reg(L, f->name, f->func);
  lua_pushnumber(L, PI); lua_setfield(L, api, "PI"); lua_pushnumber(L, TAU); lua_setfield(L, api, "TAU"); lua_pushnumber(L, HUGE_VAL); lua_setfield(L, api, "INF");
  for (const char* k : {"abs", "floor", "ceil", "sqrt", "sin", "cos", "tan", "asin", "acos", "exp", "log", "min", "max", "fmod"}) { lua_getglobal(L, "math"); lua_getfield(L, -1, k); lua_setfield(L, api, k); lua_pop(L, 1); }
  lua_getglobal(L, "math"); lua_getfield(L, -1, "atan"); lua_setfield(L, api, "atan2"); lua_getfield(L, -1, "atan"); lua_setfield(L, api, "atan"); lua_pop(L, 1);
  luaL_dostring(L, "return function(x) return math.floor(x + 0.5) end"); lua_setfield(L, api, "round");
  luaL_dostring(L, "return function(a, b) return coroutine.yield(a, b) end"); lua_setfield(L, api, "wait");
  // Vector3 / Vector2 / Color
  auto cls = [&](const char* name, lua_CFunction ctor, lua_CFunction consts) {
    lua_newtable(L); reg(L, "new", ctor); lua_newtable(L); reg(L, "__call", [](lua_State* L) -> int { lua_getfield(L, 1, "new"); lua_insert(L, 1); lua_remove(L, 2); lua_call(L, lua_gettop(L) - 1, 1); return 1; });
    reg(L, "__index", consts); lua_setmetatable(L, -2); lua_setfield(L, api, name); };
  cls("Vector3", new_vec3, vec3_const); cls("Vector2", new_vec2, vec2_const); cls("Color", new_color, color_const);
  lua_getfield(L, api, "Color"); reg(L, "from_hsv", color_from_hsv); lua_pushcfunction(L, new_color); lua_setfield(L, -2, "html"); lua_pop(L, 1);
  // классы объектов: Node.new("Тип"), MeshInstance3D.new()
  for (const ClassDef* c : classdb::all()) {
    lua_newtable(L); if (c->name == "Node") { reg(L, "new", g_node_new); } else { lua_pushstring(L, c->name.c_str()); lua_pushcclosure(L, g_class_new, 1); lua_setfield(L, -2, "new"); }
    lua_setfield(L, api, c->name.c_str());
  }
  // Input
  lua_newtable(L);
  static const luaL_Reg in[] = {{"is_action_pressed", in_pressed}, {"is_action_just_pressed", in_just_pressed}, {"is_action_just_released", in_just_released},
    {"get_action_strength", in_strength}, {"get_axis", in_axis}, {"get_vector", in_vector}, {"is_key_pressed", in_key}, {"is_physical_key_pressed", in_key},
    {"is_mouse_button_pressed", in_mouse_btn}, {"get_mouse_position", in_mouse_pos}, {"get_mouse_motion", in_mouse_motion}, {"get_mouse_wheel", in_wheel},
    {"set_mouse_mode", in_set_mode}, {"get_mouse_mode", in_get_mode}, {nullptr, nullptr}};
  for (auto* f = in; f->name; f++) reg(L, f->name, f->func);
  for (auto& kv : std::vector<std::pair<const char*, int>>{{"MOUSE_MODE_VISIBLE", 0}, {"MOUSE_MODE_HIDDEN", 1}, {"MOUSE_MODE_CAPTURED", 2}, {"MOUSE_BUTTON_LEFT", 1}, {"MOUSE_BUTTON_RIGHT", 2}, {"MOUSE_BUTTON_MIDDLE", 3}}) {
    lua_pushinteger(L, kv.second); lua_setfield(L, -2, kv.first); }
  lua_newtable(L); reg(L, "__index", in_index); reg(L, "__newindex", in_newindex); lua_setmetatable(L, -2); lua_setfield(L, api, "Input");
  lua_newtable(L); reg(L, "get_frames_per_second", en_fps); reg(L, "get_process_frames", en_frames); reg(L, "get_physics_frames", en_pframes);
  lua_newtable(L); reg(L, "__index", en_index); reg(L, "__newindex", en_newindex); lua_setmetatable(L, -2); lua_setfield(L, api, "Engine");
  lua_newtable(L); reg(L, "get_ticks_msec", tm_msec); reg(L, "get_ticks_usec", tm_usec); reg(L, "get_unix_time_from_system", tm_unix); lua_setfield(L, api, "Time");
  lua_newtable(L); reg(L, "raycast", ph_raycast); reg(L, "explode", ph_explode); reg(L, "overlap_sphere", ph_overlap_sphere); reg(L, "overlap_box", ph_overlap_box); reg(L, "sphere_cast", ph_sphere_cast); lua_newtable(L); reg(L, "__index", ph_index); reg(L, "__newindex", ph_newindex); lua_setmetatable(L, -2); lua_setfield(L, api, "Physics");
  lua_pushvalue(L, api); lua_rawsetp(L, LUA_REGISTRYINDEX, &K_API);
  lua_newtable(L); reg(L, "get_setting", ps_get); reg(L, "set_setting", ps_set); reg(L, "reset_setting", ps_reset); reg(L, "get_setting_list", ps_list); lua_setfield(L, api, "ProjectSettings");
  // Tween: create_tween() и шаг анимаций
  if (luaL_loadbuffer(L, kTweenLua, strlen(kTweenLua), "=tween") == LUA_OK) { lua_pushvalue(L, api); if (lua_pcall(L, 1, 1, 0) == LUA_OK) lua_rawsetp(L, LUA_REGISTRYINDEX, &K_TWSTEP); else { loge("tween: %s", lua_tostring(L, -1)); lua_pop(L, 1); } }
  else { loge("tween: %s", lua_tostring(L, -1)); lua_pop(L, 1); }
  lua_pop(L, 1);
}


// ---------------- жизненный цикл ----------------
void open(Runtime* R) {
  lua_State* L = luaL_newstate(); R->L = L;
  lua_pushlightuserdata(L, R); lua_rawsetp(L, LUA_REGISTRYINDEX, &K_R);
  buildAPI(L);
}
void configure(Runtime* R) {
  lua_State* L = R->L; if (!L) return;
  // сборщик мусора — поколенческий (Lua 5.4): короткоживущие таблицы и строки скриптов собираются мелкими быстрыми проходами,
  // без длинных пауз полного обхода — меньше редких «игл» во времени кадра
  if (R->cfg.gcGenerational) lua_gc(L, LUA_GCGEN, 0, 0); else lua_gc(L, LUA_GCINC, R->cfg.gcPause, R->cfg.gcStep, 0);
  if (!R->watched) { R->watched = true; watchStart(R->cfg.scriptHang); }
  // случайные числа: своё зерно — всегда одни и те же, иначе каждый запуск новые (скрытые запуски для проверок повторяемы)
  if (const int z = R->cfg.seed) { frandSeed((uint32_t)z); lua_getglobal(L, "math"); lua_getfield(L, -1, "randomseed"); lua_pushinteger(L, z); lua_pcall(L, 1, 0, 0); lua_pop(L, 1); }
  else if (!app::hidden) frandSeed((uint32_t)std::chrono::steady_clock::now().time_since_epoch().count());
}
void watchMemory(Runtime* R) {
  const int lim = R->cfg.luaMemory; if (lim <= 0 || !R->L || lua_gc(R->L, LUA_GCCOUNT, 0) <= lim * 1024) return;
  lua_gc(R->L, LUA_GCCOLLECT, 0); const int now = lua_gc(R->L, LUA_GCCOUNT, 0) / 1024;
  if (now >= lim && !R->memoryWarned) { R->memoryWarned = true; logw("Скрипты заняли %d МБ памяти — больше предела %d МБ (Настройки → Скрипты → Память). Проверьте таблицы, которые только растут", now, lim); }
}
void close(Runtime* R) { if (R->L) { if (R->watched) { R->watched = false; watchStop(); } lua_close(R->L); } R->L = nullptr; autochar::forgetDefinitions(); }
void setGlobal(Runtime* R, const std::string& name, Node* n) { lua_State* L = R->L; lua_rawgetp(L, LUA_REGISTRYINDEX, &K_API); pushNode(L, n); lua_setfield(L, -2, name.c_str()); lua_pop(L, 1); }
size_t memoryKB(Runtime* R) { return R->L ? (size_t)lua_gc(R->L, LUA_GCCOUNT, 0) : 0; }

static void pushExportValue(lua_State* L, int defIdx, const Var* stored) {
  // значение из сцены (если есть и тип совпадает) или копия значения по умолчанию
  if (stored && stored->t != Var::NIL) {
    LVec* d = toVec(L, defIdx);
    if (d) { if (stored->t == Var::VEC2 || stored->t == Var::VEC3 || stored->t == Var::COLOR) { pushVec(L, d->kind, stored->v); return; } }
    else if (lua_type(L, defIdx) == LUA_TNUMBER && (stored->t == Var::INT || stored->t == Var::FLOAT)) { if (lua_isinteger(L, defIdx)) lua_pushinteger(L, (lua_Integer)std::llround(stored->num())); else lua_pushnumber(L, stored->num()); return; }
    else if (lua_type(L, defIdx) == LUA_TBOOLEAN && stored->t == Var::BOOL) { lua_pushboolean(L, stored->b); return; }
    else if (lua_type(L, defIdx) == LUA_TSTRING && stored->t == Var::STRING) { lua_pushstring(L, stored->s.c_str()); return; }
  }
  if (LVec* d = toVec(L, defIdx)) { pushVec(L, d->kind, vv(d)); return; }
  lua_pushvalue(L, defIdx);
}
bool attach(Runtime* R, Node* n) {
  if (n->script.empty() || n->luaEnv >= 0) return true;
  lua_State* L = R->L; std::string code;
  if (!fs::readText(project::abs(n->script), code)) { R->error("не найден скрипт " + n->script + " (объект " + n->name + ")"); return false; }
  if (luaL_loadbuffer(L, code.data(), code.size(), ("@" + n->script).c_str()) != LUA_OK) { R->error(lua_tostring(L, -1)); lua_pop(L, 1); return false; }
  lua_newtable(L); setEnvMeta(L); lua_pushliteral(L, "self"); pushNode(L, n); lua_rawset(L, -3);
  lua_pushvalue(L, -1); n->luaEnv = luaL_ref(L, LUA_REGISTRYINDEX); R->scriptVer++;
  lua_setupvalue(L, -2, 1);
  lua_pushnil(L); lua_rawsetp(L, LUA_REGISTRYINDEX, &K_EXPORT);
  lua_pushcfunction(L, [](lua_State* L) -> int { luaL_traceback(L, L, lua_tostring(L, 1), 1); return 1; }); lua_insert(L, -2);
  int st; { Busy busy(L); st = lua_pcall(L, 0, 0, -2); }
  if (st != LUA_OK) { R->error(lua_tostring(L, -1)); lua_pop(L, 2); return false; }
  lua_pop(L, 1);
  // экспортированные переменные: значения из сцены поверх значений по умолчанию
  pushEnv(L, n); int env = lua_gettop(L);
  lua_rawgetp(L, LUA_REGISTRYINDEX, &K_EXPORT); if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_pushliteral(L, "export"); lua_rawget(L, env); }
  if (lua_istable(L, -1)) { int ex = lua_gettop(L); lua_pushnil(L);
    while (lua_next(L, ex)) { if (lua_type(L, -2) == LUA_TSTRING) { std::string k = lua_tostring(L, -2); auto it = n->scriptVars.find(k);
        lua_pushvalue(L, -2); pushExportValue(L, lua_gettop(L) - 1, it == n->scriptVars.end() ? nullptr : &it->second); lua_rawset(L, env); }
      lua_pop(L, 1); } }
  lua_settop(L, env - 1);
  return true;
}
void connectScene(Runtime* R, Node* n) {
  lua_State* L = R->L;
  for (auto& c : n->conns) {
    Node* t = n->find(c.to); if (!t) { R->error("подключение сигнала " + c.signal + " от " + n->name + ": не найден объект " + c.to); continue; }
    std::string sig = c.signal; size_t p = sig.find('('); if (p != std::string::npos) sig = sig.substr(0, p);
    sigList(L, n->id, sig.c_str(), true); lua_createtable(L, 0, 2); pushNode(L, t); lua_setfield(L, -2, "target"); lua_pushstring(L, c.method.c_str()); lua_setfield(L, -2, "method");
    lua_rawseti(L, -2, (lua_Integer)lua_rawlen(L, -2) + 1); lua_pop(L, 1);
  }
}
bool has(Runtime* R, Node* n, const char* fn) {
  if (n->luaEnv < 0) return false; lua_State* L = R->L; pushEnv(L, n); lua_pushstring(L, fn); lua_rawget(L, -2); bool r = lua_isfunction(L, -1); lua_pop(L, 2); return r;
}
static bool pushFn(Runtime* R, Node* n, const char* fn) {
  if (n->luaEnv < 0) return false; lua_State* L = R->L; pushEnv(L, n); lua_pushstring(L, fn); lua_rawget(L, -2); lua_remove(L, -2);
  if (!lua_isfunction(L, -1)) { lua_pop(L, 1); return false; } return true;
}
void call(Runtime* R, Node* n, const char* fn) { if (pushFn(R, n, fn)) runFn(R, R->L, 0, n->id); }
void callDt(Runtime* R, Node* n, const char* fn, double dt) {
  if (!pushFn(R, n, fn)) return; lua_State* L = R->L;
  // _process вызывается напрямую (без сопрограммы) — быстрее; wait() внутри — через go()
  lua_pushnumber(L, dt); lua_pushcfunction(L, [](lua_State* L) -> int { luaL_traceback(L, L, lua_tostring(L, 1), 1); return 1; }); lua_insert(L, -3);
  int st; { Busy busy(L); st = lua_pcall(L, 1, 0, -3); }
  if (st != LUA_OK) { R->error(lua_tostring(L, -1)); lua_pop(L, 1); }
  lua_pop(L, 1);
}
void wakeCall(Runtime* R, Node* n, double seconds) { if (!pushFn(R, n, "_wake")) return; lua_pushnumber(R->L, seconds); runFn(R, R->L, 1, n->id); }
double sleepFor(Runtime* R, Node* n) {   // _sleep() — сколько секунд объект может не обновляться (без неё — пока не увидят)
  if (!pushFn(R, n, "_sleep")) return 0; lua_State* L = R->L; int st; { Busy busy(L); st = lua_pcall(L, 0, 1, 0); }
  double r = 0; if (st != LUA_OK) R->error(lua_tostring(L, -1)); else r = lua_tonumber(L, -1); lua_pop(L, 1); return r;
}
bool heard(Runtime* R, Node* n) {   // к сигналам узла кто-то подключён
  lua_State* L = R->L; if (!L) return false; bool r = false; lua_rawgetp(L, LUA_REGISTRYINDEX, &K_SIG); lua_rawgeti(L, -1, (lua_Integer)n->id);
  if (lua_istable(L, -1)) { lua_pushnil(L); while (!r && lua_next(L, -2)) { r = lua_istable(L, -1) && lua_rawlen(L, -1) > 0; lua_pop(L, 1); if (r) lua_pop(L, 1); } } lua_pop(L, 2); return r;
}
void callInput(Runtime* R, Node* n, const game::InputEvent& e) {
  lua_State* L = R->L; bool a = pushFn(R, n, "_input"); if (!a) return;
  static const char* types[] = {"key", "mouse_button", "mouse_motion", "mouse_wheel"};
  lua_createtable(L, 0, 8); lua_pushstring(L, types[e.type & 3]); lua_setfield(L, -2, "type"); lua_pushinteger(L, e.code); lua_setfield(L, -2, "_code");
  lua_pushboolean(L, e.pressed); lua_setfield(L, -2, "pressed"); lua_pushboolean(L, e.echo); lua_setfield(L, -2, "echo");
  if (e.type == 0) { std::string k = game::keyName(e.code); lua_pushstring(L, k.c_str()); lua_setfield(L, -2, "keycode"); }
  if (e.type == 1) { lua_pushinteger(L, e.code - 600 + 1); lua_setfield(L, -2, "button_index"); }
  push2(L, e.pos); lua_setfield(L, -2, "position"); push2(L, e.rel); lua_setfield(L, -2, "relative");
  luaL_setmetatable(L, EVENT_MT);
  runFn(R, L, 1, n->id);
}
void emit(Runtime* R, Node* n, const std::string& sig, Node* arg) {
  lua_State* L = R->L; int top = lua_gettop(L);
  if (arg) pushNode(L, arg);
  emitArgs(R, L, n, sig.c_str(), top + 1, arg ? 1 : 0);
  lua_settop(L, top);
}
void emitVar(Runtime* R, Node* n, const std::string& sig, const Var& v) {
  lua_State* L = R->L; int top = lua_gettop(L);
  pushVar(L, v); emitArgs(R, L, n, sig.c_str(), top + 1, 1);
  lua_settop(L, top);
}
void forget(Runtime* R, Node* n) {
  lua_State* L = R->L; if (!L) return;
  if (n->luaEnv >= 0) { luaL_unref(L, LUA_REGISTRYINDEX, n->luaEnv); n->luaEnv = -1; R->scriptVer++; }
  lua_rawgetp(L, LUA_REGISTRYINDEX, &K_SIG); lua_pushnil(L); lua_rawseti(L, -2, (lua_Integer)n->id); lua_pop(L, 1);
}
void tick(Runtime* R) {
  lua_State* L = R->L;
  if (lua_rawgetp(L, LUA_REGISTRYINDEX, &K_TWSTEP) == LUA_TFUNCTION) { lua_pushnumber(L, R->stepDt); if (lua_pcall(L, 1, 0, 0) != LUA_OK) { R->error(lua_tostring(L, -1)); lua_pop(L, 1); } } else lua_pop(L, 1);
  if (!R->waiting.empty()) {
    std::vector<Runtime::Pending> due, rest; for (auto& w : R->waiting) (w.wake <= R->time ? due : rest).push_back(w); R->waiting = rest;
    for (auto& w : due) { lua_rawgeti(L, LUA_REGISTRYINDEX, w.ref); lua_State* co = lua_tothread(L, -1); lua_pop(L, 1); if (!co) continue;
      if (w.node && !R->nodes.count(w.node)) { lua_closethread(co, L); R->threadPool.push_back(w.ref); continue; }
      resumeThread(R, L, co, w.ref, 0, w.node); }
  }
  if (!R->delayed.empty()) {
    std::vector<Runtime::Delayed> due, rest; for (auto& d : R->delayed) (d.at <= R->time ? due : rest).push_back(d); R->delayed = rest;
    for (auto& d : due) { lua_rawgeti(L, LUA_REGISTRYINDEX, d.fn); luaL_unref(L, LUA_REGISTRYINDEX, d.fn); runFn(R, L, 0, 0); }
  }
}

// ---------------- для редактора ----------------
static lua_State* s_ed = nullptr;
static lua_State* edState() { if (!s_ed) { s_ed = luaL_newstate(); lua_pushnil(s_ed); lua_rawsetp(s_ed, LUA_REGISTRYINDEX, &K_R); buildAPI(s_ed); } return s_ed; }
bool checkSyntax(const std::string& code, const std::string& chunk, int* line, std::string* msg) {
  lua_State* L = edState(); int r = luaL_loadbuffer(L, code.data(), code.size(), ("@" + chunk).c_str());
  if (r == LUA_OK) { lua_pop(L, 1); return true; }
  std::string m = lua_tostring(L, -1); lua_pop(L, 1);
  if (line) { *line = 0; size_t p = m.find(chunk + ":"); if (p != std::string::npos) *line = atoi(m.c_str() + p + chunk.size() + 1); }
  if (msg) { size_t p = m.find(": ", m.find(chunk) == std::string::npos ? 0 : m.find(chunk) + chunk.size()); *msg = p != std::string::npos ? m.substr(p + 2) : m; }
  return false;
}
bool scriptExports(const std::string& code, const std::string& chunk, std::vector<Export>& out, std::string* err) {
  out.clear(); lua_State* L = edState(); int top = lua_gettop(L);
  if (luaL_loadbuffer(L, code.data(), code.size(), ("@" + chunk).c_str()) != LUA_OK) { if (err) *err = lua_tostring(L, -1); lua_settop(L, top); return false; }
  lua_newtable(L); lua_rawgetp(L, LUA_REGISTRYINDEX, &K_ENVMT); lua_setmetatable(L, -2); lua_pushvalue(L, -1); lua_setupvalue(L, -3, 1); int env = lua_gettop(L);
  lua_pushnil(L); lua_rawsetp(L, LUA_REGISTRYINDEX, &K_EXPORT);
  lua_sethook(L, [](lua_State* L, lua_Debug*) { luaL_error(L, "скрипт выполняется слишком долго при загрузке"); }, LUA_MASKCOUNT, 2000000);
  lua_pushvalue(L, env - 1); int ok = lua_pcall(L, 0, 0, 0); lua_sethook(L, nullptr, 0, 0);
  if (ok != LUA_OK) { if (err) *err = lua_tostring(L, -1); lua_pop(L, 1); }
  lua_rawgetp(L, LUA_REGISTRYINDEX, &K_EXPORT); if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_pushliteral(L, "export"); lua_rawget(L, env); }
  if (lua_istable(L, -1)) { int ex = lua_gettop(L); lua_pushnil(L);
    while (lua_next(L, ex)) { if (lua_type(L, -2) == LUA_TSTRING) { Var v = toVar(L, -1); if (v.t != Var::NIL) out.push_back({lua_tostring(L, -2), v}); } lua_pop(L, 1); } }
  lua_settop(L, top);
  // порядок — как в тексте
  size_t base = code.find("export"); if (base == std::string::npos) base = 0;
  auto pos = [&](const std::string& k) { size_t p = base; while ((p = code.find(k, p)) != std::string::npos) { bool lb = p == 0 || !(isalnum((unsigned char)code[p - 1]) || code[p - 1] == '_');
      size_t e = p + k.size(); bool rb = e >= code.size() || !(isalnum((unsigned char)code[e]) || code[e] == '_'); if (lb && rb) return p; p = e; } return std::string::npos; };
  std::stable_sort(out.begin(), out.end(), [&](const Export& a, const Export& b) { return pos(a.name) < pos(b.name); });
  return ok == LUA_OK;
}
std::vector<std::string> methodsOf(const std::string& cls) { std::vector<std::string> r; for (auto& m : methods()) if (classdb::isA(cls, m.cls)) r.push_back(m.name); return r; }
const std::vector<DocClass>& docs() {
  static std::vector<DocClass> d;
  if (!d.empty()) return d;
  DocClass g{"Глобальные функции", "Доступны в любом скрипте без префикса.", {}};
  g.methods = {{"print", "print(...)", "Вывести значения в панель «Журнал»."}, {"str", "str(...)", "Склеить значения в строку."},
    {"push_error / push_warning", "push_error(текст)", "Сообщить об ошибке / предупреждении (видно в «Отладчике»)."},
    {"lerp", "lerp(a, b, t)", "Линейная интерполяция чисел или векторов."}, {"clamp", "clamp(x, мин, макс)", "Ограничить число."},
    {"move_toward", "move_toward(от, к, шаг)", "Сдвинуть число/вектор к цели не больше чем на шаг."}, {"lerp_angle", "lerp_angle(a, b, t)", "Интерполяция углов (через кратчайший путь)."},
    {"deg_to_rad / rad_to_deg", "deg_to_rad(градусы)", "Перевод углов."}, {"randf / randf_range / randi_range", "randf_range(a, b)", "Случайные числа."},
    {"smoothstep / wrapf / sign / round", "smoothstep(a, b, x)", "Полезная математика (а также abs, floor, ceil, sqrt, sin, cos, min, max, atan2, PI, TAU)."},
    {"is_instance_valid", "is_instance_valid(объект)", "Жив ли объект (не удалён ли queue_free())."},
    {"load / preload", "load(\"res://враг.tscn\")", "Загрузить сцену; затем :instantiate() — создать копию и add_child() — добавить в дерево."},
    {"require", "require(\"res://utils.lua\")", "Подключить модуль Lua из проекта (возвращает то, что вернул файл)."},
    {"export", "export { speed = 5.0, color = Color(1, 0, 0) }", "Переменные скрипта, которые видны и редактируются в Инспекторе."},
    {"wait", "wait(секунды) | wait(объект, \"сигнал\")", "Подождать (внутри _ready, сигналов, _input и go()) — как await в GDScript."},
    {"go", "go(функция, ...)", "Запустить функцию как сопрограмму (внутри можно wait())."},
    {"tween", "tween(объект, \"свойство\", значение, секунды, плавность, функция)", "Плавно изменить свойство (как Tween в Godot). Плавность: \"in\", \"out\", \"in_out\", \"sine\", \"back\", \"elastic\", \"bounce\"."},
    {"create_tween", "create_tween()", "Цепочка анимаций: :tween_property(объект, \"свойство\", к, сек), :tween_interval(сек), :tween_callback(ф), :set_loops(n)."},
    {"game_get / game_set / game_add", "game_add(\"монеты\", 1)", "Переменные игры (общие для всех сцен): прочитать, записать, прибавить. Их показывает «Надпись-счётчик»."},
    {"set_checkpoint", "set_checkpoint(Vector3(0, 1, 0))", "Задать место возрождения для узла «Возрождение»."},
    {"damage", "damage(объект, урон)", "Нанести урон объекту со «Здоровьем»."},
    {"Node.new / Класс.new", "MeshInstance3D.new()", "Создать объект из кода; добавить через add_child()."}};
  d.push_back(g);
  DocClass cb{"Функции скрипта", "Определите их в скрипте — движок вызовет сам.", {}};
  cb.methods = {{"_ready", "function _ready()", "Объект и его дети в дереве. Начальная настройка."}, {"_process", "function _process(delta)", "Каждый кадр; delta — время кадра в секундах."},
    {"_physics_process", "function _physics_process(delta)", "Каждый шаг физики (60 раз в секунду): движение тел, move_and_slide()."},
    {"_input", "function _input(event)", "События ввода: event.type (\"key\", \"mouse_button\", \"mouse_motion\", \"mouse_wheel\"), event.keycode, event.pressed, event.position, event.relative, event:is_action_pressed(\"jump\")."},
    {"_exit_tree", "function _exit_tree()", "Объект удаляется из дерева."},
    {"_wake", "function _wake(seconds)", "Ленивый мир: объект снова нужен, прошло seconds секунд. С этой функцией скрипт не вызывается, пока объект вне кадра."},
    {"_sleep", "function _sleep()", "Ленивый мир: вернуть, через сколько секунд разбудить, даже если объект не увидели."},
    {"self и свойства", "self.position, position, velocity, text…", "Свойства объекта доступны по имени: position.y = position.y + 1 или self.position. Переменные скрипта — поля объекта (other.health)."}};
  d.push_back(cb);
  std::map<std::string, DocClass> byCls;
  for (auto& m : methods()) { auto& c = byCls[m.cls]; c.name = m.cls; c.methods.push_back({m.name, m.sig, m.desc}); }
  for (const ClassDef* c : classdb::all()) { auto it = byCls.find(c->name); DocClass dc = it != byCls.end() ? it->second : DocClass{c->name, "", {}}; dc.name = c->name; dc.desc = c->desc;
    for (auto& p : c->props) dc.methods.push_back({p.name, "свойство", p.label + (p.tip.empty() ? "" : ". " + p.tip)});
    for (auto& s : c->signals) dc.methods.push_back({s, "сигнал", "Сигнал: connect(\"" + s.substr(0, s.find('(')) + "\", функция)."});
    d.push_back(dc); }
  DocClass v3{"Vector3", "Вектор: Vector3(x, y, z). Операции + − * /, поля x y z. Константы: Vector3.ZERO, ONE, UP, DOWN, LEFT, RIGHT, FORWARD (0,0,−1), BACK.", {}};
  auto vec = [&](DocClass c, int kind) { for (auto& m : s_vm) if (m.kinds & (1 << kind)) c.methods.push_back({m.name, std::string("v:") + m.sig, m.desc}); d.push_back(c); };
  vec(v3, 3);
  vec({"Vector2", "Вектор 2D: Vector2(x, y). Методы как у Vector3 (+ angle(), orthogonal()).", {}}, 2);
  vec({"Color", "Цвет: Color(r, g, b, a), Color(\"#ff8800\"), Color.from_hsv(h, s, v). Поля r g b a. Методы: lerp, darkened, lightened, inverted, to_html. Константы: Color.WHITE, RED…", {}}, 4);
  DocClass in{"Input", "Ввод. Действия настраиваются в «Проект → Настройки проекта → Карта ввода».", {}};
  in.methods = {{"is_action_pressed", "Input.is_action_pressed(\"jump\")", "Нажато ли действие."}, {"is_action_just_pressed", "Input.is_action_just_pressed(\"jump\")", "Нажато в этом кадре."},
    {"is_action_just_released", "Input.is_action_just_released(\"jump\")", "Отпущено в этом кадре."}, {"get_axis", "Input.get_axis(\"move_left\", \"move_right\")", "Ось −1…1."},
    {"get_vector", "Input.get_vector(\"move_left\", \"move_right\", \"move_forward\", \"move_back\")", "Vector2 направления (длина ≤ 1)."},
    {"is_key_pressed", "Input.is_key_pressed(\"W\")", "Нажата ли клавиша."}, {"is_mouse_button_pressed", "Input.is_mouse_button_pressed(1)", "Кнопка мыши (1 левая, 2 правая, 3 средняя)."},
    {"get_mouse_position", "Input.get_mouse_position()", "Позиция мыши в окне игры."}, {"get_mouse_motion", "Input.get_mouse_motion()", "Сдвиг мыши за кадр."},
    {"mouse_mode", "Input.mouse_mode = Input.MOUSE_MODE_CAPTURED", "Режим мыши: VISIBLE, HIDDEN, CAPTURED (захват для камеры от первого лица)."}};
  d.push_back(in);
  DocClass tr{"SceneTree", "get_tree(): дерево сцены.", {}};
  tr.methods = {{"get_nodes_in_group", "get_tree():get_nodes_in_group(\"враги\")", "Все объекты группы."}, {"call_group", "get_tree():call_group(\"враги\", \"метод\", ...)", "Вызвать функцию у всех в группе."},
    {"change_scene_to_file", "get_tree():change_scene_to_file(\"res://уровень2.tscn\")", "Сменить сцену."}, {"reload_current_scene", "get_tree():reload_current_scene()", "Перезапустить сцену."},
    {"create_timer", "get_tree():create_timer(1.5, функция)", "Вызвать функцию через время."}, {"paused", "get_tree().paused = true", "Пауза игры."}, {"quit", "get_tree():quit()", "Выйти из игры."}};
  d.push_back(tr);
  d.push_back({"Physics", "Physics.raycast(от, до, исключить) → {position, normal, collider, distance} или nil. Physics.gravity — вектор тяжести.", {}});
  d.push_back({"Engine / Time", "Engine.get_frames_per_second(), Engine.time_scale; Time.get_ticks_msec().", {}});
  return d;
}
}
namespace lapi {
void setVar(game::Runtime* R, Node* n, const std::string& name, const Var& v) {
  if (!R || !R->L || n->luaEnv < 0) return; lua_State* L = R->L;
  pushEnv(L, n); lua_pushstring(L, name.c_str()); pushVar(L, v); lua_rawset(L, -3); lua_pop(L, 1);
}
}
namespace lapi {
// консоль редактора: выполнить строку Lua в запущенной игре (self — выбранный объект, root — корень сцены)
bool exec(game::Runtime* R, const std::string& code, Node* self, std::string& out) {
  if (!R || !R->L) { out = "Игра не запущена"; return false; }
  lua_State* L = R->L; int top = lua_gettop(L);
  std::string src = "return " + code;
  if (luaL_loadbuffer(L, src.data(), src.size(), "=консоль") != LUA_OK) { lua_pop(L, 1); if (luaL_loadbuffer(L, code.data(), code.size(), "=консоль") != LUA_OK) { out = lua_tostring(L, -1); lua_settop(L, top); return false; } }
  // окружение: переменные скрипта объекта (если есть), иначе API движка
  lua_newtable(L); lua_newtable(L);
  if (self && self->luaEnv >= 0) pushEnv(L, self); else lua_rawgetp(L, LUA_REGISTRYINDEX, &K_API);
  lua_setfield(L, -2, "__index"); lua_setmetatable(L, -2);
  if (self) { pushNode(L, self); lua_setfield(L, -2, "self"); }
  if (R->scene) { pushNode(L, R->scene.get()); lua_setfield(L, -2, "root"); }
  lua_rawgetp(L, LUA_REGISTRYINDEX, &K_TREE); lua_setfield(L, -2, "tree");
  lua_setupvalue(L, -2, 1);
  int base = lua_gettop(L);
  if (lua_pcall(L, 0, LUA_MULTRET, 0) != LUA_OK) { out = lua_tostring(L, -1) ? lua_tostring(L, -1) : "ошибка"; lua_settop(L, top); return false; }
  out.clear(); for (int i = base; i <= lua_gettop(L); i++) { if (!out.empty()) out += ", "; out += luaL_tolstring(L, i, nullptr); lua_pop(L, 1); }
  lua_settop(L, top); return true;
}
}
