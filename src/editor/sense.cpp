#include "sense.h"
#include "../core/util.h"
#include "../game/lua_api.h"
#include "../game/runtime.h"
#include <algorithm>
#include <cstring>
#include <set>
#include <sstream>

namespace sense {
// ---------------- типы ----------------
static TypeP ty(const std::string& t) {   // «Vector3», «[Node3D]» — список, пусто — неизвестно
  if (t.empty()) return nullptr; auto p = std::make_shared<Type>();
  if (t[0] == '[') { p->t = "table"; p->elem = ty(t.substr(1, t.size() - 2)); if (!p->elem) p->elem = std::make_shared<Type>(); } else p->t = t;
  return p;
}
static const std::string& nameOf(const TypeP& t) { static const std::string e; return t ? t->t : e; }
static bool isNode(const TypeP& t) { return t && classdb::get(t->t); }
static bool isVec(const std::string& t) { return t == "Vector3" || t == "Vector2" || t == "Color"; }
static TypeP nodeType(const Node* n) { if (!n) return nullptr; auto p = std::make_shared<Type>(); p->t = n->type; p->node = n; p->script = n->script; return p; }
static std::string shown(const TypeP& t) {
  if (!t || t->t.empty()) return ""; if (t->t == "table" && t->elem) { std::string e = shown(t->elem); return e.empty() ? "список" : "список " + e; }
  if (t->node) return t->t + " «" + t->node->name + "»"; return t->t == "number" ? "число" : t->t == "string" ? "строка" : t->t == "bool" ? "да/нет" : t->t == "table" ? "таблица" : t->t == "function" ? "функция" : t->t;
}
static std::string propType(PT t) { switch (t) { case PT::Bool: return "bool"; case PT::Int: case PT::Float: case PT::Enum: return "number"; case PT::Vec2: return "Vector2"; case PT::Vec3: return "Vector3"; case PT::Color: return "Color"; default: return "string"; } }

// ---------------- справочник движка ----------------
// что возвращают функции: «=» — тот же тип, что у первого аргумента или у самого вектора; остальное (да/нет, числа) — по имени
static std::string retOf(const std::string& cls, const std::string& f) {
  static const std::map<std::string, std::string> r = {
    {"get_node", "Node"}, {"get_node_or_null", "Node"}, {"find_child", "Node"}, {"get_child", "Node"}, {"get_parent", "Node"}, {"get_children", "[Node]"}, {"get_tree", "SceneTree"}, {"duplicate", "="}, {"instantiate", "Node3D"},
    {"get_path", "string"}, {"get_class", "string"}, {"get_groups", "[string]"}, {"get_index", "number"}, {"get_child_count", "number"}, {"get_process_delta_time", "number"}, {"get_physics_process_delta_time", "number"},
    {"to_global", "Vector3"}, {"to_local", "Vector3"}, {"project_ray_origin", "Vector3"}, {"project_ray_normal", "Vector3"}, {"unproject_position", "Vector2"}, {"get_floor_normal", "Vector3"}, {"get_wall_normal", "Vector3"},
    {"get_overlapping_bodies", "[Node3D]"}, {"spawn", "Node3D"}, {"get_collision_point", "Vector3"}, {"get_collision_normal", "Vector3"}, {"get_collider", "Node3D"}, {"get_contact_body", "Node3D"}, {"get_playback_position", "number"},
    {"get_particle_count", "number"}, {"pour", "number"}, {"get_rpm", "number"}, {"get_skidinfo", "number"}, {"get_speed", "number"}, {"get_applied_force", "number"}, {"get_applied_torque", "number"},
    {"get_animation_list", "[string]"}, {"get_animation_length", "number"}, {"get_current_animation_position", "number"}, {"animations", "[string]"}, {"doing", "string"}, {"kind_name", "string"},
    {"get_nodes_in_group", "[Node]"}, {"get_first_node_in_group", "Node"}, {"create_timer", "Timer"}, {"create_tween", "Tween"}, {"tween", "Tween"}, {"load", "PackedScene"}, {"preload", "PackedScene"},
    {"raycast", "RayHit"}, {"sphere_cast", "RayHit"}, {"overlap_sphere", "[Node3D]"}, {"overlap_box", "[Node3D]"}, {"get_vector", "Vector2"}, {"get_axis", "number"}, {"get_action_strength", "number"},
    {"get_mouse_position", "Vector2"}, {"get_mouse_motion", "Vector2"}, {"get_mouse_wheel", "number"}, {"get_mouse_mode", "number"}, {"get_frames_per_second", "number"}, {"get_process_frames", "number"}, {"get_physics_frames", "number"},
    {"get_ticks_msec", "number"}, {"get_ticks_usec", "number"}, {"get_unix_time_from_system", "number"}, {"str", "string"}, {"tr", "string"}, {"get_locale", "string"}, {"tostring", "string"}, {"type", "string"}, {"to_html", "string"},
    {"lerp", "="}, {"move_toward", "="}, {"clamp", "="}, {"normalized", "="}, {"cross", "="}, {"direction_to", "="}, {"abs", "="}, {"floor", "="}, {"ceil", "="}, {"round", "="}, {"sign", "="}, {"limit_length", "="}, {"rotated", "="},
    {"slide", "="}, {"bounce", "="}, {"reflect", "="}, {"project", "="}, {"copy", "="}, {"orthogonal", "="}, {"darkened", "="}, {"lightened", "="}, {"inverted", "="}, {"from_hsv", "Color"}, {"html", "Color"}, {"get_setting_list", "[string]"}};
  if (cls == "string") return f == "len" || f == "byte" || f == "find" ? "number" : "string"; if (cls == "math") return "number";
  auto i = r.find(f); if (i != r.end()) return i->second;
  if (f.rfind("is_", 0) == 0 || f.rfind("has_", 0) == 0 || f.rfind("overlaps_", 0) == 0) return "bool";
  static const std::set<std::string> num = {"length", "length_squared", "dot", "distance_to", "distance_squared_to", "angle_to", "angle", "unpack", "randf", "randf_range", "randi", "randi_range", "deg_to_rad", "rad_to_deg", "smoothstep", "wrapf", "lerp_angle", "clampf", "clampi", "sqrt", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "exp", "log", "min", "max", "fmod", "tonumber"};
  return num.count(f) ? "number" : "";
}
struct Api { std::map<std::string, std::vector<Sym>> cls; std::vector<Sym> globals; std::map<std::string, const Sym*, std::less<>> glob; };
static const Api& api() {
  static Api a; static bool init = false; if (init) return a; init = true;
  auto mk = [](const std::string& n, const std::string& sig, const std::string& d, Kind k, const std::string& t) { Sym s; s.name = n; s.sig = sig; s.desc = d; s.kind = k; s.type = ty(t); return s; };
  auto fn = [&](const std::string& c, const std::string& n, const std::string& sig, const std::string& d, Kind k) { Sym s = mk(n, sig, d, k, "function"); s.type->ret = ty(retOf(c, n)); return s; };
  for (auto& c : lapi::docs()) {
    if (c.name == "Глобальные функции") {
      for (auto& m : c.methods) { if (m.name.find(".new") != std::string::npos) continue; std::stringstream ss(m.name); std::string w;
        while (std::getline(ss, w, '/')) { while (!w.empty() && w.front() == ' ') w.erase(0, 1); while (!w.empty() && w.back() == ' ') w.pop_back();
          if (!w.empty()) a.globals.push_back(fn("", w, w == m.name || m.sig.rfind(w + "(", 0) == 0 ? m.sig : w + "(…)", m.desc, FUNC)); } }
      continue; }
    if (c.name == "Функции скрипта" || c.name == "Physics" || c.name == "Engine / Time") continue;
    auto& v = a.cls[c.name]; const ClassDef* cd = classdb::get(c.name);
    for (auto& m : c.methods) {
      if (m.sig == "сигнал") { v.push_back(mk(m.name.substr(0, m.name.find('(')), "сигнал " + m.name, m.desc, SIGNAL, "")); continue; }
      if (m.sig == "свойство") { const PropDef* p = cd ? cd->findProp(m.name) : nullptr; v.push_back(mk(m.name, "свойство", m.desc, PROP, p ? propType(p->type) : "")); continue; }
      if (m.name == "paused" || m.name == "mouse_mode") { v.push_back(mk(m.name, m.sig, m.desc, PROP, m.name == "paused" ? "bool" : "number")); continue; }
      std::string sig = m.sig; size_t dot = sig.find_first_of(".:"); if (dot != std::string::npos && dot < sig.find('(')) sig = sig.substr(dot + 1); v.push_back(fn(c.name, m.name, sig, m.desc, METHOD)); } }
  auto P = [&](const char* c, const char* names, const char* t, const char* sig, const char* d) { std::stringstream ss(names); std::string n; while (ss >> n) a.cls[c].push_back(mk(n, sig, d, PROP, t)); };
  auto M = [&](const char* c, const char* n, const char* sig, const char* d) { a.cls[c].push_back(fn(c, n, sig, d, METHOD)); };
  P("Node", "name", "string", "свойство", "Имя объекта в сцене."); P("Node3D", "global_position", "Vector3", "свойство", "Положение в мире (а не относительно родителя)."); P("Node3D", "global_rotation rotation_degrees", "Vector3", "свойство", "Поворот: в мире, рад; относительно родителя, градусы.");
  P("Vector3", "x y z", "number", "число", "Компонента вектора."); P("Vector2", "x y", "number", "число", "Компонента вектора."); P("Color", "r g b a", "number", "число 0…1", "Канал цвета.");
  P("Vector3", "ZERO ONE UP DOWN LEFT RIGHT FORWARD BACK", "Vector3", "константа", "Пишется через Vector3."); P("Vector2", "ZERO ONE UP DOWN LEFT RIGHT", "Vector2", "константа", "Пишется через Vector2."); P("Color", "WHITE BLACK RED GREEN BLUE YELLOW", "Color", "константа", "Пишется через Color.");
  M("Color", "from_hsv", "from_hsv(оттенок, насыщенность, яркость)", "Цвет из HSV (всё 0…1).");
  M("Physics", "raycast", "raycast(от, до, исключить=nil)", "Луч: {position, normal, collider, distance} или nil."); M("Physics", "sphere_cast", "sphere_cast(от, до, радиус)", "Толстый луч-шар."); M("Physics", "overlap_sphere", "overlap_sphere(центр, радиус)", "Тела внутри шара.");
  M("Physics", "overlap_box", "overlap_box(центр, полуразмер)", "Тела внутри коробки."); M("Physics", "explode", "explode(центр, радиус, сила)", "Взрыв: толкает тела вокруг."); P("Physics", "gravity", "Vector3", "Vector3", "Вектор силы тяжести.");
  P("RayHit", "position normal", "Vector3", "Vector3", "Точка попадания / нормаль поверхности."); P("RayHit", "collider", "Node3D", "объект", "Во что попал луч."); P("RayHit", "distance", "number", "число", "Расстояние до попадания, м.");
  M("Engine", "get_frames_per_second", "get_frames_per_second()", "Кадров в секунду."); M("Engine", "get_process_frames", "get_process_frames()", "Номер кадра."); M("Engine", "get_physics_frames", "get_physics_frames()", "Номер шага физики."); P("Engine", "time_scale", "number", "число", "Скорость времени: 1 — обычно, 0.5 — замедление.");
  M("Time", "get_ticks_msec", "get_ticks_msec()", "Миллисекунды с запуска."); M("Time", "get_ticks_usec", "get_ticks_usec()", "Микросекунды с запуска."); M("Time", "get_unix_time_from_system", "get_unix_time_from_system()", "Время Unix в секундах.");
  M("InputEvent", "is_action_pressed", "is_action_pressed(\"действие\")", "Это нажатие действия."); M("InputEvent", "is_action_released", "is_action_released(\"действие\")", "Это отпускание действия."); M("InputEvent", "is_action", "is_action(\"действие\")", "Событие относится к действию."); M("InputEvent", "is_pressed", "is_pressed()", "Клавиша или кнопка нажата.");
  P("InputEvent", "type", "string", "строка", "\"key\", \"mouse_button\", \"mouse_motion\", \"mouse_wheel\"."); P("InputEvent", "keycode button_index", "number", "число", "Код клавиши / номер кнопки мыши."); P("InputEvent", "pressed", "bool", "да/нет", "Нажато или отпущено."); P("InputEvent", "position relative", "Vector2", "Vector2", "Место курсора / сдвиг мыши.");
  P("Input", "MOUSE_MODE_VISIBLE MOUSE_MODE_HIDDEN MOUSE_MODE_CAPTURED MOUSE_BUTTON_LEFT MOUSE_BUTTON_RIGHT MOUSE_BUTTON_MIDDLE", "number", "константа", "Режим мыши / кнопка."); M("Input", "get_action_strength", "get_action_strength(\"действие\")", "Сила нажатия 0…1 (стик, курок)."); M("Input", "get_mouse_wheel", "get_mouse_wheel()", "Колесо за кадр."); M("Input", "set_mouse_mode", "set_mouse_mode(режим)", "Показать, скрыть или захватить мышь.");
  M("PackedScene", "instantiate", "instantiate()", "Создать копию сцены; затем add_child().");
  M("ProjectSettings", "get_setting", "get_setting(\"раздел/настройка\")", "Прочитать любую настройку проекта."); M("ProjectSettings", "set_setting", "set_setting(\"раздел/настройка\", значение)", "Изменить настройку на ходу: меню графики, режим для слабых компьютеров."); M("ProjectSettings", "reset_setting", "reset_setting(\"раздел/настройка\")", "Вернуть обычное значение."); M("ProjectSettings", "get_setting_list", "get_setting_list()", "Имена всех настроек.");
  M("Tween", "tween_property", "tween_property(объект, \"свойство\", к, секунды)", "Плавно изменить свойство."); M("Tween", "tween_interval", "tween_interval(секунды)", "Пауза в цепочке."); M("Tween", "tween_callback", "tween_callback(функция)", "Вызвать функцию в этом месте цепочки."); M("Tween", "tween_method", "tween_method(функция, от, до, секунды)", "Каждый кадр вызывать функцию с промежуточным значением.");
  M("Tween", "set_ease", "set_ease(\"in_out\")", "Плавность: in, out, in_out, sine, back, elastic, bounce."); M("Tween", "set_loops", "set_loops(раз = 0)", "Повторить (0 — без конца)."); M("Tween", "set_parallel", "set_parallel(вкл = true)", "Шаги идут одновременно."); M("Tween", "parallel", "parallel()", "Следующий шаг — одновременно с этим."); M("Tween", "from", "from(значение)", "Начальное значение."); M("Tween", "as_relative", "as_relative()", "Изменить НА столько, а не ДО."); M("Tween", "on_finished", "on_finished(функция)", "Когда цепочка закончилась."); M("Tween", "kill", "kill()", "Остановить навсегда."); M("Tween", "pause", "pause()", "Пауза."); M("Tween", "play", "play()", "Продолжить."); M("Tween", "is_running", "is_running()", "Идёт ли анимация.");
  for (auto& s : a.cls["Tween"]) if (s.name != "is_running") s.type->ret = ty("Tween");
  auto lib = [&](const char* c, const char* names, const char* d) { std::stringstream ss(names); std::string n; while (ss >> n) M(c, n.c_str(), (n + "(…)").c_str(), d); };
  lib("math", "abs ceil floor sqrt sin cos tan asin acos atan exp log max min fmod modf random randomseed tointeger type ult", "Математика Lua."); P("math", "pi huge maxinteger mininteger", "number", "число", "Константа.");
  lib("string", "format sub gsub gmatch match find len lower upper rep reverse byte char", "Работа со строками Lua."); lib("table", "insert remove concat sort unpack pack move", "Работа со списками Lua."); lib("os", "clock time date difftime", "Время."); lib("utf8", "char codepoint len offset", "Строки UTF-8."); lib("coroutine", "create resume yield status wrap running isyieldable close", "Сопрограммы Lua.");
  for (const ClassDef* c : classdb::all()) { Sym s = mk(c->name, c->name + ".new()", c->desc, CLASS, "class:" + c->name); a.globals.push_back(s); }
  for (const char* g : {"Input", "Physics", "Engine", "Time", "ProjectSettings", "math", "string", "table", "os", "utf8", "coroutine"}) a.globals.push_back(mk(g, "", "Модуль: поставьте точку, чтобы увидеть его функции.", CLASS, g));
  for (const char* g : {"Vector3", "Vector2", "Color"}) { Sym s = mk(g, std::string(g) + (g[0] == 'C' ? "(r, g, b, a=1)" : g[6] == '3' ? "(x, y, z)" : "(x, y)"), g[0] == 'C' ? "Цвет: числа 0…1 или \"#ff8800\"." : "Вектор. Операции + − * /, методы length(), normalized(), dot()…", CLASS, std::string("class:") + g); s.type->ret = ty(g); a.globals.push_back(s); }
  for (const char* f : {"clampf", "clampi", "randi", "abs", "floor", "ceil", "sqrt", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "exp", "log", "min", "max", "fmod", "tostring", "tonumber", "type", "ipairs", "pairs", "next", "select", "unpack", "pcall", "xpcall", "error", "assert", "setmetatable", "getmetatable",
                        "rawget", "rawset", "rawequal", "rawlen", "tr", "set_locale", "get_locale", "get_locales", "prints", "define_animation", "collectgarbage"}) a.globals.push_back(fn("", f, std::string(f) + "(…)", "", FUNC));
  for (const char* c : {"PI", "TAU", "INF"}) a.globals.push_back(mk(c, "число", "Константа.", VALUE, "number"));
  for (const char* k : {"local", "function", "end", "if", "then", "else", "elseif", "for", "while", "do", "return", "and", "or", "not", "nil", "true", "false", "repeat", "until", "break", "in", "self"}) a.globals.push_back(mk(k, "", "", KEYWORD, ""));
  std::set<std::string> seen; std::vector<Sym> u; for (auto& g : a.globals) if (seen.insert(g.name).second) u.push_back(g); a.globals = u; for (auto& g : a.globals) a.glob[g.name] = &g;
  return a;
}
static const Sym* classMember(const std::string& cls, const std::string& n) {   // у класса и его предков
  auto& A = api(); const ClassDef* c = classdb::get(cls); std::string k = cls;
  while (!k.empty()) { auto f = A.cls.find(k); if (f != A.cls.end()) for (auto& s : f->second) if (s.name == n) return &s; c = c ? classdb::get(c->parent) : nullptr; k = c ? c->name : ""; }
  return nullptr;
}

// ---------------- слова текста ----------------
struct Tok { enum K : char { Name, Key, Num, Str, Op, End } k; std::string s; int pos, len, line, col; };
static bool wc(unsigned char c) { return isalnum(c) || c == '_' || c >= 0x80; }
static bool keyword(const std::string& s) { static const std::set<std::string> k = {"and", "break", "do", "else", "elseif", "end", "false", "for", "function", "goto", "if", "in", "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while"}; return k.count(s) > 0; }
struct Lex { std::vector<Tok> t; std::map<int, std::string> notes; std::vector<std::pair<int, int>> com; };   // notes — комментарий, который кончается на этой строке
static Lex lex(const std::string& s) {
  Lex L; const int n = (int)s.size(); int i = 0, line = 0, ls = 0;
  auto lng = [&](int p) { int q = p + 1, e = 0; while (q < n && s[q] == '=') q++, e++; return q < n && s[q] == '[' ? e : -1; };   // [[ или [==[
  auto skipLong = [&](int e) { std::string close = "]" + std::string(e, '=') + "]"; size_t q = s.find(close, i); int to = q == std::string::npos ? n : (int)(q + close.size()); for (; i < to; i++) if (s[i] == '\n') { line++; ls = i + 1; } };
  while (i < n) { unsigned char c = s[i];
    if (c == '\n') { line++; ls = ++i; continue; } if (isspace(c)) { i++; continue; }
    const int st = i, l0 = line, col = i - ls;
    if (c == '-' && i + 1 < n && s[i + 1] == '-') { i += 2; int e = i < n && s[i] == '[' ? lng(i) : -1; if (e >= 0) skipLong(e); else while (i < n && s[i] != '\n') i++;
      std::string x = s.substr(st + 2, i - st - 2); while (!x.empty() && (x[0] == '-' || x[0] == ' ')) x.erase(0, 1); auto p = L.notes.find(l0 - 1); if (p != L.notes.end() && col == 0) x = p->second + "\n" + x; L.notes[line] = x; L.com.push_back({st, i}); continue; }
    auto put = [&](Tok::K k, std::string v) { L.t.push_back({k, std::move(v), st, i - st, l0, col}); };
    if (wc(c) && !isdigit(c)) { while (i < n && wc(s[i])) i++; std::string w = s.substr(st, i - st); put(keyword(w) ? Tok::Key : Tok::Name, w); continue; }
    if (isdigit(c) || (c == '.' && i + 1 < n && isdigit((unsigned char)s[i + 1]))) { while (i < n && (isalnum((unsigned char)s[i]) || (s[i] == '.' && !(i + 1 < n && s[i + 1] == '.')) || ((s[i] == '-' || s[i] == '+') && strchr("eEpP", s[i - 1]) && s[st + 1] != 'x'))) i++; put(Tok::Num, s.substr(st, i - st)); continue; }
    if (c == '"' || c == '\'') { i++; while (i < n && s[i] != (char)c && s[i] != '\n') i += s[i] == '\\' && i + 1 < n ? 2 : 1; i = std::min(i, n); std::string v = s.substr(st + 1, i - st - 1); if (i < n && s[i] == (char)c) i++; put(Tok::Str, v); continue; }
    if (c == '[') { int e = lng(i); if (e >= 0) { skipLong(e); put(Tok::Str, s.substr(st + 2 + e, std::max(0, i - st - 4 - 2 * e))); continue; } }
    static const char* ops[] = {"...", "..", "==", "~=", "<=", ">=", "::", "//", "<<", ">>", "!=", "+=", "-=", "*=", "/=", "&&", "||"}; const char* f = nullptr; for (const char* o : ops) if (!s.compare(i, strlen(o), o)) { f = o; break; }
    i += f ? (int)strlen(f) : 1; put(Tok::Op, s.substr(st, i - st)); }
  L.t.push_back({Tok::End, "", n, 0, line, n - ls}); return L;
}

// ---------------- разбор ----------------
struct Script { std::vector<Sym> globals; TypeP ret; };   // что скрипт показывает другим
static std::shared_ptr<Script> scriptOf(const std::string& path, const World& w, int depth);
struct Parser {
  const World& w; Lex L; const std::vector<Tok>& T; size_t i = 0; int depth;
  std::vector<Sym> syms, globals; std::vector<std::vector<size_t>> scopes; std::vector<TypeP> rets; TypeP fileRet; TypeP selfT;
  bool warn = false; std::vector<Warn> warns; std::set<std::string> assigned; int nest = 0;
  struct At { TypeP obj, fn; std::string name, arg0; int from = 0, to = 0; bool call = false; int open = -1, close = 1 << 30; TypeP first = nullptr; };
  std::vector<At> uses;   // каждый член и вызов: чей, какой, где скобки — по ним подпись функции, строки в аргументах и справка
  Parser(const std::string& text, const World& w_, int d) : w(w_), L(lex(text)), T(L.t), depth(d) { selfT = nodeType(w.self); }

