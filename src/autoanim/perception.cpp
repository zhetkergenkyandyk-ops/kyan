#include <atomic>
#include <thread>
// Восприятие: отделение от фона, нейросеть, сборка меша и весов.
#include "grid.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <queue>
#include <sstream>
namespace aa {
const char* kindName(Kind k) {
    static const char* n[] = {"Гуманоид", "Четвероногое", "Крылатое", "Змея или рыба", "Многоногое", "Без конечностей"};
    return n[k];
}
enum Role { TRUNK, HEAD, ARM, LEG, TAIL, WING, CHAIN, LINK };
const std::vector<Joint>& skeleton(Kind k) {
    static const std::vector<Joint> S[KindCount] = {
        {{"таз", -1, TRUNK, false, false, 1}, {"шея", 0, TRUNK, false, false, 1}, {"голова", 1, HEAD, false, true, 2},
         {"локоть_1", 11, ARM, false, true, 3}, {"кисть_1", 3, ARM, false, true, 3}, {"локоть_2", 12, ARM, false, true, 3}, {"кисть_2", 5, ARM, false, true, 3},
         {"колено_1", 13, LEG, false, false, 0}, {"стопа_1", 7, LEG, false, false, 0}, {"колено_2", 14, LEG, false, false, 0}, {"стопа_2", 9, LEG, false, false, 0},
         {"плечо_1", 1, LINK, true, false, 1}, {"плечо_2", 1, LINK, true, false, 1}, {"бедро_1", 0, LINK, true, false, 1}, {"бедро_2", 0, LINK, true, false, 1}},
        {{"круп", -1, TRUNK, false, false, 1}, {"холка", 0, TRUNK, false, false, 1}, {"голова", 1, HEAD, false, true, 2}, {"хвост", 0, TAIL, false, true, 0},
         {"колено_п1", 1, LEG, false, false, 0}, {"лапа_п1", 4, LEG, false, false, 0}, {"колено_п2", 1, LEG, false, false, 0}, {"лапа_п2", 6, LEG, false, false, 0},
         {"колено_з1", 0, LEG, false, false, 0}, {"лапа_з1", 8, LEG, false, false, 0}, {"колено_з2", 0, LEG, false, false, 0}, {"лапа_з2", 10, LEG, false, false, 0}},
        {{"тело", -1, TRUNK, false, false, 1}, {"голова", 0, HEAD, false, false, 2}, {"хвост", 0, TAIL, false, false, 0},
         {"крыло_1", 0, WING, false, false, 0}, {"конец_1", 3, WING, false, false, 0}, {"крыло_2", 0, WING, false, false, 0}, {"конец_2", 5, WING, false, false, 0}},
        {{"голова", -1, CHAIN, false, false, 1}, {"звено_1", 0, CHAIN, false, false, 1}, {"звено_2", 1, CHAIN, false, false, 1}, {"звено_3", 2, CHAIN, false, false, 1},
         {"звено_4", 3, CHAIN, false, false, 1}, {"звено_5", 4, CHAIN, false, false, 1}, {"звено_6", 5, CHAIN, false, false, 1}, {"хвост", 6, CHAIN, false, false, 1}},
        {{"тело", -1, TRUNK, false, false, 1}, {"голова", 0, HEAD, false, false, 2},
         {"л1_колено", 0, LEG, false, false, 0}, {"л1_лапа", 2, LEG, false, false, 0}, {"л2_колено", 0, LEG, false, false, 0}, {"л2_лапа", 4, LEG, false, false, 0},
         {"л3_колено", 0, LEG, false, false, 0}, {"л3_лапа", 6, LEG, false, false, 0}, {"л4_колено", 0, LEG, false, false, 0}, {"л4_лапа", 8, LEG, false, false, 0},
         {"п1_колено", 0, LEG, false, false, 0}, {"п1_лапа", 10, LEG, false, false, 0}, {"п2_колено", 0, LEG, false, false, 0}, {"п2_лапа", 12, LEG, false, false, 0},
         {"п3_колено", 0, LEG, false, false, 0}, {"п3_лапа", 14, LEG, false, false, 0}, {"п4_колено", 0, LEG, false, false, 0}, {"п4_лапа", 16, LEG, false, false, 0}},
        {{"низ", -1, CHAIN, false, false, 1}, {"середина", 0, CHAIN, false, false, 1}, {"верх", 1, CHAIN, false, false, 1}}};
    return S[k];
}

// ---- Фон ----
static std::vector<int> components(const std::vector<uint8_t>& v, int w, int h, uint8_t val, std::vector<int>& area, std::vector<char>& border) {
    std::vector<int> id(v.size(), -1), st; area.clear(); border.clear();
    for (int s = 0; s < w * h; s++) if (v[s] == val && id[s] < 0) {
        int n = (int)area.size(), a = 0; bool b = false; id[s] = n; st.push_back(s);
        while (!st.empty()) {
            int p = st.back(); st.pop_back(); a++; int x = p % w, y = p / w;
            if (!x || !y || x == w - 1 || y == h - 1) b = true;
            auto go = [&](int q) { if (v[q] == val && id[q] < 0) { id[q] = n; st.push_back(q); } };
            if (x) go(p - 1);
            if (x < w - 1) go(p + 1);
            if (y) go(p - w);
            if (y < h - 1) go(p + w);
        }
        area.push_back(a); border.push_back(b);
    }
    return id;
}
static void cleanup(Mask& m) {               // залить контурный рисунок, убрать мусор
    int w = m.w, h = m.h; std::vector<int> area; std::vector<char> bord;
    long on = 0; for (auto v : m.v) on += v;
    auto id = components(m.v, w, h, 0, area, bord);
    long holes = 0; for (size_t i = 0; i < area.size(); i++) if (!bord[i]) holes += area[i];
    bool lineArt = holes > on * 1.1;
    for (int i = 0; i < w * h; i++) if (!m.v[i] && !bord[id[i]] && (lineArt || area[id[i]] < w * h * 0.0012)) m.v[i] = 1;
    // небольшие разрывы штрихов соединяем при поиске крупнейшей части
    Mask d = m; int r = std::max(1, std::max(w, h) / 160);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (m.v[y * w + x])
        for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) { int X = x + i, Y = y + j; if (X >= 0 && Y >= 0 && X < w && Y < h) d.v[Y * w + X] = 1; }
    id = components(d.v, w, h, 1, area, bord);
    int best = -1; for (size_t i = 0; i < area.size(); i++) if (best < 0 || area[i] > area[best]) best = (int)i;
    for (int i = 0; i < w * h; i++) if (m.v[i] && id[i] != best) m.v[i] = 0;
}
Mask segment(const Image& im, float tol) {
    int w = im.w, h = im.h; Mask m{w, h, std::vector<uint8_t>(size_t(w) * h, 0)};
    if (!w || !h) return m;
    long clear = 0; for (int i = 0; i < w * h; i++) clear += im.rgba[i * 4 + 3] < 100;
    if (clear > w * h * 0.03) { for (int i = 0; i < w * h; i++) m.v[i] = im.rgba[i * 4 + 3] >= 100; cleanup(m); return m; }
    struct C { float r, g, b; int n; }; std::vector<C> cl; int total = 0;
    auto dist = [&](const C& c, const uint8_t* p) { float a = c.r - p[0], b = c.g - p[1], d = c.b - p[2]; return std::sqrt((a * a + b * b + d * d)); };
    auto feed = [&](int x, int y) {
        const uint8_t* p = &im.rgba[(y * w + x) * 4]; total++;
        for (auto& c : cl) if (dist(c, p) < tol) { float k = 1.f / ++c.n; c.r += (p[0] - c.r) * k; c.g += (p[1] - c.g) * k; c.b += (p[2] - c.b) * k; return; }
        if (cl.size() < 24) cl.push_back({(float)p[0], (float)p[1], (float)p[2], 1});
    };
    for (int x = 0; x < w; x++) { feed(x, 0); feed(x, h - 1); }
    for (int y = 1; y < h - 1; y++) { feed(0, y); feed(w - 1, y); }
    cl.erase(std::remove_if(cl.begin(), cl.end(), [&](const C& c) { return c.n < total * 0.04; }), cl.end());
    std::vector<uint8_t> bg(w * h);
    for (int i = 0; i < w * h; i++) for (auto& c : cl) if (dist(c, &im.rgba[i * 4]) < tol) { bg[i] = 1; break; }
    std::vector<int> area; std::vector<char> bord; auto id = components(bg, w, h, 1, area, bord);
    for (int i = 0; i < w * h; i++) m.v[i] = !(bg[i] && (bord[id[i]] || area[id[i]] > w * h * 0.0025));
    cleanup(m); return m;
}

