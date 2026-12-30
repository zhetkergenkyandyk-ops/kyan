#include "../render/import.h"
#include "node.h"
#include "../core/util.h"
#include <sstream>
#include <cstring>
#include <cstdio>
#include <atomic>
#include <string_view>
#include <unordered_set>
#include <chrono>

// ---------------- значения ----------------
bool Var::operator==(const Var& o) const {
  if (t != o.t) { if ((t == INT || t == FLOAT) && (o.t == INT || o.t == FLOAT)) return num() == o.num(); return false; }
  switch (t) {
    case NIL: return true; case BOOL: return b == o.b; case INT: return i == o.i; case FLOAT: return f == o.f;
    case VEC2: return v.x == o.v.x && v.y == o.v.y; case VEC3: return v.x == o.v.x && v.y == o.v.y && v.z == o.v.z;
    case COLOR: return v.x == o.v.x && v.y == o.v.y && v.z == o.v.z && v.w == o.v.w; case STRING: return s == o.s;
  }
  return false;
}
static std::string fnum(double x) {
  char b[64]; snprintf(b, sizeof b, "%.7g", x); std::string s = b;
  if (s.find_first_of(".einn") == std::string::npos) s += ".0";
  return s;
}
static std::string quote(const std::string& s) {
  std::string r = "\""; for (char c : s) { if (c == '"') r += "\\\""; else if (c == '\\') r += "\\\\"; else if (c == '\n') r += "\\n"; else if (c == '\t') r += "\\t"; else r += c; } return r + "\"";
}
std::string Var::text() const {
  switch (t) {
    case NIL: return "null"; case BOOL: return b ? "true" : "false"; case INT: return std::to_string(i); case FLOAT: return fnum(f);
    case VEC2: return "Vector2(" + fnum(v.x) + ", " + fnum(v.y) + ")";
    case VEC3: return "Vector3(" + fnum(v.x) + ", " + fnum(v.y) + ", " + fnum(v.z) + ")";
    case COLOR: return "Color(" + fnum(v.x) + ", " + fnum(v.y) + ", " + fnum(v.z) + ", " + fnum(v.w) + ")";
    case STRING: return quote(s);
  }
  return "null";
}
static std::string unquote(const std::string& s, size_t& i) {
  std::string r; i++;   // после "
  while (i < s.size() && s[i] != '"') {
    if (s[i] == '\\' && i + 1 < s.size()) { char n = s[++i]; r += n == 'n' ? '\n' : n == 't' ? '\t' : n; } else r += s[i];
    i++;
  }
  i++; return r;
}
Var Var::parse(const std::string& in) {
  std::string s = in; while (!s.empty() && (s.back() == ' ' || s.back() == '\r')) s.pop_back(); size_t a = s.find_first_not_of(' '); if (a == std::string::npos) return Var(); s = s.substr(a);
  if (s == "true") return Bool(true); if (s == "false") return Bool(false); if (s == "null") return Var();
  if (s[0] == '"') { size_t i = 0; return Str(unquote(s, i)); }
  auto args = [&](const char* pre) { std::vector<float> r; size_t p = s.find('('); if (p == std::string::npos) return r; std::string inner = s.substr(p + 1, s.rfind(')') - p - 1);
    std::stringstream ss(inner); std::string tok; while (std::getline(ss, tok, ',')) r.push_back((float)std::atof(tok.c_str())); (void)pre; return r; };
  if (s.rfind("Vector3(", 0) == 0) { auto a3 = args("Vector3"); while (a3.size() < 3) a3.push_back(0); return Vec3({a3[0], a3[1], a3[2]}); }
  if (s.rfind("Vector2(", 0) == 0) { auto a2 = args("Vector2"); while (a2.size() < 2) a2.push_back(0); return Vec2(a2[0], a2[1]); }
  if (s.rfind("Color(", 0) == 0) { auto a4 = args("Color"); while (a4.size() < 3) a4.push_back(0); if (a4.size() < 4) a4.push_back(1); return Color({a4[0], a4[1], a4[2], a4[3]}); }
  bool isF = s.find_first_of(".eE") != std::string::npos && s.find_first_not_of("0123456789+-.eE") == std::string::npos;
  if (isF) return Float(std::atof(s.c_str()));
  if (s.find_first_not_of("0123456789+-") == std::string::npos) return Int(std::atoll(s.c_str()));
  return Str(s);
}

