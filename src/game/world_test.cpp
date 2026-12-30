// Замеры и проверка «живого мира» без окна: --bench-world N [--seconds S], --world-test
#include "runtime.h"
#include "lua_api.h"
#include "../scene/particles.h"
#include "../core/util.h"
#include <chrono>
#include <filesystem>
#include <map>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace game {
static uint32_t s_rng = 777; static float r01() { s_rng = s_rng * 1664525u + 1013904223u; return (s_rng >> 8) / 16777216.f; }
static Node* put(Node* p, const char* type, const std::string& name, vec3 pos = {0, 0, 0}) { auto n = makeNode(type, name); if (n->spatial()) n->set("position", Var::Vec3(pos)); return p->add(std::move(n)); }
// мир на квадрате: вращение, качание, езда по пути, мерцающие лампы, частицы, гуляющие персонажи, неподвижное
std::unique_ptr<Node> livingWorld(int n, bool chars) {
  auto root = makeNode("Node3D", "Мир"); s_rng = 777; const float side = std::sqrt((float)n) * 6;
  Node* fl = put(root.get(), "StaticBody3D", "Пол", {0, -.5f, 0}); Node* fs = put(fl, "CollisionShape3D", "Форма"); fs->set("size", Var::Vec3({side + 200, 1, side + 200}));
  Node* cam = put(root.get(), "Camera3D", "Камера", {0, 3, 0}); cam->set("current", Var::Bool(true));
  put(root.get(), "DirectionalLight3D", "Солнце", {0, 30, 0})->set("rotation", Var::Vec3({-.7f, .6f, 0})); put(root.get(), "WorldEnvironment", "Окружение");
  for (int i = 0; i < n; i++) {
    const vec3 at{(r01() - .5f) * side, 0, (r01() - .5f) * side}; const int k = i % 20; const std::string id = std::to_string(i);
    if (k < 7) { Node* m = put(root.get(), "MeshInstance3D", "Крутится" + id, at + vec3(0, 1, 0)); Node* r = put(m, "Rotator3D", "Вращение"); r->set("speed", Var::Vec3({r01() * 40, 90 + r01() * 90, 0})); if (i & 1) r->set("space", Var::Int(1)); }
    else if (k < 11) { Node* m = put(root.get(), "MeshInstance3D", "Качается" + id, at + vec3(0, 1, 0)); Node* o = put(m, "Oscillator3D", "Качание"); o->set("duration", Var::Float(.7f + r01() * 3)); o->set("pause", Var::Float(i & 1 ? .3f : 0)); o->set("mode", Var::Int(i / 20 % 3)); o->set("rotation_offset", Var::Vec3({0, 45, 0})); }
    else if (k < 13) { Node* p = put(root.get(), "Path3D", "Путь" + id, at); p->set("closed", Var::Bool(i / 20 % 2)); for (int q = 0; q < 4; q++) put(p, "Marker3D", "М" + std::to_string(q), {(q == 1 || q == 2) * 5.f, 0, (q > 1) * 5.f}); Node* f = put(p, "PathFollow3D", "Едет"); f->set("loop_mode", Var::Int(i / 20 % 2)); f->set("speed", Var::Float(1 + r01() * 3)); put(f, "MeshInstance3D", "Вагон"); }
    else if (k < 15) { Node* l = put(root.get(), "OmniLight3D", "Лампа" + id, at + vec3(0, 2, 0)); l->set("omni_range", Var::Float(6)); put(l, "LightFlicker3D", "Мерцание")->set("mode", Var::Int(i / 20 % 2)); }
    else if (k < 16) { Node* p = put(root.get(), "CPUParticles3D", "Искры" + id, at); p->set("amount", Var::Int(60)); }
    else if (k < 18 && chars) { Node* a = put(root.get(), "AutoCharacter3D", "Прохожий" + id, at); a->set("control", Var::Int(2)); }
    else if (k == 18) { Node* t = put(root.get(), "MeshInstance3D", "Растёт" + id, at); Node* o = put(t, "OverTime", "Рост"); o->set("duration", Var::Float(4 + r01() * 20)); o->set("curve", Var::Int(i / 20 % 4)); o->set("repeat", Var::Int(i / 20 % 3)); }
    else if (k == 19) { Node* t = put(root.get(), "MeshInstance3D", "Анимация" + id, at); Node* a = put(t, "AnimationPlayer", "Проигрыватель"); a->set("animations", Var::Str("anim ход|2|1\ntrack .|position|2\nkey 0|Vector3(" + std::to_string(at.x) + ", 0, " + std::to_string(at.z) + ")\nkey 1|Vector3(" + std::to_string(at.x + 3) + ", 1, " + std::to_string(at.z) + ")\nkey 2|Vector3(" + std::to_string(at.x) + ", 0, " + std::to_string(at.z) + ")\n")); a->set("autoplay", Var::Str("ход")); }
    else put(root.get(), "MeshInstance3D", "Камень" + id, at);
  }
  return root;
}
int benchWorld(int n, double seconds) {
  classdb::init(); Runtime R; R.embedded = false; loadSettings("", R.cfg); R.start(livingWorld(n, true), "");
  Runtime::FrameIn in; in.size = {1280, 720}; in.dt = 1 / 60.f; const int warm = 90, frames = (int)(seconds * 60); double t = 0, worst = 0;
  for (int f = 0; f < warm + frames; f++) { if (f == warm + frames / 2) R.scene->find("Камера")->set("rotation", Var::Vec3({0, 2.5f, 0}));   // камера резко повернулась: скрытое должно успеть вычислиться
    auto a = std::chrono::steady_clock::now(); R.update(in); const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count(); if (f >= warm) t += ms, worst = std::max(worst, ms); }
  double sig = 0; R.scene->walk([&](Node* q) { if (q->spatial()) sig += q->global().pos().y; });
  printf("Живой мир: объектов %d, кадр процессора %.2f мс (худший %.2f), спит %d из %d поведений, разбужено %d\n", n, t / frames, worst, R.beh.lazy.asleep, R.beh.lazy.units, R.beh.lazy.woken); return 0;
}