// ---- Нейросеть: 4 свёртки 3x3 с шагом 2, два полносвязных слоя ----
static const int NK[KindCount] = {15, 12, 7, 8, 18, 3}, OFF[KindCount] = {0, 15, 27, 34, 42, 60};
// Два размера сети: большая (основная) и прежняя малая. Размер узнаётся по файлу.
struct Net { int ch[5], hid; int flat() const { return 16 * ch[4]; } size_t count() const; };
static const int SZ[5] = {64, 32, 16, 8, 4}; constexpr int OUTN = KindCount + 2 * 63;
size_t Net::count() const { size_t n = 0; for (int l = 0; l < 4; l++) n += size_t(9) * ch[l] * ch[l + 1] + ch[l + 1]; return n + size_t(flat()) * hid + hid + size_t(hid) * OUTN + OUTN; }
static const Net NETS[2] = {{{1, 32, 64, 128, 192}, 512}, {{1, 16, 32, 64, 96}, 256}};
static const Net* netFor(size_t n) { for (auto& q : NETS) if (q.count() == n) return &q; return nullptr; }
bool Brain::loadMemory(const void* data, size_t bytes) {
    size_t n = bytes / 4; if (!netFor(n)) return false;
    const float* p = (const float*)data; w_.assign(p, p + n); return true;
}
bool Brain::load(const std::string& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate); if (!f) return false; size_t n = size_t(f.tellg()) / 4; if (!netFor(n)) return false;
    std::vector<float> w(n); f.seekg(0); if (!f.read((char*)w.data(), std::streamsize(n * 4))) return false;
    w_ = std::move(w); return true;
}
struct Fit { float sc, ox, oy; };
static bool fitMask(const Mask& m, Fit& f) {
    int x0 = m.w, y0 = m.h, x1 = -1, y1 = -1;
    for (int y = 0; y < m.h; y++) for (int x = 0; x < m.w; x++) if (m.v[y * m.w + x]) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
    if (x1 < 0) return false;
    f.sc = 58.f / std::max(x1 - x0 + 1, y1 - y0 + 1); f.ox = 32 - (x0 + x1 + 1) * .5f * f.sc; f.oy = 32 - (y0 + y1 + 1) * .5f * f.sc; return true;
}
static std::vector<float> toNet(const Mask& m, const Fit& f) {
    std::vector<float> a(4096); const int K = 5;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { int s = 0;
        for (int j = 0; j < K; j++) for (int i = 0; i < K; i++) { int X = (int)std::floor((x + (i + .5f) / K - f.ox) / f.sc), Y = (int)std::floor((y + (j + .5f) / K - f.oy) / f.sc); if (X >= 0 && Y >= 0 && X < m.w && Y < m.h) s += m.v[Y * m.w + X]; }
        a[y * 64 + x] = s / float(K * K); }
    return a;
}
static std::vector<float> forward(const std::vector<float>& all, std::vector<float> a) {
    const Net& N = *netFor(all.size()); const float* w = all.data(); const auto& CH = N.ch;
    for (int l = 0; l < 4; l++) {
        int ci = CH[l], co = CH[l + 1], si = SZ[l], so = SZ[l + 1]; const float* bias = w + 9 * ci * co; std::vector<float> o(size_t(so) * so * co);
        for (int y = 0; y < so; y++) for (int x = 0; x < so; x++) { float* t = &o[(y * so + x) * co]; std::copy(bias, bias + co, t);
            for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) { int Y = 2 * y + j, X = 2 * x + i; if (Y >= si || X >= si) continue;
                const float *in = &a[(Y * si + X) * ci], *k = w + (j * 3 + i) * ci * co;
                for (int c = 0; c < ci; c++) if (float v = in[c]) for (int d = 0; d < co; d++) t[d] += v * k[c * co + d]; }
            for (int c = 0; c < co; c++) t[c] = std::max(0.f, t[c]); }
        w = bias + co; a = std::move(o);
    }
    auto dense = [&](int ni, int no) { std::vector<float> o(w + ni * no, w + ni * no + no); for (int i = 0; i < ni; i++) if (float v = a[i]) for (int j = 0; j < no; j++) o[j] += v * w[i * no + j]; w += ni * no + no; a = std::move(o); };
    dense(N.flat(), N.hid); for (auto& v : a) v = std::max(0.f, v); dense(N.hid, OUTN);
    return a;
}
// Пары левых и правых суставов, которые меняются местами в зеркале
static int mirrorJoint(Kind k, int i) {
    if (k == Humanoid) { static const int m[15] = {0, 1, 2, 5, 6, 3, 4, 9, 10, 7, 8, 12, 11, 14, 13}; return m[i]; }
    if (k == Quadruped) return i < 4 ? i : 4 + ((i - 4) ^ 2);
    if (k == Winged) return i < 3 ? i : i < 5 ? i + 2 : i - 2;
    if (k == ManyLegs) return i < 2 ? i : i < 10 ? i + 8 : i - 8;
    return i;
}
Guess Brain::look(const Mask& m, int force) const {
    Guess g; Fit f; if (w_.empty() || !fitMask(m, f)) return g;
    // сеть смотрит несколько раз: чуть сдвинуто, крупнее, мельче и в зеркале, ответы усредняются
    const float jit[5][3] = {{0, 0, 1}, {.5f, .3f, .965f}, {-.4f, .5f, .965f}, {.3f, -.5f, .93f}, {-.5f, -.3f, .985f}}; std::vector<std::vector<float>> outs; std::vector<Fit> fits;
    for (auto& t : jit) { Fit q = f; q.sc = f.sc * t[2]; q.ox = 32 + (f.ox - 32) * t[2] + t[0]; q.oy = 32 + (f.oy - 32) * t[2] + t[1]; auto a = toNet(m, q); auto b = a; for (int y = 0; y < 64; y++) std::reverse(b.begin() + y * 64, b.begin() + y * 64 + 64); outs.push_back(std::move(a)); outs.push_back(std::move(b)); fits.push_back(q); }
    {   std::atomic<size_t> next{0}; auto run = [&] { for (size_t i; (i = next++) < outs.size(); ) outs[i] = forward(w_, std::move(outs[i])); };
        unsigned nt = std::min(std::max(std::thread::hardware_concurrency(), 1u), 5u); std::vector<std::thread> th; for (unsigned t = 1; t < nt; t++) th.emplace_back(run); run(); for (auto& t : th) t.join(); }
    for (auto& o : outs) { float mx = *std::max_element(o.begin(), o.begin() + KindCount), sum = 0; std::array<float, KindCount> p; for (int i = 0; i < KindCount; i++) sum += p[i] = std::exp(o[i] - mx); for (int i = 0; i < KindCount; i++) g.prob[i] += p[i] / sum / outs.size(); }
    g.kind = force >= 0 ? (Kind)force : (Kind)(std::max_element(g.prob.begin(), g.prob.end()) - g.prob.begin());
    for (int i = 0; i < NK[g.kind]; i++) {
        std::vector<float> xs, ys; for (size_t k = 0; k < outs.size(); k++) { bool mir = k & 1; const Fit& q = fits[k / 2]; int j = KindCount + 2 * (OFF[g.kind] + (mir ? mirrorJoint(g.kind, i) : i)); float x = outs[k][j], y = outs[k][j + 1]; if (mir) x = -x; xs.push_back(((x + 1) * 32 - q.ox) / q.sc); ys.push_back(((y + 1) * 32 - q.oy) / q.sc); }
        auto mean = [](std::vector<float>& v) { std::sort(v.begin(), v.end()); float s = 0; for (size_t k = 2; k + 2 < v.size(); k++) s += v[k]; return s / (v.size() - 4); }; g.joints.push_back({mean(xs), mean(ys)});   // крайние мнения отбрасываем
    }
    return g;
}

