#include "poses.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace poses {
namespace {
const float RAD = 3.14159265f / 180.f;

struct Part { const char* name; const char* sub; Ch ch; };
// первая строка части — то, что значит просто число: «голова = 20»
const Part PARTS[] = {
  {"корпус", "", Lean}, {"корпус", "вперед", Lean}, {"корпус", "вбок", Side}, {"корпус", "поворот", Twist},
  {"голова", "", HeadF}, {"голова", "вперед", HeadF}, {"голова", "поворот", HeadTurn}, {"голова", "вбок", HeadS},
  {"рука_п", "", ArmRF}, {"рука_п", "вперед", ArmRF}, {"рука_п", "вбок", ArmRS}, {"рука_п", "локоть", ElbowR}, {"рука_п", "локоть_вбок", ElbowRS}, {"рука_п", "кулак", FistR},
  {"рука_л", "", ArmLF}, {"рука_л", "вперед", ArmLF}, {"рука_л", "вбок", ArmLS}, {"рука_л", "локоть", ElbowL}, {"рука_л", "локоть_вбок", ElbowLS}, {"рука_л", "кулак", FistL},
  {"нога_п", "", LegRF}, {"нога_п", "вперед", LegRF}, {"нога_п", "вбок", LegRS}, {"нога_п", "колено", KneeR},
  {"нога_л", "", LegLF}, {"нога_л", "вперед", LegLF}, {"нога_л", "вбок", LegLS}, {"нога_л", "колено", KneeL},
  {"присед", "", Crouch}, {"высота", "", Lift}, {"кувырок", "", Flip}, {"крен", "", Roll}, {"кружение", "", Spin}, {"сжатие", "", Squash},
  {"кулак_п", "", FistR}, {"кулак_л", "", FistL}, {"хвост", "", TailF}, {"хвост", "вперед", TailF}, {"хвост", "вбок", TailS},
  {"крылья", "", Wings}, {"лапы_перед", "", PawsF}, {"лапы_зад", "", PawsB},
};
// те же названия по-английски и другими словами — можно смешивать
const char* PART_ALIAS[][2] = {{"torso", "корпус"}, {"body", "корпус"}, {"lean", "корпус"}, {"наклон", "корпус"}, {"head", "голова"},
  {"arm_r", "рука_п"}, {"arm_l", "рука_л"}, {"right_arm", "рука_п"}, {"left_arm", "рука_л"}, {"arm_right", "рука_п"}, {"arm_left", "рука_л"}, {"правая_рука", "рука_п"}, {"левая_рука", "рука_л"},
  {"leg_r", "нога_п"}, {"leg_l", "нога_л"}, {"right_leg", "нога_п"}, {"left_leg", "нога_л"}, {"leg_right", "нога_п"}, {"leg_left", "нога_л"}, {"правая_нога", "нога_п"}, {"левая_нога", "нога_л"},
  {"arms", "руки"}, {"legs", "ноги"}, {"crouch", "присед"}, {"lift", "высота"}, {"up", "высота"}, {"flip", "кувырок"}, {"roll", "крен"}, {"spin", "кружение"}, {"squash", "сжатие"},
  {"fist_r", "кулак_п"}, {"fist_l", "кулак_л"}, {"tail", "хвост"}, {"wings", "крылья"}, {"front_paws", "лапы_перед"}, {"back_paws", "лапы_зад"}};
const char* SUB_ALIAS[][2] = {{"forward", "вперед"}, {"вперёд", "вперед"}, {"side", "вбок"}, {"twist", "поворот"}, {"turn", "поворот"}, {"elbow", "локоть"}, {"elbow_side", "локоть_вбок"}, {"knee", "колено"}, {"fist", "кулак"}};
}

