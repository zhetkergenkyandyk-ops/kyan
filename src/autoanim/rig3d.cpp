#include <atomic>
#include <thread>
// 3D: перевод модели в воксели, взгляд сети с трёх сторон, суставы в глубине тела, веса, надувание картинки.
#include "grid.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <sstream>
namespace aa {
static const float PI = 3.14159265f;
M3 operator*(const M3& a, const M3& b) { M3 r; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) r.m[i * 3 + j] = a.m[i * 3] * b.m[j] + a.m[i * 3 + 1] * b.m[3 + j] + a.m[i * 3 + 2] * b.m[6 + j]; return r; }
V3 operator*(const M3& a, V3 v) { return {a.m[0] * v.x + a.m[1] * v.y + a.m[2] * v.z, a.m[3] * v.x + a.m[4] * v.y + a.m[5] * v.z, a.m[6] * v.x + a.m[7] * v.y + a.m[8] * v.z}; }
static V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }

static void bounds(const Mesh3& m, V3& a, V3& b) { a = {1e9f, 1e9f, 1e9f}; b = {-1e9f, -1e9f, -1e9f}; for (auto& p : m.pos) { a = {std::min(a.x, p.x), std::min(a.y, p.y), std::min(a.z, p.z)}; b = {std::max(b.x, p.x), std::max(b.y, p.y), std::max(b.z, p.z)}; } }
static void turn(Mesh3& m, int quarter) {              // поворот вокруг вертикали на 90 градусов * quarter
    for (int k = 0; k < ((quarter % 4) + 4) % 4; k++) { for (auto& p : m.pos) p = {p.z, p.y, -p.x}; for (auto& p : m.normal) p = {p.z, p.y, -p.x}; }
}
static void makeNormals(Mesh3& m) {
    m.normal.assign(m.pos.size(), {}); std::map<std::array<int, 3>, V3> weld; auto key = [](V3 p) { return std::array<int, 3>{int(std::lround(p.x * 4000)), int(std::lround(p.y * 4000)), int(std::lround(p.z * 4000))}; };
    for (size_t i = 0; i + 2 < m.tris.size(); i += 3) { V3 a = m.pos[m.tris[i]], n = cross(m.pos[m.tris[i + 1]] - a, m.pos[m.tris[i + 2]] - a); for (int k = 0; k < 3; k++) { V3& w = weld[key(m.pos[m.tris[i + k]])]; w = w + n; } }
    for (size_t i = 0; i < m.pos.size(); i++) { V3 n = weld[key(m.pos[i])]; float l = len(n); m.normal[i] = l > 1e-12f ? n * (1 / l) : V3{0, 1, 0}; }
}

// ---- Воксели ----
static Vox voxelize(const Mesh3& m, int res, const V3* lo = nullptr, const V3* hi = nullptr, const Vox* coarse = nullptr) {
    V3 a, b; bounds(m, a, b); if (lo) a = *lo, b = *hi; Vox g; g.s = std::max({b.x - a.x, b.y - a.y, b.z - a.z, 1e-6f}) / res; g.o = a - V3{2 * g.s, 2 * g.s, 2 * g.s};
    g.n[0] = int((b.x - a.x) / g.s) + 5; g.n[1] = int((b.y - a.y) / g.s) + 5; g.n[2] = int((b.z - a.z) / g.s) + 5; g.v.assign(size_t(g.n[0]) * g.n[1] * g.n[2], 0); V3 top = g.o + V3{g.n[0] * g.s, g.n[1] * g.s, g.n[2] * g.s};
    for (size_t t = 0; t + 2 < m.tris.size(); t += 3) { V3 p = m.pos[m.tris[t]], q = m.pos[m.tris[t + 1]], r = m.pos[m.tris[t + 2]], u = q - p, w = r - p;
        if (lo && (std::max({p.x, q.x, r.x}) < g.o.x || std::min({p.x, q.x, r.x}) > top.x || std::max({p.y, q.y, r.y}) < g.o.y || std::min({p.y, q.y, r.y}) > top.y || std::max({p.z, q.z, r.z}) < g.o.z || std::min({p.z, q.z, r.z}) > top.z)) continue;
        int k = std::min(700, int(std::max({len(u), len(w), len(u - w)}) / (g.s * .6f)) + 1);
        for (int i = 0; i <= k; i++) for (int j = 0; j <= k - i; j++) { V3 e = p + u * (i / float(k)) + w * (j / float(k)); int c[3] = {int(std::floor((e.x - g.o.x) / g.s)), int(std::floor((e.y - g.o.y) / g.s)), int(std::floor((e.z - g.o.z) / g.s))}; if (g.in(c[0], c[1], c[2])) g.v[g.id(c[0], c[1], c[2])] = 1; } }
    // всё, куда нельзя попасть снаружи, считается телом. У вырезанного куска «снаружи» подсказывает грубая сетка
    std::vector<int> st; std::vector<uint8_t> out(g.v.size(), 0); const int d[6] = {1, -1, g.n[0], -g.n[0], g.n[0] * g.n[1], -g.n[0] * g.n[1]};
    if (!coarse) st.push_back(0), out[0] = 1;
    else for (int z = 0; z < g.n[2]; z++) for (int y = 0; y < g.n[1]; y++) for (int x = 0; x < g.n[0]; x++) { if (x && y && z && x < g.n[0] - 1 && y < g.n[1] - 1 && z < g.n[2] - 1) continue; int i = g.id(x, y, z); V3 p = g.center(i); auto c = coarse->at(p); if (!g.v[i] && !coarse->v[coarse->id(c[0], c[1], c[2])]) out[i] = 1, st.push_back(i); }
    while (!st.empty()) { int i = st.back(); st.pop_back(); int c[3] = {i % g.n[0], i / g.n[0] % g.n[1], i / g.n[0] / g.n[1]}; for (int k = 0; k < 6; k++) { int ax = k / 2; if (k % 2 ? c[ax] == 0 : c[ax] == g.n[ax] - 1) continue; int j = i + d[k]; if (!out[j] && !g.v[j]) { out[j] = 1; st.push_back(j); } } }
    for (size_t i = 0; i < g.v.size(); i++) g.v[i] = !out[i];
    return g;
}

// Толстым телам мелкая сетка не нужна: держим число клеток в разумных пределах
static Vox voxelizeFit(const Mesh3& m, int res) { Vox g = voxelize(m, res); long n = 0; for (auto v : g.v) n += v; const long limit = 90000; if (n <= limit) return g; return voxelize(m, std::max(48, int(res * std::cbrt(double(limit) / n)))); }