// ---- Персонаж ----
static std::vector<float> distField(const Mask& m) {      // расстояние до края силуэта
    int w = m.w, h = m.h; std::vector<float> d(m.v.size()); const float D = 1.4142f;
    for (size_t i = 0; i < d.size(); i++) d[i] = m.v[i] ? 1e6f : 0;
    auto at = [&](int x, int y) { return x < 0 || y < 0 || x >= w || y >= h ? 0.f : d[y * w + x]; };
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float& v = d[y * w + x]; if (v) v = std::min({v, at(x - 1, y) + 1, at(x, y - 1) + 1, at(x - 1, y - 1) + D, at(x + 1, y - 1) + D}); }
    for (int y = h - 1; y >= 0; y--) for (int x = w - 1; x >= 0; x--) { float& v = d[y * w + x]; if (v) v = std::min({v, at(x + 1, y) + 1, at(x, y + 1) + 1, at(x + 1, y + 1) + D, at(x - 1, y + 1) + D}); }
    return d;
}
// Хребет змеи или рыбы: самый длинный путь внутри силуэта. Где голова, решает сеть.
static void spine(const Mask& m, const std::vector<float>& d, float size, std::vector<V2>& j) {
    int st = std::max(1, int(size / 110)), w = m.w / st, h = m.h / st; if (w < 3 || h < 3) return;
    float mx = *std::max_element(d.begin(), d.end()); auto D = [&](int i) { return d[size_t(i / w * st) * m.w + i % w * st]; };
    std::vector<int> from; auto walk = [&](int s) {
        std::vector<float> c(size_t(w) * h, 1e9f); from.assign(c.size(), -1); using Q = std::pair<float, int>; std::priority_queue<Q, std::vector<Q>, std::greater<Q>> q; c[s] = 0; q.push({0, s}); int far = s;
        while (!q.empty()) { auto [k, i] = q.top(); q.pop(); if (k > c[i]) continue; far = i; int x = i % w, y = i / w;
            for (int b = -1; b < 2; b++) for (int a = -1; a < 2; a++) { int X = x + a, Y = y + b; if ((!a && !b) || X < 0 || Y < 0 || X >= w || Y >= h) continue; int n = Y * w + X; float e = D(n); if (e <= 0) continue; float v = k + std::hypot(float(a), float(b)) * (1 + 3 * (1 - e / mx)); if (v < c[n]) { c[n] = v; from[n] = i; q.push({v, n}); } } }
        return far; };
    int s = -1; float best = 1e18f; for (int i = 0; i < w * h; i++) if (D(i) > 0) { float X = i % w * st - j[3].x, Y = i / w * st - j[3].y; if (X * X + Y * Y < best) best = X * X + Y * Y, s = i; }
    if (s < 0) return;
    int a = walk(s), b = walk(a); std::vector<V2> path; for (int i = b; i >= 0; i = from[i]) path.push_back({float(i % w * st), float(i / w * st)});
    if (path.size() < 16) return;
    auto r = [&](V2 p, V2 q) { return std::hypot(p.x - q.x, p.y - q.y); };
    if (r(path.front(), j[0]) + r(path.back(), j[7]) > r(path.back(), j[0]) + r(path.front(), j[7])) std::reverse(path.begin(), path.end());
    size_t cut = path.size() / 20; for (int i = 0; i < 8; i++) j[i] = path[cut + i * (path.size() - 1 - cut) / 7];
}
// Силуэт как сетка толщиной в одну клетку. up = -1: ось y перевёрнута вверх
static Vox flatGrid(const Mask& m, V2 origin, float scale, float sx, float sy, int res) {
    int x0 = m.w, x1 = 0, y0 = m.h, y1 = 0; for (int y = 0; y < m.h; y++) for (int x = 0; x < m.w; x++) if (m.v[y * m.w + x]) x0 = std::min(x0, x), x1 = std::max(x1, x + 1), y0 = std::min(y0, y), y1 = std::max(y1, y + 1);
    auto R = [&](float x, float y) { return V3{(x - origin.x) * scale * sx, (y - origin.y) * scale * sy, 0}; }; V3 a = R((float)x0, (float)y0), b = R((float)x1, (float)y1); if (a.x > b.x) std::swap(a.x, b.x);
    if (a.y > b.y) std::swap(a.y, b.y);
    Vox g; g.s = 1.f / res; g.o = {a.x - 2 * g.s, a.y - 2 * g.s, -g.s / 2}; g.n[0] = int((b.x - a.x) / g.s) + 5; g.n[1] = int((b.y - a.y) / g.s) + 5; g.n[2] = 1; g.v.assign(size_t(g.n[0]) * g.n[1], 0);
    for (size_t i = 0; i < g.v.size(); i++) { V3 p = g.center((int)i); int X = (int)std::floor(p.x * sx / scale + origin.x), Y = (int)std::floor(p.y * sy / scale + origin.y); g.v[i] = X >= 0 && Y >= 0 && X < m.w && Y < m.h && m.v[Y * m.w + X]; }
    return g;
}
Character Character::build(const Image& im, const Brain& brain, int force, int bones) {
    Character c; c.bones = bones; c.mask = segment(im); Guess g = brain.look(c.mask, force); if (g.joints.empty()) return c;
    c.kind = g.kind; c.prob = g.prob;
    auto d = distField(c.mask); int w = c.mask.w, h = c.mask.h; Fit f; fitMask(c.mask, f); float size = 58 / f.sc;
    const auto& sk = skeleton(c.kind); std::vector<char> tip(sk.size(), 1);
    for (auto& j : sk) if (j.parent >= 0) tip[j.parent] = 0;
    for (size_t i = 0; i < g.joints.size(); i++) {        // подтянуть кости внутрь силуэта и к оси конечности
        V2& p = g.joints[i]; float best = 1e18f; V2 q = p; float R = size * (tip[i] || sk[i].role == 7 ? .012f : .03f);
        int X = (int)p.x, Y = (int)p.y; bool in = X >= 0 && Y >= 0 && X < w && Y < h && c.mask.v[Y * w + X];
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (c.mask.v[y * w + x]) {
            float r2 = (x + .5f - p.x) * (x + .5f - p.x) + (y + .5f - p.y) * (y + .5f - p.y);
            float cost = in ? (r2 <= R * R ? -d[y * w + x] * 3 + std::sqrt(r2) : 1e18f) : r2 - d[y * w + x];
            if (cost < best) { best = cost; q = {x + .5f, y + .5f}; } }
        p = q;
    }
    if (c.kind == Serpent) spine(c.mask, d, size, g.joints);
    c.rebuild(g.joints); return c;
}
void Character::rebuild(const std::vector<V2>& pj) {
    pixelJoints = pj; const auto& sk = skeleton(kind); int n = (int)sk.size(); Fit f; if (!fitMask(mask, f)) return;
    int w = mask.w, h = mask.h; float size = 58 / f.sc; scale = 1 / size; origin = pj[0];
    mirrored = (kind == Quadruped && pj[2].x < pj[0].x) || (kind == Serpent && pj[0].x < pj[7].x);
    float sg = mirrored ? -1.f : 1.f; rest.clear(); restAngle.assign(n, 0);
    for (auto p : pj) rest.push_back({(p.x - origin.x) * scale * sg, (p.y - origin.y) * scale});
    float low = -1e9f; for (auto& p : rest) low = std::max(low, p.y);
    for (int i = 0; i < n; i++) if (sk[i].parent >= 0) { V2 v = rest[i] - rest[sk[i].parent]; float a = std::atan2(v.x, v.y);
        if (kind == Humanoid && (i == 3 || i == 4) && a > 2) a -= 6.2832f;
        if (kind == Humanoid && (i == 5 || i == 6) && a < -2) a += 6.2832f;
        restAngle[i] = a; }
    auto len = [&](int a, int b) { V2 v = rest[a] - rest[b]; return std::hypot(v.x, v.y); };
    legLength = kind == Humanoid ? len(13, 7) + len(7, 8) : kind == Quadruped ? len(0, 8) + len(8, 9) : .35f;

    // сетка вершин
    auto dt = distField(mask); float st = size / 78; int gw = int(w / st) + 2, gh = int(h / st) + 2;
    std::vector<int> vid(size_t(gw + 1) * (gh + 1), -1); std::vector<std::array<int, 4>> cells; verts.clear(); tris.clear(); std::vector<V2> px;
    auto vtx = [&](int x, int y) { int& id = vid[y * (gw + 1) + x]; if (id < 0) { id = (int)px.size(); px.push_back({x * st, y * st}); } return id; };
    for (int y = 0; y < gh; y++) for (int x = 0; x < gw; x++) { bool on = false;
        for (int Y = std::max(0, int(y * st)); Y < std::min<float>(h, (y + 1) * st) && !on; Y++) for (int X = std::max(0, int(x * st)); X < std::min<float>(w, (x + 1) * st); X++) if (mask.v[Y * w + X]) { on = true; break; }
        if (on) cells.push_back({vtx(x, y), vtx(x + 1, y), vtx(x, y + 1), vtx(x + 1, y + 1)}); }
    int nv = (int)px.size(); std::vector<std::vector<std::pair<int, float>>> adj(nv);
    for (auto& q : cells) { const int e[6][2] = {{0, 1}, {2, 3}, {0, 2}, {1, 3}, {0, 3}, {1, 2}}; for (int k = 0; k < 6; k++) { float l = k < 4 ? 1.f : 1.4142f; adj[q[e[k][0]]].push_back({q[e[k][1]], l}); adj[q[e[k][1]]].push_back({q[e[k][0]], l}); } }
    auto DT = [&](V2 p) { int x = std::clamp((int)p.x, 0, w - 1), y = std::clamp((int)p.y, 0, h - 1); return dt[y * w + x]; };

    float maxDT = *std::max_element(dt.begin(), dt.end());
    // полный скелет: основные кости, их части и выступы силуэта
    auto to3 = [](V2 p) { return V3{p.x, p.y, 0}; }; nodes.clear(); std::vector<V3> np; std::vector<std::vector<V3>> curve(n); std::vector<BoneLine> lines; Vox vg = flatGrid(mask, origin, scale, sg, 1, 170);
    for (int i = 0; i < n; i++) { Node q; q.name = sk[i].name; q.parent = sk[i].parent; q.rigid = sk[i].rigid; nodes.push_back(q); np.push_back(to3(rest[i])); }
    for (int i = 0; i < n; i++) { int p = sk[i].parent; if (p < 0) { curve[i] = {np[i]}; continue; } bool bendy = sk[i].role == TAIL || sk[i].role == WING || sk[i].role == CHAIN || (sk[i].role == HEAD && kind == Quadruped); curve[i] = bendy ? medial(vg, np[p], np[i]) : std::vector<V3>{np[p], np[i]}; for (size_t k = 1; k < curve[i].size(); k++) lines.push_back({sk[i].rigid ? p : i, curve[i][k - 1], curve[i][k]}); }
    std::vector<Chain> chains; { int num = 1; auto all = findChains(vg, lines, kind == Limbless ? .1f : .05f, 40); std::vector<int> id(all.size(), -1); for (size_t i = 0; i < all.size(); i++) { Chain q = all[i]; int r = sk[q.bone].role; bool keep = kind == ManyLegs ? q.onto < 0 && q.length > .15f && q.bone == 0 : kind == Quadruped || (kind == Humanoid && r != ARM) ? false : r == ARM ? q.length > .1f : worth(q, .1f); if (!keep || (q.onto >= 0 && id[q.onto] < 0)) continue; if (q.onto >= 0) q.onto = id[q.onto]; id[i] = (int)chains.size(); q.name = nodes[q.bone].name + "_доп" + std::to_string(num++); if (r == ARM) q.prop = true; if (kind == ManyLegs) q.drive = DriveCopy, q.bone = 2 + (q.path.back().x > 0 ? 8 : 0) + 2 * (num % 4); chains.push_back(q); } }
    std::vector<int> need(n, 1); std::vector<float> cut(n, 0); for (int i = 1; i < n; i++) { int r = sk[i].role; float l = 0; for (size_t k = 1; k < curve[i].size(); k++) l += aa::len(curve[i][k] - curve[i][k - 1]); need[i] = r == TRUNK ? (kind == Humanoid ? 2 : 3) : r == TAIL ? std::clamp(int(l / .09f), 1, 4) : r == WING || r == CHAIN ? 2 : 1; }
    int hb = kind == Humanoid || kind == Quadruped ? 2 : kind == Winged ? 1 : -1; float skull = kind == Humanoid ? .2f : kind == Quadruped ? .42f : .45f; if (kind == Quadruped) need[2] = 2, cut[2] = skull;
    assemble(kind, nodes, np, curve, chains, bones, order, need, cut); nodeRest.clear(); for (auto& p : np) nodeRest.push_back({p.x, p.y});
    auto group = groupsOf(nodes); int m = (int)group.size(); auto pxOf = [&](V3 p) { return V2{p.x * sg / scale + origin.x, p.y / scale + origin.y}; };

    // геодезическое расстояние от каждой цепочки по силуэту, а не по воздуху
    std::vector<std::vector<float>> D(m);
    for (int b = 0; b < m; b++) {
        if (group[b].empty()) continue;
        struct Seg { V2 a, ab; float L2, t0; }; std::vector<Seg> segs; float rad = 0; int cnt = 0; bool solo = nodes[group[b][0]].parent < 0;
        for (int e : group[b]) { V2 a = pxOf(np[solo ? e : nodes[e].parent]), ab = pxOf(np[e]) - a; bool first = b < n && e == group[b][0]; float t0 = first && sk[b].role == LEG && kind == ManyLegs && sk[b].parent == 0 ? .45f : first && sk[b].role == LEG && kind == Quadruped && sk[b].parent < 2 ? .2f : 0; if (t0 > 0 && group[b].size() > 1) t0 = .9f; segs.push_back({a, ab, ab.x * ab.x + ab.y * ab.y + 1e-6f, t0}); for (int i = 0; i <= 8; i++) rad += DT(a + ab * (i / 8.f)), cnt++; }
        rad = std::max(rad / cnt / st, b < n ? 1.f : .8f); if (solo) rad *= .75f;
        D[b].assign(nv, 1e6f); using Q = std::pair<float, int>; std::priority_queue<Q, std::vector<Q>, std::greater<Q>> pq; int nr = 0; float nd = 1e18f;
        for (int v = 0; v < nv; v++) { float r = 1e18f; for (auto& s : segs) { V2 p = px[v] - s.a; float t = std::clamp((p.x * s.ab.x + p.y * s.ab.y) / s.L2, s.t0, 1.f); V2 q = p - s.ab * t; r = std::min(r, std::hypot(q.x, q.y) / st); } if (r < nd) nd = r, nr = v; if (r < .9f) { D[b][v] = r; pq.push({r, v}); } }
        if (kind == ManyLegs && b == 0) for (int v = 0; v < nv; v++) if (DT(px[v]) > maxDT * .4f) { D[b][v] = 0; pq.push({0.f, v}); }
        if (pq.empty()) { D[b][nr] = nd; pq.push({nd, nr}); }
        while (!pq.empty()) { auto [q, v] = pq.top(); pq.pop(); if (q > D[b][v]) continue; for (auto& e2 : adj[v]) if (q + e2.second < D[b][e2.first]) { D[b][e2.first] = q + e2.second; pq.push({q + e2.second, e2.first}); } }
        for (auto& v : D[b]) v = v / rad;
    }
    // область головы: всё, куда можно попасть от морды, не пересекая шею
    std::vector<char> inHead(nv, 0); V3 J3; V2 headJ, headAx; float neckR = 0;
    if (hb > 0) {
        J3 = kind == Quadruped ? np[nodes[hb].parent] : np[sk[hb].parent] + (np[hb] - np[sk[hb].parent]) * skull; headJ = {J3.x, J3.y}; headAx = kind == Quadruped ? headJ - rest[1] : rest[hb] - headJ; float la = std::hypot(headAx.x, headAx.y); headAx = headAx * (1 / std::max(la, 1e-5f)); neckR = std::max(.02f, DT(pxOf(J3)) * scale);
        auto R2 = [&](int v) { return V2{(px[v].x - origin.x) * scale * sg, (px[v].y - origin.y) * scale}; }; auto wall = [&](int v) { V2 e = R2(v) - headJ; float hh = e.x * headAx.x + e.y * headAx.y; return std::fabs(hh) < .8f * st * scale && std::hypot(e.x - headAx.x * hh, e.y - headAx.y * hh) < neckR * 2.f; };
        int a = 0, z = 0; float da = 1e9f, dz = 1e9f; for (int v = 0; v < nv; v++) { V2 e = R2(v) - rest[hb], f = R2(v) - rest[0]; float x = std::hypot(e.x, e.y), y = std::hypot(f.x, f.y); if (x < da) da = x, a = v; if (y < dz) dz = y, z = v; }
        std::vector<int> stk{a}; inHead[a] = 1; while (!stk.empty()) { int v = stk.back(); stk.pop_back(); for (auto& e : adj[v]) if (!inHead[e.first] && !wall(e.first)) inHead[e.first] = 1, stk.push_back(e.first); }
        if (inHead[z]) {                                    // шея толстая: режем плоскостью поперёк неё, но не дальше размера самой головы
            float far = 2.4f * std::hypot(rest[hb].x - headJ.x, rest[hb].y - headJ.y); for (int v = 0; v < nv; v++) { V2 e = R2(v) - headJ; inHead[v] = kind == Quadruped && e.x * headAx.x + e.y * headAx.y > 0 && std::hypot(e.x, e.y) < far; } }
    }
    std::vector<int> dom(nv);
    for (int v = 0; v < nv; v++) {
        std::vector<std::pair<float, int>> s; for (int b = 0; b < m; b++) if (!D[b].empty()) s.push_back({D[b][v], b});
        size_t keep = std::min<size_t>(4, s.size()); std::partial_sort(s.begin(), s.begin() + keep, s.end()); Vertex q{}; q.pos = {(px[v].x - origin.x) * scale * sg, (px[v].y - origin.y) * scale}; q.uv = {px[v].x / w, px[v].y / h};
        std::vector<std::pair<float, int>> u; for (size_t k = 0; k < keep; k++) { float x = 1 / std::pow(s[k].first + .15f, 4.f); Piece p = pieceAt(nodes, np, group[s[k].second], to3(q.pos), .03f); for (int z = 0; z < 2; z++) if (p.w[z] > 0) { bool f = false; for (auto& r : u) if (r.second == p.bone[z]) r.first += x * p.w[z], f = true; if (!f) u.push_back({x * p.w[z], p.bone[z]}); } }
        std::sort(u.rbegin(), u.rend()); if (u.size() > 4) u.resize(4);
        float sum = 0; for (auto& k : u) sum += k.first; for (size_t k = 0; k < u.size(); k++) q.bone[k] = u[k].second, q.weight[k] = u[k].first / sum;
        for (int b = 1; b < n; b++) { int p0 = sk[b].parent; if ((sk[b].role != ARM && sk[b].role != LEG) || p0 <= 0 || sk[p0].rigid || sk[p0].role != sk[b].role) continue; V2 J = rest[p0], a1 = J - rest[sk[p0].parent], a2 = rest[b] - J; float l1 = std::hypot(a1.x, a1.y), l2 = std::hypot(a2.x, a2.y); if (l1 < 1e-4f || l2 < 1e-4f) continue; V2 ax = a1 * (1 / l1) + a2 * (1 / l2); float la = std::hypot(ax.x, ax.y); if (la < .2f) continue; ax = ax * (1 / la);      // чёткий локоть и колено
            float wp = 0, wb = 0; int ip = -1, ib = -1; for (int k = 0; k < 4; k++) { if (q.weight[k] > 0 && q.bone[k] == p0) wp = q.weight[k], ip = k; if (q.weight[k] > 0 && q.bone[k] == b) wb = q.weight[k], ib = k; } if (wp + wb < .05f || ip < 0 || ib < 0) continue; float band = std::clamp(DT(pxOf(np[p0])) * scale * .8f, .008f, .5f * std::min(l1, l2)); V2 e = q.pos - J; float t = std::clamp((e.x * ax.x + e.y * ax.y) / band * .5f + .5f, 0.f, 1.f); t = t * t * (3 - 2 * t); q.weight[ib] = (wp + wb) * t; q.weight[ip] = (wp + wb) * (1 - t); }
        if (hb > 0) {                                      // голова цельная: морда и глаза не растягиваются
            V2 J = headJ, ax = headAx; float hw = 0; for (int k = 0; k < 4; k++) if (q.weight[k] > 0 && nodes[q.bone[k]].core == hb) hw += q.weight[k];
            if (hw > .12f || inHead[v]) { V2 e = q.pos - J; float band = std::max(.012f, DT(pxOf(J3)) * scale * .45f), t = std::clamp((e.x * ax.x + e.y * ax.y) / band * .5f + .5f, 0.f, 1.f); t = t * t * (3 - 2 * t); if (inHead[v] && (std::fabs(e.x * ax.y - e.y * ax.x) > neckR * 1.4f)) t = 1; if (t > .999f) { for (int k = 0; k < 4; k++) q.weight[k] = 0; q.bone[0] = hb; q.weight[0] = 1; } else { int slot = -1, low = 0; float other = 0; for (int k = 0; k < 4; k++) { if (q.weight[k] > 0 && q.bone[k] == hb) slot = k; else other += q.weight[k]; if (q.weight[k] < q.weight[low]) low = k; } if (slot < 0) { slot = low; other -= q.weight[low]; } if (other > 1e-4f) { for (int k = 0; k < 4; k++) if (k != slot) q.weight[k] *= (1 - t) / other; q.bone[slot] = hb; q.weight[slot] = t; } } }
        }
        { float sum = 0; for (float x : q.weight) sum += x; for (float& x : q.weight) x /= sum; }
        int g0 = inHead[v] ? hb : s[0].second; dom[v] = g0 < n ? g0 : nodes[group[g0][0]].core; verts.push_back(q);
    }
    float bottom = -1e9f; for (auto& v : verts) bottom = std::max(bottom, v.pos.y); groundPad = std::clamp(bottom - low, 0.f, .25f);
    auto up = [&](int b) { int p = sk[b].parent; while (p >= 0 && sk[p].rigid) p = sk[p].parent; return p; };
    auto near = [&](int a, int b) { if (a == b || up(a) == b || up(b) == a) return true; return up(a) == up(b) && (sk[a].role == sk[b].role || sk[a].role == TRUNK || sk[b].role == TRUNK || kind == Winged); };
    struct T { int layer, a, b, c; }; std::vector<T> ts;
    float collar = kind == Humanoid ? 1.2f * std::max(std::hypot(pj[11].x - pj[1].x, pj[11].y - pj[1].y), std::hypot(pj[12].x - pj[1].x, pj[12].y - pj[1].y)) : 0;
    for (auto& q : cells) { bool ok = true, keep = kind != Humanoid ? kind != Quadruped : std::hypot(px[q[0]].x - pj[1].x, px[q[0]].y - pj[1].y) < collar;
        for (int k : q) if (kind == Quadruped && std::min(D[0][k], D[1][k]) < 1.05f) keep = true;
        for (int i = 0; i < 4 && ok && !keep; i++) for (int j = 0; j < i; j++) if (!near(dom[q[i]], dom[q[j]])) { ok = false; break; }
        if (!ok) continue;                                 // рука, прижатая к телу, не тянет его за собой
        int la = sk[dom[q[0]]].layer; ts.push_back({la, q[0], q[2], q[1]}); ts.push_back({la, q[1], q[2], q[3]}); }
    std::stable_sort(ts.begin(), ts.end(), [](const T& a, const T& b) { return a.layer < b.layer; });
    for (auto& t : ts) { tris.push_back(t.a); tris.push_back(t.b); tris.push_back(t.c); }
}
bool Character::saveLabel(const std::string& path) const {
    Fit f; if (!fitMask(mask, f)) return false; std::ofstream o(path, std::ios::binary | std::ios::app); auto a = toNet(mask, f); int32_t k = kind; float kp[36] = {};
    for (size_t i = 0; i < pixelJoints.size(); i++) { kp[2 * i] = (pixelJoints[i].x * f.sc + f.ox) / 32 - 1; kp[2 * i + 1] = (pixelJoints[i].y * f.sc + f.oy) / 32 - 1; }
    o.write((char*)&k, 4); o.write((char*)a.data(), 4096 * 4); o.write((char*)kp, sizeof kp); return bool(o);
}
std::string Character::toJson() const {
    std::ostringstream o; o << "{\"kind\":" << int(kind) << ",\"mirrored\":" << (mirrored ? "true" : "false") << ",\"joints\":[";
    for (size_t i = 0; i < nodes.size(); i++) o << (i ? "," : "") << "{\"name\":\"" << nodes[i].name << "\",\"parent\":" << nodes[i].parent << ",\"x\":" << nodeRest[i].x << ",\"y\":" << nodeRest[i].y << "}";
    o << "],\"vertices\":[";
    for (size_t i = 0; i < verts.size(); i++) { auto& v = verts[i]; o << (i ? "," : "") << "[" << v.pos.x << "," << v.pos.y << "," << v.uv.x << "," << v.uv.y; for (int k = 0; k < 4; k++) o << "," << v.bone[k] << "," << v.weight[k]; o << "]"; }
    o << "],\"triangles\":["; for (size_t i = 0; i < tris.size(); i++) o << (i ? "," : "") << tris[i]; o << "]}"; return o.str();
}