  const Tok& cur() const { return T[i]; } const Tok& at(size_t k) const { return T[std::min(k, T.size() - 1)]; }
  bool is(const char* s) const { return cur().k != Tok::Str && cur().s == s && cur().k != Tok::End; } bool eat(const char* s) { if (!is(s)) return false; i++; return true; }
  void bad(const Tok& t, const std::string& m) { if (warn) warns.push_back({t.line, t.col, t.col + t.len, m}); }

  // ---- имена ----
  Sym* local(const std::string& n) { for (size_t s = scopes.size(); s-- > 0;) for (size_t k = scopes[s].size(); k-- > 0;) if (syms[scopes[s][k]].name == n) return &syms[scopes[s][k]]; return nullptr; }
  Sym* global(const std::string& n) { for (auto& g : globals) if (g.name == n) return &g; return nullptr; }
  void open() { scopes.emplace_back(); nest++; }
  void close() { for (size_t k : scopes.back()) syms[k].to = cur().pos; scopes.pop_back(); nest--; }
  size_t declare(const Tok& t, TypeP ty, Kind k = LOCAL) { Sym s; s.name = t.s; s.type = ty; s.kind = k; s.pos = t.pos; s.line = t.line; s.from = t.pos + t.len; note(s, t.line); syms.push_back(s); if (!scopes.empty()) scopes.back().push_back(syms.size() - 1); return syms.size() - 1; }
  void note(Sym& s, int line) { auto n = L.notes.find(line - 1); if (n == L.notes.end()) n = L.notes.find(line); if (n != L.notes.end()) s.desc = n->second; }
  void setGlobal(const Tok& t, TypeP ty, Kind k, const std::string& sig = "") {
    Sym* g = global(t.s); if (!g) { Sym s; s.name = t.s; s.kind = k; s.pos = t.pos; s.line = t.line; note(s, t.line); globals.push_back(s); g = &globals.back(); }
    if (ty && (!g->type || g->type->t.empty() || g->type->weak)) g->type = ty; if (!sig.empty()) g->sig = sig; }
  TypeP guess(const std::string& n) {   // догадка по имени — только для подсказок, не для ошибок
    static const std::map<std::string, std::string> g = {{"dt", "number"}, {"delta", "number"}, {"pos", "Vector3"}, {"dir", "Vector3"}, {"direction", "Vector3"}, {"normal", "Vector3"}, {"offset", "Vector3"}, {"body", "Node3D"}, {"area", "Area3D"}, {"node", "Node"}, {"enemy", "Node3D"}, {"player", "Node3D"}, {"event", "InputEvent"}, {"color", "Color"}, {"text", "string"}};
    auto f = g.find(n); if (f == g.end()) return nullptr; auto t = ty(f->second); t->weak = true; return t; }
  // тип члена; known — точно ли известно, что у объекта такого нет
  const Sym* member(const TypeP& o, const std::string& n, bool* sure = nullptr) {
    static Sym tmp; if (sure) *sure = false; if (!o || o->t.empty()) return nullptr;
    if (o->fields) for (auto& f : *o->fields) if (f.name == n) return &f;
    std::string c = o->t.rfind("class:", 0) == 0 ? o->t.substr(6) : o->t;
    if (c != o->t && classdb::get(c)) { if (n == "new") { tmp = Sym(); tmp.name = n; tmp.kind = METHOD; tmp.sig = c + ".new()"; tmp.desc = "Создать объект " + c + " из кода; затем add_child()."; tmp.type = ty("function"); tmp.type->ret = ty(c); return &tmp; } if (sure) *sure = true; return nullptr; }
    if (const Sym* s = classMember(c, n)) return s;
    if (isNode(o)) {
      if (n == "root" && false) return nullptr;
      if (!o->script.empty() && o->script != w.path && depth < 3) if (auto s = scriptOf(o->script, w, depth + 1)) for (auto& g : s->globals) if (g.name == n) { tmp = g; return &tmp; }
      if (o->node && o->node == w.self) if (Sym* g = global(n)) return g;
      if (sure) *sure = o->node && !o->weak && (o->script.empty() || o->script == w.path) && !assigned.count(n); return nullptr; }
    if (sure) *sure = !o->weak && api().cls.count(c) && c != "string"; if (o->t == "string") return classMember("string", n);
    return nullptr; }
  bool isSelfMember(const std::string& n) {
    if (w.self) return classMember(w.self->type, n) != nullptr; for (auto& c : classdb::all()) if (classMember(c->name, n)) return true; return false; }
  TypeP lookup(const Tok& t, bool lhs = false) {
    const std::string& n = t.s; if (n == "self") { if (selfT) return selfT; auto x = ty("Node3D"); x->weak = true; return x; }
    if (Sym* s = local(n)) return s->type ? s->type : guess(n); if (Sym* g = global(n)) return g->type ? g->type : guess(n);
    auto& A = api(); auto f = A.glob.find(n); if (f != A.glob.end() && f->second->kind != KEYWORD) { bool shadow = false; if (w.self && f->second->kind == FUNC) shadow = classMember(w.self->type, n); if (!shadow) return f->second->type; }
    if (w.self) { if (const Sym* s = classMember(w.self->type, n)) return s->type; } else for (auto& c : classdb::all()) if (const Sym* s = classMember(c->name, n)) return s->type;
    for (auto& a : w.autoload) if (a.first == n) { auto x = ty("Node"); x->script = a.second; return x; }
    if (!lhs && warn && n != "_G" && n != "_ENV") { std::string near; int best = 3; auto tryN = [&](const std::string& c) { int d = dist(n, c); if (d < best && d * 3 <= (int)n.size()) { best = d; near = c; } };
      for (auto& g : globals) tryN(g.name); for (auto& s : syms) if (s.from <= t.pos && s.to > t.pos) tryN(s.name); for (auto& g : A.globals) tryN(g.name);
      for (const ClassDef* c = w.self ? classdb::get(w.self->type) : nullptr; c; c = classdb::get(c->parent)) { auto q = A.cls.find(c->name); if (q != A.cls.end()) for (auto& s : q->second) if (s.kind != SIGNAL) tryN(s.name); }
      bad(t, "«" + n + "» нигде не задано" + (near.empty() ? "" : " — может быть, «" + near + "»?")); }
    return nullptr; }
  static int dist(const std::string& a, const std::string& b) {   // опечаток между словами (с перестановкой соседних букв)
    const int n = (int)a.size(), m = (int)b.size(); if (std::abs(n - m) > 2) return 9; std::vector<std::vector<int>> d(n + 1, std::vector<int>(m + 1)); for (int x = 0; x <= n; x++) d[x][0] = x; for (int y = 0; y <= m; y++) d[0][y] = y;
    for (int x = 1; x <= n; x++) for (int y = 1; y <= m; y++) { d[x][y] = std::min(std::min(d[x - 1][y], d[x][y - 1]) + 1, d[x - 1][y - 1] + (a[x - 1] != b[y - 1])); if (x > 1 && y > 1 && a[x - 1] == b[y - 2] && a[x - 2] == b[y - 1]) d[x][y] = std::min(d[x][y], d[x - 2][y - 2] + 1); }
    return d[n][m]; }

