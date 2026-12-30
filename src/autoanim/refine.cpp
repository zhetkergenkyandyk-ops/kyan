// Геометрия уточняет догадку сети: где расходятся ноги, где кончается рука, где запястье.
#include "grid.hpp"
#include <algorithm>
#include <queue>
namespace aa {
std::vector<float> depth(const Vox& g) {        // толщина тела вокруг каждого вокселя
    std::vector<float> d(g.v.size(), 0); struct N { int x, y, z; float w; }; std::vector<N> f;
    for (int z = -1; z < 2; z++) for (int y = -1; y < 2; y++) for (int x = -1; x < 2; x++) if (z < 0 || (z == 0 && (y < 0 || (y == 0 && x < 0)))) f.push_back({x, y, z, std::sqrt(float(x * x + y * y + z * z))});
    for (size_t i = 0; i < d.size(); i++) d[i] = g.v[i] ? 1e6f : 0;
    for (int pass = 0; pass < 2; pass++) for (int k = 0; k < (int)d.size(); k++) { int i = pass ? (int)d.size() - 1 - k : k; if (!g.v[i]) continue; int x = i % g.n[0], y = i / g.n[0] % g.n[1], z = i / g.n[0] / g.n[1]; for (auto& e : f) { int X = x + (pass ? -e.x : e.x), Y = y + (pass ? -e.y : e.y), Z = z + (pass ? -e.z : e.z); d[i] = std::min(d[i], (g.in(X, Y, Z) ? d[g.id(X, Y, Z)] : 0) + e.w); } }
    return d;
}


// Пропорции, общие для людей и персонажей
constexpr float HIPK = .5f;    // сустав бедра над развилкой ног, в толщинах бедра
constexpr float KNEEG = .85f;  // колено: доля середины ноги против догадки сети
constexpr float UPK = .62f;    // плечо под верхом плеча, в толщинах руки
constexpr float SHK = .3f;     // плечо глубже подмышки, в толщинах руки
constexpr float WRP = .29f;    // запястье от кончиков пальцев, доля руки
constexpr float ELP = .5f, ELG = .4f; // локоть: середина руки и её доля против сети
struct Slice { float area; V3 c; float ext; int n; };
// Связное пятно сечения на высоте y, ближайшее к точке p
static bool slice(const Vox& g, int y, V3 p, Slice& out, std::vector<int>& mark, int stamp) {
    if (y < 0 || y >= g.n[1]) return false;
    auto c = g.at(p); int R = std::max(3, int(.05f / g.s)), best = -1; float bd = 1e9f;
    for (int z = std::max(0, c[2] - R); z <= std::min(g.n[2] - 1, c[2] + R); z++) for (int x = std::max(0, c[0] - R); x <= std::min(g.n[0] - 1, c[0] + R); x++) if (g.v[g.id(x, y, z)]) { float d = float((x - c[0]) * (x - c[0]) + (z - c[2]) * (z - c[2])); if (d < bd) bd = d, best = g.id(x, y, z); }
    if (best < 0) return false;
    std::vector<int> st{best}; mark[best] = stamp; V3 s; int n = 0; float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f; const int d[4] = {1, -1, g.n[0] * g.n[1], -g.n[0] * g.n[1]};
    while (!st.empty()) { int i = st.back(); st.pop_back(); V3 q = g.center(i); s = s + q; n++; x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); z0 = std::min(z0, q.z); z1 = std::max(z1, q.z); int x = i % g.n[0], z = i / g.n[0] / g.n[1];
        for (int k = 0; k < 4; k++) { if ((k == 0 && x == g.n[0] - 1) || (k == 1 && x == 0) || (k == 2 && z == g.n[2] - 1) || (k == 3 && z == 0)) continue; int j = i + d[k]; if (g.v[j] && mark[j] != stamp) { mark[j] = stamp; st.push_back(j); } } }
    out = {n * g.s * g.s, s * (1.f / n), std::max(x1 - x0, z1 - z0) + g.s, n}; return true;
}
static float median(std::vector<float> v) { if (v.empty()) return 0; std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end()); return v[v.size() / 2]; }
// Расстояние по телу от набора клеток
std::vector<float> geodesic(const Vox& g, const std::vector<int>& from, float limit) {
    std::vector<float> q(g.v.size(), 1e9f); using Q = std::pair<float, int>; std::priority_queue<Q, std::vector<Q>, std::greater<Q>> pq; for (int i : from) q[i] = 0, pq.push({0, i});
    while (!pq.empty()) { auto [k, i] = pq.top(); pq.pop(); if (k > q[i] || k > limit) continue; int x = i % g.n[0], y = i / g.n[0] % g.n[1], z = i / g.n[0] / g.n[1];
        for (int c = -1; c < 2; c++) for (int e = -1; e < 2; e++) for (int f = -1; f < 2; f++) { if ((!c && !e && !f) || !g.in(x + f, y + e, z + c)) continue; int j = g.id(x + f, y + e, z + c); if (!g.v[j]) continue; float w = k + std::sqrt(float(c * c + e * e + f * f)); if (w < q[j]) q[j] = w, pq.push({w, j}); } }
    return q;
}
int nearest(const Vox& g, V3 p, int R) { auto c = g.at(p); int b = -1; float bd = 1e9f; for (int z = -R; z <= R; z++) for (int y = -R; y <= R; y++) for (int x = -R; x <= R; x++) { int X = c[0] + x, Y = c[1] + y, Z = c[2] + z; if (!g.in(X, Y, Z) || !g.v[g.id(X, Y, Z)]) continue; float d = float(x * x + y * y + z * z); if (d < bd) bd = d, b = g.id(X, Y, Z); } return b; }

