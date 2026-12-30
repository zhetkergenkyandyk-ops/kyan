// Проверка подсказок (quanta --sense-test): «|» в коде — курсор; проверяется, что предложено, что стоит первым и какие опечатки найдены
#include "sense.h"
#include "../core/util.h"
#include <algorithm>
#include <chrono>
#include <cstdio>

namespace sense {
int test(const std::vector<std::string>& files) {
  if (!files.empty()) { int n = 0; for (auto& f : files) { std::string t; if (!fs::readText(f, t)) { printf("нет файла %s\n", f.c_str()); continue; } World w; for (auto& x : check(t, w)) printf("%s:%d: %s\n", f.c_str(), x.line + 1, x.msg.c_str()), n++; } printf("замечаний: %d\n", n); return 0; }
  int bad = 0, n = 0;
  auto root = makeNode("Node3D", "Уровень"); Node* pl = root->add(makeNode("CharacterBody3D", "Игрок")); Node* cam = pl->add(makeNode("Camera3D", "Камера")); (void)cam; Node* en = root->add(makeNode("RigidBody3D", "Враг")); en->script = "res://enemy.lua"; en->groups = {"враги"};
  root->add(makeNode("Timer", "Таймер")); Node* ap = root->add(makeNode("AnimationPlayer", "Аним")); (void)ap; pl->script = "res://player.lua";
  World w; w.path = "res://player.lua"; w.self = pl; w.actions = {"jump", "move_left", "move_right", "fire"}; w.files = {"res://main.tscn", "res://пуля.tscn", "res://utils.lua", "res://enemy.lua"}; w.autoload = {{"Game", "res://game.lua"}};
  w.read = [](const std::string& p) -> std::string { return p == "res://enemy.lua" ? "export { health = 100 }\n-- Ударить врага\nfunction hit(amount)\n  health = health - amount\n  return health\nend\n" : p == "res://utils.lua" ? "local M = {}\n-- Ближайшая точка\nfunction M.nearest(list, pos) return Vector3(0,0,0) end\nM.version = 2\nreturn M\n" : p == "res://game.lua" ? "score = 0\nfunction add_score(n) score = score + n end\n" : ""; };
  w.scene = [&](const std::string&) -> const Node* { return en; };
  auto names = [](const Completion& c) { std::string s; for (size_t i = 0; i < c.items.size() && i < 8; i++) s += (i ? ", " : "") + c.items[i].name; return s; };
  auto expect = [&](std::string code, const std::string& first, std::vector<std::string> has = {}, std::vector<std::string> no = {}) {
    n++; size_t p = code.find('|'); code.erase(p, 1); Completion c = complete(code, (int)p, w, false); bool ok = first.empty() || (!c.items.empty() && c.items[0].name == first); std::string why = ok ? "" : "первым не «" + first + "»";
    for (auto& h : has) if (std::none_of(c.items.begin(), c.items.end(), [&](const Item& i) { return i.name == h; })) ok = false, why += " нет «" + h + "»"; for (auto& h : no) if (std::any_of(c.items.begin(), c.items.end(), [&](const Item& i) { return i.name == h; })) ok = false, why += " лишнее «" + h + "»";
    if (!ok) { bad++; code.insert(p, "|"); printf("ОШИБКА:%s\n  код: %s\n  предложено: %s\n", why.c_str(), code.c_str(), names(c).c_str()); } };
  auto F = [](const std::string& s) { return "function _process(dt)\n  " + s + "\nend\n"; };
  // слова: свои переменные, свойства объекта, функции движка
  expect(F("local speed_max = 5\n  velocity.x = spee|"), "speed_max"); expect(F("velo|"), "velocity"); expect(F("move_and|"), "move_and_slide"); expect(F("iof|"), "is_on_floor"); expect(F("postion|"), "position");
  expect("export { jump_force = 5.0 }\n" + F("velocity.y = jump|"), "jump_force"); expect(F("later|") + "function later_call() end\n", "later_call"); expect(F("if x then\n    local inner = 1\n  end\n  inn|"), "", {}, {"inner"}); expect(F("GetNode|"), "get_node");
  expect("function _phy|", "_physics_process"); expect("function _wa|", "_wake"); expect("local fun|", "function"); expect(F("-- velo|"), "", {}, {"velocity"}); expect(F("local a = 12|"), "", {}, {"velocity"}); expect(F("Gam|"), "Game");
  // члены: тип берётся из выражения
  expect(F("local p = position\n  p:norm|"), "normalized"); expect(F("local d = (position - Vector3(0, 1, 0)):normalized()\n  d.|"), "", {"x", "y", "z", "length"}, {"queue_free", "ZERO"}); expect(F("Vector3.U|"), "UP"); expect(F("velocity.|"), "", {"x", "y"}, {"add_child"});
  expect(F("local c = get_node(\"Камера\")\n  c.fo|"), "fov"); expect(F("get_node(\"../Враг\").hea|"), "health"); expect(F("get_node(\"../Враг\"):h|"), "hit"); expect(F("get_node(\"../Таймер\"):sta|"), "start"); expect(F("get_parent().|"), "", {"name"}); expect(F("get_tree():|"), "", {"get_nodes_in_group", "change_scene_to_file"}, {"velocity"});
  expect(F("local hit = Physics.raycast(position, position)\n  if hit then hit.|"), "", {"position", "normal", "collider", "distance"}, {"queue_free"}); expect(F("for _, b in ipairs(get_children()) do\n    b.fo|\n  end"), "fov"); expect(F("Input.is_ac|"), "is_action_pressed"); expect(F("Input:|"), "", {"is_action_pressed"});
  expect("local U = require(\"res://utils.lua\")\n" + F("U.|"), "", {"nearest", "version"}); expect(F("Game.sc|"), "score"); expect(F("self.velo|"), "velocity"); expect(F("local t = { hp = 3, name2 = \"x\" }\n  t.|"), "", {"hp", "name2"}, {"position"}); expect(F("local s = load(\"res://main.tscn\"):instantiate()\n  s:apply|"), "", {"apply_central_force", "apply_impulse"});
  expect("function _input(event)\n  event:is|\nend", "", {"is_action_pressed"}, {"is_on_floor"}); expect("connect(\"body_entered\", function(body)\n  body.glob|\nend)", "global_position"); expect(F("local q = Color(1,0,0)\n  q:dark|"), "darkened"); expect(F("local v = nil\n  v = Vector3(1,2,3)\n  v:len|"), "length"); expect(F("tween(self, \"position\", position, 1)\n  create_tween():|"), "", {"tween_property"});
  expect("local M = {}\nfunction M:run() end\nfunction M.stop() end\n" + F("M:|"), "", {"run", "stop"}); expect(F("local n = get_node(\"Камера\")\n  n.|\n  n.fov = 5"), "", {"fov"}); expect(F("string.for|"), "format"); expect(F("a = 1 ..|"), "");
  expect(F("unknown_thing:le|"), "", {"length", "lerp"});
  // внутри кавычек
  expect(F("get_node(\"|\")"), "Камера", {"../Враг", "../Таймер"}); expect(F("get_node(\"вр|\")"), "../Враг"); expect(F("Input.is_action_pressed(\"|\")"), "", {"jump", "fire"}); expect(F("get_node(\"../Таймер\"):connect(\"ti|\")"), "timeout"); expect(F("load(\"res://|\")"), "", {"res://main.tscn"}); expect(F("get_tree():change_scene_to_file(\"|\")"), "", {"res://main.tscn"}, {"res://utils.lua"});
  expect(F("get_tree():get_nodes_in_group(\"|\")"), "враги"); expect(F("tween(get_node(\"Камера\"), \"fo|\", 1, 1)"), "fov"); expect(F("tween(self, \"velo|\")"), "velocity"); expect(F("Input.is_key_pressed(\"Sp|\")"), "Space"); expect(F("print(\"|\")"), "", {}, {"jump"}); expect(F("ProjectSettings.set_setting(\"гравит|\", 1)"), "physics/gravity"); expect(F("Input.get_axis(\"move_left\", \"|\")"), "", {"move_right"});
  // подпись функции
  auto hint = [&](std::string code, const std::string& sig, int arg) { n++; size_t p = code.find('|'); code.erase(p, 1); Hint h; bool ok = callHint(code, (int)p, w, h) && h.sig == sig && h.arg == arg; if (!ok) { bad++; printf("ОШИБКА подпись: %s → «%s» %d, нужно «%s» %d\n", code.c_str(), h.sig.c_str(), h.arg, sig.c_str(), arg); } };
  hint(F("clamp(1, |"), "clamp(x, мин, макс)", 1); hint("local function go2(a, b, c) end\ngo2(1, {2, 3}, |)", "go2(a, b, c)", 2); hint(F("get_node(\"../Враг\"):hit(|)"), "hit(amount)", 0); hint(F("apply(1)\n  look_at(\n    position,\n    |"), "look_at(цель, вверх=Vector3.UP)", 1); hint(F("Vector3(1, |)"), "Vector3(x, y, z)", 1);
  // опечатки
  auto warns = [&](const std::string& code, std::vector<std::string> want) { n++; auto r = check(code, w); bool ok = r.size() == want.size(); for (size_t i = 0; ok && i < want.size(); i++) ok = r[i].msg.find(want[i]) != std::string::npos; if (!ok) { bad++; printf("ОШИБКА замечания в: %s\n", code.c_str()); for (auto& x : r) printf("   строка %d: %s\n", x.line + 1, x.msg.c_str()); } };
  warns(F("velocty.x = 5"), {"может быть, «velocity»"}); warns(F("move_and_slid()"), {"move_and_slide"}); warns(F("get_node(\"Камра\"):make_current()"), {"нет объекта «Камра»"}); warns(F("if Input.is_action_pressed(\"jmp\") then end"), {"Нет действия"}); warns(F("position.w = 1\n  print(position.q)"), {"нет «q»"});
  warns(F("queue_free()\n  get_node(\"Камера\").make_current()"), {"через «:»"}); warns(F("load(\"res://нет.tscn\")"), {"нет файла"}); warns(F("get_node(\"../Таймер\"):connect(\"timeuot\", later)") + "function later() end", {"нет сигнала"});
  warns("export { speed = 5 }\nlocal t = {}\nlocal function f(a, ...) return a, ... end\n" + F("count = (count or 0) + 1\n  local x, y = f(speed, dt)\n  t[1] = x; t.a = y\n  for i = 1, #t do print(i, t[i], self.name, count) end\n  goto out\n  ::out::\n  Game.add_score(1)\n  get_node(\"../Враг\"):hit(3)\n  velocity = velocity + Physics.gravity * dt\n  repeat local z = 1 until z > 0\n  print(#t, -x, not y, \"a\" .. 'b', [[длинная\nстрока]], 0xFF, 1e-3, math.pi, PI)"), {});
  warns(F("local obj = load(\"res://пуля.tscn\"):instantiate()\n  add_child(obj)\n  obj.position = global_position\n  obj.speed = 3\n  print(obj.speed)\n  wait(1.0)\n  if is_instance_valid(obj) then obj:queue_free() end"), {});
  // все заготовки должны быть правильным кодом без замечаний, кроме путей к объектам, которые впишет человек
  w.self = nullptr; for (auto& s : snippets()) { std::string c = s.code; size_t p = c.find('$'); if (p != std::string::npos) c.replace(p, 1, !std::string(s.trig).compare("if") || !std::string(s.trig).compare("ifelse") || !std::string(s.trig).compare("while") ? "true" : ""); for (auto& x : check("local speed, target = 1, position\nfunction _process(dt)\n" + c + "\nend", w)) if (x.msg.find("нигде не задано") != std::string::npos || x.msg.find(" нет «") != std::string::npos) { bad++; printf("ОШИБКА заготовка %s: %s\n", s.trig, x.msg.c_str()); } n++; }
  w.self = pl; auto fr = [&](const char* line, const char* want) { n++; std::string r = friendlier(line, "?"); if (r.find(want) == std::string::npos) { bad++; printf("ОШИБКА объяснение: %s → %s\n", line, r.c_str()); } };
  fr("if a != b then", "~="); fr("x += 1", "x = x + …"); fr("if a = b then", "=="); fr("if a == b", "then"); fr("} else if x then", "elseif"); fr("var x = 1", "local");
  n++; if (missingEnds("function f()\n if a then\n b() elseif c then d() else e() end\n for i=1,2 do end\n") != 1) { bad++; printf("ОШИБКА: число незакрытых блоков\n"); }
  // скорость и устойчивость: обрезанный в любом месте код не роняет разбор, а большой файл разбирается, пока печатается буква
  std::string big; for (int i = 0; i < 120; i++) big += "-- функция\nlocal function f" + std::to_string(i) + "(a, b)\n  local p = get_node(\"Камера\")\n  if a > b then p.fov = a * 2 else velocity = velocity + Vector3(a, b, 0):normalized() end\n  return { x = a, y = position }\nend\n";
  for (size_t k = 0; k < 700; k++) { std::string cut = big.substr(0, k); complete(cut, (int)k, w, true); Hint h; callHint(cut, (int)k, w, h); check(cut, w); n++; }
  auto t0 = std::chrono::steady_clock::now(); big += F("velo"); for (int i = 0; i < 10; i++) complete(big, (int)big.size() - 5, w, false); double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 10; const int lines = (int)std::count(big.begin(), big.end(), '\n');
  printf("Подсказки: проверок %d, ошибок %d; файл на %d строк — %.1f мс на нажатие\n", n, bad, lines, ms); return bad ? 1 : 0;
}
}
