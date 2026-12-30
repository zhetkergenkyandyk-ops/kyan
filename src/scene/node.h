// Quanta: узлы сцены (как в Godot), значения свойств, база классов, сохранение/загрузка сцен (текстовый формат .tscn)
#pragma once
#include "../core/math.h"
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <string_view>
#include <unordered_map>
#include <atomic>

struct Var {
  enum T : uint8_t { NIL, BOOL, INT, FLOAT, VEC2, VEC3, COLOR, STRING } t = NIL;
  bool b = false; int64_t i = 0; double f = 0; vec4 v; std::string s;   // v: VEC2 — xy, VEC3 — xyz, COLOR — rgba
  Var() {}
  static Var Bool(bool x) { Var r; r.t = BOOL; r.b = x; return r; }
  static Var Int(int64_t x) { Var r; r.t = INT; r.i = x; return r; }
  static Var Float(double x) { Var r; r.t = FLOAT; r.f = x; return r; }
  static Var Vec2(float x, float y) { Var r; r.t = VEC2; r.v = {x, y, 0, 0}; return r; }
  static Var Vec3(vec3 x) { Var r; r.t = VEC3; r.v = vec4(x, 0); return r; }
  static Var Color(vec4 c) { Var r; r.t = COLOR; r.v = c; return r; }
  static Var Str(const std::string& x) { Var r; r.t = STRING; r.s = x; return r; }
  double num() const { return t == FLOAT ? f : t == INT ? (double)i : t == BOOL ? (b ? 1 : 0) : 0; }
  bool truthy() const { return t == BOOL ? b : t == INT ? i != 0 : t == FLOAT ? f != 0 : t == STRING ? !s.empty() : t != NIL; }
  vec3 v3() const { return v.xyz(); }
  bool operator==(const Var& o) const;
  bool operator!=(const Var& o) const { return !(*this == o); }
  std::string text() const;                       // в формате сцены: Vector3(1, 2, 3), "строка", 1.5, true
  static Var parse(const std::string& s);
};

enum class PT { Bool, Int, Float, Vec2, Vec3, Color, String, Enum, File, Multiline };
struct Node;
struct PropDef {
  std::string name, label, group;      // имя (для файлов и Lua), подпись в инспекторе, группа (раскрывающийся раздел)
  PT type = PT::Float; Var def;
  float mn = -1e9f, mx = 1e9f, step = .01f;
  std::string hint;                    // Enum: «A,B,C»; File: «*.png,*.jpg»; Float: суффикс единиц
  bool degrees = false;                // хранится в радианах, показывается в градусах
  std::function<bool(const Node&)> visible;
  std::string tip;
  std::string cls;                     // класс, которому принадлежит (для заголовков в инспекторе)
};
struct ClassDef {
  std::string name, parent, icon, desc, category;
  std::string title;                   // название в интерфейсе редактора («Модель», «Коллайдер»…); имя класса остаётся для скриптов
  std::vector<PropDef> props;          // только свои
  std::vector<std::string> signals;    // свои сигналы: «pressed», «timeout(arg)»
  bool spatial = false, creatable = true;
  // быстрый доступ (строится при первом обращении): все свойства вместе с базовыми и цепочка предков
  mutable std::unordered_map<std::string_view, const PropDef*> flatProps; mutable std::vector<const ClassDef*> chain; mutable bool flat = false;
  const PropDef* findProp(std::string_view k) const;
  bool isA(std::string_view base) const;
};
namespace classdb {
void init();
const ClassDef* get(std::string_view name);
bool isA(std::string_view cls, std::string_view base);
std::vector<const ClassDef*> all();
std::vector<const PropDef*> props(const std::string& cls);   // от производного к базовому
const PropDef* prop(std::string_view cls, std::string_view name);
std::vector<std::string> enumItems(const PropDef& p);
std::vector<std::string> enumAliases(const PropDef& p);   // имена для скриптов («BoxMesh»), "" — нет
std::vector<std::string> signals(const std::string& cls);    // все, включая базовые
}