// ---- Взгляды: 0 спереди (x, -y), 1 сбоку (z, -y), 2 сверху (-x, -z), голова вверху ----
static V2 project(V3 p, int view) { return view == 0 ? V2{p.x, -p.y} : view == 1 ? V2{p.z, -p.y} : V2{-p.x, -p.z}; }
struct View { Mask m; float s; V2 o; V2 px(V2 p) const { return {(p.x - o.x) * s, (p.y - o.y) * s}; } V2 back(V2 q) const { return {q.x / s + o.x, q.y / s + o.y}; } };
static View silhouette(const Mesh3& m, int view) {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (auto& p : m.pos) { V2 q = project(p, view); x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
    View r; r.s = 230 / std::max({x1 - x0, y1 - y0, 1e-6f}); r.o = {x0 - 5 / r.s, y0 - 5 / r.s}; r.m.w = int((x1 - x0) * r.s) + 11; r.m.h = int((y1 - y0) * r.s) + 11; r.m.v.assign(size_t(r.m.w) * r.m.h, 0);
    for (size_t t = 0; t + 2 < m.tris.size(); t += 3) { V2 a = r.px(project(m.pos[m.tris[t]], view)), b = r.px(project(m.pos[m.tris[t + 1]], view)), c = r.px(project(m.pos[m.tris[t + 2]], view));
        int X0 = std::max(0, int(std::min({a.x, b.x, c.x}) - .5f)), X1 = std::min(r.m.w - 1, int(std::max({a.x, b.x, c.x}) + .5f)), Y0 = std::max(0, int(std::min({a.y, b.y, c.y}) - .5f)), Y1 = std::min(r.m.h - 1, int(std::max({a.y, b.y, c.y}) + .5f));
        auto e = [](V2 p, V2 q, float x, float y) { return (q.x - p.x) * (y - p.y) - (q.y - p.y) * (x - p.x); };
        for (int y = Y0; y <= Y1; y++) for (int x = X0; x <= X1; x++) { float X = x + .5f, Y = y + .5f, k = e(a, b, X, Y), l = e(b, c, X, Y), n = e(c, a, X, Y); if ((k >= 0 && l >= 0 && n >= 0) || (k <= 0 && l <= 0 && n <= 0)) r.m.v[y * r.m.w + x] = 1; } }
    return r;
}

static void namesFor(Character3& c) {
    c.joints.clear(); auto put = [&](const std::string& n, int p, bool r) { Node q; q.name = n; q.parent = p; q.rigid = r; q.group = q.core = (int)c.joints.size(); c.joints.push_back(q); };
    for (auto& j : skeleton(c.kind)) put(j.name, j.parent, j.rigid);
    if (c.kind == Humanoid) put("носок_1", 8, false), put("носок_2", 10, false);
    c.core = (int)c.joints.size();
}
static void flatten(Character3& c) {                   // проекция скелета, понятная 2D-движениям
    auto& f = c.flat; f = Character(); f.kind = c.kind; f.prob = c.prob; const auto& sk = skeleton(c.kind); int n = (int)sk.size();
    for (int i = 0; i < n; i++) { V3 p = c.rest[i] - c.rest[0]; f.rest.push_back(c.kind == Quadruped || c.kind == Limbless ? V2{p.z, -p.y} : c.kind == Serpent ? V2{p.z, p.x} : c.kind == ManyLegs ? V2{-p.x, -p.z} : V2{p.x, -p.y}); }
    f.restAngle.assign(n, 0); for (int i = 0; i < n; i++) if (sk[i].parent >= 0) { V2 v = f.rest[i] - f.rest[sk[i].parent]; float a = std::hypot(v.x, v.y) < 1e-4f ? 0 : std::atan2(v.x, v.y); if (c.kind == Humanoid && (i == 3 || i == 4) && a > 2) a -= 2 * PI; if (c.kind == Humanoid && (i == 5 || i == 6) && a < -2) a += 2 * PI; f.restAngle[i] = a; }
}

// Кисть крупным планом: пальцы тоньше клетки общей сетки
static Vox handGrid(const Mesh3& m, const Vox& coarse, V3 elbow, V3 wrist, float arm) { V3 d = wrist - elbow; d = d * (1 / std::max(1e-6f, len(d))); float h = std::clamp(arm * .42f, .05f, .2f); V3 c = wrist + d * (h * .52f), r{h * .68f, h * .68f, h * .68f}, a = c - r, b = c + r; return voxelize(m, 128, &a, &b, &coarse); }
static float armLen(const std::vector<V3>& r, int e) { int s = e ? 12 : 11, l = e ? 5 : 3, w = e ? 6 : 4; return len(r[s] - r[l]) + len(r[l] - r[w]); }

// Отдельные куски модели: глаза, болты, пластины брони
struct Parts { std::vector<int> of; std::vector<float> size, share; };
static Parts pieces(const Mesh3& m) {
    std::map<std::array<int, 3>, int> weld; std::vector<int> up(m.pos.size()); for (size_t i = 0; i < up.size(); i++) { std::array<int, 3> k{int(std::lround(m.pos[i].x * 3000)), int(std::lround(m.pos[i].y * 3000)), int(std::lround(m.pos[i].z * 3000))}; up[i] = weld.emplace(k, (int)i).first->second; }
    auto find = [&](int i) { while (up[i] != i) i = up[i] = up[up[i]]; return i; }; for (size_t t = 0; t + 2 < m.tris.size(); t += 3) { int a = find(m.tris[t]); for (int k = 1; k < 3; k++) { int b = find(m.tris[t + k]); if (a != b) up[b] = a; } }
    Parts p; p.of.resize(up.size()); std::map<int, int> id; std::vector<V3> lo, hi; for (size_t i = 0; i < up.size(); i++) { auto it = id.emplace(find((int)i), (int)id.size()).first; int c = p.of[i] = it->second; if (c == (int)lo.size()) lo.push_back(m.pos[i]), hi.push_back(m.pos[i]); V3 q = m.pos[i]; lo[c] = {std::min(lo[c].x, q.x), std::min(lo[c].y, q.y), std::min(lo[c].z, q.z)}; hi[c] = {std::max(hi[c].x, q.x), std::max(hi[c].y, q.y), std::max(hi[c].z, q.z)}; }
    p.share.assign(lo.size(), 0); float all = 0; for (size_t t = 0; t + 2 < m.tris.size(); t += 3) { V3 a = m.pos[m.tris[t]]; float s = len(cross(m.pos[m.tris[t + 1]] - a, m.pos[m.tris[t + 2]] - a)); p.share[p.of[m.tris[t]]] += s; all += s; } for (float& s : p.share) s /= std::max(all, 1e-9f); for (size_t i = 0; i < lo.size(); i++) p.size.push_back(len(hi[i] - lo[i])); return p;
}
// Проиграть все движения на голом скелете: на сколько каждая кость отклоняется от соседней
static std::vector<float> bends(const Character3& c) {
    Character3 t; t.kind = c.kind; t.core = c.core; t.joints.assign(c.joints.begin(), c.joints.begin() + c.core); t.rest.assign(c.rest.begin(), c.rest.begin() + c.core); t.mesh.pos = {t.rest[0]}; t.mesh.normal = {{0, 1, 0}}; t.skin = {Skin3{{0, 0, 0, 0}, {1, 0, 0, 0}}};
    std::vector<char> done(t.core, 0); for (bool more = true; more;) { more = false; for (int i = 0; i < t.core; i++) if (!done[i] && (t.joints[i].parent < 0 || done[t.joints[i].parent])) done[i] = 1, t.order.push_back(i), more = true; }
    flatten(t); Animator3 a; a.attach(&t); std::vector<float> r(t.core, 0); std::vector<std::vector<float>> all(t.core);
    for (int act = 0; act < Learned; act++) { Step s; Act k = (Act)act; if (k == Slash || k == Punch || k == Wave || k == Cast || k == Throw || k == Block || k == Cheer) s.over = k; else s.base = k; a.play({s}); for (int f = 0; f < 45; f++) { a.update(1 / 30.f); if (f < 6) continue; const auto& M = a.frame().bone; for (int i = 1; i < t.core; i++) { int p = t.joints[i].parent; const M3 &x = M[p], &y = M[i]; float tr = 0; for (int e = 0; e < 9; e++) tr += x.m[e] * y.m[e]; all[i].push_back(std::acos(std::clamp((tr - 1) / 2, -1.f, 1.f))); } } }
    for (int i = 1; i < t.core; i++) if (!all[i].empty()) { size_t k = all[i].size() * 97 / 100; std::nth_element(all[i].begin(), all[i].begin() + k, all[i].end()); r[i] = all[i][k]; } return r;
}

void Character3::detail(int want) {
    if (!core || (int)rest.size() < core) return;
    rest.resize(core); namesFor(*this); Vox g = voxelizeFit(mesh, 120); std::vector<std::vector<V3>> curve(core); const auto& sk = skeleton(kind); std::vector<BoneLine> lines;
    for (int i = 0; i < core; i++) { int p = joints[i].parent; if (p < 0) { curve[i] = {rest[i]}; continue; } int r = i < (int)sk.size() ? sk[i].role : 3; bool bendy = r == 4 || r == 5 || r == 6 || (r == 1 && kind == Quadruped) || (r == 0 && kind != Humanoid); curve[i] = bendy ? medial(g, rest[p], rest[i]) : std::vector<V3>{rest[p], rest[i]}; int owner = joints[i].rigid ? (p ? p : 0) : i; for (size_t k = 1; k < curve[i].size(); k++) lines.push_back({owner, curve[i][k - 1], curve[i][k]}); }
    std::vector<Chain> chains; Vox rough = g;
    struct Found { std::vector<Chain> f; V3 palm; float reach = 0; } found[2];
    if (kind == Humanoid) for (int e = 0; e < 2; e++) { V3 wr = rest[e ? 6 : 4], dir = wr - rest[e ? 5 : 3]; Vox h = handGrid(mesh, rough, rest[e ? 5 : 3], wr, armLen(rest, e)); found[e].f = findFingers(h, wr, dir, found[e].palm, found[e].reach); }
    if (std::min(found[0].f.size(), found[1].f.size()) < 2) for (auto& q : found) q.f.clear();      // пальцы только на одной руке: это варежки
    if (kind == Humanoid) for (int e = 0; e < 2; e++) {
        int w = e ? 6 : 4, el = e ? 5 : 3; V3 wr = rest[w], dir = wr - rest[el]; dir = dir * (1 / std::max(1e-6f, len(dir))); auto& f = found[e].f; V3 palm = found[e].palm; float reach = found[e].reach;
        for (size_t i = 0; i < g.v.size(); i++) if (g.v[i]) { V3 p = g.center((int)i) - wr; if (dot(p, dir) > 0 && len(p) < std::max(.05f, reach * 1.15f)) { V3 q = p + wr; float o = 1e9f; for (auto& l : lines) if (l.bone != w && l.bone != el) { V3 ab = l.b - l.a; float t = std::clamp(dot(q - l.a, ab) / (dot(ab, ab) + 1e-9f), 0.f, 1.f); o = std::min(o, len(q - l.a - ab * t)); } if (o > len(p) * .5f || dot(p, dir) > .7f * len(p)) g.v[i] = 0; } }
        if (reach < .02f) continue;
        int hand = (int)chains.size(); std::string sd = e ? "_2" : "_1"; Chain c; c.name = "hand"; c.bone = w; c.side = e ? 1.f : -1.f; c.path = f.size() < 3 ? std::vector<V3>{wr, wr + (palm - wr) * 1.9f} : std::vector<V3>{wr, palm}; c.length = len(c.path[1] - wr); chains.push_back(c);
        if (f.size() >= 3) { std::sort(f.begin(), f.end(), [](const Chain& a, const Chain& b) { V3 p = a.path.back(), q = b.path.back(); return p.z != q.z ? p.z > q.z : p.x > q.x; }); int k = 1; for (auto& q : f) { q.bone = w; q.onto = hand; q.side = c.side; q.name = "палец" + std::to_string(k++) + sd; chains.push_back(q); } }
    }
    // --- выступы: своя кость только тому, что в жизни болтается или шагает ---
    auto comp = pieces(mesh); auto extra = findChains(g, lines, kind == Limbless ? .09f : .055f, 40); int base = (int)chains.size(), num = 1, stiff = 0; std::vector<int> id(extra.size(), -1);
    int hb = kind == Humanoid || kind == Quadruped ? 2 : 1; V3 hc; float hz = 0; if (kind != Serpent && kind != Limbless) { hc = (rest[hb] + rest[joints[hb].parent]) * .5f; for (auto& p : mesh.pos) if (std::fabs(p.y - hc.y) < .03f && std::fabs(p.x - hc.x) < .15f) hz = std::max(hz, p.z - hc.z); }
    for (size_t i = 0; i < extra.size(); i++) {
        Chain c = extra[i]; V3 root = c.path[0], tip = c.path.back(), v = tip - root; int r = c.bone < (int)sk.size() ? sk[c.bone].role : 3; bool keep = false;
        // отдельная маленькая деталь (глаз, бровь, болт, пряжка) всегда жёсткая
        int near = 0; float nd = 1e9f; for (size_t k = 0; k < mesh.pos.size(); k++) { float q = len(mesh.pos[k] - tip); if (q < nd) nd = q, near = (int)k; } bool part = comp.size[comp.of[near]] < .3f && comp.share[comp.of[near]] < .25f;
        if (c.onto >= 0 && id[c.onto] < 0) keep = false;
        else if (kind == ManyLegs) keep = c.onto < 0 && c.bone == 0 && tip.y < .1f && c.length > .12f;
        else if (kind == Humanoid && r == 2) keep = c.length > .1f;                                                                                   // предмет в руке
        else if (c.bone == hb && (kind == Humanoid || kind == Quadruped)) keep = worth(c, .1f) && !(tip.z > hc.z + .3f * hz && kind == Humanoid) && v.y < .3f * len(v);   // коса, но не нос, рог или ухо
        else if (kind == Humanoid) keep = worth(c, .12f) && v.z < -.35f * len(v) && c.bone < 2;                                                         // хвост у человечка
        else if (kind == Quadruped) keep = false;
        else keep = worth(c, .1f);
        if (part && !(kind == Humanoid && r == 2) && !(worth(c, .16f) && c.bone == hb)) keep = false;
        if (keep && kind != ManyLegs && !(kind == Humanoid && r == 2) && std::fabs(tip.x - hc.x) > .04f) {      // косички и усы бывают парными; одиночный боковой выступ не болтается
            bool pair = false; for (auto& q : extra) { V3 t = q.path.back(); if (std::fabs(t.x + tip.x - 2 * hc.x) < .05f && std::fabs(t.y - tip.y) < .06f && std::fabs(t.z - tip.z) < .06f && (t.x - hc.x) * (tip.x - hc.x) < 0) pair = pair || worth(q, .1f); } keep = pair; }
        if (!keep) { stiff++; continue; }
        if (c.onto >= 0) c.onto = id[c.onto]; id[i] = (int)chains.size(); c.name = joints[c.bone].name + "_доп" + std::to_string(num++); c.side = tip.x < rest[0].x ? -1.f : 1.f;
        if (kind == ManyLegs) { c.drive = DriveCopy; int o = c.side < 0 ? 2 : 10; if ((rest[o].x < rest[0].x) != (c.side < 0)) o = 12 - o; c.bone = o + 2 * ((num / 2) % 4); c.name = "лапа_доп" + std::to_string(num - 1); }      // лишние лапы шагают вместе с основными
        else if (r == 2 && kind == Humanoid) c.prop = true;    // предмет в руке не гнётся
        chains.push_back(c);
    }
    (void)base;
    // --- сколько частей нужно каждой кости: проигрываем все движения и смотрим, где тело гнётся сильнее всего ---
    std::vector<float> bend = bends(*this), cut(core, 0); std::vector<int> need(core, 1); auto d = depth(g);
    auto thickAt = [&](V3 p) { auto c = g.at(p); float v = 0; for (int z = -1; z < 2; z++) for (int y = -1; y < 2; y++) for (int x = -1; x < 2; x++) if (g.in(c[0] + x, c[1] + y, c[2] + z)) v = std::max(v, d[g.id(c[0] + x, c[1] + y, c[2] + z)]); return v * g.s; };
    auto lineLen = [](const std::vector<V3>& c) { float l = 0; for (size_t k = 1; k < c.size(); k++) l += len(c[k] - c[k - 1]); return l; }; auto point = [&](const std::vector<V3>& c, float t) { float q = t * lineLen(c); for (size_t k = 1; k < c.size(); k++) { float l = len(c[k] - c[k - 1]); if (q <= l || k + 1 == c.size()) return c[k - 1] + (c[k] - c[k - 1]) * (l > 0 ? std::min(1.f, q / l) : 0); q -= l; } return c.back(); };
    for (int i = 1; i < (int)sk.size(); i++) { int r = sk[i].role; if (sk[i].rigid || r == 2 || r == 3 || (r == 1 && kind != Quadruped && kind != Humanoid)) continue; float l = lineLen(curve[i]), rad = 0; for (int k = 1; k < 6; k++) rad += thickAt(point(curve[i], k / 6.f)) / 5; need[i] = std::clamp((int)std::ceil(bend[i] / .42f), 1, std::max(1, int(l / std::max(.02f, rad * .7f)))); }
    if (kind == Humanoid || kind == Quadruped) {               // череп начинается там, где шея уже всего; дальше голова цельная
        float best = 1e9f, at = kind == Humanoid ? .25f : .6f; float a = kind == Humanoid ? .1f : .35f, b = kind == Humanoid ? .45f : .75f; auto sect = [&](float t) { V3 p = point(curve[2], t); if (kind != Humanoid) return thickAt(p); int y = g.at(p)[1], n = 0; for (int z = 0; z < g.n[2]; z++) for (int x = 0; x < g.n[0]; x++) { V3 q = g.center(g.id(x, y, z)); if (std::fabs(q.x - p.x) < .16f && g.v[g.id(x, y, z)]) n++; } return std::sqrt((float)n) * g.s; };
        for (int k = 0; k <= 12; k++) { float t = a + (b - a) * k / 12, q = sect(t) * (1 + .35f * std::fabs(t - at)); if (q < best) best = q, cut[2] = t; }
        need[2] = kind == Humanoid ? 2 : std::clamp((int)std::ceil(bend[2] / .5f), 1, 2) + 1;
    }
    int fingers = 0; for (auto& c : chains) fingers += c.drive == DriveFinger; int loose = (int)chains.size(); for (auto& c : chains) loose -= c.drive == DriveFinger || c.name == "hand";
    assemble(kind, joints, rest, curve, chains, want, order, need, cut);
    std::ostringstream o; auto deg = [&](int i) { return int(bend[i] * 57.3f); }; if (kind == Humanoid) o << "Позвоночник: " << need[1] << " (гнётся до " << deg(1) << "°). Голова цельная. " << (fingers ? "Пальцев: " + std::to_string(fingers) : std::string("Кисти цельные")) << "."; else if (kind == Quadruped) o << "Спина: " << need[1] << " (гнётся до " << deg(1) << "°), хвост: " << need[3] << ". Голова цельная."; else if (kind == Winged) o << "Крылья: по " << need[3] + need[4] << " (взмах до " << std::max(deg(3), deg(4)) << "°)."; else if (kind == Serpent) { int n = 0; for (int i = 1; i < 8; i++) n += need[i]; o << "Хребет: " << n << " частей."; } else if (kind == ManyLegs) o << "Тело цельное, гнутся только лапы."; else o << "Тело: " << need[1] + need[2] << " части.";
    if (loose) o << " Подвижных выступов: " << loose << ".";
    if (stiff) o << " Жёстких деталей: " << stiff << "."; why = o.str(); bind();
}

void Character3::bind() {
    int n = (int)rest.size(); if ((int)order.size() != n) { order.clear(); std::vector<char> done(n, 0); for (bool more = true; more;) { more = false; for (int i = 0; i < n; i++) if (!done[i] && (joints[i].parent < 0 || done[joints[i].parent])) done[i] = 1, order.push_back(i), more = true; } }
    Vox g = voxelizeFit(mesh, 96); auto d = depth(g); skin.assign(mesh.pos.size(), {}); auto group = groupsOf(joints); int m = (int)group.size();
    std::vector<char> finger(m, 0); for (int k = 0; k < m; k++) if (!group[k].empty() && joints[group[k][0]].drive == DriveFinger) finger[k] = 1;
    // у моделей из отдельных кусков узкие щели между деталями тоже проходимы, но дорого
    std::vector<uint8_t> walk = g.v; for (int r = 0; r < 3; r++) { auto w = walk; for (size_t i = 0; i < w.size(); i++) if (walk[i]) { int x = int(i) % g.n[0], y = int(i) / g.n[0] % g.n[1], z = int(i) / g.n[0] / g.n[1]; for (int k = 0; k < 6; k++) { int X = x + (k == 0) - (k == 1), Y = y + (k == 2) - (k == 3), Z = z + (k == 4) - (k == 5); if (g.in(X, Y, Z)) w[g.id(X, Y, Z)] |= 1; } } walk = w; }
    float maxD = *std::max_element(d.begin(), d.end()); std::vector<int> cells; for (size_t i = 0; i < walk.size(); i++) if (walk[i]) cells.push_back((int)i);
    // расстояние по телу до каждой цепочки костей, в толщинах тела вокруг неё
    auto field = [&](const Vox& g, const std::vector<float>& d, const std::vector<int>& cells, const std::vector<uint8_t>& walk, const std::vector<int>& gr, float minRad) {
        struct Seg { V3 a, ab; float L2, t0; }; std::vector<Seg> sg; float rad = 0; int cnt = 0; int b0 = gr[0]; bool solo = joints[b0].parent < 0;
        for (int b : gr) { int p = joints[b].parent < 0 ? b : joints[b].parent, c = joints[b].core; V3 a = rest[p], ab = rest[b] - a; bool leg = joints[b].drive <= DriveBend && b == gr[0] && ((kind == ManyLegs && c >= 2 && c % 2 == 0) || (kind == Quadruped && c >= 4 && c % 2 == 0)); sg.push_back({a, ab, dot(ab, ab) + 1e-9f, leg && gr.size() == 1 ? (kind == ManyLegs ? .45f : .3f) : leg ? .9f : 0});
            for (int i = 0; i <= 6; i++) { V3 q = a + ab * (i / 6.f); auto e = g.at(q); float v = 0; for (int z = -1; z < 2; z++) for (int y = -1; y < 2; y++) for (int x = -1; x < 2; x++) if (g.in(e[0] + x, e[1] + y, e[2] + z)) v = std::max(v, d[g.id(e[0] + x, e[1] + y, e[2] + z)]); if (v > 0) rad += v, cnt++; } }
        rad = std::max(minRad, cnt ? rad / cnt : minRad); if (solo) rad *= .75f;
        std::vector<float> q(g.v.size(), 1e6f); using Q = std::pair<float, int>; std::priority_queue<Q, std::vector<Q>, std::greater<Q>> pq; float nd = 1e9f; int nr = -1;
        for (int i : cells) { V3 c = g.center(i); float r = 1e9f; for (auto& s : sg) { V3 p = c - s.a; float t = std::clamp(dot(p, s.ab) / s.L2, s.t0, 1.f); r = std::min(r, len(p - s.ab * t) / g.s); } if (kind == ManyLegs && solo && d[i] > maxD * .4f && &g.v[0] && minRad > 1) r = 0; if (r < nd) nd = r, nr = i; if (r < 1.1f) q[i] = r, pq.push({r, i}); }
        if (pq.empty() && nr >= 0) q[nr] = nd, pq.push({nd, nr});
        while (!pq.empty()) { auto [k, i] = pq.top(); pq.pop(); if (k > q[i] || k > rad * 9 + 12) continue; int x = i % g.n[0], y = i / g.n[0] % g.n[1], z = i / g.n[0] / g.n[1];
            for (int c = -1; c < 2; c++) for (int e = -1; e < 2; e++) for (int f = -1; f < 2; f++) { if ((!c && !e && !f) || !g.in(x + f, y + e, z + c)) continue; int j = g.id(x + f, y + e, z + c); if (!walk[j]) continue; float w = k + std::sqrt(float(c * c + e * e + f * f)) * (g.v[j] ? 1.f : 4.f); if (w < q[j]) q[j] = w, pq.push({w, j}); } }
        for (int i : cells) q[i] /= rad;
        return q; };
    std::vector<std::vector<float>> D(m);
    {   std::atomic<int> next{0}; auto run = [&] { for (int k; (k = next++) < m; ) if (!group[k].empty() && !finger[k]) D[k] = field(g, d, cells, walk, group[k], 1.2f); };
        unsigned nt = std::min(std::max(std::thread::hardware_concurrency(), 1u), 8u); std::vector<std::thread> th; for (unsigned t = 1; t < nt; t++) th.emplace_back(run); run(); for (auto& t : th) t.join(); }
    // пальцы считаем на отдельной подробной сетке кисти
    struct Hand { Vox g; std::vector<int> grp; std::vector<std::vector<float>> D; int palm = -1; }; std::vector<Hand> hands;
    for (int e = 0; e < 2 && kind == Humanoid; e++) { int w = e ? 6 : 4; Hand h; for (int k = 0; k < m; k++) if (!group[k].empty() && joints[group[k][0]].core == w && k >= core) { if (finger[k]) h.grp.push_back(k); else if (joints[group[k][0]].drive == DriveCopy && joints[group[k][0]].parent == w) h.palm = k; } if (h.grp.empty() || h.palm < 0) continue;
        h.grp.push_back(h.palm); h.g = handGrid(mesh, g, rest[e ? 5 : 3], rest[w], armLen(rest, e)); auto hd = depth(h.g); std::vector<int> hc; for (size_t i = 0; i < h.g.v.size(); i++) if (h.g.v[i]) hc.push_back((int)i); for (int k : h.grp) h.D.push_back(field(h.g, hd, hc, h.g.v, group[k], 1.f)); hands.push_back(std::move(h)); }
    for (size_t v = 0; v < mesh.pos.size(); v++) {
        V3 P = mesh.pos[v]; auto c = g.at(P); int i = g.id(c[0], c[1], c[2]); std::vector<std::pair<float, int>> s; for (int k = 0; k < m; k++) if (!D[k].empty() && D[k][i] < 1e5f) s.push_back({D[k][i], k}); if (s.empty()) s.push_back({1, 0});
        size_t keep = std::min<size_t>(4, s.size()); std::partial_sort(s.begin(), s.begin() + keep, s.end()); std::vector<std::pair<int, float>> w; auto spread = [&](int k, float x) { float soft = joints[group[k][0]].drive == DriveFinger ? .008f : .03f; Piece p = pieceAt(joints, rest, group[k], P, soft); for (int z = 0; z < 2; z++) if (p.w[z] > 0) w.push_back({p.bone[z], p.w[z] * x}); };
        for (size_t j = 0; j < keep; j++) { float x = 1 / std::pow(s[j].first + .12f, 4.f); int k = s[j].second; const Hand* h = nullptr; for (auto& q : hands) if (q.palm == k) h = &q;
            if (h) { V3 r = P - h->g.o; float lim[3] = {h->g.n[0] * h->g.s, h->g.n[1] * h->g.s, h->g.n[2] * h->g.s}; if (r.x > 0 && r.y > 0 && r.z > 0 && r.x < lim[0] && r.y < lim[1] && r.z < lim[2]) { auto a = h->g.at(P); int id = h->g.id(a[0], a[1], a[2]); float sum = 0; std::vector<float> y; for (auto& q : h->D) { float u = q[id] < 1e5f ? 1 / std::pow(q[id] + .12f, 5.f) : 0; y.push_back(u); sum += u; } if (sum > 0) { for (size_t q = 0; q < y.size(); q++) if (y[q] > sum * .03f) spread(h->grp[q], x * y[q] / sum); continue; } } }
            spread(k, x); }
        std::sort(w.begin(), w.end(), [](auto& a, auto& b) { return a.second > b.second; }); std::vector<std::pair<int, float>> u; for (auto& q : w) { bool f = false; for (auto& r : u) if (r.first == q.first) r.second += q.second, f = true; if (!f) u.push_back(q); } std::sort(u.begin(), u.end(), [](auto& a, auto& b) { return a.second > b.second; }); if (u.size() > 4) u.resize(4);
        Skin3 k{}; float sum = 0; for (auto& q : u) sum += q.second; for (size_t j = 0; j < u.size(); j++) k.bone[j] = u[j].first, k.weight[j] = u[j].second / sum; skin[v] = k;
    }
    // --- 1. чёткие сгибы: в локте и колене веса меняются только у самого сустава, рука не гнётся как резиновая ---
    const auto& sk = skeleton(kind); auto coreParent = [&](int i) { return i < (int)sk.size() ? sk[i].parent : i == 15 ? 8 : 10; };
    auto total = [&](const Skin3& k, int c) { float w = 0; for (int e = 0; e < 4; e++) if (joints[k.bone[e]].core == c && joints[k.bone[e]].drive <= DriveBend) w += k.weight[e]; return w; };
    auto move = [&](Skin3& k, int from, int to, float w) {      // перенести w веса с костей from на кость to
        float have = 0; for (int e = 0; e < 4; e++) if (joints[k.bone[e]].core == from && joints[k.bone[e]].drive <= DriveBend) have += k.weight[e]; if (have <= 0) return; w = std::min(w, have); for (int e = 0; e < 4; e++) if (joints[k.bone[e]].core == from && joints[k.bone[e]].drive <= DriveBend) k.weight[e] *= 1 - w / have; int slot = -1, low = 0; for (int e = 0; e < 4; e++) { if (k.bone[e] == to && k.weight[e] > 0) slot = e; if (k.weight[e] < k.weight[low]) low = e; } if (slot < 0) { slot = low; k.bone[slot] = to; k.weight[slot] = 0; } k.weight[slot] += w; };
    for (int b = 1; b < core; b++) {
        if (joints[b].rigid) continue; int p = coreParent(b); if (p < 0 || joints[p].rigid || p == 0 || coreParent(p) < 0) continue; int r = b < (int)sk.size() ? sk[b].role : 3; if (r != 2 && r != 3) continue; if (kind == Quadruped && p < 2) continue;
        V3 J = rest[p], u = J - rest[coreParent(p)], v = rest[b] - J; float lu = len(u), lv = len(v); if (lu < 1e-4f || lv < 1e-4f) continue; V3 ax = u * (1 / lu) + v * (1 / lv); if (len(ax) < .2f) continue; ax = ax * (1 / len(ax)); auto c = g.at(J); float rad = std::max(1.f, d[g.id(c[0], c[1], c[2])]) * g.s, band = std::clamp(rad * .8f, .008f, .5f * std::min(lu, lv));
        for (size_t i = 0; i < skin.size(); i++) { Skin3& k = skin[i]; float wp = total(k, p), wb = total(k, b), w = wp + wb; if (w < .05f) continue; float s = std::clamp(dot(mesh.pos[i] - J, ax) / band * .5f + .5f, 0.f, 1.f); s = s * s * (3 - 2 * s); float want = w * s; if (want > wb) move(k, p, b, want - wb); else move(k, b, p, wb - want); }
    }
    // --- 2. голова цельная: всё выше самого узкого места шеи крепится к одной кости ---
    if ((kind == Humanoid || kind == Quadruped) && joints[2].parent >= core) {
        V3 J = rest[joints[2].parent], ax = rest[2] - J; ax = ax * (1 / std::max(1e-6f, len(ax))); auto c = g.at(J); float neck = std::max(2.f, d[g.id(c[0], c[1], c[2])]) * g.s; std::vector<uint8_t> head(g.v.size(), 0); auto wall = [&](int i) { V3 q = g.center(i) - J; float h = dot(q, ax); return std::fabs(h) < 1.1f * g.s && len(q - ax * h) < neck * 2.4f; };
        std::vector<int> st; int seed = nearest(g, rest[2] - ax * (.35f * len(rest[2] - J)), 6), body = nearest(g, rest[1] * .6f + rest[0] * .4f, 6); if (seed >= 0) st.push_back(seed), head[seed] = 1;
        while (!st.empty()) { int i = st.back(); st.pop_back(); int x = i % g.n[0], y = i / g.n[0] % g.n[1], z = i / g.n[0] / g.n[1]; const int q[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}; for (auto& e : q) { if (!g.in(x + e[0], y + e[1], z + e[2])) continue; int j = g.id(x + e[0], y + e[1], z + e[2]); if (g.v[j] && !head[j] && !wall(j)) head[j] = 1, st.push_back(j); } }
        bool leak = seed < 0 || (body >= 0 && head[body]);      // волосы лежат на плечах: тогда режем просто плоскостью
        float band = std::max(neck * .45f, 1.2f * g.s); int hb = 2;
        for (size_t i = 0; i < skin.size(); i++) { V3 q = mesh.pos[i] - J; float h = dot(q, ax), side = len(q - ax * h); auto a = g.at(mesh.pos[i]); bool in = leak ? h > 0 && total(skin[i], 2) > .15f : head[g.id(a[0], a[1], a[2])]; bool loose = false; for (int e = 0; e < 4; e++) loose |= skin[i].weight[e] > .05f && joints[skin[i].bone[e]].drive == DriveLoose; if (loose) continue;
            float s = side < neck * 1.6f ? std::clamp(h / band * .5f + .5f, 0.f, 1.f) : in ? 1.f : 0.f; s = s * s * (3 - 2 * s); if (in && h > band) s = 1; if (!in && h < -band) s = 0; if (!in && side >= neck * 1.6f) continue;
            if (s >= .999f) { skin[i] = Skin3{{hb, 0, 0, 0}, {1, 0, 0, 0}}; continue; }
            if (s > 0) { Skin3 k = skin[i]; float hw = 0; for (int e = 0; e < 4; e++) if (k.bone[e] == hb) hw += k.weight[e]; float rest0 = std::max(1e-6f, 1 - hw); for (int e = 0; e < 4; e++) k.weight[e] = k.bone[e] == hb ? 0 : k.weight[e] * (1 - s) / rest0; int low = 0; for (int e = 1; e < 4; e++) if (k.weight[e] < k.weight[low]) low = e; k.bone[low] = hb; k.weight[low] = s; float sum = 0; for (float w : k.weight) sum += w; for (float& w : k.weight) w /= sum; skin[i] = k; }
            else { float hw = 0; for (int e = 0; e < 4; e++) if (skin[i].bone[e] == hb) hw += skin[i].weight[e], skin[i].weight[e] = 0; if (hw > .999f) skin[i] = Skin3{{joints[2].parent, 0, 0, 0}, {1, 0, 0, 0}}; else for (float& w : skin[i].weight) w /= 1 - hw; } }
    }
    if (kind == Winged) { V3 J = rest[0] + (rest[1] - rest[0]) * .45f, ax = rest[1] - rest[0]; ax = ax * (1 / std::max(1e-6f, len(ax))); auto c = g.at(J); float band = std::max(2.f, d[g.id(c[0], c[1], c[2])]) * g.s * .45f; for (size_t i = 0; i < skin.size(); i++) if (total(skin[i], 1) > .12f && dot(mesh.pos[i] - J, ax) > band) skin[i] = Skin3{{1, 0, 0, 0}, {1, 0, 0, 0}}; }
    // --- 3. отдельные небольшие детали не растягиваются: глаз, болт, пластина ездят за одной костью ---
    auto comp = pieces(mesh); int nc = (int)comp.size.size(); std::vector<std::map<int, float>> vote(nc); for (size_t i = 0; i < skin.size(); i++) for (int e = 0; e < 4; e++) if (skin[i].weight[e] > 0) vote[comp.of[i]][skin[i].bone[e]] += skin[i].weight[e];
    std::vector<int> fixed(nc, -1); for (int k = 0; k < nc; k++) { if (comp.share[k] > .5f || vote[k].empty()) continue; float all = 0, top = 0; int b = 0; std::map<int, float> byCore; for (auto& q : vote[k]) { all += q.second; byCore[joints[q.first].core] += q.second; if (q.second > top) top = q.second, b = q.first; } float ct = 0; for (auto& q : byCore) ct = std::max(ct, q.second); bool soft = joints[b].drive == DriveFinger || joints[b].drive == DriveLoose; if (soft && comp.size[k] > .03f) continue; float s = ct / all; if (comp.size[k] < .1f || (s > .6f && comp.size[k] < .24f) || s > .9f) if (joints[b].core != 1 || comp.size[k] < .24f) fixed[k] = b; }
    for (size_t i = 0; i < skin.size(); i++) if (fixed[comp.of[i]] >= 0) skin[i] = Skin3{{fixed[comp.of[i]], 0, 0, 0}, {1, 0, 0, 0}};
    for (auto& k : skin) { float sum = 0; for (int e = 0; e < 4; e++) { if (k.weight[e] < 1e-4f) k.weight[e] = 0; sum += k.weight[e]; } if (sum < 1e-4f) k = Skin3{{0, 0, 0, 0}, {1, 0, 0, 0}}; else for (float& w : k.weight) w /= sum; }      // сумма всегда ровно 1
    float lo = 1e9f, jl = 1e9f; for (auto& p : mesh.pos) lo = std::min(lo, p.y); for (int i = 0; i < std::min(n, core); i++) jl = std::min(jl, rest[i].y); groundPad = std::clamp(jl - lo, 0.f, .3f);
    flatten(*this);
}

// Середина тела вдоль луча взгляда через точку проекции
static V3 lift(const Vox& g, V2 q, int view, int skipSide = 0) {
    int ax = view == 0 ? 2 : view == 1 ? 0 : 1; V3 base = view == 0 ? V3{q.x, -q.y, g.o.z} : view == 1 ? V3{g.o.x, -q.y, q.x} : V3{-q.x, g.o.y, -q.y}; auto c = g.at(base); float best = 0; int blen = 0;
    for (int r = 0; r < 7 && !blen; r++) for (int a = -r; a <= r; a++) for (int b = -r; b <= r; b++) { if (std::max(std::abs(a), std::abs(b)) != r) continue; int p[3] = {c[0], c[1], c[2]}; p[(ax + 1) % 3] += a; p[(ax + 2) % 3] += b; int run = 0;
        for (int k = 0; k <= g.n[ax]; k++) { p[ax] = k; bool on = k < g.n[ax] && g.in(p[0], p[1], p[2]) && g.v[g.id(p[0], p[1], p[2])]; if (on && skipSide) { float w = (&g.o.x)[ax] + (k + .5f) * g.s; if (w * skipSide < 0) on = false; } if (on) run++; else { if (run > blen) { blen = run; best = k - run * .5f; } run = 0; } } }
    (&base.x)[ax] = blen ? (&g.o.x)[ax] + best * g.s : 0; return base;
}

Character3 Character3::fromMesh(Mesh3 m, const Brain& brain, int force, int bones) {
    Character3 c; if (m.pos.size() < 4 || m.tris.size() < 3) return c;
    for (int i : m.tris) if (i < 0 || i >= (int)m.pos.size()) return c;
    V3 a, b; bounds(m, a, b); float k = 1 / std::max({b.x - a.x, b.y - a.y, b.z - a.z, 1e-9f}); for (auto& p : m.pos) p = V3{p.x - (a.x + b.x) / 2, p.y - a.y, p.z - (a.z + b.z) / 2} * k;
    if (m.normal.size() != m.pos.size()) makeNormals(m);
    if (m.uv.size() != m.pos.size()) m.uv.assign(m.pos.size(), {});
    // сеть смотрит со всех сторон, у каждого типа своё удобное направление
    auto see = [&](int q, int view) { Mesh3 t = m; turn(t, q); return brain.look(silhouette(t, view).m).prob; };
    auto F = see(0, 0), S = see(0, 1); std::array<std::array<float, KindCount>, 4> T; for (int q = 0; q < 4; q++) T[q] = see(q, 2);
    bounds(m, a, b); V3 e = b - a; std::array<float, KindCount> sc{}; int top = 0;
    auto bestTop = [&](Kind z) { int r = 0; for (int q = 1; q < 4; q++) if (T[q][z] > T[r][z]) r = q; return r; };
    bool tall = e.y > .8f * std::max(e.x, e.z);
    auto body = [&](float deep) { return deep > .85f * e.y ? .3f : 1.f; };       // у зверя за «фигурой человека» спереди тянется длинное туловище
    sc[Humanoid] = std::max(F[Humanoid] * body(e.z), S[Humanoid] * body(e.x)) * (tall || std::min(e.x, e.z) < e.y ? 1.f : .4f); float qf = e.x > e.z * .8f ? F[Quadruped] : 0, qs = e.z > e.x * .8f ? S[Quadruped] : 0; sc[Quadruped] = std::max(qf, qs) * 1.15f;
    float flatK = e.y < .75f * std::max(e.x, e.z) ? 1.f : .35f;
    sc[ManyLegs] = std::max(T[bestTop(ManyLegs)][ManyLegs] * flatK, (tall ? .3f : .7f) * std::max(F[ManyLegs], S[ManyLegs])); sc[Winged] = std::max(T[bestTop(Winged)][Winged] * flatK, std::max(F[Winged], S[Winged])) * .95f; sc[Serpent] = std::max(T[bestTop(Serpent)][Serpent] * flatK, .8f * std::max(F[Serpent], S[Serpent])) * .85f;
    if (force <= 0 && !tall) {                          // человек лежит: в файле вверх смотрит ось z
        int r = bestTop(Humanoid); if (T[r][Humanoid] > .8f && std::max(sc[Quadruped], sc[Humanoid]) < .5f && T[r][Humanoid] > 1.2f * std::max(sc[ManyLegs], sc[Winged])) { turn(m, r); auto up = [](V3 p) { return V3{p.x, p.z, -p.y}; }; for (auto& p : m.pos) p = up(p); for (auto& p : m.normal) p = up(p); return fromMesh(std::move(m), brain, force, bones); }
    }
    sc[Limbless] = std::min(F[Limbless], S[Limbless]) * 1.2f; float sum = 1e-6f; for (float v : sc) sum += v; for (int i = 0; i < KindCount; i++) c.prob[i] = sc[i] / sum;
    c.kind = force >= 0 ? (Kind)force : (Kind)(std::max_element(sc.begin(), sc.end()) - sc.begin());

    int view = 0;
    if (c.kind == Humanoid) { bool side = S[Humanoid] * body(e.x) * (.35f + e.z) > F[Humanoid] * body(e.z) * (.35f + e.x); if (side) turn(m, 1); }
    else if (c.kind == Quadruped) { view = 1; if (qf > qs || (qf + qs < .05f && e.x > e.z)) turn(m, 1); }
    else if (c.kind == ManyLegs) { view = 2; top = bestTop(ManyLegs); turn(m, top); }
    else if (c.kind == Serpent) { view = 2; if (e.x > e.z) turn(m, 1); }
    else if (c.kind == Winged) { int r = bestTop(Winged); if (T[r][Winged] * flatK > std::max(F[Winged], S[Winged])) { view = 2; turn(m, r); } else if (S[Winged] > F[Winged]) turn(m, 1); }
    View w = silhouette(m, view); Guess g = brain.look(w.m, c.kind); if (g.joints.empty()) return c;
    if ((c.kind == Quadruped && g.joints[2].x < g.joints[0].x)) { turn(m, 2); w = silhouette(m, view); g = brain.look(w.m, c.kind); }
    if (c.kind == Serpent) { float hd = g.joints[0].y - g.joints[7].y; if (hd > 0) { turn(m, 2); w = silhouette(m, view); g = brain.look(w.m, c.kind); } }
    if (c.kind == Humanoid) {                           // носки показывают, где перёд
        float toe = 0, ank = 0; int nt = 0, na = 0; Vox v = voxelize(m, 70); for (size_t i = 0; i < v.v.size(); i++) if (v.v[i]) { V3 p = v.center((int)i); if (p.y < .035f) toe += p.z, nt++; else if (p.y > .09f && p.y < .17f) ank += p.z, na++; }
        if (nt && na && toe / nt < ank / na - .004f) { turn(m, 2); w = silhouette(m, 0); g = brain.look(w.m, Humanoid); }
    }
    Vox v = voxelize(m, 150); bounds(m, a, b);
    for (auto& j : g.joints) c.rest.push_back(lift(v, w.back(j), view));
    if (c.kind == Quadruped) {                          // лапы ищем снизу: в профиль они закрывают друг друга
        c.rest[0].x = c.rest[1].x = c.rest[2].x = c.rest[3].x = 0;
        auto blob = [&](float y0, float y1, int fb, int lr, V3 dflt) { V3 s; int n = 0; float mid = (c.rest[0].z + c.rest[1].z) / 2; for (size_t i = 0; i < v.v.size(); i++) if (v.v[i]) { V3 p = v.center((int)i); if (p.y >= y0 && p.y < y1 && (p.z > mid) == (fb > 0) && p.x * lr > 0 && std::fabs(p.z - dflt.z) < .25f) s = s + p, n++; } return n ? s * (1.f / n) : dflt; };
        for (int fb = 0; fb < 2; fb++) for (int lr = 0; lr < 2; lr++) { int o = fb ? 4 : 8, k2 = o + lr * 2; V3 root = c.rest[fb ? 1 : 0], foot = c.rest[k2 + 1]; int s = lr ? 1 : -1; foot.x = s * .06f; foot = blob(-.01f, .06f, fb, s, foot); foot.y = .02f; V3 mid = (root + foot) * .5f; mid.x = foot.x; float hy = foot.y + (root.y - foot.y) * .5f; mid = blob(hy - .03f, hy + .03f, fb, s, mid); mid.y = hy; if (std::fabs(mid.z - (root.z + foot.z) / 2) > .12f) mid.z = (root.z + foot.z) / 2; c.rest[k2] = mid; c.rest[k2 + 1] = foot; }
    }
    if (c.kind == Limbless) { for (int i = 0; i < 3; i++) c.rest[i] = {(a.x + b.x) / 2, a.y + (b.y - a.y) * (.02f + .47f * i), (a.z + b.z) / 2}; }
    if (c.kind == Humanoid) refineHumanoid(v, c.rest, false);
    c.mesh = std::move(m); namesFor(c);
    if (c.kind == Humanoid) for (int i : {8, 10}) c.rest.push_back(c.rest[i] + V3{0, -.03f, .07f});
    c.detail(bones); return c;
}

Character3 Character3::fromRig(Mesh3 m, std::vector<V3> joints, std::vector<Skin3> weights) {
    Character3 c; if (m.pos.size() < 4 || joints.size() != 17 || weights.size() != m.pos.size()) return c;
    V3 a, b; bounds(m, a, b); float k = 1 / std::max({b.x - a.x, b.y - a.y, b.z - a.z, 1e-9f}); V3 o{(a.x + b.x) / 2, a.y, (a.z + b.z) / 2};
    for (auto& p : m.pos) p = V3{p.x - o.x, p.y - o.y, p.z - o.z} * k; for (auto& p : joints) p = V3{p.x - o.x, p.y - o.y, p.z - o.z} * k;
    if (m.normal.size() != m.pos.size()) makeNormals(m);
    if (m.uv.size() != m.pos.size()) m.uv.assign(m.pos.size(), {});
    c.kind = Humanoid; c.prob[Humanoid] = 1; c.mesh = std::move(m); namesFor(c); c.rest = std::move(joints); c.skin = std::move(weights);
    int n = (int)c.rest.size(); std::vector<char> done(n, 0); for (bool more = true; more;) { more = false; for (int i = 0; i < n; i++) if (!done[i] && (c.joints[i].parent < 0 || done[c.joints[i].parent])) done[i] = 1, c.order.push_back(i), more = true; }
    float lo = 1e9f, jl = 1e9f; for (auto& p : c.mesh.pos) lo = std::min(lo, p.y); for (auto& p : c.rest) jl = std::min(jl, p.y); c.groundPad = std::clamp(jl - lo, 0.f, .3f);
    flatten(c); c.why = "манекен"; return c;
}

// ================= Объёмный герой из картинки =================
Character3 Character3::fromImage(const Image& im, const Brain& brain, Image& atlas, int force, int bones) {
    Character3 c; Character f = Character::build(im, brain, force); if (f.verts.empty()) return c;
    c.kind = f.kind; c.prob = f.prob; const Mask& k = f.mask; int W = k.w, H = k.h; float size = 1 / f.scale;
    // сглаженная маска: по ней строится ровный контур
    std::vector<float> s(k.v.begin(), k.v.end()); int r = std::max(1, int(size / 200)); for (int pass = 0; pass < 2; pass++) for (int ax = 0; ax < 2; ax++) { auto t = s; for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float a = 0; for (int i = -r; i <= r; i++) { int X = ax ? x : x + i, Y = ax ? y + i : y; if (X >= 0 && Y >= 0 && X < W && Y < H) a += t[Y * W + X]; } s[y * W + x] = a / (2 * r + 1); } }
    auto field = [&](float x, float y) { x -= .5f; y -= .5f; int X = (int)std::floor(x), Y = (int)std::floor(y); float a = x - X, b = y - Y; auto g = [&](int i, int j) { return i < 0 || j < 0 || i >= W || j >= H ? 0.f : s[j * W + i]; }; return (g(X, Y) * (1 - a) + g(X + 1, Y) * a) * (1 - b) + (g(X, Y + 1) * (1 - a) + g(X + 1, Y + 1) * a) * b - .5f; };
    float st = size / 96; int gw = int(W / st) + 4, gh = int(H / st) + 4; auto P = [&](int x, int y) { return V2{(x - 1) * st, (y - 1) * st}; };
    std::vector<float> fl(size_t(gw) * gh), h(size_t(gw) * gh, 0); for (int y = 0; y < gh; y++) for (int x = 0; x < gw; x++) { V2 p = P(x, y); fl[y * gw + x] = field(p.x, p.y); }
    // надуваем как мембрану: круглое сечение у рук и ног, пухлое тело
    float cell = st / size; for (int it = 0; it < 700; it++) for (int y = 1; y < gh - 1; y++) for (int x = 1; x < gw - 1; x++) { int i = y * gw + x; if (fl[i] <= 0) continue; float n = (h[i - 1] + h[i + 1] + h[i - gw] + h[i + gw] + 2 * cell * cell) / 4; h[i] += 1.85f * (n - h[i]); }
    struct Vtx { V2 p; float z; }; std::vector<Vtx> vs; std::vector<int> tri, vid(size_t(gw) * gh, -1); std::map<std::pair<int, int>, int> cut;
    auto corner = [&](int i) { if (vid[i] < 0) { vid[i] = (int)vs.size(); vs.push_back({P(i % gw, i / gw), std::sqrt(std::max(h[i], 1e-6f))}); } return vid[i]; };
    auto edge = [&](int i, int j) { auto key = std::minmax(i, j); auto it = cut.find(key); if (it != cut.end()) return it->second; float t = fl[i] / (fl[i] - fl[j]); V2 a = P(i % gw, i / gw), b = P(j % gw, j / gw); int id = (int)vs.size(); vs.push_back({a + (b - a) * t, 0}); cut[key] = id; return id; };
    for (int y = 0; y + 1 < gh; y++) for (int x = 0; x + 1 < gw; x++) { int q[4] = {y * gw + x, y * gw + x + 1, (y + 1) * gw + x, (y + 1) * gw + x + 1}; bool flip = (x + y) & 1; int t[2][3] = {{q[0], q[2], flip ? q[3] : q[1]}, {flip ? q[0] : q[1], flip ? q[3] : q[2], flip ? q[1] : q[3]}};
        for (auto& u : t) { int poly[4], n = 0; for (int a = 0; a < 3; a++) { int i = u[a], j = u[(a + 1) % 3]; if (fl[i] > 0) poly[n++] = corner(i); if ((fl[i] > 0) != (fl[j] > 0)) poly[n++] = edge(i, j); } for (int a = 2; a < n; a++) { tri.push_back(poly[0]); tri.push_back(poly[a - 1]); tri.push_back(poly[a]); } } }
    if (c.kind == Limbless) for (auto& v : vs) {       // слизни, бочки, предметы: тело вращения, а не подушка
        int y = std::clamp(int(v.p.y), 0, H - 1), l = W, r2 = -1; for (int j = std::max(0, y - 2); j <= std::min(H - 1, y + 2); j++) for (int x = 0; x < W; x++) if (k.v[j * W + x]) l = std::min(l, x), r2 = std::max(r2, x + 1);
        float R = (r2 - l) * .5f, q = v.p.x - (l + r2) * .5f; bool rim = v.z == 0; v.z = rim || R <= 0 ? 0 : std::sqrt(std::max(0.f, R * R - q * q)) / size; }
    // текстура: слева лицо, справа спина
    std::vector<uint8_t> px = im.rgba; std::vector<uint8_t> on = k.v; for (int pass = 0; pass < 10; pass++) { auto o2 = on; for (int y = 1; y < H - 1; y++) for (int x = 1; x < W - 1; x++) { int i = y * W + x; if (on[i]) continue; for (int e : {-1, 1, -W, W}) if (on[i + e]) { for (int a = 0; a < 3; a++) px[i * 4 + a] = px[(i + e) * 4 + a]; o2[i] = 1; break; } } on = o2; }
    auto back = px;
    if (c.kind == Humanoid || c.kind == Winged || c.kind == Limbless) {   // убрать глаза и рот со спины самым частым цветом вокруг
        int R = int(size * .05f), step = std::max(1, R / 6); for (int y = 0; y < H; y += 2) for (int x = 0; x < W; x += 2) { if (!on[y * W + x]) continue; std::map<int, std::array<int, 4>> cnt; std::array<int, 4> best{}; for (int j = -R; j <= R; j += step) for (int i = -R; i <= R; i += step) { int X = x + i, Y = y + j; if (X < 0 || Y < 0 || X >= W || Y >= H || !k.v[Y * W + X]) continue; auto* p = &px[(Y * W + X) * 4]; auto& q = cnt[(p[0] >> 5) << 6 | (p[1] >> 5) << 3 | p[2] >> 5]; q[0]++; for (int e = 0; e < 3; e++) q[e + 1] += p[e]; if (q[0] > best[0]) best = q; }
            if (!best[0]) continue;
            for (int e = 0; e < 3; e++) for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) if (y + j < H && x + i < W) back[((y + j) * W + x + i) * 4 + e] = uint8_t(best[e + 1] / best[0]); } }
    auto& J = f.pixelJoints;
    if (c.kind == Humanoid) {                          // затылок красим в цвет волос или шапки
        V2 top = J[2], neck = J[1]; float hl = std::hypot(top.x - neck.x, top.y - neck.y); std::map<int, std::array<int, 4>> cnt; for (int y = std::max(0, int(top.y)); y < std::min<float>(H, top.y + hl * .2f); y++) for (int x = 0; x < W; x++) if (k.v[y * W + x]) { auto* p = &px[(y * W + x) * 4]; auto& q = cnt[(p[0] >> 4) << 8 | (p[1] >> 4) << 4 | p[2] >> 4]; q[0]++; for (int e = 0; e < 3; e++) q[e + 1] += p[e]; } std::array<int, 4> best{}; for (auto& q : cnt) if (q.second[0] > best[0]) best = q.second;
        if (best[0]) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { float t = ((neck.x - x) * (neck.x - top.x) + (neck.y - y) * (neck.y - top.y)) / (hl * hl); if (t > .22f && std::hypot(x - (top.x + neck.x) / 2, y - (top.y + neck.y) / 2) < hl * .95f) for (int e = 0; e < 3; e++) back[(y * W + x) * 4 + e] = uint8_t(best[e + 1] / best[0]); }
    }
    atlas = {W * 2, H, std::vector<uint8_t>(size_t(W) * 2 * H * 4, 255)}; for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) for (int e = 0; e < 3; e++) { atlas.rgba[(y * W * 2 + x) * 4 + e] = px[(y * W + x) * 4 + e]; atlas.rgba[(y * W * 2 + W + x) * 4 + e] = back[(y * W + x) * 4 + e]; }
    // раскладываем в объём: человек стоит лицом к нам, зверь в профиль, змея и паук лежат
    float sg = f.mirrored ? -1.f : 1.f, fat = c.kind == Limbless ? .92f : c.kind == Winged ? .8f : 1.f; V2 o0 = J[0]; float topY = 1e9f, botY = -1e9f; for (auto& v : vs) topY = std::min(topY, v.p.y), botY = std::max(botY, v.p.y);
    auto place = [&](V2 p, float z) { float u = (p.x - o0.x) / size, v = (botY - p.y) / size; return c.kind == Quadruped ? V3{z, v, u * sg} : c.kind == Serpent ? V3{(p.y - o0.y) / size, z, u * sg} : c.kind == ManyLegs ? V3{-u, z, (o0.y - p.y) / size} : V3{u, v, z}; };
    size_t n = vs.size(); auto& m = c.mesh; for (int b = 0; b < 2; b++) for (auto& v : vs) { m.pos.push_back(place(v.p, (b ? -1 : 1) * v.z * fat)); bool second = b == 1; m.uv.push_back({(v.p.x + (second ? W : 0)) / (2.f * W), v.p.y / H}); }
    for (int b = 0; b < 2; b++) for (size_t i = 0; i < tri.size(); i += 3) { int q = b * (int)n; m.tris.push_back(tri[i] + q); m.tris.push_back(tri[i + (b ? 2 : 1)] + q); m.tris.push_back(tri[i + (b ? 1 : 2)] + q); }
    for (auto& j : J) c.rest.push_back(place(j, 0));
    namesFor(c); if (c.kind == Humanoid) { for (int i : {8, 10}) c.rest[i].y = std::max(.05f, c.rest[i].y); for (int i : {8, 10}) c.rest.push_back(c.rest[i] + V3{0, -.03f, .07f}); }
    c.bind(); auto shift = [&](auto fn) { for (size_t i = 0; i < m.pos.size(); i++) { V3 e; for (int a = 0; a < 4; a++) e = e + fn(c.skin[i].bone[a]) * c.skin[i].weight[a]; m.pos[i] = m.pos[i] + e; } };
    if (c.kind == Quadruped) {                         // ближняя и дальняя лапы расходятся в стороны
        float body = .06f; for (auto& p : m.pos) body = std::max(body, p.x); auto off = [&](int b) { return V3{b < 4 ? 0.f : ((b - 4) / 2) % 2 ? body * .62f : -body * .62f, 0, 0}; }; shift(off); for (int i = 4; i < 12; i++) c.rest[i] = c.rest[i] + off(i);
    }
    if (c.kind == ManyLegs) {                          // тело приподнято, колени выше, кончики лап на земле
        float hgt = .2f; auto tip = [&](int b) { return b < 2 ? hgt : b % 2 == 0 ? hgt * 1.6f : 0.f; };
        for (size_t i = 0; i < m.pos.size(); i++) { float e = 0; for (int a = 0; a < 4; a++) { int b = c.skin[i].bone[a]; float hh = hgt; if (b >= 2) { V3 A = c.rest[c.joints[b].parent], B = c.rest[b], q = B - A; V3 p = m.pos[i] - A; float t = std::clamp((p.x * q.x + p.z * q.z) / (q.x * q.x + q.z * q.z + 1e-9f), 0.f, 1.f); hh = tip(c.joints[b].parent) * (1 - t) + tip(b) * t; } e += hh * c.skin[i].weight[a]; } m.pos[i].y += e; }
        for (size_t i = 0; i < c.rest.size(); i++) c.rest[i].y += tip((int)i);
    }
    float lo = 1e9f; for (auto& p : m.pos) lo = std::min(lo, p.y); for (auto& p : m.pos) p.y -= lo; for (auto& p : c.rest) p.y -= lo;
    if (c.kind == Limbless || c.kind == Humanoid) { V3 a, b; bounds(m, a, b); if (c.kind == Limbless) for (int i = 0; i < 3; i++) c.rest[i] = {(a.x + b.x) / 2, a.y + (b.y - a.y) * (.02f + .47f * i), 0}; }
    float vol = 0; for (size_t i = 0; i < m.tris.size(); i += 3) vol += dot(m.pos[m.tris[i]], cross(m.pos[m.tris[i + 1]], m.pos[m.tris[i + 2]])); if (vol < 0) for (size_t i = 0; i < m.tris.size(); i += 3) std::swap(m.tris[i + 1], m.tris[i + 2]);
    makeNormals(m); c.detail(bones); return c;
}
} // namespace aa