bool add(Pose& out, const std::string& part, const std::string& sub, float v) {
  if (!std::isfinite(v)) return false;
  std::string p = part, q = sub;
  for (auto& a : PART_ALIAS) if (p == a[0]) { p = a[1]; break; }
  for (auto& a : SUB_ALIAS) if (q == a[0]) { q = a[1]; break; }
  // «руки» и «ноги» — обе сразу
  if (p == "руки") { bool a = add(out, "рука_п", q, v), b = add(out, "рука_л", q, v); return a && b; }
  if (p == "ноги") { bool a = add(out, "нога_п", q, v), b = add(out, "нога_л", q, v); return a && b; }
  for (const Part& x : PARTS) if (p == x.name && q == x.sub) { out.push_back({x.ch, v, 1, ""}); return true; }
  // любая кость по имени: «лапа_п1», «крыло_2», «звено_3»…
  if (!(q.empty() || q == "вбок" || q == "вперед")) return false;
  bool known = false; for (int k = 0; k < aa::KindCount && !known; k++) for (const auto& j : aa::skeleton((aa::Kind)k)) if (part == j.name) { known = true; break; }
  if (!known) return false;
  out.push_back({q == "вбок" ? JointS : JointF, v, 1, part}); return true;
}

Pose sample(const Anim& a, float t) {
  Pose out; if (a.keys.empty()) return out;
  float len = std::max(a.length, .01f); if (a.loop) { t = std::fmod(t, len); if (t < 0) t += len; }
  // все части, которые упоминаются хоть в одном ключе
  std::vector<std::pair<Ch, std::string>> all;
  for (auto& k : a.keys) for (auto& v : k.values) { std::pair<Ch, std::string> id{v.ch, v.joint}; if (std::find(all.begin(), all.end(), id) == all.end()) all.push_back(id); }
  for (auto& id : all) {
    float t0 = 0, v0 = 0, w0 = 0, t1 = 0, v1 = 0, w1 = 0; bool has0 = false, has1 = false;
    for (auto& k : a.keys) {   // ключи идут по времени; ближайшие слева и справа, где эта часть задана (или пустые — «покой»)
      float val = 0, weight = 0; bool spec = k.values.empty();
      for (auto& v : k.values) if (v.ch == id.first && v.joint == id.second) { val = v.v; weight = v.w; spec = true; }
      if (!spec) continue;
      if (k.t <= t) { t0 = k.t; v0 = val; w0 = weight; has0 = true; } else { t1 = k.t; v1 = val; w1 = weight; has1 = true; break; }
    }
    if (!has0) { t0 = 0; w0 = 0; v0 = v1; }                 // до первого ключа — плавный вход из обычной позы
    if (!has1) { if (!has0) continue; out.push_back({id.first, v0, w0, id.second}); continue; }
    if (w1 <= 0) v1 = v0; if (w0 <= 0) v0 = v1;
    float u = t1 > t0 ? std::clamp((t - t0) / (t1 - t0), 0.f, 1.f) : 1.f; u = u * u * (3 - 2 * u);
    out.push_back({id.first, v0 + (v1 - v0) * u, w0 + (w1 - w0) * u, id.second});
  }
  return out;
}