// ---- Обучение движению ----
static float wrap(float a) { while (a > 3.14159f) a -= 6.28318f; while (a < -3.14159f) a += 6.28318f; return a; }
static Pose toPose(const std::vector<V2>& j, const Character& ch, bool mirror) {
    Pose p; const auto& sk = skeleton(ch.kind); float trunk = 0;
    for (size_t i = 1; i < sk.size(); i++) { if (sk[i].rigid) continue; V2 v = j[i] - j[sk[i].parent]; if (mirror) v.x = -v.x; float a = wrap(ch.restAngle[i] - std::atan2(v.x, v.y)); if (i == 1 && sk[1].role == TRUNK) trunk = a; p.w[i] = wrap(sk[i].followsTrunk ? a - trunk : a); }
    return p;
}
bool poseFromSketch(const Image& s, const Character& ch, const Brain& b, Pose& out) {
    Mask m = segment(s); Guess g = b.look(m, ch.kind); if (g.joints.empty()) return false;
    out = toPose(g.joints, ch, ch.kind == Quadruped ? g.joints[2].x < g.joints[0].x : ch.kind == Serpent && g.joints[0].x < g.joints[7].x); return true;
}
static void unwrapFrames(std::vector<Pose>& f, int n) { for (size_t i = 1; i < f.size(); i++) for (int j = 0; j < n; j++) f[i].w[j] = f[i - 1].w[j] + wrap(f[i].w[j] - f[i - 1].w[j]); }
Clip clipFromPoses(const std::vector<Pose>& keys, float sec, Kind k, std::string name) {
    Clip c; c.name = std::move(name); c.kind = k; c.fps = 30; auto K = keys; int n = (int)K.size(); if (!n) return c; K.push_back(K[0]); unwrapFrames(K, MaxJoints); int per = std::max(1, int(sec * 30));
    for (int i = 0; i < n; i++) for (int s = 0; s < per; s++) { float t = s / float(per); t = t * t * (3 - 2 * t); Pose p; for (int j = 0; j < MaxJoints; j++) p.w[j] = K[i].w[j] + (K[i + 1].w[j] - K[i].w[j]) * t; c.frames.push_back(p); }
    return c;
}
Clip learnFromVideo(const std::vector<Image>& fr, float fps, const Character& ch, const Brain& b, std::string name) {
    Clip c; c.name = std::move(name); c.kind = ch.kind; c.fps = fps; if (fr.empty()) return c;
    int w = fr[0].w, h = fr[0].h; const auto& sk = skeleton(ch.kind);
    // ровный фон режем по цвету, сложный вычитаем медианой по времени (камера должна стоять)
    long same = 0, tot = 0; const uint8_t* c0 = &fr[0].rgba[0];
    for (int x = 0; x < w; x++) for (int y : {0, h - 1}) { const uint8_t* p = &fr[0].rgba[(y * w + x) * 4]; tot++; same += std::abs(p[0] - c0[0]) + std::abs(p[1] - c0[1]) + std::abs(p[2] - c0[2]) < 60; }
    bool plain = same > tot * .85; std::vector<uint8_t> bg; std::vector<float> hue; int bx0 = w, by0 = h, bx1 = 0, by1 = 0;
    auto cell = [](const uint8_t* p) { return (p[0] >> 4) * 256 + (p[1] >> 4) * 16 + (p[2] >> 4); }; auto diff = [&](const Image& f, int i) { int d = 0; for (int k = 0; k < 3; k++) d = std::max(d, std::abs(int(f.rgba[i * 4 + k]) - bg[i * 3 + k])); return d; };
    if (!plain) { bg.resize(size_t(w) * h * 3); std::vector<uint8_t> s; int step = std::max<int>(1, (int)fr.size() / 31);
        for (int i = 0; i < w * h; i++) for (int k = 0; k < 3; k++) { s.clear(); for (size_t t = 0; t < fr.size(); t += step) s.push_back(fr[t].rgba[i * 4 + k]); std::nth_element(s.begin(), s.begin() + s.size() / 2, s.end()); bg[i * 3 + k] = s[s.size() / 2]; }
        // туловище могло почти не двигаться и попасть в «фон»: узнаём его по цветам движущихся частей
        std::vector<int> cols(w), rows(h); std::vector<float> fg(4096, .0f), bk(4096, .0f); double nf = 1, nb = 1;
        for (auto& f : fr) for (int i = 0; i < w * h; i++) if (diff(f, i) > 40) { cols[i % w]++; rows[i / w]++; fg[cell(&f.rgba[i * 4])]++; nf++; }
        int lim = (int)fr.size() / 6 + 1; for (int x = 0; x < w; x++) if (cols[x] > lim) { bx0 = std::min(bx0, x); bx1 = std::max(bx1, x); }
        for (int y = 0; y < h; y++) if (rows[y] > lim) { by0 = std::min(by0, y); by1 = std::max(by1, y); }
        for (int i = 0; i < w * h; i++) if (i % w < bx0 - 4 || i % w > bx1 + 4 || i / w < by0 - 4 || i / w > by1 + 4) { bk[cell(&fr[0].rgba[i * 4])]++; nb++; }
        hue.resize(4096); auto sm = [](const std::vector<float>& v, int c) { float t = 0; for (int a = -1; a < 2; a++) for (int b2 = -1; b2 < 2; b2++) for (int d = -1; d < 2; d++) { int r = (c >> 8) + a, g = ((c >> 4) & 15) + b2, l = (c & 15) + d; if (r >= 0 && g >= 0 && l >= 0 && r < 16 && g < 16 && l < 16) t += v[r * 256 + g * 16 + l] * (a || b2 || d ? .35f : 1.f); } return t; };
        for (int c = 0; c < 4096; c++) hue[c] = float(std::log((sm(fg, c) / nf + 1e-5) / (sm(bk, c) / nb + 1e-5))); }
    std::vector<float> foot, cx, tall; std::vector<std::vector<V2>> js;
    for (auto& f : fr) {
        Mask m; if (plain) m = segment(f); else { m = {w, h, std::vector<uint8_t>(size_t(w) * h)}; for (int i = 0; i < w * h; i++) { bool in = i % w >= bx0 && i % w <= bx1 && i / w >= by0 && i / w <= by1; float k = hue[cell(&f.rgba[i * 4])]; m.v[i] = diff(f, i) > 34 ? k > -.5f : in && k > .8f; } cleanup(m); }
        Fit ft; long on = 0; for (auto v : m.v) on += v; if (on < w * h * .004 || !fitMask(m, ft)) continue;
        auto g = b.look(m, ch.kind); float lo = 0, sx = 0, hi = 1e9f; for (int i = 0; i < w * h; i++) if (m.v[i]) { lo = std::max(lo, float(i / w)); hi = std::min(hi, float(i / w)); sx += i % w; }
        if (!js.empty() && ch.kind == Humanoid) {            // не путать ноги, когда они пересекаются
            auto& p = js.back(); auto e = [&](int a, int b2) { V2 d = (g.joints[a] - g.joints[0]) - (p[b2] - p[0]); return std::hypot(d.x, d.y); };
            if (e(8, 8) + e(10, 10) + e(7, 7) + e(9, 9) > e(8, 10) + e(10, 8) + e(7, 9) + e(9, 7)) { std::swap(g.joints[7], g.joints[9]); std::swap(g.joints[8], g.joints[10]); }
        }
        js.push_back(g.joints); foot.push_back(lo); cx.push_back(sx / on); tall.push_back(lo - hi);
    }
    if (js.size() < 3) return c;
    int back = 0; if (ch.kind == Quadruped) for (auto& j : js) back += j[2].x < j[0].x ? 1 : -1;
    bool mir = back > 0 || (ch.kind == Humanoid && cx.back() < cx.front() - w * .1f);
    std::vector<Pose> P; for (auto& j : js) P.push_back(toPose(j, ch, mir));
    auto H = tall; std::nth_element(H.begin(), H.begin() + H.size() / 2, H.end()); float hh = std::max(1.f, H[H.size() / 2]);
    auto F = foot; std::sort(F.begin(), F.end()); float gnd = F[size_t((F.size() - 1) * .85f)];
    // кадры, где фигура видна лишь частично, пропускаем
    for (size_t i = P.size(); i-- > 0;) if (tall[i] < hh * .5f && P.size() > 3) { P.erase(P.begin() + i); foot.erase(foot.begin() + i); cx.erase(cx.begin() + i); }
    unwrapFrames(P, (int)sk.size());
    for (size_t i = 0; i < P.size(); i++) { P[i].lift = std::clamp((gnd - foot[i]) / hh - .03f, 0.f, 1.2f); size_t a = i ? i - 1 : 0, z = std::min(i + 1, P.size() - 1); P[i].dx = z > a ? (cx[z] - cx[a]) / hh * fps / float(z - a) * (mir ? -1 : 1) : 0; }
    for (int pass = 0; pass < 2; pass++) { auto Q = P; for (size_t i = 1; i + 1 < P.size(); i++) { for (size_t j = 0; j < sk.size(); j++) P[i].w[j] = (Q[i - 1].w[j] + 2 * Q[i].w[j] + Q[i + 1].w[j]) / 4; P[i].dx = (Q[i - 1].dx + 2 * Q[i].dx + Q[i + 1].dx) / 4; } }
    // найти повторяющийся цикл
    size_t n = P.size(), ba = 0, bz = n; float best = 1e9f;
    for (size_t a = 0; a < n / 2; a++) for (size_t z = a + size_t(fps * .5f); z < n; z++) { float d = 0; for (size_t j = 0; j < sk.size(); j++) d += std::pow(P[a].w[j] - P[z].w[j], 2.f); if (a && z + 1 < n) for (size_t j = 0; j < sk.size(); j++) d += std::pow((P[a + 1].w[j] - P[a - 1].w[j]) - (P[z + 1].w[j] - P[z - 1].w[j]), 2.f); d = std::sqrt(d / sk.size()) - .25f * (z - a) / float(n); if (d < best) best = d, ba = a, bz = z; }
    c.loop = best < .08f; if (c.loop) P = std::vector<Pose>(P.begin() + ba, P.begin() + bz);
    c.frames = P; return c;
}
bool Clip::save(const std::string& path) const { std::ofstream o(path); o << "AACLIP1\n" << name << "\n" << int(kind) << " " << fps << " " << loop << " " << frames.size() << "\n"; for (auto& p : frames) { o << p.lift << " " << p.dx; for (float v : p.w) o << " " << v; o << "\n"; } return bool(o); }
bool Clip::load(const std::string& path, Clip& c) { std::ifstream i(path); std::string s; if (!std::getline(i, s) || s != "AACLIP1" || !std::getline(i, c.name)) return false; int k; size_t n; if (!(i >> k >> c.fps >> c.loop >> n) || k < 0 || k >= KindCount || n > 100000 || c.fps <= 0) return false; c.kind = (Kind)k; c.frames.resize(n); for (auto& p : c.frames) { i >> p.lift >> p.dx; for (float& v : p.w) i >> v; } return bool(i); }
} // namespace aa
