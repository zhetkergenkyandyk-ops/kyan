// Размещение актёров: классы движка (фигуры, тела, свет, компоненты, интерфейс) и шаблоны нового уровня.
// Готовых ассетов (персонажей, растительности, пресетов эффектов и материалов) нет: только узлы движка
#include "ed.h"
#include <algorithm>
#include <cstring>

namespace ed {

// ---------------- сборка объектов ----------------
static std::unique_ptr<Node> mesh(const std::string& name, int kind, vec4 col, float rough = .6f) {
  auto m = makeNode("MeshInstance3D", name); m->set("mesh", Var::Int(kind)); m->set("albedo_color", Var::Color(col)); m->set("roughness", Var::Float(rough));
  if (kind == 3 || kind == 4) m->set("height", Var::Float(2));
  return m;
}
static std::unique_ptr<Node> shape(int kind, vec3 size, float r = .5f, float h = 2) {
  auto s = makeNode("CollisionShape3D", "Форма"); s->set("shape", Var::Int(kind)); s->set("size", Var::Vec3(size)); s->set("radius", Var::Float(r)); s->set("height", Var::Float(h)); return s;
}
static std::unique_ptr<Node> shapeBox(vec3 size) { return shape(0, size); }

static vec4 palette(int i) {
  static const vec4 c[] = {{.36f, .72f, .95f, 1}, {.95f, .55f, .3f, 1}, {.55f, .85f, .45f, 1}, {.85f, .45f, .8f, 1}, {.98f, .82f, .3f, 1}, {.45f, .5f, .95f, 1}, {.9f, .35f, .4f, 1}};
  return c[((unsigned)i) % 7];
}
static int s_colorIdx = 0;

// размеры новых элементов интерфейса (и в меню «Добавить объект»)
void controlDefaults(Node* n) {
  const std::string& t = n->type;
  auto sz = [&](float w, float h) { n->set("size", Var::Vec2(w, h)); };
  if (t == "Label") sz(240, 40); else if (t == "Button") sz(160, 44); else if (t == "ProgressBar") sz(220, 26); else if (t == "ColorRect") sz(120, 120);
  else if (t == "Panel") sz(320, 220); else if (t == "CheckBox") sz(220, 36); else if (t == "Slider") sz(240, 28); else if (t == "LineEdit") sz(280, 42);
  else if (t == "OptionButton") sz(220, 42); else if (t == "TextureButton") sz(64, 64); else if (t == "NinePatchRect") sz(300, 200); else if (t == "RadialProgress") sz(96, 96);
  else if (t == "Separator") sz(240, 12); else if (t == "TextureRect") sz(128, 128);
  else if (t == "VBoxContainer" || t == "HBoxContainer" || t == "GridContainer" || t == "CenterContainer" || t == "MarginContainer") sz(320, 240);
}

static std::unique_ptr<Node> ctl(const char* type, const char* name) { auto n = makeNode(type, name); controlDefaults(n.get()); return n; }

static std::unique_ptr<Node> buildRaw(const std::string& id) {
  vec4 col = palette(s_colorIdx);
  // ---- фигуры ----
  if (id == "empty") return makeNode("Node3D", "Объект");
  if (id == "node") return makeNode("Node", "Узел");
  if (id == "cube") { s_colorIdx++; return mesh("Куб", 1, col); }
  if (id == "sphere") { s_colorIdx++; return mesh("Сфера", 2, col, .35f); }
  if (id == "capsule") { s_colorIdx++; return mesh("Капсула", 3, col); }
  if (id == "cylinder") { s_colorIdx++; return mesh("Цилиндр", 4, col); }
  if (id == "cone") { s_colorIdx++; auto m = mesh("Конус", 4, col); m->set("top_radius", Var::Float(0)); return m; }
  if (id == "plane") { auto m = mesh("Плоскость", 5, {.62f, .66f, .7f, 1}, .9f); m->set("plane_size", Var::Vec2(10, 10)); return m; }
  if (id == "quad") { s_colorIdx++; auto m = mesh("Квадрат", 8, col); m->set("plane_size", Var::Vec2(1, 1)); m->set("cull_mode", Var::Int(1)); return m; }
  if (id == "torus") { s_colorIdx++; auto m = mesh("Тор", 7, col, .3f); m->set("inner_radius", Var::Float(.3f)); m->set("outer_radius", Var::Float(.6f)); return m; }
  if (id == "prism") { s_colorIdx++; return mesh("Призма", 6, col); }
  if (id == "ramp") { s_colorIdx++; auto m = mesh("Пандус", 6, col); m->set("left_to_right", Var::Float(0)); m->set("size", Var::Vec3({2, 1, 2})); return m; }
  if (id == "stairs") { auto m = mesh("Лестница", 11, {.72f, .7f, .67f, 1}, .8f); m->set("size", Var::Vec3({1.6f, 1.5f, 2.4f})); m->set("steps", Var::Int(8)); return m; }
  if (id == "tube") { s_colorIdx++; auto m = mesh("Труба", 12, col, .4f); m->set("inner_radius", Var::Float(.4f)); m->set("outer_radius", Var::Float(.5f)); m->set("height", Var::Float(2)); return m; }
  if (id == "arch") { auto m = mesh("Арка", 13, {.8f, .76f, .7f, 1}, .75f); m->set("size", Var::Vec3({3, 3.2f, .6f})); m->set("thickness", Var::Float(.5f)); return m; }
  if (id == "dome") { s_colorIdx++; auto m = mesh("Полусфера", 14, col, .4f); m->set("radius", Var::Float(1)); return m; }
  if (id == "model") { auto m = makeNode("MeshInstance3D", "Модель"); m->set("mesh", Var::Int(9)); return m; }
  if (id == "label3d") { auto l = makeNode("Label3D", "Текст 3D"); l->set("text", Var::Str("Привет!")); return l; }
  if (id == "sprite3d") return makeNode("Sprite3D", "Картинка 3D");
  // ---- физика ----
  if (id == "floor") {
    auto b = makeNode("StaticBody3D", "Пол");
    auto m = mesh("Сетка", 1, {.42f, .47f, .52f, 1}, .95f); m->set("size", Var::Vec3({30, .2f, 30})); m->set("position", Var::Vec3({0, -.1f, 0})); m->set("uv1_triplanar", Var::Bool(true));
    auto s = shapeBox({30, .2f, 30}); s->set("position", Var::Vec3({0, -.1f, 0}));
    b->add(std::move(m)); b->add(std::move(s)); return b; }
  if (id == "static_body") { auto b = makeNode("StaticBody3D", "Статичное тело"); s_colorIdx++; b->add(mesh("Сетка", 1, col)); b->add(shapeBox({1, 1, 1})); return b; }
  if (id == "rigid_body") { auto b = makeNode("RigidBody3D", "Физическое тело"); s_colorIdx++; b->add(mesh("Сетка", 1, col)); b->add(shapeBox({1, 1, 1})); return b; }
  if (id == "rigid_sphere") { auto b = makeNode("RigidBody3D", "Физический шар"); s_colorIdx++; auto m = mesh("Сетка", 2, col, .35f); b->add(std::move(m)); b->add(shape(1, {1, 1, 1}, .5f)); return b; }
  if (id == "character") {   // тело персонажа без скрипта: двигать — скриптом (velocity + move_and_slide) или «Следованием»
    auto p = makeNode("CharacterBody3D", "Персонаж"); s_colorIdx++;
    auto body = mesh("Тело", 3, col, .5f); body->set("radius", Var::Float(.4f)); body->set("height", Var::Float(1.8f));
    p->add(std::move(body)); p->add(shape(2, {1, 1, 1}, .4f, 1.8f)); return p; }
  if (id == "animatable") { auto b = makeNode("AnimatableBody3D", "Движущееся тело"); s_colorIdx++; b->add(mesh("Сетка", 1, col)); b->add(shapeBox({1, 1, 1})); return b; }
  if (id == "area") { auto a = makeNode("Area3D", "Зона"); a->add(shapeBox({2, 2, 2})); return a; }
  if (id == "shape_box") return shape(0, {1, 1, 1});
  if (id == "shape_sphere") return shape(1, {1, 1, 1}, .5f);
  if (id == "shape_capsule") return shape(2, {1, 1, 1}, .4f, 1.8f);
  if (id == "shape_cylinder") return shape(3, {1, 1, 1}, .5f, 2);
  if (id == "shape_mesh") return shape(4, {1, 1, 1});
  if (id == "ray") return makeNode("RayCast3D", "Луч");
  if (id == "force") return makeNode("ConstantForce3D", "Постоянная сила");
  // ---- свет и мир ----
  if (id == "sun") { auto l = makeNode("DirectionalLight3D", "Солнце"); l->set("rotation", Var::Vec3({-50 * PI / 180, -30 * PI / 180, 0})); return l; }
  if (id == "omni") { auto l = makeNode("OmniLight3D", "Лампочка"); l->set("omni_range", Var::Float(6)); l->set("shadow_enabled", Var::Bool(true)); return l; }
  if (id == "spot") { auto l = makeNode("SpotLight3D", "Прожектор"); l->set("rotation", Var::Vec3({-PI / 2, 0, 0})); l->set("spot_range", Var::Float(8)); l->set("shadow_enabled", Var::Bool(true)); return l; }
  if (id == "rect") { auto l = makeNode("RectLight3D", "Световая панель"); l->set("position", Var::Vec3({0, 2.5f, 0})); l->set("rotation", Var::Vec3({-PI / 2, 0, 0}));
    l->set("area_width", Var::Float(1.2f)); l->set("area_height", Var::Float(.6f)); l->set("light_energy", Var::Float(3)); l->set("shadow_enabled", Var::Bool(true)); return l; }
  if (id == "env") return makeNode("WorldEnvironment", "Окружение");
  if (id == "flicker") return makeNode("LightFlicker3D", "Мерцание");
  if (id == "terrain") return makeNode("Terrain3D", "Ландшафт");
  // ---- движение и логика ----
  if (id == "rotator") return makeNode("Rotator3D", "Вращение");
  if (id == "oscillator") return makeNode("Oscillator3D", "Качание");
  if (id == "path") {
    auto p = makeNode("Path3D", "Путь"); const vec3 pts[4] = {{-4, 0, -4}, {4, 0, -4}, {4, 0, 4}, {-4, 0, 4}}; p->set("closed", Var::Bool(true));
    for (int i = 0; i < 4; i++) { auto m = makeNode("Marker3D", "Точка" + std::to_string(i + 1)); m->set("position", Var::Vec3(pts[i])); p->add(std::move(m)); }
    auto f = makeNode("PathFollow3D", "Движение по пути"); p->add(std::move(f)); return p; }
  if (id == "path_follow") return makeNode("PathFollow3D", "Движение по пути");
  if (id == "follow") return makeNode("Follow3D", "Следование");
  if (id == "look_at") return makeNode("LookAt3D", "Поворот к цели");
  if (id == "spring_arm") { auto a = makeNode("SpringArm3D", "Штанга камеры"); a->set("position", Var::Vec3({0, 1.5f, 0})); a->set("rotation", Var::Vec3({-.3f, 0, 0}));
    auto c = makeNode("Camera3D", "Камера"); c->set("current", Var::Bool(true)); c->set("position", Var::Vec3({0, 0, 4})); a->add(std::move(c)); return a; }
  if (id == "remote") return makeNode("RemoteTransform3D", "Копировать положение");
  if (id == "lifetime") return makeNode("Lifetime", "Время жизни");
  if (id == "spawner") return makeNode("Spawner3D", "Спавнер");
  if (id == "array") return makeNode("Array3D", "Повтор");
  if (id == "scatter") return makeNode("Scatter3D", "Разброс");
  if (id == "notifier") return makeNode("VisibleOnScreenNotifier3D", "Датчик видимости");
  if (id == "action") return makeNode("ActionListener", "Реакция на клавишу");
  if (id == "timer") { auto t = makeNode("Timer", "Таймер"); t->set("autostart", Var::Bool(true)); return t; }
  if (id == "marker") return makeNode("Marker3D", "Метка");
  // ---- интерфейс ----
  if (id == "ui_root") { auto c = makeNode("Control", "Интерфейс"); c->set("anchor", Var::Int(9)); return c; }
  if (id == "ui_label") return ctl("Label", "Надпись");
  if (id == "ui_button") return ctl("Button", "Кнопка");
  if (id == "ui_panel") return ctl("Panel", "Панель");
  if (id == "ui_color") return ctl("ColorRect", "Цветная плашка");
  if (id == "ui_image") return ctl("TextureRect", "Картинка");
  if (id == "ui_progress") return ctl("ProgressBar", "Полоса прогресса");
  if (id == "ui_radial") return ctl("RadialProgress", "Круговой индикатор");
  if (id == "ui_check") return ctl("CheckBox", "Флажок");
  if (id == "ui_switch") { auto c = ctl("CheckBox", "Переключатель"); c->set("style", Var::Int(1)); c->set("text", Var::Str("Переключатель")); return c; }
  if (id == "ui_slider") return ctl("Slider", "Ползунок");
  if (id == "ui_edit") return ctl("LineEdit", "Поле ввода");
  if (id == "ui_option") return ctl("OptionButton", "Выбор из списка");
  if (id == "ui_tbutton") return ctl("TextureButton", "Кнопка-картинка");
  if (id == "ui_ninepatch") return ctl("NinePatchRect", "Рамка");
  if (id == "ui_sep") return ctl("Separator", "Разделитель");
  if (id == "ui_vbox") return ctl("VBoxContainer", "Столбец");
  if (id == "ui_hbox") return ctl("HBoxContainer", "Строка");
  if (id == "ui_grid") return ctl("GridContainer", "Сетка");
  if (id == "ui_center") return ctl("CenterContainer", "По центру");
  if (id == "ui_margin") return ctl("MarginContainer", "Отступы");
  // ---- эффекты ----
  if (id == "particles") return makeNode("GPUParticles3D", "Частицы");
  if (id == "particles_cpu") return makeNode("CPUParticles3D", "Частицы (процессор)");
  // ---- звук и прочее ----
  if (id == "audio") return makeNode("AudioStreamPlayer3D", "Звук");
  if (id == "music") { auto a = makeNode("AudioStreamPlayer", "Музыка"); a->set("autoplay", Var::Bool(true)); a->set("loop", Var::Bool(true)); return a; }
  if (id == "camera") { auto c = makeNode("Camera3D", "Камера"); c->set("current", Var::Bool(true)); return c; }
  return nullptr;
}

// составные объекты (тело + сетка + форма) в «Структуре» свёрнуты — дерево остаётся коротким
static std::unique_ptr<Node> build(const std::string& id) { auto n = buildRaw(id); if (n && !n->children.empty() && n->type != "Path3D") n->editorExpanded = false; return n; }

const std::vector<QuickItem>& quickItems() {
  // описание — подсказка при наведении; tags — дополнительные слова для поиска (синонимы, английские имена классов)
  static const std::vector<QuickItem> v = {
    // базовые
    {"empty", "Node3D", "Пустой актёр", "Базовые", "Node3D без компонентов.", "группа папка контейнер node3d empty actor"},
    {"node", "Node", "Узел логики", "Базовые", "Node без трансформации — для скриптов.", "скрипт логика менеджер node"},
    {"camera", "Camera3D", "Камера", "Базовые", "Camera3D в положении текущего вида.", "вид обзор camera"},
    {"marker", "Marker3D", "Точка", "Базовые", "Marker3D.", "точка спавн цель marker"},
    {"area", "Area3D", "Триггер", "Базовые", "Area3D с коробкой 2×2×2 м.", "триггер область датчик area trigger volume"},
    {"model", "MeshInstance3D", "Модель", "Базовые", "MeshInstance3D для файла модели (glTF, FBX, OBJ…).", "модель файл импорт fbx obj gltf model static mesh"},
    // фигуры
    {"cube", "PrimCube", "Куб", "Фигуры", "BoxMesh 1 м.", "коробка блок box cube"},
    {"sphere", "PrimSphere", "Сфера", "Фигуры", "SphereMesh Ø1 м.", "шар sphere"},
    {"capsule", "PrimCapsule", "Капсула", "Фигуры", "CapsuleMesh 2 м.", "capsule"},
    {"cylinder", "PrimCylinder", "Цилиндр", "Фигуры", "CylinderMesh 2 м.", "колонна cylinder"},
    {"cone", "PrimCone", "Конус", "Фигуры", "CylinderMesh с нулевым верхним радиусом.", "cone"},
    {"plane", "PrimPlane", "Плоскость", "Фигуры", "PlaneMesh 10×10 м.", "пол земля plane"},
    {"quad", "PrimQuad", "Квадрат", "Фигуры", "QuadMesh 1×1 м, двусторонний.", "quad"},
    {"torus", "PrimTorus", "Тор", "Фигуры", "TorusMesh.", "кольцо torus"},
    {"prism", "PrimPrism", "Призма", "Фигуры", "PrismMesh.", "клин prism"},
    {"ramp", "PrimRamp", "Пандус", "Фигуры", "PrismMesh 2×1×2 м, прямой угол.", "скат клин ramp wedge"},
    {"stairs", "PrimStairs", "Лестница", "Фигуры", "StairsMesh, 8 ступеней.", "ступени stairs steps"},
    {"tube", "PrimTube", "Труба", "Фигуры", "TubeMesh.", "полый pipe tube"},
    {"arch", "PrimArch", "Арка", "Фигуры", "ArchMesh.", "проём arch"},
    {"dome", "PrimDome", "Полусфера", "Фигуры", "DomeMesh.", "купол dome hemisphere"},
    {"label3d", "Label3D", "Текст 3D", "Фигуры", "Label3D.", "текст надпись label3d text"},
    {"sprite3d", "Sprite3D", "Спрайт 3D", "Фигуры", "Sprite3D.", "спрайт картинка billboard sprite3d"},
    // физика
    {"static_body", "StaticBody3D", "Статичное тело", "Физика", "StaticBody3D: куб + BoxShape3D.", "статичное неподвижное staticbody"},
    {"rigid_body", "RigidBody3D", "Твёрдое тело", "Физика", "RigidBody3D: куб + BoxShape3D. 6 степеней свободы.", "физика rigidbody simulate"},
    {"rigid_sphere", "RigidBody3D", "Твёрдое тело (сфера)", "Физика", "RigidBody3D: сфера + SphereShape3D.", "физика шар rigidbody sphere"},
    {"character", "CharacterBody3D", "Персонаж", "Физика", "CharacterBody3D: капсула 1,8 м. Движение — move_and_slide().", "игрок characterbody pawn"},
    {"animatable", "AnimatableBody3D", "Кинематическое тело", "Физика", "AnimatableBody3D: переносит стоящих на нём.", "лифт платформа animatablebody kinematic"},
    {"shape_box", "CollisionShape3D", "BoxShape3D", "Физика", "Форма столкновений: коробка.", "коллайдер форма collisionshape box"},
    {"shape_sphere", "CollisionShape3D", "SphereShape3D", "Физика", "Форма столкновений: сфера.", "коллайдер форма collisionshape sphere"},
    {"shape_capsule", "CollisionShape3D", "CapsuleShape3D", "Физика", "Форма столкновений: капсула.", "коллайдер форма collisionshape capsule"},
    {"shape_cylinder", "CollisionShape3D", "CylinderShape3D", "Физика", "Форма столкновений: цилиндр.", "коллайдер форма collisionshape cylinder"},
    {"shape_mesh", "CollisionShape3D", "ConcavePolygonShape3D", "Физика", "Форма по треугольникам сетки (только статика).", "коллайдер сетка concave trimesh"},
    {"ray", "RayCast3D", "Луч", "Физика", "RayCast3D.", "рейкаст raycast ray trace"},
    {"force", "ConstantForce3D", "Постоянная сила", "Физика", "ConstantForce3D: сила к родительскому телу.", "сила тяга force thruster"},
    // свет
    {"sun", "DirectionalLight3D", "Направленный свет", "Свет", "DirectionalLight3D.", "солнце directional sun light"},
    {"omni", "OmniLight3D", "Точечный свет", "Свет", "OmniLight3D, радиус 6 м, тени.", "лампа point omni light"},
    {"spot", "SpotLight3D", "Прожектор", "Свет", "SpotLight3D, тени.", "фонарь spot light"},
    {"rect", "RectLight3D", "Прямоугольный свет", "Свет", "RectLight3D 1,2×0,6 м.", "панель окно area rect light"},
    {"flicker", "LightFlicker3D", "Мерцание", "Свет", "LightFlicker3D: модулирует родительский свет.", "мерцание flicker"},
    // окружение
    {"env", "WorldEnvironment", "Окружение", "Окружение", "WorldEnvironment: небо, туман, облака, постобработка, GI.", "небо туман облака атмосфера environment sky fog post process"},
    {"terrain", "Terrain3D", "Ландшафт", "Окружение", "Terrain3D 256×256 м, кисти рельефа и слоёв.", "рельеф горы landscape terrain"},
    // эффекты
    {"particles", "GPUParticles3D", "Частицы (GPU)", "Эффекты", "GPUParticles3D.", "particles gpu niagara частицы"},
    {"particles_cpu", "CPUParticles3D", "Частицы (CPU)", "Эффекты", "CPUParticles3D.", "cpu particles"},
    // звук
    {"audio", "AudioStreamPlayer3D", "Звук 3D", "Звук", "AudioStreamPlayer3D.", "звук audio sound"},
    {"music", "AudioStreamPlayer", "Звук 2D", "Звук", "AudioStreamPlayer, по кругу.", "музыка music ambient"},
    // логика (компоненты поведения)
    {"rotator", "Rotator3D", "Вращение", "Логика", "Rotator3D: вращает родителя.", "вращение rotate spin rotating movement"},
    {"oscillator", "Oscillator3D", "Колебание", "Логика", "Oscillator3D: смещение/поворот туда-обратно.", "качание tween oscillate"},
    {"path", "Path3D", "Сплайн-путь", "Логика", "Path3D + PathFollow3D.", "путь маршрут spline path"},
    {"path_follow", "PathFollow3D", "Движение по пути", "Логика", "PathFollow3D.", "путь pathfollow"},
    {"follow", "Follow3D", "Следование", "Логика", "Follow3D.", "следовать follow"},
    {"look_at", "LookAt3D", "Поворот к цели", "Логика", "LookAt3D.", "смотреть турель lookat"},
    {"spring_arm", "SpringArm3D", "Пружинная штанга", "Логика", "SpringArm3D + Camera3D.", "камера штанга springarm"},
    {"remote", "RemoteTransform3D", "Удалённая трансформация", "Логика", "RemoteTransform3D.", "привязать remotetransform attach"},
    {"lifetime", "Lifetime", "Время жизни", "Логика", "Lifetime: удаляет родителя через N с.", "удалить lifetime lifespan"},
    {"spawner", "Spawner3D", "Спавнер", "Логика", "Spawner3D.", "спавн spawner"},
    {"array", "Array3D", "Массив", "Логика", "Array3D: повтор детей рядами.", "массив ряд array"},
    {"scatter", "Scatter3D", "Разброс", "Логика", "Scatter3D: случайная расстановка детей.", "разброс scatter foliage"},
    {"notifier", "VisibleOnScreenNotifier3D", "Датчик видимости", "Логика", "VisibleOnScreenNotifier3D.", "видимость notifier"},
    {"action", "ActionListener", "Обработчик ввода", "Логика", "ActionListener: сигналы по действию ввода.", "клавиша input action"},
    {"timer", "Timer", "Таймер", "Логика", "Timer, автозапуск.", "таймер timer"},
    // интерфейс
    {"ui_root", "Control", "Слой UI", "Интерфейс", "Control на весь экран.", "интерфейс hud umg control canvas"},
    {"ui_label", "Label", "Текст", "Интерфейс", "Label.", "текст надпись label text"},
    {"ui_button", "Button", "Кнопка", "Интерфейс", "Button.", "кнопка button"},
    {"ui_panel", "Panel", "Панель", "Интерфейс", "Panel.", "панель border panel"},
    {"ui_color", "ColorRect", "Цветной прямоугольник", "Интерфейс", "ColorRect.", "фон colorrect"},
    {"ui_image", "TextureRect", "Изображение", "Интерфейс", "TextureRect.", "картинка image texturerect"},
    {"ui_progress", "ProgressBar", "Полоса прогресса", "Интерфейс", "ProgressBar.", "progressbar"},
    {"ui_radial", "RadialProgress", "Круговой прогресс", "Интерфейс", "RadialProgress.", "radial"},
    {"ui_check", "CheckBox", "Флажок", "Интерфейс", "CheckBox.", "checkbox"},
    {"ui_switch", "CheckBox", "Переключатель", "Интерфейс", "CheckBox, стиль «тумблер».", "switch toggle"},
    {"ui_slider", "Slider", "Ползунок", "Интерфейс", "Slider.", "slider"},
    {"ui_edit", "LineEdit", "Поле ввода", "Интерфейс", "LineEdit.", "lineedit input text box"},
    {"ui_option", "OptionButton", "Выпадающий список", "Интерфейс", "OptionButton.", "dropdown combo optionbutton"},
    {"ui_tbutton", "TextureButton", "Кнопка-изображение", "Интерфейс", "TextureButton.", "texturebutton"},
    {"ui_ninepatch", "NinePatchRect", "9-slice", "Интерфейс", "NinePatchRect.", "ninepatch 9slice"},
    {"ui_sep", "Separator", "Разделитель", "Интерфейс", "Separator.", "separator"},
    {"ui_vbox", "VBoxContainer", "Вертикальный бокс", "Интерфейс", "VBoxContainer.", "vertical box vbox"},
    {"ui_hbox", "HBoxContainer", "Горизонтальный бокс", "Интерфейс", "HBoxContainer.", "horizontal box hbox"},
    {"ui_grid", "GridContainer", "Сетка", "Интерфейс", "GridContainer.", "grid uniform"},
    {"ui_center", "CenterContainer", "По центру", "Интерфейс", "CenterContainer.", "center"},
    {"ui_margin", "MarginContainer", "Отступы", "Интерфейс", "MarginContainer.", "margin padding"},
  };
  return v;
}

// границы ветки в мире (без форм столкновений)
static AABB branchBox(Node* n) {
  AABB b; n->walk([&](Node* q) { if (q->type == "CollisionShape3D" || q->is("Control")) return; AABB w = world::worldBox(q); if (w.valid()) { b.add(w.lo); b.add(w.hi); } });
  return b;
}

Node* ensureRoot3D() {
  SceneTab* t = tab(); if (!t) { newScene(); t = tab(); }
  if (!t->root) { auto r = makeNode("Node3D", "Сцена"); t->root = std::move(r); t->root->editorExpanded = true; changed("Создан корень сцены"); }
  return t->root.get();
}

// куда положить элемент интерфейса: в выделенный элемент, иначе в слой интерфейса сцены (создаётся)
static Node* uiParent() {
  SceneTab* t = tab(); if (!t) { newScene(); t = tab(); }
  if (Node* s = selected()) if (s->is("Control") && !s->fromInstance) {   // внутрь панели или контейнера; рядом с кнопкой, надписью…
    static const char* holders[] = {"Control", "Panel", "ColorRect", "TextureRect", "NinePatchRect", "VBoxContainer", "HBoxContainer", "GridContainer", "CenterContainer", "MarginContainer"};
    for (const char* h : holders) if (s->type == h) return s;
    if (s->parent && s->parent->is("Control") && !s->parent->fromInstance) return s->parent;
  }
  if (!t->root) { auto r = makeNode("Control", "Интерфейс"); r->set("anchor", Var::Int(9)); t->root = std::move(r); t->root->editorExpanded = true; return t->root.get(); }
  if (t->root->is("Control")) return t->root.get();
  for (auto& c : t->root->children) if (c->type == "Control" && c->i("anchor") == 9) return c.get();
  auto ui = makeNode("Control", "Интерфейс"); ui->set("anchor", Var::Int(9)); Node* raw = t->root->add(std::move(ui)); t->root->editorExpanded = true; return raw;
}
// поведения и формы — внутрь выделенного объекта (им нужен родитель)
static bool attachesToSelection(const std::string& id, const Node* sel) {
  if (!sel || sel->fromInstance) return false;
  if (id.rfind("shape_", 0) == 0) return sel->is("CollisionObject3D");
  if (id == "force") return sel->is("RigidBody3D") || sel->is("CharacterBody3D");
  if (id == "flicker") return sel->is("Light3D") || sel->is("MeshInstance3D");
  if (id == "path_follow") return sel->type == "Path3D";
  static const char* k[] = {"rotator", "oscillator", "follow", "look_at", "lifetime", "spring_arm", "notifier", "remote"};
  for (const char* x : k) if (id == x) return sel->spatial();
  return false;
}
static const char* behaviorHint(const std::string& id) {
  if (id.rfind("shape_", 0) == 0) return "Предупреждение: CollisionShape3D действует только внутри физического тела";
  if (id == "force") return "Предупреждение: ConstantForce3D действует на родительское тело";
  if (id == "flicker") return "Предупреждение: LightFlicker3D действует на родительский свет";
  if (id == "path_follow") return "Предупреждение: PathFollow3D действует внутри Path3D";
  static const char* k[] = {"rotator", "oscillator", "follow", "look_at", "lifetime", "notifier"};
  for (const char* x : k) if (id == x) return "Предупреждение: компонент действует на родителя";
  return nullptr;
}

Node* quickCreate(const std::string& id, const vec3* at, bool surface) {
  auto n = build(id); if (!n) return nullptr;
  Node* sel = selected();
  if (n->is("Control")) {   // интерфейс: в слой интерфейса, сразу в рабочую область 2D
    Node* p = uiParent(); Node* raw = p == n.get() ? p : p->add(std::move(n)); p->editorExpanded = true;
    if (raw->type != "Control" && !(raw->parent && (raw->parent->type == "VBoxContainer" || raw->parent->type == "HBoxContainer" || raw->parent->type == "GridContainer"))) {
      int k = 0; if (raw->parent) for (auto& c : raw->parent->children) if (c.get() != raw && c->is("Control")) k++;
      raw->set("position", Var::Vec2(40.f + (k / 10) * 300.f, 40.f + (k % 10) * 60.f)); }   // столбиком, не друг на друге
    select(raw); S.ws = 0; changed(("Создан элемент «" + raw->name + "»").c_str()); return raw;
  }
  if (attachesToSelection(id, sel)) {   // поведение или форма — в выделенный объект
    Node* raw = sel->add(std::move(n)); sel->editorExpanded = true; select(raw);
    changed(("Добавлено «" + raw->name + "» в «" + sel->name + "»").c_str()); return raw;
  }
  Node* root = ensureRoot3D();
  Node* raw = root->add(std::move(n)); root->editorExpanded = true;
  if (raw->spatial() && S.ws == 0) S.ws = 1;   // 3D-объект — во вьюпорт 3D
  if (raw->spatial()) {
    SceneTab* t = tab(); vec3 p = at ? *at : vec3(t->cam.pivot.x, 0, t->cam.pivot.z);
    if (id == "camera") {   // камера смотрит так же, как вьюпорт
      mat4 B = t->cam.basis(); vec3 e = t->cam.eye(); B.m[12] = e.x; B.m[13] = e.y; B.m[14] = e.z; raw->setGlobal(B);
    } else {
      mat4 G = raw->global(); G.m[12] = p.x; G.m[13] = p.y; G.m[14] = p.z; raw->setGlobal(G);
      // поставить на поверхность: низ объекта — в точку
      if (surface || !at) { AABB b = branchBox(raw); if (b.valid()) { G = raw->global(); G.m[13] += p.y - b.lo.y; raw->setGlobal(G); } }
      if (id == "omni" || id == "label3d" || id == "sprite3d") { G = raw->global(); G.m[13] += id == "omni" ? 2.5f : 1.5f; raw->setGlobal(G); }
      if (id == "spot") { G = raw->global(); G.m[13] += 4; raw->setGlobal(G); }
      if (id == "sun" || id == "env") { G = raw->global(); G.m[12] = 0; G.m[13] = 3; G.m[14] = 0; raw->setGlobal(G); }
    }
  }
  select(raw);
  changed(("Создан объект «" + raw->name + "»").c_str());
  if (const char* w = behaviorHint(id)) logf("%s", w);   // компонент без подходящего родителя — предупреждение в журнал, как в UE
  return raw;
}

void starterScene(int kind) {
  // шаблоны уровня, как «Новый уровень» в UE5: пустой, базовый (небо, свет, пол, камера) и слой интерфейса
  SceneTab* t = tab(); if (!t) { newScene(); t = tab(); }
  if (t->root) { newScene(); t = tab(); }
  if (kind == 3) {
    auto r = makeNode("Control", "UI"); r->set("anchor", Var::Int(9));
    t->root = std::move(r); select(t->root.get()); changed("Новый слой UI"); S.ws = 0; return;
  }
  auto r = makeNode("Node3D", kind == 2 ? "Уровень" : "Уровень"); t->root = std::move(r);
  Node* root = t->root.get(); root->editorExpanded = true;
  if (kind == 2) { select(root); changed("Новый пустой уровень"); return; }
  root->add(build("env")); root->add(build("sun")); root->add(build("floor"));
  auto c = build("camera"); c->set("position", Var::Vec3({0, 3.5f, 8})); c->set("rotation", Var::Vec3({-.38f, 0, 0})); root->add(std::move(c));
  t->cam = Cam(); t->cam.pivot = vec3(0, .5f, 0); t->cam.dist = 10.f; t->cam.yaw = .62f; t->cam.pitch = -.4f; t->camInit = true; select(root);
  changed("Новый базовый уровень");
}

// ---------------- меню «+ Создать» и панель «Размещение» ----------------
// группы частей в порядке появления в quickItems()
static std::vector<const char*> quickGroups() {
  std::vector<const char*> g;
  for (auto& q : quickItems()) if (std::find_if(g.begin(), g.end(), [&](const char* x) { return !strcmp(x, q.group); }) == g.end()) g.push_back(q.group);
  return g;
}
static bool partMatch(const QuickItem& q, const char* query) {
  if (!query[0]) return true;
  return fuzzyMatch(std::string(q.title) + " " + q.group + " " + q.tags + " " + q.id + " " + q.icon, query);
}
static void partTooltip(const QuickItem& q, const char* hint) {
  if (!ImGui::BeginItemTooltip()) return;
  ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22);
  ImGui::PushFont(ui::fontBold); ImGui::TextUnformatted(q.title); ImGui::PopFont();
  if (q.desc[0]) ImGui::TextUnformatted(q.desc);
  if (hint) ImGui::TextDisabled("%s", hint);
  ImGui::PopTextWrapPos(); ImGui::EndTooltip();
}
// строка меню: щёлкается вся строка целиком (значок тоже), а не только текст
static bool menuRow(const QuickItem& q, bool highlight, const char* extra = nullptr) {
  float s = ui::scale(); ImGui::PushID(q.id);
  float h = ImGui::GetTextLineHeight() + 6 * s;
  bool r = ImGui::Selectable("##row", highlight, ImGuiSelectableFlags_None, {0, h});
  ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); ImDrawList* dl = ImGui::GetWindowDrawList();
  ui::Icon ic = ui::icon(q.icon); float is = 16 * s, iy = a.y + (h - is) * .5f;
  if (ic.ok) dl->AddImage(ic.tex, {a.x + 2 * s, iy}, {a.x + 2 * s + is, iy + is}, ic.uv0, ic.uv1);
  float ty = a.y + (h - ImGui::GetTextLineHeight()) * .5f;
  dl->AddText({a.x + is + 8 * s, ty}, ImGui::GetColorU32(ImGuiCol_Text), q.title);
  if (extra) { float w = ImGui::CalcTextSize(extra).x; dl->AddText({b.x - w - 4 * s, ty}, ImGui::GetColorU32(ImGuiCol_TextDisabled), extra); }
  partTooltip(q, nullptr);
  ImGui::PopID(); return r;
}
// разбить группы на k столбцов подряд так, чтобы самый высокий столбец был как можно ниже
static std::vector<int> splitColumns(const std::vector<int>& h, int k) {
  int n = (int)h.size(); k = std::max(1, std::min(k, n));
  std::vector<int> pre(n + 1, 0); for (int i = 0; i < n; i++) pre[i + 1] = pre[i] + h[i];
  const int INF = 1 << 29; std::vector<std::vector<int>> dp(k + 1, std::vector<int>(n + 1, INF)), cut(k + 1, std::vector<int>(n + 1, 0));
  dp[0][0] = 0;
  for (int c = 1; c <= k; c++) for (int i = 1; i <= n; i++) for (int j = c - 1; j < i; j++) {
    if (dp[c - 1][j] >= INF) continue; int v = std::max(dp[c - 1][j], pre[i] - pre[j]); if (v < dp[c][i]) { dp[c][i] = v; cut[c][i] = j; } }
  std::vector<int> starts(k); int i = n; for (int c = k; c >= 1; c--) { starts[c - 1] = cut[c][i]; i = cut[c][i]; }
  return starts;
}