// ---------------- база классов ----------------
static void buildFlat(const ClassDef* cd);
namespace classdb {
static std::vector<std::unique_ptr<ClassDef>> s_classes;
static std::map<std::string, ClassDef*, std::less<>> s_by;
static ClassDef& def(const char* name, const char* parent, const char* icon, const char* desc, bool spatial, bool creatable = true) {
  auto c = std::make_unique<ClassDef>(); c->name = name; c->parent = parent; c->icon = icon; c->desc = desc; c->spatial = spatial; c->creatable = creatable;
  ClassDef* r = c.get(); s_by[name] = r; s_classes.push_back(std::move(c)); return *r;
}
static PropDef& P(ClassDef& c, const char* name, const char* label, PT t, Var d, const char* group = "") {
  PropDef p; p.name = name; p.label = label; p.type = t; p.def = d; p.group = group; p.cls = c.name; c.props.push_back(p); return c.props.back();
}
static PropDef& F(ClassDef& c, const char* name, const char* label, float d, float mn, float mx, float st, const char* group = "") { auto& p = P(c, name, label, PT::Float, Var::Float(d), group); p.mn = mn; p.mx = mx; p.step = st; return p; }
static PropDef& E(ClassDef& c, const char* name, const char* label, const char* items, int d, const char* group = "") { auto& p = P(c, name, label, PT::Enum, Var::Int(d), group); p.hint = items; return p; }
static PropDef& C(ClassDef& c, const char* name, const char* label, vec4 d, const char* group = "") { return P(c, name, label, PT::Color, Var::Color(d), group); }
static PropDef& B(ClassDef& c, const char* name, const char* label, bool d, const char* group = "") { return P(c, name, label, PT::Bool, Var::Bool(d), group); }
static PropDef& V3(ClassDef& c, const char* name, const char* label, vec3 d, const char* group = "") { return P(c, name, label, PT::Vec3, Var::Vec3(d), group); }
static PropDef& V2(ClassDef& c, const char* name, const char* label, float x, float y, const char* group = "") { return P(c, name, label, PT::Vec2, Var::Vec2(x, y), group); }
static PropDef& I(ClassDef& c, const char* name, const char* label, int d, int mn, int mx, const char* group = "") { auto& p = P(c, name, label, PT::Int, Var::Int(d), group); p.mn = (float)mn; p.mx = (float)mx; p.step = 1; return p; }
static PropDef& FILEP(ClassDef& c, const char* name, const char* label, const char* filter, const char* group = "") { auto& p = P(c, name, label, PT::File, Var::Str(""), group); p.hint = filter; return p; }

static const char* IMG = "*.png,*.jpg,*.jpeg,*.tga,*.bmp";
void init() {
  if (!s_classes.empty()) return;
  { auto& c = def("Node", "", "Node", "Базовый объект. Всё в сцене — объекты, собранные в дерево.", false);
    P(c, "editor_description", "Описание", PT::Multiline, Var::Str(""), "Редактор");
    c.signals = {"ready", "tree_entered", "tree_exiting"}; }
  { auto& c = def("Node3D", "Node", "Node3D", "Объект в 3D-пространстве: положение, вращение, масштаб. Основа всех 3D-объектов.", true);
    V3(c, "position", "Положение", {0, 0, 0}, "Преобразование").step = .01f;
    auto& r = V3(c, "rotation", "Вращение", {0, 0, 0}, "Преобразование"); r.degrees = true; r.step = .1f;
    V3(c, "scale", "Масштаб", {1, 1, 1}, "Преобразование").step = .01f;
    B(c, "visible", "Видимый", true, "Видимость"); }
  auto meshIs = [](std::initializer_list<int> ks) { std::vector<int> v(ks); return [v](const Node& n) { int m = n.i("mesh"); for (int k : v) if (k == m) return true; return false; }; };
  { auto& c = def("MeshInstance3D", "Node3D", "MeshInstance3D", "Показывает сетку: встроенную фигуру (куб, сфера, капсула…) или модель glTF из файла.", true);
    E(c, "mesh", "Сетка", "<пусто>,Куб=BoxMesh,Сфера=SphereMesh,Капсула=CapsuleMesh,Цилиндр=CylinderMesh,Плоскость=PlaneMesh,Призма=PrismMesh,Тор=TorusMesh,Квадрат=QuadMesh,Файл glTF,Скала,Лестница=StairsMesh,Труба=TubeMesh,Арка=ArchMesh,Полусфера=HemisphereMesh", 1, "Сетка");
    V3(c, "size", "Размер", {1, 1, 1}, "Сетка").visible = meshIs({1, 6, 10, 11, 13});
    I(c, "steps", "Ступеней", 6, 1, 200, "Сетка").visible = meshIs({11});
    F(c, "thickness", "Толщина стенок", .3f, .01f, 1e4f, .01f, "Сетка").visible = meshIs({13});
    { auto& p = I(c, "rock_detail", "Детализация", 7, 1, 9, "Сетка"); p.visible = meshIs({10});
      p.tip = "Треугольников: 20·4^N (7 — 330 тыс., 8 — 1,3 млн, 9 — 5,2 млн). Тяжёлые сетки рисуются кластерами: вдали и за другими объектами — упрощённые уровни или ничего"; }
    I(c, "rock_seed", "Вариант", 1, 0, 1000000, "Сетка").visible = meshIs({10});
    F(c, "rock_roughness", "Неровность", 1, 0, 2, .01f, "Сетка").visible = meshIs({10});
    V2(c, "plane_size", "Размер", 2, 2, "Сетка").visible = meshIs({5, 8});
    F(c, "radius", "Радиус", .5f, .001f, 1e4f, .01f, "Сетка").visible = meshIs({2, 3, 14});
    F(c, "height", "Высота", 1, .001f, 1e4f, .01f, "Сетка").visible = meshIs({2, 3, 4, 12});
    F(c, "top_radius", "Верхний радиус", .5f, 0, 1e4f, .01f, "Сетка").visible = meshIs({4});
    F(c, "bottom_radius", "Нижний радиус", .5f, 0, 1e4f, .01f, "Сетка").visible = meshIs({4});
    F(c, "inner_radius", "Внутренний радиус", .5f, .001f, 1e4f, .01f, "Сетка").visible = meshIs({7, 12});
    F(c, "outer_radius", "Внешний радиус", 1, .001f, 1e4f, .01f, "Сетка").visible = meshIs({7, 12});
    F(c, "left_to_right", "Слева направо", .5f, -2, 2, .01f, "Сетка").visible = meshIs({6});
    I(c, "radial_segments", "Радиальных сегментов", 64, 3, 512, "Сетка").visible = meshIs({2, 3, 4, 7, 12, 13, 14});
    I(c, "rings", "Колец", 32, 1, 256, "Сетка").visible = meshIs({2, 3, 4, 7, 14});
    I(c, "subdivide", "Разбиение", 0, 0, 256, "Сетка").visible = meshIs({1, 5});
    { std::string f = "*.glb,*.gltf,*.vzm,*.nsub," + imp::patterns(); for (auto& ch : f) if (ch == ' ') ch = ',';   // + FBX, OBJ, DAE, 3DS, BLEND, STL… (Assimp)
      auto& m = FILEP(c, "mesh_file", "Файл модели", "", "Сетка"); m.hint = f; m.visible = meshIs({9}); }
    { auto& p = B(c, "solid", "Без прозрачности", false, "Материал"); p.visible = meshIs({9});
      p.tip = "Модель сплошная: стекло, дырки по альфе и невидимые задние стороны отключены (волосы и листья остаются). Со своей текстурой альбедо — всегда так"; }
    { auto& a = P(c, "animation", "Клип", PT::String, Var::Str(""), "Анимация"); a.visible = meshIs({9}); a.tip = "Имя анимации из файла модели (glTF, FBX, DAE, X, MD5…). Пусто — первая анимация файла"; }
    B(c, "animation_autoplay", "Играть сразу", true, "Анимация").visible = meshIs({9});
    F(c, "animation_speed", "Скорость", 1, -16, 16, .01f, "Анимация").visible = meshIs({9});
    B(c, "animation_loop", "По кругу", true, "Анимация").visible = meshIs({9});
    C(c, "albedo_color", "Цвет альбедо", {1, 1, 1, 1}, "Материал");
    FILEP(c, "albedo_texture", "Текстура альбедо", IMG, "Материал");
    F(c, "metallic", "Металличность", 0, 0, 1, .01f, "Материал");
    F(c, "roughness", "Шероховатость", 1, 0, 1, .01f, "Материал");
    FILEP(c, "orm_texture", "Текстура ORM", IMG, "Материал").tip = "R — затенение (AO), G — шероховатость, B — металличность (как в glTF)";
    FILEP(c, "normal_texture", "Карта нормалей", IMG, "Материал");
    F(c, "normal_scale", "Сила нормалей", 1, -16, 16, .01f, "Материал");
    C(c, "emission", "Излучение", {0, 0, 0, 1}, "Материал");
    F(c, "emission_energy", "Энергия излучения", 1, 0, 64, .01f, "Материал");
    V3(c, "uv1_scale", "Масштаб UV", {1, 1, 1}, "Материал");
    V3(c, "uv1_offset", "Смещение UV", {0, 0, 0}, "Материал");
    B(c, "uv1_triplanar", "Трипланарно", false, "Материал");
    E(c, "shading_mode", "Затенение", "Без освещения,Попиксельно", 1, "Материал");
    E(c, "transparency", "Прозрачность", "Выключена,Отсечение по альфе,Смешивание (стекло, вода)", 0, "Материал").tip = "Смешивание: прозрачность по альфе цвета альбедо, с отражениями неба и преломлением";
    F(c, "alpha_scissor_threshold", "Порог альфы", .5f, 0, 1, .01f, "Материал").visible = [](const Node& n) { return n.i("transparency") == 1; };
    F(c, "refraction", "Преломление", .3f, 0, 1, .01f, "Материал").visible = [](const Node& n) { return n.i("transparency") == 2; };
    B(c, "water", "Вода (рябь, глубина)", false, "Материал").visible = [](const Node& n) { return n.i("transparency") == 2; };
    E(c, "cull_mode", "Отсечение граней", "Задние,Выключено", 0, "Материал");
    B(c, "vertex_color_use_as_albedo", "Цвет вершин как альбедо", false, "Материал");
    B(c, "cast_shadow", "Отбрасывает тень", true, "Геометрия"); }
  { auto& c = def("Camera3D", "Node3D", "Camera3D", "Камера: через неё игрок видит 3D-мир. Включите «Текущая», чтобы смотреть через неё при запуске.", true);
    B(c, "current", "Текущая", false);
    E(c, "projection", "Проекция", "Перспектива,Ортогональная", 0);
    { auto& p = E(c, "keep_aspect", "Поле зрения задано", "По вертикали,По горизонтали,Фокусным расстоянием", 0); p.tip = "По вертикали — при смене пропорций окна меняется ширина обзора (как в большинстве игр).\n"
      "По горизонтали — ширина обзора постоянная (узкий экран видит больше сверху и снизу).\nФокусным расстоянием — как объектив настоящей камеры: мм и высота кадра"; }
    F(c, "fov", "Поле зрения", 75, 1, 179, .1f).hint = "°"; c.props.back().visible = [](const Node& n) { return n.i("projection") == 0 && n.i("keep_aspect") != 2; };
    { auto& p = F(c, "focal_length", "Фокусное расстояние", 35, 1, 2000, .1f); p.hint = "мм"; p.visible = [](const Node& n) { return n.i("projection") == 0 && n.i("keep_aspect") == 2; };
      p.tip = "Как у объектива: 14–24 мм — широкий угол, 35–50 мм — как глаз, 85–200 мм — телеобъектив"; }
    { auto& p = F(c, "sensor_height", "Высота кадра (сенсора)", 24, 1, 100, .01f); p.hint = "мм"; p.visible = [](const Node& n) { return n.i("projection") == 0 && n.i("keep_aspect") == 2; };
      p.tip = "Полный кадр 35 мм — 24 мм; Super 35 — 18,7 мм; APS-C — 15,6 мм"; }
    F(c, "size", "Размер", 10, .001f, 1e4f, .01f).visible = [](const Node& n) { return n.i("projection") == 1; };
    c.props.back().tip = "Ортогональная проекция: сколько метров видно по высоте (или по ширине — если «Поле зрения задано по горизонтали»)";
    F(c, "near", "Ближняя", .05f, .001f, 10, .001f, "Отсечение").hint = "м"; F(c, "far", "Дальняя", 4000, .01f, 1e6f, 1, "Отсечение").hint = "м";
    { auto& p = F(c, "h_offset", "Сдвиг по X", 0, -1e4f, 1e4f, .01f, "Сдвиг"); p.hint = "м"; p.tip = "Камера смещена вдоль своей оси X (вправо), не меняя направления взгляда — плечевая камера, точная подстройка кадра"; }
    { auto& p = F(c, "v_offset", "Сдвиг по Y", 0, -1e4f, 1e4f, .01f, "Сдвиг"); p.hint = "м"; p.tip = "Камера смещена вдоль своей оси Y (вверх)"; } }
  { auto& c = def("Light3D", "Node3D", "Light", "Базовый источник света.", true, false);
    C(c, "light_color", "Цвет", {1, 1, 1, 1}, "Свет"); F(c, "light_energy", "Энергия", 1, 0, 64, .01f, "Свет"); }
  { auto& c = def("DirectionalLight3D", "Light3D", "DirectionalLight3D", "Направленный свет, как солнце: одинаково освещает всю сцену. Направление — по оси −Z объекта.", true);
    F(c, "light_angular_distance", "Угловой размер", .5f, 0, 90, .01f, "Свет").hint = "°";
    B(c, "shadow_enabled", "Включены", true, "Тени"); F(c, "shadow_bias", "Смещение", 1, 0, 10, .01f, "Тени");
    F(c, "directional_shadow_max_distance", "Макс. дальность теней", 100, 1, 8192, .1f, "Тени");
    B(c, "shadow_soft", "Мягкие тени (PCSS)", true, "Тени");
    B(c, "shadow_virtual", "Виртуальные тени", true, "Тени").tip = "Тени высокой точности вблизи и вдали: карта теней делится на страницы, и рисуются только страницы, видные на экране; готовые хранятся между кадрами, пока объекты в них не сдвинутся. Качество «Высокое» и выше"; }
  auto godot = [](const Node& n) { return n.i("light_falloff") == 1; };
  const char* kFalloffTip = "Физическое: яркость падает как 1/d² (как у настоящей лампы), у границы дальности — плавно гаснет; свет растекается, а не обрывается пятном. "
                            "Как в Godot: (1 − d/дальность)^степень / d² — для старых сцен";
  const char* kSizeTip = "Радиус светящейся части (м): чем больше, тем мягче тени (полутень растёт с расстоянием до предмета) и шире блики. 0 — точка";
  { auto& c = def("OmniLight3D", "Light3D", "OmniLight3D", "Точечный свет, как лампочка: светит во все стороны.", true);
    F(c, "omni_range", "Дальность", 5, 0, 4096, .01f, "Точечный");
    F(c, "light_size", "Размер источника", .1f, 0, 10, .01f, "Точечный").tip = kSizeTip;
    E(c, "light_falloff", "Затухание", "Физическое (1/d²),Как в Godot", 0, "Точечный").tip = kFalloffTip;
    F(c, "omni_attenuation", "Степень затухания", 1, 0, 16, .01f, "Точечный").visible = godot;
    B(c, "shadow_enabled", "Включены", false, "Тени").tip = "Тени от лампы (до 4 ламп с тенями одновременно — ближайшие к камере; с лучами — все)";
    F(c, "shadow_bias", "Смещение", 1, 0, 10, .01f, "Тени"); }
  { auto& c = def("SpotLight3D", "Light3D", "SpotLight3D", "Прожектор: конус света вдоль оси −Z объекта.", true);
    F(c, "spot_range", "Дальность", 5, 0, 4096, .01f, "Прожектор");
    F(c, "light_size", "Размер источника", .1f, 0, 10, .01f, "Прожектор").tip = kSizeTip;
    E(c, "light_falloff", "Затухание", "Физическое (1/d²),Как в Godot", 0, "Прожектор").tip = kFalloffTip;
    F(c, "spot_attenuation", "Степень затухания", 1, 0, 16, .01f, "Прожектор").visible = godot;
    F(c, "spot_angle", "Угол", 45, 0, 90, .1f, "Прожектор").hint = "°"; F(c, "spot_angle_attenuation", "Затухание угла", 1, 0, 1, .01f, "Прожектор");
    B(c, "shadow_enabled", "Включены", false, "Тени").tip = "Тени от прожектора (до 4 ламп с тенями одновременно — ближайшие к камере; с лучами — все)";
    F(c, "shadow_bias", "Смещение", 1, 0, 10, .01f, "Тени"); }
  { auto& c = def("RectLight3D", "Light3D", "RectLight3D", "Площадной свет: светящийся прямоугольник — окно, панель, софтбокс, экран. Светит вдоль оси −Z объекта; "
                  "блики повторяют форму панели, тени мягкие — по её размеру.", true);
    F(c, "area_width", "Ширина", 1, .01f, 100, .01f, "Площадной").hint = "м";
    F(c, "area_height", "Высота", .5f, .01f, 100, .01f, "Площадной").hint = "м";
    F(c, "area_range", "Дальность", 8, 0, 4096, .01f, "Площадной").tip = "Расстояние от края панели, на котором свет плавно гаснет";
    B(c, "area_two_sided", "Светит в обе стороны", false, "Площадной");
    B(c, "shadow_enabled", "Включены", false, "Тени").tip = "Мягкие тени по размеру панели (с лучами — точные; без лучей — до 4 источников с тенями, ближайшие к камере)";
    F(c, "shadow_bias", "Смещение", 1, 0, 10, .01f, "Тени"); }
  { auto& c = def("WorldEnvironment", "Node", "WorldEnvironment", "Окружение сцены: небо, окружающий свет, туман, тонмаппинг, SSAO, SSR, свечение.", false);
    E(c, "background_mode", "Режим", "Цвет очистки,Свой цвет,Небо", 2, "Фон");
    C(c, "background_color", "Цвет", {.3f, .3f, .3f, 1}, "Фон").visible = [](const Node& n) { return n.i("background_mode") == 1; };
    F(c, "background_energy", "Энергия", 1, 0, 16, .01f, "Фон");
    auto sky = [](const Node& n) { return n.i("background_mode") == 2; };
    auto proc = [](const Node& n) { return n.i("background_mode") == 2 && n.i("sky_type") == 0; };
    E(c, "sky_type", "Материал неба", "Процедурное=ProceduralSkyMaterial,Физическое=PhysicalSkyMaterial", 0, "Небо").visible = sky;
    C(c, "sky_top_color", "Цвет зенита", {.24f, .45f, .78f, 1}, "Небо").visible = proc;
    C(c, "sky_horizon_color", "Цвет горизонта", {.70f, .79f, .90f, 1}, "Небо").visible = proc;
    F(c, "sky_curve", "Изгиб неба", .15f, 0, 1, .001f, "Небо").visible = proc;
    C(c, "ground_bottom_color", "Цвет земли", {.16f, .15f, .14f, 1}, "Небо").visible = proc;
    C(c, "ground_horizon_color", "Земля у горизонта", {.60f, .65f, .72f, 1}, "Небо").visible = proc;
    F(c, "turbidity", "Мутность (Ми)", 1, 0, 20, .01f, "Небо").visible = [](const Node& n) { return n.i("background_mode") == 2 && n.i("sky_type") == 1; };
    C(c, "physical_ground_color", "Цвет земли", {.1f, .07f, .034f, 1}, "Небо").visible = [](const Node& n) { return n.i("background_mode") == 2 && n.i("sky_type") == 1; };
    E(c, "ambient_light_source", "Источник", "Фон,Отключён,Цвет", 0, "Окружающий свет");
    C(c, "ambient_light_color", "Цвет", {0, 0, 0, 1}, "Окружающий свет").visible = [](const Node& n) { return n.i("ambient_light_source") == 2; };
    F(c, "ambient_light_energy", "Энергия", 1, 0, 16, .01f, "Окружающий свет");
    F(c, "reflected_light_energy", "Отражения", 1, 0, 16, .01f, "Окружающий свет");
    E(c, "tonemap_mode", "Режим", "Линейный=Linear,Reinhard,Filmic,ACES,AgX,AgX сочный=AgXPunchy,PBR Neutral=PBRNeutral", 4, "Тонмаппинг").tip =
      "Как яркость сцены переводится в цвета экрана.\nAgX (по умолчанию) — яркие цвета мягко уходят в белый, как на плёнке: огни и небо не «горят» кислотными пятнами.\n"
      "ACES — киношный контраст. AgX сочный — плотнее и насыщеннее. PBR Neutral (Khronos) — цвета материалов без искажений, для показа предметов.";
    F(c, "tonemap_exposure", "Экспозиция", 1, 0, 16, .01f, "Тонмаппинг"); F(c, "tonemap_white", "Белый", 6, 0, 16, .01f, "Тонмаппинг");
    B(c, "auto_exposure", "Автоэкспозиция", false, "Тонмаппинг");
    B(c, "ssr_enabled", "Включено", false, "SSR (отражения)");
    I(c, "ssr_max_steps", "Макс. шагов", 64, 1, 512, "SSR (отражения)"); F(c, "ssr_depth_tolerance", "Допуск глубины", .5f, .01f, 128, .01f, "SSR (отражения)");
    F(c, "ssr_fade", "Затухание к краю", .15f, 0, 1, .01f, "SSR (отражения)");
    B(c, "ssao_enabled", "Включено", true, "SSAO"); F(c, "ssao_radius", "Радиус", 1, .01f, 16, .01f, "SSAO");
    F(c, "ssao_intensity", "Сила", 2, 0, 16, .01f, "SSAO"); F(c, "ssao_power", "Степень", 1.5f, .1f, 8, .01f, "SSAO");
    B(c, "glow_enabled", "Включено", true, "Свечение");
    E(c, "glow_mode", "Режим", "Рассеяние в объективе=Scatter,Сложение (ярче)=Additive", 0, "Свечение").tip =
      "Рассеяние — как у настоящего объектива: часть света каждой точки расходится мягким ореолом, общая яркость кадра не растёт. "
      "Ореол заметен только у по-настоящему ярких огней.\nСложение — поверх кадра прибавляется свечение всего, что ярче порога (как в версии 0.7).";
    F(c, "glow_intensity", "Сила", .8f, 0, 8, .01f, "Свечение").tip = "Рассеяние: 0,8 — около 4 % света уходит в ореол (как у хорошего объектива). Сложение: сила добавки";
    F(c, "glow_hdr_threshold", "Порог HDR", 1, 0, 4, .01f, "Свечение").visible = [](const Node& n) { return n.i("glow_mode") == 1; };
    B(c, "fog_enabled", "Включён", false, "Туман"); C(c, "fog_light_color", "Цвет", {.518f, .553f, .608f, 1}, "Туман");
    F(c, "fog_density", "Плотность", .01f, 0, 1, .0001f, "Туман"); F(c, "fog_sun_scatter", "Рассеяние солнца", 0, 0, 1, .01f, "Туман");
    F(c, "fog_height", "Высота", 0, -1024, 1024, .1f, "Туман"); F(c, "fog_height_density", "Плотность по высоте", 0, 0, 128, .001f, "Туман");
    B(c, "adjustment_enabled", "Включена", false, "Коррекция");
    F(c, "adjustment_brightness", "Яркость", 1, 0, 8, .01f, "Коррекция"); F(c, "adjustment_contrast", "Контраст", 1, 0, 8, .01f, "Коррекция");
    F(c, "adjustment_saturation", "Насыщенность", 1, 0, 8, .01f, "Коррекция");
    F(c, "vignette", "Виньетка", .3f, 0, 3, .01f, "Коррекция").tip = "Естественное затемнение к углам кадра, как у объектива (закон cos⁴). 0,3 — углы темнее примерно на треть ступени: едва заметно, но картинка собраннее";
    auto vol = [](const Node& n) { return n.b("volumetric_fog_enabled"); };
    B(c, "volumetric_fog_enabled", "Включены", false, "Лучи света").tip = "Объёмный туман: солнечные лучи видны в воздухе, тени объектов прорезают их";
    F(c, "volumetric_fog_density", "Плотность", .03f, 0, 1, .001f, "Лучи света").visible = vol;
    F(c, "volumetric_fog_anisotropy", "Направленность", .6f, -.9f, .9f, .01f, "Лучи света").visible = vol;
    F(c, "volumetric_fog_length", "Дальность", 64, 1, 1000, .1f, "Лучи света").visible = vol;
    F(c, "volumetric_fog_intensity", "Яркость", 1, 0, 16, .01f, "Лучи света").visible = vol;
    B(c, "contact_shadows", "Контактные тени", true, "Качество").tip = "Мелкие тени у основания объектов и в щелях (по буферу глубины)";
    F(c, "sharpen", "Резкость", .25f, 0, 1, .01f, "Качество").tip = "Резкость после сглаживания (RCAS, как в FSR): возвращает мелкие детали и не даёт ореолов и «звона» на контрастных краях";
    F(c, "chromatic_aberration", "Хроматическая аберрация", .15f, 0, 4, .01f, "Эффекты камеры").tip =
      "Цветная кайма объектива: красный и синий чуть расходятся только у краёв кадра, центр остаётся чистым. 0,15 — около 1–2 пикселей у края";
    F(c, "film_grain", "Зерно плёнки", 0, 0, 2, .01f, "Эффекты камеры");
    F(c, "motion_blur", "Размытие движения", 0, 0, 1, .01f, "Эффекты камеры").tip = "Смазывание быстро движущихся объектов и кадра при повороте камеры";
    B(c, "dof_enabled", "Глубина резкости", false, "Эффекты камеры").tip = "Размытие того, что ближе или дальше точки фокуса (боке)";
    auto dof = [](const Node& n) { return n.b("dof_enabled"); };
    F(c, "dof_focus_distance", "Фокус", 10, .1f, 1000, .05f, "Эффекты камеры").visible = dof;
    F(c, "dof_blur_amount", "Сила размытия", .5f, 0, 1, .01f, "Эффекты камеры").visible = dof;
    { auto& p = F(c, "wind_direction", "Направление", 30, -360, 360, .5f, "Ветер"); p.hint = "°"; p.tip = "Куда дует ветер: трава, листва и деревья качаются по нему"; }
    F(c, "wind_strength", "Сила", 1, 0, 4, .01f, "Ветер"); F(c, "wind_speed", "Порывы", 1, 0, 5, .01f, "Ветер").tip = "Как быстро бегут волны порывов";
    B(c, "ssil_enabled", "Включён", false, "Непрямой свет").tip = "Свет отражается от освещённых поверхностей на соседние: цветные отсветы, мягкий подсвет теней, тёмные закрытые помещения";
    auto gi = [](const Node& n) { return n.b("ssil_enabled"); };
    { auto& p = E(c, "gi_method", "Метод", "По экрану (SSGI),Объёмный (воксели)", 1, "Непрямой свет"); p.visible = gi;
      p.tip = "Объёмный: сцена вокруг камеры переводится в воксели, свет отражается и от того, что за кадром, а в комнатах без окон темно.\nПо экрану: дешевле, но видит только то, что в кадре"; }
    F(c, "ssil_intensity", "Сила", 1, 0, 4, .01f, "Непрямой свет").visible = gi;
    { auto& p = F(c, "gi_distance", "Дальность", 50, 10, 400, .5f, "Непрямой свет"); p.hint = "м"; p.visible = [](const Node& n) { return n.b("ssil_enabled") && n.i("gi_method") == 1; };
      p.tip = "Докуда от камеры считается объёмный непрямой свет. Меньше — мельче воксели и точнее отсветы вблизи"; }
    { auto& p = E(c, "ray_tracing", "Режим", "Выключена,Тени,Всё (тени, отражения, непрямой свет)", 0, "Трассировка лучей");
      p.tip = "Аппаратные лучи (GeForce RTX, Radeon RX 6000 и новее), как Lumen в UE5:\n"
              "тени — точные мягкие тени солнца и всех ламп вместо карт теней;\n"
              "всё — ещё отражения с учётом шероховатости (видно и то, что за кадром) и непрямой свет с многократными отскоками и AO.\n"
              "Без лучей на видеокарте и на низком и среднем качестве — обычные методы. Качество «Ультра (RT)» включает всё"; }
    { auto& p = F(c, "rt_distance", "Дальность непрямого света", 80, 10, 500, .5f, "Трассировка лучей"); p.hint = "м"; p.visible = [](const Node& n) { return n.i("ray_tracing") == 2; };
      p.tip = "Докуда летят лучи непрямого света и AO. Дальше — точнее свет в больших пространствах, ближе — быстрее"; }
    auto cl = [](const Node& n) { return n.i("background_mode") == 2 && n.b("clouds_enabled"); };
    B(c, "clouds_enabled", "Включены", false, "Облака").tip = "Объёмные облака: плывут по ветру, отбрасывают тени на землю, видны в отражениях";
    c.props.back().visible = [](const Node& n) { return n.i("background_mode") == 2; };
    F(c, "clouds_coverage", "Покрытие", .45f, 0, 1, .01f, "Облака").visible = cl;
    F(c, "clouds_density", "Плотность", 1, 0, 4, .01f, "Облака").visible = cl;
    auto& ch = F(c, "clouds_height", "Высота", 1500, 100, 8000, 10, "Облака"); ch.visible = cl; ch.hint = "м";
    auto& ct = F(c, "clouds_thickness", "Толщина", 2200, 100, 6000, 10, "Облака"); ct.visible = cl; ct.hint = "м";
    auto& cw = F(c, "clouds_wind_speed", "Ветер", 12, 0, 300, .1f, "Облака"); cw.visible = cl; cw.hint = "м/с";
    auto& cd = F(c, "clouds_wind_direction", "Направление ветра", 30, 0, 360, 1, "Облака"); cd.visible = cl; cd.hint = "°";
    B(c, "clouds_shadows", "Тени от облаков", true, "Облака").visible = cl; }
  { auto& c = def("Marker3D", "Node3D", "Marker3D", "Метка в 3D: удобна для точек появления, целей, путей.", true); (void)c; }
  { auto& c = def("Timer", "Node", "Timer", "Таймер: отсчитывает время и посылает сигнал timeout.", false);
    F(c, "wait_time", "Время ожидания", 1, .001f, 1e6f, .01f).hint = "с"; B(c, "one_shot", "Однократно", false); B(c, "autostart", "Автозапуск", false); c.signals = {"timeout"}; }
  // физика
  { auto& c = def("CollisionObject3D", "Node3D", "Object", "Основа физических тел.", true, false);
    I(c, "collision_layer", "Слой", 1, 0, 1048575, "Столкновения").tip = "Битовая маска: 1 — слой 1, 2 — слой 2, 4 — слой 3, 8 — слой 4… (сумма — несколько слоёв). Тела сталкиваются, если слой одного входит в маску другого.";
    I(c, "collision_mask", "Маска", 1, 0, 1048575, "Столкновения").tip = "Битовая маска: 1 — слой 1, 2 — слой 2, 4 — слой 3, 8 — слой 4… (сумма — несколько слоёв). Тела сталкиваются, если слой одного входит в маску другого."; }
  { auto& c = def("StaticBody3D", "CollisionObject3D", "StaticBody3D", "Неподвижное тело: пол, стены, препятствия. Форма — дочерний CollisionShape3D.", true);
    F(c, "friction", "Трение", 1, 0, 2, .01f, "Материал"); F(c, "bounce", "Упругость", 0, 0, 1, .01f, "Материал");
    V3(c, "constant_linear_velocity", "Скорость поверхности", {0, 0, 0}, "Движение поверхности").tip = "Тела и персонажи на поверхности едут с этой скоростью, хотя само тело стоит: конвейер, эскалатор, течение.";
    V3(c, "constant_angular_velocity", "Вращение поверхности", {0, 0, 0}, "Движение поверхности").tip = "Поверхность «крутится» под телами, само тело стоит: карусель, вращающийся диск (рад/с).";
  }
  { auto& c = def("CharacterBody3D", "CollisionObject3D", "CharacterBody3D", "Тело персонажа: двигается кодом (velocity + move_and_slide()), скользит по стенам, стоит на полу.", true);
    V3(c, "velocity", "Скорость", {0, 0, 0}); auto& fa = F(c, "floor_max_angle", "Макс. угол пола", .785398f, 0, 1.5708f, .001f, "Пол и стены"); fa.degrees = true;
    F(c, "floor_snap_length", "Прилипание к полу", .12f, 0, 4, .01f, "Пол и стены").tip = "На сколько метров персонаж «дотягивается» вниз до пола на спусках и ступеньках (0 — не прилипать).";
    { auto& p = F(c, "max_step_height", "Высота ступеньки", .35f, 0, 4, .01f, "Пол и стены"); p.hint = "м"; p.tip = "На ступеньки и бордюры не выше этого персонаж поднимается сам, без прыжка. 0 — не подниматься."; }
    B(c, "floor_stop_on_slope", "Не съезжать со склона", true, "Пол и стены").tip = "Стоя на склоне без движения, персонаж не сползает вниз под тяжестью.";
    B(c, "slide_on_ceiling", "Скользить по потолку", true, "Пол и стены").tip = "Выключено — ударившись головой о потолок, персонаж теряет и горизонтальную скорость.";
    I(c, "max_slides", "Итераций скольжения", 6, 1, 32, "Пол и стены").tip = "Сколько раз за шаг персонаж выталкивается из стен; больше — точнее в узких местах.";
    F(c, "mass", "Масса", 80, .1f, 1e5f, .1f, "Толчки").hint = "кг"; F(c, "push_force", "Сила толчка", 1, 0, 20, .01f, "Толчки").tip = "Множитель силы, с которой персонаж толкает твёрдые тела (0 — не толкает).";
    B(c, "ride_platforms", "Ехать на платформах", true, "Толчки").tip = "Стоя на движущемся теле или поверхности со скоростью (конвейер), персонаж едет вместе с ней."; }
  { auto& c = def("RigidBody3D", "CollisionObject3D", "RigidBody3D", "Твёрдое тело: падает, сталкивается и отскакивает само (физика).", true);
    F(c, "mass", "Масса", 1, .001f, 1e5f, .01f); F(c, "gravity_scale", "Множитель гравитации", 1, -16, 16, .01f);
    V3(c, "linear_velocity", "Линейная скорость", {0, 0, 0}); V3(c, "angular_velocity", "Угловая скорость", {0, 0, 0}).hint = "рад/с";
    F(c, "friction", "Трение", .6f, 0, 2, .01f); F(c, "bounce", "Упругость", .2f, 0, 1, .01f); F(c, "rolling_friction", "Сопротивление качению", .04f, 0, 1, .001f);
    F(c, "linear_damp", "Линейное затухание", .02f, 0, 100, .01f); F(c, "angular_damp", "Угловое затухание", .05f, 0, 100, .01f);
    B(c, "lock_rotation", "Без вращения", false); B(c, "freeze", "Заморожено", false);
    V3(c, "center_of_mass", "Смещение центра масс", {0, 0, 0}, "Масса и инерция").tip = "Сдвиг центра масс от расчётного (в осях тела, м): неваляшка, лодка, тяжёлый низ.";
    F(c, "inertia_scale", "Множитель инерции", 1, .01f, 100, .01f, "Масса и инерция").tip = "Больше 1 — тело труднее раскрутить и оно вращается спокойнее; меньше 1 — вертится легче.";
    V3(c, "constant_force", "Постоянная сила", {0, 0, 0}, "Силы").tip = "Сила в мировых осях (Н), действует каждый шаг: двигатель, ветер, плавучесть.";
    V3(c, "constant_torque", "Постоянный момент", {0, 0, 0}, "Силы").tip = "Момент силы в мировых осях (Н·м), действует каждый шаг: мотор, волчок.";
    B(c, "lock_linear_x", "Движение по X", false, "Блокировка осей"); B(c, "lock_linear_y", "Движение по Y", false, "Блокировка осей"); B(c, "lock_linear_z", "Движение по Z", false, "Блокировка осей");
    B(c, "lock_angular_x", "Вращение вокруг X", false, "Блокировка осей"); B(c, "lock_angular_y", "Вращение вокруг Y", false, "Блокировка осей"); B(c, "lock_angular_z", "Вращение вокруг Z", false, "Блокировка осей");
    F(c, "max_linear_velocity", "Макс. скорость", 500, 0, 10000, .1f, "Ограничения").hint = "м/с"; F(c, "max_angular_velocity", "Макс. скорость вращения", 120, 0, 10000, .1f, "Ограничения").hint = "рад/с";
    B(c, "continuous_cd", "Непрерывные столкновения", true, "Ограничения").tip = "Быстрые тела не пролетают сквозь стены (контакты ищутся с запасом на скорость). Выключено — дешевле, но пули могут проскочить.";
    B(c, "can_sleep", "Может засыпать", true, "Ограничения").tip = "Неподвижное тело перестаёт считаться, пока его не толкнут. Выключено — считается всегда.";
    c.signals = {"body_entered(body)", "body_exited(body)"}; }
  { auto& c = def("Area3D", "CollisionObject3D", "Area3D", "Область: замечает тела, которые входят в неё и выходят (сигналы body_entered / body_exited).", true);
    B(c, "monitoring", "Отслеживание", true);
    auto gm = [](const Node& n) { return n.i("gravity_space_override") != 0; };
    E(c, "gravity_space_override", "Гравитация в зоне", "Как везде,Добавить к общей,Заменить общую", 0, "Гравитация").tip = "Твёрдые тела внутри зоны: невесомость, ветряной поток, планета, водоворот.";
    F(c, "gravity", "Сила тяжести", 9.8f, -1000, 1000, .01f, "Гравитация").visible = gm;
    V3(c, "gravity_direction", "Направление", {0, -1, 0}, "Гравитация").visible = [gm](const Node& n) { return gm(n) && !n.b("gravity_point"); };
    B(c, "gravity_point", "К точке (планета)", false, "Гравитация").visible = gm;
    V3(c, "gravity_point_center", "Центр притяжения", {0, 0, 0}, "Гравитация").visible = [gm](const Node& n) { return gm(n) && n.b("gravity_point"); };
    I(c, "priority", "Приоритет", 0, -100, 100, "Гравитация").visible = gm;
    B(c, "damp_override", "Своё затухание", false, "Сопротивление среды").tip = "Тела внутри зоны тормозятся иначе: вода, мёд, вязкая жидкость.";
    F(c, "linear_damp", "Линейное затухание", 1, 0, 100, .01f, "Сопротивление среды").visible = [](const Node& n) { return n.b("damp_override"); };
    F(c, "angular_damp", "Угловое затухание", 1, 0, 100, .01f, "Сопротивление среды").visible = [](const Node& n) { return n.b("damp_override"); };
    auto fw = [](const Node& n) { return n.b("flow_enabled"); };
    B(c, "flow_enabled", "Поток (ветер, течение)", false, "Поток").tip = "Тянет тела внутри зоны к скорости потока: ветер, конвейер воздуха, течение реки, пылесос.";
    V3(c, "flow_velocity", "Скорость потока, м/с", {0, 0, -5}, "Поток").visible = fw;
    F(c, "flow_strength", "Цепкость потока", 2, 0, 100, .01f, "Поток").visible = fw;
    auto fl = [](const Node& n) { return n.b("fluid_enabled"); };
    B(c, "fluid_enabled", "Жидкость (плавучесть)", false, "Жидкость").tip = "Закон Архимеда: тела легче жидкости всплывают, тяжёлые тонут, лодки качаются на волне. Поверхность — высота над центром зоны.";
    F(c, "fluid_surface", "Уровень поверхности", 0, -1e4f, 1e4f, .01f, "Жидкость").visible = fl;
    F(c, "fluid_density", "Плотность, кг/м³", 1000, 0, 20000, 1, "Жидкость").visible = fl;
    F(c, "fluid_drag", "Вязкость", 1.5f, 0, 100, .01f, "Жидкость").visible = fl;
    c.signals = {"body_entered(body)", "body_exited(body)", "area_entered(area)", "area_exited(area)"}; }
  { auto& c = def("CollisionShape3D", "Node3D", "CollisionShape3D", "Форма столкновений для физического тела (родителя).", true);
    E(c, "shape", "Форма", "Коробка=BoxShape3D,Сфера=SphereShape3D,Капсула=CapsuleShape3D,Цилиндр=CylinderShape3D,По сетке модели=ConcavePolygonShape3D,Выпуклая оболочка=ConvexPolygonShape3D", 0).tip =
      "«По сетке» берёт треугольники из MeshInstance3D (родителя тела или соседей формы) — для неподвижных тел. «Выпуклая оболочка» обтягивает ту же модель — для падающих и движущихся.";
    V3(c, "size", "Размер", {1, 1, 1}).visible = [](const Node& n) { return n.i("shape") == 0; };
    F(c, "radius", "Радиус", .5f, .001f, 1e4f, .01f).visible = [](const Node& n) { int s = n.i("shape"); return s >= 1 && s <= 3; };
    F(c, "height", "Высота", 2, .001f, 1e4f, .01f).visible = [](const Node& n) { int s = n.i("shape"); return s == 2 || s == 3; };
    B(c, "disabled", "Отключена", false); }
  // интерфейс поверх игры (как Control в Godot)
  { auto& c = def("Control", "Node", "Control", "Элемент интерфейса поверх игры. Пустой Control удобен как корень сцены интерфейса и для группировки.", false);
    E(c, "anchor", "Привязка", "Слева сверху,Сверху по центру,Справа сверху,Слева по центру,По центру,Справа по центру,Слева снизу,Снизу по центру,Справа снизу,Во весь экран (родителя)", 0, "Макет");
    V2(c, "position", "Положение", 16, 16, "Макет").visible = [](const Node& n) { return n.i("anchor") != 9; };
    V2(c, "size", "Размер", 160, 40, "Макет").visible = [](const Node& n) { return n.i("anchor") != 9; };
    B(c, "visible", "Видимый", true, "Видимость"); C(c, "modulate", "Модуляция", {1, 1, 1, 1}, "Видимость"); }
  { auto& c = def("Label", "Control", "Label", "Надпись: текст поверх игры (счёт, подсказки, здоровье).", false);
    P(c, "text", "Текст", PT::Multiline, Var::Str("Текст")); I(c, "font_size", "Размер шрифта", 24, 6, 256);
    C(c, "font_color", "Цвет шрифта", {1, 1, 1, 1}); B(c, "outline", "Обводка", true); E(c, "horizontal_alignment", "Выравнивание", "Слева,По центру,Справа", 0);
    E(c, "vertical_alignment", "По вертикали", "Сверху,По центру,Снизу", 0, "Текст подробно");
    F(c, "line_spacing", "Межстрочный интервал", 1.15f, .5f, 4, .01f, "Текст подробно").tip = "Расстояние между строками в долях размера шрифта";
    C(c, "outline_color", "Цвет обводки", {0, 0, 0, .8f}, "Текст подробно").visible = [](const Node& n) { return n.b("outline"); };
    F(c, "outline_size", "Толщина обводки", .06f, .01f, .3f, .005f, "Текст подробно").visible = [](const Node& n) { return n.b("outline"); };
    c.props.back().tip = "В долях размера шрифта";
    B(c, "autowrap", "Перенос по словам", false, "Текст подробно").tip = "Длинные строки переносятся по ширине надписи";
    B(c, "clip_text", "Обрезать по рамке", false, "Текст подробно"); }
  { auto& c = def("Button", "Control", "Button", "Кнопка: по нажатию посылает сигнал pressed.", false);
    P(c, "text", "Текст", PT::String, Var::Str("Кнопка")); I(c, "font_size", "Размер шрифта", 20, 6, 256);
    B(c, "disabled", "Отключена", false).tip = "Не нажимается и выглядит бледнее";
    E(c, "horizontal_alignment", "Выравнивание текста", "Слева,По центру,Справа", 1);
    C(c, "font_color", "Цвет текста", {.9f, .91f, .93f, 1}, "Стиль");
    C(c, "color_normal", "Фон", {.19f, .21f, .25f, .92f}, "Стиль"); C(c, "color_hover", "Фон под мышью", {.27f, .3f, .36f, .95f}, "Стиль");
    C(c, "color_pressed", "Фон нажатой", {.12f, .14f, .17f, .95f}, "Стиль");
    C(c, "border_color", "Рамка", {.35f, .38f, .44f, 1}, "Стиль"); C(c, "border_hover", "Рамка под мышью", {.44f, .73f, .98f, 1}, "Стиль");
    F(c, "border_width", "Толщина рамки", 1, 0, 32, .1f, "Стиль").hint = "пикс."; F(c, "corner_radius", "Скругление", 4, 0, 200, .1f, "Стиль").hint = "пикс.";
    c.signals = {"pressed", "mouse_entered", "mouse_exited"}; }
  { auto& c = def("ColorRect", "Control", "ColorRect", "Прямоугольник цвета (фон, полоса, затемнение).", false);
    C(c, "color", "Цвет", {1, 1, 1, 1}); }
  { auto& c = def("ProgressBar", "Control", "ProgressBar", "Полоса прогресса (здоровье, загрузка).", false);
    F(c, "value", "Значение", 50, -1e9f, 1e9f, .1f); F(c, "min_value", "Минимум", 0, -1e9f, 1e9f, .1f); F(c, "max_value", "Максимум", 100, -1e9f, 1e9f, .1f);
    C(c, "fill_color", "Цвет заполнения", {.44f, .73f, .98f, 1}); B(c, "show_percentage", "Показывать %", true);
    E(c, "fill_mode", "Заполнение", "Слева направо,Справа налево,Снизу вверх,Сверху вниз,Из центра", 0, "Стиль");
    C(c, "back_color", "Фон", {.1f, .11f, .13f, .85f}, "Стиль"); F(c, "corner_radius", "Скругление", 3, 0, 200, .1f, "Стиль").hint = "пикс.";
    C(c, "border_color", "Рамка", {0, 0, 0, 0}, "Стиль"); F(c, "border_width", "Толщина рамки", 0, 0, 32, .1f, "Стиль").hint = "пикс.";
    I(c, "percent_decimals", "Знаков в процентах", 0, 0, 4, "Стиль").visible = [](const Node& n) { return n.b("show_percentage"); }; }
  { auto& c = def("TextureRect", "Control", "TextureRect", "Картинка поверх игры: иконки, логотип, прицел, фон меню.", false);
    FILEP(c, "texture", "Текстура", IMG); E(c, "stretch_mode", "Растяжение", "Растянуть,Сохранять пропорции,По центру (без масштаба)", 1); B(c, "flip_h", "Отразить по X", false); }
  // звук
  static const char* SND = "*.wav,*.mp3,*.flac";
  { auto& c = def("AudioStreamPlayer", "Node", "AudioStreamPlayer", "Звук без положения в пространстве: музыка, интерфейс. Файлы .wav, .mp3, .flac.", false);
    FILEP(c, "stream", "Звук", SND, "Звук"); F(c, "volume_db", "Громкость", 0, -80, 24, .1f, "Звук").hint = "дБ"; F(c, "pitch_scale", "Высота тона", 1, .01f, 4, .01f, "Звук");
    B(c, "autoplay", "Автовоспроизведение", false, "Звук"); B(c, "loop", "Повтор", false, "Звук"); c.signals = {"finished"}; }
  { auto& c = def("AudioStreamPlayer3D", "Node3D", "AudioStreamPlayer3D", "Звук в 3D: тише с расстоянием и слышен с нужной стороны (шаги, выстрелы, водопад).", true);
    FILEP(c, "stream", "Звук", SND, "Звук"); F(c, "volume_db", "Громкость", 0, -80, 24, .1f, "Звук").hint = "дБ"; F(c, "pitch_scale", "Высота тона", 1, .01f, 4, .01f, "Звук");
    B(c, "autoplay", "Автовоспроизведение", false, "Звук"); B(c, "loop", "Повтор", false, "Звук");
    F(c, "unit_size", "Расстояние полной громкости", 2, .01f, 1000, .1f, "Затухание").hint = "м"; F(c, "max_distance", "Макс. расстояние", 60, .1f, 10000, .1f, "Затухание").hint = "м";
    c.signals = {"finished"}; }
  // частицы
  { auto& c = def("CPUParticles3D", "Node3D", "CPUParticles3D", "Частицы: искры, дым, пыль, взрывы, магия. Считаются на процессоре, видны и в редакторе.", true);
    B(c, "emitting", "Испускать", true, "Время"); I(c, "amount", "Количество", 48, 1, 1000000000, "Время").tip = "Сколько частиц живёт одновременно. Ограничения нет, но частицы считаются на процессоре: десятки тысяч и больше заметно нагружают кадр"; F(c, "lifetime", "Время жизни", 1.2f, .01f, 600, .01f, "Время").hint = "с";
    B(c, "one_shot", "Однократно", false, "Время"); F(c, "explosiveness", "Взрывность", 0, 0, 1, .01f, "Время"); F(c, "randomness", "Случайность жизни", .3f, 0, 1, .01f, "Время");
    E(c, "emission_shape", "Форма", "Точка,Сфера,Коробка,Кольцо", 0, "Испускание"); F(c, "emission_radius", "Радиус", .5f, 0, 1000, .01f, "Испускание").visible = [](const Node& n) { int k = n.i("emission_shape"); return k == 1 || k == 3; };
    V3(c, "emission_box", "Размер коробки", {1, 1, 1}, "Испускание").visible = [](const Node& n) { return n.i("emission_shape") == 2; };
    V3(c, "direction", "Направление", {0, 1, 0}, "Движение"); auto& sp = F(c, "spread", "Разброс", .5f, 0, 3.1416f, .01f, "Движение"); sp.degrees = true;
    F(c, "initial_velocity_min", "Скорость мин.", 2, 0, 1000, .01f, "Движение"); F(c, "initial_velocity_max", "Скорость макс.", 4, 0, 1000, .01f, "Движение");
    V3(c, "gravity", "Гравитация", {0, -9.8f, 0}, "Движение"); F(c, "damping", "Затухание скорости", 0, 0, 100, .01f, "Движение");
    E(c, "particle_mesh", "Сетка", "Куб,Сфера", 1, "Вид"); F(c, "scale_start", "Размер в начале", .14f, 0, 100, .005f, "Вид"); F(c, "scale_end", "Размер в конце", .02f, 0, 100, .005f, "Вид");
    C(c, "color_start", "Цвет в начале", {1, .75f, .3f, 1}, "Вид"); C(c, "color_end", "Цвет в конце", {.9f, .2f, .1f, 1}, "Вид");
    F(c, "emission_energy", "Свечение", 2, 0, 64, .01f, "Вид"); B(c, "cast_shadow", "Отбрасывать тень", false, "Вид"); }
  // частицы на видеокарте: шаг — вычислительный шейдер, рисование — indirect; сотни тысяч частиц почти не стоят процессору
  { auto& c = def("GPUParticles3D", "Node3D", "GPUParticles3D", "Частицы на видеокарте: огонь, искры, дым, пыль, магия, дождь. Сотни тысяч частиц без нагрузки на процессор, мягкие края у поверхностей, освещение, турбулентность, отскок от пола.", true);
    B(c, "emitting", "Испускать", true, "Время"); I(c, "amount", "Количество", 2000, 1, 4194304, "Время").tip = "Сколько частиц живёт одновременно. Считаются на видеокарте: сотни тысяч — обычное дело (каждая частица — 36 байт памяти видеокарты)";
    F(c, "lifetime", "Время жизни", 1.5f, .01f, 600, .01f, "Время").hint = "с";
    B(c, "one_shot", "Однократно", false, "Время"); F(c, "explosiveness", "Взрывность", 0, 0, 1, .01f, "Время").tip = "0 — частицы рождаются равномерно, 1 — все разом (вспышка, взрыв)";
    F(c, "randomness", "Случайность жизни", .3f, 0, 1, .01f, "Время"); F(c, "speed_scale", "Скорость времени", 1, 0, 64, .01f, "Время");
    E(c, "emission_shape", "Форма", "Точка,Сфера,Коробка,Кольцо", 0, "Испускание"); F(c, "emission_radius", "Радиус", .5f, 0, 1000, .01f, "Испускание").visible = [](const Node& n) { int k = n.i("emission_shape"); return k == 1 || k == 3; };
    V3(c, "emission_box", "Размер коробки", {1, 1, 1}, "Испускание").visible = [](const Node& n) { return n.i("emission_shape") == 2; };
    V3(c, "direction", "Направление", {0, 1, 0}, "Движение"); auto& sp = F(c, "spread", "Разброс", .5f, 0, 3.1416f, .01f, "Движение"); sp.degrees = true;
    F(c, "initial_velocity_min", "Скорость мин.", 2, 0, 1000, .01f, "Движение"); F(c, "initial_velocity_max", "Скорость макс.", 4, 0, 1000, .01f, "Движение");
    V3(c, "gravity", "Гравитация", {0, -9.8f, 0}, "Движение"); F(c, "damping", "Затухание скорости", 0, 0, 100, .01f, "Движение");
    F(c, "turbulence", "Турбулентность", 0, 0, 1000, .01f, "Движение").tip = "Вихри: дым клубится, искры и магия кружатся (сила, м/с²)";
    F(c, "turbulence_size", "Размер вихрей", 1, .01f, 1000, .01f, "Движение").hint = "м";
    B(c, "collide_floor", "Отскок от пола", false, "Столкновения"); auto vis = [](const Node& n) { return n.b("collide_floor"); };
    F(c, "floor_height", "Высота пола", 0, -10000, 10000, .01f, "Столкновения").visible = vis; F(c, "bounce", "Упругость", .35f, 0, 1, .01f, "Столкновения").visible = vis;
    F(c, "friction", "Трение", .3f, 0, 10, .01f, "Столкновения").visible = vis;
    E(c, "draw_mode", "Вид", "Светящиеся спрайты,Спрайты: дым и пыль,Сферы,Кубы", 0, "Вид").tip = "Светящиеся — свет складывается (огонь, искры, магия); дым — прозрачные, освещаются солнцем и небом; сферы и кубы — настоящие сетки с тенями окружения";
    auto sprite = [](const Node& n) { return n.i("draw_mode") <= 1; };
    FILEP(c, "texture", "Текстура спрайта", IMG, "Вид").visible = sprite;
    F(c, "scale_start", "Размер в начале", .15f, 0, 100, .005f, "Вид"); F(c, "scale_end", "Размер в конце", .03f, 0, 100, .005f, "Вид"); F(c, "size_randomness", "Случайность размера", .3f, 0, 1, .01f, "Вид");
    C(c, "color_start", "Цвет в начале", {1, .7f, .3f, 1}, "Вид"); C(c, "color_end", "Цвет в конце", {.9f, .2f, .05f, 0}, "Вид").tip = "Альфа — непрозрачность: к концу жизни частица тает";
    F(c, "emission_energy", "Свечение", 2.5f, 0, 64, .01f, "Вид");
    B(c, "lit", "Освещение", true, "Вид").visible = [](const Node& n) { return n.i("draw_mode") == 1; };
    F(c, "softness", "Мягкость у поверхностей", .3f, .001f, 100, .01f, "Вид").visible = sprite;
    F(c, "stretch", "Растяжение по скорости", 0, 0, 10, .001f, "Вид").visible = sprite;
    auto& spn = F(c, "spin", "Вращение", 0, -62.8f, 62.8f, .01f, "Вид"); spn.degrees = true; spn.hint = "/с"; }
  // жидкость и газ частицами: считаются на процессоре тем же шагом, что физика; сталкиваются с телами и толкают их
  { auto& c = def("Fluid3D", "Node3D", "Fluid3D", "Жидкость или газ из частиц: вода течёт, разливается, обтекает препятствия и держит на плаву тела; газ (дым, пар, ядовитое облако) поднимается, остывает, расходится и уносится ветром. Частицы толкают физические тела.", true);
    auto liq = [](const Node& n) { return n.i("medium") == 0; }; auto gas = [](const Node& n) { return n.i("medium") == 1; };
    E(c, "medium", "Вещество", "Жидкость,Газ или дым", 0, "Вещество").tip = "Жидкость несжимаема: течёт, разливается, давит на тела (плавучесть). Газ лёгкий: всплывает, пока тёплый, расходится и тает";
    F(c, "particle_size", "Размер частицы", .1f, .02f, 2, .005f, "Вещество").hint = "м";
    c.props.back().tip = "Расстояние между частицами в покое: меньше — подробнее (и дороже: частиц на тот же объём больше в кубе)";
    I(c, "max_particles", "Частиц не больше", 4000, 1, 60000, "Вещество").tip = "Считаются на процессоре (все ядра): 4–8 тысяч — легко, 20 тысяч — для мощного процессора";
    F(c, "density", "Плотность, кг/м³", 1000, .01f, 20000, .1f, "Вещество").tip = "Вода — 1000, масло — 900, мёд — 1400, лава — 3100, воздух — 1,2. Чем плотнее, тем сильнее жидкость толкает тела и держит их на плаву";
    F(c, "viscosity", "Вязкость", .02f, 0, 1, .005f, "Вещество").tip = "0 — вода, 0,3 — масло, 0,6 — мёд, 0,9 — лава";
    F(c, "surface_tension", "Поверхностное натяжение", .3f, 0, 1, .01f, "Вещество").visible = liq;
    c.props.back().tip = "Частицы слегка тянутся друг к другу: лужа держится вместе, струя не рассыпается в пыль. 0 — как песок";
    F(c, "gravity_scale", "Множитель гравитации", 1, -10, 10, .01f, "Вещество").visible = liq;
    F(c, "friction", "Трение о тела", .1f, 0, 1, .01f, "Вещество");
    B(c, "fill_enabled", "Начальный объём", true, "Начальный объём").visible = liq;
    c.props.back().tip = "При запуске узел наполнен жидкостью: коробка этого размера вокруг узла (в его осях)";
    auto fv = [](const Node& n) { return n.i("medium") == 0 && n.b("fill_enabled"); };
    V3(c, "fill_size", "Размер", {1.5f, 1, 1.5f}, "Начальный объём").visible = fv; V3(c, "fill_offset", "Смещение", {0, 0, 0}, "Начальный объём").visible = fv;
    B(c, "emitting", "Испускать", true, "Источник"); c.props.back().tip = "Выключите из скрипта — источник перестанет давать частицы (кран закрыт), уже рождённые останутся"; B(c, "source_enabled", "Источник", false, "Источник").tip = "Кран, фонтан, труба с паром: частицы рождаются каждый кадр";
    auto sv = [](const Node& n) { return n.b("source_enabled"); };
    F(c, "source_rate", "Частиц в секунду", 300, 0, 100000, 1, "Источник").visible = sv; F(c, "source_radius", "Радиус струи", .12f, 0, 100, .005f, "Источник").visible = sv;
    V3(c, "source_velocity", "Скорость струи", {0, 0, 0}, "Источник").visible = sv; c.props.back().hint = "м/с";
    V3(c, "source_offset", "Место источника", {0, 0, 0}, "Источник").visible = sv;
    F(c, "lifetime", "Время жизни", 6, .05f, 600, .01f, "Поведение газа").visible = gas; c.props.back().hint = "с";
    F(c, "lifetime_randomness", "Случайность жизни", .3f, 0, 1, .01f, "Поведение газа").visible = gas;
    F(c, "rise", "Всплытие", 3, -30, 30, .01f, "Поведение газа").visible = gas; c.props.back().tip = "Ускорение вверх у свежего (тёплого) газа, м/с². Отрицательное — тяжёлый газ стелется по земле";
    F(c, "cooling", "Остывание", .4f, 0, 20, .01f, "Поведение газа").visible = gas; c.props.back().tip = "Как быстро газ перестаёт всплывать (1/с)";
    F(c, "expansion", "Расширение", .6f, 0, 1, .01f, "Поведение газа").visible = gas; c.props.back().tip = "Насколько сильно газ расходится в стороны (давление частиц)";
    V3(c, "wind", "Ветер", {0, 0, 0}, "Поведение газа").visible = gas; c.props.back().hint = "м/с";
    F(c, "wind_drag", "Увлечение ветром", .6f, 0, 20, .01f, "Поведение газа").visible = gas;
    F(c, "turbulence", "Турбулентность", 2, 0, 100, .01f, "Поведение газа").visible = gas; F(c, "turbulence_size", "Размер вихрей", 1, .01f, 100, .01f, "Поведение газа").visible = gas;
    B(c, "container_enabled", "Сосуд", false, "Границы").tip = "Невидимые стенки-коробка вокруг узла: аквариум, бассейн, комната с дымом";
    V3(c, "container_size", "Размер сосуда", {4, 3, 4}, "Границы").visible = [](const Node& n) { return n.b("container_enabled"); };
    B(c, "collide_bodies", "Сталкиваться с телами", true, "Границы").tip = "Частицы обтекают статичные, физические тела и персонажей";
    F(c, "push_bodies", "Сила на тела", 1, 0, 1000, .01f, "Границы").tip = "1 — по законам физики (плавучесть, удар струи). Газ сам по себе очень лёгкий: чтобы он двигал предметы (вентилятор, взрывная волна), увеличьте до 20–200";
    F(c, "kill_height", "Удалять ниже", -60, -100000, 100000, .1f, "Границы").hint = "м";
    E(c, "render_mode", "Вид жидкости", "Поверхность,Капли", 0, "Вид").visible = liq;
    C(c, "color", "Цвет", {.18f, .45f, .6f, .6f}, "Вид").visible = liq; c.props.back().tip = "Альфа — прозрачность: меньше 1 — вода и стекло с преломлением, 1 — непрозрачная (мёд, лава, краска)";
    F(c, "roughness", "Шероховатость", .04f, 0, 1, .01f, "Вид").visible = liq; F(c, "refraction", "Преломление", .06f, 0, 1, .005f, "Вид").visible = liq;
    B(c, "ripples", "Рябь", true, "Вид").visible = liq;
    E(c, "gas_look", "Вид газа", "Дым и пар,Свечение: огонь и плазма", 0, "Вид").visible = gas;
    F(c, "size_start", "Размер облачка в начале", .5f, 0, 100, .01f, "Вид").visible = gas; F(c, "size_end", "Размер в конце", 1.8f, 0, 100, .01f, "Вид").visible = gas;
    C(c, "color_start", "Цвет в начале", {.85f, .85f, .85f, .55f}, "Вид").visible = gas; C(c, "color_end", "Цвет в конце", {.6f, .6f, .62f, 0}, "Вид").visible = gas;
    C(c, "emission", "Свечение", {1, .35f, .08f, 1}, "Вид").visible = liq; F(c, "emission_energy", "Сила свечения", 0, 0, 64, .01f, "Вид");
    B(c, "cast_shadow", "Отбрасывать тень", false, "Вид").visible = liq; }
  // персонаж-манекен с процедурной анимацией (ходьба/бег по скорости, прыжок, жесты) — скелет считается на видеокарте
  { auto& c = def("Humanoid3D", "Node3D", "Humanoid3D", "Человек-манекен со скелетом: сам переключает «стоит / идёт / бежит / прыжок» по скорости перемещения и поворачивается по ходу движения. Подходит для NPC и игрока.", true);
    E(c, "animation", "Анимация", "Авто (по скорости),Стоит,Идёт,Бежит,Прыжок,Машет рукой,Танцует", 0, "Анимация").tip = "Авто: поза выбирается по скорости, с которой объект двигают скрипт или физика";
    F(c, "animation_speed", "Скорость анимации", 1, 0, 8, .01f, "Анимация");
    B(c, "face_motion", "Поворачиваться по ходу", true, "Анимация");
    F(c, "height", "Рост", 1.8f, .1f, 100, .01f, "Вид").hint = "м";
    C(c, "shirt_color", "Цвет кофты", {.18f, .42f, .78f, 1}, "Вид"); C(c, "pants_color", "Цвет брюк", {.2f, .22f, .27f, 1}, "Вид");
    C(c, "skin_color", "Цвет кожи", {.93f, .76f, .62f, 1}, "Вид"); C(c, "shoes_color", "Цвет обуви", {.12f, .1f, .09f, 1}, "Вид"); C(c, "hair_color", "Цвет волос", {.27f, .2f, .14f, 1}, "Вид");
    B(c, "cast_shadow", "Отбрасывает тень", true, "Вид"); }
  // «Авто-персонаж»: нейросеть AutoAnim ставит кости любой модели или рисунку, анимация строится по тому, что объект делает
  { auto& c = def("AutoCharacter3D", "Node3D", "Humanoid3D", "Умный персонаж: нейросеть сама смотрит на модель или рисунок, ставит кости и анимирует на лету — стоит, идёт, бежит, прыгает, поворачивается по ходу. Может сам ходить: к цели, гулять, обходить и перепрыгивать препятствия.", true);
    { std::string f = "*.png,*.jpg,*.jpeg,*.bmp,*.tga,*.webp,*.glb,*.gltf,*.vzm,*.nsub," + imp::patterns(); for (auto& ch : f) if (ch == ' ') ch = ',';
      auto& m = FILEP(c, "model_file", "Модель или рисунок", "", "Персонаж"); m.hint = f; m.tip = "Пусто — встроенный манекен. Можно 3D-модель без скелета (GLB, FBX, OBJ…) или картинку персонажа на прозрачном или однотонном фоне"; }
    FILEP(c, "albedo_texture", "Текстура", IMG, "Персонаж").tip = "Своя картинка поверх модели: ложится по её развёртке, а без развёртки — проекцией с трёх сторон. С ней персонаж непрозрачный";
    F(c, "texture_scale", "Масштаб текстуры", 1, .01f, 100, .01f, "Персонаж").visible = [](const Node& n) { return !n.s("albedo_texture").empty(); };
    B(c, "solid", "Без прозрачности", true, "Персонаж").tip = "Модель сплошная: стекло, дырки по альфе и невидимые задние стороны отключены (волосы и листья остаются)";
    E(c, "body", "Кто это", "Определить самому,Человек,Четвероногое,Крылатое,Змея или рыба,Многоногое,Без конечностей", 0, "Персонаж").tip = "Нейросеть определяет сама; если ошиблась — укажите";
    { auto& p = F(c, "height", "Рост", 0, 0, 100, .01f, "Персонаж"); p.hint = "м"; p.tip = "0 — как в файле (манекен и рисунок — около 1.7 м)"; }
    { auto& p = F(c, "turn_model", "Довернуть лицо", 0, -180, 180, 90, "Персонаж"); p.hint = "°"; p.tip = "Если персонаж идёт боком или спиной вперёд"; }
    C(c, "color", "Оттенок", {1, 1, 1, 1}, "Персонаж"); B(c, "cast_shadow", "Отбрасывает тень", true, "Персонаж");
    B(c, "auto", "Авто-анимация", true, "Анимация").tip = "Стоит, идёт, бежит, прыгает — по тому, как объект двигается на самом деле";
    P(c, "action", "Стоя делает", PT::String, Var::Str(""), "Анимация").tip = "Словами: «помаши», «потанцуй», «садись», «поклонись», «приседай», «думай»…";
    F(c, "animation_speed", "Скорость анимации", 1, 0, 8, .01f, "Анимация");
    B(c, "face_motion", "Лицом по ходу", true, "Анимация");
    E(c, "control", "Управление", "Скрипты и физика,Сам идёт за целью,Сам гуляет,Клавиши WASD,Идёт по клику мыши", 0, "Поведение").tip = "Если персонаж лежит внутри CharacterBody3D — двигается тело (с гравитацией и столкновениями)";
    auto ctl = [](std::initializer_list<int> l) { std::vector<int> v(l); return [v](const Node& n) { return std::find(v.begin(), v.end(), n.i("control")) != v.end(); }; };
    { auto& p = P(c, "target", "Цель", PT::String, Var::Str("@игрок"), "Поведение"); p.tip = "Путь к объекту от этого узла («../Игрок») или @группа («@игрок»)"; p.visible = ctl({1}); }
    { auto& p = F(c, "stop_distance", "Остановиться за", 1.5f, 0, 1000, .1f, "Поведение"); p.hint = "м"; p.visible = ctl({1}); }
    { auto& p = F(c, "radius", "Радиус прогулки", 6, .5f, 1000, .1f, "Поведение"); p.hint = "м"; p.visible = ctl({2}); }
    F(c, "walk_speed", "Скорость шага", 1.6f, .1f, 100, .1f, "Поведение").hint = "м/с";
    F(c, "run_speed", "Скорость бега", 4.5f, .1f, 100, .1f, "Поведение").hint = "м/с";
    { auto& p = F(c, "run_distance", "Бежать, если дальше", 6, 0, 1000, .1f, "Поведение"); p.hint = "м"; p.visible = ctl({1, 4}); }
    B(c, "avoid", "Обходить стены", true, "Поведение");
    B(c, "jump_over", "Прыгать через", true, "Поведение").tip = "Перепрыгивать низкие препятствия";
    F(c, "jump_height", "Высота прыжка", .9f, 0, 100, .05f, "Поведение").hint = "м";
    c.signals = {"arrived", "command_finished(text)", "unknown_command(text)"}; }
  // растительность: трава плитками (инстансинг, прореживание вдаль) и процедурные деревья с уровнями детализации
  { auto& c = def("Grass3D", "Node3D", "Grass3D", "Трава: тысячи травинок, качаются на ветру. Поле собирается из одинаковых плиток (быстро), вдали редеет и исчезает.", true);
    V2(c, "size", "Размер поля", 10, 10, "Поле").hint = "м"; E(c, "shape", "Форма", "Прямоугольник,Круг", 0, "Поле");
    F(c, "density", "Густота", 60, 1, 400, .5f, "Поле").hint = "травинок на м²";
    F(c, "lod_distance", "Видна до", 45, 5, 500, .5f, "Поле").hint = "м";
    c.props.back().tip = "Дальше этого расстояния трава не рисуется, ближе к нему — постепенно редеет";
    F(c, "blade_height", "Высота травинок", .35f, .02f, 3, .01f, "Травинки").hint = "м"; F(c, "height_random", "Разброс высоты", .4f, 0, 1, .01f, "Травинки");
    F(c, "blade_width", "Ширина травинок", .045f, .005f, .5f, .001f, "Травинки").hint = "м";
    C(c, "color_base", "Цвет у земли", {.25f, .38f, .15f, 1}, "Цвет"); C(c, "color_tip", "Цвет кончиков", {.54f, .68f, .27f, 1}, "Цвет");
    F(c, "color_random", "Разброс оттенка", .18f, 0, 1, .01f, "Цвет"); F(c, "dry_amount", "Сухая трава", .15f, 0, 1, .01f, "Цвет");
    C(c, "dry_color", "Цвет сухой", {.7f, .65f, .43f, 1}, "Цвет");
    F(c, "flowers", "Цветы", .02f, 0, .3f, .001f, "Цвет").tip = "Доля травинок с цветком на конце"; C(c, "flower_color", "Цвет цветов", {.97f, .95f, .98f, 1}, "Цвет");
    F(c, "wind_strength", "Сила ветра", 1, 0, 4, .01f, "Ветер").tip = "Направление и порывы — в «Окружении» (раздел «Ветер»)";
    I(c, "seed", "Зерно случайности", 1, 0, 99999, "Поле"); B(c, "cast_shadow", "Отбрасывает тень", false, "Поле"); }
  { auto& c = def("Tree3D", "Node3D", "Tree3D", "Дерево или целый лес: ствол, ветви и листва строятся по параметрам; вдали — упрощённые варианты. Качается на ветру.", true);
    E(c, "tree_type", "Порода", "Лиственное,Ель,Берёза", 0, "Дерево"); E(c, "season", "Сезон", "Лето,Осень", 0, "Дерево");
    I(c, "seed", "Зерно (форма)", 1, 0, 99999, "Дерево");
    F(c, "height", "Высота", 7, .5f, 80, .05f, "Дерево").hint = "м"; F(c, "trunk_radius", "Толщина ствола", .2f, .02f, 3, .005f, "Дерево").hint = "м";
    F(c, "crown_size", "Ширина кроны", 1, .3f, 2.5f, .01f, "Дерево"); F(c, "leaf_density", "Густота листвы", 1, .1f, 3, .01f, "Дерево"); F(c, "leaf_size", "Размер листвы", 1, .3f, 3, .01f, "Дерево");
    C(c, "leaf_tint", "Оттенок листвы", {1, 1, 1, 1}, "Дерево"); C(c, "bark_tint", "Оттенок коры", {1, 1, 1, 1}, "Дерево");
    I(c, "count", "Деревьев", 1, 1, 5000, "Лес").tip = "Больше 1 — лес: деревья расставляются случайно в круге, разного размера и формы";
    { auto& p = F(c, "area_radius", "Радиус леса", 15, 1, 2000, .1f, "Лес"); p.hint = "м"; p.visible = [](const Node& n) { return n.i("count") > 1; }; }
    F(c, "size_random", "Разброс размера", .25f, 0, .8f, .01f, "Лес").visible = [](const Node& n) { return n.i("count") > 1; };
    F(c, "wind_strength", "Сила ветра", 1, 0, 4, .01f, "Ветер"); B(c, "cast_shadow", "Отбрасывает тень", true, "Дерево"); }
  // ландшафт: карта высот с генератором, кистями и четырьмя слоями покраски (scene/terrain.cpp)
  { auto& c = def("Terrain3D", "Node3D", "Terrain3D", "Ландшафт: холмы, горы, остров или долина с озером строятся по параметрам, дальше правятся кистями "
      "(поднять, опустить, сгладить, покрасить). Вдали рисуется проще; трава и деревья садятся на рельеф, по нему ходят и ездят.", true);
    E(c, "generator", "Рельеф", "Холмы,Горы,Остров,Долина с озером,Плато,Ровный", 0, "Рельеф");
    F(c, "size", "Сторона", 256, 8, 16384, 1, "Рельеф").hint = "м";
    E(c, "resolution", "Детализация", "129×129,257×257,513×513,1025×1025,2049×2049", 2, "Рельеф").tip = "Точек высоты по стороне: больше — мельче подробности и больше памяти (2049×2049 — около 35 МБ)";
    F(c, "height", "Высота гор", 40, .1f, 4000, .1f, "Рельеф").hint = "м";
    I(c, "seed", "Зерно случайности", 1, 0, 99999, "Рельеф");
    F(c, "roughness", "Неровность", .5f, 0, 1, .01f, "Рельеф");
    F(c, "erosion", "Эрозия", .5f, 0, 1, .01f, "Рельеф").tip = "Размыв водой: русла, осыпи и наносы в низинах";
    E(c, "slope_layer", "Склоны покрывает", "Ничего,Слой 1,Слой 2,Слой 3,Слой 4", 2, "Склоны").tip = "Этот слой сам ложится на крутые склоны — и после правки кистями";
    { auto& p = F(c, "slope_angle", "Круче чем", 38 * PI / 180, 10 * PI / 180, 80 * PI / 180, .01f, "Склоны"); p.degrees = true; p.visible = [](const Node& n) { return n.i("slope_layer") > 0; }; }
    static const char* kLayer[4] = {"Слой 1 · трава", "Слой 2 · скалы", "Слой 3 · песок", "Слой 4 · снег"};
    const float tile[4] = {4, 7, 3, 5}, rough[4] = {.85f, .72f, .9f, .55f};
    for (int k = 0; k < 4; k++) { std::string p = "layer" + std::to_string(k + 1) + "_";
      FILEP(c, (p + "texture").c_str(), "Текстура", IMG, kLayer[k]).tip = "Своя картинка слоя (альфа — высота для смешивания). Пусто — встроенная";
      FILEP(c, (p + "normal").c_str(), "Карта нормалей", IMG, kLayer[k]);
      F(c, (p + "tile").c_str(), "Повтор через", tile[k], .1f, 500, .05f, kLayer[k]).hint = "м";
      C(c, (p + "tint").c_str(), "Оттенок", {1, 1, 1, 1}, kLayer[k]);
      F(c, (p + "roughness").c_str(), "Шероховатость", rough[k], .03f, 1, .01f, kLayer[k]); }
    F(c, "lod_distance", "Подробно до", 60, 5, 2000, 1, "Отрисовка").hint = "м";
    c.props.back().tip = "Ближе — полная детализация; дальше рельеф рисуется проще (в 2, 4 и 8 раз)";
    F(c, "normal_strength", "Рельефность текстур", 1, 0, 3, .01f, "Отрисовка");
    B(c, "cast_shadow", "Отбрасывает тень", true, "Отрисовка");
    B(c, "collision", "Столкновения", true, "Физика").tip = "По ландшафту ходят персонажи, катятся тела и ездят машины";
    FILEP(c, "data_file", "Файл рельефа", "*.terrain", "Данные").tip = "Записывается сам при сохранении сцены, если рельеф правили кистями. Нетронутый рельеф строится по параметрам — файла не нужно";
    { auto& p = I(c, "data_rev", "Правка", 0, 0, 2000000000, "Данные"); p.visible = [](const Node&) { return false; }; }
    { auto& p = P(c, "data_id", "Номер данных", PT::String, Var::Str(""), "Данные"); p.visible = [](const Node&) { return false; }; } }
  { auto& c = def("RayCast3D", "Node3D", "RayCast3D", "Луч: каждый кадр физики проверяет, во что упирается (земля под ногами, прицел, видимость врага).", true);
    B(c, "enabled", "Включён", true); V3(c, "target_position", "Конец луча", {0, -1, 0}); B(c, "exclude_parent", "Не видеть родителя", true);
    I(c, "collision_mask", "Маска", 1, 0, 1048575).tip = "Какие слои видит луч (битовая маска, как у тел)."; }
  // ---- 1.01: новые кирпичики ----
  static const char* kTargetTip = "Путь к объекту от этого узла («../Игрок», «/root/Сцена/Игрок») или @группа — первый объект группы («@игрок»)";
  // физика: тело, которое двигают анимация или поведение (лифт, дверь, платформа); персонажи на нём едут вместе с ним
  { auto& c = def("AnimatableBody3D", "StaticBody3D", "AnimatableBody3D", "Движущееся неподвижное тело: платформы, лифты, двери. Двигайте его «Качанием», «Путём» или скриптом — "
      "персонажи, стоящие на нём, едут вместе с ним.", true); (void)c; }
  { auto& c = def("ConstantForce3D", "Node", "ConstantForce3D", "Постоянная сила для родителя: твёрдое тело разгоняется (ракета, ветер, течение), персонаж — получает ускорение.", false);
    B(c, "active", "Включена", true); V3(c, "force", "Сила", {0, 0, -10}).tip = "Для твёрдого тела — ньютоны (ускорение = сила / масса), для персонажа — м/с²";
    B(c, "local", "В осях родителя", false); }
  // 3D: текст и картинки в мире
  { auto& c = def("Label3D", "Node3D", "Label3D", "Надпись в 3D: всегда смотрит на камеру (имена над головами, таблички, подсказки, урон).", true);
    P(c, "text", "Текст", PT::Multiline, Var::Str("Текст")); F(c, "font_size", "Высота букв", .5f, .01f, 100, .01f).hint = "м";
    C(c, "font_color", "Цвет", {1, 1, 1, 1}); B(c, "outline", "Обводка", true);
    F(c, "max_distance", "Видна до", 60, 0, 100000, .5f).hint = "м";
    B(c, "hide_occluded", "Прятать за стенами", true).tip = "В игре надпись не видна сквозь тела со столкновениями (проверка лучом)";
    B(c, "fixed_size", "Постоянный размер на экране", false).tip = "Не уменьшается с расстоянием (как метки целей)"; }
  { auto& c = def("Sprite3D", "Node3D", "Sprite3D", "Картинка в 3D: листья, таблички, частицы, 2,5D-персонажи, иконки над объектами.", true);
    FILEP(c, "texture", "Текстура", IMG); F(c, "pixel_size", "Ширина", 1, .001f, 10000, .01f).hint = "м";
    c.props.back().tip = "Ширина картинки в метрах; высота — по пропорциям текстуры";
    C(c, "modulate", "Цвет", {1, 1, 1, 1}); E(c, "billboard", "К камере", "Нет,Всегда,Только поворот по Y", 1);
    B(c, "shaded", "Освещается", false); B(c, "double_sided", "Две стороны", true); F(c, "alpha_cut", "Порог прозрачности", .5f, 0, 1, .01f);
    B(c, "flip_h", "Отразить по X", false); B(c, "cast_shadow", "Отбрасывает тень", false); }
  // поведение: подключается к родителю (как компоненты в Unity) — без единой строки кода
  { auto& c = def("Rotator3D", "Node", "Rotator3D", "Вращение: родитель крутится сам (вентилятор, монета, планета, колесо обозрения).", false);
    B(c, "active", "Включено", true); { auto& p = V3(c, "speed", "Скорость", {0, 90, 0}); p.hint = "°/с"; p.tip = "Градусов в секунду вокруг осей X, Y, Z"; }
    E(c, "space", "Оси", "Свои (родителя),Мировые", 0); }
  { auto& c = def("Oscillator3D", "Node", "Oscillator3D", "Качание: родитель плавно ездит туда-обратно и поворачивается — двери, лифты, платформы, маятники, парящие предметы. "
      "Из скрипта или сигнала: play(), play_backwards(), toggle(), stop().", false);
    B(c, "active", "Запуск сразу", true); V3(c, "offset", "Сдвиг", {0, 2, 0}).hint = "м";
    { auto& p = V3(c, "rotation_offset", "Поворот", {0, 0, 0}); p.hint = "°"; p.tip = "Например, дверь на петлях: Y = 90"; }
    V3(c, "scale_offset", "Изменение масштаба", {0, 0, 0});
    F(c, "duration", "Время в одну сторону", 2, .01f, 100000, .01f).hint = "с";
    E(c, "mode", "Режим", "Туда-обратно плавно,Туда-обратно равномерно,По кругу (с начала),Один раз", 0);
    F(c, "delay", "Задержка старта", 0, 0, 100000, .01f).hint = "с";
    F(c, "pause", "Пауза на краях", 0, 0, 100000, .01f).hint = "с";
    c.signals = {"finished", "reached_end", "reached_start"}; }
  { auto& c = def("OverTime", "Node", "Timer", "Меняется со временем: родитель растёт, опускается, гаснет — дерево вырастает за час, костёр догорает за десять минут, снег копится всю ночь. "
      "Пока не видно камере, ничего не считается: вернулись — и всё уже такое, каким должно стать.", false);
    B(c, "active", "Запуск сразу", true); E(c, "what", "Что меняется", "Размер,Сдвиг,Поворот,Яркость (свет или свечение),Любое число", 0);
    { auto& p = P(c, "property", "Свойство", PT::String, Var::Str("")); p.tip = "Имя свойства родителя, например omni_range или transparency"; p.visible = [](const Node& n) { return n.i("what") == 4; }; }
    auto num = [](const Node& n) { int w = n.i("what"); return w == 0 || w > 2; }; auto vec = [](const Node& n) { int w = n.i("what"); return w == 1 || w == 2; };
    F(c, "from", "Сначала", .1f, -1e6f, 1e6f, .01f).visible = num; c.props.back().tip = "Размер и яркость — во сколько раз от исходных (1 — как есть)"; F(c, "to", "В конце", 1, -1e6f, 1e6f, .01f).visible = num;
    V3(c, "amount", "На сколько", {0, 1, 0}).visible = vec; c.props.back().tip = "Метры для сдвига, градусы для поворота";
    F(c, "duration", "За сколько", 60, .01f, 1e8f, .1f).hint = "с"; F(c, "elapsed", "Уже прошло", 0, 0, 1e8f, .1f).hint = "с"; c.props.back().tip = "Начать не сначала: полувыросшее дерево";
    E(c, "curve", "Как", "Ровно,Плавно,Быстро вначале,Быстро в конце", 0); E(c, "repeat", "Повтор", "Один раз,Туда-обратно,По кругу", 0);
    E(c, "at_end", "Потом", "Ничего,Скрыть родителя,Удалить родителя", 0).visible = [](const Node& n) { return n.i("repeat") == 0; }; c.signals = {"finished"}; }
  { auto& c = def("Path3D", "Node3D", "Path3D", "Путь: кривая через дочерние метки (Marker3D) по порядку. Вдоль неё ездит «Движение по пути» (PathFollow3D).", true);
    B(c, "closed", "Замкнутый", false); B(c, "smooth", "Плавный", true); }
  { auto& c = def("PathFollow3D", "Node3D", "PathFollow3D", "Движение по пути: должен быть ребёнком Path3D; едет по кривой и везёт своих детей (вагонетка, патруль, пролёт камеры).", true);
    B(c, "active", "Ехать сразу", true); F(c, "speed", "Скорость", 3, -10000, 10000, .01f).hint = "м/с";
    F(c, "progress", "Пройдено", 0, -1e6f, 1e6f, .01f).hint = "м";
    E(c, "loop_mode", "В конце", "По кругу,Туда-обратно,Остановиться", 0); B(c, "rotate", "Поворачивать по ходу", true);
    c.signals = {"finished"}; }
  { auto& c = def("Follow3D", "Node", "Follow3D", "Следование: родитель догоняет цель — камера за игроком, спутник, враг-преследователь. Персонаж (CharacterBody3D) идёт к цели сам, с гравитацией.", false);
    B(c, "active", "Включено", true); P(c, "target", "Цель", PT::String, Var::Str("@игрок")).tip = kTargetTip;
    E(c, "mode", "Как", "Плавно догонять (камера),С постоянной скоростью (преследование)", 0);
    V3(c, "offset", "Смещение от цели", {0, 4, 6}).tip = "Где держаться относительно цели (в мировых осях)";
    F(c, "smoothing", "Скорость догоняния", 5, 0, 1000, .01f).tip = "0 — мгновенно; больше — резче";
    c.props.back().visible = [](const Node& n) { return n.i("mode") == 0; };
    F(c, "speed", "Скорость", 3, 0, 10000, .01f).visible = [](const Node& n) { return n.i("mode") == 1; }; c.props.back().hint = "м/с";
    F(c, "stop_distance", "Остановиться за", 1.5f, 0, 10000, .01f).visible = [](const Node& n) { return n.i("mode") == 1; }; c.props.back().hint = "м";
    B(c, "around", "Обходить стены", false).visible = [](const Node& n) { return n.i("mode") == 1; }; c.props.back().tip = "Путь считается один раз на всех, кто преследует эту цель (общий мозг толпы)";
    B(c, "look_at_target", "Смотреть на цель", true);
    c.signals = {"reached"}; }
  { auto& c = def("LookAt3D", "Node", "LookAt3D", "Поворот к цели: родитель всё время смотрит на цель осью −Z (турель, голова NPC, прожектор, камера наблюдения).", false);
    B(c, "active", "Включено", true); P(c, "target", "Цель", PT::String, Var::Str("@игрок")).tip = kTargetTip;
    B(c, "only_y", "Только по горизонтали", false); F(c, "turn_speed", "Скорость поворота", 0, 0, 1000, .01f).tip = "0 — мгновенно"; }
  { auto& c = def("SpringArm3D", "Node3D", "SpringArm3D", "Штанга камеры (вид от третьего лица): дети отодвигаются назад по оси +Z на длину штанги, но не проходят сквозь стены.", true);
    F(c, "spring_length", "Длина", 4, 0, 10000, .01f).hint = "м"; F(c, "margin", "Зазор", .2f, 0, 10, .01f).hint = "м"; B(c, "collide", "Не проходить сквозь стены", true); }
  { auto& c = def("RemoteTransform3D", "Node3D", "RemoteTransform3D", "Копировать положение: цель всё время стоит там же, где этот объект (камера на руке, оружие в руке, объект на кости).", true);
    P(c, "target", "Цель", PT::String, Var::Str("")).tip = kTargetTip;
    B(c, "update_position", "Положение", true); B(c, "update_rotation", "Поворот", true); B(c, "update_scale", "Масштаб", false); }
  { auto& c = def("Lifetime", "Node", "Lifetime", "Время жизни: через заданное время удаляет родителя (пули, следы, эффекты, временные предметы).", false);
    B(c, "active", "Включено", true); F(c, "time", "Время", 5, .001f, 1e6f, .01f).hint = "с";
    E(c, "action", "Потом", "Удалить родителя,Скрыть родителя,Только сигнал", 0); c.signals = {"timeout"}; }
  { auto& c = def("Spawner3D", "Node3D", "Spawner3D", "Спавнер: создаёт копии сцены (.tscn) или своего первого ребёнка — враги, монеты, пули, падающие предметы. Из скрипта: spawn().", true);
    B(c, "active", "Создавать сразу", true); FILEP(c, "scene", "Сцена", "*.tscn").tip = "Пусто — образец: первый ребёнок спавнера (в игре он сам не появляется)";
    F(c, "interval", "Каждые", 2, .001f, 1e6f, .01f).hint = "с"; I(c, "amount", "Сколько за раз", 1, 1, 10000);
    I(c, "max_alive", "Не больше живых", 10, 0, 1000000).tip = "0 — без ограничения"; I(c, "total", "Всего", 0, 0, 100000000).tip = "0 — без ограничения";
    F(c, "radius", "Разброс", 0, 0, 1e5f, .01f).hint = "м"; B(c, "random_rotation", "Случайный поворот", false);
    V3(c, "initial_velocity", "Начальная скорость", {0, 0, 0}).tip = "Для твёрдых тел и персонажей, в осях спавнера (пули: 0, 0, −30)";
    B(c, "as_children", "Детьми спавнера", false).tip = "Иначе копии появляются рядом (у родителя спавнера) и не двигаются вместе с ним";
    c.signals = {"spawned(node)"}; }
  { auto& c = def("Array3D", "Node3D", "Array3D", "Повтор (массив): дети повторяются рядами — заборы, колонны, ступени, окна, ряды деревьев. В игре копии настоящие (физика, скрипты).", true);
    I(c, "count_x", "Копий по X", 5, 1, 10000); I(c, "count_y", "Копий по Y", 1, 1, 10000); I(c, "count_z", "Копий по Z", 1, 1, 10000);
    V3(c, "spacing", "Шаг", {2, 2, 2}).hint = "м"; B(c, "centered", "По центру", false);
    { auto& p = B(c, "expanded", "Развёрнут", false); p.visible = [](const Node&) { return false; }; } }
  { auto& c = def("Scatter3D", "Node3D", "Scatter3D", "Разброс: дети раскидываются случайно — камни, кусты, ящики, обломки, звёзды. На ландшафте садятся на рельеф. В игре копии настоящие.", true);
    I(c, "count", "Копий", 20, 1, 100000); E(c, "shape", "Область", "Круг,Прямоугольник,Шар", 0);
    V3(c, "size", "Размер области", {10, 0, 10}).tip = "Круг: X — диаметр; прямоугольник — X×Z; шар — X — диаметр";
    I(c, "seed", "Зерно случайности", 1, 0, 1000000); B(c, "random_rotation", "Случайный поворот", true);
    F(c, "scale_min", "Масштаб от", .8f, .001f, 1000, .01f); F(c, "scale_max", "Масштаб до", 1.2f, .001f, 1000, .01f);
    B(c, "snap_to_ground", "На рельеф", true).tip = "Если под областью есть ландшафт (Terrain3D) — каждая копия встаёт на землю";
    { auto& p = B(c, "expanded", "Развёрнут", false); p.visible = [](const Node&) { return false; }; } }
  { auto& c = def("LightFlicker3D", "Node", "LightFlicker3D", "Мерцание: родитель-свет (или светящаяся модель) мерцает — костёр, факел, свеча, неисправная лампа, сирена.", false);
    B(c, "active", "Включено", true); E(c, "mode", "Как", "Пламя,Пульс,Неисправная лампа", 0);
    F(c, "amount", "Сила", .35f, 0, 1, .01f); F(c, "speed", "Частота", 8, .01f, 100, .01f).hint = "Гц"; }
  { auto& c = def("VisibleOnScreenNotifier3D", "Node3D", "VisibleOnScreenNotifier3D", "Датчик видимости: сигналы, когда коробка попадает в кадр и уходит из него (включать врагов и звук только на экране).", true);
    V3(c, "size", "Размер", {2, 2, 2}).hint = "м"; c.signals = {"screen_entered", "screen_exited"}; }
  { auto& c = def("ActionListener", "Node", "ActionListener", "Реакция на клавишу: сигналы pressed / released, когда нажато действие из настроек ввода. Подключите сигнал к любому объекту — без скрипта.", false);
    P(c, "action", "Действие", PT::String, Var::Str("interact")).tip = "Имя действия из «Проект → Ввод» (jump, interact, fire…) или клавиша: E, Space, Mouse Left";
    c.signals = {"pressed", "released"}; }
  // интерфейс: ещё элементы и контейнеры-раскладки
  { auto& c = def("Panel", "Control", "Panel", "Панель: подложка со скруглёнными углами и рамкой — окна, меню, карточки, полосы.", false);
    C(c, "color", "Цвет", {.11f, .13f, .17f, .9f}); C(c, "border_color", "Цвет рамки", {.35f, .4f, .5f, 1}); F(c, "border_width", "Толщина рамки", 1, 0, 64, .1f);
    F(c, "corner_radius", "Скругление", 8, 0, 512, .5f); }
  { auto& c = def("CheckBox", "Control", "CheckBox", "Флажок или переключатель: включить / выключить (звук, полный экран, настройки). Сигнал toggled(включён).", false);
    P(c, "text", "Текст", PT::String, Var::Str("Флажок")); I(c, "font_size", "Размер шрифта", 20, 6, 256); B(c, "button_pressed", "Включён", false);
    E(c, "style", "Вид", "Флажок,Переключатель", 0); c.signals = {"toggled(on)"}; }
  { auto& c = def("Slider", "Control", "Slider", "Ползунок: громкость, чувствительность, яркость. Сигнал value_changed(значение).", false);
    F(c, "value", "Значение", 50, -1e9f, 1e9f, .01f); F(c, "min_value", "Минимум", 0, -1e9f, 1e9f, .01f); F(c, "max_value", "Максимум", 100, -1e9f, 1e9f, .01f);
    F(c, "step", "Шаг", 1, 0, 1e9f, .001f); B(c, "vertical", "Вертикальный", false); C(c, "fill_color", "Цвет", {.44f, .73f, .98f, 1});
    c.signals = {"value_changed(value)"}; }
  { auto& c = def("LineEdit", "Control", "LineEdit", "Поле ввода текста: имя игрока, чат, пароль, код. Сигналы text_changed(текст) и text_submitted(текст) (Enter).", false);
    P(c, "text", "Текст", PT::String, Var::Str("")); P(c, "placeholder_text", "Подсказка", PT::String, Var::Str("Введите текст…"));
    I(c, "font_size", "Размер шрифта", 20, 6, 256); I(c, "max_length", "Макс. символов", 0, 0, 100000).tip = "0 — без ограничения";
    B(c, "secret", "Скрывать (пароль)", false); B(c, "editable", "Можно править", true);
    c.signals = {"text_changed(text)", "text_submitted(text)"}; }
  { auto& c = def("OptionButton", "Control", "OptionButton", "Выбор из списка: качество графики, разрешение, сложность. Сигнал item_selected(номер), номер с 0.", false);
    P(c, "items", "Варианты", PT::Multiline, Var::Str("Низкое\nСреднее\nВысокое")).tip = "Каждый вариант — с новой строки";
    I(c, "selected", "Выбран", 0, -1, 100000); I(c, "font_size", "Размер шрифта", 20, 6, 256); c.signals = {"item_selected(index)"}; }
  { auto& c = def("TextureButton", "Control", "TextureButton", "Кнопка-картинка: иконки инвентаря, кнопки меню из своих картинок. Сигнал pressed.", false);
    FILEP(c, "texture_normal", "Обычная", IMG); FILEP(c, "texture_hover", "Под курсором", IMG); FILEP(c, "texture_pressed", "Нажатая", IMG);
    B(c, "keep_aspect", "Сохранять пропорции", true); c.signals = {"pressed", "mouse_entered", "mouse_exited"}; }
  { auto& c = def("NinePatchRect", "Control", "NinePatchRect", "Растягиваемая рамка: углы картинки не искажаются, середина тянется — окна, диалоги, кнопки любого размера.", false);
    FILEP(c, "texture", "Текстура", IMG); I(c, "patch_margin", "Ширина углов", 16, 0, 4096).hint = "пикс."; C(c, "color", "Цвет", {1, 1, 1, 1}); }
  { auto& c = def("RadialProgress", "Control", "RadialProgress", "Круговой индикатор: перезарядка, таймер, загрузка, круговое здоровье.", false);
    F(c, "value", "Значение", 75, -1e9f, 1e9f, .1f); F(c, "max_value", "Максимум", 100, -1e9f, 1e9f, .1f); C(c, "fill_color", "Цвет", {.44f, .73f, .98f, 1});
    C(c, "back_color", "Цвет фона", {1, 1, 1, .15f}); F(c, "thickness", "Толщина", 10, 1, 512, .5f); B(c, "show_percentage", "Показывать %", true); }
  { auto& c = def("Separator", "Control", "Separator", "Разделитель: тонкая линия между частями меню.", false);
    C(c, "color", "Цвет", {1, 1, 1, .25f}); B(c, "vertical", "Вертикальный", false); F(c, "thickness", "Толщина", 2, .5f, 64, .5f); }
  const char* kBoxTip = "Дети раскладываются сами, их привязка и положение не важны — только размер";
  { auto& c = def("VBoxContainer", "Control", "VBoxContainer", "Столбец: дети встают друг под другом (меню, списки, настройки).", false);
    F(c, "separation", "Промежуток", 8, 0, 1000, .5f).tip = kBoxTip; E(c, "alignment", "Выравнивание", "Начало,Центр,Конец", 0); B(c, "fill", "Растягивать детей по ширине", true); }
  { auto& c = def("HBoxContainer", "Control", "HBoxContainer", "Строка: дети встают в ряд слева направо (панель кнопок, слоты инвентаря).", false);
    F(c, "separation", "Промежуток", 8, 0, 1000, .5f).tip = kBoxTip; E(c, "alignment", "Выравнивание", "Начало,Центр,Конец", 0); B(c, "fill", "Растягивать детей по высоте", true); }
  { auto& c = def("GridContainer", "Control", "GridContainer", "Сетка: дети по клеткам в несколько столбцов (инвентарь, выбор уровня, таблица).", false);
    I(c, "columns", "Столбцов", 3, 1, 1000); F(c, "separation", "Промежуток", 8, 0, 1000, .5f).tip = kBoxTip; }
  { auto& c = def("CenterContainer", "Control", "CenterContainer", "По центру: дети стоят точно в середине контейнера.", false); (void)c; }
  { auto& c = def("MarginContainer", "Control", "MarginContainer", "Отступы: дети занимают контейнер целиком, но с отступами от краёв.", false);
    F(c, "margin_left", "Слева", 16, 0, 10000, .5f); F(c, "margin_top", "Сверху", 16, 0, 10000, .5f); F(c, "margin_right", "Справа", 16, 0, 10000, .5f); F(c, "margin_bottom", "Снизу", 16, 0, 10000, .5f); }
  // ---- 1.1: суставы (соединения тел), машины, взрывы, готовые компоненты игры ----
  static const char* kBodyTip = "Путь к физическому телу от этого объекта: «..» — родитель, «../Дверь», «/root/Сцена/Мост». Пусто — мир (неподвижная точка)";
  auto deg = [](PropDef& p) -> PropDef& { p.degrees = true; return p; };
  { auto& c = def("Joint3D", "Node3D", "Joint3D", "Основа суставов: соединяет тело A с телом B (или с миром) в точке, где стоит сустав. Оси сустава — оси этого объекта.", true, false);
    P(c, "node_a", "Тело A", PT::String, Var::Str(".."), "Соединение").tip = kBodyTip;
    P(c, "node_b", "Тело B", PT::String, Var::Str(""), "Соединение").tip = kBodyTip;
    B(c, "enabled", "Включён", true, "Соединение").tip = "Выключенный сустав не держит тела. Сломанный сустав выключается сам (сигнал broken)";
    B(c, "exclude_nodes_from_collision", "Тела не сталкиваются друг с другом", true, "Соединение");
    { auto& p = F(c, "break_force", "Порог разрушения (сила)", 0, 0, 1e9f, 1, "Разрушение"); p.hint = "Н"; p.tip = "Сустав ломается, если сила в нём больше. 0 — не ломается. Вес 1 кг на Земле ≈ 9,8 Н"; }
    { auto& p = F(c, "break_torque", "Порог разрушения (момент)", 0, 0, 1e9f, 1, "Разрушение"); p.hint = "Н·м"; p.tip = "Сустав ломается, если крутящий момент в нём больше. 0 — не ломается"; }
    { auto& p = F(c, "stiffness_hz", "Жёсткость", 0, 0, 1000, .1f, "Точность"); p.hint = "Гц"; p.tip = "Частота мягкого ограничения. 0 — из настроек проекта (60 Гц). Ниже — сустав «пружинит», выше — твёрже (нужно больше подшагов)"; }
    F(c, "damping_ratio", "Затухание", 0, 0, 100, .01f, "Точность").tip = "0 — из настроек проекта (2). 1 — критическое затухание";
    c.signals = {"broken"}; }
  { auto& c = def("PinJoint3D", "Joint3D", "PinJoint3D", "Шарнир-точка (шаровой): тела держатся в одной точке и свободно вращаются — цепи, верёвки, маятники, тряпичные куклы.", true); (void)c; }
  auto limits = [&](ClassDef& c, bool angular, const char* grp) {
    B(c, "use_limit", "Ограничить", false, grp);
    auto& lo = F(c, "lower_limit", "Нижний предел", angular ? -PI / 2 : -1, angular ? -PI : -1e5f, angular ? PI : 1e5f, angular ? .001f : .001f, grp); if (angular) lo.degrees = true; else lo.hint = "м";
    lo.visible = [](const Node& n) { return n.b("use_limit"); };
    auto& hi = F(c, "upper_limit", "Верхний предел", angular ? PI / 2 : 1, angular ? -PI : -1e5f, angular ? PI : 1e5f, .001f, grp); if (angular) hi.degrees = true; else hi.hint = "м";
    hi.visible = [](const Node& n) { return n.b("use_limit"); };
  };
  auto motorP = [&](ClassDef& c, bool angular) {
    B(c, "motor_enabled", "Мотор", false, "Мотор").tip = angular ? "Вращает тело B относительно A с заданной скоростью (колесо, ворот, мельница, дверь-автомат)" : "Двигает тело B вдоль оси с заданной скоростью (поршень, лифт, ворота)";
    auto vis = [](const Node& n) { return n.b("motor_enabled"); };
    auto& v = F(c, "motor_target_velocity", "Скорость", angular ? PI : 1, -1e5f, 1e5f, .01f, "Мотор"); v.visible = vis; if (angular) { v.degrees = true; v.hint = "/с"; } else v.hint = "м/с";
    auto& f = F(c, "motor_max_force", angular ? "Наибольший момент" : "Наибольшая сила", angular ? 500 : 1000, 0, 1e9f, 1, "Мотор"); f.visible = vis; f.hint = angular ? "Н·м" : "Н";
  };
  auto springP = [&](ClassDef& c, bool angular) {
    B(c, "spring_enabled", "Пружина", false, "Пружина").tip = angular ? "Тянет к заданному углу (дверь-доводчик, качели, рычаг)" : "Тянет к заданному положению (подвеска, амортизатор, батут)";
    auto vis = [](const Node& n) { return n.b("spring_enabled"); };
    auto& t = F(c, "spring_target", angular ? "Угол покоя" : "Положение покоя", 0, -1e5f, 1e5f, .001f, "Пружина"); t.visible = vis; if (angular) t.degrees = true; else t.hint = "м";
    auto& hz = F(c, "spring_hz", "Частота", 2, .01f, 1000, .01f, "Пружина"); hz.visible = vis; hz.hint = "Гц"; hz.tip = "Сколько раз в секунду качается (не зависит от массы): 1–3 — мягко, 10+ — жёстко";
    auto& dm = F(c, "spring_damping", "Затухание", .5f, 0, 100, .01f, "Пружина"); dm.visible = vis; dm.tip = "0 — качается долго, 1 — останавливается без перелёта";
  };
  { auto& c = def("HingeJoint3D", "Joint3D", "HingeJoint3D", "Петля (ось): тело вращается вокруг оси Z сустава — двери, колёса, качели, мельницы, рычаги. Пределы угла, мотор, пружина.", true);
    limits(c, true, "Предел угла"); motorP(c, true); springP(c, true); }
  { auto& c = def("SliderJoint3D", "Joint3D", "SliderJoint3D", "Ползун: тело ездит вдоль оси X сустава и не поворачивается — поршни, выдвижные ящики, лифты, раздвижные двери, подвеска.", true);
    limits(c, false, "Предел хода"); motorP(c, false); springP(c, false);
    B(c, "free_rotation", "Вращаться вокруг оси", false).tip = "Тело может крутиться вокруг оси хода (винт, вал)"; }
  { auto& c = def("ConeTwistJoint3D", "Joint3D", "ConeTwistJoint3D", "Конус: шаровой шарнир с пределами — плечи и бёдра тряпичных кукол, хвосты, антенны. Ось кручения — X сустава.", true);
    deg(F(c, "swing_span", "Раствор конуса", PI / 4, 0, PI, .001f)).tip = "На сколько тело может отклониться от оси X (180° — без предела)";
    deg(F(c, "twist_span", "Кручение", PI / 6, 0, PI, .001f)).tip = "На сколько тело может прокрутиться вокруг оси X (180° — без предела)";
    B(c, "spring_enabled", "Пружина к центру", false, "Пружина");
    { auto& p = F(c, "spring_hz", "Частота", 2, .01f, 1000, .01f, "Пружина"); p.hint = "Гц"; p.visible = [](const Node& n) { return n.b("spring_enabled"); }; }
    F(c, "spring_damping", "Затухание", .5f, 0, 100, .01f, "Пружина").visible = [](const Node& n) { return n.b("spring_enabled"); }; }
  { auto& c = def("FixedJoint3D", "Joint3D", "FixedJoint3D", "Сварка: тела скреплены намертво (пока не сломается) — разрушаемые постройки, составные предметы, прицеп.", true); (void)c; }
  { auto& c = def("SpringJoint3D", "Joint3D", "SpringJoint3D", "Пружина-расстояние: точка сустава на теле A и точка на теле B (или в мире) держатся на расстоянии — верёвки, тросы, резинки, тарзанка.", true);
    V3(c, "anchor_b", "Точка на теле B", {0, 0, 0}).tip = "В осях тела B от его начала. Без тела B — смещение точки в мире от сустава (например, 0, 3, 0 — крюк на 3 м выше)";
    { auto& p = F(c, "length", "Длина", 0, 0, 1e5f, .001f); p.hint = "м"; p.tip = "0 — расстояние в момент запуска"; }
    { auto& p = F(c, "min_length", "Не короче", 0, 0, 1e5f, .001f, "Пределы"); p.hint = "м"; p.tip = "0 — без предела"; }
    { auto& p = F(c, "max_length", "Не длиннее", 0, 0, 1e5f, .001f, "Пределы"); p.hint = "м"; p.tip = "Верёвка: только этот предел, без пружины. 0 — без предела"; }
    { auto& p = F(c, "spring_hz", "Частота пружины", 0, 0, 1000, .01f, "Пружина"); p.hint = "Гц"; p.tip = "0 — не пружина: жёсткий стержень (если нет пределов) или верёвка (если есть «Не длиннее»)"; }
    F(c, "spring_damping", "Затухание", .3f, 0, 100, .01f, "Пружина"); }
  { auto& c = def("Generic6DOFJoint3D", "Joint3D", "Generic6DOFJoint3D", "Сустав 6 степеней свободы: для каждой оси (3 сдвига, 3 поворота) — закреплено, свободно или в пределах; пружины и моторы. Из него собирается любой механизм.", true);
    static const char* AX[3] = {"x", "y", "z"}; static const char* AXU[3] = {"X", "Y", "Z"};
    for (int a = 0; a < 2; a++) for (int i = 0; i < 3; i++) {
      std::string p = std::string(a ? "angular_" : "linear_") + AX[i] + "_"; std::string grp = std::string(a ? "Поворот вокруг " : "Сдвиг по ") + AXU[i];
      const char* g = grp.c_str();
      auto mode = p + "mode";
      E(c, (p + "mode").c_str(), "Режим", "Закреплено,Свободно,В пределах", 0, g);
      auto& lo = F(c, (p + "lower").c_str(), "Нижний предел", a ? -PI / 4 : -1, a ? -PI : -1e5f, a ? PI : 1e5f, .001f, g); if (a) lo.degrees = true; else lo.hint = "м";
      lo.visible = [mode](const Node& n) { return n.i(mode) == 2; };
      auto& hi = F(c, (p + "upper").c_str(), "Верхний предел", a ? PI / 4 : 1, a ? -PI : -1e5f, a ? PI : 1e5f, .001f, g); if (a) hi.degrees = true; else hi.hint = "м";
      hi.visible = [mode](const Node& n) { return n.i(mode) == 2; };
      B(c, (p + "spring_enabled").c_str(), "Пружина", false, g); std::string se = p + "spring_enabled";
      auto& st = F(c, (p + "spring_target").c_str(), "Покой пружины", 0, -1e5f, 1e5f, .001f, g); if (a) st.degrees = true; st.visible = [se](const Node& n) { return n.b(se); };
      auto& sh = F(c, (p + "spring_hz").c_str(), "Частота пружины", 2, .01f, 1000, .01f, g); sh.hint = "Гц"; sh.visible = [se](const Node& n) { return n.b(se); };
      F(c, (p + "spring_damping").c_str(), "Затухание пружины", .5f, 0, 100, .01f, g).visible = [se](const Node& n) { return n.b(se); };
      B(c, (p + "motor_enabled").c_str(), "Мотор", false, g); std::string me = p + "motor_enabled";
      auto& mv = F(c, (p + "motor_target_velocity").c_str(), "Скорость мотора", 0, -1e5f, 1e5f, .01f, g); if (a) { mv.degrees = true; mv.hint = "/с"; } else mv.hint = "м/с"; mv.visible = [me](const Node& n) { return n.b(me); };
      auto& mf = F(c, (p + "motor_max_force").c_str(), a ? "Момент мотора" : "Сила мотора", 500, 0, 1e9f, 1, g); mf.hint = a ? "Н·м" : "Н"; mf.visible = [me](const Node& n) { return n.b(me); }; } }
  // машина: твёрдое тело с колёсами на лучевой подвеске
  { auto& c = def("VehicleBody3D", "RigidBody3D", "VehicleBody3D", "Машина: кузов — твёрдое тело, колёса (VehicleWheel3D) — его дети. Подвеска, сцепление шин, мотор, тормоз, руль. Подходит для авто, грузовиков, багги, картов.", true);
    { auto& p = F(c, "engine_force", "Тяга мотора", 0, -1e7f, 1e7f, 1, "Управление"); p.hint = "Н"; p.tip = "Сила на ведущих колёсах. Минус — назад. Обычно задаётся «Управлением машиной» или скриптом"; }
    { auto& p = F(c, "brake", "Тормоз", 0, 0, 1e7f, 1, "Управление"); p.hint = "Н"; }
    deg(F(c, "steering", "Поворот руля", 0, -PI / 2, PI / 2, .001f, "Управление")).tip = "Плюс — влево"; }
  { auto& c = def("VehicleWheel3D", "Node3D", "VehicleWheel3D", "Колесо машины: должно быть ребёнком VehicleBody3D. Положение — центр колеса в покое; модель колеса положите внутрь — она будет крутиться и поворачиваться.", true);
    { auto& p = F(c, "wheel_radius", "Радиус", .4f, .01f, 100, .001f, "Колесо"); p.hint = "м"; }
    B(c, "use_as_traction", "Ведущее", true, "Колесо"); B(c, "use_as_steering", "Рулевое", false, "Колесо"); B(c, "use_as_brake", "С тормозом", true, "Колесо");
    { auto& p = F(c, "suspension_rest_length", "Ход подвески", .25f, 0, 10, .001f, "Подвеска"); p.hint = "м"; p.tip = "На сколько колесо может подняться от положения покоя (длина пружины)"; }
    { auto& p = F(c, "suspension_hz", "Жёсткость подвески", 1.6f, .05f, 50, .01f, "Подвеска"); p.hint = "Гц"; p.tip = "Частота качания кузова: 1–1,5 — мягкий седан, 2–3 — спорткар, 4+ — карт"; }
    F(c, "suspension_damping", "Амортизатор", .35f, 0, 10, .01f, "Подвеска").tip = "0 — кузов раскачивается, 0,3–0,5 — как у машины, 1 — без раскачки";
    { auto& p = F(c, "max_suspension_force", "Наибольшая сила подвески", 0, 0, 1e9f, 1, "Подвеска"); p.hint = "Н"; p.tip = "0 — без предела"; }
    F(c, "friction_slip", "Сцепление шины", 1.1f, 0, 10, .01f, "Шина").tip = "Коэффициент трения шины о дорогу: 1 — асфальт, 0,5 — мокро, 0,1 — лёд. Больше силы — занос";
    F(c, "lateral_grip", "Боковое сцепление", 1, 0, 1, .01f, "Шина").tip = "Насколько колесо гасит боковое скольжение: меньше — машина «плывёт» (дрифт)";
    F(c, "rolling_resistance", "Сопротивление качению", .02f, 0, 1, .001f, "Шина"); }
  // взрывная волна: импульс телам в радиусе
  { auto& c = def("RadialImpulse3D", "Node3D", "RadialImpulse3D", "Взрывная волна: толкает твёрдые тела и персонажей в радиусе от этой точки — взрывы, удары, ударная волна, отталкивание. Из скрипта: fire().", true);
    B(c, "fire_on_start", "Сразу при появлении", true).tip = "Удобно вместе со спавнером: появилась копия — грянул взрыв";
    { auto& p = F(c, "radius", "Радиус", 6, .01f, 10000, .01f); p.hint = "м"; }
    { auto& p = F(c, "impulse", "Сила (импульс)", 400, -1e7f, 1e7f, 1); p.hint = "Н·с"; p.tip = "Импульс в центре, к краю спадает до 0. Минус — притягивает (воронка). 1 кг получит скорость = импульс / 1 м/с"; }
    F(c, "up_bias", "Подброс вверх", .3f, 0, 5, .01f).tip = "Добавка направления вверх: тела взлетают, а не только разлетаются";
    I(c, "collision_mask", "Маска", 1048575, 0, 1048575).tip = "Какие слои задевает (битовая маска)";
    B(c, "affect_characters", "Толкать персонажей", true);
    F(c, "damage", "Урон", 0, 0, 1e9f, .1f).tip = "Урон объектам со «Здоровьем» в радиусе (спадает к краю)";
    c.signals = {"fired(count)"}; }
  // ---- готовые компоненты игры (кладутся внутрь объекта, работают без кода) ----
  { auto& c = def("CharacterController3D", "Node", "CharacterController3D", "Управление персонажем: положите в CharacterBody3D — ходьба, бег, прыжок, мышь. Вид от первого и третьего лица, сверху, платформер. Без единой строчки кода.", false);
    B(c, "active", "Включено", true);
    E(c, "mode", "Вид", "От первого лица,От третьего лица,Сверху,Платформер (бок),Танк (поворот клавишами)", 1).tip = "От первого лица — мышь поворачивает тело и камеру внутри него; от третьего — движение относительно камеры, тело поворачивается по ходу";
    { auto& p = F(c, "speed", "Скорость шага", 5, 0, 1000, .01f, "Движение"); p.hint = "м/с"; }
    { auto& p = F(c, "sprint_speed", "Скорость бега", 9, 0, 1000, .01f, "Движение"); p.hint = "м/с"; p.tip = "С зажатым действием sprint (Shift)"; }
    { auto& p = F(c, "acceleration", "Разгон", 40, .01f, 10000, .1f, "Движение"); p.hint = "м/с²"; }
    { auto& p = F(c, "friction", "Торможение", 50, .01f, 10000, .1f, "Движение"); p.hint = "м/с²"; }
    F(c, "air_control", "Управление в воздухе", .35f, 0, 1, .01f, "Движение");
    deg(F(c, "turn_speed", "Скорость поворота", 12, 0, 100, .01f, "Движение")).tip = "Как быстро тело разворачивается по ходу (от 3-го лица, сверху) или клавишами (танк, рад/с)";
    { auto& p = F(c, "jump_height", "Высота прыжка", 1.2f, 0, 1000, .01f, "Прыжок"); p.hint = "м"; }
    I(c, "max_jumps", "Прыжков подряд", 1, 0, 100, "Прыжок").tip = "2 — двойной прыжок";
    { auto& p = F(c, "coyote_time", "Запас после края", .12f, 0, 2, .001f, "Прыжок"); p.hint = "с"; p.tip = "Сколько ещё можно прыгнуть, уже сойдя с края (прощает поздний прыжок)"; }
    { auto& p = F(c, "jump_buffer", "Запоминать нажатие", .12f, 0, 2, .001f, "Прыжок"); p.hint = "с"; p.tip = "Прыжок, нажатый чуть раньше приземления, сработает при касании"; }
    F(c, "gravity_scale", "Множитель гравитации", 1, -16, 16, .01f, "Прыжок"); F(c, "fall_multiplier", "Быстрее падать", 1.6f, 1, 10, .01f, "Прыжок").tip = "Падение быстрее подъёма — прыжок ощущается «тяжелее» (как в платформерах)";
    B(c, "mouse_look", "Обзор мышью", true, "Камера"); B(c, "capture_mouse", "Захватывать мышь", true, "Камера").tip = "Курсор скрыт и не упирается в край окна; Esc — отпустить";
    F(c, "mouse_sensitivity", "Чувствительность", .15f, .001f, 10, .001f, "Камера").hint = "°/пикс.";
    deg(F(c, "pitch_min", "Наклон вниз до", -PI * .47f, -PI / 2, 0, .001f, "Камера")); deg(F(c, "pitch_max", "Наклон вверх до", PI * .47f, 0, PI / 2, .001f, "Камера"));
    B(c, "invert_y", "Инвертировать Y", false, "Камера");
    P(c, "action_left", "Влево", PT::String, Var::Str("move_left"), "Действия ввода"); P(c, "action_right", "Вправо", PT::String, Var::Str("move_right"), "Действия ввода");
    P(c, "action_forward", "Вперёд", PT::String, Var::Str("move_forward"), "Действия ввода"); P(c, "action_back", "Назад", PT::String, Var::Str("move_back"), "Действия ввода");
    P(c, "action_jump", "Прыжок", PT::String, Var::Str("jump"), "Действия ввода"); P(c, "action_sprint", "Бег", PT::String, Var::Str("sprint"), "Действия ввода");
    c.signals = {"jumped", "landed"}; }
  { auto& c = def("VehicleController", "Node", "VehicleController", "Управление машиной: положите в VehicleBody3D — W/S газ и задний ход, A/D руль, пробел — тормоз. Плавный руль, ограничение скорости.", false);
    B(c, "active", "Включено", true);
    { auto& p = F(c, "max_engine_force", "Тяга мотора", 6000, 0, 1e7f, 1); p.hint = "Н"; p.tip = "Машина 1200 кг: 4000–8000 Н"; }
    { auto& p = F(c, "max_brake", "Сила тормоза", 9000, 0, 1e7f, 1); p.hint = "Н"; }
    deg(F(c, "max_steering", "Наибольший угол руля", .55f, 0, PI / 2, .001f));
    deg(F(c, "steering_speed", "Скорость руля", 2.5f, .01f, 100, .01f)).hint = "/с";
    { auto& p = F(c, "max_speed", "Наибольшая скорость", 50, 0, 10000, .1f); p.hint = "м/с"; p.tip = "50 м/с = 180 км/ч. 0 — без предела"; }
    F(c, "reverse_ratio", "Задний ход (доля тяги)", .5f, 0, 1, .01f);
    P(c, "action_left", "Влево", PT::String, Var::Str("move_left"), "Действия ввода"); P(c, "action_right", "Вправо", PT::String, Var::Str("move_right"), "Действия ввода");
    P(c, "action_forward", "Газ", PT::String, Var::Str("move_forward"), "Действия ввода"); P(c, "action_back", "Назад", PT::String, Var::Str("move_back"), "Действия ввода");
    P(c, "action_brake", "Тормоз", PT::String, Var::Str("jump"), "Действия ввода"); }
  { auto& c = def("Health", "Node", "Health", "Здоровье: у родителя появляются очки жизни. Урон — от «Зоны урона», взрывной волны или из скрипта (damage). Сигналы damaged, healed, died.", false);
    F(c, "max_health", "Наибольшее", 100, .001f, 1e9f, .1f); F(c, "health", "Сейчас", 100, 0, 1e9f, .1f);
    F(c, "regeneration", "Восстановление", 0, -1e6f, 1e6f, .01f).hint = "в секунду";
    { auto& p = F(c, "invulnerability", "Неуязвимость после удара", .3f, 0, 60, .01f); p.hint = "с"; }
    E(c, "on_death", "При смерти", "Удалить родителя,Скрыть родителя,Вернуть на старт (полное здоровье),Ничего (только сигнал)", 0);
    B(c, "invulnerable", "Бессмертный", false);
    c.signals = {"damaged(amount)", "healed(amount)", "died"}; }
  { auto& c = def("DamageZone", "Node", "DamageZone", "Зона урона: положите в Area3D — лава, шипы, огонь, яд. Наносит урон объектам со «Здоровьем», попавшим в зону.", false);
    B(c, "active", "Включено", true); F(c, "damage", "Урон", 10, -1e9f, 1e9f, .1f).tip = "Минус — лечит (аптечка, источник)";
    E(c, "mode", "Как", "Раз при входе,Каждую секунду,Непрерывно (урон в секунду)", 1);
    P(c, "filter_group", "Только группа", PT::String, Var::Str("")).tip = "Пусто — все; иначе — только объекты этой группы (например, игрок)";
    V3(c, "knockback", "Отбросить", {0, 0, 0}).tip = "Скорость отброса (м/с) в осях зоны: например, 0, 6, 0 — подкинуть"; }
  { auto& c = def("Pickup", "Node", "Pickup", "Подбираемое: положите в Area3D — монета, аптечка, ключ, патроны. Когда тело из группы входит в зону — сигнал picked, счёт растёт, предмет исчезает.", false);
    P(c, "filter_group", "Кто подбирает (группа)", PT::String, Var::Str("игрок")).tip = "Пусто — любое тело";
    P(c, "variable", "Переменная игры", PT::String, Var::Str("монеты")).tip = "К ней прибавляется «Значение»: game_get(\"монеты\") в Lua; в надписи — {монеты}";
    F(c, "value", "Значение", 1, -1e9f, 1e9f, .01f); F(c, "heal", "Лечит", 0, -1e9f, 1e9f, .1f).tip = "Сколько здоровья добавить подобравшему (если у него есть «Здоровье»)";
    E(c, "after", "Потом", "Удалить предмет,Скрыть на время,Оставить", 0); { auto& p = F(c, "respawn_time", "Вернуть через", 10, 0, 1e6f, .01f); p.hint = "с"; p.visible = [](const Node& n) { return n.i("after") == 1; }; }
    FILEP(c, "sound", "Звук", "*.wav,*.mp3,*.flac");
    c.signals = {"picked(body)"}; }
  { auto& c = def("Teleporter", "Node", "Teleporter", "Телепорт: положите в Area3D — вошедшее тело переносится к цели (метка, объект). Порталы, двери между комнатами, возврат на старт.", false);
    P(c, "target", "Куда", PT::String, Var::Str("")).tip = kTargetTip;
    P(c, "filter_group", "Только группа", PT::String, Var::Str("")).tip = "Пусто — все тела";
    B(c, "keep_velocity", "Сохранять скорость", false); B(c, "use_target_rotation", "Повернуть как цель", true);
    c.signals = {"teleported(body)"}; }
  { auto& c = def("JumpPad", "Node", "JumpPad", "Батут-ускоритель: положите в Area3D — вошедшее тело получает скорость (прыжок вверх, катапульта, ускоритель по дороге).", false);
    V3(c, "velocity", "Скорость", {0, 14, 0}).hint = "м/с"; B(c, "local", "В осях зоны", true); B(c, "add", "Добавить к скорости", false).tip = "Иначе — заменить скорость";
    P(c, "filter_group", "Только группа", PT::String, Var::Str("")); c.signals = {"launched(body)"}; }
  { auto& c = def("SceneChanger", "Node", "SceneChanger", "Переход на сцену: положите в Area3D — когда тело из группы входит в зону, открывается другая сцена (следующий уровень, выход, меню). Из скрипта: trigger().", false);
    FILEP(c, "scene", "Сцена", "*.tscn"); P(c, "filter_group", "Только группа", PT::String, Var::Str("игрок"));
    { auto& p = F(c, "delay", "Задержка", 0, 0, 1e6f, .01f); p.hint = "с"; } }
  // 1.2: анимация по ключам и новые кирпичики без кода
  { auto& c = def("AnimationPlayer", "Node", "AnimationPlayer", "Проигрыватель анимаций, как в Godot: дорожки ключевых кадров для любых свойств объектов (положение, поворот, цвет, видимость, яркость…). Анимации создаются на панели «Анимация» внизу; из Lua — play(\"имя\").", false);
    P(c, "autoplay", "Автозапуск", PT::String, Var::Str("")).tip = "Имя анимации, которая начнётся сама при запуске игры (пусто — ничего)";
    F(c, "speed_scale", "Скорость", 1, -100, 100, .01f).tip = "1 — обычно, 2 — вдвое быстрее, −1 — задом наперёд";
    P(c, "root_node", "Корень путей", PT::String, Var::Str("..")).tip = "От какого объекта считаются пути дорожек: «..» — от родителя проигрывателя (как в Godot)";
    { auto& p = P(c, "animations", "Анимации", PT::Multiline, Var::Str("")); p.visible = [](const Node&) { return false; }; }   // правится на панели «Анимация»
    { auto& p = P(c, "current_animation", "Текущая", PT::String, Var::Str("")); p.visible = [](const Node&) { return false; }; }
    c.signals = {"animation_started(anim_name)", "animation_finished(anim_name)"}; }
  { auto& c = def("TriggerAction", "Node", "TriggerAction", "Действие при входе: положите в Area3D — когда тело из группы входит, с целью что-то происходит: анимация, показать/скрыть, запустить движение, удалить, звук. Двери, ловушки, лифты, катсцены — без кода.", false);
    P(c, "filter_group", "Кто включает (группа)", PT::String, Var::Str("игрок")).tip = "Пусто — любое тело";
    P(c, "target", "Цель", PT::String, Var::Str("")).tip = kTargetTip;
    E(c, "action", "Что сделать", "Проиграть анимацию,Показать,Скрыть,Показать или скрыть,Запустить движение,Удалить цель,Только сигнал", 0);
    { auto& p = P(c, "animation", "Анимация", PT::String, Var::Str("")); p.tip = "Имя анимации в AnimationPlayer цели"; p.visible = [](const Node& n) { return n.i("action") == 0; }; }
    { auto& p = B(c, "reverse_on_exit", "При выходе — обратно", false); p.tip = "Анимация или движение идут назад, когда тело вышло (дверь закрывается сама)"; p.visible = [](const Node& n) { return n.i("action") == 0 || n.i("action") == 4; }; }
    B(c, "once", "Только один раз", false);
    { auto& p = F(c, "delay", "Задержка", 0, 0, 1e6f, .01f); p.hint = "с"; }
    FILEP(c, "sound", "Звук", "*.wav,*.mp3,*.flac");
    c.signals = {"triggered(body)", "exited(body)"}; }
  { auto& c = def("Checkpoint", "Node", "Checkpoint", "Контрольная точка: положите в Area3D — когда игрок входит, здесь будет место возрождения (узел «Возрождение» вернёт его сюда).", false);
    P(c, "filter_group", "Кто сохраняется (группа)", PT::String, Var::Str("игрок"));
    V3(c, "offset", "Сдвиг точки", {0, 1, 0}).tip = "Где появится игрок относительно зоны (м)";
    c.signals = {"reached(body)"}; }
  { auto& c = def("Respawn", "Node", "Respawn", "Возрождение: положите внутрь игрока — если он упал ниже высоты или умер (Здоровье = 0), он появляется на последней контрольной точке или на старте.", false);
    F(c, "fall_height", "Упал ниже", -20, -1e6f, 1e6f, .1f).hint = "м";
    B(c, "on_death", "После смерти", true).tip = "Если внутри объекта есть «Здоровье», после died — вернуть и вылечить";
    { auto& p = F(c, "delay", "Задержка", .5f, 0, 1e6f, .01f); p.hint = "с"; }
    c.signals = {"respawned"}; }
  { auto& c = def("CameraShake", "Node", "CameraShake", "Тряска камеры: положите в Camera3D — камера трясётся от взрывов (Взрывная волна рядом) и по команде shake(сила) из скрипта.", false);
    F(c, "strength", "Сила", .35f, 0, 100, .01f).tip = "Наибольший сдвиг (м) при силе 1";
    F(c, "decay", "Затухание", 1.6f, .01f, 100, .01f).tip = "Как быстро тряска стихает (в секунду)";
    F(c, "frequency", "Частота", 18, .1f, 200, .1f).hint = "Гц";
    B(c, "on_explosions", "От взрывов", true).tip = "Сама трясётся, когда рядом срабатывает «Взрывная волна»"; }
  // 1.4: живая анимация — движения на лету, без ключей
  { auto& c = def("LiveAnimation3D", "Node", "AnimationPlayer", "Живая анимация: положите внутрь объекта — он оживает сам, без ключевых кадров: парит, дышит, прыгает, качается, дрожит или пружинит как желе от собственного движения. Считается на лету и накладывается только на картинку — физику и скрипты не сбивает.", false);
    B(c, "active", "Включено", true);
    E(c, "style", "Движение", "Парение,Дыхание,Прыжки,Покачивание,Дрожь,Желе (от движения),Инерция (от движения),Своё (по осям)", 0);
    F(c, "amount", "Сила", 1, 0, 100, .01f).tip = "Во сколько раз сильнее обычного";
    { auto& p = F(c, "speed", "Темп", 1, 0, 100, .01f); p.tip = "Повторов в секунду"; p.visible = [](const Node& n) { int s = n.i("style"); return s != 5 && s != 6; }; }
    { auto& p = F(c, "phase", "Фаза", 0, -1000, 1000, .01f); p.visible = [](const Node& n) { int s = n.i("style"); return s != 5 && s != 6; }; }
    B(c, "random_phase", "Каждый по-своему", true).tip = "Одинаковые объекты двигаются не в такт";
    B(c, "keep_bottom", "Низ на месте", true).tip = "Растяжение не топит объект в полу";
    F(c, "stiffness", "Жёсткость пружины", 120, 1, 5000, 1).tip = "Больше — быстрее догоняет объект и чаще колеблется (желе, инерция, толчок kick)";
    F(c, "damping", "Затухание пружины", 9, 0, 200, .1f).tip = "Меньше — дольше колеблется";
    B(c, "preview", "Показывать в редакторе", true);
    { auto& p = V3(c, "position_amplitude", "Размах сдвига", {0, .25f, 0}); p.hint = "м"; p.visible = [](const Node& n) { return n.i("style") == 7; }; }
    { auto& p = V3(c, "rotation_amplitude", "Размах поворота", {0, 0, 0}); p.degrees = true; p.step = .1f; p.visible = [](const Node& n) { return n.i("style") == 7; }; }
    { auto& p = V3(c, "scale_amplitude", "Размах масштаба", {0, 0, 0}); p.visible = [](const Node& n) { return n.i("style") == 7; }; } }
  { auto& c = def("VarLabel", "Label", "VarLabel", "Надпись-счётчик: показывает переменную игры (монеты, очки, жизни) и сама обновляется. Переменную меняют «Подбираемое» и game_add() в Lua.", false);
    P(c, "variable", "Переменная игры", PT::String, Var::Str("монеты"));
    P(c, "format", "Текст", PT::String, Var::Str("Монеты: {}")).tip = "{} заменяется значением";
    I(c, "decimals", "Знаков после запятой", 0, 0, 6);
    B(c, "pop", "Подпрыгивает при изменении", true); }
  // понятные названия для редактора (в скриптах по-прежнему имена классов: is_class("RigidBody3D"), new("Label")…)
  static const char* kTitles[][2] = {
    {"Node", "Объект"}, {"Node3D", "3D-объект"}, {"MeshInstance3D", "Модель"}, {"Camera3D", "Камера"}, {"Light3D", "Свет"},
    {"DirectionalLight3D", "Солнечный свет"}, {"OmniLight3D", "Точечный свет"}, {"SpotLight3D", "Прожектор"}, {"WorldEnvironment", "Окружение"},
    {"Marker3D", "Метка"}, {"Timer", "Таймер"}, {"CollisionObject3D", "Физический объект"}, {"StaticBody3D", "Статичное тело"},
    {"CharacterBody3D", "Персонаж"}, {"RigidBody3D", "Физическое тело"}, {"Area3D", "Триггер-зона"}, {"CollisionShape3D", "Коллайдер"},
    {"Control", "Интерфейс"}, {"Label", "Надпись"}, {"Button", "Кнопка"}, {"ColorRect", "Цветная плашка"}, {"ProgressBar", "Полоса прогресса"},
    {"TextureRect", "Картинка"}, {"AudioStreamPlayer", "Звук"}, {"AudioStreamPlayer3D", "3D-звук"}, {"CPUParticles3D", "Частицы (процессор)"}, {"GPUParticles3D", "Частицы"}, {"Fluid3D", "Жидкость / газ"}, {"RayCast3D", "Луч"},
    {"Humanoid3D", "Человек"}, {"Grass3D", "Трава"}, {"Tree3D", "Дерево / лес"}, {"Terrain3D", "Ландшафт"},
    {"AnimatableBody3D", "Движущееся тело"}, {"ConstantForce3D", "Постоянная сила"}, {"Label3D", "Текст 3D"}, {"Sprite3D", "Картинка 3D"},
    {"Rotator3D", "Вращение"}, {"Oscillator3D", "Качание"}, {"OverTime", "Меняется со временем"}, {"Path3D", "Путь"}, {"PathFollow3D", "Движение по пути"}, {"Follow3D", "Следование"},
    {"LookAt3D", "Поворот к цели"}, {"SpringArm3D", "Штанга камеры"}, {"RemoteTransform3D", "Копировать положение"}, {"Lifetime", "Время жизни"},
    {"Spawner3D", "Спавнер"}, {"Array3D", "Повтор (массив)"}, {"Scatter3D", "Разброс"}, {"LightFlicker3D", "Мерцание"},
    {"VisibleOnScreenNotifier3D", "Датчик видимости"}, {"ActionListener", "Реакция на клавишу"},
    {"Panel", "Панель"}, {"CheckBox", "Флажок"}, {"Slider", "Ползунок"}, {"LineEdit", "Поле ввода"}, {"OptionButton", "Выбор из списка"},
    {"TextureButton", "Кнопка-картинка"}, {"NinePatchRect", "Растягиваемая рамка"}, {"RadialProgress", "Круговой индикатор"}, {"Separator", "Разделитель"},
    {"VBoxContainer", "Столбец"}, {"HBoxContainer", "Строка"}, {"GridContainer", "Сетка"}, {"CenterContainer", "По центру"}, {"MarginContainer", "Отступы"},
    {"Joint3D", "Сустав"}, {"PinJoint3D", "Шарнир-точка"}, {"HingeJoint3D", "Петля (ось)"}, {"SliderJoint3D", "Ползун"}, {"ConeTwistJoint3D", "Конусный шарнир"},
    {"FixedJoint3D", "Сварка"}, {"SpringJoint3D", "Пружина / верёвка"}, {"Generic6DOFJoint3D", "Сустав 6 степеней"}, {"VehicleBody3D", "Машина"}, {"VehicleWheel3D", "Колесо"},
    {"RadialImpulse3D", "Взрывная волна"}, {"CharacterController3D", "Управление персонажем"}, {"VehicleController", "Управление машиной"}, {"Health", "Здоровье"},
    {"DamageZone", "Зона урона"}, {"Pickup", "Подбираемое"}, {"Teleporter", "Телепорт"}, {"JumpPad", "Батут-ускоритель"}, {"SceneChanger", "Переход на сцену"},
    {"AnimationPlayer", "Анимация"}, {"TriggerAction", "Действие при входе"}, {"Checkpoint", "Контрольная точка"}, {"Respawn", "Возрождение"}, {"CameraShake", "Тряска камеры"}, {"LiveAnimation3D", "Живая анимация"}, {"VarLabel", "Надпись-счётчик"}, {"AutoCharacter3D", "Авто-персонаж"}};
  for (const char* t : {"Rotator3D", "Oscillator3D", "PathFollow3D", "LightFlicker3D", "AnimationPlayer", "AutoCharacter3D", "CPUParticles3D", "OverTime"}) if (auto it = s_by.find(t); it != s_by.end())
    E(*it->second, "offscreen", "Когда не видно", "Решит движок,Обновлять всегда,Считать и с физическим телом", 0, "Ленивый мир").tip =
      "Что не видит камера, то не обновляется каждый кадр: состояние вычисляется сразу, когда объект снова попадает в кадр.\n«Обновлять всегда» — если на него незаметно для движка полагаются другие объекты.\n«С физическим телом» — разрешить это и объектам с телом: пока их не видно, они ни с чем не сталкиваются";
  for (auto& c : s_classes) { c->title = c->name; for (auto& t : kTitles) if (c->name == t[0]) c->title = t[1]; }
  for (auto& c : s_classes) ::buildFlat(c.get());
}
const ClassDef* get(std::string_view n) { init(); auto it = s_by.find(n); return it == s_by.end() ? nullptr : it->second; }
bool isA(std::string_view cls, std::string_view base) { const ClassDef* c = get(cls); return c && c->isA(base); }
std::vector<const ClassDef*> all() { init(); std::vector<const ClassDef*> r; for (auto& c : s_classes) r.push_back(c.get()); return r; }
std::vector<const PropDef*> props(const std::string& cls) {
  std::vector<const PropDef*> r; for (const ClassDef* c = get(cls); c; c = c->parent.empty() ? nullptr : get(c->parent)) for (auto& p : c->props) r.push_back(&p); return r;
}
const PropDef* prop(std::string_view cls, std::string_view name) { const ClassDef* c = get(cls); return c ? c->findProp(name) : nullptr; }
std::vector<std::string> signals(const std::string& cls) { std::vector<std::string> r; for (const ClassDef* c = get(cls); c; c = c->parent.empty() ? nullptr : get(c->parent)) for (auto& s : c->signals) r.push_back(s); return r; }
// пункт подсказки: «Название» или «Название=ИмяДляСкриптов» (скрипты принимают оба написания)
std::vector<std::string> enumItems(const PropDef& p) { std::vector<std::string> r; std::stringstream ss(p.hint); std::string t; while (std::getline(ss, t, ',')) r.push_back(t.substr(0, t.find('='))); return r; }
std::vector<std::string> enumAliases(const PropDef& p) { std::vector<std::string> r; std::stringstream ss(p.hint); std::string t;
  while (std::getline(ss, t, ',')) { size_t e = t.find('='); r.push_back(e == std::string::npos ? std::string() : t.substr(e + 1)); } return r; }
}

