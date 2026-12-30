// Quanta: выполнение команд «Авто-персонажем»: «подбеги к ящику и перепрыгни его», «сделай 3 шага назад, потом поклонись».
// Разбор фраз — scene/commands.cpp; здесь команды превращаются в движение, прыжки, повороты и жесты.
#include "behaviors.h"
#include "runtime.h"
#include "../scene/auto_char.h"
#include "../scene/world.h"
#include "../core/util.h"
#include <algorithm>
#include <cmath>

namespace beh {
using game::Runtime;
namespace {
vec3 flat(vec3 v) { v.y = 0; return v; }
vec3 norm(vec3 v) { float l = length(v); return l > 1e-5f ? v / l : vec3(0, 0, 0); }
vec3 ahead(float yaw) { return {std::sin(yaw), 0, std::cos(yaw)}; }
float yawOf(vec3 d) { return std::atan2(d.x, d.z); }

bool inside(const Node* n, const Node* top) { for (const Node* q = n; q; q = q->parent) if (q == top) return true; return false; }
std::vector<uint64_t> selfIds(Node* n) {
  std::vector<uint64_t> ids; Node* actor = n->parent && n->parent->is("CharacterBody3D") ? n->parent : n;
  for (Node* q = actor; q; q = q->parent) ids.push_back(q->id);
  actor->walk([&](Node* q) { ids.push_back(q->id); });
  return ids;
}
AABB boxOf(Node* n) {
  AABB b; n->walk([&](Node* q) { if (q->freed || !q->spatial()) return; AABB w = world::worldBox(q); if (w.valid()) { b.add(w.lo); b.add(w.hi); } });
  if (!b.valid()) { vec3 p = n->global().pos(); b.add(p - vec3(.2f, 0, .2f)); b.add(p + vec3(.2f, .4f, .2f)); }
  return b;
}

// ---- поиск объекта по слову: «к ящику» → узел «Ящик», «Box» или из группы «ящик» ----
const char* SAME[][5] = {{"ящик", "короб", "crate", "box"}, {"куб", "cube", "box"}, {"шар", "мяч", "ball", "sphere"}, {"дверь", "door"}, {"дерево", "tree"}, {"стол", "table"}, {"стул", "chair"},
  {"дом", "house"}, {"камень", "камню", "rock", "stone"}, {"машина", "car"}, {"забор", "изгородь", "fence"}, {"стена", "wall"}, {"враг", "enemy"}, {"монета", "coin"}, {"барьер", "препятствие", "barrier", "obstacle"},
  {"игрок", "player"}, {"бочка", "barrel"}, {"скамейка", "лавка", "bench"}, {"кровать", "bed"}, {"цель", "target"}, {"точка", "метка", "point", "marker"}, {"цилиндр", "cylinder"}, {"платформа", "platform"}};
std::vector<std::string> words(const std::string& s) {
  std::vector<std::string> out; std::string cur; unsigned char prev = 0;
  auto flush = [&] { if (!cur.empty()) out.push_back(cmds::stem(cur)); cur.clear(); };
  for (unsigned char c : s) {
    bool digit = c >= '0' && c <= '9', sep = c < 128 && !std::isalpha(c);
    bool hump = c >= 'A' && c <= 'Z' && prev >= 'a' && prev <= 'z';   // BigBox → big box
    if (sep || digit) flush(); else { if (hump) flush(); cur += (char)c; }
    prev = c;
  }
  flush(); return out;
}
bool alike(const std::string& a, const std::string& b) {
  if (a.empty() || b.empty()) return false;
  if (a == b) return true;
  for (auto& g : SAME) { bool ha = false, hb = false; for (const char* w : g) if (w) { std::string s = cmds::stem(w); ha |= s == a; hb |= s == b; } if (ha && hb) return true; }
  return false;
}
Node* findByWord(Runtime& R, Node* self, const std::string& what) {
  if (!R.scene) return nullptr;
  std::vector<std::string> want = words(what); if (want.empty()) return nullptr;
  Node* actor = self->parent && self->parent->is("CharacterBody3D") ? self->parent : self;
  vec3 me = self->global().pos(); Node* best = nullptr; float bestScore = 1e30f;
  R.scene->walk([&](Node* q) {
    if (q->freed || !q->spatial() || inside(q, actor) || inside(actor, q) || q->is("Camera3D")) return;
    std::vector<std::string> names = words(q->name); for (auto& g : q->groups) for (auto& w : words(g)) names.push_back(w);
    int hit = 0; bool noun = false;
    for (size_t i = 0; i < want.size(); i++) for (auto& nm : names) if (alike(want[i], nm)) { hit++; if (i + 1 == want.size()) noun = true; break; }
    if (!noun) return;
    float score = length(flat(q->global().pos() - me)) - hit * 1000.f;   // сначала те, где совпало больше слов, потом ближние
    if (score < bestScore) best = q, bestScore = score;
  });
  return best;
}
// камера, привязанная к самому персонажу: идти «к ней» можно только в то место, где она была в момент команды
bool carried(Runtime& R, Node* cam, Node* self) {
  Node* actor = self->parent && self->parent->is("CharacterBody3D") ? self->parent : self;
  for (Node* q = cam; q; q = q->parent) {
    if (q == actor) return true;
    for (auto& ch : q->children) if (ch->type == "Follow3D" || ch->type == "RemoteTransform3D") if (Node* t = findTarget(R, ch.get(), ch->s("target"))) if (inside(t, actor) || inside(actor, t)) return true;
  }
  return false;
}
// «ко мне»: объект из группы «player»/«игрок», иначе камера
bool findMe(Runtime& R, Node* self, vec3& p, Node*& node) {
  node = nullptr;
  for (const char* g : {"@player", "@игрок"}) if (Node* q = findTarget(R, self, g)) if (q->spatial() && !inside(self, q) && !inside(q, self)) { node = q; p = q->global().pos(); return true; }
  if (Node* cam = R.currentCamera()) { p = cam->global().pos(); return true; }
  return false;
}
struct Aim { vec3 point; Node* node = nullptr; AABB box; bool me = false; };
bool aim(Runtime& R, Node* self, const std::string& word, Aim& a) {
  if (word.empty()) return false;
  if (word == "@me") { a.me = true; if (!findMe(R, self, a.point, a.node)) return false; if (a.node) a.box = boxOf(a.node); return true; }
  a.node = findByWord(R, self, word); if (!a.node) return false;
  a.box = boxOf(a.node); a.point = (a.box.lo + a.box.hi) * .5f; return true;
}
// на сколько не доходить до середины объекта, подходя с этой стороны
float reach(const Aim& a, vec3 d, float gap) {
  if (!a.node) return a.me ? 2.f : gap;
  float hx = (a.box.hi.x - a.box.lo.x) * .5f, hz = (a.box.hi.z - a.box.lo.z) * .5f;
  return std::min(hx / std::max(std::fabs(d.x), 1e-3f), hz / std::max(std::fabs(d.z), 1e-3f)) + gap;
}

struct Obstacle { float dist = 0, height = 0, depth = .3f, angle = 0; bool tooHigh = false; };
// что впереди: расстояние, высота над ногами и толщина препятствия — лучами
bool probe(Runtime& R, Node* n, vec3 feet, vec3 d, float range, float maxH, const std::vector<uint64_t>& skip, Obstacle& o) {
  vec3 side = cross(vec3(0, 1, 0), d) * .2f; float best = 1e9f; vec3 at;
  for (float y : {.12f, .3f, .55f, .85f, 1.2f}) for (float k : {-1.f, 0.f, 1.f}) {
    vec3 from = feet + side * k + vec3(0, y, 0); phys::Hit hit;
    if (R.world.raycast(from, from + d * range, hit, skip) && hit.normal.y < .7f && hit.t < best) best = hit.t, at = hit.pos - side * k;
  }
  if (best > range) return false;
  o.dist = std::max(length(flat(at - feet)), .05f);
  auto topAt = [&](float s, float& y) { vec3 p = feet + d * s; phys::Hit hit; if (!R.world.raycast(p + vec3(0, maxH + .3f, 0), p + vec3(0, -.3f, 0), hit, skip)) return false; y = hit.pos.y; return true; };
  float top = 0;
  if (!topAt(o.dist + .06f, top) || top - feet.y > maxH) { o.tooHigh = true; o.height = maxH; return true; }
  o.height = std::max(top - feet.y, .1f); o.depth = .1f;
  for (float s = .25f; s < 4.f; s += .2f) { float y; if (topAt(o.dist + s, y) && y > feet.y + o.height * .5f) { o.depth = s + .1f; o.height = std::max(o.height, y - feet.y); } else break; }
  return true;
}
const char* typeName(const cmds::Cmd& c) {
  switch (c.type) { case cmds::Move: return c.run ? "бежит" : "идет"; case cmds::Goto: return "идет к цели"; case cmds::Follow: return "следует"; case cmds::Away: return "отходит"; case cmds::Around: return "обходит";
    case cmds::Jump: return c.jump == cmds::JumpOver ? "перепрыгивает" : c.jump == cmds::JumpOnto ? "запрыгивает" : "прыгает"; case cmds::Turn: case cmds::Look: return "поворачивается"; case cmds::Wander: return "гуляет"; case cmds::Wait: return "ждет"; default: return ""; }
}
bool lastingPose(const std::string& p) { for (const char* s : {"садится", "спит", "умирает", "приседает"}) if (p.rfind(s, 0) == 0) return true; return false; }

// разобрать фразу, подставив выученные слова (teach)
void expand(Runtime& R, const std::string& text, const std::vector<std::string>& own, std::vector<cmds::Cmd>& out, std::vector<std::string>& unknown, int depth) {
  cmds::Result r = cmds::parse(text, own);
  for (auto& u : r.unknown) unknown.push_back(u);
  for (auto& c : r.list) {
    auto w = c.type == cmds::Gesture ? R.beh.words.find(c.phrase) : R.beh.words.end();
    if (w == R.beh.words.end()) { out.push_back(c); continue; }
    if (depth < 4) for (int i = 0; i < std::min(c.repeat, 20) && out.size() < 200; i++) expand(R, w->second, own, out, unknown, depth + 1);
  }
}
}

void cancelCommand(Runtime& R, Node* n) {
  auto it = R.beh.st.find(n->id); if (it == R.beh.st.end() || !it->second.prog.active()) return;
  it->second.prog = Program(); autochar::stopAll(n);
}

bool command(Runtime& R, Node* n, const std::string& text) {
  if (!n || n->type != "AutoCharacter3D") return false;
  std::vector<std::string> own = autochar::animNames(n); for (auto& w : R.beh.words) own.push_back(w.first);
  std::vector<cmds::Cmd> list; std::vector<std::string> unknown; expand(R, text, own, list, unknown, 0);
  if (list.empty()) {
    logw("Авто-персонаж %s: не понял «%s»", n->name.c_str(), text.c_str());
    R.emitSignalVar(n, "unknown_command", Var::Str(text)); return false;
  }
  if (!unknown.empty()) { std::string u; for (auto& w : unknown) u += (u.empty() ? "" : ", ") + w; logf("Авто-персонаж %s: в «%s» непонятно: %s", n->name.c_str(), text.c_str(), u.c_str()); }
  St& s = R.beh.st[n->id];
  // жест на ходу не останавливает: «помаши», пока им управляют клавишами или скриптом
  bool arms = list.size() == 1 && (list[0].type == cmds::Gesture || (list[0].type == cmds::Pose && (list[0].phrase.rfind("машет", 0) == 0 || list[0].phrase.rfind("радуется", 0) == 0 || list[0].phrase.rfind("колдует", 0) == 0)));
  if (arms && !s.prog.active() && length(s.walk) > .2f) {
    if (list[0].type == cmds::Gesture) autochar::play(n, list[0].phrase, list[0].repeat); else autochar::say(n, list[0].phrase);
    return true;
  }
  autochar::stopAll(n);
  s.hasGoal = false; s.halted = false; s.prog = Program(); s.prog.list = std::move(list); s.prog.text = text; s.prog.left = s.prog.list[0].repeat;
  return true;
}

void teach(Runtime& R, const std::string& word, const std::string& phrase) { if (phrase.empty()) R.beh.words.erase(word); else R.beh.words[word] = phrase; }

std::string commandStatus(Runtime& R, Node* n) {
  auto it = R.beh.st.find(n->id);
  if (it != R.beh.st.end() && it->second.prog.active()) { const char* t = typeName(it->second.prog.list[it->second.prog.at]); if (*t) return t; }
  return autochar::doing(n);
}

// один шаг физики: что делать ногами по текущей команде
void commandStep(Runtime& R, Node* n, St& s, float h, bool ground, CharStep& out) {
  Program& P = s.prog;
  vec3 feet = n->global().pos();
  float walk = n->f("walk_speed"), run = std::max(n->f("run_speed"), walk), g = std::max(length(R.world.gravity), .01f), jh = std::max(n->f("jump_height"), .1f);
  auto next = [&] {
    autochar::walkWith(n, "", false); P.at++; P.phase = 0; P.t = 0; P.still = 0; P.node = 0;
    if (P.at < P.list.size()) P.left = P.list[P.at].repeat;
    else { std::string text = P.text; P = Program(); R.emitSignalVar(n, "command_finished", Var::Str(text)); }
  };
  auto warn = [&](const std::string& msg) { logw("Авто-персонаж %s: %s", n->name.c_str(), msg.c_str()); };
  if (!P.active()) return;
  if (P.t == 0) P.last = feet;
  cmds::Cmd c = P.list[P.at];   // копия: next() и сигналы могут заменить программу
  float yaw = autochar::facing(n);
  P.t += h;
  // идём в точку; false — пришли или дальше не получается
  auto go = [&](vec3 to, float stop, bool fast, float mul) {
    vec3 d = flat(to - feet); float dist = length(d); if (dist <= stop) return false;
    float v = (fast ? run : walk) * clampf(mul, .2f, 2.5f);
    out.dir = d / dist; out.speed = dist - stop < .5f ? std::min(v, std::max((dist - stop) * 4.f, .6f)) : v; out.dist = dist - stop; out.avoid = true;
    return true;
  };
  // застрял: долго почти на месте
  auto stuck = [&](float limit) {
    if (length(flat(feet - P.last)) > .25f) { P.last = feet; P.still = 0; } else P.still += h;
    return P.still > limit;
  };
  auto startWalk = [&] { P.phase = 1; P.t = 0; P.still = 0; P.last = feet; P.start = feet; if (!c.overlay.empty()) autochar::walkWith(n, c.overlay, c.overlayPose); };

  switch (c.type) {
    case cmds::Stop: autochar::stopAll(n); s.hasGoal = false; s.halted = true; next(); break;
    case cmds::StandUp: if (!P.phase) { autochar::stopAll(n); P.phase = 1; } if (P.t > .5f) next(); break;
    case cmds::Wait: if (P.t > (c.seconds > 0 ? c.seconds : 1.f) * c.repeat) next(); break;
    case cmds::Turn: case cmds::Look: {
      if (!P.phase) {
        float to = yaw; Aim a;
        if (!c.target.empty()) { if (aim(R, n, c.target, a)) to = yawOf(flat(a.point - feet)); else warn("не вижу «" + c.target + "»"); }
        else if (c.angle != 0) to = yaw + (c.dir == 'R' ? -1.f : 1.f) * c.angle * PI / 180;
        else if (c.dir == 'L') to = yaw + PI / 2; else if (c.dir == 'R') to = yaw - PI / 2; else if (c.dir == 'B') to = yaw + PI;
        autochar::face(n, to, .6f); P.phase = 1; P.t = 0;
      }
      if (P.t > .65f) next();
    } break;
    case cmds::Move: case cmds::Away: {
      if (!P.phase) {
        float off = c.dir == 'B' ? PI : c.dir == 'L' ? PI / 2 : c.dir == 'R' ? -PI / 2 : 0.f;
        P.dir = ahead(yaw + off); Aim a;
        if (c.type == cmds::Away) { if (!c.target.empty() && aim(R, n, c.target, a) && length(flat(feet - a.point)) > .1f) P.dir = norm(flat(feet - a.point)); else if (!c.dir) P.dir = ahead(yaw + PI); }
        float v = (c.run ? run : walk) * c.speed;
        float d = c.dist > 0 ? c.dist : c.seconds > 0 ? v * c.seconds : (c.run ? 6.f : c.type == cmds::Away ? 4.f : 3.f) * c.power * c.repeat;
        P.goal = feet + P.dir * d; P.node = 0; startWalk();
      }
      float v = (c.run ? run : walk) * c.speed;
      bool on = go(P.goal, .12f, c.run, c.speed) && !stuck(2.5f) && P.t < length(flat(P.goal - P.start)) / std::max(v, .1f) * 2.5f + 3 && !(c.seconds > 0 && P.t > c.seconds);
      if (!on) { out.speed = 0; next(); }
    } break;
    case cmds::Goto: case cmds::Follow: {
      Aim a; std::string word = c.target.empty() ? "@me" : c.target;
      if (!aim(R, n, word, a)) { warn("не вижу «" + word + "»"); next(); break; }
      if (!P.phase) { startWalk(); P.node = 0; if (a.me && !a.node) if (Node* cam = R.currentCamera()) if (carried(R, cam, n)) { P.node = 1; P.goal = a.point; } }
      bool fixed = P.node == 1 && a.me && !a.node; if (fixed) a.point = P.goal;
      if (a.node) out.skip = a.node->id;
      vec3 d = flat(a.point - feet); float dist = length(d), stop = c.type == cmds::Follow ? std::max(reach(a, norm(d), .9f), 1.8f) : reach(a, norm(d), .5f);
      bool fast = c.run || (c.type == cmds::Follow && dist > n->f("run_distance"));
      if (c.type == cmds::Follow && !fixed) { if (go(a.point, stop + (length(s.walk) > .05f ? 0 : .4f), fast, c.speed)) {} else autochar::face(n, yawOf(d), .1f); if (c.seconds > 0 && P.t > c.seconds) next(); }
      else if (!go(a.point, stop, fast, c.speed) || stuck(3.f) || P.t > 40) { out.speed = 0; if (dist > .05f) autochar::face(n, yawOf(d), .4f); R.emitSignal(n, "arrived"); next(); }
    } break;
    case cmds::Around: {
      Aim a; bool has = !c.target.empty() && aim(R, n, c.target, a);
      if (!c.target.empty() && !has) warn("не вижу «" + c.target + "»");
      if (!P.phase) {
        vec3 center = has ? a.point : feet + ahead(yaw + PI / 2) * 1.6f;
        P.vfwd = has ? std::max(std::hypot(a.box.hi.x - a.box.lo.x, a.box.hi.z - a.box.lo.z) * .5f + .8f, 1.3f) : 1.6f;   // радиус
        P.goal = center; vec3 from = flat(feet - center); P.vup = yawOf(length(from) > .05f ? from : ahead(yaw)); P.left = 0; startWalk();
      }
      vec3 p = P.goal + ahead(P.vup + P.left * PI / 4) * P.vfwd;
      if (!go(p, .25f, c.run, c.speed)) { P.left++; go(P.goal + ahead(P.vup + P.left * PI / 4) * P.vfwd, .25f, c.run, c.speed); }
      out.avoid = false; out.dist = 1e9f;
      if (P.left > 8 * std::max(c.repeat, 1) || stuck(2.5f) || P.t > 60) { out.speed = 0; next(); }
    } break;
    case cmds::Wander: {
      if (!P.phase) { P.start = feet; P.phase = 1; P.vup = 0; P.goal = feet; if (!c.overlay.empty()) autochar::walkWith(n, c.overlay, c.overlayPose); }
      if (P.vup > 0) { P.vup -= h; if (P.vup <= 0) { uint64_t k = n->id * 2654435761u + (uint64_t)R.physFrames * 40503u; float ang = (float)(k % 628) * .01f, r = n->f("radius") * (.3f + .7f * (float)((k / 628) % 100) * .01f); P.goal = P.start + ahead(ang) * r; P.last = feet; P.still = 0; } }
      else if (!go(P.goal, .25f, false, c.speed) || stuck(1.5f)) { P.vup = 1.2f; out.speed = 0; P.still = 0; }
      if (c.seconds > 0 && P.t > c.seconds) next();
    } break;
    case cmds::Jump: {
      auto launch = [&](vec3 d, float up, float fwd) { P.dir = d; P.vup = up; P.vfwd = fwd; P.phase = 2; P.t = 0; out.jump = up; out.air = true; out.dir = d; out.speed = fwd; };
      auto plain = [&](cmds::JumpMode m) {   // прыжок без препятствия
        float power = clampf(c.power, .4f, 2.2f); vec3 d = ahead(yaw); float high = jh, far = 0;
        if (m == cmds::JumpUp) high = jh * .6f * power;
        else if (m == cmds::JumpBack) { d = ahead(yaw + PI); high = jh * .45f; far = 1.3f * power; }
        else if (m == cmds::JumpSide) { d = ahead(yaw + (c.dir == 'R' ? -PI / 2 : PI / 2)); high = jh * .45f; far = 1.2f * power; }
        else if (m == cmds::JumpOff) {   // ищем край, с которого прыгать: сначала впереди, потом по сторонам
          high = jh * .35f; far = 1.6f * power; std::vector<uint64_t> skip = selfIds(n); bool edge = false;
          for (float ang : {0.f, .8f, -.8f, 1.6f, -1.6f, PI}) {
            for (float at = .2f; at < 3.5f && !edge; at += .2f) {
              vec3 p = feet + ahead(yaw + ang) * at; phys::Hit hit;
              if (!R.world.raycast(p + vec3(0, .3f, 0), p + vec3(0, -20, 0), hit, skip) || hit.pos.y < feet.y - .2f) { edge = true; far = at + .7f; d = ahead(yaw + ang); }
            }
            if (edge) break;
          }
        }
        else { high = jh * .7f; far = 2.f * power; }
        float up = std::sqrt(2 * g * high), air = 2 * up / g;
        if (m == cmds::JumpBack || m == cmds::JumpSide) autochar::face(n, yaw, air + .15f); else if (far > 0) autochar::face(n, yawOf(d), .1f);
        launch(d, up, far / air);
      };
      if (P.phase == 0) {
        // названный объект далеко — сначала добежать: по пути могут быть другие препятствия (их перепрыгнет сам)
        if ((c.jump == cmds::JumpOver || c.jump == cmds::JumpOnto || c.jump == cmds::JumpAuto) && !c.target.empty() && c.target != "@me" && P.t < 25) {
          Aim a; if (aim(R, n, c.target, a) && a.node) {
            vec3 d = norm(flat(a.point - feet)); float face = length(flat(a.point - feet)) - reach(a, d, 0);
            if (face > 2.2f && !stuck(3.f)) { go(a.point, reach(a, d, 2.f), c.run || face > 4, c.speed); out.skip = a.node->id; break; }
          }
        }
        if (!ground) break;
        if (c.jump == cmds::JumpUp || c.jump == cmds::JumpBack || c.jump == cmds::JumpSide || c.jump == cmds::JumpOff || c.jump == cmds::JumpForward) { plain(c.jump); break; }
        // перепрыгнуть или запрыгнуть: найти препятствие
        Aim a; bool has = !c.target.empty() && c.target != "@me" && aim(R, n, c.target, a);
        if (!c.target.empty() && c.target != "@me" && !has) warn("не вижу «" + c.target + "», прыгаю через то, что впереди");
        float maxH = std::max(jh * 2.4f, autochar::heightOf(n) * 1.15f), range = c.jump == cmds::JumpAuto ? 2.5f : 8.f, base = yaw;
        std::vector<uint64_t> skip = selfIds(n);
        if (has) {
          base = yawOf(flat(a.point - feet)); range = length(flat(a.point - feet)) + 1;
        }
        Obstacle o; bool found = false; float bestScore = 1e9f;
        for (float ang : {0.f, .35f, -.35f, .7f, -.7f, 1.15f, -1.15f}) {
          if (has && ang != 0) break;
          if (c.jump == cmds::JumpAuto && std::fabs(ang) > .4f) break;
          Obstacle q; if (!probe(R, n, feet, ahead(base + ang), range, maxH, skip, q)) continue;
          float score = q.dist + std::fabs(ang) * 3; if (score < bestScore) o = q, o.angle = ang, bestScore = score, found = true;
        }
        if (has && a.node && found) {   // названный объект дальше найденного препятствия — меряем его самого
          vec3 d = norm(flat(a.point - feet)); float face = length(flat(a.point - feet)) - reach(a, d, 0);
          if (o.dist < face - .5f) found = false;
        }
        if (!found && has) {   // у объекта нет физического тела — берём его размеры
          vec3 d = norm(flat(a.point - feet)); float r = reach(a, d, 0);
          o.dist = std::max(length(flat(a.point - feet)) - r, .2f); o.depth = r * 2; o.height = a.box.hi.y - feet.y; o.tooHigh = o.height > maxH; o.angle = 0; found = o.height > .05f;
        }
        if (!found) { if (c.jump != cmds::JumpAuto) warn("впереди нечего перепрыгивать — прыгаю в длину"); plain(c.jump == cmds::JumpAuto ? cmds::JumpUp : cmds::JumpForward); break; }
        if (o.tooHigh) { warn("слишком высоко — не перепрыгнуть"); autochar::say(n, "получает урон"); next(); break; }
        P.dir = ahead(base + o.angle);
        float x0 = std::min(clampf(.75f + std::max(0.f, o.height - .5f) * .35f, .75f, 1.3f), std::max(o.dist, .4f));
        bool onto = c.jump == cmds::JumpOnto || o.depth > 2.6f;
        float high = onto ? o.height + .3f : std::max(o.height + .3f + .1f * o.height, jh * .6f);
        P.vup = std::sqrt(2 * g * high);
        if (onto) { float t = P.vup / g + std::sqrt(2 * .3f / g); P.vfwd = (x0 + std::min(o.depth * .5f, .55f)) / t; }
        else P.vfwd = std::max((x0 + o.depth * .5f) / (P.vup / g), (o.depth + .9f) / (2 * std::sqrt(2 * std::max(high - o.height, .1f) / g)));
        P.goal = feet + P.dir * (o.dist - x0); P.phase = 1; P.t = 0; P.still = 0; P.last = feet; P.node = 0;
        if (has && a.node) P.node = a.node->id;
      }
      if (P.phase == 1) {   // разбег до точки толчка
        float left = dot(flat(P.goal - feet), P.dir); bool fast = c.run || left > 2.2f; float v = fast ? run : walk;
        if (left <= std::max(length(s.walk) * h, .07f) || P.t > 8 || stuck(1.f)) { if (ground) { autochar::face(n, yawOf(P.dir), .1f); launch(P.dir, P.vup, P.vfwd); } break; }
        vec3 to = P.goal + P.dir * .5f - feet; out.dir = norm(flat(to)); out.speed = std::min(v, std::max(left * 5, 1.f)); out.dist = left; out.avoid = false;
        if (P.node) out.skip = P.node;
      } else if (P.phase == 2) {
        out.air = true; out.dir = P.dir; out.speed = P.vfwd; out.jump = 0;
        if ((P.t > .15f && ground) || P.t > 4) { out.air = false; out.speed = 0; s.walk = vec3(0, 0, 0); P.phase = 3; P.t = 0; }
      } else if (P.phase == 3 && P.t > .22f) { if (--P.left > 0) P.phase = 0, P.t = 0; else next(); }
    } break;
    case cmds::Pose: {
      if (!P.phase) { autochar::say(n, c.phrase); P.phase = 1; P.t = 0; break; }
      bool last = P.at + 1 >= P.list.size();
      if (lastingPose(c.phrase) && c.seconds <= 0) { if (last) { if (P.t > .3f) { s.halted = true; next(); } } else if (P.t > 3) { autochar::stopAll(n); next(); } }
      else if ((P.t > .35f && !autochar::busy(n)) || P.t > (c.seconds > 0 ? c.seconds + .5f : 15.f)) { if (c.seconds > 0) autochar::stopAll(n); next(); }
    } break;
    case cmds::Gesture: {
      if (!P.phase) {
        Aim a; if (!c.target.empty() && aim(R, n, c.target, a)) autochar::face(n, yawOf(flat(a.point - feet)), .5f);
        if (!autochar::play(n, c.phrase, c.repeat)) { warn("нет анимации «" + c.phrase + "»"); next(); break; }
        P.phase = 1; P.t = 0; break;
      }
      bool last = P.at + 1 >= P.list.size();
      if (!autochar::busy(n) || (c.seconds > 0 && P.t > c.seconds) || (last && P.t > .3f) || P.t > 60) { if (c.seconds > 0 && P.t > c.seconds) autochar::stopAll(n); next(); }
    } break;
  }
}
}