void apply(const Pose& pose, const aa::Character3& ch, aa::Pose3& p, float metres, bool upperOnly) {
  float v[ChCount] = {}, w[ChCount] = {};
  for (const Value& x : pose) if (x.ch != JointF && x.ch != JointS) { v[x.ch] = x.v; w[x.ch] = std::clamp(x.w, 0.f, 1.f); }
  auto mix = [&](float& cur, Ch c, float k = RAD) { if (w[c] > 0) cur += (v[c] * k - cur) * w[c]; };
  auto plus = [&](float& cur, Ch c, float k = RAD) { cur += v[c] * k * w[c]; };
  if (upperOnly) for (Ch c : {Lift, Flip, Roll, Spin, Crouch, Squash, LegRF, LegRS, KneeR, LegLF, LegLS, KneeL, PawsF, PawsB}) w[c] = 0;
  plus(p.rot, Flip); plus(p.roll, Roll); plus(p.spin, Spin); plus(p.lift, Lift, 1.f / std::max(metres, .01f));
  if (w[Squash] > 0) { float q = v[Squash] * w[Squash]; p.sy *= 1 - .5f * std::clamp(q, -1.f, 1.f); p.sx *= 1 + .25f * std::clamp(q, -1.f, 1.f); }
  mix(p.curlR, FistR, 1); mix(p.curlL, FistL, 1);
  aa::Kind k = ch.kind;
  if (k == aa::Humanoid) {
    mix(p.lean, Lean); mix(p.side, Side); mix(p.twist, Twist); mix(p.f[2], HeadF); mix(p.o[2], HeadS); mix(p.headYaw, HeadTurn);
    auto arm = [&](int u, Ch f, Ch s, Ch e, Ch es) {       // плечо u, предплечье u+1: локоть — добавка к плечу
      float bf = p.f[u + 1] - p.f[u], bo = p.o[u + 1] - p.o[u]; mix(p.f[u], f); mix(p.o[u], s); mix(bf, e); mix(bo, es);
      p.f[u + 1] = p.f[u] + bf; p.o[u + 1] = p.o[u] + bo; };
    arm(3, ArmRF, ArmRS, ElbowR, ElbowRS); arm(5, ArmLF, ArmLS, ElbowL, ElbowLS);
    auto leg = [&](int u, Ch f, Ch s, Ch knee) { float kn = p.f[u] - p.f[u + 1]; mix(p.f[u], f); mix(p.o[u], s); mix(kn, knee); p.f[u + 1] = p.f[u] - kn; p.o[u + 1] = p.o[u] * .6f; };
    leg(7, LegRF, LegRS, KneeR); leg(9, LegLF, LegLS, KneeL);
    if (w[Crouch] > 0) { float q = std::clamp(v[Crouch], 0.f, 1.f) * w[Crouch];
      for (int u : {7, 9}) { p.f[u] += 1.0f * q; p.o[u] += .1f * q; p.f[u + 1] -= .75f * q; }
      p.lean += .4f * q; p.f[2] -= .25f * q; }
  } else {
    if (w[Crouch] > 0) p.sy *= 1 - .3f * std::clamp(v[Crouch], 0.f, 1.f) * w[Crouch];
    plus(p.headYaw, HeadTurn); plus(p.o[2], HeadS);
    if (k == aa::Quadruped) {
      plus(p.f[2], HeadF); plus(p.f[1], Lean); plus(p.roll, Side); plus(p.spin, Twist); plus(p.f[3], TailF); plus(p.o[3], TailS);
      plus(p.f[4], ArmRF); plus(p.f[5], ElbowR); plus(p.f[6], ArmLF); plus(p.f[7], ElbowL); plus(p.f[8], LegRF); plus(p.f[9], KneeR); plus(p.f[10], LegLF); plus(p.f[11], KneeL);
      plus(p.f[4], PawsF); plus(p.f[6], PawsF); plus(p.f[8], PawsB); plus(p.f[10], PawsB);
    } else if (k == aa::Winged) {
      plus(p.f[1], HeadF); plus(p.rot, Lean); plus(p.roll, Side); plus(p.spin, Twist); plus(p.f[2], TailF);
      float a = v[Wings] * w[Wings] * RAD + v[ArmRF] * w[ArmRF] * RAD * .6f, b = v[Wings] * w[Wings] * RAD + v[ArmLF] * w[ArmLF] * RAD * .6f;
      p.f[3] += a; p.f[4] += a * .5f; p.f[5] -= b; p.f[6] -= b * .5f;
    } else if (k == aa::ManyLegs) {
      plus(p.f[1], HeadF); plus(p.rot, Lean); plus(p.roll, Side); plus(p.spin, Twist);
      plus(p.o[2], ArmRF, RAD * .6f); plus(p.o[10], ArmLF, RAD * .6f); plus(p.o[3], ElbowR, RAD * .4f); plus(p.o[11], ElbowL, RAD * .4f);
      for (int i = 2; i < 10; i++) plus(p.o[i], PawsF, RAD * .5f);
      for (int i = 10; i < 18; i++) plus(p.o[i], PawsF, RAD * .5f);
    } else if (k == aa::Serpent) {
      plus(p.f[0], HeadF); plus(p.o[0], HeadTurn); plus(p.rot, Lean); plus(p.o[7], TailS); plus(p.f[7], TailF); plus(p.spin, Twist);
    } else {
      plus(p.f[2], HeadF); plus(p.rot, Lean); plus(p.roll, Side); plus(p.spin, Twist); plus(p.o[2], HeadTurn, RAD * .5f);
    }
  }
  int n = std::min<int>(ch.core, aa::MaxJoints3);
  for (const Value& x : pose) if (x.ch == JointF || x.ch == JointS)
    for (int i = 0; i < n && i < (int)ch.joints.size(); i++) if (ch.joints[i].name == x.joint) { float& c = x.ch == JointF ? p.f[i] : p.o[i]; c += (x.v * RAD - c) * std::clamp(x.w, 0.f, 1.f); }
}

