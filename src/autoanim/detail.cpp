// Сколько угодно костей: поиск выступов тела и дробление основных костей.
#include "grid.hpp"
#include <algorithm>
#include <queue>
namespace aa {
enum Role { TRUNK, HEAD, ARM, LEG, TAIL, WING, CHAIN, LINK };
static float segDist(V3 p, V3 a, V3 b, float* tt = nullptr) { V3 ab = b - a; float t = std::clamp(dot(p - a, ab) / (dot(ab, ab) + 1e-12f), 0.f, 1.f); if (tt) *tt = t; return len(p - a - ab * t); }
static float length(const std::vector<V3>& p) { float l = 0; for (size_t i = 1; i < p.size(); i++) l += len(p[i] - p[i - 1]); return l; }
static V3 along(const std::vector<V3>& p, float t) { float s = std::clamp(t, 0.f, 1.f) * length(p); for (size_t i = 1; i < p.size(); i++) { float l = len(p[i] - p[i - 1]); if (s <= l || i + 1 == p.size()) return p[i - 1] + (p[i] - p[i - 1]) * (l > 0 ? std::min(1.f, s / l) : 0); s -= l; } return p.back(); }
static std::vector<V3> smooth(std::vector<V3> p) { for (int k = 0; k < 4; k++) { auto q = p; for (size_t i = 1; i + 1 < p.size(); i++) p[i] = (q[i - 1] + q[i] * 2 + q[i + 1]) * .25f; } return p; }

// Поиск от набора клеток с притяжением к середине тела; from хранит обратный путь
static void relax(const Vox& g, const std::vector<int>& src, std::vector<float>& q, std::vector<int>* from = nullptr) {   // добавить источники, не пересчитывая всё
    using Q = std::pair<float, int>; std::priority_queue<Q, std::vector<Q>, std::greater<Q>> pq; for (int i : src) if (q[i] > 0) q[i] = 0, pq.push({0, i});
    while (!pq.empty()) { auto [k, i] = pq.top(); pq.pop(); if (k > q[i]) continue; int x = i % g.n[0], y = i / g.n[0] % g.n[1], z = i / g.n[0] / g.n[1];
        for (int c = -1; c < 2; c++) for (int e = -1; e < 2; e++) for (int f = -1; f < 2; f++) { if ((!c && !e && !f) || !g.in(x + f, y + e, z + c)) continue; int j = g.id(x + f, y + e, z + c); if (!g.v[j]) continue; static const float L[4] = {0, 1, 1.4142f, 1.7321f}; float w = k + L[std::abs(c) + std::abs(e) + std::abs(f)]; if (w < q[j]) { q[j] = w; if (from) (*from)[j] = i; pq.push({w, j}); } } }
}
// Кратчайший обратный путь от tip к уже найденному скелету, прижатый к середине тела
static std::vector<int> trace(const Vox& g, const std::vector<float>& q, const std::vector<float>& d, int tip) {
    struct C { float k; int i, from; }; auto cmp = [](const C& a, const C& b) { return a.k > b.k; }; std::priority_queue<C, std::vector<C>, decltype(cmp)> pq(cmp); std::vector<int> from(g.v.size(), -2); pq.push({0, tip, -1}); int end = -1;
    while (!pq.empty()) { C a = pq.top(); pq.pop(); if (from[a.i] != -2) continue; from[a.i] = a.from; if (q[a.i] <= 0) { end = a.i; break; } int x = a.i % g.n[0], y = a.i / g.n[0] % g.n[1], z = a.i / g.n[0] / g.n[1];
        for (int c = -1; c < 2; c++) for (int e = -1; e < 2; e++) for (int f = -1; f < 2; f++) { if ((!c && !e && !f) || !g.in(x + f, y + e, z + c)) continue; int j = g.id(x + f, y + e, z + c); if (!g.v[j] || from[j] != -2) continue; pq.push({a.k + std::sqrt(float(c * c + e * e + f * f)) * (1 + 6 / (d[j] * d[j])), j, a.i}); } }
    std::vector<int> p; for (int k = end; k >= 0; k = from[k]) p.push_back(k); return p;       // от скелета к кончику
}
static std::vector<float> walk(const Vox& g, const std::vector<int>& src, const std::vector<float>* thick, std::vector<int>& from, int stop = -1) {
    std::vector<float> q(g.v.size(), 1e9f); from.assign(g.v.size(), -1); using Q = std::pair<float, int>; std::priority_queue<Q, std::vector<Q>, std::greater<Q>> pq; for (int i : src) q[i] = 0, pq.push({0, i});
    while (!pq.empty()) { auto [k, i] = pq.top(); pq.pop(); if (k > q[i]) continue; if (i == stop) break; int x = i % g.n[0], y = i / g.n[0] % g.n[1], z = i / g.n[0] / g.n[1];
        for (int c = -1; c < 2; c++) for (int e = -1; e < 2; e++) for (int f = -1; f < 2; f++) { if ((!c && !e && !f) || !g.in(x + f, y + e, z + c)) continue; int j = g.id(x + f, y + e, z + c); if (!g.v[j]) continue; float w = k + std::sqrt(float(c * c + e * e + f * f)) * (thick ? 1 + 6 / ((*thick)[j] * (*thick)[j]) : 1.f); if (w < q[j]) q[j] = w, from[j] = i, pq.push({w, j}); } }
    return q;
}
std::vector<V3> medial(const Vox& g, V3 a, V3 b) {
    std::vector<V3> straight{a, b}; int i = nearest(g, a, 6), j = nearest(g, b, 6); if (i < 0 || j < 0 || i == j) return straight;
    auto d = depth(g); std::vector<int> from; auto q = walk(g, {i}, &d, from, j); if (q[j] > 1e8f) return straight;
    std::vector<V3> p; for (int k = j; k >= 0; k = from[k]) p.push_back(g.center(k)); std::reverse(p.begin(), p.end()); p.front() = a; p.back() = b; p = smooth(p); return length(p) > 1.7f * len(b - a) + .02f ? straight : p;
}
std::vector<Chain> findChains(const Vox& g, const std::vector<BoneLine>& bones, float minLen, int limit) {
    std::vector<Chain> out; auto d = depth(g); std::vector<int> owner(g.v.size(), -1), src; std::vector<uint8_t> dead(g.v.size(), 0);
    for (size_t i = 0; i < g.v.size(); i++) if (g.v[i]) { V3 p = g.center((int)i); float best = 1.2f * g.s; for (size_t k = 0; k < bones.size(); k++) { float r = segDist(p, bones[k].a, bones[k].b); if (r < best) best = r, owner[i] = (int)k; } if (owner[i] >= 0) src.push_back((int)i); }
    if (src.empty()) return out;
    std::vector<float> q(g.v.size(), 1e9f); std::vector<int> back(g.v.size(), -1); relax(g, src, q, &back);
    for (int tries = 0; tries < limit * 4 + 20 && (int)out.size() < limit; tries++) {
        int tip = -1; float bt = 0; for (size_t i = 0; i < q.size(); i++) if (g.v[i] && !dead[i] && q[i] < 1e8f && q[i] > bt) bt = q[i], tip = (int)i;
        if (tip < 0 || bt * g.s < minLen) break;
        // быстрая проверка по прямому пути: у пузатого тела кончик сразу упирается в толщу
        { std::vector<int> p; for (int k = tip; k >= 0 && (int)p.size() < 4000; k = q[k] > 0 ? back[k] : -1) p.push_back(k); float top = 0; for (int k : p) top = std::max(top, d[k]); size_t e = 0; float thin = 0; while (e < p.size() && d[p[e]] < .6f * top) thin = std::max(thin, d[p[e]]), e++; float L = e * g.s * 1.2f;
          if (L < minLen * .7f || L < 1.3f * thin * g.s) { V3 t = g.center(tip); float R = std::max(minLen * .6f, top * g.s * .35f); for (size_t i = 0; i < q.size(); i++) if (g.v[i] && len(g.center((int)i) - t) < R) dead[i] = 1; continue; } }
        std::vector<int> path = trace(g, q, d, tip); if (path.empty()) { dead[tip] = 1; continue; } int root = path[0]; float body = d[root]; // выступ начинается там, где тело становится заметно тоньше, чем у основания
        float top = body; for (int k : path) top = std::max(top, d[k]); size_t cut = path.size() - 1; while (cut > 0 && d[path[cut - 1]] < .5f * top) cut--;
        std::vector<V3> p; float thin = 0; for (size_t k = cut; k < path.size(); k++) p.push_back(g.center(path[k])), thin = std::max(thin, d[path[k]]); float L = length(p);
        bool good = L > minLen && L > 2.f * thin * g.s;    // шар и угол куба отсеиваются, ухо и хвост остаются
        if (!good) { V3 t = g.center(tip); float R = std::max(minLen * .6f, 2 * g.s); for (size_t i = 0; i < q.size(); i++) if (g.v[i] && len(g.center((int)i) - t) < R) dead[i] = 1; continue; }
        Chain c; c.thin = thin * g.s; int o = owner[root]; if (o >= (int)bones.size()) { c.onto = o - (int)bones.size(); c.bone = out[c.onto].bone; } else c.bone = bones[o].bone;
        c.path = smooth(p); c.length = L; int id = (int)bones.size() + (int)out.size(); for (int k : path) if (owner[k] < 0) owner[k] = id;
        relax(g, path, q, &back); for (int k : path) back[k] = -1; out.push_back(c);
    }
    return out;
}
std::vector<Chain> findFingers(const Vox& g, V3 wrist, V3 dir, V3& palm, float& reach) {
    std::vector<Chain> out; int w = nearest(g, wrist, 8); reach = 0; if (w < 0) return out; dir = dir * (1 / std::max(1e-6f, len(dir)));
    std::vector<int> src; for (size_t i = 0; i < g.v.size(); i++) if (g.v[i]) { V3 p = g.center((int)i) - wrist; if (dot(p, dir) < 0 && len(p) < g.n[0] * g.s * .22f) src.push_back((int)i); }
    if (src.empty()) src.push_back(w);
    auto d = depth(g); std::vector<int> from; auto q = walk(g, src, nullptr, from); int tip = -1; float bt = 0; for (size_t i = 0; i < q.size(); i++) if (g.v[i] && q[i] < 1e8f && q[i] > bt) bt = q[i], tip = (int)i;
    if (tip < 0) return out;
    reach = bt * g.s; V3 c; int n = 0; for (size_t i = 0; i < q.size(); i++) if (g.v[i] && q[i] > bt * .36f && q[i] < bt * .46f) c = c + g.center((int)i), n++; palm = n ? c * (1.f / n) : wrist + dir * (reach * .42f); float palmR = 1; for (size_t i = 0; i < q.size(); i++) if (g.v[i] && q[i] > bt * .2f && q[i] < bt * .45f) palmR = std::max(palmR, d[i]);
    // пальцы: острова за пальмой. Клетки ладони = толстые или близкие к запястью
    std::vector<uint8_t> dead(g.v.size(), 0); std::vector<int> body; for (size_t i = 0; i < q.size(); i++) if (g.v[i] && q[i] < bt * .4f) body.push_back((int)i);
    std::vector<float> e(g.v.size(), 1e9f); relax(g, body, e);
    for (int tries = 0; tries < 24 && out.size() < 6; tries++) {
        int t = -1; float b2 = 0; for (size_t i = 0; i < e.size(); i++) if (g.v[i] && !dead[i] && e[i] < 1e8f && e[i] > b2) b2 = e[i], t = (int)i;
        if (t < 0 || b2 * g.s < reach * (out.empty() ? .2f : .13f)) break;
        std::vector<V3> p; std::vector<float> th; std::vector<int> cells = trace(g, e, d, t); std::reverse(cells.begin(), cells.end()); for (int k : cells) p.push_back(g.center(k)), th.push_back(d[k]);
        if (p.size() < 4) { dead[t] = 1; continue; }
        // толщина самого пальца: от кончика до места, где он входит в ладонь
        std::vector<float> m(th.begin() + th.size() / 8, th.begin() + std::max<size_t>(th.size() / 8 + 1, th.size() * 5 / 8)); std::nth_element(m.begin(), m.begin() + m.size() / 2, m.end()); float r = std::max(1.f, m[m.size() / 2]); size_t end = p.size(); for (size_t k = th.size() / 2; k < th.size(); k++) if (th[k] > 1.7f * r + .5f) { end = k; break; }
        p.resize(end); std::reverse(p.begin(), p.end()); float L = length(p); float a25 = th[th.size() / 5], a60 = th[std::min(th.size() - 1, std::min(end, th.size() * 3 / 5))]; bool good = L > 3.2f * r * g.s && L > reach * .13f && a60 < 1.75f * a25 + 1;
        float R = (good ? 1.9f * r + 1 : 3 * r) * g.s; for (size_t i = 0; i < e.size(); i++) if (g.v[i] && !dead[i]) { V3 x = g.center((int)i); float bd = 1e9f; if (good) { for (size_t k = 0; k < p.size(); k += 2) bd = std::min(bd, len(x - p[k])); } else bd = len(x - g.center(t)); if (bd < R) dead[i] = 1; }
        if (good) { relax(g, cells, e); Chain f; f.thin = r * g.s; f.path = smooth(p); f.length = L; f.drive = DriveFinger; out.push_back(f); }
    }
    if (out.size() > 5) { std::stable_sort(out.begin(), out.end(), [](const Chain& a, const Chain& b) { return a.length > b.length; }); out.resize(5); }
    return out;
}

bool worth(const Chain& c, float minLen) { return c.length > minLen && c.length > 3.2f * c.thin; }

void assemble(Kind kind, std::vector<Node>& N, std::vector<V3>& P, const std::vector<std::vector<V3>>& curve, std::vector<Chain> chains, int want, std::vector<int>& order, const std::vector<int>& need, const std::vector<float>& cut) {
    int nc = (int)N.size(); for (int i = 0; i < nc; i++) N[i].core = i, N[i].drive = DriveCore, N[i].group = i;
    const auto& sk = skeleton(kind); auto role = [&](int i) { return i < (int)sk.size() ? sk[i].role : (int)LINK; };
    struct Part { int bone, chain, k; float len, weight; }; std::vector<Part> part;
    for (int i = 0; i < nc; i++) if (N[i].parent >= 0 && !N[i].rigid && i < (int)sk.size()) { int r = role(i); float l = length(curve[i]); int k = want ? (cut[i] > 0 ? 2 : 1) : std::max(1, need[i]); part.push_back({i, -1, k, l, r == TRUNK || r == TAIL || r == CHAIN ? 1.5f : r == WING ? 1.2f : 1.f}); }
    auto cost = [&](const Chain& c) { return c.onto >= 0 || c.name == "hand" ? 1 : 2; };                       // цепочка = крепление + кости
    if (want) { int left = want - nc; std::vector<char> keep(chains.size(), 1); std::vector<int> by(chains.size()); for (size_t i = 0; i < by.size(); i++) by[i] = (int)i; std::stable_sort(by.begin(), by.end(), [&](int a, int b) { auto s = [&](const Chain& c) { return c.name == "hand" ? 9.f : c.length * (c.drive == DriveFinger ? .5f : 1.f); }; return s(chains[a]) > s(chains[b]); }); for (int i : by) { int c = cost(chains[i]); if (left >= c && (chains[i].onto < 0 || keep[chains[i].onto])) left -= c; else keep[i] = 0; }
        std::vector<int> id(chains.size(), -1); std::vector<Chain> q; for (size_t i = 0; i < chains.size(); i++) if (keep[i] && (chains[i].onto < 0 || id[chains[i].onto] >= 0)) { id[i] = (int)q.size(); if (chains[i].onto >= 0) chains[i].onto = id[chains[i].onto]; q.push_back(chains[i]); } chains = q; }
    for (size_t i = 0; i < chains.size(); i++) { auto& c = chains[i]; int k = 1; if (!want && c.name != "hand") k = c.drive == DriveFinger ? 3 : c.prop ? 1 : c.drive == DriveCopy ? 2 : std::clamp(int(c.length / .06f + .5f), 2, 6); part.push_back({-1, (int)i, k, c.length, c.name == "hand" ? .3f : c.drive == DriveFinger ? 2.2f : c.prop ? .2f : 1.5f}); }
    if (want) { int total = nc; for (auto& p : part) if (p.chain >= 0) total += cost(chains[p.chain]) ; for (auto& p : part) if (p.chain < 0) total += p.k - 1;
        std::priority_queue<std::pair<float, int>> pq; for (size_t i = 0; i < part.size(); i++) pq.push({part[i].len * part[i].weight / part[i].k, (int)i});
        while (total < want && !pq.empty()) { int i = pq.top().second; pq.pop(); part[i].k++; total++; pq.push({part[i].len * part[i].weight / part[i].k, i}); } }
    // материализация
    std::vector<std::vector<int>> piece(nc + chains.size());
    for (auto& p : part) if (p.bone >= 0) { int b = p.bone, prev = N[b].parent; for (int k = 1; k < p.k; k++) { Node n; n.name = N[b].name + "." + std::to_string(k); n.parent = prev; n.core = b; n.drive = DriveBend; n.t = std::pow(k / float(p.k), .7f); n.group = b; prev = (int)N.size(); N.push_back(n); P.push_back(along(curve[b], cut[b] > 0 ? cut[b] * k / float(p.k - 1) : k / float(p.k))); piece[b].push_back(prev); } N[b].parent = prev; piece[b].push_back(b); }
    for (int i = 0; i < nc; i++) if (piece[i].empty()) piece[i].push_back(i);
    for (auto& p : part) if (p.chain >= 0) {
        int ci = p.chain; auto& c = chains[ci]; int g = nc + ci; const auto& host = piece[c.onto >= 0 ? nc + c.onto : c.bone]; int base, fol = host.back();
        if (c.name == "hand") { base = c.bone; fol = c.bone; }
        else if (c.onto >= 0 && chains[c.onto].name == "hand") { Node r; r.name = c.name + ".0"; r.parent = N[fol].parent; r.rigid = true; r.drive = DriveCopy; r.follow = fol; r.core = c.bone; r.side = c.side; r.group = g; base = (int)N.size(); N.push_back(r); P.push_back(c.path[0]); }
        else { float bd = 1e9f; for (int h : host) { int q = N[h].parent < 0 ? h : N[h].parent; float e = segDist(c.path[0], P[q], P[h]); if (e < bd) bd = e, fol = h; } Node r; r.name = c.name + ".0"; r.parent = N[fol].parent < 0 ? fol : N[fol].parent; r.rigid = true; r.drive = DriveCopy; r.follow = fol; r.core = c.bone; r.group = g; r.side = c.side; base = (int)N.size(); N.push_back(r); P.push_back(c.path[0]); }
        int prev = base; for (int k = 1; k <= p.k; k++) { Node n; n.name = c.name == "hand" ? N[c.bone].name + ".ладонь" + (p.k > 1 ? std::to_string(k) : "") : c.name + "." + std::to_string(k); n.parent = prev; n.core = c.bone; n.side = c.side; n.group = g; n.t = k / float(p.k); n.drive = c.name == "hand" || c.prop ? DriveCopy : c.drive; n.follow = k == 1 ? fol : prev; if (c.drive == DriveCopy) n.follow = c.bone + (k > (p.k + 1) / 2 ? 1 : 0); prev = (int)N.size(); N.push_back(n); P.push_back(along(c.path, k / float(p.k))); piece[g].push_back(prev); }
    }
    // порядок: родитель и образец всегда раньше
    order.clear(); std::vector<char> done(N.size(), 0); bool more = true; while (more) { more = false; for (size_t i = 0; i < N.size(); i++) if (!done[i] && (N[i].parent < 0 || done[N[i].parent]) && (N[i].follow < 0 || done[N[i].follow] || N[i].follow < nc)) { done[i] = 1; order.push_back((int)i); more = true; } }
}
std::vector<std::vector<int>> groupsOf(const std::vector<Node>& n) { int m = 0; for (auto& q : n) m = std::max(m, q.group + 1); std::vector<std::vector<int>> g(m); for (size_t i = 0; i < n.size(); i++) if (!n[i].rigid) g[n[i].group].push_back((int)i); for (auto& q : g) if (!q.empty() && n[q[0]].drive == DriveCore && q.size() > 1) std::rotate(q.begin(), q.begin() + 1, q.end()); return g; }
Piece pieceAt(const std::vector<Node>& n, const std::vector<V3>& pos, const std::vector<int>& g, V3 p, float soft) {
    float bd = 1e9f, bt = 0; int bi = 0; for (size_t i = 0; i < g.size(); i++) { int b = g[i], q = n[b].parent < 0 ? b : n[b].parent; float t, e = segDist(p, pos[q], pos[b], &t); if (e < bd) bd = e, bt = t, bi = (int)i; }
    Piece r{{g[bi], g[bi]}, {1, 0}}; int b = g[bi], q = n[b].parent < 0 ? b : n[b].parent; float L = len(pos[b] - pos[q]), s = std::min(soft, L * .5f); if (g.size() < 2 || s <= 0) return r;
    float a = bt * L, z = L - a; if (a < s && bi > 0) { r.bone[1] = g[bi - 1]; r.w[1] = .5f * (1 - a / s); } else if (z < s && bi + 1 < (int)g.size()) { r.bone[1] = g[bi + 1]; r.w[1] = .5f * (1 - z / s); } r.w[0] = 1 - r.w[1]; return r;
}
} // namespace aa