static void buildFlat(const ClassDef* cd) {
  if (cd->flat) return;
  for (const ClassDef* c = cd; c; c = c->parent.empty() ? nullptr : classdb::get(c->parent)) {
    cd->chain.push_back(c); for (auto& p : c->props) cd->flatProps.emplace(std::string_view(p.name), &p);   // производный класс — первым (его свойство важнее)
  }
  cd->flat = true;
}
const PropDef* ClassDef::findProp(std::string_view k) const { buildFlat(this); auto it = flatProps.find(k); return it == flatProps.end() ? nullptr : it->second; }
bool ClassDef::isA(std::string_view base) const { buildFlat(this); for (const ClassDef* c : chain) if (c->name == base) return true; return false; }

// ---------------- объекты ----------------
static std::atomic<uint64_t> s_nextId{1};
uint64_t newNodeId() { return s_nextId++; }
static const Var s_nil;
// тип меняется только при создании узла и через смену типа (там touch() меняет kindVer), поэтому строки сравниваются один раз
const ClassDef* Node::cls() const {
  if (cdef && cdefT == kindVer) return cdef;
  if (!cdef || cdefType != type) { cdef = classdb::get(type); cdefType = type; }
  cdefT = kindVer; return cdef;
}
bool Node::is(std::string_view c) const { const ClassDef* d = cls(); return d && d->isA(c); }
const Var& Node::get(std::string_view k) const {
  auto it = p.find(k); if (it != p.end()) return it->second;
  if (const ClassDef* cd = cls()) if (const PropDef* d = cd->findProp(k)) return d->def;
  return s_nil;
}
void Node::set(const std::string& k, const Var& v) {
  if (dozing) disturbed(this);
  mark(); if (k == "position" || k == "rotation" || k == "scale") moving(), tver++; else ver++;
  const ClassDef* cd = cls(); const PropDef* d = cd ? cd->findProp(k) : nullptr;
  if (!d) { p[k] = v; return; }
  Var x = v;   // приведение к типу свойства
  switch (d->type) {
    case PT::Bool: x = Var::Bool(v.truthy()); break;
    case PT::Int: case PT::Enum: x = Var::Int((int64_t)std::llround(v.num())); if (d->type == PT::Int) x.i = (int64_t)clampf((float)x.i, d->mn, d->mx); break;
    case PT::Float: x = Var::Float(v.num()); break;
    case PT::Vec2: if (v.t != Var::VEC2) x = Var::Vec2(v.v.x, v.v.y); break;
    case PT::Vec3: if (v.t != Var::VEC3) { x = Var::Vec3(v.v3()); } break;
    case PT::Color: if (v.t != Var::COLOR) { x = Var::Color({v.v.x, v.v.y, v.v.z, v.t == Var::VEC3 ? 1.f : v.v.w}); } break;
    default: if (v.t != Var::STRING) x = Var::Str(v.t == Var::NIL ? "" : v.text()); break;
  }
  p[k] = x;
}
void Node::put(std::string_view k, vec3 v) {
  auto it = p.find(k); if (it == p.end() || it->second.t != Var::VEC3) { set(std::string(k), Var::Vec3(v)); return; }
  if (dozing) disturbed(this);
  const bool pose = k == "position" || k == "rotation" || k == "scale"; if (pose) moving();
  it->second.v = vec4(v, 0); mark(); if (pose) tver++; else ver++;
}
void Node::putPose(const mat4& L) {
  vec3 r; float m = L(1, 2); if (std::fabs(m) < .99999f) r = {std::asin(-m), std::atan2(L(0, 2), L(2, 2)), std::atan2(L(1, 0), L(1, 1))}; else r = {m < 0 ? PI * .5f : -PI * .5f, std::atan2(-L(2, 0), L(0, 0)), 0};
  put("position", L.pos()); put("rotation", r); const vec3 s = v3("scale"); lcM = L; for (int c = 0; c < 3; c++) for (int k = 0; k < 3; k++) lcM.m[c * 4 + k] *= s[c];   // матрица — сразу, точнее и без синусов
  lcR = r; lcS = s; lcRS = lcSp = true; lcT = tver;
}
std::atomic<uint64_t> Node::sver{1}; uint64_t Node::tick = 1; std::vector<Node::Moved>* Node::moves = nullptr; uint32_t Node::moveSeq = 0; void (*Node::disturbed)(Node*) = [](Node*) {};
mat4 eulerTRS(vec3 pos, vec3 r, vec3 s) { return translate(pos) * rotY(r.y) * rotX(r.x) * rotZ(r.z) * scale(s); }
void decompose(const mat4& m, vec3& pos, vec3& rot, vec3& scl) {
  pos = m.pos(); vec3 c0 = m.col(0), c1 = m.col(1), c2 = m.col(2);
  scl = {length(c0), length(c1), length(c2)};
  if (dot(cross(c0, c1), c2) < 0) scl.x = -scl.x;
  vec3 r0 = c0 / (scl.x != 0 ? scl.x : 1), r1 = c1 / (scl.y != 0 ? scl.y : 1), r2 = c2 / (scl.z != 0 ? scl.z : 1);
  auto R = [&](int row, int col) { const vec3& cc = col == 0 ? r0 : col == 1 ? r1 : r2; return cc[row]; };
  float m12 = R(1, 2);
  if (std::fabs(m12) < .99999f) { rot.x = std::asin(clampf(-m12, -1, 1)); rot.y = std::atan2(R(0, 2), R(2, 2)); rot.z = std::atan2(R(1, 0), R(1, 1)); }
  else { rot.x = m12 < 0 ? PI * .5f : -PI * .5f; rot.y = std::atan2(-R(2, 0), R(0, 0)); rot.z = 0; }
}
bool Node::spatial() const { const ClassDef* d = cls(); if (d != spCls) { spCls = d; spV = d && d->isA("Node3D"); } return spV; }
mat4 Node::local() const {
  bool sp = spatial();
  if (lcT != tver || lcSp != sp) {
    if (!sp) lcM = mat4();
    else {
      vec3 p = v3("position"), r = v3("rotation"), s = v3("scale");
      // eulerTRS = translate(p)·R·S: столбец сдвига — ровно p, остальное от p не зависит (те же биты, что и полный пересчёт)
      if (lcRS && lcSp && r.x == lcR.x && r.y == lcR.y && r.z == lcR.z && s.x == lcS.x && s.y == lcS.y && s.z == lcS.z) { lcM.m[12] = p.x; lcM.m[13] = p.y; lcM.m[14] = p.z; }
      else { lcM = eulerTRS(p, r, s); lcR = r; lcS = s; lcRS = true; }
    }
    lcT = tver; lcSp = sp;
  }
  return lcM;
}
static inline uint64_t mixSig(uint64_t h, uint64_t v) { v *= 0x9e3779b97f4a7c15ull; v ^= v >> 29; h ^= v; h *= 0xbf58476d1ce4e5b9ull; return h ^ (h >> 31); }
// подпись = своя версия положения + подпись родителя (Node3D) и его serial: меняется, если сдвинут кто-то из предков или сменился родитель
const mat4& Node::globalRef() const {
  static const mat4 I;
  if (!spatial()) return I;
  const Node* P = parent && parent->spatial() ? parent : nullptr;
  uint64_t s = 0x6a09e667f3bcc909ull;
  if (P) { P->globalRef(); s = mixSig(mixSig(s, P->gcSig), P->serial); }
  s = mixSig(s, (uint64_t)tver << 1 | 1) | 1;   // 0 — «ещё не считали»
  if (s != gcSig) { gcM = P ? P->gcM * local() : local(); gcSig = s; }
  return gcM;
}
mat4 Node::global() const { return globalRef(); }
void Node::setLocal(const mat4& m) { vec3 a, b, c; decompose(m, a, b, c); set("position", Var::Vec3(a)); set("rotation", Var::Vec3(b)); set("scale", Var::Vec3(c)); }
void Node::setGlobal(const mat4& g) { mat4 pg = parent && parent->spatial() ? parent->global() : mat4(); setLocal(inverse(pg) * g); }
void Node::setGlobalPos(vec3 p) {
  vec3 lp = p;
  if (parent && parent->spatial()) {
    const mat4& G = parent->globalRef(); static const mat4 I;
    if (std::memcmp(G.m, I.m, sizeof I.m) != 0) {   // родитель не в начале координат: lp = G⁻¹·p (аффинная — достаточно обратной 3×3)
      vec3 a = G.col(0), b = G.col(1), c = G.col(2), d = p - G.pos();
      vec3 bc = cross(b, c), ca = cross(c, a), ab = cross(a, b); float det = dot(a, bc);
      if (std::fabs(det) > 1e-20f) lp = vec3(dot(d, bc), dot(d, ca), dot(d, ab)) / det;
      else { mat4 L = inverse(G); lp = xformPoint(L, p); }
    }
  }
  set("position", Var::Vec3(lp));
}
Node* Node::add(std::unique_ptr<Node> n, int at) {
  sver++; mark(); n->mark(); Node* r = n.get(); r->parent = this; std::string nm = r->name; uniqueName(nm); r->name = nm;
  if (at < 0 || at > (int)children.size()) children.push_back(std::move(n)); else children.insert(children.begin() + at, std::move(n));
  return r;
}
std::unique_ptr<Node> Node::detach() {
  if (!parent) return nullptr; sver++; parent->mark();
  auto& ch = parent->children; for (size_t i = 0; i < ch.size(); i++) if (ch[i].get() == this) { auto u = std::move(ch[i]); ch.erase(ch.begin() + i); u->parent = nullptr; return u; }
  return nullptr;
}
int Node::index() const { if (!parent) return 0; for (size_t i = 0; i < parent->children.size(); i++) if (parent->children[i].get() == this) return (int)i; return -1; }
Node* Node::root() { Node* r = this; while (r->parent) r = r->parent; return r; }
void Node::uniqueName(std::string& nm) const {
  if (nm.empty()) nm = "Node";
  bool clash = false; for (auto& c : children) if (c->name == nm) { clash = true; break; }
  if (!clash) return;
  std::string base = nm; while (!base.empty() && isdigit((unsigned char)base.back())) base.pop_back();
  if (base.empty()) base = "Node";
  // занятые имена с той же основой — одним проходом. Раньше каждый номер сверялся со всеми детьми:
  // n одноимённых детей (пули, враги через add_child) стоили O(n³) — 2000 узлов добавлялись секундами.
  std::unordered_set<std::string_view> taken;
  for (auto& c : children) if (c->name.size() > base.size() && c->name.compare(0, base.size(), base) == 0) taken.insert(c->name);
  int k = 2; std::string cand = base + std::to_string(k);
  while (taken.count(cand)) cand = base + std::to_string(++k);
  nm = cand;
}
Node* Node::find(const std::string& path) {
  if (path.empty() || path == ".") return this;
  Node* cur = this; std::string p = path;
  if (p[0] == '/') { cur = root(); p = p.substr(1); if (p.rfind("root/", 0) == 0) { p = p.substr(5); size_t s = p.find('/'); std::string first = s == std::string::npos ? p : p.substr(0, s); if (first == cur->name) p = s == std::string::npos ? "" : p.substr(s + 1); } }
  std::stringstream ss(p); std::string part;
  while (std::getline(ss, part, '/')) {
    if (part.empty() || part == ".") continue;
    if (part == "..") { cur = cur->parent; if (!cur) return nullptr; continue; }
    Node* nx = nullptr; for (auto& c : cur->children) if (c->name == part && !c->freed) { nx = c.get(); break; }
    if (!nx) return nullptr; cur = nx;
  }
  return cur;
}
Node* Node::findChild(const std::string& nm, bool rec) {
  for (auto& c : children) { if (c->name == nm && !c->freed) return c.get(); if (rec) if (Node* r = c->findChild(nm, true)) return r; }
  return nullptr;
}
std::string Node::path() const { if (!parent) return "."; std::string r = name; for (const Node* q = parent; q && q->parent; q = q->parent) r = q->name + "/" + r; return r; }
std::string Node::pathTo(const Node* t) const {
  std::vector<const Node*> a, b; for (const Node* q = this; q; q = q->parent) a.push_back(q); for (const Node* q = t; q; q = q->parent) b.push_back(q);
  while (!a.empty() && !b.empty() && a.back() == b.back()) { a.pop_back(); b.pop_back(); }
  std::string r; for (size_t i = 0; i < a.size(); i++) r += r.empty() ? ".." : "/..";
  for (size_t i = b.size(); i-- > 0;) r += (r.empty() ? "" : "/") + b[i]->name;
  return r.empty() ? "." : r;
}
void Node::walk(const std::function<void(Node*)>& f) { f(this); for (size_t i = 0; i < children.size(); i++) children[i]->walk(f); }

