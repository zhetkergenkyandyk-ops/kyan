// Внутренний заголовок: объёмная сетка тела. Плоская картинка = сетка толщиной в одну клетку.
#pragma once
#include "autoanim3d.hpp"
#include <algorithm>
#include <cmath>
namespace aa {
inline float len(V3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
struct Vox {
    int n[3]; V3 o; float s; std::vector<uint8_t> v;   // 1 = внутри тела
    int id(int x, int y, int z) const { return (z * n[1] + y) * n[0] + x; }
    bool in(int x, int y, int z) const { return x >= 0 && y >= 0 && z >= 0 && x < n[0] && y < n[1] && z < n[2]; }
    std::array<int, 3> at(V3 p) const { return {std::clamp(int((p.x - o.x) / s), 0, n[0] - 1), std::clamp(int((p.y - o.y) / s), 0, n[1] - 1), std::clamp(int((p.z - o.z) / s), 0, n[2] - 1)}; }
    V3 center(int i) const { int x = i % n[0], y = i / n[0] % n[1], z = i / n[0] / n[1]; return {o.x + (x + .5f) * s, o.y + (y + .5f) * s, o.z + (z + .5f) * s}; }
};
std::vector<float> depth(const Vox& g);                              // расстояние до поверхности, в клетках
// Уточнение суставов по форме тела. y вверх, размер тела 1.
void refineHumanoid(const Vox& g, std::vector<V3>& j, bool flat);
std::vector<float> geodesic(const Vox& g, const std::vector<int>& from, float limit = 1e9f);
int nearest(const Vox& g, V3 p, int R);

// Выступ тела, которому нужна своя цепочка костей: палец, ухо, хвост, прядь, лишняя лапа
struct Chain { std::vector<V3> path; float thin = 0; Drive drive = DriveLoose; int bone = 0; int onto = -1; float side = 0, length = 0; std::string name; bool prop = false; };
struct BoneLine { int bone; V3 a, b; };
std::vector<Chain> findChains(const Vox& g, const std::vector<BoneLine>& bones, float minLen, int limit);
std::vector<Chain> findFingers(const Vox& g, V3 wrist, V3 dir, V3& palm, float& reach);
std::vector<V3> medial(const Vox& g, V3 a, V3 b);                       // путь внутри тела по его середине
// Собрать полный скелет: дробление основных костей + цепочки. want = 0: по длине и роли.
void assemble(Kind k, std::vector<Node>& nodes, std::vector<V3>& pos, const std::vector<std::vector<V3>>& curve, std::vector<Chain> chains, int want, std::vector<int>& order, const std::vector<int>& need, const std::vector<float>& cut);
bool worth(const Chain& c, float minLen);                               // длинное и гибкое (хвост, коса), а не нос, рог или бровь

// Кусок цепочки у точки p: до двух костей с весами
struct Piece { int bone[2]; float w[2]; };
Piece pieceAt(const std::vector<Node>& n, const std::vector<V3>& pos, const std::vector<int>& group, V3 p, float soft);
std::vector<std::vector<int>> groupsOf(const std::vector<Node>& n);
} // namespace aa