bool quickCreateMenu(const vec3* at) {
  float s = ui::scale(); bool r = false;
  static char q[64] = ""; static int cur = 0;
  auto& items = quickItems(); auto groups = quickGroups();
  // ширина столбца — по самому длинному названию
  float colW = 0; for (auto& it : items) colW = std::max(colW, ImGui::CalcTextSize(it.title).x); colW += 34 * s;
  int rows = 0; for (auto& it : items) { (void)it; rows++; } rows += (int)groups.size();
  int ncol = std::max(1, std::min(4, (rows + 15) / 16));
  float tableW = ncol * colW + (ncol - 1) * ImGui::GetStyle().ItemSpacing.x;

  if (ImGui::IsWindowAppearing()) { q[0] = 0; cur = 0; ImGui::SetKeyboardFocusHere(); }
  ImGui::SetNextItemWidth(tableW);
  bool enter = ImGui::InputTextWithHint("##qsearch", "Поиск классов", q, sizeof q, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
  bool typing = ImGui::IsItemActive();
  ImGui::Spacing();
  if (q[0]) {   // плоский список совпадений; ↑/↓ — выбор, Enter — создать
    std::vector<const QuickItem*> m; for (auto& it : items) if (partMatch(it, q)) m.push_back(&it);
    if (m.empty()) { ImGui::TextDisabled("Нет совпадений"); return false; }
    if (typing && ImGui::IsKeyPressed(ImGuiKey_DownArrow)) cur++;
    if (typing && ImGui::IsKeyPressed(ImGuiKey_UpArrow)) cur--;
    cur = std::max(0, std::min(cur, (int)m.size() - 1));
    if (ImGui::BeginChild("##qres", {tableW, std::min((float)m.size(), 14.f) * (ImGui::GetTextLineHeight() + 6 * s + ImGui::GetStyle().ItemSpacing.y)}, ImGuiChildFlags_None, ImGuiWindowFlags_NoNav)) {
      for (int i = 0; i < (int)m.size(); i++) if (menuRow(*m[i], i == cur, m[i]->group)) { quickCreate(m[i]->id, at); r = true; }
    }
    ImGui::EndChild();
    if (enter && !r) { quickCreate(m[cur]->id, at); r = true; ImGui::CloseCurrentPopup(); }
    return r;
  }
  cur = 0;
  // без запроса — все части сразу, по группам в столбцах (никаких вложенных подменю, которые закрываются при движении мыши)
  std::vector<int> gh; for (const char* g : groups) { int c = 1; for (auto& it : items) if (!strcmp(it.group, g)) c++; gh.push_back(c); }
  std::vector<int> st = splitColumns(gh, ncol); ncol = (int)st.size();
  if (ImGui::BeginTable("##qcols", ncol, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoPadOuterX)) {
    for (int c = 0; c < ncol; c++) ImGui::TableSetupColumn("##c", ImGuiTableColumnFlags_WidthFixed, colW);
    ImGui::TableNextRow();
    for (int c = 0; c < ncol; c++) {
      ImGui::TableSetColumnIndex(c);
      int g1 = c + 1 < ncol ? st[c + 1] : (int)groups.size();
      for (int gi = st[c]; gi < g1; gi++) {
        ImGui::PushStyleColor(ImGuiCol_Text, ui::v4(ui::col::textDim)); ImGui::SeparatorText(groups[gi]); ImGui::PopStyleColor();
        for (auto& it : items) if (!strcmp(it.group, groups[gi]) && menuRow(it, false)) { quickCreate(it.id, at); r = true; }
      }
    }
    ImGui::EndTable();
  }
  return r;
}

// «Размещение актёров» (как Place Actors в UE5): поиск сверху, категории столбцом слева, список классов справа.
// Щелчок — создать перед камерой, перетаскивание во вьюпорт — поставить под курсор
void partsPanel() {
  float s = ui::scale();
  static char q[64] = ""; static int cat = 1;   // 0 — все; по умолчанию «Базовые»
  auto& items = quickItems(); auto groups = quickGroups();
  if (cat > (int)groups.size()) cat = 0;
  ImGui::SetNextItemWidth(-1);
  ImGui::InputTextWithHint("##psearch", "Поиск классов", q, sizeof q);
  float catW = std::min(118 * s, ImGui::GetContentRegionAvail().x * .42f);
  ImGui::PushStyleColor(ImGuiCol_ChildBg, ui::v4(ui::col::dark2));
  if (ImGui::BeginChild("##pcats", {catW, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_NoNav)) {
    for (int i = 0; i <= (int)groups.size(); i++) {
      const char* lb = i == 0 ? "Все" : groups[i - 1]; bool on = !q[0] && cat == i; ImGui::PushID(i);
      ImVec2 p = ImGui::GetCursorScreenPos(); float h = ImGui::GetTextLineHeight() + 10 * s, w = ImGui::GetContentRegionAvail().x;
      if (ImGui::InvisibleButton("##c", {w, h})) { cat = i; q[0] = 0; }
      bool hv = ImGui::IsItemHovered(); ImDrawList* dl = ImGui::GetWindowDrawList();
      if (on) { dl->AddRectFilled(p, {p.x + w, p.y + h}, IM_COL32(56, 56, 56, 255)); dl->AddRectFilled(p, {p.x + 2 * s, p.y + h}, ui::col::accent); }
      else if (hv) dl->AddRectFilled(p, {p.x + w, p.y + h}, IM_COL32(255, 255, 255, 14));
      dl->AddText({p.x + 10 * s, p.y + 5 * s}, on ? IM_COL32(240, 240, 240, 255) : ui::col::text, lb);
      ImGui::PopID();
    }
  }
  ImGui::EndChild(); ImGui::PopStyleColor();
  ImGui::SameLine(0, 0);
  if (!ImGui::BeginChild("##plist", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_NoNav)) { ImGui::EndChild(); return; }
  ImDrawList* dl = ImGui::GetWindowDrawList(); int shown = 0;
  for (int g = 0; g < (int)groups.size(); g++) {
    if (!q[0] && cat && cat != g + 1) continue;
    for (auto& it : items) {
      if (strcmp(it.group, groups[g]) || !partMatch(it, q)) continue;
      ImGui::PushID(it.id);
      ImVec2 p = ImGui::GetCursorScreenPos(); float h = 30 * s, w = ImGui::GetContentRegionAvail().x;
      bool click = ImGui::InvisibleButton("##row", {w, h}); bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
      dl->AddRectFilled(p, {p.x + w, p.y + h}, act ? IM_COL32(0, 112, 224, 120) : hov ? IM_COL32(255, 255, 255, 16) : IM_COL32(0, 0, 0, 0));
      dl->AddRectFilled({p.x + 4 * s, p.y + 3 * s}, {p.x + 4 * s + h - 6 * s, p.y + h - 3 * s}, IM_COL32(20, 20, 20, 255), 2 * s);
      ui::Icon ic = ui::icon(it.icon); float is = 16 * s, ix = p.x + 4 * s + (h - 6 * s - is) * .5f, iy = p.y + (h - is) * .5f;
      if (ic.ok) dl->AddImage(ic.tex, {ix, iy}, {ix + is, iy + is}, ic.uv0, ic.uv1);
      dl->AddText({p.x + h + 6 * s, p.y + (h - ImGui::GetFontSize()) * .5f}, ui::col::text, it.title);
      if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoDisableHover)) {
        ImGui::SetDragDropPayload("QPART", it.id, strlen(it.id) + 1);
        ui::image(it.icon); ImGui::SameLine(); ImGui::TextUnformatted(it.title);
        ImGui::EndDragDropSource();
      } else partTooltip(it, nullptr);
      if (click) quickCreate(it.id);
      ImGui::PopID(); shown++;
    }
  }
  if (!shown) ImGui::TextDisabled("Нет совпадений");
  ImGui::EndChild();
}
}