// ---------------- проверка: мир, который не обновлялся, неотличим от мира, который обновлялся ----------------
struct Trace { std::map<std::string, mat4> at; std::vector<std::string> events; std::map<std::string, double> num; int slept = 0; };
static const char* kSpy = R"(
function on_door() game_set("door", game_get("door", 0) + 1) end
function on_tree() game_set("tree", game_get("time", 0)) end
function on_train() game_set("train", game_get("time", 0)) end
function on_anim() game_set("anim", game_get("time", 0)) end
function on_town() game_set("town", game_get("time", 0)) end
local t, sum = 0, 0
function _physics_process(dt)
  t = t + dt; game_set("time", t)
  if math.floor(t * 60 + .5) % 90 == 0 then sum = sum + get_node("../Далеко/Флюгер").global_position.x + get_node("../Далеко/Флюгер").rotation.y; game_set("sum", sum) end
  if math.abs(t - 6) < dt * .5 then get_node("../Далеко/Мельница/Вращение").speed = Vector3(0, 300, 0) end
  if math.abs(t - 7) < dt * .5 then get_node("../Далеко").position = Vector3(5, 0, 400) end
  if math.abs(t - 8) < dt * .5 then get_node("../Далеко/Сломать").queue_free() end
end
)";
static const char* kShip = "local s = 0\nfunction _process(dt) s = s + dt; position.x = s end\nfunction _wake(seconds) s = s + seconds; position.x = s; game_set('wakes', game_get('wakes', 0) + 1) end\n";
static Trace live(bool lazyOn, const std::string& dir) {
  Runtime R; R.embedded = false; loadSettings("", R.cfg); R.cfg.lazy.on = lazyOn; R.cfg.lazy.near = 10; auto root = livingWorld(600, false);
  root->find("Камера")->set("position", Var::Vec3({0, 3, 200}));
  Node* far = put(root.get(), "Node3D", "Далеко", {0, 0, 400});
  Node* mill = put(far, "MeshInstance3D", "Мельница", {3, 0, 0}); put(mill, "Rotator3D", "Вращение")->set("speed", Var::Vec3({0, 30, 0}));
  Node* vane = put(far, "MeshInstance3D", "Флюгер", {-3, 0, 0}); { Node* o = put(vane, "Oscillator3D", "Качание"); o->set("offset", Var::Vec3({4, 0, 0})); o->set("rotation_offset", Var::Vec3({0, 90, 0})); o->set("duration", Var::Float(1.3f)); }
  Node* nest = put(far, "Node3D", "Карусель", {20, 0, 0}); put(nest, "Rotator3D", "Вращение"); Node* seat = put(nest, "MeshInstance3D", "Место", {4, 0, 0}); put(seat, "Oscillator3D", "Качание")->set("duration", Var::Float(.7f));
  Node* brk = put(far, "MeshInstance3D", "Сломать", {9, 0, 0}); put(brk, "Rotator3D", "Вращение");
  Node* door = put(far, "MeshInstance3D", "Дверь", {0, 0, 9}); Node* d = put(door, "Oscillator3D", "Качание"); d->set("duration", Var::Float(.9f)); d->set("pause", Var::Float(.25f)); d->conns.push_back({"reached_end", "../../../Наблюдатель", "on_door"});
  Node* tree = put(far, "MeshInstance3D", "Дерево", {0, 0, 14}); Node* ot = put(tree, "OverTime", "Рост"); ot->set("duration", Var::Float(9)); ot->conns.push_back({"finished", "../../../Наблюдатель", "on_tree"});
  Node* fire = put(far, "MeshInstance3D", "Костёр", {6, 0, 14}); { Node* o = put(fire, "OverTime", "Догорает"); o->set("what", Var::Int(3)); o->set("from", Var::Float(1)); o->set("to", Var::Float(0)); o->set("duration", Var::Float(5)); o->set("at_end", Var::Int(2)); }
  Node* path = put(far, "Path3D", "Дорога"); put(path, "Marker3D", "А", {0, 0, 0}); put(path, "Marker3D", "Б", {0, 0, 30}); Node* tr = put(path, "PathFollow3D", "Поезд"); tr->set("loop_mode", Var::Int(2)); tr->set("speed", Var::Float(4)); tr->conns.push_back({"finished", "../../../Наблюдатель", "on_train"});
  Node* an = put(far, "MeshInstance3D", "Сцена", {30, 0, 0}); Node* ap = put(an, "AnimationPlayer", "Проигрыватель"); ap->set("animations", Var::Str("anim раз|6.5|0\ntrack .|rotation|1\nkey 0|Vector3(0, 0, 0)\nkey 6.5|Vector3(0, 3, 0)\n")); ap->set("autoplay", Var::Str("раз")); ap->conns.push_back({"animation_finished", "../../../Наблюдатель", "on_anim"});
  Node* ship = put(far, "MeshInstance3D", "Корабль", {0, 0, 60}); ship->script = dir + "/ship.lua";
  // торговец идёт в город за 60 м; на дороге стена и подъём на ступень
  Node* gr = put(root.get(), "StaticBody3D", "Земля", {-60, -.5f, 330}); put(gr, "CollisionShape3D", "Форма")->set("size", Var::Vec3({30, 1, 80})); Node* st = put(root.get(), "StaticBody3D", "Ступень", {-60, 0, 356}); put(st, "CollisionShape3D", "Форма")->set("size", Var::Vec3({30, .5f, 20}));
  Node* wall = put(root.get(), "StaticBody3D", "Стена", {-60, 1, 330}); put(wall, "CollisionShape3D", "Форма")->set("size", Var::Vec3({6, 3, 1.5f}));
  Node* man = put(root.get(), "AutoCharacter3D", "Торговец", {-60, 0, 300}); man->conns.push_back({"arrived", "../Наблюдатель", "on_town"});
  Node* spy = put(root.get(), "Node", "Наблюдатель"); spy->script = dir + "/spy.lua";
  R.start(std::move(root), ""); beh::autoWalk(R, R.scene->find("Торговец"), {-60, 0, 360}, false);
  Trace T; Runtime::FrameIn in; in.size = {1280, 720}; in.dt = 1 / 60.f; int peak = 0;
  auto snap = [&](const char* tag) { std::vector<Node*> l; R.scene->walk([&](Node* q) { l.push_back(q); }); for (Node* q : l) lazy::touch(R, q);
    for (Node* q : l) if (q->spatial() && q->type != "AutoCharacter3D" && q->type != "Camera3D") T.at[std::string(tag) + " " + q->path()] = q->global(); };
  Node* cam = R.scene->find("Камера");
  for (int f = 0; f < 60 * 24; f++) {   // камера смотрит вперёд, а мир «Далеко» — за спиной; на 15-й секунде оборачивается, потом снова отворачивается
    if (f == 900) cam->set("rotation", Var::Vec3({0, PI, 0})); if (f == 1100) cam->set("rotation", Var::Vec3({0, 0, 0}));
    R.update(in); peak = std::max(peak, R.beh.lazy.asleep); if (f == 500) snap("8 с"); if (f == 905) { snap("вернулись"); Node* m = R.scene->find("Торговец"); T.num["торговец z"] = m->global().pos().z; T.num["торговец y"] = m->global().pos().y; } if (f == 1439) snap("конец"); }
  for (auto& v : R.vars) if (v.second.t != Var::STRING) T.num[v.first] = v.second.num();
  T.num["ошибок скриптов"] = R.errorsTotal; for (auto& e : R.errors) printf("  %s:%d %s\n", e.file.c_str(), e.line, e.msg.c_str());
  T.num["костёр"] = R.scene->find("Далеко/Костёр") ? 1 : 0; T.num["сломать"] = R.scene->find("Далеко/Сломать") ? 1 : 0; T.slept = peak; return T;
}
int worldTest() {
  classdb::init(); const std::string dir = std::filesystem::temp_directory_path().string() + "/quanta_world_test"; fs::mkdirs(dir); fs::writeText(dir + "/spy.lua", kSpy); fs::writeText(dir + "/ship.lua", kShip);
  Trace a = live(false, dir), b = live(true, dir); int bad = 0, n = 0; float worst = 0; std::string who;
  auto check = [&](bool ok, const std::string& what) { n++; if (!ok) bad++, printf("  НЕТ  %s\n", what.c_str()); };
  check(b.slept > 200, "усыпляется большинство невидимого (наибольшее число спящих: " + std::to_string(b.slept) + ")");
  check(a.at.size() == b.at.size(), "объектов поровну: " + std::to_string(a.at.size()) + " и " + std::to_string(b.at.size()));
  int off = 0; for (auto& kv : a.at) { auto it = b.at.find(kv.first); if (it == b.at.end()) { check(false, "пропал " + kv.first); continue; } float e = 0; for (int i = 0; i < 16; i++) e = std::max(e, std::fabs(kv.second.m[i] - it->second.m[i])); if (e > worst) worst = e, who = kv.first; if (e > .02f && off++ < 10) check(false, kv.first + ": расхождение " + std::to_string(e)); n++; }
  for (auto& kv : a.num) { const double x = kv.second, y = b.num.count(kv.first) ? b.num[kv.first] : -1e9; const bool walk = kv.first == "town" || kv.first == "торговец z"; printf("  %-18s всегда %10.3f   лениво %10.3f\n", kv.first.c_str(), x, y); if (kv.first == "wakes") continue; check(std::fabs(x - y) <= (walk ? std::max(1.5, std::fabs(x) * .15) : kv.first == "sum" ? .5 : .06), kv.first); }
  check(b.num.count("wakes") && b.num["wakes"] >= 1, "_wake вызван");
  printf("Ленивый мир: проверок %d, ошибок %d, наибольшее расхождение положений %.5f (%s), спало до %d поведений\n", n, bad, worst, who.c_str(), b.slept); return bad ? 1 : 0;
}