void refineHumanoid(const Vox& g, std::vector<V3>& j, bool flat) {
    std::vector<V3> net = j; std::vector<int> mark(g.v.size(), 0); int stamp = 0; auto Y = [&](int k) { return g.o.y + (k + .5f) * g.s; }; auto K = [&](float y) { return int((y - g.o.y) / g.s); };
    // --- ноги: поднимаемся по сечениям от стоп, пока ноги не сольются ---
    struct Leg { std::vector<Slice> s; int k0 = 0; } leg[2]; const int knee[2] = {7, 9}, foot[2] = {8, 10}, hip[2] = {13, 14}; int crotch = 1 << 30; bool ok = true;
    // толщина тела вдоль z в столбце x: между соприкоснувшимися бёдрами она мала, в тазу велика
    auto thick = [&](int y, float x) { int X = std::clamp(int((x - g.o.x) / g.s), 0, g.n[0] - 1), n = 0; for (int z = 0; z < g.n[2]; z++) n += g.v[g.id(X, y, z)]; return n; };
    V3 p[2] = {net[8], net[10]}; int k0 = K(std::max({net[8].y, net[10].y, g.o.y + 3 * g.s})); if (net[7].y - net[8].y < .04f || net[9].y - net[10].y < .04f) ok = false;
    for (int k = k0; ok && k < K(net[1].y); k++) {
        Slice a, b; if (!slice(g, k, p[0], a, mark, ++stamp) || !slice(g, k, p[1], b, mark, ++stamp)) break;
        bool same = std::fabs(a.c.x - b.c.x) < g.s * .5f && a.n == b.n;
        if (same) { float mid = (p[0].x + p[1].x) / 2; if (flat || thick(k, mid) >= .72f * std::max(thick(k, p[0].x), thick(k, p[1].x))) { crotch = k; break; }      // ноги срослись
            for (int e = 0; e < 2; e++) { V3 c = p[e]; int n = 0; V3 q; for (int x = 0; x < g.n[0]; x++) for (int z = 0; z < g.n[2]; z++) { int i = g.id(x, k, z); if (mark[i] != stamp) continue; V3 w = g.center(i); if ((w.x > mid) == (p[1].x > p[0].x ? e == 1 : e == 0)) q = q + w, n++; } if (n) c = q * (1.f / n); Slice h{n * g.s * g.s, c, a.ext * .5f, n}; leg[e].s.push_back(h); p[e] = c; }
            continue; }
        leg[0].s.push_back(a); leg[1].s.push_back(b); p[0] = a.c; p[1] = b.c;
    }
    leg[0].k0 = leg[1].k0 = k0;
    if (ok && crotch < (1 << 30) && std::fabs(Y(crotch) - net[13].y) < .25f && crotch - leg[0].k0 > .1f / g.s && crotch - leg[1].k0 > .1f / g.s) {
        float yc = Y(crotch); for (int e = 0; e < 2; e++) { auto& L = leg[e]; auto at = [&](float y) { int i = std::clamp(K(y) - L.k0, 0, std::min((int)L.s.size(), crotch - L.k0) - 1); V3 c; int n = 0; for (int q = std::max(0, i - 2); q <= std::min((int)L.s.size() - 1, i + 2); q++) c = c + L.s[q].c, n++; c = c * (1.f / n); c.y = y; return c; };
            Slice& top = L.s[std::clamp(crotch - L.k0 - 3, 0, (int)L.s.size() - 1)]; float w = flat ? top.ext : 2 * std::sqrt(top.area / 3.1416f); V3 h = at(yc); h.y = yc + HIPK * w; j[hip[e]] = h;
            // щиколотка: выше неё сечение перестаёт быть вытянутой стопой
            std::vector<float> ex; for (auto& q : L.s) ex.push_back(q.ext); float ref = median(ex); V3 a = net[foot[e]]; if (!flat) { int s0 = K(std::max(.012f + g.o.y + 2 * g.s, 0.f)); V3 p = L.s[0].c; Slice q; float ya = a.y; for (int k = L.k0 + int(.05f / g.s); k > s0; k--) { if (!slice(g, k, p, q, mark, ++stamp)) break; if (q.ext > 1.45f * ref) break; ya = Y(k); } a = at(std::max(ya, L.s[0].c.y)); a.y = std::clamp(ya + .012f, .03f, .11f); }
            V3 mid = h * .5f + a * .5f; float yk = mid.y * KNEEG + net[knee[e]].y * (1 - KNEEG); V3 kn = at(yk);
            // согнутая нога: колено там, где осевая линия дальше всего от прямой бедро-стопа
            float dev = 0; V3 bend; V3 ab = a - h; float L2 = dot(ab, ab); for (auto& q : L.s) { if (q.c.y > yc || q.c.y < a.y) continue; float t = std::clamp(dot(q.c - h, ab) / L2, 0.f, 1.f); if (t < .3f || t > .7f) continue; float dd = len(q.c - h - ab * t); if (dd > dev) dev = dd, bend = q.c; }
            if (dev > .1f * std::sqrt(L2)) kn = bend;
            j[knee[e]] = kn; j[foot[e]] = a; }
        float zc = 0; V3 pc = (j[13] + j[14]) * .5f; Slice s; if (slice(g, K(pc.y), pc, s, mark, ++stamp)) zc = s.c.z; if (!flat) for (int e : hip) j[e].z = (j[e].z + zc) / 2; j[0] = pc; j[0].y += .018f; j[0].z = zc;
    }
    // --- руки: идём от кончиков пальцев к телу; подмышка там, где сечение резко растёт ---
    int chest = nearest(g, (net[1] + net[0]) * .5f, int(.06f / g.s)); if (chest < 0) return;
    auto body = geodesic(g, {chest}); const int sh[2] = {11, 12}, el[2] = {3, 5}, ha[2] = {4, 6};
    for (int e = 0; e < 2; e++) {
        V3 fore = net[ha[e]] - net[el[e]]; float fl = len(fore); int tip = -1; float bt = -1; for (size_t i = 0; i < g.v.size(); i++) if (g.v[i] && body[i] < 1e8f) { V3 p = g.center((int)i) - net[ha[e]]; if (len(p) > fl * 1.1f + .03f || dot(p, fore) < -.3f * fl * fl) continue; if (body[i] > bt) bt = body[i], tip = (int)i; }
        if (tip < 0) continue;
        float reach = len(net[sh[e]] - net[el[e]]) + fl + .2f; auto d = geodesic(g, {tip}, reach / g.s); float step = std::max(1.5f, .008f / g.s); int nb = int(reach / g.s / step) + 1; std::vector<V3> c(nb); std::vector<int> cnt(nb, 0); for (size_t i = 0; i < d.size(); i++) if (d[i] < 1e8f) { int b = int(d[i] / step); if (b < nb) c[b] = c[b] + g.center((int)i), cnt[b]++; }
        std::vector<float> ar; int root = -1; int lo = int(.12f / g.s / step); for (int b = 0; b < nb; b++) { if (!cnt[b]) break; c[b] = c[b] * (1.f / cnt[b]); if (b > lo) { std::vector<float> w(ar.begin() + lo / 2, ar.end()); float ref = median(w); if (cnt[b] > 2.f * ref && b + 1 < nb && cnt[b + 1] > 2.f * ref) { root = b; break; } } ar.push_back((float)cnt[b]); }
        if (root < 0) continue;
        float unit = step * g.s, wide = median(std::vector<float>(ar.begin() + root * 6 / 10, ar.end())); float w = flat ? wide / step * g.s : 2 * std::sqrt(wide / step * g.s * g.s / 3.1416f); V3 pit = c[std::max(0, root - 2)], in = net[sh[e]] - pit;
        if (len(in) > .13f) continue;                       // одежда или плащ: верим сети
        V3 along = pit - c[std::max(0, root - 2 - int(.05f / unit))]; float al = len(along); if (al > 1e-5f) along = along * (1 / al); V3 s = pit + along * (SHK * w);
        // рука опущена: сустав выше подмышки, под самым верхом плеча
        auto above = [&](V3 q) { auto t = g.at(q); int n = 0; while (t[1] + n < g.n[1] && g.v[g.id(t[0], t[1] + n, t[2])]) n++; return n * g.s; }; if (along.y > .25f) for (int k = 0; k < 60 && above(s) > UPK * w; k++) { V3 n2 = s + along * (g.s * .5f); if (len(n2 - pit) > .11f || above(n2) == 0) break; s = n2; }
        j[sh[e]] = s;
        int wr = int(root * WRP), bw = wr; float bs = 1e9f; for (int b = int(root * .2f); b <= int(root * .36f); b++) { float t = b / float(root) - WRP, a = (ar[std::max(0, b - 1)] + ar[b] + ar[std::min(root - 1, b + 1)]) / 3 / wide, sc = a + 60 * t * t; if (sc < bs) bs = sc, bw = b; } V3 hnd = c[bw];
        float hn = len(hnd - s); if (hn < .08f) continue;
        j[ha[e]] = hnd; int me = bw + int((root - bw + SHK * w / unit) * ELP); V3 mid = c[std::clamp(me, bw, root - 1)]; float dev = 0; V3 bend, ab = hnd - s; float L2 = dot(ab, ab); for (int b = bw; b < root; b++) { float t = dot(c[b] - s, ab) / L2; if (t < .25f || t > .75f) continue; float dd = len(c[b] - s - ab * t); if (dd > dev) dev = dd, bend = c[b]; }
        V3 want = dev > .1f * std::sqrt(L2) ? bend : net[el[e]] * (1 - ELG) + mid * ELG; V3 q = want; float bd = 1e9f; for (int b = bw + 1; b < root; b++) { float dd = len(c[b] - want); if (dd < bd) bd = dd, q = c[b]; } j[el[e]] = q;
    }
    // --- у симметричной фигуры стороны должны совпадать ---
    float cx = (j[0].x + j[1].x) / 2; long same = 0, all = 0; for (size_t i = 0; i < g.v.size(); i++) if (g.v[i]) { V3 p = g.center((int)i); p.x = 2 * cx - p.x; int x = int(std::floor((p.x - g.o.x) / g.s)); auto q = g.at(p); all++; same += x >= 0 && x < g.n[0] && g.v[g.id(q[0], q[1], q[2])]; }
    if (all && same > all * .86f) { const int pr[6][2] = {{11, 12}, {3, 5}, {4, 6}, {13, 14}, {7, 9}, {8, 10}}; for (auto& p : pr) { V3 a = j[p[0]], b = j[p[1]]; a.x = 2 * cx - a.x; V3 m = (a + b) * .5f; j[p[1]] = m; m.x = 2 * cx - m.x; j[p[0]] = m; } for (int i : {0, 1, 2}) j[i].x = cx; }
}
} // namespace aa
