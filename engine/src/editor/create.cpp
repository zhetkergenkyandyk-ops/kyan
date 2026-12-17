// Быстрое создание: фигуры, тела, свет, поведения, интерфейс, эффекты — «кирпичики», из которых собирается игра,
// механизмы на суставах, транспорт, игровые предметы и стартовые сцены. Скриптов здесь нет: всё — обычные узлы и компоненты движка
#include "ed.h"
#include "i18n.h"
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
  auto D = [](float deg) { return Var::Float(deg * PI / 180); };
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
  if (id == "rock") {   // процедурная скала: сотни тысяч треугольников, кластерная геометрия сама упрощает вдали
    auto m = mesh("Скала", 10, {.53f, .5f, .46f, 1}, .88f); m->set("size", Var::Vec3({2.6f, 1.7f, 2.2f}));
    m->set("rock_seed", Var::Int(1 + (s_colorIdx++ % 997) * 31)); m->set("vertex_color_use_as_albedo", Var::Bool(true)); m->set("uv1_triplanar", Var::Bool(true)); return m; }
  if (id == "glass") { auto m = mesh("Стекло", 1, {.82f, .92f, .97f, .12f}, .04f); m->set("size", Var::Vec3({2, 2, .04f})); m->set("transparency", Var::Int(2)); m->set("refraction", Var::Float(.35f)); return m; }
  if (id == "water") { auto m = mesh("Вода", 5, {.18f, .42f, .46f, .35f}, .03f); m->set("plane_size", Var::Vec2(8, 8)); m->set("transparency", Var::Int(2));
    m->set("refraction", Var::Float(.6f)); m->set("water", Var::Bool(true)); m->set("cast_shadow", Var::Bool(false)); return m; }
  if (id == "mirror") { auto m = mesh("Зеркало", 1, {.95f, .95f, .97f, 1}, .02f); m->set("size", Var::Vec3({2, 2, .05f})); m->set("metallic", Var::Float(1)); return m; }
  if (id == "model") { auto m = makeNode("MeshInstance3D", "Модель"); m->set("mesh", Var::Int(9)); return m; }
  if (id == "label3d") { auto l = makeNode("Label3D", "Текст 3D"); l->set("text", Var::Str("Привет!")); return l; }
  if (id == "sprite3d") return makeNode("Sprite3D", "Картинка 3D");
  // ---- физика ----
  if (id == "floor") {
    auto b = makeNode("StaticBody3D", "Пол");
    auto m = mesh("Сетка", 1, {.42f, .47f, .52f, 1}, .95f); m->set("size", Var::Vec3({30, .2f, 30})); m->set("position", Var::Vec3({0, -.1f, 0})); m->set("uv1_triplanar", Var::Bool(true));
    auto s = shapeBox({30, .2f, 30}); s->set("position", Var::Vec3({0, -.1f, 0}));
    b->add(std::move(m)); b->add(std::move(s)); return b; }
  if (id == "wall") {
    auto b = makeNode("StaticBody3D", "Стена");
    auto m = mesh("Сетка", 1, {.75f, .74f, .72f, 1}, .9f); m->set("size", Var::Vec3({4, 2.5f, .3f}));
    b->add(std::move(m)); b->add(shapeBox({4, 2.5f, .3f})); return b; }
  if (id == "static_body") { auto b = makeNode("StaticBody3D", "Статичное тело"); s_colorIdx++; b->add(mesh("Сетка", 1, col)); b->add(shapeBox({1, 1, 1})); return b; }
  if (id == "rigid_body") { auto b = makeNode("RigidBody3D", "Физическое тело"); s_colorIdx++; b->add(mesh("Сетка", 1, col)); b->add(shapeBox({1, 1, 1})); return b; }
  if (id == "rigid_sphere") { auto b = makeNode("RigidBody3D", "Физический шар"); s_colorIdx++; auto m = mesh("Сетка", 2, col, .35f); b->add(std::move(m)); b->add(shape(1, {1, 1, 1}, .5f)); return b; }
  if (id == "character") {   // тело персонажа без скрипта: двигать — скриптом (velocity + move_and_slide) или «Следованием»
    auto p = makeNode("CharacterBody3D", "Персонаж"); s_colorIdx++;
    auto body = mesh("Тело", 3, col, .5f); body->set("radius", Var::Float(.4f)); body->set("height", Var::Float(1.8f));
    p->add(std::move(body)); p->add(shape(2, {1, 1, 1}, .4f, 1.8f)); return p; }
  if (id == "platform") {   // движущаяся платформа: тело + «Качание»
    auto b = makeNode("AnimatableBody3D", "Платформа");
    auto m = mesh("Сетка", 1, {.36f, .6f, .9f, 1}, .6f); m->set("size", Var::Vec3({3, .3f, 3})); b->add(std::move(m)); b->add(shapeBox({3, .3f, 3}));
    auto o = makeNode("Oscillator3D", "Качание"); o->set("offset", Var::Vec3({0, 3, 0})); o->set("duration", Var::Float(3)); o->set("pause", Var::Float(1)); b->add(std::move(o)); return b; }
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
  if (id == "grass") { auto g = makeNode("Grass3D", "Трава"); g->set("size", Var::Vec2(12, 12)); return g; }
  if (id == "tree") return makeNode("Tree3D", "Дерево");
  if (id == "forest") { auto f = makeNode("Tree3D", "Лес"); f->set("count", Var::Int(60)); f->set("area_radius", Var::Float(25)); return f; }
  // ---- движение и логика ----
  if (id == "rotator") return makeNode("Rotator3D", "Вращение");
  if (id == "oscillator") return makeNode("Oscillator3D", "Качание");
  if (id == "door") { auto o = makeNode("Oscillator3D", "Открывание"); o->set("offset", Var::Vec3({0, 0, 0})); o->set("rotation_offset", Var::Vec3({0, 90, 0}));
    o->set("mode", Var::Int(3)); o->set("active", Var::Bool(false)); o->set("duration", Var::Float(.8f)); return o; }
  if (id == "path") {
    auto p = makeNode("Path3D", "Путь"); const vec3 pts[4] = {{-4, 0, -4}, {4, 0, -4}, {4, 0, 4}, {-4, 0, 4}}; p->set("closed", Var::Bool(true));
    for (int i = 0; i < 4; i++) { auto m = makeNode("Marker3D", "Точка" + std::to_string(i + 1)); m->set("position", Var::Vec3(pts[i])); p->add(std::move(m)); }
    auto f = makeNode("PathFollow3D", "Движение по пути"); p->add(std::move(f)); return p; }
  if (id == "path_follow") return makeNode("PathFollow3D", "Движение по пути");
  if (id == "follow") return makeNode("Follow3D", "Следование");
  if (id == "chase") { auto f = makeNode("Follow3D", "Преследование"); f->set("mode", Var::Int(1)); f->set("offset", Var::Vec3({0, 0, 0})); return f; }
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
  // ---- эффекты (настройки частиц) ----
  auto fx = [](const char* name, int amount, float life, int mode, vec4 c0, vec4 c1, float s0, float s1, float energy) {
    auto n = makeNode("GPUParticles3D", name); n->set("amount", Var::Int(amount)); n->set("lifetime", Var::Float(life)); n->set("draw_mode", Var::Int(mode));
    n->set("color_start", Var::Color(c0)); n->set("color_end", Var::Color(c1)); n->set("scale_start", Var::Float(s0)); n->set("scale_end", Var::Float(s1)); n->set("emission_energy", Var::Float(energy)); return n; };
  if (id == "fx_fire") { auto n = fx("Огонь", 900, 1.1f, 0, {1, .55f, .15f, 1}, {.8f, .12f, .02f, 0}, .38f, .06f, 3.5f);
    n->set("emission_shape", Var::Int(1)); n->set("emission_radius", Var::Float(.22f)); n->set("spread", D(14)); n->set("initial_velocity_min", Var::Float(.5f)); n->set("initial_velocity_max", Var::Float(1.3f));
    n->set("gravity", Var::Vec3({0, 1.4f, 0})); n->set("turbulence", Var::Float(2.5f)); n->set("turbulence_size", Var::Float(.6f)); n->set("softness", Var::Float(.15f)); n->set("spin", D(40)); return n; }
  if (id == "fx_smoke") { auto n = fx("Дым", 260, 5, 1, {.6f, .6f, .62f, .4f}, {.78f, .78f, .8f, 0}, .5f, 2.6f, 0);
    n->set("emission_shape", Var::Int(1)); n->set("emission_radius", Var::Float(.3f)); n->set("spread", D(18)); n->set("initial_velocity_min", Var::Float(.4f)); n->set("initial_velocity_max", Var::Float(.9f));
    n->set("gravity", Var::Vec3({0, .35f, 0})); n->set("damping", Var::Float(.25f)); n->set("turbulence", Var::Float(.8f)); n->set("turbulence_size", Var::Float(2)); n->set("spin", D(25)); n->set("softness", Var::Float(.6f)); return n; }
  if (id == "fx_sparks") { auto n = fx("Искры", 500, 1.3f, 0, {1, .85f, .45f, 1}, {1, .3f, .05f, 0}, .05f, .02f, 7);
    n->set("spread", D(55)); n->set("initial_velocity_min", Var::Float(3)); n->set("initial_velocity_max", Var::Float(7)); n->set("stretch", Var::Float(.035f));
    n->set("collide_floor", Var::Bool(true)); n->set("bounce", Var::Float(.45f)); n->set("friction", Var::Float(.6f)); n->set("size_randomness", Var::Float(.5f)); return n; }
  if (id == "fx_explosion") { auto n = fx("Взрыв", 1600, 1, 0, {1, .75f, .35f, 1}, {.5f, .08f, .02f, 0}, .55f, .08f, 8);
    n->set("one_shot", Var::Bool(true)); n->set("explosiveness", Var::Float(1)); n->set("emission_shape", Var::Int(1)); n->set("emission_radius", Var::Float(.3f)); n->set("spread", D(180));
    n->set("initial_velocity_min", Var::Float(3)); n->set("initial_velocity_max", Var::Float(9)); n->set("damping", Var::Float(2.5f)); n->set("gravity", Var::Vec3({0, -2, 0}));
    n->set("turbulence", Var::Float(3)); n->set("randomness", Var::Float(.5f)); return n; }
  if (id == "fx_magic") { auto n = fx("Магия", 900, 2, 0, {.35f, .6f, 1, 1}, {.8f, .3f, 1, 0}, .12f, 0, 5);
    n->set("emission_shape", Var::Int(3)); n->set("emission_radius", Var::Float(.8f)); n->set("spread", D(10)); n->set("initial_velocity_min", Var::Float(.3f)); n->set("initial_velocity_max", Var::Float(.8f));
    n->set("gravity", Var::Vec3({0, .5f, 0})); n->set("turbulence", Var::Float(3)); n->set("turbulence_size", Var::Float(.5f)); return n; }
  if (id == "fx_snow") { auto n = fx("Снег", 24000, 14, 1, {1, 1, 1, .9f}, {1, 1, 1, .9f}, .06f, .06f, .15f);
    n->set("position", Var::Vec3({0, 12, 0})); n->set("emission_shape", Var::Int(2)); n->set("emission_box", Var::Vec3({30, .5f, 30})); n->set("direction", Var::Vec3({0, -1, 0})); n->set("spread", D(10));
    n->set("initial_velocity_min", Var::Float(.6f)); n->set("initial_velocity_max", Var::Float(1.1f)); n->set("gravity", Var::Vec3({0, 0, 0})); n->set("turbulence", Var::Float(.6f)); n->set("turbulence_size", Var::Float(3));
    n->set("collide_floor", Var::Bool(true)); n->set("bounce", Var::Float(0)); n->set("friction", Var::Float(10)); n->set("randomness", Var::Float(0)); n->set("size_randomness", Var::Float(.5f)); return n; }
  if (id == "fx_rain") { auto n = fx("Дождь", 30000, 1.25f, 1, {.75f, .8f, .9f, .4f}, {.75f, .8f, .9f, .4f}, .018f, .018f, .1f);
    n->set("position", Var::Vec3({0, 14, 0})); n->set("emission_shape", Var::Int(2)); n->set("emission_box", Var::Vec3({30, .5f, 30})); n->set("direction", Var::Vec3({0, -1, 0})); n->set("spread", D(2));
    n->set("initial_velocity_min", Var::Float(9)); n->set("initial_velocity_max", Var::Float(10)); n->set("stretch", Var::Float(.03f)); n->set("randomness", Var::Float(0)); n->set("softness", Var::Float(.05f)); return n; }
  if (id == "fx_dust") { auto n = fx("Пыль в воздухе", 1500, 8, 1, {.9f, .85f, .75f, .25f}, {.9f, .85f, .75f, 0}, .04f, .04f, 0);
    n->set("emission_shape", Var::Int(2)); n->set("emission_box", Var::Vec3({8, 3, 8})); n->set("spread", D(180)); n->set("initial_velocity_min", Var::Float(0)); n->set("initial_velocity_max", Var::Float(.1f));
    n->set("gravity", Var::Vec3({0, 0, 0})); n->set("turbulence", Var::Float(.3f)); n->set("turbulence_size", Var::Float(2)); return n; }
  if (id == "particles") return makeNode("GPUParticles3D", "Частицы");
  if (id == "particles_cpu") return makeNode("CPUParticles3D", "Частицы (процессор)");
  // ---- звук и прочее ----
  if (id == "audio") return makeNode("AudioStreamPlayer3D", "Звук");
  if (id == "music") { auto a = makeNode("AudioStreamPlayer", "Музыка"); a->set("autoplay", Var::Bool(true)); a->set("loop", Var::Bool(true)); return a; }
  if (id == "camera") { auto c = makeNode("Camera3D", "Камера"); c->set("current", Var::Bool(true)); return c; }
  if (id == "humanoid") return makeNode("Humanoid3D", "Человек");
  // ---- новые кирпичики: фигуры ----
  auto box = [](const char* name, vec3 sz, vec4 c, float rough = .7f) { auto m = mesh(name, 1, c, rough); m->set("size", Var::Vec3(sz)); return m; };
  const vec4 brickCol{.66f, .29f, .2f, 1}, woodCol{.62f, .44f, .26f, 1}, stoneCol{.68f, .66f, .62f, 1}, concreteCol{.6f, .6f, .58f, 1};
  if (id == "brick") return box("Кирпич", {.5f, .25f, .25f}, brickCol, .85f);
  if (id == "beam") return box("Балка", {4, .25f, .25f}, woodCol, .75f);
  if (id == "slab") return box("Плита", {2, .2f, 2}, concreteCol, .9f);
  if (id == "pillar") return box("Столб", {.4f, 3, .4f}, stoneCol, .85f);
  if (id == "tile") return box("Плитка", {1, .05f, 1}, palette(s_colorIdx++), .5f);
  if (id == "pyramid") { s_colorIdx++; auto m = mesh("Пирамида", 4, col); m->set("top_radius", Var::Float(0)); m->set("bottom_radius", Var::Float(.7f)); m->set("radial_segments", Var::Int(4)); m->set("height", Var::Float(1)); return m; }
  if (id == "hex") { s_colorIdx++; auto m = mesh("Шестигранник", 4, col); m->set("radial_segments", Var::Int(6)); m->set("height", Var::Float(1)); return m; }
  if (id == "disc") { s_colorIdx++; auto m = mesh("Диск", 4, col, .4f); m->set("top_radius", Var::Float(1)); m->set("bottom_radius", Var::Float(1)); m->set("height", Var::Float(.1f)); return m; }
  if (id == "ring") { s_colorIdx++; auto m = mesh("Кольцо", 7, col, .3f); m->set("inner_radius", Var::Float(.85f)); m->set("outer_radius", Var::Float(1)); return m; }
  // ---- новые кирпичики: физика ----
  auto rbody = [](const char* name, std::unique_ptr<Node> m, std::unique_ptr<Node> sh, float mass, float fr, float bo) {
    auto b = makeNode("RigidBody3D", name); b->set("mass", Var::Float(mass)); b->set("friction", Var::Float(fr)); b->set("bounce", Var::Float(bo));
    m->name = "Сетка"; b->add(std::move(m)); b->add(std::move(sh)); return b; };
  auto sbody = [](const char* name, std::unique_ptr<Node> m, std::unique_ptr<Node> sh, float fr, float bo) {
    auto b = makeNode("StaticBody3D", name); b->set("friction", Var::Float(fr)); b->set("bounce", Var::Float(bo));
    m->name = "Сетка"; b->add(std::move(m)); b->add(std::move(sh)); return b; };
  if (id == "crate") return rbody("Ящик", box("Сетка", {1, 1, 1}, woodCol, .85f), shapeBox({1, 1, 1}), 15, .7f, .1f);
  if (id == "rigid_brick") return rbody("Кирпич", box("Сетка", {.5f, .25f, .25f}, brickCol, .85f), shapeBox({.5f, .25f, .25f}), 2.5f, .7f, .05f);
  if (id == "plank") return rbody("Доска", box("Сетка", {2, .08f, .3f}, woodCol, .8f), shapeBox({2, .08f, .3f}), 4, .6f, .1f);
  if (id == "domino") return rbody("Домино", box("Сетка", {.1f, .8f, .4f}, {.95f, .95f, .92f, 1}, .3f), shapeBox({.1f, .8f, .4f}), .3f, .4f, .05f);
  if (id == "ice_block") return rbody("Ледяной блок", box("Сетка", {1, .5f, 1}, {.75f, .9f, 1, 1}, .05f), shapeBox({1, .5f, 1}), 8, .02f, .05f);
  if (id == "rigid_capsule") { s_colorIdx++; auto m = mesh("Сетка", 3, col); m->set("radius", Var::Float(.4f)); m->set("height", Var::Float(1.6f));
    return rbody("Твёрдая капсула", std::move(m), shape(2, {1, 1, 1}, .4f, 1.6f), 5, .6f, .2f); }
  if (id == "barrel") { auto m = mesh("Сетка", 4, {.45f, .3f, .2f, 1}, .7f); m->set("top_radius", Var::Float(.4f)); m->set("bottom_radius", Var::Float(.4f)); m->set("height", Var::Float(1.2f));
    return rbody("Бочка", std::move(m), shape(3, {1, 1, 1}, .4f, 1.2f), 20, .6f, .15f); }
  if (id == "bouncy_ball") { auto m = mesh("Сетка", 2, {.95f, .25f, .35f, 1}, .3f); m->set("radius", Var::Float(.3f)); m->set("height", Var::Float(.6f));
    auto b = rbody("Прыгучий мяч", std::move(m), shape(1, {1, 1, 1}, .3f), .3f, .8f, .9f); b->set("rolling_friction", Var::Float(.01f)); return b; }
  if (id == "heavy_ball") { auto m = mesh("Сетка", 2, {.55f, .56f, .6f, 1}, .2f); m->set("metallic", Var::Float(1));
    auto b = rbody("Тяжёлый шар", std::move(m), shape(1, {1, 1, 1}, .5f), 60, .5f, .05f); b->set("rolling_friction", Var::Float(.01f)); return b; }
  if (id == "static_ramp") { auto m = mesh("Сетка", 6, stoneCol, .85f); m->set("left_to_right", Var::Float(0)); m->set("size", Var::Vec3({4, 1.5f, 3}));
    return sbody("Горка", std::move(m), shape(4, {1, 1, 1}), .6f, 0); }
  if (id == "static_column") { auto m = mesh("Сетка", 4, stoneCol, .85f); m->set("height", Var::Float(3)); m->set("top_radius", Var::Float(.4f)); m->set("bottom_radius", Var::Float(.4f));
    auto b = sbody("Колонна", std::move(m), shape(3, {1, 1, 1}, .4f, 3), .8f, 0); for (auto& c : b->children) c->set("position", Var::Vec3({0, 1.5f, 0})); return b; }
  if (id == "trampoline") { auto m = box("Сетка", {3, .2f, 3}, {.2f, .55f, .95f, 1}, .4f); m->set("position", Var::Vec3({0, .1f, 0}));
    auto sh = shapeBox({3, .2f, 3}); sh->set("position", Var::Vec3({0, .1f, 0})); return sbody("Батут", std::move(m), std::move(sh), .8f, 1); }
  if (id == "ice_floor") { auto m = box("Сетка", {10, .2f, 10}, {.8f, .92f, 1, 1}, .04f); m->set("position", Var::Vec3({0, -.1f, 0}));
    auto sh = shapeBox({10, .2f, 10}); sh->set("position", Var::Vec3({0, -.1f, 0})); return sbody("Ледяной пол", std::move(m), std::move(sh), .02f, 0); }
  // ---- конструкции из физических кирпичиков (всё рассыпается от удара) ----
  if (id == "brick_wall") {   // кладка вперевязку: 6 кирпичей в ряд, 8 рядов, чётные ряды сдвинуты на полкирпича
    auto w = makeNode("Node3D", "Кирпичная стена"); const float L = .5f, H = .25f, D = .25f, gap = .002f; int k = 1;
    for (int row = 0; row < 8; row++) { bool odd = row % 2; float y = H * .5f + row * (H + gap); float x = -1.5f;
      int n = odd ? 7 : 6;
      for (int i = 0; i < n; i++) { float len = (odd && (i == 0 || i == n - 1)) ? L * .5f - gap : L - gap;
        auto b = rbody("Кирпич", box("Сетка", {len, H, D}, [&] { float f = .88f + .14f * ((k * 37) % 7) / 6.f; return vec4(brickCol.x * f, brickCol.y * f, brickCol.z * f, 1); }(), .85f), shapeBox({len, H, D}), 2.5f * len / L, .7f, .05f);
        b->name = "Кирпич" + std::to_string(k++); b->set("position", Var::Vec3({x + len * .5f + gap * .5f, y, 0})); x += len + gap; b->editorExpanded = false; w->add(std::move(b)); } }
    return w; }
  if (id == "domino_row") {
    auto r = makeNode("Node3D", "Ряд домино");
    for (int i = 0; i < 12; i++) { auto d = rbody("Домино", box("Сетка", {.1f, .8f, .4f}, {.95f, .95f, .92f, 1}, .3f), shapeBox({.1f, .8f, .4f}), .3f, .4f, .05f);
      d->name = "Домино" + std::to_string(i + 1); d->set("position", Var::Vec3({i * .45f, .4f, 0})); d->editorExpanded = false; r->add(std::move(d)); }
    return r; }
  if (id == "crate_pyramid") {
    auto r = makeNode("Node3D", "Пирамида ящиков"); int k = 1;
    for (int row = 0; row < 4; row++) for (int i = 0; i < 4 - row; i++) {
      auto b = rbody("Ящик", box("Сетка", {1, 1, 1}, woodCol, .85f), shapeBox({1, 1, 1}), 15, .7f, .1f);
      b->name = "Ящик" + std::to_string(k++); b->set("position", Var::Vec3({(i - (3 - row) * .5f) * 1.01f, .5f + row * 1.002f, 0})); b->editorExpanded = false; r->add(std::move(b)); }
    return r; }
  if (id == "brick_tower") {   // круглая башня: 10 колец по 8 кирпичей, кольца повёрнуты на полкирпича
    auto t = makeNode("Node3D", "Кирпичная башня"); const float R = .75f; int k = 1;
    for (int row = 0; row < 10; row++) for (int i = 0; i < 8; i++) { float a = (i + (row % 2) * .5f) * 2 * PI / 8;
      auto b = rbody("Кирпич", box("Сетка", {.5f, .25f, .25f}, brickCol, .85f), shapeBox({.5f, .25f, .25f}), 2.5f, .7f, .05f);
      b->name = "Кирпич" + std::to_string(k++); b->set("position", Var::Vec3({std::sin(a) * R, .125f + row * .252f, std::cos(a) * R})); b->set("rotation", Var::Vec3({0, a, 0}));
      b->editorExpanded = false; t->add(std::move(b)); }
    return t; }
  if (id == "plank_bridge") {   // мост из досок на двух опорах
    auto r = makeNode("Node3D", "Мост из досок");
    for (int s = -1; s <= 1; s += 2) { auto st = sbody("Опора", box("Сетка", {1, 1, 2}, stoneCol, .9f), shapeBox({1, 1, 2}), .8f, 0); st->set("position", Var::Vec3({s * 2.f, .5f, 0})); st->editorExpanded = false; r->add(std::move(st)); }
    for (int i = 0; i < 6; i++) { auto pl = rbody("Доска", box("Сетка", {5, .08f, .3f}, woodCol, .8f), shapeBox({5, .08f, .3f}), 4, .6f, .1f);
      pl->name = "Доска" + std::to_string(i + 1); pl->set("position", Var::Vec3({0, 1.04f, -.8f + i * .32f})); pl->editorExpanded = false; r->add(std::move(pl)); }
    return r; }
  // ---- суставы (кладутся в выделенное тело: «Тело A» — родитель) ----
  if (id == "j_pin") return makeNode("PinJoint3D", "Шарнир");
  if (id == "j_hinge") return makeNode("HingeJoint3D", "Петля");
  if (id == "j_slider") return makeNode("SliderJoint3D", "Ползун");
  if (id == "j_cone") return makeNode("ConeTwistJoint3D", "Конус");
  if (id == "j_fixed") return makeNode("FixedJoint3D", "Сварка");
  if (id == "j_spring") { auto j = makeNode("SpringJoint3D", "Пружина"); j->set("anchor_b", Var::Vec3({0, 2, 0})); j->set("spring_hz", Var::Float(2)); return j; }
  if (id == "j_6dof") return makeNode("Generic6DOFJoint3D", "Сустав 6 степеней");
  // ---- механизмы на суставах ----
  auto joint = [](const char* type, const char* name, vec3 pos, const std::string& nodeB = "", vec3 rot = {}) {
    auto j = makeNode(type, name); j->set("position", Var::Vec3(pos)); j->set("rotation", Var::Vec3(rot)); j->set("node_b", Var::Str(nodeB)); return j; };
  const vec4 metalCol{.55f, .57f, .6f, 1}, ropeCol{.55f, .45f, .3f, 1};
  auto metal = [&](std::unique_ptr<Node> m) { m->set("metallic", Var::Float(1)); m->set("roughness", Var::Float(.3f)); return m; };
  auto cyl = [&](const char* name, float r, float h, vec4 c) { auto m = mesh(name, 4, c, .5f); m->set("top_radius", Var::Float(r)); m->set("bottom_radius", Var::Float(r)); m->set("height", Var::Float(h)); return m; };
  auto ball = [&](const char* name, float r, vec4 c) { auto m = mesh(name, 2, c, .3f); m->set("radius", Var::Float(r)); m->set("height", Var::Float(r * 2)); return m; };
  if (id == "pendulum") {   // шар на жёстком стержне, петля к миру в точке подвеса
    auto r = makeNode("Node3D", "Маятник");
    auto post = sbody("Подвес", box("Сетка", {.3f, .3f, .3f}, metalCol, .4f), shapeBox({.3f, .3f, .3f}), .5f, 0); post->set("position", Var::Vec3({0, 4, 0})); r->add(std::move(post));
    auto b = rbody("Груз", metal(ball("Сетка", .3f, metalCol)), shape(1, {1, 1, 1}, .3f), 10, .5f, .1f);
    auto rod = cyl("Стержень", .03f, 2.7f, metalCol); rod->set("position", Var::Vec3({0, 1.35f, 0})); b->add(std::move(rod));
    b->set("position", Var::Vec3({1.9f, 2.1f, 0})); b->set("rotation", Var::Vec3({0, 0, .785f})); b->set("angular_damp", Var::Float(0)); b->set("linear_damp", Var::Float(0));
    b->add(joint("HingeJoint3D", "Петля", {0, 2.7f, 0})); r->add(std::move(b)); return r; }
  if (id == "chain") {   // 12 звеньев-капсул на шарнирах, верхнее подвешено к миру
    auto r = makeNode("Node3D", "Цепь");
    for (int i = 0; i < 12; i++) { auto m = metal(mesh("Сетка", 3, metalCol)); m->set("radius", Var::Float(.06f)); m->set("height", Var::Float(.4f));
      auto l = rbody("Звено", std::move(m), shape(2, {1, 1, 1}, .06f, .4f), 1, .5f, 0); l->name = "Звено" + std::to_string(i + 1);
      l->set("position", Var::Vec3({0, 6 - .17f - i * .34f, 0}));
      l->add(joint("PinJoint3D", "Шарнир", {0, .17f, 0}, i ? "../../Звено" + std::to_string(i) : "")); l->editorExpanded = false; r->add(std::move(l)); }
    return r; }
  if (id == "rope_bridge") {   // доски на петлях друг к другу, крайние — к опорам
    auto r = makeNode("Node3D", "Верёвочный мост"); const int N = 12; const float W = .5f, span = N * W;
    for (int s = -1; s <= 1; s += 2) { auto st = sbody("Опора", box("Сетка", {1, 2, 2.4f}, stoneCol, .9f), shapeBox({1, 2, 2.4f}), .8f, 0); st->set("position", Var::Vec3({s * (span * .5f + .5f), 1, 0})); st->editorExpanded = false; r->add(std::move(st)); }
    for (int i = 0; i < N; i++) { auto p = rbody("Доска", box("Сетка", {W - .04f, .06f, 1.6f}, woodCol, .8f), shapeBox({W - .04f, .06f, 1.6f}), 3, .8f, 0); p->name = "Доска" + std::to_string(i + 1);
      p->set("position", Var::Vec3({-span * .5f + W * (i + .5f), 1.97f, 0}));
      p->add(joint("HingeJoint3D", "Петля", {-W * .5f, 0, 0}, i ? "../../Доска" + std::to_string(i) : ""));
      if (i == N - 1) p->add(joint("HingeJoint3D", "Петля к опоре", {W * .5f, 0, 0}));
      p->editorExpanded = false; r->add(std::move(p)); }
    return r; }
  if (id == "hinged_door") {   // дверь на вертикальной петле с доводчиком
    auto r = makeNode("Node3D", "Дверь на петлях");
    auto fr = sbody("Косяк", box("Сетка", {.15f, 2.3f, .15f}, woodCol, .8f), shapeBox({.15f, 2.3f, .15f}), .6f, 0); fr->set("position", Var::Vec3({-.6f, 1.15f, 0})); r->add(std::move(fr));
    auto d = rbody("Дверь", box("Сетка", {1, 2.1f, .06f}, {.55f, .38f, .22f, 1}, .7f), shapeBox({1, 2.1f, .06f}), 20, .5f, 0); d->set("position", Var::Vec3({0, 1.07f, 0}));
    auto j = joint("HingeJoint3D", "Петля", {-.5f, 0, 0}, "", {-PI / 2, 0, 0}); j->set("use_limit", Var::Bool(true)); j->set("lower_limit", Var::Float(-1.9f)); j->set("upper_limit", Var::Float(1.9f));
    j->set("spring_enabled", Var::Bool(true)); j->set("spring_hz", Var::Float(.6f)); j->set("spring_damping", Var::Float(1)); d->add(std::move(j)); r->add(std::move(d)); return r; }
  if (id == "seesaw") {
    auto r = makeNode("Node3D", "Качели-балансир");
    auto base = sbody("Опора", mesh("Сетка", 6, stoneCol, .85f), shapeBox({.6f, .6f, .6f}), .8f, 0); base->set("position", Var::Vec3({0, .3f, 0})); base->children[0]->set("size", Var::Vec3({.6f, .6f, .6f})); r->add(std::move(base));
    auto p = rbody("Доска", box("Сетка", {5, .12f, .6f}, woodCol, .8f), shapeBox({5, .12f, .6f}), 15, .8f, 0); p->set("position", Var::Vec3({0, .66f, 0}));
    auto j = joint("HingeJoint3D", "Ось", {0, -.06f, 0}); j->set("use_limit", Var::Bool(true)); j->set("lower_limit", Var::Float(-.4f)); j->set("upper_limit", Var::Float(.4f)); p->add(std::move(j)); r->add(std::move(p)); return r; }
  if (id == "windmill") {   // лопасти на петле с мотором: толкают всё, что рядом
    auto r = makeNode("Node3D", "Вертушка с мотором");
    auto post = sbody("Столб", cyl("Сетка", .15f, 4, stoneCol), shape(3, {1, 1, 1}, .15f, 4), .6f, 0); post->set("position", Var::Vec3({0, 2, 0})); r->add(std::move(post));
    auto bl = rbody("Лопасти", box("Сетка", {4, .3f, .1f}, {.9f, .3f, .25f, 1}, .5f), shapeBox({4, .3f, .1f}), 30, .5f, .2f);
    { auto b2 = box("Лопасть 2", {.3f, 4, .1f}, {.9f, .3f, .25f, 1}, .5f); bl->add(std::move(b2)); auto s2 = shapeBox({.3f, 4, .1f}); bl->add(std::move(s2)); }
    bl->set("position", Var::Vec3({0, 3.6f, .25f}));
    auto j = joint("HingeJoint3D", "Мотор", {}); j->set("motor_enabled", Var::Bool(true)); j->set("motor_target_velocity", Var::Float(PI * .6f)); j->set("motor_max_force", Var::Float(5000)); bl->add(std::move(j)); r->add(std::move(bl)); return r; }
  if (id == "spring_platform") {   // площадка на вертикальном ползуне с пружиной
    auto r = makeNode("Node3D", "Площадка на пружине");
    auto p = rbody("Площадка", box("Сетка", {2, .2f, 2}, {.3f, .7f, .45f, 1}, .5f), shapeBox({2, .2f, 2}), 30, .8f, 0); p->set("position", Var::Vec3({0, 1, 0}));
    auto j = joint("SliderJoint3D", "Пружина", {}, "", {0, 0, PI / 2}); j->set("use_limit", Var::Bool(true)); j->set("lower_limit", Var::Float(-.8f)); j->set("upper_limit", Var::Float(.5f));
    j->set("spring_enabled", Var::Bool(true)); j->set("spring_hz", Var::Float(1.5f)); j->set("spring_damping", Var::Float(.25f)); p->add(std::move(j)); r->add(std::move(p)); return r; }
  if (id == "wrecking_ball") {   // тяжёлый шар на тросе: трос — «пружина» без частоты, только «Не длиннее»
    auto r = makeNode("Node3D", "Шар-таран");
    auto b = rbody("Шар", metal(ball("Сетка", .7f, {.2f, .2f, .22f, 1})), shape(1, {1, 1, 1}, .7f), 400, .4f, .05f); b->set("position", Var::Vec3({-4.5f, 7, 0}));
    auto j = joint("SpringJoint3D", "Трос", {0, .7f, 0}); j->set("anchor_b", Var::Vec3({4.5f, 4.3f, 0})); j->set("max_length", Var::Float(6.2f)); b->add(std::move(j)); r->add(std::move(b));
    auto hook = box("Крюк", {.3f, .3f, .3f}, metalCol, .4f); hook->set("position", Var::Vec3({0, 12, 0})); r->add(std::move(hook)); return r; }
  if (id == "newton_cradle") {   // 5 шаров на стержнях, упругость 1: удар передаётся по цепочке
    auto r = makeNode("Node3D", "Колыбель Ньютона"); const float R = .2f, L = 1.5f, top = 2.2f;
    auto bar = box("Перекладина", {2.4f, .06f, .06f}, metalCol, .3f); bar->set("position", Var::Vec3({0, top, 0})); r->add(std::move(bar));
    for (int i = 0; i < 5; i++) { auto b = rbody("Шар", metal(ball("Сетка", R, {.8f, .8f, .82f, 1})), shape(1, {1, 1, 1}, R), 1, 0, 1);
      b->name = "Шар" + std::to_string(i + 1); b->set("linear_damp", Var::Float(0)); b->set("angular_damp", Var::Float(0)); b->set("can_sleep", Var::Bool(false));
      float x = (i - 2) * R * 2.001f; vec3 pos{x, top - L, 0};
      if (i == 0) { float a = .6f; pos = {x - std::sin(a) * L, top - std::cos(a) * L, 0}; b->set("rotation", Var::Vec3({0, 0, -a})); }
      b->set("position", Var::Vec3(pos));
      auto rod = cyl("Нить", .01f, L, {.85f, .85f, .85f, 1}); rod->set("position", Var::Vec3({0, L * .5f, 0})); b->add(std::move(rod));
      b->add(joint("HingeJoint3D", "Подвес", {0, L, 0})); b->editorExpanded = false; r->add(std::move(b)); }
    return r; }
  if (id == "ragdoll") {   // тряпичная кукла: 10 капсул на конусных шарнирах (плечи, бёдра) и петлях (локти, колени)
    auto r = makeNode("Node3D", "Тряпичная кукла"); const vec4 skin{.85f, .68f, .55f, 1}, cloth{.25f, .42f, .7f, 1};
    auto part = [&](const char* name, vec3 pos, float rad, float len, vec4 c, float mass, bool horiz = false) {
      auto m = mesh("Сетка", 3, c, .7f); m->set("radius", Var::Float(rad)); m->set("height", Var::Float(len));
      auto b = rbody(name, std::move(m), shape(2, {1, 1, 1}, rad, len), mass, .7f, 0); b->set("position", Var::Vec3(pos)); if (horiz) b->set("rotation", Var::Vec3({0, 0, PI / 2})); b->editorExpanded = false; return b; };
    const float Y = 2;
    auto torso = part("Туловище", {0, Y, 0}, .2f, .75f, cloth, 20); Node* t = r->add(std::move(torso));
    auto head = part("Голова", {0, Y + .62f, 0}, .14f, .3f, skin, 5); { auto j = joint("ConeTwistJoint3D", "Шея", {0, -.18f, 0}, "../../Туловище", {0, 0, -PI / 2}); j->set("swing_span", Var::Float(.6f)); j->set("twist_span", Var::Float(.8f)); head->add(std::move(j)); } r->add(std::move(head));
    for (int s = -1; s <= 1; s += 2) { std::string side = s < 0 ? " Л" : " П";
      auto ua = part(("Плечо" + side).c_str(), {s * .44f, Y + .27f, 0}, .07f, .38f, cloth, 2.5f, true);
      { auto j = joint("ConeTwistJoint3D", "Плечевой сустав", {0, s * .2f, 0}, "../../Туловище", {0, 0, s < 0 ? PI / 2 : -PI / 2}); j->set("swing_span", Var::Float(1.4f)); ua->add(std::move(j)); } r->add(std::move(ua));
      auto la = part(("Предплечье" + side).c_str(), {s * .84f, Y + .27f, 0}, .06f, .38f, skin, 1.8f, true);
      { auto j = joint("HingeJoint3D", "Локоть", {0, s * .2f, 0}, "../../Плечо" + side); j->set("use_limit", Var::Bool(true)); j->set("lower_limit", Var::Float(s < 0 ? -2.4f : 0)); j->set("upper_limit", Var::Float(s < 0 ? 0 : 2.4f)); la->add(std::move(j)); } r->add(std::move(la));
      auto th = part(("Бедро" + side).c_str(), {s * .12f, Y - .65f, 0}, .09f, .46f, {.2f, .22f, .28f, 1}, 7);
      { auto j = joint("ConeTwistJoint3D", "Тазобедренный сустав", {0, .25f, 0}, "../../Туловище", {0, 0, -PI / 2}); j->set("swing_span", Var::Float(1)); j->set("twist_span", Var::Float(.4f)); th->add(std::move(j)); } r->add(std::move(th));
      auto sh = part(("Голень" + side).c_str(), {s * .12f, Y - 1.15f, 0}, .08f, .46f, {.2f, .22f, .28f, 1}, 4);
      { auto j = joint("HingeJoint3D", "Колено", {0, .25f, 0}, "../../Бедро" + side, {0, PI / 2, 0}); j->set("use_limit", Var::Bool(true)); j->set("lower_limit", Var::Float(0)); j->set("upper_limit", Var::Float(2.4f)); sh->add(std::move(j)); } r->add(std::move(sh)); }
    (void)t; return r; }
  // ---- транспорт ----
  if (id == "car") {   // кузов-машина, 4 колеса (передние — рулевые), управление W/A/S/D, пробел — тормоз
    auto car = makeNode("VehicleBody3D", "Машина"); car->set("mass", Var::Float(1200)); car->set("position", Var::Vec3({0, .9f, 0})); s_colorIdx++;
    auto body = box("Кузов", {1.8f, .55f, 4.2f}, col, .35f); body->set("metallic", Var::Float(.6f)); car->add(std::move(body));
    auto cab = box("Кабина", {1.6f, .5f, 2}, {.12f, .14f, .17f, 1}, .1f); cab->set("position", Var::Vec3({0, .5f, .2f})); car->add(std::move(cab));
    auto sh = shapeBox({1.8f, .55f, 4.2f}); car->add(std::move(sh)); auto sh2 = shapeBox({1.6f, .5f, 2}); sh2->set("position", Var::Vec3({0, .5f, .2f})); car->add(std::move(sh2));
    for (int i = 0; i < 4; i++) { bool front = i < 2; float sx = i % 2 ? .85f : -.85f;
      auto w = makeNode("VehicleWheel3D", std::string(front ? "Колесо переднее" : "Колесо заднее") + (i % 2 ? " П" : " Л"));
      w->set("position", Var::Vec3({sx, -.3f, front ? -1.35f : 1.35f})); w->set("wheel_radius", Var::Float(.38f)); w->set("use_as_steering", Var::Bool(front));
      w->set("use_as_traction", Var::Bool(!front)); w->set("friction_slip", Var::Float(1.4f));
      auto t = mesh("Шина", 4, {.08f, .08f, .09f, 1}, .9f); t->set("top_radius", Var::Float(.38f)); t->set("bottom_radius", Var::Float(.38f)); t->set("height", Var::Float(.26f)); t->set("rotation", Var::Vec3({0, 0, PI / 2}));
      w->add(std::move(t)); w->editorExpanded = false; car->add(std::move(w)); }
    car->add(makeNode("VehicleController", "Управление машиной"));
    auto arm = makeNode("SpringArm3D", "Камера сзади"); arm->set("position", Var::Vec3({0, 1.2f, 0})); arm->set("rotation", Var::Vec3({-.25f, 0, 0})); arm->set("spring_length", Var::Float(7));
    auto cam = makeNode("Camera3D", "Камера"); cam->set("current", Var::Bool(true)); arm->add(std::move(cam)); car->add(std::move(arm));
    car->groups.push_back("игрок"); return car; }
  // ---- игрок ----
  if (id == "player_fp" || id == "player_tp" || id == "player_platformer") {
    int mode = id == "player_fp" ? 0 : id == "player_tp" ? 1 : 3;
    auto p = makeNode("CharacterBody3D", "Игрок"); p->set("position", Var::Vec3({0, 1, 0})); p->groups.push_back("игрок");
    auto body = mesh("Тело", 3, {.3f, .55f, .95f, 1}, .5f); body->set("radius", Var::Float(.4f)); body->set("height", Var::Float(1.8f)); if (mode == 0) body->set("visible", Var::Bool(false));
    p->add(std::move(body)); p->add(shape(2, {1, 1, 1}, .4f, 1.8f));
    auto cc = makeNode("CharacterController3D", "Управление"); cc->set("mode", Var::Int(mode)); if (mode == 3) { cc->set("mouse_look", Var::Bool(false)); cc->set("capture_mouse", Var::Bool(false)); cc->set("max_jumps", Var::Int(2)); }
    p->add(std::move(cc)); p->add(makeNode("Health", "Здоровье"));
    if (mode == 0) { auto cam = makeNode("Camera3D", "Камера"); cam->set("position", Var::Vec3({0, .65f, 0})); cam->set("current", Var::Bool(true)); p->add(std::move(cam)); }
    else if (mode == 1) { auto arm = makeNode("SpringArm3D", "Камера сзади"); arm->set("position", Var::Vec3({0, .6f, 0})); arm->set("rotation", Var::Vec3({-.3f, 0, 0})); arm->set("spring_length", Var::Float(4.5f));
      auto cam = makeNode("Camera3D", "Камера"); cam->set("current", Var::Bool(true)); arm->add(std::move(cam)); p->add(std::move(arm)); }
    else { auto cam = makeNode("Camera3D", "Камера сбоку"); cam->set("position", Var::Vec3({0, 1.5f, 12})); cam->set("current", Var::Bool(true)); p->add(std::move(cam)); }
    return p; }
  // ---- игровые зоны (Area3D + компонент) ----
  auto zone = [&](const char* name, vec3 size) { auto a = makeNode("Area3D", name); a->add(shapeBox(size)); return a; };
  if (id == "coin") { auto a = zone("Монета", {.8f, .8f, .8f}); a->set("position", Var::Vec3({0, 1, 0}));
    auto m = mesh("Сетка", 4, {1, .78f, .2f, 1}, .25f); m->set("metallic", Var::Float(1)); m->set("top_radius", Var::Float(.35f)); m->set("bottom_radius", Var::Float(.35f)); m->set("height", Var::Float(.07f)); m->set("rotation", Var::Vec3({PI / 2, 0, 0}));
    a->add(std::move(m)); auto rot = makeNode("Rotator3D", "Вращение"); a->add(std::move(rot)); a->add(makeNode("Pickup", "Подбираемое")); return a; }
  if (id == "medkit") { auto a = zone("Аптечка", {.8f, .8f, .8f}); a->set("position", Var::Vec3({0, .3f, 0}));
    a->add(box("Сетка", {.6f, .4f, .4f}, {.95f, .95f, .95f, 1}, .5f)); auto cr = box("Крест", {.3f, .1f, .42f}, {.9f, .15f, .15f, 1}, .5f); cr->set("position", Var::Vec3({0, .16f, 0})); a->add(std::move(cr));
    auto pk = makeNode("Pickup", "Подбираемое"); pk->set("variable", Var::Str("")); pk->set("heal", Var::Float(25)); pk->set("after", Var::Int(1)); pk->set("respawn_time", Var::Float(20)); a->add(std::move(pk)); return a; }
  if (id == "key_item") { auto a = zone("Ключ", {.8f, .8f, .8f}); a->set("position", Var::Vec3({0, 1, 0}));
    auto t = mesh("Кольцо", 7, {1, .85f, .3f, 1}, .25f); t->set("metallic", Var::Float(1)); t->set("inner_radius", Var::Float(.12f)); t->set("outer_radius", Var::Float(.18f)); t->set("rotation", Var::Vec3({PI / 2, 0, 0})); t->set("position", Var::Vec3({0, .18f, 0})); a->add(std::move(t));
    auto st = box("Стержень", {.05f, .35f, .05f}, {1, .85f, .3f, 1}, .25f); st->set("metallic", Var::Float(1)); st->set("position", Var::Vec3({0, -.1f, 0})); a->add(std::move(st));
    a->add(makeNode("Rotator3D", "Вращение")); auto pk = makeNode("Pickup", "Подбираемое"); pk->set("variable", Var::Str("ключи")); a->add(std::move(pk)); return a; }
  if (id == "lava") { auto a = zone("Лава", {6, 1, 6}); a->children[0]->set("position", Var::Vec3({0, .3f, 0}));
    auto m = mesh("Сетка", 5, {1, .35f, .05f, 1}, .9f); m->set("plane_size", Var::Vec2(6, 6)); m->set("emission", Var::Color({1, .3f, .02f, 1})); m->set("emission_energy", Var::Float(3)); a->add(std::move(m));
    auto dz = makeNode("DamageZone", "Урон"); dz->set("damage", Var::Float(25)); dz->set("knockback", Var::Vec3({0, 6, 0})); a->add(std::move(dz)); return a; }
  if (id == "spikes") { auto a = zone("Шипы", {2, .6f, 2}); a->children[0]->set("position", Var::Vec3({0, .3f, 0}));
    for (int i = 0; i < 16; i++) { auto c = mesh("Шип", 4, metalCol, .3f); c->set("top_radius", Var::Float(0)); c->set("bottom_radius", Var::Float(.12f)); c->set("height", Var::Float(.5f)); c->set("metallic", Var::Float(1));
      c->set("position", Var::Vec3({-.75f + (i % 4) * .5f, .25f, -.75f + (i / 4) * .5f})); a->add(std::move(c)); }
    auto dz = makeNode("DamageZone", "Урон"); dz->set("mode", Var::Int(0)); dz->set("damage", Var::Float(34)); dz->set("knockback", Var::Vec3({0, 8, 0})); a->add(std::move(dz)); return a; }
  if (id == "water_pool") {   // вода, в которой тела плавают: зона с жидкостью + водная гладь на уровне поверхности
    auto a = zone("Водоём", {10, 3, 10}); a->set("position", Var::Vec3({0, -1.5f, 0}));
    a->set("fluid_enabled", Var::Bool(true)); a->set("fluid_surface", Var::Float(1.5f)); a->set("damp_override", Var::Bool(false));
    auto w = buildRaw("water"); w->set("plane_size", Var::Vec2(10, 10)); w->set("position", Var::Vec3({0, 1.5f, 0})); a->add(std::move(w)); return a; }
  if (id == "wind_zone") { auto a = zone("Ветер", {6, 6, 6}); a->set("position", Var::Vec3({0, 3, 0})); a->set("flow_enabled", Var::Bool(true)); a->set("flow_velocity", Var::Vec3({8, 0, 0})); a->set("flow_strength", Var::Float(1.5f));
    auto fx2 = buildRaw("fx_dust"); fx2->set("emission_box", Var::Vec3({3, 3, 3})); fx2->set("gravity", Var::Vec3({8, 0, 0})); a->add(std::move(fx2)); return a; }
  if (id == "antigravity") { auto a = zone("Антигравитация", {6, 8, 6}); a->set("position", Var::Vec3({0, 4, 0})); a->set("gravity_space_override", Var::Int(2)); a->set("gravity", Var::Float(1.5f)); a->set("gravity_direction", Var::Vec3({0, 1, 0}));
    a->set("damp_override", Var::Bool(true)); a->set("linear_damp", Var::Float(.6f)); return a; }
  if (id == "teleporter") { auto a = zone("Телепорт", {1.6f, 2.4f, .6f}); a->set("position", Var::Vec3({0, 1.2f, 0}));
    auto ring = mesh("Рамка", 7, {.55f, .35f, 1, 1}, .2f); ring->set("inner_radius", Var::Float(1)); ring->set("outer_radius", Var::Float(1.15f)); ring->set("rotation", Var::Vec3({PI / 2, 0, 0}));
    ring->set("emission", Var::Color({.5f, .3f, 1, 1})); ring->set("emission_energy", Var::Float(4)); a->add(std::move(ring));
    auto tp = makeNode("Teleporter", "Телепорт"); tp->set("target", Var::Str("../Выход")); a->add(std::move(tp));
    auto mk = makeNode("Marker3D", "Выход"); mk->set("position", Var::Vec3({0, 0, -8})); a->add(std::move(mk)); return a; }
  if (id == "jump_pad") { auto a = zone("Прыжковая площадка", {1.6f, .6f, 1.6f}); a->children[0]->set("position", Var::Vec3({0, .3f, 0}));
    auto d = mesh("Сетка", 4, {.2f, 1, .55f, 1}, .3f); d->set("top_radius", Var::Float(.8f)); d->set("bottom_radius", Var::Float(.85f)); d->set("height", Var::Float(.12f)); d->set("position", Var::Vec3({0, .06f, 0}));
    d->set("emission", Var::Color({.2f, 1, .55f, 1})); d->set("emission_energy", Var::Float(2)); a->add(std::move(d)); a->add(makeNode("JumpPad", "Подброс")); return a; }
  if (id == "finish") { auto a = zone("Финиш", {3, 3, 1}); a->set("position", Var::Vec3({0, 1.5f, 0}));
    auto fl = box("Флаг", {1.2f, .8f, .02f}, {.95f, .95f, .95f, 1}, .6f); fl->set("position", Var::Vec3({.6f, 1, 0})); a->add(std::move(fl));
    auto pole = cyl("Флагшток", .04f, 3, metalCol); a->add(std::move(pole)); a->add(makeNode("SceneChanger", "Следующая сцена")); return a; }
  if (id == "explosion") { auto e = makeNode("RadialImpulse3D", "Взрыв"); e->set("damage", Var::Float(50)); auto fxn = buildRaw("fx_explosion"); e->add(std::move(fxn)); return e; }
  // ---- компоненты (в выделенный объект) ----
  if (id == "c_character") return makeNode("CharacterController3D", "Управление персонажем");
  if (id == "c_vehicle") return makeNode("VehicleController", "Управление машиной");
  if (id == "c_health") return makeNode("Health", "Здоровье");
  if (id == "c_damage") return makeNode("DamageZone", "Зона урона");
  if (id == "c_pickup") return makeNode("Pickup", "Подбираемое");
  if (id == "c_teleport") return makeNode("Teleporter", "Телепорт");
  if (id == "c_jumppad") return makeNode("JumpPad", "Подброс");
  if (id == "c_scene") return makeNode("SceneChanger", "Переход на сцену");
  if (id == "vehicle_body") { auto v = makeNode("VehicleBody3D", "Машина (пустая)"); v->set("mass", Var::Float(1200)); v->add(shapeBox({1.8f, .6f, 4})); return v; }
  if (id == "vehicle_wheel") return makeNode("VehicleWheel3D", "Колесо");
  return nullptr;
}