std::unique_ptr<Node> makeNode(const std::string& type, const std::string& name) {
  auto n = std::make_unique<Node>(); n->id = newNodeId(); n->type = classdb::get(type) ? type : "Node"; n->name = name.empty() ? n->type : name;
  if (n->type == "Terrain3D") {   // номер данных рельефа — сразу (не повторяется между сессиями: сцены с разными ландшафтами не делят данные)
    static uint64_t k = 0; uint64_t h = (uint64_t)std::chrono::high_resolution_clock::now().time_since_epoch().count() * 0x9E3779B97F4A7C15ull ^ (++k * 0xC2B2AE3D27D4EB4Full) ^ (uint64_t)(uintptr_t)n.get();
    h ^= h >> 31; h *= 0xBF58476D1CE4E5B9ull; h ^= h >> 29; char b[24]; snprintf(b, sizeof b, "%016llx", (unsigned long long)h); n->p["data_id"] = Var::Str(b); }
  return n;
}
std::unique_ptr<Node> cloneNode(const Node* s, bool keepIds) {
  auto n = std::make_unique<Node>(); n->id = keepIds ? s->id : newNodeId(); n->name = s->name; n->type = s->type; n->p = s->p; n->script = s->script; n->scriptVars = s->scriptVars;
  n->groups = s->groups; n->conns = s->conns; n->instance = s->instance; n->fromInstance = s->fromInstance; n->editorExpanded = s->editorExpanded; n->editorLocked = s->editorLocked;
  for (auto& c : s->children) { auto cc = cloneNode(c.get(), keepIds); cc->parent = n.get(); n->children.push_back(std::move(cc)); }
  return n;
}