// ---------------- толпа ----------------
static Node* wall(Node* root, const std::string& nm, vec3 at, vec3 size, float yaw = 0) { Node* w = put(root, "StaticBody3D", nm, at); w->set("rotation", Var::Vec3({0, yaw, 0})); put(w, "CollisionShape3D", "Форма")->set("size", Var::Vec3(size)); return w; }
static std::unique_ptr<Node> crowdWorld(int n, bool maze) {
  auto root = makeNode("Node3D", "Мир"); s_rng = 99; wall(root.get(), "Пол", {0, -.5f, 0}, {400, 1, 400}); put(root.get(), "Camera3D", "Камера", {0, 30, 60});
  Node* t = put(root.get(), "Node3D", "Цель", {0, 0, 0}); t->groups.push_back("игрок");
  if (maze) { wall(root.get(), "Дно", {0, 1.5f, 5}, {16, 3, .5f}); wall(root.get(), "Левая", {-8, 1.5f, -1}, {.5f, 3, 12}); wall(root.get(), "Правая", {8, 1.5f, -1}, {.5f, 3, 12}); }   // подкова: прямой путь ведёт в тупик
  else for (int i = 0; i < 40; i++) wall(root.get(), "Стена" + std::to_string(i), {(r01() - .5f) * 90, 1.5f, (r01() - .5f) * 90}, {2 + r01() * 7, 3, 1 + r01() * 3}, r01() * 3);
  for (int i = 0; i < n; i++) { const float a = maze ? .6f + r01() * 1.9f : r01() * 6.283f, r = maze ? 18 + r01() * 14 : 15 + r01() * 45; put(root.get(), "AutoCharacter3D", "Житель" + std::to_string(i), {std::cos(a) * r, 0, std::sin(a) * r})->set("control", Var::Int(1)); }
  return root;
}
static bool inWall(Runtime& R, vec3 p) { R.world.ghosts = true; const bool in = !R.world.overlapSphere(p + vec3(0, .9f, 0), .1f).empty(); R.world.ghosts = false; return in; }
int benchCrowd(int n, double seconds) {
  classdb::init(); Runtime R; R.embedded = false; loadSettings("", R.cfg); R.cfg.lazy.on = false; R.start(crowdWorld(n, false), "");
  Runtime::FrameIn in; in.size = {1280, 720}; in.dt = 1 / 60.f; double t = 0, worst = 0; int thoughts = 0, inside = 0, samples = 0; Node* g = R.scene->find("Цель"); std::vector<Node*> who; for (auto& c : R.scene->children) if (c->type == "AutoCharacter3D") who.push_back(c.get());
  const int warm = 120, frames = (int)(seconds * 60);
  for (int f = 0; f < warm + frames; f++) { const float w = f / 60.f; g->set("position", Var::Vec3({std::sin(w * .25f) * 25, 0, std::cos(w * .33f) * 25})); auto a = std::chrono::steady_clock::now(); R.update(in);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count(); if (f >= warm) t += ms, worst = std::max(worst, ms); if (f >= warm) thoughts = std::max(thoughts, (int)R.crowd.perSecond); if (f % 30 == 0) for (Node* q : who) inside += inWall(R, q->global().pos()), samples++; }
  double d = 0; for (Node* q : who) d += length(q->global().pos() - g->global().pos()) / who.size();
  printf("Толпа: %d персонажей, кадр процессора %.2f мс (худший %.2f), расчётов пути в секунду %d, в стене %.2f%% времени, до цели в среднем %.1f м\n", n, t / frames, worst, thoughts, 100.0 * inside / std::max(samples, 1), d); return 0;
}
int crowdTest() {
  classdb::init(); int bad = 0, n = 0; auto check = [&](bool ok, const std::string& what) { n++; if (!ok) bad++; printf("  %s %s\n", ok ? "[ OK ]" : "[ НЕТ ]", what.c_str()); };
  auto num = [](double v) { char b[32]; snprintf(b, sizeof b, "%.2f", v); return std::string(b); };
  auto run = [&](bool on, int count, float& reached, float& inside, float& spread, float& close) {
    Runtime R; R.embedded = false; loadSettings("", R.cfg); R.cfg.crowd.on = on; R.cfg.lazy.on = false; R.start(crowdWorld(count, true), ""); Runtime::FrameIn in; in.size = {1280, 720}; in.dt = 1 / 60.f; std::vector<Node*> who; for (auto& c : R.scene->children) if (c->type == "AutoCharacter3D") who.push_back(c.get());
    int bads = 0, all = 0; for (int f = 0; f < 60 * 45; f++) { R.update(in); if (f % 10 == 0) for (Node* q : who) bads += inWall(R, q->global().pos()), all++; }
    int ok = 0; for (Node* q : who) { const vec3 p = q->global().pos(); ok += length(p) < 7.8f && p.z < 5; } reached = (float)ok / who.size(); inside = (float)bads / all;
    close = 9; for (size_t i = 0; i < who.size(); i++) for (size_t j = 0; j < i; j++) close = std::min(close, length(who[i]->global().pos() - who[j]->global().pos()));
    // цель убежала: кто когда тронется
    std::vector<vec3> at; for (Node* q : who) at.push_back(q->global().pos()); std::vector<float> go(who.size(), -1); R.scene->find("Цель")->set("position", Var::Vec3({0, 0, -30}));
    for (int f = 0; f < 120; f++) { R.update(in); for (size_t i = 0; i < who.size(); i++) if (go[i] < 0 && length(who[i]->global().pos() - at[i]) > .15f) go[i] = f / 60.f; } float lo = 9, hi = 0; for (float g : go) if (g >= 0) lo = std::min(lo, g), hi = std::max(hi, g); spread = hi - lo; };
  float a, b, c, d, a0, b0, c0, d0; run(true, 40, a, b, c, d); run(false, 40, a0, b0, c0, d0);
  printf("  подкова, 40 персонажей: дошли %.0f%% (поодиночке %.0f%%), в стене %.2f%% (%.2f%%), старт вразброс %.2f с (%.2f), ближе всех %.2f м (%.2f)\n", a * 100, a0 * 100, b * 100, b0 * 100, c, c0, d, d0);
  check(a > .95f, "из тупика выходят в обход: дошли " + num(a * 100) + "%"); check(b < .002f, "никто не стоит в стене: " + num(b * 100) + "%"); check(c > .25f, "трогаются не разом: " + num(c) + " с"); check(d > .25f, "не слипаются: " + num(d) + " м");
  // один заблудившийся: поле строится и для него
  { Runtime R; R.embedded = false; loadSettings("", R.cfg); R.cfg.lazy.on = false; auto root = crowdWorld(1, true); Node* q = root->find("Житель0"); q->set("control", Var::Int(0)); q->set("position", Var::Vec3({0, 0, 14})); R.start(std::move(root), ""); q = R.scene->find("Житель0"); beh::autoWalk(R, q, {0, 0, 0}, false);
    Runtime::FrameIn in; in.size = {1280, 720}; in.dt = 1 / 60.f; int f = 0; for (; f < 60 * 60 && length(q->global().pos()) > .5f; f++) R.update(in); check(length(q->global().pos()) < .5f, "одиночка обошёл подкову за " + num(f / 60.0) + " с"); }
  // brain(): один расчёт на группу
  { const std::string dir = std::filesystem::temp_directory_path().string() + "/quanta_world_test"; fs::mkdirs(dir);
    fs::writeText(dir + "/mind.lua", "function _process(dt)\n  local side = position.x > 0 and 'право' or 'лево'\n  local d = brain('страж', side, function(me) game_add('calls', 1); return side end, 0.5)\n  if d ~= side then game_add('wrong', 1) end\n  game_add('asks', 1)\nend\n");
    auto root = makeNode("Node3D", "Мир"); for (int i = 0; i < 200; i++) put(root.get(), "Node3D", "Страж" + std::to_string(i), {i % 2 ? 1.f : -1.f, 0, 0})->script = dir + "/mind.lua"; Runtime R; R.embedded = false; loadSettings("", R.cfg); R.start(std::move(root), ""); Runtime::FrameIn in; in.size = {1280, 720}; in.dt = 1 / 60.f; for (int f = 0; f < 600; f++) R.update(in);
    const double calls = R.vars["calls"].num(), asks = R.vars["asks"].num(); check(calls <= 44 && calls >= 36 && R.vars["wrong"].num() == 0 && !R.errorsTotal, "brain(): " + num(asks) + " вопросов — " + num(calls) + " решений"); for (auto& e : R.errors) printf("    %s\n", e.msg.c_str()); }
  printf("Толпа: проверок %d, ошибок %d\n", n, bad); return bad ? 1 : 0;
}
}