// составные объекты (тело + сетка + форма) в «Иерархии» свёрнуты — дерево остаётся коротким
static std::unique_ptr<Node> build(const std::string& id) { auto n = buildRaw(id); if (n && !n->children.empty() && n->type != "Path3D") n->editorExpanded = false; return n; }

std::unique_ptr<Node> buildPart(const std::string& id) { return build(id); }

const std::vector<QuickItem>& quickItems() {
  // описание — подсказка при наведении; tags — дополнительные слова для поиска (синонимы, английские имена классов)
  static const std::vector<QuickItem> v = {
    // фигуры
    {"cube", "PrimCube", "Куб", "Фигуры", "Основа для стен, ступеней, платформ и ящиков.", "коробка блок кирпич box cube"},
    {"sphere", "PrimSphere", "Сфера", "Фигуры", "Шар. Удобно проверять материалы: металл, глянец, свечение.", "шар мяч sphere ball"},
    {"capsule", "PrimCapsule", "Капсула", "Фигуры", "Капсула высотой 2 м.", "персонаж человек capsule"},
    {"cylinder", "PrimCylinder", "Цилиндр", "Фигуры", "Цилиндр высотой 2 м: колонны, бочки, столбы.", "колонна бочка столб cylinder"},
    {"cone", "PrimCone", "Конус", "Фигуры", "Конус: крыши башен, ёлки, дорожные конусы, наконечники.", "конус шпиль cone"},
    {"plane", "PrimPlane", "Плоскость", "Фигуры", "Плоскость 10×10 м: пол, земля, площадка.", "пол земля площадка plane"},
    {"quad", "PrimQuad", "Квадрат", "Фигуры", "Вертикальный квадрат 1×1 м (видно с обеих сторон): экраны, таблички, плакаты.", "квадрат экран табличка quad"},
    {"torus", "PrimTorus", "Тор", "Фигуры", "Тор (бублик): кольца, шины, украшения.", "кольцо бублик шина torus"},
    {"prism", "PrimPrism", "Призма", "Фигуры", "Треугольная призма: крыши, клинья.", "крыша клин prism"},
    {"ramp", "PrimRamp", "Пандус", "Фигуры", "Наклонная плоскость 2×1×2 м: въезды, горки, скаты.", "пандус скат горка клин ramp wedge"},
    {"stairs", "PrimStairs", "Лестница", "Фигуры", "Лестница из 8 ступеней (число ступеней меняется). Для столкновений — форма «По сетке модели».", "лестница ступени stairs steps"},
    {"tube", "PrimTube", "Труба", "Фигуры", "Полый цилиндр: трубы, колодцы, башни, кольца.", "труба колодец полый pipe tube"},
    {"arch", "PrimArch", "Арка", "Фигуры", "Арка с полукруглым проёмом: ворота, двери, мосты, окна.", "арка ворота проём мост arch"},
    {"dome", "PrimDome", "Полусфера", "Фигуры", "Купол: крыши, укрытия, планетарии.", "купол полусфера dome hemisphere"},
    {"rock", "PrimRock", "Скала", "Фигуры", "Процедурная скала из сотен тысяч треугольников: вдали сама упрощается.", "камень валун скала rock"},
    {"glass", "PrimGlass", "Стекло", "Фигуры", "Стеклянная панель 2×2 м с преломлением: окна, витрины.", "окно витрина прозрачный glass"},
    {"water", "PrimWater", "Вода", "Фигуры", "Водная гладь 8×8 м: рябь, преломление, глубина.", "озеро пруд бассейн море water"},
    {"mirror", "PrimMirror", "Зеркало", "Фигуры", "Гладкий металл 2×2 м: отражает сцену (лучше с SSR или трассировкой в «Окружении»).", "зеркало отражение mirror"},
    {"model", "MeshInstance3D", "Модель из файла", "Фигуры", "Пустая модель: выберите файл (glTF, FBX, OBJ, DAE, 3DS, BLEND… — около 70 форматов) в «Инспекторе».", "модель файл импорт fbx obj gltf model"},
    {"label3d", "Label3D", "Текст 3D", "Фигуры", "Надпись в мире, всегда смотрит на камеру: имена, таблички, подсказки.", "текст надпись табличка label3d text"},
    {"sprite3d", "Sprite3D", "Картинка 3D", "Фигуры", "Картинка в мире, повёрнутая к камере: иконки, листья, 2,5D-персонажи.", "спрайт картинка billboard sprite3d"},
    {"brick", "PrimCube", "Кирпич", "Фигуры", "Кирпич 0,5×0,25×0,25 м (только сетка).", "кирпич блок brick"},
    {"beam", "PrimCube", "Балка", "Фигуры", "Деревянная балка 4 м: перекрытия, заборы, каркасы.", "балка брус бревно beam"},
    {"slab", "PrimCube", "Плита", "Фигуры", "Бетонная плита 2×2 м: перекрытия, ступени, площадки.", "плита бетон перекрытие slab"},
    {"pillar", "PrimCube", "Столб", "Фигуры", "Квадратный столб 3 м.", "столб опора колонна pillar"},
    {"tile", "PrimPlane", "Плитка", "Фигуры", "Тонкая плитка 1×1 м: полы, дорожки, шахматная доска.", "плитка пол дорожка tile"},
    {"pyramid", "PrimCone", "Пирамида", "Фигуры", "Четырёхгранная пирамида высотой 1 м.", "пирамида pyramid"},
    {"hex", "PrimCylinder", "Шестигранник", "Фигуры", "Шестигранная призма: соты, гайки, плиты, острова.", "шестигранник соты гайка hex"},
    {"disc", "PrimCylinder", "Диск", "Фигуры", "Плоский диск радиусом 1 м: пьедесталы, монеты, колёса.", "диск круг монета колесо disc"},
    {"ring", "PrimTorus", "Кольцо", "Фигуры", "Тонкое кольцо радиусом 1 м: обручи, порталы, мишени.", "кольцо обруч ring hoop"},
    // физика
    {"floor", "StaticBody3D", "Пол", "Физика", "Неподвижный пол 30×30 м со столкновениями.", "земля основа staticbody floor ground"},
    {"wall", "StaticBody3D", "Стена", "Физика", "Неподвижная стена 4×2,5 м со столкновениями.", "преграда забор staticbody wall"},
    {"static_body", "StaticBody3D", "Статичное тело", "Физика", "Неподвижное тело: куб со столкновениями. Сетку и форму можно заменить.", "статичное неподвижное staticbody"},
    {"rigid_body", "RigidBody3D", "Твёрдое тело", "Физика", "Куб, который падает, сталкивается и отскакивает сам.", "физика падает rigidbody"},
    {"rigid_sphere", "RigidBody3D", "Твёрдый шар", "Физика", "Шар, который катится и отскакивает.", "физика шар катится rigidbody sphere"},
    {"character", "CharacterBody3D", "Персонаж", "Физика", "Тело персонажа (капсула со столкновениями) без управления: двигайте скриптом (velocity + move_and_slide()) или «Следованием».", "игрок враг нпс characterbody"},
    {"animatable", "AnimatableBody3D", "Движущееся тело", "Физика", "Тело для лифтов, дверей и платформ: стоящие на нём персонажи едут вместе с ним.", "лифт дверь платформа animatablebody kinematic"},
    {"platform", "AnimatableBody3D", "Движущаяся платформа", "Физика", "Платформа 3×3 м, которая ездит вверх-вниз («Качание»). Персонажи едут на ней.", "лифт платформа подъёмник platform elevator"},
    {"crate", "RigidBody3D", "Ящик", "Физика", "Деревянный ящик 1 м, 15 кг: падает, кувыркается, толкается.", "ящик коробка crate box"},
    {"rigid_brick", "RigidBody3D", "Физический кирпич", "Физика", "Кирпич 2,5 кг со столкновениями: из него строят стены и башни.", "кирпич физика brick"},
    {"plank", "RigidBody3D", "Доска", "Физика", "Доска 2 м, 4 кг: качели, мостики, рычаги.", "доска рычаг plank"},
    {"domino", "RigidBody3D", "Домино", "Физика", "Костяшка домино: поставьте рядом несколько и толкните первую.", "домино костяшка domino"},
    {"barrel", "RigidBody3D", "Бочка", "Физика", "Бочка 20 кг: катится на боку, стоит на торце.", "бочка барабан barrel"},
    {"rigid_capsule", "RigidBody3D", "Твёрдая капсула", "Физика", "Капсула 5 кг: катится и падает на бок.", "капсула физика capsule"},
    {"bouncy_ball", "RigidBody3D", "Прыгучий мяч", "Физика", "Лёгкий мяч с упругостью 0,9: высоко отскакивает.", "мяч прыгучий упругий bouncy ball"},
    {"heavy_ball", "RigidBody3D", "Тяжёлый шар", "Физика", "Металлический шар 60 кг: сносит стены и пирамиды.", "шар ядро боулинг тяжёлый heavy ball"},
    {"ice_block", "RigidBody3D", "Ледяной блок", "Физика", "Блок почти без трения: скользит далеко.", "лёд скольжение ice"},
    {"static_ramp", "StaticBody3D", "Горка", "Физика", "Неподвижный скат 4×1,5×3 м со столкновениями по сетке: по нему катятся шары и бочки.", "горка скат пандус ramp slope"},
    {"static_column", "StaticBody3D", "Колонна", "Физика", "Неподвижная колонна 3 м со столкновениями.", "колонна столб опора column"},
    {"trampoline", "StaticBody3D", "Батут", "Физика", "Площадка 3×3 м с упругостью 1: всё, что падает, отскакивает.", "батут пружина отскок trampoline"},
    {"ice_floor", "StaticBody3D", "Ледяной пол", "Физика", "Пол 10×10 м почти без трения.", "лёд каток скользко ice floor"},
    {"area", "Area3D", "Зона-триггер", "Физика", "Невидимая зона: сигналы body_entered / body_exited. Двери, ловушки, финиш.", "триггер область датчик area trigger"},
    {"shape_box", "CollisionShape3D", "Форма: коробка", "Физика", "Форма столкновений для выделенного тела.", "коллайдер форма collisionshape box"},
    {"shape_sphere", "CollisionShape3D", "Форма: сфера", "Физика", "Форма столкновений для выделенного тела.", "коллайдер форма collisionshape sphere"},
    {"shape_capsule", "CollisionShape3D", "Форма: капсула", "Физика", "Форма столкновений для выделенного тела (персонажи).", "коллайдер форма collisionshape capsule"},
    {"shape_cylinder", "CollisionShape3D", "Форма: цилиндр", "Физика", "Форма столкновений для выделенного тела.", "коллайдер форма collisionshape cylinder"},
    {"shape_mesh", "CollisionShape3D", "Форма: по сетке", "Физика", "Столкновения точно по треугольникам модели (лестницы, арки, уровни). Только для статичных тел.", "коллайдер сетка concave trimesh"},
    {"ray", "RayCast3D", "Луч", "Физика", "Луч: проверяет, во что упирается (земля под ногами, прицел, видимость врага).", "рейкаст прицел raycast ray"},
    {"force", "ConstantForce3D", "Постоянная сила", "Физика", "Постоянно толкает выделенное тело: ракета, ветер, течение, антигравитация.", "сила тяга ветер force"},
    // конструкции из кирпичиков
    {"brick_wall", "Array3D", "Кирпичная стена", "Конструкции", "Стена 3×2 м из 52 физических кирпичей, кладка вперевязку: разбивается шаром или ящиком.", "стена кладка кирпичи brick wall"},
    {"brick_tower", "Array3D", "Кирпичная башня", "Конструкции", "Круглая башня из 80 физических кирпичей.", "башня кирпичи tower"},
    {"crate_pyramid", "Array3D", "Пирамида ящиков", "Конструкции", "10 ящиков пирамидой 4-3-2-1.", "пирамида ящики stack crates"},
    {"domino_row", "Array3D", "Ряд домино", "Конструкции", "12 костяшек в ряд: толкните первую.", "домино ряд цепочка domino"},
    {"plank_bridge", "Array3D", "Мост из досок", "Конструкции", "Две опоры и 6 свободных досок поверх.", "мост доски bridge"},
    // механизмы на суставах
    {"pendulum", "HingeJoint3D", "Маятник", "Механизмы", "Груз 10 кг на стержне 2,7 м, петля к миру: качается сам (период ≈ 3,3 с).", "маятник часы качание pendulum"},
    {"chain", "PinJoint3D", "Цепь", "Механизмы", "12 звеньев на шарнирах, верхнее подвешено: раскачивается, обвивает, держит груз.", "цепь верёвка трос chain rope"},
    {"rope_bridge", "HingeJoint3D", "Верёвочный мост", "Механизмы", "12 досок на петлях между двумя опорами: провисает и качается под весом.", "мост подвесной верёвочный bridge"},
    {"hinged_door", "HingeJoint3D", "Дверь на петлях", "Механизмы", "Физическая дверь: открывается толчком, доводчик закрывает её обратно.", "дверь петля доводчик door hinge"},
    {"seesaw", "HingeJoint3D", "Качели-балансир", "Механизмы", "Доска на оси с пределом ±23°: рычаг, весы, катапульта.", "качели рычаг весы катапульта seesaw lever"},
    {"windmill", "HingeJoint3D", "Вертушка с мотором", "Механизмы", "Лопасти крутит мотор сустава: сбивают ящики, игроков, мячи.", "мотор вертушка мельница вентилятор windmill motor"},
    {"spring_platform", "SliderJoint3D", "Площадка на пружине", "Механизмы", "Площадка на вертикальном ползуне с пружиной: проседает под грузом и качается.", "пружина амортизатор ползун spring slider"},
    {"wrecking_ball", "SpringJoint3D", "Шар-таран", "Механизмы", "Шар 400 кг на тросе 6 м: отпустите — снесёт стену.", "таран шар трос разрушение wrecking ball"},
    {"newton_cradle", "HingeJoint3D", "Колыбель Ньютона", "Механизмы", "5 упругих шаров на нитях: удар передаётся по цепочке.", "колыбель ньютона шары удар newton cradle"},
    {"ragdoll", "ConeTwistJoint3D", "Тряпичная кукла", "Механизмы", "Человечек из 10 частей на суставах с пределами: падает, кувыркается, висит.", "рэгдолл кукла тело ragdoll"},
    {"j_pin", "PinJoint3D", "Шарнир (точка)", "Механизмы", "Сустав в выделенное тело: держит его в точке (к миру или к телу B).", "сустав шарнир pin joint"},
    {"j_hinge", "HingeJoint3D", "Петля (ось)", "Механизмы", "Вращение вокруг оси Z сустава: двери, колёса, рычаги. Пределы, мотор, пружина.", "петля ось шарнир hinge joint"},
    {"j_slider", "SliderJoint3D", "Ползун", "Механизмы", "Движение вдоль оси X сустава: поршни, ящики стола, лифты.", "ползун поршень slider joint"},
    {"j_cone", "ConeTwistJoint3D", "Конусный сустав", "Механизмы", "Шаровой шарнир с пределами конуса и кручения: плечи, бёдра, хвосты.", "конус плечо conetwist joint"},
    {"j_fixed", "FixedJoint3D", "Сварка", "Механизмы", "Тела скреплены намертво, пока не превышен порог разрушения.", "сварка скрепить fixed weld joint"},
    {"j_spring", "SpringJoint3D", "Пружина / трос", "Механизмы", "Держит расстояние: пружина, резинка, верёвка, тарзанка.", "пружина трос верёвка spring rope joint"},
    {"j_6dof", "Generic6DOFJoint3D", "Сустав 6 степеней", "Механизмы", "Любой сустав: каждая из 6 осей — закреплена, свободна или в пределах, с пружиной и мотором.", "6dof универсальный generic joint"},
    // транспорт и игрок
    {"car", "VehicleBody3D", "Машина", "Игрок и транспорт", "Готовая машина: кузов 1200 кг, 4 колеса на подвеске, W/S/A/D, пробел — тормоз, камера сзади.", "машина авто автомобиль car vehicle"},
    {"player_fp", "CharacterController3D", "Игрок от первого лица", "Игрок и транспорт", "Персонаж с камерой в голове: WASD, мышь, прыжок, бег на Shift, здоровье.", "игрок шутер fps первое лицо player"},
    {"player_tp", "CharacterController3D", "Игрок от третьего лица", "Игрок и транспорт", "Персонаж с камерой за спиной: поворачивается по ходу, камера не проходит сквозь стены.", "игрок третье лицо tps player"},
    {"player_platformer", "CharacterController3D", "Игрок-платформер", "Игрок и транспорт", "Вид сбоку, двойной прыжок, «запас после края» и буфер прыжка.", "платформер прыжки platformer"},
    {"vehicle_body", "VehicleBody3D", "Кузов машины (пустой)", "Игрок и транспорт", "Кузов без колёс: добавьте свои колёса и модели.", "кузов vehicle body"},
    {"vehicle_wheel", "VehicleWheel3D", "Колесо", "Игрок и транспорт", "Колесо для выделенного кузова: подвеска, сцепление, руль, тормоз.", "колесо wheel"},
    {"c_character", "CharacterController3D", "Управление персонажем", "Игрок и транспорт", "Компонент в CharacterBody3D: ходьба, прыжок, мышь — без скрипта.", "управление контроллер controller"},
    {"c_vehicle", "VehicleController", "Управление машиной", "Игрок и транспорт", "Компонент в VehicleBody3D: газ, руль, тормоз с клавиатуры и геймпада.", "управление машиной controller"},
    // игровые зоны и компоненты
    {"coin", "Pickup", "Монета", "Игровые предметы", "Крутящаяся монета: игрок подбирает — переменная {монеты} растёт на 1.", "монета очки подобрать coin pickup"},
    {"medkit", "Pickup", "Аптечка", "Игровые предметы", "Лечит на 25, возвращается через 20 с.", "аптечка лечение здоровье medkit heal"},
    {"key_item", "Pickup", "Ключ", "Игровые предметы", "Подбираемый ключ: переменная {ключи} — проверяйте в двери (скрипт или условие).", "ключ key"},
    {"lava", "DamageZone", "Лава", "Игровые предметы", "Светящаяся лава 6×6 м: 25 урона в секунду и подброс.", "лава огонь урон lava"},
    {"spikes", "DamageZone", "Шипы", "Игровые предметы", "Шипы: 34 урона при касании и отброс вверх.", "шипы ловушка spikes trap"},
    {"water_pool", "Area3D", "Водоём (плавучесть)", "Игровые предметы", "Вода 10×10 м, глубина 3 м: лёгкое всплывает, тяжёлое тонет, лодки качаются.", "вода бассейн плавать плавучесть water buoyancy"},
    {"wind_zone", "Area3D", "Ветер", "Игровые предметы", "Поток 8 м/с: сдувает тела и частицы. Направление и сила — в свойствах зоны.", "ветер поток течение wind flow"},
    {"antigravity", "Area3D", "Антигравитация", "Игровые предметы", "Внутри зоны тела медленно всплывают вверх.", "невесомость антигравитация космос antigravity"},
    {"teleporter", "Teleporter", "Телепорт", "Игровые предметы", "Светящийся портал и метка выхода: перенесите метку куда нужно.", "телепорт портал teleport portal"},
    {"jump_pad", "JumpPad", "Прыжковая площадка", "Игровые предметы", "Подбрасывает на 14 м/с вверх: игроков, ящики, машины.", "батут прыжок ускоритель jump pad"},
    {"finish", "SceneChanger", "Финиш (следующий уровень)", "Игровые предметы", "Флаг: игрок вошёл — открывается выбранная сцена.", "финиш уровень выход finish level"},
    {"explosion", "RadialImpulse3D", "Взрыв (сила)", "Игровые предметы", "Ударная волна при появлении: разбрасывает тела, наносит урон, пламя.", "взрыв бомба граната explosion"},
    {"c_health", "Health", "Здоровье", "Игровые предметы", "Компонент: очки жизни выделенного объекта, сигнал died.", "здоровье жизнь health hp"},
    {"c_damage", "DamageZone", "Зона урона", "Игровые предметы", "Компонент в Area3D: урон вошедшим.", "урон damage"},
    {"c_pickup", "Pickup", "Подбираемое", "Игровые предметы", "Компонент в Area3D: предмет подбирается.", "подобрать pickup"},
    {"c_teleport", "Teleporter", "Телепорт (компонент)", "Игровые предметы", "Компонент в Area3D: переносит вошедших к цели.", "телепорт teleport"},
    {"c_jumppad", "JumpPad", "Подброс (компонент)", "Игровые предметы", "Компонент в Area3D: даёт скорость вошедшим.", "подброс jump"},
    {"c_scene", "SceneChanger", "Переход на сцену", "Игровые предметы", "Компонент в Area3D: открывает другую сцену.", "сцена уровень переход scene"},
    // свет и мир
    {"sun", "DirectionalLight3D", "Солнце", "Свет и мир", "Солнце: направленный свет с тенями на всю сцену.", "свет день directional sun light"},
    {"omni", "OmniLight3D", "Лампочка", "Свет и мир", "Точечный свет с тенями, радиус 6 м.", "свет лампа фонарь omni light"},
    {"spot", "SpotLight3D", "Прожектор", "Свет и мир", "Конус света с тенями, светит вниз.", "свет фонарь луч spot light"},
    {"rect", "RectLight3D", "Световая панель", "Свет и мир", "Площадной свет 1,2×0,6 м: окна, софтбоксы, экраны.", "свет панель окно софтбокс площадной area rect light"},
    {"flicker", "LightFlicker3D", "Мерцание", "Свет и мир", "Выделенный свет мерцает: костёр, факел, свеча, неисправная лампа.", "мерцание огонь свеча факел flicker"},
    {"env", "WorldEnvironment", "Окружение (небо)", "Свет и мир", "Небо, туман, облака, тонмаппинг, отражения и непрямой свет.", "небо туман облака атмосфера environment sky"},
    {"terrain", "Terrain3D", "Ландшафт", "Свет и мир", "Холмы, горы, остров или долина 256×256 м; правится кистями.", "земля рельеф горы холмы terrain"},
    {"grass", "Grass3D", "Трава", "Свет и мир", "Поле травы 12×12 м, качается на ветру.", "трава луг поле grass"},
    {"tree", "Tree3D", "Дерево", "Свет и мир", "Процедурное дерево: лиственное, ель или берёза.", "дерево ель берёза tree"},
    {"forest", "Tree3D", "Лес", "Свет и мир", "60 деревьев в круге 25 м.", "лес роща деревья forest"},
    // движение и логика
    {"rotator", "Rotator3D", "Вращение", "Движение и логика", "Выделенный объект крутится сам: вентилятор, монета, колесо.", "вращение крутить rotate spin"},
    {"oscillator", "Oscillator3D", "Качание", "Движение и логика", "Выделенный объект ездит туда-обратно: лифт, платформа, маятник, парение.", "качание туда обратно лифт tween oscillate"},
    {"door", "Oscillator3D", "Открывание (дверь)", "Движение и логика", "Поворот на 90° по команде: подключите сигнал (кнопка, зона, клавиша) к методу toggle().", "дверь ворота открыть door"},
    {"path", "Path3D", "Путь", "Движение и логика", "Кривая из 4 меток и «Движение по пути»: положите внутрь него то, что должно ехать.", "путь маршрут патруль рельсы path"},
    {"path_follow", "PathFollow3D", "Движение по пути", "Движение и логика", "Едет по выделенному пути (Path3D) и везёт своих детей.", "путь едет pathfollow"},
    {"follow", "Follow3D", "Следование (камера)", "Движение и логика", "Выделенный объект плавно следует за целью (по умолчанию — группа «игрок»).", "следовать камера за игроком follow"},
    {"chase", "Follow3D", "Преследование", "Движение и логика", "Выделенный объект идёт к цели с постоянной скоростью (персонаж — с гравитацией).", "преследовать враг погоня chase"},
    {"look_at", "LookAt3D", "Поворот к цели", "Движение и логика", "Выделенный объект всё время смотрит на цель: турель, камера наблюдения.", "смотреть турель повернуть lookat"},
    {"spring_arm", "SpringArm3D", "Камера от 3-го лица", "Движение и логика", "Штанга с камерой: положите в персонажа, камера держится сзади и не проходит сквозь стены.", "камера третье лицо штанга springarm"},
    {"remote", "RemoteTransform3D", "Копировать положение", "Движение и логика", "Цель всё время там же, где этот объект: оружие в руке, камера на объекте.", "привязать копировать remotetransform"},
    {"lifetime", "Lifetime", "Время жизни", "Движение и логика", "Удаляет выделенный объект через N секунд: пули, следы, эффекты.", "удалить исчезнуть время жизни lifetime"},
    {"spawner", "Spawner3D", "Спавнер", "Движение и логика", "Создаёт копии своего первого ребёнка или сцены каждые N секунд: враги, монеты, пули.", "спавн появление создавать spawner"},
    {"array", "Array3D", "Повтор (массив)", "Движение и логика", "Дети повторяются рядами: заборы, колонны, окна, ступени. Положите внутрь образец.", "массив ряд повтор забор array"},
    {"scatter", "Scatter3D", "Разброс", "Движение и логика", "Дети раскидываются случайно: камни, кусты, обломки. Положите внутрь образцы.", "разброс случайно камни кусты scatter"},
    {"notifier", "VisibleOnScreenNotifier3D", "Датчик видимости", "Движение и логика", "Сигналы, когда область попадает в кадр и уходит из него.", "видимость экран notifier"},
    {"action", "ActionListener", "Реакция на клавишу", "Движение и логика", "Сигналы pressed / released по действию ввода — подключайте без скрипта.", "клавиша кнопка ввод input action"},
    {"timer", "Timer", "Таймер", "Движение и логика", "Сигнал timeout каждую секунду (время меняется).", "таймер время задержка timer"},
    {"marker", "Marker3D", "Метка", "Движение и логика", "Метка в 3D: точки появления, цели, точки пути.", "точка спавн цель marker"},
    // интерфейс
    {"ui_root", "Control", "Слой интерфейса", "Интерфейс", "Пустой элемент во весь экран — корень меню или HUD.", "интерфейс hud меню control"},
    {"ui_label", "Label", "Надпись", "Интерфейс", "Текст поверх игры: счёт, подсказки, здоровье.", "текст надпись label"},
    {"ui_button", "Button", "Кнопка", "Интерфейс", "Кнопка с сигналом pressed.", "кнопка button"},
    {"ui_panel", "Panel", "Панель", "Интерфейс", "Подложка со скруглёнными углами: окна, меню.", "панель окно фон panel"},
    {"ui_color", "ColorRect", "Цветная плашка", "Интерфейс", "Прямоугольник цвета: фон, затемнение.", "фон цвет colorrect"},
    {"ui_image", "TextureRect", "Картинка", "Интерфейс", "Картинка: иконки, логотип, прицел.", "картинка иконка texturerect image"},
    {"ui_progress", "ProgressBar", "Полоса прогресса", "Интерфейс", "Здоровье, загрузка, опыт.", "здоровье полоса progressbar"},
    {"ui_radial", "RadialProgress", "Круговой индикатор", "Интерфейс", "Перезарядка, таймер, загрузка — по кругу.", "круг перезарядка radial"},
    {"ui_check", "CheckBox", "Флажок", "Интерфейс", "Включить / выключить: сигнал toggled.", "флажок галочка checkbox"},
    {"ui_switch", "CheckBox", "Переключатель", "Интерфейс", "Переключатель-тумблер: сигнал toggled.", "переключатель тумблер switch toggle"},
    {"ui_slider", "Slider", "Ползунок", "Интерфейс", "Громкость, чувствительность: сигнал value_changed.", "ползунок громкость slider"},
    {"ui_edit", "LineEdit", "Поле ввода", "Интерфейс", "Ввод текста: имя, чат, пароль.", "ввод текст поле lineedit input"},
    {"ui_option", "OptionButton", "Выбор из списка", "Интерфейс", "Раскрывающийся список: качество, сложность.", "список выбор dropdown optionbutton"},
    {"ui_tbutton", "TextureButton", "Кнопка-картинка", "Интерфейс", "Кнопка из своих картинок.", "кнопка картинка texturebutton"},
    {"ui_ninepatch", "NinePatchRect", "Растягиваемая рамка", "Интерфейс", "Рамка из картинки: углы не искажаются.", "рамка окно ninepatch"},
    {"ui_sep", "Separator", "Разделитель", "Интерфейс", "Тонкая линия между частями меню.", "линия разделитель separator"},
    {"ui_vbox", "VBoxContainer", "Столбец", "Интерфейс", "Дети встают друг под другом: меню, списки.", "столбец вертикально vbox"},
    {"ui_hbox", "HBoxContainer", "Строка", "Интерфейс", "Дети встают в ряд: панели кнопок.", "строка горизонтально hbox"},
    {"ui_grid", "GridContainer", "Сетка", "Интерфейс", "Дети по клеткам: инвентарь, выбор уровня.", "сетка инвентарь grid"},
    {"ui_center", "CenterContainer", "По центру", "Интерфейс", "Дети стоят в середине.", "центр center"},
    {"ui_margin", "MarginContainer", "Отступы", "Интерфейс", "Дети занимают всё место с отступами от краёв.", "отступы поля margin"},
    // эффекты
    {"particles", "GPUParticles3D", "Частицы", "Эффекты", "Частицы на видеокарте: сотни тысяч без нагрузки на процессор.", "эффект particles gpu частицы"},
    {"fx_fire", "GPUParticles3D", "Огонь", "Эффекты", "Настройки частиц: пламя костра или факела.", "пламя костёр факел огонь fire flame"},
    {"fx_smoke", "GPUParticles3D", "Дым", "Эффекты", "Настройки частиц: клубы дыма.", "дым пар туман smoke steam"},
    {"fx_sparks", "GPUParticles3D", "Искры", "Эффекты", "Настройки частиц: искры отскакивают от пола.", "искры сварка sparks"},
    {"fx_explosion", "GPUParticles3D", "Взрыв", "Эффекты", "Однократная вспышка огня. Повтор — restart() из скрипта.", "взрыв бах граната explosion blast"},
    {"fx_magic", "GPUParticles3D", "Магия", "Эффекты", "Кольцо светящихся частиц: портал, лечение.", "магия портал аура magic aura"},
    {"fx_snow", "GPUParticles3D", "Снег", "Эффекты", "Снегопад на площади 30×30 м.", "снег погода зима snow weather"},
    {"fx_rain", "GPUParticles3D", "Дождь", "Эффекты", "Ливень на площади 30×30 м.", "дождь ливень погода rain weather"},
    {"fx_dust", "GPUParticles3D", "Пыль в воздухе", "Эффекты", "Пылинки медленно плавают в свете: подвалы, старые дома.", "пыль пылинки dust"},
    {"particles_cpu", "CPUParticles3D", "Частицы (процессор)", "Эффекты", "Частицы на процессоре: для небольших количеств.", "cpu particles процессор"},
    // прочее
    {"camera", "Camera3D", "Камера из текущего вида", "Прочее", "Камера смотрит так же, как сейчас вьюпорт, и становится камерой игры.", "вид обзор camera"},
    {"empty", "Node3D", "Пустой объект", "Прочее", "Пустой Node3D — папка-группа для других объектов.", "группа папка контейнер node3d empty"},
    {"node", "Node", "Узел для скрипта", "Прочее", "Узел без положения: менеджер игры, счёт, логика уровня.", "скрипт логика менеджер node"},
    {"audio", "AudioStreamPlayer3D", "Звук 3D", "Прочее", "Источник звука в пространстве: тише с расстоянием.", "звук шум audio sound"},
    {"music", "AudioStreamPlayer", "Музыка", "Прочее", "Звук без положения, по кругу: фоновая музыка.", "музыка фон music"},
    {"humanoid", "Humanoid3D", "Человек", "Прочее", "Манекен со скелетом: стоит, идёт, бежит по скорости движения.", "человек нпс манекен humanoid"},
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
  if (id.rfind("j_", 0) == 0) return sel->is("CollisionObject3D");
  if (id == "vehicle_wheel" || id == "c_vehicle") return sel->is("VehicleBody3D");
  if (id == "c_character") return sel->is("CharacterBody3D");
  if (id == "c_health") return sel->spatial();
  if (id == "c_damage" || id == "c_pickup" || id == "c_teleport" || id == "c_jumppad" || id == "c_scene") return sel->is("Area3D");
  static const char* k[] = {"rotator", "oscillator", "door", "follow", "chase", "look_at", "lifetime", "spring_arm", "notifier", "remote"};
  for (const char* x : k) if (id == x) return sel->spatial();
  return false;
}
static const char* behaviorHint(const std::string& id) {
  if (id.rfind("shape_", 0) == 0) return "Форма работает внутри физического тела: перетащите её в тело в «Иерархии»";
  if (id == "force") return "Сила толкает родителя: перетащите её в твёрдое тело или персонажа";
  if (id == "flicker") return "Мерцает родитель: перетащите в свет (лампочку, прожектор)";
  if (id == "path_follow") return "Движение по пути работает внутри «Пути» (Path3D)";
  if (id.rfind("j_", 0) == 0) return "Сустав держит родителя (тело A): положите его в физическое тело, в «Тело B» укажите второе тело (пусто — мир)";
  if (id == "vehicle_wheel" || id == "c_vehicle") return "Колёса и управление работают внутри кузова машины (VehicleBody3D)";
  if (id == "c_character") return "Управление работает внутри персонажа (CharacterBody3D)";
  if (id == "c_damage" || id == "c_pickup" || id == "c_teleport" || id == "c_jumppad" || id == "c_scene") return "Компонент работает внутри зоны (Area3D)";
  static const char* k[] = {"rotator", "oscillator", "door", "follow", "chase", "look_at", "lifetime", "notifier"};
  for (const char* x : k) if (id == x) return "Поведение действует на родителя: положите внутрь объекта (или выделите объект и создайте снова)";
  return nullptr;
}

Node* quickCreate(const std::string& id, const vec3* at, bool surface) {
  auto n = build(id); if (!n) return nullptr;
  i18n::localizeNames(n.get());   // «Куб» → «Cube» на английском интерфейсе (пути суставов меняются вместе с именами)
  Node* sel = selected();
  if (n->is("Control")) {   // интерфейс: в слой интерфейса, сразу в рабочую область 2D
    Node* p = uiParent(); Node* raw = p == n.get() ? p : p->add(std::move(n)); p->editorExpanded = true;
    if (raw->type != "Control" && !(raw->parent && (raw->parent->type == "VBoxContainer" || raw->parent->type == "HBoxContainer" || raw->parent->type == "GridContainer"))) {
      int k = 0; if (raw->parent) for (auto& c : raw->parent->children) if (c.get() != raw && c->is("Control")) k++;
      raw->set("position", Var::Vec2(40.f + (k / 10) * 300.f, 40.f + (k % 10) * 60.f)); }   // столбиком, не друг на друге
    select(raw); S.ws = 0; changed(("Создан элемент «" + raw->name + "»").c_str()); showToast("Создано: " + raw->name + " (рабочая область 2D)"); return raw;
  }
  if (attachesToSelection(id, sel)) {   // поведение или форма — в выделенный объект
    Node* raw = sel->add(std::move(n)); sel->editorExpanded = true; select(raw);
    changed(("Добавлено «" + raw->name + "» в «" + sel->name + "»").c_str()); showToast("«" + raw->name + "» добавлено в «" + sel->name + "»"); return raw;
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
  const char* hint = behaviorHint(id);
  showToast(hint ? std::string(hint) : "Создано: " + raw->name);
  return raw;
}

static void starterSceneRaw(int kind);
void starterScene(int kind) {
  starterSceneRaw(kind);
  if (SceneTab* t = tab()) if (t->root) i18n::localizeNames(t->root.get());   // имена объектов — на языке интерфейса
}
static void starterSceneRaw(int kind) {
  SceneTab* t = tab(); if (!t) { newScene(); t = tab(); }
  if (t->root) { newScene(); t = tab(); }
  if (kind == 3) {   // интерфейс
    auto r = makeNode("Control", "Интерфейс"); r->set("anchor", Var::Int(9));
    auto l = makeNode("Label", "Заголовок"); l->set("anchor", Var::Int(1)); l->set("position", Var::Vec2(0, 40)); l->set("size", Var::Vec2(600, 60)); l->set("font_size", Var::Int(44));
    l->set("horizontal_alignment", Var::Int(1)); l->set("text", Var::Str("Моя игра")); r->add(std::move(l));
    auto b = makeNode("Button", "Играть"); b->set("anchor", Var::Int(4)); b->set("position", Var::Vec2(0, 0)); b->set("size", Var::Vec2(220, 56)); b->set("text", Var::Str("Играть"));
    r->add(std::move(b));
    t->root = std::move(r); select(t->root.get()); changed("Стартовая сцена: интерфейс"); S.ws = 0; return;
  }
  if (kind == 4) {   // витрина графики: низкое солнце сквозь колоннаду, лучи в дымке, металлы, отражения, лампы с тенями
    auto r = makeNode("Node3D", "Витрина"); t->root = std::move(r); Node* root = t->root.get(); root->editorExpanded = true;
    auto e = makeNode("WorldEnvironment", "Окружение"); e->set("sky_type", Var::Int(1)); e->set("turbidity", Var::Float(1.6f)); e->set("tonemap_mode", Var::Int(4));
    e->set("volumetric_fog_enabled", Var::Bool(true)); e->set("volumetric_fog_density", Var::Float(.01f)); e->set("volumetric_fog_length", Var::Float(40));
    e->set("ssr_enabled", Var::Bool(true)); e->set("glow_intensity", Var::Float(1.1f)); e->set("ssil_enabled", Var::Bool(true));
    e->set("clouds_enabled", Var::Bool(true)); e->set("clouds_coverage", Var::Float(.5f)); e->set("clouds_shadows", Var::Bool(false));   // низкое солнце: тени облаков закрыли бы лучи
    e->set("film_grain", Var::Float(.15f)); e->set("chromatic_aberration", Var::Float(.2f)); e->set("vignette", Var::Float(.4f));
    root->add(std::move(e));
    auto sun = makeNode("DirectionalLight3D", "Солнце"); sun->set("rotation", Var::Vec3({-13 * PI / 180, 212 * PI / 180, 0})); sun->set("light_color", Var::Color({1, .86f, .68f, 1}));
    sun->set("light_energy", Var::Float(1.3f)); root->add(std::move(sun));
    { auto f = mesh("Пол", 1, {.32f, .31f, .3f, 1}, .35f); f->set("size", Var::Vec3({80, .2f, 80})); f->set("position", Var::Vec3({0, -.1f, 0})); root->add(std::move(f)); }
    // колоннада
    auto cols = makeNode("Node3D", "Колоннада"); cols->editorExpanded = false;
    for (int side = -1; side <= 1; side += 2) for (int i = 0; i < 7; i++) {
      auto c = mesh("Колонна", 4, {.74f, .7f, .64f, 1}, .55f); c->set("height", Var::Float(5)); c->set("top_radius", Var::Float(.32f)); c->set("bottom_radius", Var::Float(.38f));
      c->set("position", Var::Vec3({side * 3.2f, 2.5f, 3.f - i * 2.4f})); cols->add(std::move(c)); }
    for (int i = 0; i < 4; i++) { auto b = mesh("Балка", 1, {.8f, .76f, .7f, 1}, .6f); b->set("size", Var::Vec3({7.4f, .45f, .6f})); b->set("position", Var::Vec3({0, 5.2f, 3.f - i * 4.8f})); cols->add(std::move(b)); }
    root->add(std::move(cols));
    // материалы на постаментах
    struct Ball { const char* nm; vec4 col; float rough, metal; vec4 em; float emE; };
    const Ball balls[5] = {{"Золото", {1, .78f, .34f, 1}, .22f, 1, {0, 0, 0, 1}, 0}, {"Хром", {.95f, .95f, .97f, 1}, .04f, 1, {0, 0, 0, 1}, 0},
      {"Пластик", {.85f, .12f, .1f, 1}, .35f, 0, {0, 0, 0, 1}, 0}, {"Свечение", {.2f, .9f, 1, 1}, .5f, 0, {.2f, .9f, 1, 1}, 6}, {"Медь", {.95f, .55f, .4f, 1}, .45f, 1, {0, 0, 0, 1}, 0}};
    for (int i = 0; i < 5; i++) {
      float x = -2.4f + i * 1.2f, z = -2.f - (i % 2) * .6f;
      auto ped = mesh("Постамент", 1, {.2f, .2f, .22f, 1}, .3f); ped->set("size", Var::Vec3({.7f, .8f, .7f})); ped->set("position", Var::Vec3({x, .4f, z}));
      auto bl = mesh(balls[i].nm, 2, balls[i].col, balls[i].rough); bl->set("radius", Var::Float(.32f)); bl->set("height", Var::Float(.64f)); bl->set("metallic", Var::Float(balls[i].metal));
      bl->set("position", Var::Vec3({x, 1.12f, z})); if (balls[i].emE > 0) { bl->set("emission", Var::Color(balls[i].em)); bl->set("emission_energy", Var::Float(balls[i].emE)); }
      root->add(std::move(ped)); root->add(std::move(bl)); }
    { auto tor = mesh("Тор", 7, {.9f, .9f, .92f, 1}, .12f); tor->set("metallic", Var::Float(1)); tor->set("inner_radius", Var::Float(.55f)); tor->set("outer_radius", Var::Float(.85f));
      tor->set("position", Var::Vec3({0, .85f, -6.5f})); tor->set("rotation", Var::Vec3({PI / 2, 0, 0})); root->add(std::move(tor)); }
    // бассейн с водой (преломление, глубина, рябь) и стеклянные панели в колоннаде
    { auto pool = makeNode("Node3D", "Бассейн"); pool->editorExpanded = false;
      auto rim = [&](vec3 pos, vec3 size) { auto b = mesh("Бортик", 1, {.7f, .68f, .64f, 1}, .5f); b->set("size", Var::Vec3(size)); b->set("position", Var::Vec3(pos)); pool->add(std::move(b)); };
      rim({0, .2f, 2.2f}, {5.f, .4f, .25f}); rim({0, .2f, 5.4f}, {5.f, .4f, .25f}); rim({-2.4f, .2f, 3.8f}, {.25f, .4f, 3.f}); rim({2.4f, .2f, 3.8f}, {.25f, .4f, 3.f});
      { auto b = mesh("Дно", 1, {.16f, .34f, .36f, 1}, .6f); b->set("size", Var::Vec3({4.6f, .02f, 3.f})); b->set("position", Var::Vec3({0, .01f, 3.8f})); pool->add(std::move(b)); }
      auto w = buildRaw("water"); w->set("plane_size", Var::Vec2(4.6f, 3.f)); w->set("position", Var::Vec3({0, .32f, 3.8f})); pool->add(std::move(w));
      root->add(std::move(pool)); }
    for (int i = 0; i < 2; i++) { auto g = build("glass"); g->set("size", Var::Vec3({.04f, 3.2f, 2.f})); g->set("position", Var::Vec3({3.2f, 1.8f, 1.8f - i * 2.4f})); root->add(std::move(g)); }
    { auto g = mesh("Стеклянный шар", 2, {.9f, .97f, 1, .08f}, .02f); g->set("radius", Var::Float(.45f)); g->set("height", Var::Float(.9f)); g->set("transparency", Var::Int(2));
      g->set("refraction", Var::Float(.8f)); g->set("position", Var::Vec3({-1.6f, .45f, .6f})); root->add(std::move(g)); }
    // лампы с тенями
    const vec4 lc[2] = {{1, .62f, .32f, 1}, {.45f, .7f, 1, 1}};
    for (int i = 0; i < 2; i++) { auto l = makeNode("OmniLight3D", i ? "Лампа холодная" : "Лампа тёплая"); l->set("position", Var::Vec3({i ? 1.9f : -1.9f, 2.2f, -1.2f}));
      l->set("light_color", Var::Color(lc[i])); l->set("light_energy", Var::Float(3)); l->set("omni_range", Var::Float(6)); l->set("shadow_enabled", Var::Bool(true)); root->add(std::move(l)); }
    auto c = makeNode("Camera3D", "Камера"); c->set("current", Var::Bool(true)); c->set("position", Var::Vec3({0, 1.9f, 7.5f})); c->set("rotation", Var::Vec3({-.09f, 0, 0})); c->set("fov", Var::Float(62));
    root->add(std::move(c));
    t->cam = Cam(); t->cam.pivot = vec3(0, 1.4f, -2); t->cam.dist = 9.5f; t->cam.yaw = .0f; t->cam.pitch = -.12f; t->camInit = true; select(root);
    changed("Стартовая сцена: витрина графики"); showToast("Витрина графики: лучи солнца, тени ламп, металлы и отражения"); return;
  }
  if (kind == 5) {   // витрина природы: скалы из кластеров (миллионы треугольников), трава и лес на ветру, люди; объёмный GI, виртуальные тени
    auto r = makeNode("Node3D", "Природа"); t->root = std::move(r); Node* root = t->root.get(); root->editorExpanded = true;
    auto e = makeNode("WorldEnvironment", "Окружение"); e->set("sky_type", Var::Int(1)); e->set("turbidity", Var::Float(2.2f)); e->set("tonemap_mode", Var::Int(4));
    e->set("ssil_enabled", Var::Bool(true)); e->set("gi_method", Var::Int(1)); e->set("gi_distance", Var::Float(60));
    e->set("clouds_enabled", Var::Bool(true)); e->set("clouds_coverage", Var::Float(.42f));
    e->set("volumetric_fog_enabled", Var::Bool(true)); e->set("volumetric_fog_density", Var::Float(.004f)); e->set("volumetric_fog_length", Var::Float(80));
    e->set("contact_shadows", Var::Bool(true)); e->set("wind_strength", Var::Float(1.2f)); e->set("wind_speed", Var::Float(1));
    root->add(std::move(e));
    auto sun = makeNode("DirectionalLight3D", "Солнце"); sun->set("rotation", Var::Vec3({-30 * PI / 180, 145 * PI / 180, 0})); sun->set("light_color", Var::Color({1, .9f, .76f, 1}));
    sun->set("light_energy", Var::Float(1.4f)); sun->set("directional_shadow_max_distance", Var::Float(160)); root->add(std::move(sun));
    { auto g = mesh("Земля", 1, {.25f, .29f, .18f, 1}, .95f); g->set("size", Var::Vec3({240, .2f, 240})); g->set("position", Var::Vec3({0, -.1f, 0})); root->add(std::move(g)); }
    { auto g = makeNode("Grass3D", "Луг"); g->set("size", Var::Vec2(40, 34)); g->set("position", Var::Vec3({0, 0, -6})); g->set("flowers", Var::Float(.03f)); root->add(std::move(g)); }
    // скалы: три варианта сетки (одинаковые параметры — одна сетка в памяти), разнообразие — поворотом и масштабом
    auto rocks = makeNode("Node3D", "Скалы"); rocks->editorExpanded = false; uint32_t rs = 12345u;
    auto rnd01 = [&]() { rs = rs * 1664525u + 1013904223u; return (rs >> 8) * (1.f / 16777216.f); };
    for (int i = 0; i < 26; i++) {
      float a = rnd01() * 2 * PI, d = 7 + rnd01() * 22, sc = .45f + rnd01() * rnd01() * 1.6f;
      vec3 p{std::cos(a) * d, 0, -6 + std::sin(a) * d * .8f}; if (p.z > 3 && std::fabs(p.x) < 6) p.x += p.x < 0 ? -6 : 6;   // не перед камерой
      auto m = mesh("Камень", 10, {.5f, .48f, .44f, 1}, .9f); m->set("size", Var::Vec3({2.6f, 1.7f, 2.2f})); m->set("rock_seed", Var::Int(11 + (i % 3) * 12));
      m->set("vertex_color_use_as_albedo", Var::Bool(true)); m->set("uv1_triplanar", Var::Bool(true));
      m->set("position", Var::Vec3({p.x, -.35f * sc, p.z})); m->set("rotation", Var::Vec3({(rnd01() - .5f) * .3f, rnd01() * 2 * PI, (rnd01() - .5f) * .3f})); m->set("scale", Var::Vec3({sc, sc, sc}));
      rocks->add(std::move(m)); }
    { auto m = mesh("Утёс", 10, {.55f, .52f, .47f, 1}, .9f); m->set("size", Var::Vec3({26, 13, 16})); m->set("rock_detail", Var::Int(8)); m->set("rock_seed", Var::Int(7));
      m->set("rock_roughness", Var::Float(1.25f)); m->set("vertex_color_use_as_albedo", Var::Bool(true)); m->set("uv1_triplanar", Var::Bool(true));
      m->set("position", Var::Vec3({-6, 2.5f, -38})); m->set("rotation", Var::Vec3({0, .4f, 0})); rocks->add(std::move(m)); }
    root->add(std::move(rocks));
    // лес позади и отдельные деревья ближе
    { auto f = makeNode("Tree3D", "Лес"); f->set("count", Var::Int(90)); f->set("area_radius", Var::Float(32)); f->set("position", Var::Vec3({30, 0, -70})); root->add(std::move(f)); }
    { auto f = makeNode("Tree3D", "Ельник"); f->set("tree_type", Var::Int(1)); f->set("count", Var::Int(50)); f->set("area_radius", Var::Float(30)); f->set("height", Var::Float(11)); f->set("position", Var::Vec3({-55, 0, -50})); root->add(std::move(f)); }
    const struct { int type; float x, z, h; } tr[3] = {{2, -9, -4, 8}, {0, 10, -9, 7.5f}, {1, -15, -15, 10}};
    for (auto& q : tr) { auto f = makeNode("Tree3D", q.type == 2 ? "Берёза" : q.type == 1 ? "Ель" : "Дерево"); f->set("tree_type", Var::Int(q.type)); f->set("height", Var::Float(q.h));
      f->set("seed", Var::Int(3 + (int)std::fabs(q.x * 7 + q.z))); f->set("position", Var::Vec3({q.x, 0, q.z})); root->add(std::move(f)); }
    // люди: машет рукой и танцует
    { auto h = makeNode("Humanoid3D", "Человек"); h->set("animation", Var::Int(5)); h->set("position", Var::Vec3({-1.3f, 0, .6f})); h->set("rotation", Var::Vec3({0, .35f, 0})); root->add(std::move(h)); }
    { auto h = makeNode("Humanoid3D", "Танцор"); h->set("animation", Var::Int(6)); h->set("shirt_color", Var::Color({.78f, .3f, .22f, 1})); h->set("position", Var::Vec3({1.4f, 0, -.2f}));
      h->set("rotation", Var::Vec3({0, -.4f, 0})); root->add(std::move(h)); }
    auto c = makeNode("Camera3D", "Камера"); c->set("current", Var::Bool(true)); c->set("position", Var::Vec3({0, 1.7f, 8.5f})); c->set("rotation", Var::Vec3({-.06f, 0, 0})); c->set("fov", Var::Float(62));
    root->add(std::move(c));
    t->cam = Cam(); t->cam.pivot = vec3(0, 1.2f, -3); t->cam.dist = 12.f; t->cam.yaw = .0f; t->cam.pitch = -.1f; t->camInit = true; select(root);
    changed("Стартовая сцена: витрина природы");
    showToast("Витрина природы: скалы из кластеров (вдали сами упрощаются), трава и лес на ветру, объёмный непрямой свет, виртуальные тени"); return;
  }
  if (kind == 1) {   // открытый мир: ландшафт, трава, лес, небо с облаками, солнце, камера
    auto r = makeNode("Node3D", "Мир"); t->root = std::move(r); Node* root = t->root.get(); root->editorExpanded = true;
    auto e = makeNode("WorldEnvironment", "Окружение"); e->set("clouds_enabled", Var::Bool(true)); e->set("volumetric_fog_enabled", Var::Bool(true));
    e->set("volumetric_fog_density", Var::Float(.004f)); e->set("volumetric_fog_length", Var::Float(80)); root->add(std::move(e));
    auto sun = build("sun"); sun->set("rotation", Var::Vec3({-35 * PI / 180, 140 * PI / 180, 0})); sun->set("directional_shadow_max_distance", Var::Float(200)); root->add(std::move(sun));
    auto ter = makeNode("Terrain3D", "Ландшафт"); ter->set("position", Var::Vec3({0, -8, 0})); root->add(std::move(ter));
    { auto g = makeNode("Grass3D", "Трава"); g->set("size", Var::Vec2(60, 60)); g->set("position", Var::Vec3({0, -8, 0})); root->add(std::move(g)); }
    { auto f = makeNode("Tree3D", "Лес"); f->set("count", Var::Int(80)); f->set("area_radius", Var::Float(45)); f->set("position", Var::Vec3({20, -8, -40})); root->add(std::move(f)); }
    auto c = makeNode("Camera3D", "Камера"); c->set("current", Var::Bool(true)); c->set("position", Var::Vec3({0, 24, 45})); c->set("rotation", Var::Vec3({-.32f, 0, 0})); root->add(std::move(c));
    t->cam = Cam(); t->cam.pivot = vec3(0, 0, 0); t->cam.dist = 45.f; t->cam.yaw = .5f; t->cam.pitch = -.35f; t->camInit = true; select(root);
    changed("Стартовая сцена: открытый мир"); showToast("Открытый мир: ландшафт правится кистями (выделите «Ландшафт»)"); return;
  }
  auto r = makeNode("Node3D", kind == 2 ? "Сцена" : "Мир"); t->root = std::move(r);
  Node* root = t->root.get(); root->editorExpanded = true;
  if (kind == 2) { select(root); changed("Стартовая сцена: пустая 3D"); return; }
  { auto e = build("env");   // красивая картинка сразу: лучи солнца в лёгкой дымке, контактные тени, AgX
    e->set("volumetric_fog_enabled", Var::Bool(true)); e->set("volumetric_fog_density", Var::Float(.005f)); e->set("volumetric_fog_length", Var::Float(48));
    root->add(std::move(e)); }
  root->add(build("sun")); root->add(build("floor"));
  auto c = build("camera"); c->set("position", Var::Vec3({0, 3.5f, 8})); c->set("rotation", Var::Vec3({-.38f, 0, 0})); root->add(std::move(c));
  auto cube = build("cube"); cube->set("position", Var::Vec3({0, .5f, 0})); root->add(std::move(cube));
  // камера смотрит на середину сцены, а не на весь пол 30×30 (иначе всё мелко)
  t->cam = Cam(); t->cam.pivot = vec3(0, .5f, 0); t->cam.dist = 8.f;
  t->cam.yaw = .62f; t->cam.pitch = -.46f; t->camInit = true; select(root);
  changed("Стартовая сцена: 3D-мир"); showToast("Готов 3D-мир");
}

// ---------------- меню «+ Создать» и панель «Части» ----------------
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
  bool enter = ImGui::InputTextWithHint("##qsearch", "Поиск: куб, свет, дверь, кнопка…", q, sizeof q, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
  bool typing = ImGui::IsItemActive();
  ImGui::Spacing();
  if (q[0]) {   // плоский список совпадений; ↑/↓ — выбор, Enter — создать
    std::vector<const QuickItem*> m; for (auto& it : items) if (partMatch(it, q)) m.push_back(&it);
    if (m.empty()) { ImGui::TextDisabled("Ничего не найдено"); return false; }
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
        ImGui::PushStyleColor(ImGuiCol_Text, ui::v4(ui::col::accent)); ImGui::SeparatorText(groups[gi]); ImGui::PopStyleColor();
        for (auto& it : items) if (!strcmp(it.group, groups[gi]) && menuRow(it, false)) { quickCreate(it.id, at); r = true; }
      }
    }
    ImGui::EndTable();
  }
  ImGui::TextDisabled("Наведите на часть — подсказка. Все части с картинками — панель «Части».");
  return r;
}