  // ---- выражения ----
  static int prec(const Tok& t) {
    if (t.k == Tok::Key) return t.s == "or" ? 1 : t.s == "and" ? 2 : 0; if (t.k != Tok::Op) return 0; const std::string& s = t.s;
    if (s == "<" || s == ">" || s == "<=" || s == ">=" || s == "~=" || s == "==" || s == "!=") return 3; if (s == "|" || s == "&" || s == "~" || s == "<<" || s == ">>") return 4; if (s == "..") return 5; if (s == "+" || s == "-") return 6; if (s == "*" || s == "/" || s == "//" || s == "%") return 7; return s == "^" ? 9 : 0; }
  TypeP expr(int lim = 0, const std::vector<TypeP>* cb = nullptr) {
    TypeP a; if (nest > 200) { i++; return a; } nest++;
    if (is("not")) { i++; expr(8); a = ty("bool"); } else if (is("-") || is("~")) { i++; a = expr(8); } else if (is("#")) { i++; expr(8); a = ty("number"); } else a = simple(cb);
    for (int p; (p = prec(cur())) > lim;) { std::string o = cur().s; i++; TypeP b = expr(o == ".." || o == "^" ? p - 1 : p);
      if (p == 3) a = ty("bool"); else if (o == "..") a = ty("string"); else if (o == "and") a = b ? b : a; else if (o == "or") { if (!a || a->t.empty() || a->t == "nil") a = b; }
      else { const std::string &x = nameOf(a), &y = nameOf(b); if (!isVec(x)) a = isVec(y) ? b : x.empty() && y.empty() ? nullptr : (x.empty() || y.empty()) && (o == "*" || o == "+" || o == "-" || o == "/") ? nullptr : ty("number"); if (a && a->node) a = nullptr; } }
    nest--; return a; }
  TypeP simple(const std::vector<TypeP>* cb) {
    const Tok& t = cur();
    if (t.k == Tok::Num) { i++; return ty("number"); } if (t.k == Tok::Str) { i++; TypeP s = ty("string"); return is(":") ? suffix(s, t) : s; }
    if (is("nil")) { i++; return ty("nil"); } if (is("true") || is("false")) { i++; return ty("bool"); } if (is("...")) { i++; return nullptr; }
    if (is("{")) return table(); if (is("function")) { i++; return body(cb, false); }
    if (t.k == Tok::Name) { i++; TypeP b = lookup(t); uses.push_back({nullptr, b, t.s, "", t.pos, t.pos + t.len, false}); return suffix(b, t); }
    if (is("(")) { i++; TypeP b = expr(); eat(")"); return suffix(b, t); }
    return nullptr; }
  TypeP suffix(TypeP o, const Tok& first) {
    size_t nameTok = i - 1; TypeP owner; bool colon = false; (void)first; const Sym* def = nullptr; Sym defCopy;
    while (true) {
      if ((is(".") || is(":")) ) { colon = is(":"); const Tok& nx = at(i + 1); if (nx.k != Tok::Name || (nx.line != cur().line && at(i + 2).s == "=")) { uses.push_back({o, nullptr, "", "", cur().pos + 1, cur().pos + 1, false}); i++; return nullptr; }
        i++; nameTok = i; const Tok& nm = cur(); i++; bool sure; owner = o; def = member(o, nm.s, &sure); const bool called = is("(") || cur().k == Tok::Str || is("{");
        const bool asg = is("=") || (is(",") && false);
        if (!def && sure && !asg) bad(nm, (o->node ? "У «" + o->node->name + "» (" + o->t + ")" : "У " + (o->t.rfind("class:", 0) == 0 ? o->t.substr(6) : o->t)) + " нет «" + nm.s + "»");
        if (def && def->kind == METHOD && called && !colon && o && (isNode(o) || o->t == "SceneTree" || o->t == "InputEvent" || o->t == "Tween" || o->t == "PackedScene" || isVec(o->t))) bad(nm, "Функция объекта вызывается через «:», а не через «.» — " + std::string(at(nameTok - 2).k == Tok::Name ? at(nameTok - 2).s : "…") + ":" + nm.s + "(…)");
        if (def) { defCopy = *def; def = &defCopy; } TypeP mt = def ? def->type : nullptr; if (!def && o && o->elem && false) mt = nullptr; uses.push_back({owner, mt, nm.s, "", nm.pos, nm.pos + nm.len, false}); o = mt; if (!o) o = guess(nm.s); continue; }
      if (is("[")) { i++; TypeP k = expr(); eat("]"); owner = o; def = nullptr; o = o ? o->elem : nullptr; (void)k; continue; }
      if (is("(") || is("{") || cur().k == Tok::Str) { if (is("(") && cur().line != at(i - 1).line) return o; const Tok& nm = at(nameTok); o = call(owner, nm.k == Tok::Name ? nm.s : "", o, nm); owner = nullptr; def = nullptr; continue; }
      return o; } }
  // вызов: разобрать аргументы, проверить строки в них и вывести тип результата
  TypeP call(const TypeP& owner, const std::string& fn, const TypeP& f, const Tok& nm) {
    size_t u = uses.size(); uses.push_back({owner, f, fn, "", nm.pos, nm.pos + nm.len, true, cur().pos}); std::vector<TypeP> a; std::vector<const Tok*> lit; std::vector<TypeP> cb;
    auto arg = [&] { lit.push_back(cur().k == Tok::Str && (at(i + 1).s == "," || at(i + 1).s == ")" || !is("(")) ? &cur() : nullptr); if (lit.size() == 1 && lit[0]) uses[u].arg0 = lit[0]->s;
      if (fn == "connect" && lit.size() > 1 && lit[0]) cb = signalArgs(owner ? owner : selfT, lit[0]->s); a.push_back(expr(0, fn == "connect" ? &cb : nullptr)); if (a.size() == 1) uses[u].first = a[0]; };
    if (is("(")) { i++; while (!is(")") && cur().k != Tok::End) { size_t was = i; arg(); if (!eat(",") && !is(")")) { if (i == was || cur().k == Tok::Key || cur().k == Tok::Name) break; } } uses[u].close = is(")") ? cur().pos : cur().k == Tok::End ? 1 << 30 : cur().pos; eat(")"); }
    else { arg(); uses[u].close = at(i - 1).pos + at(i - 1).len; }
    const std::string s0 = lit.empty() || !lit[0] ? "" : lit[0]->s; const TypeP obj = owner ? owner : selfT; const Node* on = obj && !obj->weak ? obj->node : nullptr; const std::string& oc = nameOf(owner);
    if (fn == "get_node" || fn == "get_node_or_null") { if (on && !s0.empty()) { const Node* q = const_cast<Node*>(on)->find(s0); if (q) return nodeType(q); if (fn == "get_node" && s0.rfind("/root", 0)) bad(*lit[0], "В сцене нет объекта «" + s0 + "» (путь — от «" + on->name + "»)"); } auto r = ty("Node3D"); r->weak = true; return r; }
    if (fn == "find_child" && on && !s0.empty()) if (const Node* q = const_cast<Node*>(on)->findChild(s0, true)) return nodeType(q);
    if (fn == "get_parent" && on && on->parent) return nodeType(on->parent);
    if (fn == "get_children" && on && !on->children.empty()) { std::string c = on->children[0]->type; for (auto& q : on->children) while (!c.empty() && !classdb::isA(q->type, c)) { const ClassDef* d = classdb::get(c); c = d ? d->parent : ""; } return ty("[" + (c.empty() ? "Node" : c) + "]"); }
    if ((fn == "load" || fn == "preload") && !owner) { checkFile(lit.empty() ? nullptr : lit[0]); const std::string e = fs::ext(s0); if (e != ".tscn" && e != ".scn") return ty("string"); auto r = ty("PackedScene"); r->script = s0; return r; }
    if (fn == "instantiate" && owner && w.scene && !owner->script.empty()) if (const Node* q = w.scene(owner->script)) { auto r = nodeType(q); r->node = nullptr; return r; }
    if (fn == "require" && !owner) { checkFile(lit.empty() ? nullptr : lit[0]); if (depth < 3) if (auto m = scriptOf(s0, w, depth + 1)) return m->ret; return nullptr; }
    if (fn == "change_scene_to_file") checkFile(lit.empty() ? nullptr : lit[0]);
    if (fn.rfind("is_action", 0) == 0 || fn == "get_action_strength" || (oc == "Input" && (fn == "get_axis" || fn == "get_vector"))) for (auto* l : lit) if (l && !w.actions.empty() && std::find(w.actions.begin(), w.actions.end(), l->s) == w.actions.end()) bad(*l, "Нет действия «" + l->s + "» — добавьте его в «Настройки проекта → Карта ввода»");
    if ((fn == "connect" || fn == "is_connected") && on && lit.size() > 0 && lit[0] && on->script.empty()) { const Sym* s = classMember(on->type, s0); if (!s || s->kind != SIGNAL) bad(*lit[0], "У «" + on->name + "» (" + on->type + ") нет сигнала «" + s0 + "»"); }
    if (fn == "ipairs" || fn == "pairs") { return a.empty() ? nullptr : a[0]; }
    if (fn == "setmetatable" || fn == "assert") return a.empty() ? nullptr : a[0];
    if (fn == "unpack") return a.empty() || !a[0] ? nullptr : a[0]->elem;
    if (fn == "duplicate") { auto r = obj ? std::make_shared<Type>(*obj) : nullptr; if (r) r->node = nullptr; return r; }
    if (f && f->t.rfind("class:", 0) == 0) return f->ret;
    TypeP r = f ? f->ret : nullptr; if (r && r->t == "=") { if (owner && isVec(oc)) return owner; TypeP x = a.empty() ? nullptr : a[0]; return x && x->t != "nil" ? x : nullptr; }
    return r; }
  void checkFile(const Tok* t) { if (!t || t->s.rfind("res://", 0) || w.files.empty()) return; if (std::find(w.files.begin(), w.files.end(), t->s) == w.files.end()) bad(*t, "В проекте нет файла " + t->s); }
  std::vector<TypeP> signalArgs(const TypeP& o, const std::string& sig) {
    std::vector<TypeP> r; const Sym* s = o ? classMember(o->t, sig) : nullptr; if (!s) for (auto& c : classdb::all()) if ((s = classMember(c->name, sig)) && s->kind == SIGNAL) break; else s = nullptr;
    if (!s || s->kind != SIGNAL) return r; size_t p = s->sig.find('('); if (p == std::string::npos) return r; std::stringstream ss(s->sig.substr(p + 1, s->sig.rfind(')') - p - 1)); std::string n;
    while (std::getline(ss, n, ',')) { while (!n.empty() && n[0] == ' ') n.erase(0, 1); r.push_back(ty(n == "body" ? "Node3D" : n == "area" ? "Area3D" : n == "node" ? "Node3D" : n == "text" || n == "anim_name" ? "string" : n == "on" ? "bool" : "number")); } return r; }
  TypeP table() {
    auto t = ty("table"); t->fields = std::make_shared<std::vector<Sym>>(); i++; bool named = false;
    while (!is("}") && cur().k != Tok::End) { size_t was = i;
      if (cur().k == Tok::Name && at(i + 1).s == "=" && at(i + 1).k == Tok::Op) { const Tok& k = cur(); i += 2; Sym s; s.name = k.s; s.kind = PROP; s.pos = k.pos; s.line = k.line; note(s, k.line); s.type = expr(); if (nameOf(s.type) == "function") s.kind = METHOD, s.sig = k.s + sigOf(s.type); t->fields->push_back(s); named = true; }
      else if (is("[")) { i++; expr(); eat("]"); eat("="); TypeP e = expr(); if (!t->elem) t->elem = e; }
      else { TypeP e = expr(); if (!t->elem) t->elem = e; }
      if (!eat(",") && !eat(";") && !is("}")) { if (i == was || cur().k == Tok::Key) break; } }
    eat("}"); (void)named; return t; }
  std::map<const Type*, std::string> sigs;
  std::string sigOf(const TypeP& f) { auto s = sigs.find(f.get()); return s == sigs.end() ? "()" : s->second; }
  TypeP body(const std::vector<TypeP>* cb, bool method) {   // после слова function (и имени): (параметры) … end
    auto f = ty("function"); open(); if (method) { Sym s; s.name = "self"; s.from = cur().pos; s.type = methodSelf; syms.push_back(s); scopes.back().push_back(syms.size() - 1); }
    std::string sig = "("; if (eat("(")) { size_t k = 0; while (cur().k == Tok::Name || is("...")) { const Tok& p = cur(); i++; if (p.k == Tok::Name) { TypeP t = cb && k < cb->size() ? (*cb)[k] : guess(p.s); declare(p, t); } sig += (k ? ", " : "") + p.s; k++; if (!eat(",")) break; } eat(")"); }
    sigs[f.get()] = sig + ")"; rets.push_back(nullptr); block(); f->ret = rets.back(); rets.pop_back(); close(); eat("end"); return f; }
  TypeP methodSelf;

