// Быстрое создание: готовые фигуры, физические тела, свет, игрок с управлением и взаимодействием,
// интерактивные объекты и стартовые сцены для пустой сцены
#include "ed.h"
#include <algorithm>
#include <cstring>

namespace ed {

// ---------------- готовые скрипты ----------------
static const char* kControllerLua =
  "-- Игрок от первого лица (создан кнопкой «Игрок» в редакторе Quanta).\n"
  "-- WASD — ходьба, Пробел — прыжок, Shift — бег, мышь — обзор.\n"
  "-- E — взаимодействие: взять/положить предмет (физическое тело RigidBody3D)\n"
  "--     или вызвать функцию _interact(игрок) у объекта под прицелом.\n"
  "-- ЛКМ — бросить предмет. Esc — отпустить мышь (щелчок — захватить снова).\n"
  "export {\n"
  "  speed = 6.0,\n"
  "  jump_velocity = 5.5,\n"
  "  mouse_sensitivity = 0.003,\n"
  "  reach = 3.5,\n"
  "  hold_distance = 2.2,\n"
  "  throw_speed = 12.0,\n"
  "}\n\n"
  "local pitch = 0\n"
  "local held = nil\n"
  "local held_gravity = 1\n"
  "local head, cam, hint\n"
  "local last_hint = nil\n\n"
  "function _ready()\n"
  "  add_to_group(\"игрок\")\n"
  "  head = get_node(\"Голова\")\n"
  "  pitch = head.rotation.x\n"
  "  cam = get_node(\"Голова/Камера\")\n"
  "  hint = get_node_or_null(\"Интерфейс/Подсказка\")\n"
  "  Input.mouse_mode = Input.MOUSE_MODE_CAPTURED\n"
  "end\n\n"
  "local function set_hint(t)\n"
  "  if hint and t ~= last_hint then hint.text = t; last_hint = t end\n"
  "end\n\n"
  "-- луч из центра экрана\n"
  "local function aim()\n"
  "  return cam.global_position, (-cam.global_basis.z):normalized()\n"
  "end\n\n"
  "-- что можно сделать с объектом: «use» — у него есть _interact, «grab» — его можно взять\n"
  "local function interactive(node)\n"
  "  local n = node\n"
  "  while n do\n"
  "    if n:has_method(\"_interact\") then return n, \"use\" end\n"
  "    if n:is_class(\"RigidBody3D\") then return n, \"grab\" end\n"
  "    n = n:get_parent()\n"
  "  end\n"
  "  return nil, nil\n"
  "end\n\n"
  "local function looked_at()\n"
  "  local from, dir = aim()\n"
  "  local hit = Physics.raycast(from, from + dir * reach, self)\n"
  "  if not hit or not hit.collider then return nil, nil end\n"
  "  return interactive(hit.collider)\n"
  "end\n\n"
  "local function grab(body)\n"
  "  held = body\n"
  "  held_gravity = body.gravity_scale\n"
  "  body.gravity_scale = 0\n"
  "end\n\n"
  "local function drop(throw)\n"
  "  if held and is_instance_valid(held) then\n"
  "    held.gravity_scale = held_gravity\n"
  "    if throw then\n"
  "      local _, dir = aim()\n"
  "      held:apply_impulse(dir * throw_speed * held.mass)\n"
  "    end\n"
  "  end\n"
  "  held = nil\n"
  "end\n\n"
  "function _input(event)\n"
  "  if event.type == \"mouse_motion\" and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED then\n"
  "    rotate_y(-event.relative.x * mouse_sensitivity)\n"
  "    pitch = clamp(pitch - event.relative.y * mouse_sensitivity, -1.45, 1.45)\n"
  "    head.rotation.x = pitch\n"
  "  elseif event.type == \"key\" and event.pressed and event.keycode == \"Escape\" then\n"
  "    drop(false)\n"
  "    Input.mouse_mode = Input.MOUSE_MODE_VISIBLE\n"
  "  elseif event.type == \"mouse_button\" and event.pressed and Input.mouse_mode ~= Input.MOUSE_MODE_CAPTURED then\n"
  "    Input.mouse_mode = Input.MOUSE_MODE_CAPTURED\n"
  "  end\n"
  "end\n\n"
  "function _physics_process(dt)\n"
  "  -- движение\n"
  "  if not is_on_floor() then velocity = velocity + Physics.gravity * dt end\n"
  "  if Input.is_action_just_pressed(\"jump\") and is_on_floor() then velocity.y = jump_velocity end\n"
  "  local input = Input.get_vector(\"move_left\", \"move_right\", \"move_forward\", \"move_back\")\n"
  "  local dir = basis.x * input.x + basis.z * input.y\n"
  "  local sp = speed\n"
  "  if Input.is_action_pressed(\"sprint\") then sp = speed * 1.6 end\n"
  "  if dir:length() > 0.01 then\n"
  "    dir = dir:normalized()\n"
  "    velocity.x = dir.x * sp\n"
  "    velocity.z = dir.z * sp\n"
  "  else\n"
  "    velocity.x = move_toward(velocity.x, 0, sp)\n"
  "    velocity.z = move_toward(velocity.z, 0, sp)\n"
  "  end\n"
  "  move_and_slide()\n"
  "  if position.y < -30 then position = Vector3(0, 2, 0); velocity = Vector3.ZERO end\n\n"
  "  -- взаимодействие с предметами\n"
  "  if held and not is_instance_valid(held) then held = nil end\n"
  "  if held then\n"
  "    local from, d = aim()\n"
  "    local want = (from + d * hold_distance - held.global_position) * 14\n"
  "    if want:length() > 20 then want = want:normalized() * 20 end\n"
  "    held:apply_impulse((want - held.linear_velocity) * held.mass)\n"
  "    set_hint(\"E — положить     ЛКМ — бросить\")\n"
  "    if Input.is_action_just_pressed(\"interact\") then drop(false)\n"
  "    elseif Input.is_action_just_pressed(\"fire\") and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED then drop(true) end\n"
  "    return\n"
  "  end\n"
  "  local obj, kind = looked_at()\n"
  "  if not obj then set_hint(\"\"); return end\n"
  "  if kind == \"use\" then\n"
  "    local h = \"E — использовать «\" .. obj.name .. \"»\"\n"
  "    if obj:has_method(\"get_interact_hint\") then h = obj:call(\"get_interact_hint\") end\n"
  "    set_hint(h)\n"
  "    if Input.is_action_just_pressed(\"interact\") then obj:call(\"_interact\", self) end\n"
  "  else\n"
  "    set_hint(\"E — взять «\" .. obj.name .. \"»\")\n"
  "    if Input.is_action_just_pressed(\"interact\") then grab(obj) end\n"
  "  end\n"
  "end\n";

static const char* kLampLua =
  "-- Лампа с выключателем: подойдите, наведите прицел и нажмите E.\n"
  "-- Любой объект с функцией _interact(игрок) становится интерактивным для игрока.\n"
  "export {\n"
  "  on = true,\n"
  "}\n\n"
  "function apply()\n"
  "  get_node(\"Свет\").visible = on\n"
  "  if on then get_node(\"Плафон\").emission_energy = 4.0 else get_node(\"Плафон\").emission_energy = 0.0 end\n"
  "end\n\n"
  "function _ready()\n"
  "  apply()\n"
  "end\n\n"
  "function _interact(player)\n"
  "  on = not on\n"
  "  apply()\n"
  "end\n\n"
  "function get_interact_hint()\n"
  "  if on then return \"E — выключить свет\" end\n"
  "  return \"E — включить свет\"\n"
  "end\n";

// записать скрипт в проект, если его там ещё нет
static std::string ensureScript(const std::string& res, const char* text) {
  std::string a = project::abs(res);
  if (!fs::exists(a)) { if (fs::writeText(a, text)) { S.fsGen++; logf("Создан скрипт: %s", res.c_str()); } }
  return res;
}

// ---------------- сборка объектов ----------------
static std::unique_ptr<Node> mesh(const std::string& name, int kind, vec4 col, float rough = .6f) {
  auto m = makeNode("MeshInstance3D", name); m->set("mesh", Var::Int(kind)); m->set("albedo_color", Var::Color(col)); m->set("roughness", Var::Float(rough));
  if (kind == 3 || kind == 4) m->set("height", Var::Float(2));
  return m;
}
static std::unique_ptr<Node> shapeBox(vec3 size) { auto s = makeNode("CollisionShape3D", "Форма"); s->set("shape", Var::Int(0)); s->set("size", Var::Vec3(size)); return s; }
static std::unique_ptr<Node> shapeSphere(float r) { auto s = makeNode("CollisionShape3D", "Форма"); s->set("shape", Var::Int(1)); s->set("radius", Var::Float(r)); return s; }
static std::unique_ptr<Node> shapeCapsule(float r, float h) { auto s = makeNode("CollisionShape3D", "Форма"); s->set("shape", Var::Int(2)); s->set("radius", Var::Float(r)); s->set("height", Var::Float(h)); return s; }

static vec4 palette(int i) {
  static const vec4 c[] = {{.36f, .72f, .95f, 1}, {.95f, .55f, .3f, 1}, {.55f, .85f, .45f, 1}, {.85f, .45f, .8f, 1}, {.98f, .82f, .3f, 1}, {.45f, .5f, .95f, 1}, {.9f, .35f, .4f, 1}};
  return c[((unsigned)i) % 7];
}
static int s_colorIdx = 0;

static std::unique_ptr<Node> buildRaw(const std::string& id) {
  vec4 col = palette(s_colorIdx);
  if (id == "empty") return makeNode("Node3D", "Объект");
  if (id == "cube") { s_colorIdx++; return mesh("Куб", 1, col); }
  if (id == "sphere") { s_colorIdx++; auto m = mesh("Сфера", 2, col, .35f); return m; }
  if (id == "capsule") { s_colorIdx++; return mesh("Капсула", 3, col); }
  if (id == "cylinder") { s_colorIdx++; return mesh("Цилиндр", 4, col); }
  if (id == "plane") { auto m = mesh("Плоскость", 5, {.62f, .66f, .7f, 1}, .9f); m->set("plane_size", Var::Vec2(10, 10)); return m; }
  if (id == "torus") { s_colorIdx++; auto m = mesh("Тор", 7, col, .3f); m->set("inner_radius", Var::Float(.3f)); m->set("outer_radius", Var::Float(.6f)); return m; }
  if (id == "prism") { s_colorIdx++; return mesh("Призма", 6, col); }
  if (id == "rock") {   // процедурная скала: сотни тысяч треугольников, кластерная геометрия сама упрощает вдали
    auto m = mesh("Скала", 10, {.53f, .5f, .46f, 1}, .88f); m->set("size", Var::Vec3({2.6f, 1.7f, 2.2f}));
    m->set("rock_seed", Var::Int(1 + (s_colorIdx++ % 997) * 31)); m->set("vertex_color_use_as_albedo", Var::Bool(true)); m->set("uv1_triplanar", Var::Bool(true)); return m; }
  if (id == "glass") { auto m = mesh("Стекло", 1, {.82f, .92f, .97f, .12f}, .04f); m->set("size", Var::Vec3({2, 2, .04f})); m->set("transparency", Var::Int(2)); m->set("refraction", Var::Float(.35f)); return m; }
  if (id == "water") { auto m = mesh("Вода", 5, {.18f, .42f, .46f, .35f}, .03f); m->set("plane_size", Var::Vec2(8, 8)); m->set("transparency", Var::Int(2));
    m->set("refraction", Var::Float(.6f)); m->set("water", Var::Bool(true)); m->set("cast_shadow", Var::Bool(false)); return m; }
  if (id == "crate") {
    auto b = makeNode("RigidBody3D", "Ящик"); b->groups = {"предметы"}; b->set("mass", Var::Float(2));
    auto m = mesh("Сетка", 1, {.68f, .47f, .27f, 1}, .85f); m->set("size", Var::Vec3({.8f, .8f, .8f}));
    b->add(std::move(m)); b->add(shapeBox({.8f, .8f, .8f})); return b; }
  if (id == "ball") {
    s_colorIdx++; auto b = makeNode("RigidBody3D", "Мяч"); b->groups = {"предметы"}; b->set("bounce", Var::Float(.65f)); b->set("mass", Var::Float(.5f));
    auto m = mesh("Сетка", 2, col, .3f); m->set("radius", Var::Float(.3f)); m->set("height", Var::Float(.6f));
    b->add(std::move(m)); b->add(shapeSphere(.3f)); return b; }
  if (id == "floor") {
    auto b = makeNode("StaticBody3D", "Пол");
    auto m = mesh("Сетка", 1, {.42f, .47f, .52f, 1}, .95f); m->set("size", Var::Vec3({30, .2f, 30})); m->set("position", Var::Vec3({0, -.1f, 0}));
    m->set("uv1_triplanar", Var::Bool(true));
    auto s = shapeBox({30, .2f, 30}); s->set("position", Var::Vec3({0, -.1f, 0}));
    b->add(std::move(m)); b->add(std::move(s)); return b; }
  if (id == "wall") {
    auto b = makeNode("StaticBody3D", "Стена");
    auto m = mesh("Сетка", 1, {.75f, .74f, .72f, 1}, .9f); m->set("size", Var::Vec3({4, 2.5f, .3f}));
    b->add(std::move(m)); b->add(shapeBox({4, 2.5f, .3f})); return b; }
  if (id == "area") {
    auto a = makeNode("Area3D", "Зона"); a->add(shapeBox({2, 2, 2})); return a; }
  if (id == "player") {
    auto p = makeNode("CharacterBody3D", "Игрок"); p->script = ensureScript("res://player_controller.lua", kControllerLua); p->groups = {"игрок"};
    auto body = mesh("Тело", 3, {.25f, .55f, .95f, 1}, .45f); body->set("radius", Var::Float(.4f)); body->set("height", Var::Float(1.8f)); body->set("cast_shadow", Var::Bool(false));
    auto head = makeNode("Node3D", "Голова"); head->set("position", Var::Vec3({0, .65f, 0}));
    auto cam = makeNode("Camera3D", "Камера"); cam->set("current", Var::Bool(true)); cam->set("fov", Var::Float(75)); cam->set("near", Var::Float(.05f));
    head->add(std::move(cam));
    auto ui = makeNode("Control", "Интерфейс"); ui->set("anchor", Var::Int(9));
    auto cross = makeNode("Label", "Прицел"); cross->set("anchor", Var::Int(4)); cross->set("position", Var::Vec2(0, 0)); cross->set("size", Var::Vec2(40, 40));
    cross->set("text", Var::Str("+")); cross->set("font_size", Var::Int(28)); cross->set("horizontal_alignment", Var::Int(1));
    auto hint = makeNode("Label", "Подсказка"); hint->set("anchor", Var::Int(4)); hint->set("position", Var::Vec2(0, 60)); hint->set("size", Var::Vec2(700, 36));
    hint->set("text", Var::Str("")); hint->set("font_size", Var::Int(22)); hint->set("horizontal_alignment", Var::Int(1)); hint->set("font_color", Var::Color({1, .92f, .6f, 1}));
    auto help = makeNode("Label", "Управление"); help->set("anchor", Var::Int(7)); help->set("position", Var::Vec2(0, -18)); help->set("size", Var::Vec2(1000, 30));
    help->set("font_size", Var::Int(18)); help->set("horizontal_alignment", Var::Int(1)); help->set("font_color", Var::Color({1, 1, 1, .75f}));
    help->set("text", Var::Str("WASD — ходить   Пробел — прыжок   Мышь — обзор   E — взять / использовать   ЛКМ — бросить   Esc — курсор"));
    ui->add(std::move(cross)); ui->add(std::move(hint)); ui->add(std::move(help));
    p->add(std::move(body)); p->add(shapeCapsule(.4f, 1.8f)); p->add(std::move(head)); p->add(std::move(ui));
    return p; }
  if (id == "lamp_switch") {
    auto b = makeNode("StaticBody3D", "Лампа"); b->script = ensureScript("res://interactive_lamp.lua", kLampLua);
    auto pole = mesh("Стойка", 4, {.2f, .22f, .26f, 1}, .4f); pole->set("top_radius", Var::Float(.05f)); pole->set("bottom_radius", Var::Float(.08f)); pole->set("height", Var::Float(1.4f));
    pole->set("position", Var::Vec3({0, .7f, 0})); pole->set("metallic", Var::Float(.8f));
    auto shade = mesh("Плафон", 2, {1, .95f, .85f, 1}, .3f); shade->set("radius", Var::Float(.22f)); shade->set("height", Var::Float(.44f)); shade->set("position", Var::Vec3({0, 1.55f, 0}));
    shade->set("emission", Var::Color({1, .78f, .45f, 1})); shade->set("emission_energy", Var::Float(4)); shade->set("cast_shadow", Var::Bool(false));   // свет внутри плафона
    auto s = makeNode("CollisionShape3D", "Форма"); s->set("shape", Var::Int(3)); s->set("radius", Var::Float(.25f)); s->set("height", Var::Float(1.8f)); s->set("position", Var::Vec3({0, .9f, 0}));
    auto l = makeNode("OmniLight3D", "Свет"); l->set("position", Var::Vec3({0, 1.55f, 0})); l->set("light_color", Var::Color({1, .78f, .5f, 1})); l->set("light_energy", Var::Float(2.2f)); l->set("omni_range", Var::Float(7));
    l->set("shadow_enabled", Var::Bool(true));
    b->add(std::move(pole)); b->add(std::move(shade)); b->add(std::move(s)); b->add(std::move(l)); return b; }
  if (id == "humanoid") return makeNode("Humanoid3D", "Человек");
  if (id == "grass") { auto g = makeNode("Grass3D", "Трава"); g->set("size", Var::Vec2(12, 12)); return g; }
  if (id == "tree") return makeNode("Tree3D", "Дерево");
  if (id == "forest") { auto f = makeNode("Tree3D", "Лес"); f->set("count", Var::Int(60)); f->set("area_radius", Var::Float(25)); return f; }
  if (id == "sun") { auto l = makeNode("DirectionalLight3D", "Солнце"); l->set("rotation", Var::Vec3({-50 * PI / 180, -30 * PI / 180, 0})); return l; }
  if (id == "omni") { auto l = makeNode("OmniLight3D", "Лампочка"); l->set("omni_range", Var::Float(6)); l->set("shadow_enabled", Var::Bool(true)); return l; }
  if (id == "spot") { auto l = makeNode("SpotLight3D", "Прожектор"); l->set("rotation", Var::Vec3({-PI / 2, 0, 0})); l->set("spot_range", Var::Float(8)); l->set("shadow_enabled", Var::Bool(true)); return l; }
  if (id == "env") return makeNode("WorldEnvironment", "Окружение");
  if (id == "camera") { auto c = makeNode("Camera3D", "Камера"); c->set("current", Var::Bool(true)); return c; }
  // готовые эффекты на видеокарте (GPUParticles3D с подобранными настройками)
  auto fx = [](const char* name, int amount, float life, int mode, vec4 c0, vec4 c1, float s0, float s1, float energy) {
    auto n = makeNode("GPUParticles3D", name); n->set("amount", Var::Int(amount)); n->set("lifetime", Var::Float(life)); n->set("draw_mode", Var::Int(mode));
    n->set("color_start", Var::Color(c0)); n->set("color_end", Var::Color(c1)); n->set("scale_start", Var::Float(s0)); n->set("scale_end", Var::Float(s1)); n->set("emission_energy", Var::Float(energy)); return n; };
  auto D = [](float deg) { return Var::Float(deg * PI / 180); };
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
  if (id == "particles") return makeNode("GPUParticles3D", "Частицы");
  if (id == "particles_cpu") return makeNode("CPUParticles3D", "Частицы (процессор)");
  if (id == "audio") return makeNode("AudioStreamPlayer3D", "Звук");
  if (id == "marker") return makeNode("Marker3D", "Метка");
  if (id == "ray") return makeNode("RayCast3D", "Луч");
  return nullptr;
}

// составные объекты (тело + сетка + форма) в «Иерархии» свёрнуты — дерево остаётся коротким
static std::unique_ptr<Node> build(const std::string& id) { auto n = buildRaw(id); if (n && !n->children.empty()) n->editorExpanded = false; return n; }

const std::vector<QuickItem>& quickItems() {
  // описание — подсказка при наведении; tags — дополнительные слова для поиска (синонимы, английские имена классов)
  static const std::vector<QuickItem> v = {
    {"cube", "PrimCube", "Куб", "Фигуры", "Основа для стен, ступеней, платформ и ящиков.", "коробка блок кирпич box cube"},
    {"sphere", "PrimSphere", "Сфера", "Фигуры", "Шар. Удобно проверять материалы: металл, глянец, свечение.", "шар мяч sphere ball"},
    {"capsule", "PrimCapsule", "Капсула", "Фигуры", "Капсула высотой 2 м — заготовка персонажа.", "персонаж человек capsule"},
    {"cylinder", "PrimCylinder", "Цилиндр", "Фигуры", "Цилиндр высотой 2 м: колонны, бочки, столбы, трубы.", "колонна бочка столб труба cylinder"},
    {"plane", "PrimPlane", "Плоскость", "Фигуры", "Плоскость 10×10 м: пол, земля, площадка.", "пол земля площадка plane"},
    {"torus", "PrimTorus", "Тор", "Фигуры", "Тор (бублик): кольца, шины, украшения.", "кольцо бублик шина torus"},
    {"prism", "PrimPrism", "Призма", "Фигуры", "Треугольная призма: крыши, пандусы, клинья.", "крыша пандус клин prism"},
    {"glass", "PrimCube", "Стекло", "Фигуры", "Стеклянная панель 2×2 м с преломлением: окна, витрины, перегородки.", "окно витрина прозрачный glass"},
    {"water", "PrimPlane", "Вода", "Фигуры", "Водная гладь 8×8 м: рябь, преломление, глубина.", "озеро пруд бассейн море water"},
    {"crate", "RigidBody3D", "Ящик (можно взять)", "Физика", "Твёрдое тело: падает и толкается. Игрок берёт его на E и бросает левой кнопкой мыши.", "коробка предмет физика rigidbody crate box"},
    {"ball", "PrimSphere", "Мяч (можно взять)", "Физика", "Упругий мяч: прыгает и катится, игрок может взять его на E.", "шар предмет физика rigidbody ball"},
    {"floor", "StaticBody3D", "Пол", "Физика", "Неподвижный пол 30×30 м со столкновениями — на нём стоят игрок и предметы.", "земля основа staticbody floor ground"},
    {"wall", "StaticBody3D", "Стена", "Физика", "Неподвижная стена 4×2,5 м со столкновениями.", "преграда забор staticbody wall"},
    {"area", "Area3D", "Зона-триггер", "Физика", "Невидимая зона: сигналы body_entered / body_exited, когда в неё входят тела. Двери, ловушки, финиш.", "триггер область датчик area trigger"},
    {"player", "CharacterBody3D", "Игрок (управление + E)", "Игровые", "Игрок от первого лица: WASD — ходьба, мышь — обзор, Пробел — прыжок, Shift — бег, E — взять или использовать, ЛКМ — бросить.", "персонаж герой управление камера characterbody player fps"},
    {"lamp_switch", "Interact", "Лампа с выключателем", "Игровые", "Торшер со светом и тенями. Игрок включает и выключает его на E — пример интерактивного объекта (функция _interact).", "свет выключатель интерактив кнопка lamp switch"},
    {"humanoid", "Humanoid3D", "Человек (анимации)", "Игровые", "Человек со скелетом: сам переключает «стоит / идёт / бежит / прыжок» по скорости. Для NPC и игрока.", "нпс npc персонаж манекен скелет humanoid"},
    {"grass", "Grass3D", "Трава", "Природа", "Поле травы 12×12 м: тысячи травинок качаются на ветру, вдали редеют.", "луг газон поле grass"},
    {"tree", "Tree3D", "Дерево", "Природа", "Дерево: ствол, ветви и листва строятся по параметрам (лиственное, ель, берёза).", "ель берёза сосна tree"},
    {"forest", "Tree3D", "Лес", "Природа", "Лес из 60 деревьев в круге радиусом 25 м; вдали — упрощённые варианты.", "деревья роща forest"},
    {"rock", "PrimRock", "Скала (детальная)", "Природа", "Процедурная скала из сотен тысяч треугольников; вдали сама упрощается (кластерная геометрия).", "камень валун утёс гора rock stone"},
    {"sun", "DirectionalLight3D", "Солнце", "Свет и мир", "Солнце: направленный свет с тенями на всю сцену.", "свет день directional sun light"},
    {"omni", "OmniLight3D", "Лампочка", "Свет и мир", "Точечный свет с тенями, радиус 6 м.", "свет лампа фонарь omni light"},
    {"spot", "SpotLight3D", "Прожектор", "Свет и мир", "Конус света с тенями, светит вниз.", "свет фонарь луч spot light"},
    {"env", "WorldEnvironment", "Окружение (небо)", "Свет и мир", "Небо, туман, облака, тонмаппинг, отражения и непрямой свет — общие настройки картинки сцены.", "небо туман облака атмосфера environment sky"},
    {"camera", "Camera3D", "Камера из текущего вида", "Прочее", "Камера смотрит так же, как сейчас вьюпорт, и становится камерой игры.", "вид обзор camera"},
    {"empty", "Node3D", "Пустой объект", "Прочее", "Пустой Node3D — папка-группа для других объектов.", "группа папка контейнер node3d empty"},
    {"particles", "GPUParticles3D", "Частицы", "Эффекты", "Частицы на видеокарте: сотни тысяч без нагрузки на процессор. Настройте под свой эффект.", "эффект particles gpu частицы"},
    {"fx_fire", "GPUParticles3D", "Огонь", "Эффекты", "Пламя костра или факела: светящиеся языки поднимаются и клубятся.", "пламя костёр факел огонь fire flame"},
    {"fx_smoke", "GPUParticles3D", "Дым", "Эффекты", "Клубы дыма: растут, тают и освещаются солнцем и небом.", "дым пар туман smoke steam"},
    {"fx_sparks", "GPUParticles3D", "Искры", "Эффекты", "Искры с хвостами: разлетаются, падают и отскакивают от пола.", "искры сварка sparks"},
    {"fx_explosion", "GPUParticles3D", "Взрыв", "Эффекты", "Однократная вспышка огня. Повтор — restart() из скрипта.", "взрыв бах граната explosion blast"},
    {"fx_magic", "GPUParticles3D", "Магия", "Эффекты", "Кольцо светящихся частиц, кружащихся вверх: портал, лечение, телепорт.", "магия портал аура magic aura"},
    {"fx_snow", "GPUParticles3D", "Снег", "Эффекты", "Снегопад на площади 30×30 м: 24 тысячи снежинок с вихрями ветра.", "снег погода зима snow weather"},
    {"fx_rain", "GPUParticles3D", "Дождь", "Эффекты", "Ливень на площади 30×30 м: 30 тысяч капель с растяжением по скорости.", "дождь ливень погода rain weather"},
    {"particles_cpu", "CPUParticles3D", "Частицы (процессор)", "Эффекты", "Старые частицы на процессоре: для совместимости и небольших количеств.", "cpu particles процессор"},
    {"audio", "AudioStreamPlayer3D", "Звук 3D", "Прочее", "Источник звука в пространстве: громкость зависит от расстояния до слушателя.", "звук музыка шум audio sound"},
    {"marker", "Marker3D", "Метка", "Прочее", "Метка в 3D: точки появления, цели, пути.", "точка спавн цель marker"},
    {"ray", "RayCast3D", "Луч", "Прочее", "Луч: проверяет, во что упирается (земля под ногами, прицел, видимость врага).", "рейкаст прицел raycast ray"},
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

Node* quickCreate(const std::string& id, const vec3* at, bool surface) {
  auto n = build(id); if (!n) return nullptr;
  Node* root = ensureRoot3D();
  Node* raw = root->add(std::move(n)); root->editorExpanded = true;
  if (raw->spatial()) {
    SceneTab* t = tab(); vec3 p = at ? *at : vec3(t->cam.pivot.x, 0, t->cam.pivot.z);
    if (id == "camera") {   // камера смотрит так же, как вьюпорт
      mat4 B = t->cam.basis(); vec3 e = t->cam.eye(); B.m[12] = e.x; B.m[13] = e.y; B.m[14] = e.z; raw->setGlobal(B);
    } else {
      mat4 G = raw->global(); G.m[12] = p.x; G.m[13] = p.y; G.m[14] = p.z; raw->setGlobal(G);
      // поставить на поверхность: низ объекта — в точку
      if (surface || !at) { AABB b = branchBox(raw); if (b.valid()) { G = raw->global(); G.m[13] += p.y - b.lo.y; raw->setGlobal(G); } }
      if (id == "omni") { G = raw->global(); G.m[13] += 2.5f; raw->setGlobal(G); }
      if (id == "spot") { G = raw->global(); G.m[13] += 4; raw->setGlobal(G); }
      if (id == "player") { G = raw->global(); G.m[13] = std::max(G.m[13], p.y + 1.f); raw->setGlobal(G); }
      if (id == "sun" || id == "env") { G = raw->global(); G.m[12] = 0; G.m[13] = 3; G.m[14] = 0; raw->setGlobal(G); }
    }
  }
  select(raw);
  changed(("Создан объект «" + raw->name + "»").c_str());
  showToast("Создано: " + raw->name);
  return raw;
}

void starterScene(int kind) {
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
    auto e = makeNode("WorldEnvironment", "Окружение"); e->set("sky_type", Var::Int(1)); e->set("turbidity", Var::Float(1.6f)); e->set("tonemap_mode", Var::Int(5));
    e->set("volumetric_fog_enabled", Var::Bool(true)); e->set("volumetric_fog_density", Var::Float(.01f)); e->set("volumetric_fog_length", Var::Float(40));
    e->set("ssr_enabled", Var::Bool(true)); e->set("glow_intensity", Var::Float(1.1f)); e->set("ssil_enabled", Var::Bool(true));
    e->set("clouds_enabled", Var::Bool(true)); e->set("clouds_coverage", Var::Float(.5f)); e->set("clouds_shadows", Var::Bool(false));   // низкое солнце: тени облаков закрыли бы лучи
    e->set("film_grain", Var::Float(.15f)); e->set("chromatic_aberration", Var::Float(.4f)); e->set("vignette", Var::Float(.35f));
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
      auto w = build("water"); w->set("plane_size", Var::Vec2(4.6f, 3.f)); w->set("position", Var::Vec3({0, .32f, 3.8f})); pool->add(std::move(w));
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
    auto e = makeNode("WorldEnvironment", "Окружение"); e->set("sky_type", Var::Int(1)); e->set("turbidity", Var::Float(2.2f)); e->set("tonemap_mode", Var::Int(5));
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
  auto r = makeNode("Node3D", kind == 2 ? "Сцена" : kind == 1 ? "Уровень" : "Мир"); t->root = std::move(r);
  Node* root = t->root.get(); root->editorExpanded = true;
  if (kind == 2) { select(root); changed("Стартовая сцена: пустая 3D"); return; }
  { auto e = build("env");   // красивая картинка сразу: лучи солнца в лёгкой дымке, контактные тени, AgX
    e->set("volumetric_fog_enabled", Var::Bool(true)); e->set("volumetric_fog_density", Var::Float(.005f)); e->set("volumetric_fog_length", Var::Float(48));
    root->add(std::move(e)); }
  root->add(build("sun")); root->add(build("floor"));
  if (kind == 0) {
    auto c = build("camera"); c->set("position", Var::Vec3({0, 3.5f, 8})); c->set("rotation", Var::Vec3({-.38f, 0, 0})); root->add(std::move(c));
    auto cube = build("cube"); cube->set("position", Var::Vec3({0, .5f, 0})); root->add(std::move(cube));
  } else {
    auto p = build("player"); p->set("position", Var::Vec3({0, 1, 6})); root->add(std::move(p));
    for (int i = 0; i < 3; i++) { auto c = build("crate"); c->set("position", Var::Vec3({-2.f + i * .9f, .4f, 1.5f - (i % 2) * .3f})); root->add(std::move(c)); }
    { auto c = build("crate"); c->set("position", Var::Vec3({-1.55f, 1.2f, 1.45f})); root->add(std::move(c)); }
    { auto b = build("ball"); b->set("position", Var::Vec3({2.2f, .3f, 2})); root->add(std::move(b)); }
    { auto l = build("lamp_switch"); l->set("position", Var::Vec3({3.5f, 0, -1})); root->add(std::move(l)); }
    auto step = [&](const char* nm, vec3 pos, vec3 size, vec4 col) { auto b = makeNode("StaticBody3D", nm); b->set("position", Var::Vec3(pos));
      auto m = mesh("Сетка", 1, col, .7f); m->set("size", Var::Vec3(size)); b->add(std::move(m)); b->add(shapeBox(size)); b->editorExpanded = false; root->add(std::move(b)); };
    step("Ступень", {-4, .4f, -3}, {2.5f, .8f, 2.5f}, {.93f, .58f, .3f, 1});
    step("Платформа", {-1, 1.6f, -6}, {3, .4f, 2.5f}, {.36f, .6f, .9f, 1});
    step("Стена", {6, 1.25f, -3}, {.4f, 2.5f, 8}, {.75f, .74f, .72f, 1});
  }
  // камера смотрит на середину сцены, а не на весь пол 30×30 (иначе всё мелко)
  t->cam = Cam(); t->cam.pivot = kind == 1 ? vec3(0, .5f, 1.5f) : vec3(0, .5f, 0); t->cam.dist = kind == 1 ? 10.5f : 8.f;
  t->cam.yaw = .62f; t->cam.pitch = -.46f; t->camInit = true; select(root);
  changed(kind == 0 ? "Стартовая сцена: 3D-мир" : "Стартовая сцена: игровой уровень");
  showToast(kind == 0 ? "Готов 3D-мир" : "Готов игровой уровень — нажмите F6, чтобы поиграть");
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
  bool enter = ImGui::InputTextWithHint("##qsearch", "Поиск: ящик, свет, игрок…", q, sizeof q, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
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
  if (!shown) ImGui::TextDisabled(q[0] ? "Ничего не найдено. Попробуйте другое слово: «свет», «физика», «игрок»…" : "Нет частей в этой группе.");
  ImGui::EndChild();
}
}