// название под плиткой: по словам, до двух строк, по центру
static void tileText(ImDrawList* dl, ImVec2 p, float w, const char* t, ImU32 col) {
  ImFont* f = ImGui::GetFont(); float fs = ImGui::GetFontSize(); const char* e = t + strlen(t);
  for (int l = 0; l < 2 && t < e; l++) {
    const char* br = l == 1 ? e : f->CalcWordWrapPositionA(fs / f->FontSize, t, e, w);
    std::string line(t, br);
    if (l == 1) {   // вторая строка не влезла — многоточие
      while (!line.empty() && f->CalcTextSizeA(fs, FLT_MAX, 0, line.c_str()).x > w) {
        size_t k = line.size() - 1; while (k > 0 && ((unsigned char)line[k] & 0xC0) == 0x80) k--; line.erase(k);
        if (f->CalcTextSizeA(fs, FLT_MAX, 0, (line + "…").c_str()).x <= w) { line += "…"; break; } }
    }
    while (!line.empty() && line.back() == ' ') line.pop_back();
    float lw = f->CalcTextSizeA(fs, FLT_MAX, 0, line.c_str()).x;
    dl->AddText(f, fs, {p.x + (w - lw) * .5f, p.y + l * fs}, col, line.c_str());
    t = br; while (t < e && (*t == ' ' || *t == '\n')) t++;
  }
}
static bool chip(const char* label, bool active) {
  float s = ui::scale();
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10 * s); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {8 * s, 2 * s});
  ImGui::PushStyleColor(ImGuiCol_Button, active ? ui::v4(IM_COL32(30, 110, 150, 255)) : ui::v4(IM_COL32(255, 255, 255, 14)));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ui::v4(IM_COL32(40, 140, 185, 255)) : ui::v4(IM_COL32(255, 255, 255, 34)));
  bool r = ImGui::Button(label);
  ImGui::PopStyleColor(2); ImGui::PopStyleVar(2); return r;
}