  // ---- операторы ----
  bool blockEnd() const { return cur().k == Tok::End || is("end") || is("else") || is("elseif") || is("until"); }
  // «function» у левого края внутри незакрытого блока — в функции выше забыли end: не даём ошибке расползтись на весь файл
  bool newTop() const { return !scopes.empty() && scopes.size() > 1 && cur().col == 0 && ((is("function") && at(i + 1).k == Tok::Name) || (is("local") && at(i + 1).s == "function")); }
  void block() { while (!blockEnd() && !newTop()) { size_t was = i; stat(); if (i == was) i++; } }
  void inner() { open(); block(); close(); }
  void stat() {
    if (eat(";")) return;
    if (is("if")) { i++; expr(); eat("then"); inner(); while (is("elseif")) { i++; expr(); eat("then"); inner(); } if (eat("else")) inner(); eat("end"); return; }
    if (is("while")) { i++; expr(); eat("do"); inner(); eat("end"); return; }
    if (is("do")) { i++; inner(); eat("end"); return; }
    if (is("repeat")) { i++; open(); block(); if (eat("until")) expr(); close(); return; }
    if (is("for")) { i++; std::vector<const Tok*> v; while (cur().k == Tok::Name) { v.push_back(&cur()); i++; if (!eat(",")) break; }
      std::vector<TypeP> t; if (eat("=")) { expr(); while (eat(",")) expr(); t.push_back(ty("number")); }
      else if (eat("in")) { const bool arr = is("ipairs"); TypeP e = expr(); while (eat(",")) expr(); t.push_back(arr ? ty("number") : nullptr); t.push_back(e ? e->elem : nullptr); }
      eat("do"); open(); for (size_t k = 0; k < v.size(); k++) declare(*v[k], k < t.size() && t[k] ? t[k] : guess(v[k]->s)); block(); close(); eat("end"); return; }
    if (is("function")) { i++; const Tok& n = cur(); if (n.k != Tok::Name) { body(nullptr, false); return; } i++;
      TypeP o; const Tok* last = &n; bool m = false; while (is(".") || is(":")) { m = is(":"); i++; if (cur().k != Tok::Name) break; if (!o) o = lookup(n, true); else { const Sym* s = member(o, last->s); o = s ? s->type : nullptr; } last = &cur(); i++; }
      static const std::map<std::string, std::string> cbs = {{"_process", "number"}, {"_physics_process", "number"}, {"_input", "InputEvent"}, {"_wake", "number"}}; std::vector<TypeP> cb; auto c = cbs.find(n.s); if (last == &n && c != cbs.end()) cb.push_back(ty(c->second));
      if (last == &n) { if (!local(n.s)) setGlobal(n, nullptr, FUNC); assigned.insert(n.s); }
      TypeP ms = methodSelf; if (m) methodSelf = o; size_t uAt = uses.size(); uses.push_back({last == &n ? nullptr : o, nullptr, last->s, "", last->pos, last->pos + last->len, false}); TypeP f = body(&cb, m); uses[uAt].fn = f; methodSelf = ms; std::string sg = last->s + sigOf(f);
      if (last == &n) { if (Sym* l = local(n.s)) l->type = f, l->sig = sg; else { setGlobal(n, f, FUNC, sg); if (Sym* g = global(n.s)) { g->kind = FUNC; g->type = f; } } }
      else if (o && o->fields) { bool have = false; for (auto& q : *o->fields) if (q.name == last->s) { q.type = f; q.sig = sg; have = true; } if (!have) { Sym s; s.name = last->s; s.kind = METHOD; s.type = f; s.sig = sg; s.pos = last->pos; s.line = last->line; note(s, last->line); o->fields->push_back(s); } }
      return; }
    if (is("local")) { i++; if (eat("function")) { const Tok& n = cur(); if (n.k != Tok::Name) return; i++; size_t k = declare(n, nullptr, FUNC); TypeP f = body(nullptr, false); syms[k].type = f; syms[k].sig = n.s + sigOf(f); return; }
      std::vector<const Tok*> v; while (cur().k == Tok::Name) { v.push_back(&cur()); i++; if (is("<")) { i++; if (cur().k == Tok::Name) i++; eat(">"); } if (!eat(",")) break; }
      std::vector<TypeP> t; if (eat("=")) do t.push_back(expr()); while (eat(","));
      for (size_t k = 0; k < v.size(); k++) { TypeP x = k < t.size() ? t[k] : nullptr; size_t d = declare(*v[k], x && x->t != "nil" ? x : guess(v[k]->s)); syms[d].from = cur().pos; if (nameOf(x) == "function") syms[d].kind = FUNC, syms[d].sig = v[k]->s + sigOf(x); } return; }
    if (is("return")) { i++; if (blockEnd() || is(";")) return; TypeP t = expr(); while (eat(",")) expr(); if (rets.empty()) fileRet = t; else if (!rets.back() || rets.back()->t.empty() || rets.back()->t == "nil") rets.back() = t; return; }
    if (is("break")) { i++; return; } if (is("goto")) { i += 2; return; } if (is("::")) { i++; if (cur().k == Tok::Name) i++; eat("::"); return; }
    if (cur().k == Tok::Name || is("(")) {
      const Tok& n = cur(); const Tok& nx = at(i + 1);
      if (n.k == Tok::Name && n.s == "export" && (nx.s == "{" || (nx.s == "(" && at(i + 2).s == "{"))) { i++; const bool p = eat("("); const TypeP t = table(); if (p) eat(")"); for (auto& f : *t->fields) { Tok k = n; k.s = f.name; k.pos = f.pos; k.line = f.line; setGlobal(k, f.type, VAR); if (Sym* g = global(f.name)) { if (g->desc.empty()) g->desc = "Видна в «Свойствах» объекта."; } assigned.insert(f.name); } return; }
      std::vector<std::pair<const Tok*, TypeP>> lhs; std::vector<TypeP> own; bool asg = false;
      do { const Tok& a = cur(); if (a.k == Tok::Name && (at(i + 1).s == "=" || at(i + 1).s == ",") && at(i + 1).k == Tok::Op) { i++; lhs.push_back({&a, nullptr}); own.push_back(nullptr); uses.push_back({nullptr, local(a.s) ? local(a.s)->type : global(a.s) ? global(a.s)->type : lookup(a, true), a.s, "", a.pos, a.pos + a.len, false}); }
        else { size_t u = uses.size(); expr(8); const Tok& l = at(i - 1); lhs.push_back({&l, nullptr}); own.push_back(uses.size() > u && l.k == Tok::Name && uses.back().name == l.s ? uses.back().obj : nullptr); }
      } while (eat(","));
      if (is("=")) { asg = true; i++; std::vector<TypeP> t; do t.push_back(expr()); while (eat(","));
        for (size_t k = 0; k < lhs.size(); k++) { const Tok& a = *lhs[k].first; TypeP x = k < t.size() ? t[k] : nullptr; if (a.k != Tok::Name) continue; const bool self = own[k] && own[k] == selfT;
          if (own[k] && !self) { assigned.insert(a.s); if (own[k]->fields) { bool have = false; for (auto& f : *own[k]->fields) if (f.name == a.s) { have = true; if (x && !f.type) f.type = x; } if (!have) { Sym s; s.name = a.s; s.kind = nameOf(x) == "function" ? METHOD : PROP; s.type = x; s.pos = a.pos; s.line = a.line; if (s.kind == METHOD) s.sig = a.s + sigOf(x); note(s, a.line); own[k]->fields->push_back(s); } } continue; }
          if (i > 0 && !own[k] && at(0).k != Tok::End && a.pos > 0 && (&a > &T[0]) && ((&a)[-1].s == "." || (&a)[-1].s == ":") && (&a)[-1].k == Tok::Op) { assigned.insert(a.s); continue; }
          if (!self) if (Sym* l = local(a.s)) { if (x && x->t != "nil" && (!l->type || l->type->weak || l->type->t == "nil")) l->type = x; continue; }
          assigned.insert(a.s); if (isSelfMember(a.s)) continue; setGlobal(a, x && x->t != "nil" ? x : guess(a.s), nameOf(x) == "function" ? FUNC : VAR, nameOf(x) == "function" ? a.s + sigOf(x) : ""); } }
      (void)asg; return; }
    i++; }
  void run() {   // два прохода: во втором известны переменные и функции, заданные ниже по тексту
    const bool wn = warn; warn = false; pass(); syms.clear(); uses.clear(); rets.clear(); scopes.clear(); warn = wn; warns.clear(); pass(); }
  void pass() { i = 0; nest = 0; open(); while (cur().k != Tok::End) { size_t was = i; block(); if (cur().k == Tok::End) break; if (i == was || blockEnd()) i++; } scopes.clear(); }
};
static std::shared_ptr<Script> scriptOf(const std::string& path, const World& w, int depth) {
  struct C { size_t h; std::shared_ptr<Script> s; }; static std::map<std::string, C> cache; if (path.empty() || !w.read) return nullptr;
  std::string text = w.read(path); size_t h = std::hash<std::string>()(text); auto& c = cache[path]; if (c.s && c.h == h) return c.s;
  auto s = std::make_shared<Script>(); c = {h, s}; World q = w; q.path = path; q.self = nullptr; Parser p(text, q, depth); p.run();   // self неизвестен: указатели на объекты сцены в запас не попадают
  s->globals = p.globals; s->ret = p.fileRet; return s;
}

// ---------------- нечёткий поиск ----------------
static std::string low(const std::string& s) { return lowerU8(s); }
int fuzzy(const std::string& name, const std::string& typed, std::vector<int>* hit) {
  if (typed.empty()) return 1; auto mark = [&](size_t p, size_t n) { if (hit) for (size_t k = 0; k < n; k++) hit->push_back((int)(p + k)); };
  const int longer = std::min((int)name.size() - (int)typed.size(), 40);
  if (name.compare(0, typed.size(), typed) == 0) { mark(0, typed.size()); return 1000 - longer; }
  const std::string n = low(name), t = low(typed); if (n.compare(0, t.size(), t) == 0) { mark(0, t.size()); return 900 - longer; } if (t.size() < 2) return 0;
  size_t p = n.find(t); if (p != std::string::npos) { mark(p, t.size()); return (name[p - 1] == '_' || name[p - 1] == '/' ? 800 : 600) - longer - (int)std::min(p, (size_t)20); }
  // буквы по порядку; первые буквы слов (is_on_floor ← iof) ценятся выше
  std::vector<int> h; size_t k = 0; int starts = 0; for (size_t c = 0; c < n.size() && k < t.size(); c++) { const bool st = c == 0 || name[c - 1] == '_' || name[c - 1] == '/' || (isupper((unsigned char)name[c]) && islower((unsigned char)name[c - 1])); if (n[c] == t[k]) { h.push_back((int)c); k++; starts += st; } }
  if (k == t.size() && (starts * 2 >= (int)t.size() || t.size() >= 4) && h[0] == 0) { if (hit) *hit = h; return 300 + 20 * starts - (h.back() - (int)t.size()); }
  if (t.size() >= 4) for (size_t e = 0; e <= n.size() && e < t.size() + 2; e++) { int d = Parser::dist(t, n.substr(0, e)); if (d <= 1) return 200 - longer; }   // одна опечатка в начале слова: postion → position
  return 0;
}

// ---------------- заготовки ----------------
const std::vector<Snip>& snippets() {
  static const std::vector<Snip> v = {
    {"Функции движка", "_ready — при появлении", "_ready", "function _ready()\n  $\nend", "Вызывается один раз, когда объект и его дети появились в сцене."},
    {"Функции движка", "_process — каждый кадр", "_process", "function _process(dt)\n  $\nend", "Каждый кадр; dt — время кадра в секундах."},
    {"Функции движка", "_physics_process — шаг физики", "_physics_process", "function _physics_process(dt)\n  $\nend", "60 раз в секунду: движение тел, move_and_slide()."},
    {"Функции движка", "_input — нажатия", "_input", "function _input(event)\n  if event:is_action_pressed(\"jump\") then\n    $\n  end\nend", "События клавиатуры, мыши и геймпада."},
    {"Функции движка", "_wake — вернулся в кадр", "_wake", "function _wake(seconds)\n  $\nend", "Ленивый мир: с этой функцией скрипт не вызывается, пока объект не видно. seconds — сколько прошло: домотайте состояние на это время."},
    {"Функции движка", "_sleep — на сколько уснуть", "_sleep", "function _sleep()\n  return $10\nend", "Ленивый мир: разбудить не позже чем через столько секунд, даже если объект так и не увидели. Работает вместе с _wake."},
    {"Функции движка", "brain — одно решение на группу", "brain", "local plan = brain(\"npc\", $, function(me)\n  return \"\"\nend, 0.25)", "Общий мозг толпы: функция вызывается одна на всех, у кого та же ситуация; остальные получают её ответ."},
    {"Функции движка", "Переменные в инспекторе", "export", "export {\n  speed = 5.0,$\n}", "Эти значения видны и меняются в «Свойствах» объекта."},
    {"Lua", "if … then", "if", "if $ then\nend", "Условие."},
    {"Lua", "if … else", "ifelse", "if $ then\nelse\nend", "Условие с иначе."},
    {"Lua", "for i = 1, 10", "for", "for i = 1, 10 do\n  $\nend", "Цикл со счётчиком."},
    {"Lua", "for _, x in ipairs(список)", "forin", "for _, item in ipairs($) do\nend", "Перебрать список (например, get_children())."},
    {"Lua", "while", "while", "while $ do\nend", "Цикл с условием."},
    {"Lua", "Своя функция", "function", "function name($)\nend", "Новая функция скрипта."},
    {"Lua", "local переменная", "local", "local $ = ", "Переменная внутри функции."},
    {"Движение", "Ходьба по WASD", "walk", "local input = Input.get_vector(\"move_left\", \"move_right\", \"move_forward\", \"move_back\")\nvelocity.x = input.x * speed\nvelocity.z = input.y * speed\nmove_and_slide()$", "Для CharacterBody3D внутри _physics_process. Нужна переменная speed (export)."},
    {"Движение", "Прыжок", "jump", "if Input.is_action_just_pressed(\"jump\") and is_on_floor() then\n  velocity.y = 4.5$\nend", "Для CharacterBody3D внутри _physics_process."},
    {"Движение", "Гравитация", "gravity", "if not is_on_floor() then\n  velocity = velocity + Physics.gravity * dt\nend$", "Падение персонажа; внутри _physics_process."},
    {"Движение", "Вращать объект", "spin", "rotate_y(1.5 * dt)$", "Поворот вокруг вертикальной оси; внутри _process."},
    {"Движение", "Плавно к цели", "follow", "position = position:lerp(target, 5 * dt)$", "Плавное движение к точке target."},
    {"Движение", "Смотреть на точку", "lookat", "look_at($)", "Повернуть объект к точке (Vector3)."},
    {"Физика", "Толкнуть тело", "impulse", "apply_impulse(Vector3(0, 5, 0))$", "Для RigidBody3D: мгновенный толчок."},
    {"Физика", "Луч вниз", "ray", "local hit = Physics.raycast(global_position, global_position + Vector3(0, -2, 0))\nif hit then\n  $\nend", "Что под объектом: hit.position, hit.normal, hit.collider."},
    {"Сигналы", "Подключить сигнал", "connect", "connect(\"body_entered\", function(body)\n  $\nend)", "Вызвать функцию, когда что-то вошло в зону (Area3D)."},
    {"Сигналы", "Нажатие кнопки", "pressed", "get_node(\"Кнопка\"):connect(\"pressed\", function()\n  $\nend)", "Реакция на нажатие кнопки интерфейса."},
    {"Сигналы", "Свой сигнал", "emit", "emit_signal(\"$\")", "Послать сигнал от этого объекта."},
    {"Время", "Подождать", "wait", "wait(1.0)$", "Пауза внутри _ready, сигнала или go()."},
    {"Время", "Сделать через время", "timer", "get_tree():create_timer(1.5, function()\n  $\nend)", "Вызвать функцию через 1.5 секунды."},
    {"Время", "Таймер-узел", "timeout", "get_node(\"Таймер\"):connect(\"timeout\", function()\n  $\nend)", "Реакция на сигнал Timer.timeout."},
    {"Анимация", "Проиграть анимацию", "anim", "get_node(\"AnimationPlayer\"):play(\"$\")", "Запустить анимацию узла AnimationPlayer."},
    {"Анимация", "Когда анимация кончилась", "animdone", "get_node(\"AnimationPlayer\"):connect(\"animation_finished\", function(name)\n  $\nend)", "Сигнал AnimationPlayer.animation_finished."},
    {"Анимация", "Плавно изменить свойство", "tween", "tween(self, \"position\", position + Vector3(0, 2, 0), 0.5)$", "Анимация свойства за 0.5 с (как Tween в Godot)."},
    {"Сцены", "Создать из сцены", "spawn", "local obj = load(\"res://$.tscn\"):instantiate()\nadd_child(obj)", "Сделать копию сцены и добавить в дерево."},
    {"Сцены", "Удалить объект", "free", "queue_free()$", "Удалить этот объект в конце кадра."},
    {"Сцены", "Сменить сцену", "scene", "get_tree():change_scene_to_file(\"res://$.tscn\")", "Перейти на другой уровень."},
    {"Сцены", "Все объекты группы", "group", "for _, n in ipairs(get_tree():get_nodes_in_group(\"$\")) do\nend", "Перебрать объекты группы."},
    {"Звук и вывод", "Проиграть звук", "sound", "get_node(\"$\"):play()", "Для AudioStreamPlayer или AudioStreamPlayer3D."},
    {"Звук и вывод", "Написать в журнал", "print", "print($)", "Вывести значения в панель «Журнал»."},
  };
  return v;
}

// ---------------- подсказки ----------------
static const Parser::At* callAt(const Parser& p, int pos, bool inclusive = false) { const Parser::At* r = nullptr; for (auto& u : p.uses) if (u.call && u.open < pos && (pos <= u.close || (inclusive && pos <= u.close + 1)) && (!r || u.open > r->open)) r = &u; return r; }
static int argIndex(const Parser& p, const Parser::At& c, int pos) { int d = 0, n = 0; for (auto& t : p.T) { if (t.pos <= c.open || t.k == Tok::End) continue; if (t.pos >= pos) break; if (t.k != Tok::Op) { continue; } if (strchr("([{", t.s[0]) && t.s.size() == 1) d++; else if (strchr(")]}", t.s[0]) && t.s.size() == 1) d--; else if (t.s == "," && d == 0) n++; } return n; }
static void pathsFrom(const Node* from, const Node* n, std::vector<Item>& out, int lim) { if ((int)out.size() > lim) return;
  Item it; it.name = from->pathTo(n); it.kind = NODE; it.sig = classdb::get(n->type) ? classdb::get(n->type)->title : ""; if (it.sig.empty()) it.sig = n->type; it.icon = n->type; it.desc = n->type + (n->script.empty() ? "" : ", скрипт " + n->script); if (n != from) out.push_back(it); for (auto& c : n->children) pathsFrom(from, c.get(), out, lim); }
// что можно написать внутри строки: зависит от функции, которой она передана
static void stringItems(Parser& p, const Parser::At& c, int arg, const World& w, std::vector<Item>& out) {
  const std::string& f = c.name; const TypeP obj = c.obj ? c.obj : p.selfT; const Node* on = obj ? obj->node : nullptr;
  auto add = [&](const std::string& n, const std::string& sig, const std::string& d, Kind k, const std::string& icon = "") { Item i; i.name = n; i.sig = sig; i.desc = d; i.kind = k; i.icon = icon; out.push_back(i); };
  auto files = [&](std::initializer_list<const char*> ex) { for (auto& x : w.files) { const std::string e = fs::ext(x); bool ok = !ex.size(); for (auto* q : ex) ok |= e == q; if (ok) add(x, "", "", FILE_); } };
  auto members = [&](const TypeP& t, Kind k) { std::string cl = nameOf(t); auto& A = api(); for (const ClassDef* d = classdb::get(cl); d; d = classdb::get(d->parent)) { auto q = A.cls.find(d->name); if (q != A.cls.end()) for (auto& s : q->second) if (s.kind == k) { Item i; (Sym&)i = s; out.push_back(i); } } };
  if ((f == "get_node" || f == "get_node_or_null" || f == "has_node") && arg == 0) { if (on) { for (auto& ch : on->children) pathsFrom(on, ch.get(), out, 400); size_t own = out.size(); if (on->parent) { pathsFrom(on, on->parent, out, 800); } (void)own; std::set<std::string> seen; std::vector<Item> u; for (auto& x : out) if (seen.insert(x.name).second) u.push_back(x); out = u; } }
  else if (f == "find_child" && arg == 0 && on) { std::set<std::string> seen; std::function<void(const Node*)> r = [&](const Node* n) { for (auto& q : n->children) { if (seen.insert(q->name).second) add(q->name, q->type, "", NODE, q->type); r(q.get()); } }; r(on); }
  else if (((f == "connect" || f == "disconnect" || f == "is_connected" || f == "emit_signal") && arg == 0)) { if (isNode(obj)) members(obj, SIGNAL); else for (auto& k : api().cls) for (auto& s : k.second) if (s.kind == SIGNAL) { Item i; (Sym&)i = s; out.push_back(i); } }
  else if (f == "wait" && arg == 1) for (auto& k : api().cls) for (auto& s : k.second) { if (s.kind == SIGNAL) { Item i; (Sym&)i = s; out.push_back(i); } }
  else if (f.rfind("is_action", 0) == 0 || f == "get_action_strength" || (nameOf(c.obj) == "Input" && (f == "get_axis" || f == "get_vector"))) for (auto& a : w.actions) add(a, "действие", "Действие из «Карты ввода».", VALUE, "Key");
  else if (f == "is_key_pressed" || f == "is_physical_key_pressed") for (auto& k : game::allKeyNames()) add(k, "клавиша", "", VALUE, "Key");
  else if (f.find("group") != std::string::npos && arg == 0) { std::set<std::string> g; if (w.self) const_cast<Node*>(w.self)->root()->walk([&](Node* q) { for (auto& x : q->groups) g.insert(x); }); for (auto& x : g) add(x, "группа", "", VALUE, "Groups"); }
  else if ((f == "load" || f == "preload") && arg == 0) files({".tscn", ".scn", ".lua", ".png", ".jpg", ".wav", ".mp3", ".ogg", ".glb", ".gltf", ".fbx", ".obj"}); else if (f == "require" || f == "set_script") files({".lua"}); else if (f == "change_scene_to_file") files({".tscn"});
  else if ((f == "play" || f == "play_backwards" || f == "has_animation" || f == "get_animation_length") && nameOf(obj) == "AnimationPlayer") { if (on) { const std::string& a = on->s("animations"); std::stringstream ss(a); std::string l; while (std::getline(ss, l)) if (l.rfind("anim ", 0) == 0 || l.rfind("[", 0) == 0) { size_t q = l.find('"'), e = q == std::string::npos ? q : l.find('"', q + 1); if (e != std::string::npos) add(l.substr(q + 1, e - q - 1), "анимация", "", VALUE, "AnimationPlayer"); } } }
  else if (f.find("_setting") != std::string::npos) for (auto& s : game::settingsTable()) add(s.path(), s.label, s.tip, VALUE, "Tools");
  else if ((f == "tween" || f == "tween_property") && arg == 1) { TypeP o = isNode(c.first) ? c.first : p.selfT; if (isNode(o)) members(o, PROP); }
  else if ((f == "set" || f == "get") && arg == 0 && isNode(obj)) members(obj, PROP); else if ((f == "is_class" || (f == "new" && nameOf(c.obj) == "class:Node")) && arg == 0) for (const ClassDef* d : classdb::all()) add(d->name, d->title, d->desc, CLASS, d->name);
  else if (f == "call" || f == "has_method") { if (arg == 0) { for (auto& g : p.globals) if (g.kind == FUNC) add(g.name, g.sig, g.desc, FUNC); if (isNode(obj)) members(obj, METHOD); } }
  else if (f == "set_ease" || f == "set_trans" || (f == "tween" && arg == 4)) for (const char* e : {"in", "out", "in_out", "sine", "back", "elastic", "bounce", "linear"}) add(e, "плавность", "", VALUE);
}
static bool inComment(const Lex& L, const std::string& text, int pos) { for (auto& c : L.com) if (pos > c.first && (pos < c.second || (pos == c.second && text[c.second - 1] != ']'))) return true; return false; }
static const Tok* inString(const Lex& L, const std::string& text, int pos) { for (auto& t : L.t) if (t.k == Tok::Str && pos > t.pos && (pos < t.pos + t.len || (pos == t.pos + t.len && (t.len < 2 || (text[t.pos] != '[' && text[t.pos + t.len - 1] != text[t.pos]))))) return &t; return nullptr; }
int zone(const std::string& text, int pos) { Lex L = lex(text); return inComment(L, text, pos) ? 2 : inString(L, text, pos) ? 1 : 0; }
Completion complete(const std::string& text, int pos, const World& w, bool force) {
  Completion r; pos = std::min(std::max(pos, 0), (int)text.size()); Parser p(text, w, 0); if (inComment(p.L, text, pos)) return r;
  std::string typed; std::vector<Item> all; const Tok* str = inString(p.L, text, pos);
  p.run();
  if (str) {   // внутри кавычек
    const Parser::At* c = callAt(p, str->pos); if (!c) return r; r.str = true; r.from = str->pos + 1; r.to = str->len >= 2 && text[str->pos + str->len - 1] == text[str->pos] ? r.from + (int)str->s.size() : pos; typed = text.substr(r.from, pos - r.from);
    stringItems(p, *c, argIndex(p, *c, str->pos), w, all); if (all.empty()) return r;
  } else {
    int st = pos; while (st > 0 && wc(text[st - 1])) st--; typed = text.substr(st, pos - st); r.from = st; r.to = pos; if (!typed.empty() && isdigit((unsigned char)typed[0])) return r;
    const Tok* prev = nullptr; const Tok* prev2 = nullptr; for (auto& t : p.T) { if (t.pos >= st || t.k == Tok::End) break; prev2 = prev; prev = &t; }
    const bool dot = prev && prev->k == Tok::Op && prev->pos + prev->len == st && (prev->s == "." || prev->s == ":"); if (prev && prev->k == Tok::Op && prev->s == ".." && prev->pos + 2 == st && typed.empty()) return r;
    if (!dot && !force && (typed.empty() || keyword(typed))) return r;   // слово языка дописано — список только мешает нажать Enter
    if (const Parser::At* c = callAt(p, st)) { static const std::set<std::string> fn = {"connect", "disconnect", "is_connected", "tween_callback", "tween_method", "on_finished", "pcall", "xpcall", "create", "wrap", "sort"}; r.noCall = fn.count(c->name) > 0; }
    if (dot) { const bool colon = prev->s == ":"; TypeP o; for (auto& u : p.uses) if (!u.call && u.from == st) o = u.obj;
      if (!o) for (auto& u : p.uses) if (!u.call && u.from <= st && u.to >= st && u.to > u.from) o = u.obj;
      std::set<std::string> seen; auto put = [&](const Sym& s) { if (s.kind == SIGNAL && !colon) return; if (seen.insert(s.name + (s.kind == METHOD || s.kind == FUNC ? "()" : "")).second) { Item it; (Sym&)it = s; it.kind = s.kind == FUNC ? METHOD : s.kind; if (it.kind == METHOD) it.colon = !colon; all.push_back(it); } };
      auto cls = [&](const std::string& c) { auto& A = api(); for (std::string k = c; !k.empty();) { auto f = A.cls.find(k); if (f != A.cls.end()) for (auto& s : f->second) put(s); const ClassDef* d = classdb::get(k); k = d ? d->parent : ""; } };
      const std::string& t = nameOf(o); bool instance = true;
      if (o && o->fields) for (auto& f : *o->fields) put(f);
      if (t.rfind("class:", 0) == 0) { std::string c = t.substr(6); instance = false; if (classdb::get(c)) { Sym s; s.name = "new"; s.sig = c + ".new()"; s.desc = "Создать объект " + c + " из кода; затем add_child()."; s.kind = METHOD; put(s); } else for (auto& s : api().cls.at(c)) if (s.sig == "константа" || s.name == "from_hsv") put(s); }
      else if (isNode(o)) { if (o->script == w.path && !w.path.empty()) for (auto& g : p.globals) put(g); else if (!o->script.empty()) if (auto s = scriptOf(o->script, w, 1)) for (auto& g : s->globals) if (g.name[0] != '_') { Sym q = g; if (q.desc.empty()) q.desc = "Из скрипта " + o->script; put(q); } cls(t); if (o->weak && !o->node) for (auto& c : classdb::all()) cls(c->name); }
      else if (!t.empty() && t != "table" && t != "function") { cls(t); instance = isVec(t) || t == "SceneTree" || t == "InputEvent" || t == "Tween" || t == "PackedScene" || t == "string"; }
      else if (!o || t.empty()) { for (auto& c : classdb::all()) cls(c->name); cls("Vector3"); }
      else instance = false;
      if (isVec(t)) all.erase(std::remove_if(all.begin(), all.end(), [](const Item& i) { return i.sig == "константа"; }), all.end());
      for (auto& it : all) { if (!instance) it.colon = false; if (colon && it.kind != METHOD) it.score -= 2000; else if (instance && !colon && it.kind == METHOD) it.score -= 30; }   // после «:» — только функции
      if (colon) all.erase(std::remove_if(all.begin(), all.end(), [](const Item& i) { return i.kind != METHOD; }), all.end());
    } else {
      if (prev && prev->k == Tok::Key && (prev->s == "for" || prev->s == "goto")) return r;
      const bool afterFn = prev && prev->k == Tok::Key && prev->s == "function", afterLocal = prev && prev->k == Tok::Key && prev->s == "local";
      if (afterFn) { for (auto& c : lapi::docs()) if (c.name == "Функции скрипта") for (auto& m : c.methods) if (m.name[0] == '_') { Item i; i.name = m.name; i.sig = m.sig.substr(9); i.desc = m.desc; i.kind = FUNC; all.push_back(i); } if (typed.empty() && !force) return r; }
      else if (afterLocal) { Item i; i.name = "function"; i.kind = KEYWORD; all.push_back(i); }
      else {
        std::set<std::string> seen; auto put = [&](const Sym& s, int bonus) { if (s.pos == st || !seen.insert(s.name).second) return; Item it; (Sym&)it = s; it.score = bonus; if (s.kind != LOCAL && s.kind != VAR && s.kind != FUNC && s.kind != METHOD) it.pos = -1; all.push_back(it); };
        for (size_t k = p.syms.size(); k-- > 0;) { auto& s = p.syms[k]; if (s.from <= st && s.to >= st) put(s, 120); } for (auto& g : p.globals) put(g, 90);
        for (auto& a : w.autoload) { Sym s; s.name = a.first; s.kind = CLASS; s.sig = "автозагрузка"; s.desc = "Скрипт " + a.second + ", доступен везде."; put(s, 70); }
        const bool stmt = !prev || prev->line != p.T[0].line || prev->s != "="; (void)stmt; const bool lineStart = !prev || text.find('\n', prev->pos + prev->len) < (size_t)st || (prev->k == Tok::Key && (prev->s == "then" || prev->s == "do" || prev->s == "else"));
        if (lineStart) for (auto& s : snippets()) { Item i; i.name = s.trig; i.sig = s.name; i.desc = s.desc; i.kind = SNIPPET; i.snip = s.code; i.score = 20; all.push_back(i); }
        if (w.self) for (const ClassDef* c = classdb::get(w.self->type); c; c = classdb::get(c->parent)) { auto f = api().cls.find(c->name); if (f != api().cls.end()) for (auto& s : f->second) if (s.kind != SIGNAL) put(s, 60); }
        for (auto& g : api().globals) put(g, g.kind == KEYWORD ? 40 : g.kind == FUNC ? 50 : 30);
        if (!w.self) for (auto& c : classdb::all()) { auto f = api().cls.find(c->name); if (f != api().cls.end()) for (auto& s : f->second) if (s.kind != SIGNAL) put(s, 10); }
        // слева от «=» известен тип — подходящие значения выше
        if (prev && prev2 && prev->s == "=") { std::string want; for (auto& u : p.uses) if (!u.call && u.to == prev2->pos + prev2->len) want = nameOf(u.fn); if (!want.empty()) for (auto& i : all) if (nameOf(i.type) == want || (i.type && nameOf(i.type->ret) == want) || (i.name == want)) i.score += 45; }
      } } }
  // отбор и порядок
  std::map<std::string, int> freq; for (auto& t : p.T) if (t.k == Tok::Name) freq[t.s]++;
  for (auto& a : all) { std::vector<int> h; int s = fuzzy(a.name, typed, &h); if (!s) { if (r.str && typed.size() > 1 && (s = fuzzy(a.sig, typed))) s = std::min(s, 500), h.clear(); if (!s) continue; } if (a.name == typed && !r.str && (a.kind == KEYWORD || a.kind == LOCAL || a.kind == VAR || a.kind == PROP || a.kind == VALUE)) continue;
    if (r.str && a.kind == NODE) a.score -= 12 * (int)std::count(a.name.begin(), a.name.end(), '/') + (a.name.rfind("..", 0) == 0 ? 25 : 0); auto f = freq.find(a.name); a.score += s + (f == freq.end() ? 0 : std::min(f->second, 8) * 4) - (a.name[0] == '_' && typed[0] != '_' ? 40 : 0); a.hit = h; r.items.push_back(a); }
  std::stable_sort(r.items.begin(), r.items.end(), [](const Item& a, const Item& b) { return a.score != b.score ? a.score > b.score : a.name < b.name; }); if (r.items.size() > 100) r.items.resize(100);
  for (auto& i : r.items) if ((i.kind == LOCAL || i.kind == VAR || i.kind == PROP) && (i.sig.empty() || i.sig == "свойство")) i.sig = shown(i.type);
  return r;
}
bool callHint(const std::string& text, int pos, const World& w, Hint& h) {
  Parser p(text, w, 0); p.run(); const Parser::At* c = callAt(p, pos); if (!c || c->name.empty()) return false; h.arg = argIndex(p, *c, pos);
  const Sym* s = c->obj ? p.member(c->obj, c->name) : nullptr; Sym own;
  if (!c->obj) { for (auto& q : p.syms) if (q.name == c->name && q.from <= pos && q.to >= pos) { own = q; s = &own; } if (!s) if (Sym* g = p.global(c->name)) s = g; if (!s) { auto f = api().glob.find(c->name); if (f != api().glob.end()) s = f->second; } if ((!s || s->kind == FUNC) && w.self) if (const Sym* q = classMember(w.self->type, c->name)) s = s && s->pos >= 0 ? s : q; if (!s && !w.self) for (auto& k : classdb::all()) if ((s = classMember(k->name, c->name))) break; }
  if (!s || s->sig.find('(') == std::string::npos) return false; h.sig = s->sig; h.desc = s->desc; size_t v = h.sig.find(" | "); if (v != std::string::npos) { h.desc += "\n" + h.sig.substr(v + 3); h.sig.resize(v); } return true;   // второй вариант вызова — под описанием
}
bool about(const std::string& text, int pos, const World& w, Info& r) {
  Parser p(text, w, 0); p.run(); const Tok* t = nullptr; for (auto& q : p.T) if (q.pos <= pos && pos < q.pos + q.len) t = &q; if (!t) return false; r.from = t->pos; r.to = t->pos + t->len;
  if (t->k == Tok::Str) { const Parser::At* c = callAt(p, t->pos); if (!c) return false;
    if (t->s.rfind("res://", 0) == 0) { r.title = t->s; r.file = t->s; return true; }
    const TypeP o = c->obj ? c->obj : p.selfT; if (o && o->node && (c->name == "get_node" || c->name == "get_node_or_null")) if (const Node* n = const_cast<Node*>(o->node)->find(t->s)) { r.title = n->type + " «" + n->name + "»"; r.desc = classdb::get(n->type) ? classdb::get(n->type)->desc : ""; r.node = n; r.file = n->script; return true; }
    return false; }
  if (t->k != Tok::Name) return false; const Parser::At* u = nullptr; for (auto& q : p.uses) if (!q.call && q.from == t->pos) u = &q;
  const Sym* s = nullptr; Sym own; std::string where;
  if (u && u->obj) { s = p.member(u->obj, t->s); if (s && isNode(u->obj) && !u->obj->script.empty() && u->obj->script != w.path && !classMember(u->obj->t, t->s)) where = u->obj->script; }
  else { for (auto& q : p.syms) if (q.name == t->s && (q.pos == t->pos || (q.from <= pos && q.to >= pos))) { own = q; s = &own; } if (!s) if (Sym* g = p.global(t->s)) s = g; if (!s && w.self) s = classMember(w.self->type, t->s); if (!s) { auto f = api().glob.find(t->s); if (f != api().glob.end()) s = f->second; } }
  if (!s) return false; TypeP st = s->type ? s->type : u ? u->fn : nullptr; const std::string ts = shown(st), ret = st && st->t == "function" ? shown(st->ret) : "";
  r.title = s->sig.find('(') != std::string::npos ? s->sig + (ret.empty() ? "" : " → " + ret) : s->name + (ts.empty() || s->kind == CLASS ? "" : ": " + ts); r.desc = s->desc; if (s->pos >= 0) { r.line = s->line; r.file = where; } if (st && st->node) r.node = st->node; return true;
}
std::vector<Warn> check(const std::string& text, const World& w) { Parser p(text, w, 0); p.warn = true; p.run(); std::vector<Warn> r; for (auto& x : p.warns) { bool d = false; for (auto& y : r) d |= y.line == x.line && y.from == x.from; if (!d) r.push_back(x); } return r; }
std::string friendlier(const std::string& line, const std::string& msg) {
  Lex L = lex(line); auto& t = L.t; for (size_t i = 0; i + 1 < t.size(); i++) { const std::string& s = t[i].s; if (t[i].k == Tok::Str) continue;
    if (s == "!=") return "В Lua «не равно» пишется ~="; if (s == "+=" || s == "-=" || s == "*=" || s == "/=") return std::string("В Lua нет ") + s + " — пишите x = x " + s[0] + " …"; if (s == "&&") return "В Lua вместо && — and"; if (s == "||") return "В Lua вместо || — or"; if (s == "!") return "В Lua вместо ! — not";
    if (s == "elif" || (s == "else" && t[i + 1].s == "if" && t[i + 1].line == t[i].line)) return "В Lua пишется слитно: elseif"; if (s == "var" && t[i + 1].k == Tok::Name) return "В Lua переменная объявляется словом local"; if (s == "func" || s == "def") return "В Lua функция объявляется словом function"; if (s == "null" || s == "None") return "В Lua пустое значение — nil"; if (s == "True" || s == "False") return "В Lua true и false — с маленькой буквы"; }
  if (t.size() > 2 && (t[0].s == "if" || t[0].s == "while" || t[0].s == "elseif")) { bool eq = false, th = false; int d = 0; for (auto& q : t) { if (q.k == Tok::Op && (q.s == "{" || q.s == "(")) d++; if (q.k == Tok::Op && (q.s == "}" || q.s == ")")) d--; eq |= q.k == Tok::Op && q.s == "=" && d <= 0; th |= q.s == "then" || q.s == "do"; } if (eq) return "Для сравнения нужно == (одно = — это присвоить)"; if (!th) return t[0].s == "while" ? "После условия нужно do" : "После условия нужно then"; }
  size_t p = msg.find("'end' expected"); if (p != std::string::npos) { size_t q = msg.find("at line "); return q != std::string::npos ? "Не хватает end: блок начат в строке " + std::to_string(atoi(msg.c_str() + q + 8)) : "Не хватает end — закройте функцию, if или цикл"; }
  if (msg.find("<eof> expected near 'end'") != std::string::npos || msg.find("'<eof>' expected near 'end'") != std::string::npos) return "Лишний end"; if (msg.find("unfinished string") != std::string::npos) return "Строка не закрыта кавычкой"; if (msg.find("')' expected") != std::string::npos) return "Не хватает закрывающей скобки )"; if (msg.find("'}' expected") != std::string::npos) return "Не хватает } или запятой между полями";
  auto near_ = [&] { size_t q = msg.find("near "); std::string n = q == std::string::npos ? "" : msg.substr(q + 5); if (n.size() > 2 && n.front() == '\'' && n.back() == '\'') n = n.substr(1, n.size() - 2); return n == "<eof>" ? std::string("перед концом файла") : "перед «" + n + "»"; };
  if (msg.find("<name> expected") != std::string::npos) return "Здесь нужно имя " + near_(); if (msg.find("unexpected symbol") != std::string::npos) return "Непонятное место " + near_() + ": не хватает значения или лишний знак"; if (msg.find("syntax error near") != std::string::npos || msg.find("'=' expected") != std::string::npos) return "Непонятная строка " + near_() + ": нужен вызов функции или присваивание";
  if (msg.find("expected near") != std::string::npos) return "Не хватает " + msg.substr(0, msg.find(" expected")) + " " + near_(); return msg;
}
int missingEnds(const std::string& text) { int d = 0; Lex L = lex(text); for (auto& t : L.t) if (t.k == Tok::Key) { if (t.s == "function" || t.s == "then" || t.s == "do" || t.s == "repeat") d++; else if (t.s == "end" || t.s == "until") d--; else if (t.s == "elseif") d--; } return d; }
}