// ---------------- проект ----------------
namespace project {
std::string dir;
std::string abs(const std::string& r) { if (r.rfind("res://", 0) == 0) return fs::join(dir, r.substr(6)); return r; }
std::string res(const std::string& a) { std::string d = fs::normalize(dir), x = fs::normalize(a); if (!d.empty() && x.rfind(d, 0) == 0) { std::string t = x.substr(d.size()); if (!t.empty() && t[0] == '/') t.erase(0, 1); return "res://" + t; } return x; }
}

// ---------------- сцена: текстовый формат ----------------
static void writeNode(std::string& o, const Node* n, const Node* root) {
  o += "[node name=" + Var::Str(n->name).text();
  if (n->instance.empty() || n == root) o += " type=" + Var::Str(n->type).text();
  if (n != root) o += " parent=" + Var::Str(n->parent == root ? "." : n->parent->path()).text();
  if (!n->instance.empty() && n != root) o += " instance=" + Var::Str(n->instance).text();
  o += "]\n";
  for (const PropDef* d : classdb::props(n->type)) { auto it = n->p.find(d->name); if (it != n->p.end() && it->second != d->def) o += d->name + " = " + it->second.text() + "\n"; }
  for (auto& kv : n->p) if (!classdb::prop(n->type, kv.first)) o += kv.first + " = " + kv.second.text() + "\n";
  if (!n->script.empty()) o += "script = " + Var::Str(n->script).text() + "\n";
  for (auto& kv : n->scriptVars) o += "script/" + kv.first + " = " + kv.second.text() + "\n";
  if (!n->groups.empty()) { o += "groups = ["; for (size_t i = 0; i < n->groups.size(); i++) o += (i ? ", " : "") + Var::Str(n->groups[i]).text(); o += "]\n"; }
  for (auto& c : n->conns) o += "connect = [" + Var::Str(c.signal).text() + ", " + Var::Str(c.to).text() + ", " + Var::Str(c.method).text() + "]\n";
  if (!n->editorExpanded) o += "editor/expanded = false\n";
  if (n->editorLocked) o += "editor/locked = true\n";
  o += "\n";
  if (!n->instance.empty() && n != root) return;   // дети экземпляра берутся из его сцены
  for (auto& c : n->children) if (!c->fromInstance) writeNode(o, c.get(), root);
}
std::string saveScene(const Node* root) { std::string o = "[quanta_scene format=1]\n\n"; if (root) writeNode(o, root, root); return o; }