void partsPanel() {
  float s = ui::scale(); ImGuiStyle& st = ImGui::GetStyle();
  static char q[64] = ""; static int cat = 0;   // 0 — все группы
  auto& items = quickItems(); auto groups = quickGroups();
  if (cat > (int)groups.size()) cat = 0;
  // поиск и категории в одну строку (с переносом, если панель узкая)
  ImGui::SetNextItemWidth(std::min(220 * s, ImGui::GetContentRegionAvail().x));
  ImGui::InputTextWithHint("##psearch", "Поиск частей…", q, sizeof q);
  float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
  for (int i = 0; i <= (int)groups.size(); i++) {
    const char* lb = i == 0 ? "Все" : groups[i - 1];
    float w = ImGui::CalcTextSize(lb).x + 16 * s;
    ImGui::SameLine(); if (ImGui::GetItemRectMax().x + st.ItemSpacing.x + w > right) ImGui::NewLine();
    ImGui::PushID(i); if (chip(lb, cat == i)) cat = i; ImGui::PopID();
  }
  ImGui::Separator();
  if (!ImGui::BeginChild("##tiles", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_NoNav)) { ImGui::EndChild(); return; }
  const float tw = 86 * s, th = 80 * s, gap = 6 * s, is = 32 * s;
  float avail = ImGui::GetContentRegionAvail().x;
  int perRow = std::max(1, (int)((avail + gap) / (tw + gap)));
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const char* hint = "Щелчок — создать перед камерой.\nПеретащите во вьюпорт — поставить в точку под курсором.";
  int shown = 0;
  for (int g = 0; g < (int)groups.size(); g++) {
    if (cat && cat != g + 1) continue;
    std::vector<const QuickItem*> list; for (auto& it : items) if (!strcmp(it.group, groups[g]) && partMatch(it, q)) list.push_back(&it);
    if (list.empty()) continue;
    if (!q[0]) { ImGui::PushStyleColor(ImGuiCol_Text, ui::v4(ui::col::accent)); ImGui::SeparatorText(groups[g]); ImGui::PopStyleColor(); }
    for (size_t i = 0; i < list.size(); i++) {
      const QuickItem& it = *list[i];
      if (i % perRow) ImGui::SameLine(0, gap);
      ImGui::PushID(it.id);
      ImVec2 p = ImGui::GetCursorScreenPos();
      bool click = ImGui::InvisibleButton("##tile", {tw, th});
      bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
      dl->AddRectFilled(p, {p.x + tw, p.y + th}, act ? IM_COL32(54, 214, 245, 60) : hov ? IM_COL32(255, 255, 255, 30) : IM_COL32(255, 255, 255, 10), 6 * s);
      if (hov) dl->AddRect(p, {p.x + tw, p.y + th}, IM_COL32(54, 214, 245, 140), 6 * s);
      ui::Icon ic = ui::icon(it.icon, true);
      ImVec2 i0{p.x + (tw - is) * .5f, p.y + 8 * s};
      if (ic.ok) dl->AddImage(ic.tex, i0, {i0.x + is, i0.y + is}, ic.uv0, ic.uv1);
      tileText(dl, {p.x + 4 * s, p.y + 8 * s + is + 5 * s}, tw - 8 * s, it.title, ImGui::GetColorU32(ImGuiCol_Text));
      if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoDisableHover)) {
        ImGui::SetDragDropPayload("QPART", it.id, strlen(it.id) + 1);
        ui::image(it.icon); ImGui::SameLine(); ImGui::TextUnformatted(it.title);
        ImGui::TextDisabled("Отпустите во вьюпорте — объект встанет под курсор");
        ImGui::EndDragDropSource();
      } else partTooltip(it, hint);
      if (click) quickCreate(it.id);
      ImGui::PopID(); shown++;
    }
  }
  if (!shown) ImGui::TextDisabled(q[0] ? "Ничего не найдено. Попробуйте другое слово: «свет», «физика», «кнопка»…" : "Нет частей в этой группе.");
  ImGui::EndChild();
}
}
