#include "animation.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace anim {
static std::vector<std::string> split(const std::string& s, char d) {
  std::vector<std::string> r; size_t a = 0;
  while (true) { size_t b = s.find(d, a); r.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a)); if (b == std::string::npos) break; a = b + 1; }
  return r;
}
static float num(const std::string& s, float def) { char* e = nullptr; float v = strtof(s.c_str(), &e); return e && e != s.c_str() ? v : def; }

std::vector<Anim> parse(const std::string& text) {
  std::vector<Anim> out; std::istringstream in(text); std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    size_t sp = line.find(' '); if (sp == std::string::npos) continue;
    std::string kw = line.substr(0, sp); auto f = split(line.substr(sp + 1), '|');
    if (kw == "anim") { Anim a; a.name = f[0]; if (f.size() > 1) a.length = std::max(num(f[1], 1), .001f); if (f.size() > 2) a.loop = f[2] == "1"; out.push_back(a); }
    else if (kw == "track" && !out.empty()) { Track tr; tr.path = f[0]; if (f.size() > 1) tr.prop = f[1]; if (f.size() > 2) tr.interp = (int)num(f[2], 1); out.back().tracks.push_back(tr); }
    else if (kw == "key" && !out.empty() && !out.back().tracks.empty() && f.size() >= 2) {
      Key k; k.t = num(f[0], 0); std::string v = line.substr(sp + 1 + f[0].size() + 1); k.v = Var::parse(v); out.back().tracks.back().keys.push_back(k); }
  }
  for (auto& a : out) for (auto& t : a.tracks) sortKeys(t);
  return out;
}
std::string serialize(const std::vector<Anim>& list) {
  std::ostringstream o; char b[64];
  for (auto& a : list) {
    snprintf(b, sizeof b, "%g", a.length); o << "anim " << a.name << "|" << b << "|" << (a.loop ? 1 : 0) << "\n";
    for (auto& t : a.tracks) { o << "track " << t.path << "|" << t.prop << "|" << t.interp << "\n";
      for (auto& k : t.keys) { snprintf(b, sizeof b, "%g", k.t); o << "key " << b << "|" << k.v.text() << "\n"; } }
  }
  return o.str();
}
const Anim* find(const std::vector<Anim>& list, const std::string& name) { for (auto& a : list) if (a.name == name) return &a; return nullptr; }
void sortKeys(Track& tr) { std::stable_sort(tr.keys.begin(), tr.keys.end(), [](const Key& a, const Key& b) { return a.t < b.t; }); }

static Var mix(const Var& a, const Var& b, float u) {
  if (a.t != b.t) return u < 1 ? a : b;
  switch (a.t) {
    case Var::FLOAT: return Var::Float(a.f + (b.f - a.f) * u);
    case Var::INT: return Var::Int((int64_t)std::lround((double)a.i + (double)(b.i - a.i) * u));
    case Var::VEC2: return Var::Vec2(a.v.x + (b.v.x - a.v.x) * u, a.v.y + (b.v.y - a.v.y) * u);
    case Var::VEC3: { Var r = a; const float* pa = &a.v.x; const float* pb = &b.v.x; for (int i = 0; i < 3; i++) r.v[i] = pa[i] + (pb[i] - pa[i]) * u; return r; }
    case Var::COLOR: { Var r = a; const float* pa = &a.v.x; const float* pb = &b.v.x; for (int i = 0; i < 4; i++) r.v[i] = pa[i] + (pb[i] - pa[i]) * u; return r; }
    default: return u < 1 ? a : b;   // логическое, строка — ступенькой
  }
}
Var sample(const Track& tr, float t) {
  if (tr.keys.empty()) return Var();
  if (t <= tr.keys.front().t) return tr.keys.front().v;
  if (t >= tr.keys.back().t) return tr.keys.back().v;
  size_t i = 1; while (i < tr.keys.size() && tr.keys[i].t < t) i++;
  const Key& a = tr.keys[i - 1]; const Key& b = tr.keys[i];
  if (tr.interp == 0) return a.v;
  float u = (t - a.t) / std::max(b.t - a.t, 1e-6f);
  if (tr.interp == 2) u = u * u * (3 - 2 * u);
  return mix(a.v, b.v, u);
}
Node* rootOf(Node* player) {
  std::string r = player->s("root_node"); if (r.empty()) r = "..";
  if (r == ".") return player;
  Node* n = player->find(r); return n ? n : player->parent;
}
Node* resolve(Node* player, const std::string& path) {
  Node* root = rootOf(player); if (!root) return nullptr;
  if (path.empty() || path == ".") return root;
  return root->find(path);
}
void apply(Node* player, const Anim& a, float t) {
  for (auto& tr : a.tracks) { if (tr.keys.empty() || tr.prop.empty()) continue;
    Node* n = resolve(player, tr.path); if (!n || n->freed) continue;
    Var v = sample(tr, t); if (v.t == Var::NIL) continue;
    const Var& cur = n->get(tr.prop);
    if (cur.t == v.t && cur.t == Var::VEC3 && cur.v.x == v.v.x && cur.v.y == v.v.y && cur.v.z == v.v.z) continue;   // без лишних пересчётов
    n->set(tr.prop, v); }
}
}