static std::map<std::string, std::string> parseHeader(const std::string& h) {
  std::map<std::string, std::string> r; size_t i = h.find(' ');
  while (i != std::string::npos && i < h.size()) {
    while (i < h.size() && h[i] == ' ') i++; size_t eq = h.find('=', i); if (eq == std::string::npos) break;
    std::string k = h.substr(i, eq - i); i = eq + 1;
    if (i < h.size() && h[i] == '"') { r[k] = unquote(h, i); } else { size_t e = h.find_first_of(" ]", i); r[k] = h.substr(i, e - i); i = e; }
  }
  return r;
}
static std::vector<std::string> s_loading;   // защита от циклических экземпляров
std::unique_ptr<Node> loadSceneText(const std::string& text, std::string* err) {
  classdb::init();
  std::unique_ptr<Node> root; Node* cur = nullptr; std::stringstream ss(text); std::string line; int ln = 0;
  while (std::getline(ss, line)) {
    ln++; if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == ';') continue;
    if (line[0] == '[') {
      if (line.rfind("[node", 0) != 0) { cur = nullptr; continue; }
      auto h = parseHeader(line.substr(1, line.rfind(']') - 1));
      std::unique_ptr<Node> n;
      if (h.count("instance")) {
        std::string ip = h["instance"]; bool cyc = false; for (auto& x : s_loading) if (x == ip) cyc = true;
        if (!cyc) { s_loading.push_back(ip); n = loadSceneFile(project::abs(ip)); s_loading.pop_back(); }
        if (!n) { n = makeNode("Node3D"); if (err) *err += "строка " + std::to_string(ln) + ": не загружен экземпляр " + ip + "\n"; }
        n->instance = ip; n->walk([&](Node* q) { if (q != n.get()) q->fromInstance = true; });
      } else n = makeNode(h.count("type") ? h["type"] : "Node");
      n->name = h.count("name") ? h["name"] : n->type;
      if (!root) { root = std::move(n); cur = root.get(); continue; }
      std::string pp = h.count("parent") ? h["parent"] : ".";
      Node* par = root->find(pp); if (!par) { if (err) *err += "строка " + std::to_string(ln) + ": нет родителя " + pp + "\n"; par = root.get(); }
      cur = par->add(std::move(n));
      continue;
    }
    if (!cur) continue;
    size_t eq = line.find(" = "); if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq), v = line.substr(eq + 3);
    if (k == "script") { size_t i = 0; cur->script = v.size() && v[0] == '"' ? unquote(v, i) : v; }
    else if (k.rfind("script/", 0) == 0) cur->scriptVars[k.substr(7)] = Var::parse(v);
    else if (k == "groups") { cur->groups.clear(); size_t i = 0; while ((i = v.find('"', i)) != std::string::npos) { cur->groups.push_back(unquote(v, i)); } }
    else if (k == "connect") { std::vector<std::string> a; size_t i = 0; while ((i = v.find('"', i)) != std::string::npos) a.push_back(unquote(v, i));
      if (a.size() >= 3) { bool dup = false; for (auto& c : cur->conns) if (c.signal == a[0] && c.to == a[1] && c.method == a[2]) dup = true;   // экземпляр уже принёс их из своей сцены
        if (!dup) cur->conns.push_back({a[0], a[1], a[2]}); } }
    else if (k == "editor/expanded") cur->editorExpanded = v != "false";
    else if (k == "editor/locked") cur->editorLocked = v == "true";
    else cur->set(k, Var::parse(v));
  }
  if (!root && err) *err += "пустая сцена\n";
  return root;
}
std::unique_ptr<Node> loadSceneFile(const std::string& path, std::string* err) {
  std::string t; if (!fs::readText(path, t)) { if (err) *err = "не прочитан файл " + path; return nullptr; }
  return loadSceneText(t, err);
}