// ---------------- готовые жесты ----------------
namespace {
struct B {   // короткая запись ключей
  Anim a;
  B(float len, bool loop = false) { a.length = len; a.loop = loop; }
  B& key(float t, std::initializer_list<std::pair<Ch, float>> l = {}) { Key k; k.t = t; for (auto& x : l) k.values.push_back({x.first, x.second, 1, ""}); a.keys.push_back(std::move(k)); return *this; }
};
std::map<std::string, std::shared_ptr<const Anim>> makeAll() {
  std::map<std::string, std::shared_ptr<const Anim>> m;
  auto put = [&](const char* n, const B& b) { m[n] = std::make_shared<Anim>(b.a); };
  put("поклон", B(2.0f).key(.6f, {{Lean, 48}, {HeadF, 15}, {ArmRS, 6}, {ArmLS, 6}}).key(1.3f, {{Lean, 48}, {HeadF, 15}, {ArmRS, 6}, {ArmLS, 6}}).key(1.9f));
  put("кивок", B(1.3f).key(.2f, {{HeadF, 28}}).key(.45f, {{HeadF, -6}}).key(.7f, {{HeadF, 28}}).key(.95f, {{HeadF, -4}}).key(1.2f));
  put("нет", B(1.7f).key(.25f, {{HeadTurn, 38}}).key(.6f, {{HeadTurn, -38}}).key(.95f, {{HeadTurn, 36}}).key(1.3f, {{HeadTurn, -30}}).key(1.65f));
  auto shrug = {std::pair<Ch, float>{ArmRS, 28}, {ArmLS, 28}, {ArmRF, 12}, {ArmLF, 12}, {ElbowR, 75}, {ElbowL, 75}, {ElbowRS, 30}, {ElbowLS, 30}, {HeadS, 14}};
  put("пожать плечами", B(1.8f).key(.4f, shrug).key(1.2f, shrug).key(1.75f));
  { B b(2.4f); auto open = {std::pair<Ch, float>{ArmRF, 55}, {ArmLF, 55}, {ArmRS, 18}, {ArmLS, 18}, {ElbowR, 50}, {ElbowL, 50}, {ElbowRS, -12}, {ElbowLS, -12}};
    auto shut = {std::pair<Ch, float>{ArmRF, 55}, {ArmLF, 55}, {ArmRS, 4}, {ArmLS, 4}, {ElbowR, 50}, {ElbowL, 50}, {ElbowRS, -30}, {ElbowLS, -30}};
    for (int i = 0; i < 6; i++) { b.key(.3f + i * .32f, open); b.key(.46f + i * .32f, shut); } b.key(2.35f); put("хлопки", b); }
  auto salute = {std::pair<Ch, float>{ArmRF, 25}, {ArmRS, 82}, {ElbowR, 20}, {ElbowRS, 132}, {HeadF, -4}};
  put("салют", B(2.0f).key(.3f, salute).key(1.5f, salute).key(1.95f));
  auto point = {std::pair<Ch, float>{ArmRF, 88}, {ArmRS, 6}, {ElbowR, 2}, {Twist, -8}};
  put("показать", B(2.2f).key(.35f, point).key(1.7f, point).key(2.15f));
  auto think = {std::pair<Ch, float>{ArmRF, 30}, {ArmRS, 14}, {ElbowR, 112}, {ElbowRS, -30}, {HeadF, 8}, {HeadS, 12}, {ArmLF, 22}, {ElbowL, 70}, {ElbowLS, -40}};
  put("думать", B(3.0f).key(.45f, think).key(2.4f, think).key(2.95f));
  auto stretch = {std::pair<Ch, float>{ArmRS, 165}, {ArmLS, 165}, {ElbowRS, 8}, {ElbowLS, 8}, {Lean, -14}, {HeadF, -18}};
  put("потянуться", B(2.6f).key(.8f, stretch).key(1.8f, stretch).key(2.55f));
  { B b(1.8f); for (int i = 0; i < 8; i++) { float s = i & 1 ? 1.f : -1.f;
      b.key(.18f + i * .17f, {{Lean, -14}, {Side, 4 * s}, {ArmRF, 62}, {ArmLF, 62}, {ArmRS, 28}, {ArmLS, 28}, {ElbowR, 80}, {ElbowL, 80}, {Crouch, .22f}, {HeadF, -10}, {PawsF, -20}}); }
    b.key(1.78f); put("испуг", b); }
  auto up = {std::pair<Ch, float>{ArmRS, 158}, {ArmLS, 158}, {ElbowRS, 18}, {ElbowLS, 18}, {FistR, 0}, {FistL, 0}, {PawsF, -60}};
  put("руки вверх", B(2.4f).key(.35f, up).key(1.9f, up).key(2.35f));
  { B b(2.2f); for (int i = 0; i < 9; i++) b.key(.2f + i * .2f, {{Lean, i & 1 ? -17.f : -6.f}, {HeadF, i & 1 ? -16.f : -2.f}, {ArmRS, 22}, {ArmLS, 22}, {ElbowR, 65}, {ElbowL, 65}, {ElbowRS, -35}, {ElbowLS, -35}, {Lift, i & 1 ? .02f : 0.f}});
    b.key(2.18f); put("смех", b); }
  { B b(3.0f); for (int i = 0; i < 10; i++) b.key(.35f + i * .25f, {{Lean, i & 1 ? 20.f : 15.f}, {HeadF, i & 1 ? 36.f : 30.f}, {ArmRF, 45}, {ArmLF, 45}, {ArmRS, 14}, {ArmLS, 14}, {ElbowR, 100}, {ElbowL, 100}, {ElbowRS, -42}, {ElbowLS, -42}});
    b.key(2.98f); put("плач", b); }
  put("обнять", B(2.6f).key(.5f, {{ArmRF, 82}, {ArmLF, 82}, {ArmRS, 55}, {ArmLS, 55}, {ElbowR, 10}, {ElbowL, 10}})
      .key(1.1f, {{ArmRF, 80}, {ArmLF, 80}, {ArmRS, -6}, {ArmLS, -6}, {ElbowR, 45}, {ElbowL, 45}, {Lean, 8}})
      .key(2.0f, {{ArmRF, 80}, {ArmLF, 80}, {ArmRS, -6}, {ArmLS, -6}, {ElbowR, 45}, {ElbowL, 45}, {Lean, 8}}).key(2.55f));
  put("оглядеться", B(3.2f).key(.6f, {{HeadTurn, 62}, {Twist, 22}}).key(1.2f, {{HeadTurn, 62}, {Twist, 22}}).key(2.0f, {{HeadTurn, -62}, {Twist, -22}}).key(2.6f, {{HeadTurn, -62}, {Twist, -22}}).key(3.15f));
  auto yawn = {std::pair<Ch, float>{ArmRF, 45}, {ArmRS, 18}, {ElbowR, 100}, {ElbowRS, -30}, {HeadF, -24}, {Lean, -9}, {ArmLS, 120}, {ElbowLS, 25}};
  put("зевок", B(2.8f).key(.8f, yawn).key(1.9f, yawn).key(2.75f));
  { B b(4.2f); for (int i = 0; i < 3; i++) { b.key(.7f + i * 1.3f, {{Crouch, 1}, {ArmRF, 85}, {ArmLF, 85}}); b.key(1.35f + i * 1.3f, {{Crouch, 0}, {ArmRF, 5}, {ArmLF, 5}}); } b.key(4.18f); put("приседания", b); }
  { B b(5.0f); auto hi = {std::pair<Ch, float>{Flip, 76}, {ArmRF, 80}, {ArmLF, 80}, {ElbowR, 0}, {ElbowL, 0}, {ArmRS, 8}, {ArmLS, 8}, {HeadF, -30}, {LegRF, 0}, {LegLF, 0}, {KneeR, 0}, {KneeL, 0}};
    auto lo = {std::pair<Ch, float>{Flip, 86}, {ArmRF, 30}, {ArmLF, 30}, {ElbowR, 95}, {ElbowL, 95}, {ArmRS, 25}, {ArmLS, 25}, {HeadF, -30}, {LegRF, 0}, {LegLF, 0}, {KneeR, 0}, {KneeL, 0}};
    b.key(.8f, hi); for (int i = 0; i < 3; i++) { b.key(1.4f + i * 1.0f, lo); b.key(1.9f + i * 1.0f, hi); } b.key(4.95f); put("отжимания", b); }
  { B b(2.4f); for (int i = 0; i < 12; i++) b.key(.12f + i * .19f, {{TailS, i & 1 ? 45.f : -45.f}, {TailF, 18}, {Twist, i & 1 ? 4.f : -4.f}}); b.key(2.38f); put("виляние", b); }
  { B b(1.8f); for (int i = 0; i < 3; i++) { b.key(.18f + i * .55f, {{HeadF, -30}, {Lean, -10}, {PawsF, -8}}); b.key(.45f + i * .55f, {{HeadF, 6}, {Lean, 0}, {PawsF, 0}}); } b.key(1.78f); put("лай", b); }
  put("поцелуй", B(2.0f).key(.45f, {{ArmRF, 45}, {ArmRS, 10}, {ElbowR, 105}, {ElbowRS, -25}, {HeadF, 4}}).key(.9f, {{ArmRF, 45}, {ArmRS, 10}, {ElbowR, 105}, {ElbowRS, -25}, {HeadF, 4}})
      .key(1.4f, {{ArmRF, 90}, {ArmRS, 15}, {ElbowR, 10}, {ElbowRS, 0}, {HeadF, -8}}).key(1.95f));
  auto guard = {std::pair<Ch, float>{ArmRF, 42}, {ArmLF, 52}, {ArmRS, 16}, {ArmLS, 16}, {ElbowR, 105}, {ElbowL, 100}, {FistR, 1}, {FistL, 1}, {Crouch, .18f}};
  put("боевая стойка", B(3.0f).key(.3f, guard).key(2.6f, guard).key(2.95f));
  auto armR = {std::pair<Ch, float>{ArmRS, 165}, {ElbowRS, 6}, {PawsF, 0}, {ArmRF, 8}};
  put("правая рука вверх", B(2.4f).key(.4f, armR).key(1.9f, armR).key(2.35f));
  auto armL = {std::pair<Ch, float>{ArmLS, 165}, {ElbowLS, 6}, {ArmLF, 8}};
  put("левая рука вверх", B(2.4f).key(.4f, armL).key(1.9f, armL).key(2.35f));
  put("нога вверх", B(2.2f).key(.45f, {{LegRF, 80}, {KneeR, 75}}).key(1.6f, {{LegRF, 80}, {KneeR, 75}}).key(2.15f));
  auto fwd = {std::pair<Ch, float>{ArmRF, 90}, {ArmLF, 90}, {ElbowR, 0}, {ElbowL, 0}};
  put("руки вперед", B(2.4f).key(.4f, fwd).key(1.9f, fwd).key(2.35f));
  auto aim = {std::pair<Ch, float>{ArmRF, 88}, {ArmRS, 4}, {ElbowR, 2}, {ArmLF, 72}, {ArmLS, -12}, {ElbowL, 38}, {FistR, 1}, {Twist, -10}};
  auto kick = {std::pair<Ch, float>{ArmRF, 112}, {ArmRS, 4}, {ElbowR, 18}, {ArmLF, 90}, {ArmLS, -12}, {ElbowL, 45}, {FistR, 1}, {Twist, -10}, {Lean, -9}};
  put("выстрел", B(1.7f).key(.35f, aim).key(.6f, aim).key(.68f, kick).key(.95f, aim).key(1.02f, kick).key(1.3f, aim).key(1.65f));
  return m;
}
}

std::shared_ptr<const Anim> builtin(const std::string& name) {
  static const auto all = makeAll(); auto it = all.find(name); return it == all.end() ? nullptr : it->second;
}
}