struct Node {
  uint64_t id = 0;
  mutable const ClassDef* cdef = nullptr; mutable std::string cdefType;   // кэш класса
  std::string name, type;
  Node* parent = nullptr;
  std::vector<std::unique_ptr<Node>> children;
  std::map<std::string, Var, std::less<>> p;  // значения свойств (по умолчанию — из ClassDef)
  std::string script;                          // путь res://…lua
  std::map<std::string, Var> scriptVars;       // значения экспортированных переменных скрипта
  std::vector<std::string> groups;
  struct Conn { std::string signal, to, method; };   // подключения сигналов (to — путь от этого узла)
  std::vector<Conn> conns;
  std::string instance;                        // экземпляр сцены (res://…tscn): дети берутся из неё
  bool fromInstance = false;                   // узел внутри экземпляра (не сохраняется, не редактируется)
  bool editorExpanded = true, editorLocked = false;
  // время выполнения
  int luaEnv = -1; bool ready = false, freed = false, inTree = false;
  mat4 prevGlobal; bool hasPrev = false; void* rt = nullptr;   // rt — данные физики/таймера
  mutable int phys = -1;                       // место тела в мире физики (проверяется: миров может быть несколько)
  static std::atomic<uint64_t> sver;           // состав деревьев: растёт при каждом добавлении и удалении узла
  // версии свойств: ver — любое изменение, tver — положение/поворот/масштаб (по ним рендер кэширует материал, сетку и матрицы)
  uint32_t ver = 1, tver = 1;
  mutable std::shared_ptr<void> rcache;        // кэш рендера (заполняет world)
  std::shared_ptr<void> actor;                 // состояние «Авто-персонажа» (не копируется и не сохраняется)
  // «в этой ветке что-то менялось»: отметка счётчиком кадров идёт вверх до первого уже отмеченного предка; рендер пропускает ветки без свежих отметок
  uint64_t below = 0; static uint64_t tick;
  void mark() { const uint64_t t = __atomic_load_n(&tick, __ATOMIC_RELAXED); for (Node* p = this; p && __atomic_load_n(&p->below, __ATOMIC_RELAXED) != t; p = p->parent) __atomic_store_n(&p->below, t, __ATOMIC_RELAXED); }
  // журнал сдвигов: пока включён, узел перед первым изменением положения кладёт сюда прежнюю матрицу (сглаживание физики) — без обхода дерева
  struct Moved { Node* n; uint64_t id; uint32_t tver; mat4 local; }; static std::vector<Moved>* moves; static uint32_t moveSeq; uint32_t moveAt = 0;
  void moving() { if (moves && moveAt != moveSeq) { moveAt = moveSeq; if (spatial()) moves->push_back({this, id, tver, local()}); } }
  // «ленивый мир» (game/lazy): lazy — номер спящей группы, корнем которой узел служит; dozing — узел спящей группы, правка которого её будит
  int lazy = -1; bool dozing = false, movable = false; static void (*disturbed)(Node*);
  void touch() { ver++; tver++; kindVer++; mark(); }              // после прямой правки p или type
  // кэш матриц: local — по tver, global — по подписи цепочки предков (их serial и tver; serial не повторяется даже у узла,
  // созданного на месте удалённого). Раньше каждый вызов global() заново считал синусы и косинусы всех предков.
  const uint64_t serial = nextSerial();
  mutable mat4 lcM, gcM; mutable uint64_t gcSig = 0; mutable uint32_t lcT = 0; mutable bool lcSp = false, lcRS = false;
  mutable vec3 lcR, lcS;                       // поворот и масштаб, из которых посчитан lcM: сдвиг без поворота — без синусов
  mutable const ClassDef* spCls = nullptr; mutable bool spV = false; mutable uint32_t cdefT = 0; uint32_t kindVer = 1;
  static uint64_t nextSerial() { static std::atomic<uint64_t> s{1}; return s++; }

  const ClassDef* cls() const;                 // описание класса (кэшируется по type)
  const Var& get(std::string_view k) const;
  void set(const std::string& k, const Var& v);
  void put(std::string_view k, vec3 v);        // то же для Vector3, без лишних копий (физика пишет положения и скорости каждый шаг)
  float f(std::string_view k) const { return (float)get(k).num(); }
  int i(std::string_view k) const { return (int)get(k).num(); }
  bool b(std::string_view k) const { return get(k).truthy(); }
  vec3 v3(std::string_view k) const { return get(k).v3(); }
  vec4 c(std::string_view k) const { return get(k).v; }
  const std::string& s(std::string_view k) const { return get(k).s; }
  bool is(std::string_view cls) const;
  bool spatial() const;                        // is("Node3D"), кэшируется по классу
  mat4 local() const;
  mat4 global() const;
  const mat4& globalRef() const;               // то же для узла Node3D (без копии); для остальных — единичная
  void setGlobal(const mat4& g);
  void setGlobalPos(vec3 p);                   // только положение в мире (поворот и масштаб не трогаются и не пересчитываются)
  void setLocal(const mat4& m);
  void putPose(const mat4& L);                 // местные положение и поворот (L — без масштаба; масштаб узла остаётся): быстрый путь физики
  Node* add(std::unique_ptr<Node> n, int at = -1);
  std::unique_ptr<Node> detach();
  int index() const;
  Node* find(const std::string& path);          // «Камера», «A/B», «../C», «/root/…» (абсолютный — от корня сцены)
  Node* findChild(const std::string& name, bool recursive = true);
  std::string path() const;                     // от корня: «A/B»
  std::string pathTo(const Node* target) const;
  Node* root();
  void uniqueName(std::string& nm) const;      // имя без повторов среди детей
  void walk(const std::function<void(Node*)>& f);
};
uint64_t newNodeId();
std::unique_ptr<Node> makeNode(const std::string& type, const std::string& name = "");
std::unique_ptr<Node> cloneNode(const Node* n, bool keepIds = false);
mat4 eulerTRS(vec3 pos, vec3 rotRad, vec3 scl);          // как Godot: базис = Y·X·Z
void decompose(const mat4& m, vec3& pos, vec3& rotRad, vec3& scl);

// сцена в текст и обратно; base — папка проекта (для res://)
std::string saveScene(const Node* root);
std::unique_ptr<Node> loadSceneText(const std::string& text, std::string* err = nullptr);
std::unique_ptr<Node> loadSceneFile(const std::string& absPath, std::string* err = nullptr);
// пути проекта
namespace project {
extern std::string dir;                       // абсолютная папка проекта
std::string abs(const std::string& res);      // res://a/b → /…/a/b
std::string res(const std::string& abs);      // обратно
}
