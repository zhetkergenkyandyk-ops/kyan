// Фотограмметрические деревья Poly Haven (0,5–2 млн треугольников) → лёгкие .dm для игры.
// Настоящие пучки листьев «фотографируются» в атлас (цвет + прозрачность), крона собирается из карточек
// с этими снимками, ствол и крупные ветви упрощаются. Три уровня детализации.
//   cook_tree <model.gltf> <out.dm> <имя> <атлас.png> <клетка кроны, м> <треугольников ствола>
// В stdout — материалы коры (как у cook_model); карточки кроны — материал «<имя>_cards».
#define CGLTF_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <cgltf.h>
#include <meshoptimizer/meshoptimizer.h>
#include <stb_image.h>
#include <stb_image_write.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <numeric>
#include <string>
#include <unordered_map>
#include <vector>

struct Vertex { float px, py, pz, nx, ny, nz, u, v; uint8_t j[4], w[4], col[4]; };
static_assert(sizeof(Vertex) == 44, "Vertex");
struct V3 { float x = 0, y = 0, z = 0; };
static V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static V3 norm(V3 a) { float l = std::sqrt(dot(a, a)); return l > 1e-9f ? a * (1 / l) : V3{0, 1, 0}; }
static V3 P(const Vertex& v) { return {v.px, v.py, v.pz}; }

struct Image { int w = 0, h = 0; std::vector<uint8_t> px; };
struct Mat { std::string name; bool leaf = false; Image img; };
struct Part { std::vector<Vertex> v; std::vector<uint32_t> i; };
struct Tri { uint32_t a, b, c; int mat; };

static uint32_t rnd(uint32_t& s) { s = s * 1664525u + 1013904223u; return s >> 8; }
static float frnd(uint32_t& s) { return (rnd(s) & 0xFFFF) / 65535.f; }

// главные оси облака точек (метод Якоби для симметричной матрицы 3×3)
static void axes(const std::vector<V3>& pts, V3 c, V3& major, V3& minor) {
  float m[3][3] = {};
  for (V3 p : pts) { V3 d = p - c; float q[3] = {d.x, d.y, d.z}; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) m[i][j] += q[i] * q[j]; }
  float e[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  for (int it = 0; it < 24; it++) {
    int p = 0, q = 1; if (std::fabs(m[0][2]) > std::fabs(m[p][q])) q = 2; if (std::fabs(m[1][2]) > std::fabs(m[p][q])) p = 1, q = 2;
    if (std::fabs(m[p][q]) < 1e-12f) break;
    float th = .5f * std::atan2(2 * m[p][q], m[q][q] - m[p][p]), cs = std::cos(th), sn = std::sin(th);
    for (int k = 0; k < 3; k++) { float a = m[k][p], b = m[k][q]; m[k][p] = cs * a - sn * b; m[k][q] = sn * a + cs * b; }
    for (int k = 0; k < 3; k++) { float a = m[p][k], b = m[q][k]; m[p][k] = cs * a - sn * b; m[q][k] = sn * a + cs * b; }
    for (int k = 0; k < 3; k++) { float a = e[k][p], b = e[k][q]; e[k][p] = cs * a - sn * b; e[k][q] = sn * a + cs * b; }
  }
  int hi = 0, lo = 0; for (int i = 1; i < 3; i++) { if (m[i][i] > m[hi][hi]) hi = i; if (m[i][i] < m[lo][lo]) lo = i; }
  major = {e[0][hi], e[1][hi], e[2][hi]}; minor = {e[0][lo], e[1][lo], e[2][lo]};
}

// снимок пучка: ортогональная проекция вдоль n, ближние листья закрывают дальние, в глубине темнее
static void render(std::vector<uint8_t>& atlas, int atlasW, int ox, int oy, int size, const std::vector<Vertex>& V, const std::vector<Tri>& tris,
                   const std::vector<uint32_t>& list, const std::vector<Mat>& mats, V3 c, V3 u, V3 v, V3 n, float half) {
  const int S = size * 2;
  std::vector<float> z((size_t)S * S, -1e30f); std::vector<uint8_t> col((size_t)S * S * 4, 0);
  for (uint32_t t : list) {
    const Tri& tr = tris[t]; const Vertex* q[3] = {&V[tr.a], &V[tr.b], &V[tr.c]};
    float x[3], y[3], d[3];
    for (int k = 0; k < 3; k++) { V3 r = P(*q[k]) - c; x[k] = (dot(r, u) / half * .5f + .5f) * S; y[k] = (.5f - dot(r, v) / half * .5f) * S; d[k] = dot(r, n); }
    float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]); if (std::fabs(area) < 1e-6f) continue;
    int x0 = std::max(0, (int)std::floor(std::min({x[0], x[1], x[2]}))), x1 = std::min(S - 1, (int)std::ceil(std::max({x[0], x[1], x[2]})));
    int y0 = std::max(0, (int)std::floor(std::min({y[0], y[1], y[2]}))), y1 = std::min(S - 1, (int)std::ceil(std::max({y[0], y[1], y[2]})));
    const Image& im = mats[tr.mat].img;
    V3 fn = norm(cross(P(*q[1]) - P(*q[0]), P(*q[2]) - P(*q[0])));
    float facing = .82f + .18f * std::fabs(dot(fn, n));
    for (int py = y0; py <= y1; py++) for (int px = x0; px <= x1; px++) {
      float fx = px + .5f, fy = py + .5f;
      float w0 = ((x[1] - fx) * (y[2] - fy) - (x[2] - fx) * (y[1] - fy)) / area, w1 = ((x[2] - fx) * (y[0] - fy) - (x[0] - fx) * (y[2] - fy)) / area, w2 = 1 - w0 - w1;
      if (w0 < -.02f || w1 < -.02f || w2 < -.02f) continue;
      float dd = w0 * d[0] + w1 * d[1] + w2 * d[2]; size_t o = (size_t)py * S + px; if (dd <= z[o]) continue;
      z[o] = dd;
      float tu = w0 * q[0]->u + w1 * q[1]->u + w2 * q[2]->u, tv = w0 * q[0]->v + w1 * q[1]->v + w2 * q[2]->v;
      int ix = (int)((tu - std::floor(tu)) * im.w) % std::max(im.w, 1), iy = (int)((tv - std::floor(tv)) * im.h) % std::max(im.h, 1);
      const uint8_t* s = im.w ? &im.px[((size_t)iy * im.w + ix) * 4] : nullptr;
      float shade = facing * (.66f + .34f * std::clamp(dd / half + .6f, 0.f, 1.f));
      for (int k = 0; k < 3; k++) col[o * 4 + k] = (uint8_t)std::min(255.f, (s ? s[k] : 128) * shade);
      col[o * 4 + 3] = 255;
    }
  }
  // уменьшение вдвое и растекание цвета в прозрачные пиксели (чтобы на мипах не было тёмной каймы)
  std::vector<uint8_t> out((size_t)size * size * 4, 0); std::vector<char> has((size_t)size * size, 0);
  for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
    int sum[3] = {0, 0, 0}, n4 = 0;
    for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) { size_t o = ((size_t)(y * 2 + j) * S + x * 2 + i) * 4; if (col[o + 3]) { for (int k = 0; k < 3; k++) sum[k] += col[o + k]; n4++; } }
    size_t o = (size_t)y * size + x;
    if (n4) { for (int k = 0; k < 3; k++) out[o * 4 + k] = (uint8_t)(sum[k] / n4); out[o * 4 + 3] = (uint8_t)(n4 * 255 / 4); has[o] = 1; }
  }
  for (int pass = 0; pass < 24; pass++) {
    std::vector<char> next = has;
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
      size_t o = (size_t)y * size + x; if (has[o]) continue;
      int sum[3] = {0, 0, 0}, c4 = 0;
      const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
      for (int k = 0; k < 4; k++) { int xx = x + dx[k], yy = y + dy[k]; if (xx < 0 || yy < 0 || xx >= size || yy >= size) continue; size_t q = (size_t)yy * size + xx; if (has[q]) { for (int a = 0; a < 3; a++) sum[a] += out[q * 4 + a]; c4++; } }
      if (c4) { for (int a = 0; a < 3; a++) out[o * 4 + a] = (uint8_t)(sum[a] / c4); next[o] = 1; }
    }
    has.swap(next);
  }
  for (int y = 0; y < size; y++) std::memcpy(&atlas[(((size_t)oy + y) * atlasW + ox) * 4], &out[(size_t)y * size * 4], (size_t)size * 4);
}

// кора: выбрасываем мелкие веточки целиком (их закроют карточки), остальное упрощаем
static std::vector<uint32_t> simplifyBark(const Part& p, size_t target, float minSize) {
  std::vector<uint32_t> uf(p.v.size()); std::iota(uf.begin(), uf.end(), 0u);
  auto root = [&](uint32_t x) { while (uf[x] != x) { uf[x] = uf[uf[x]]; x = uf[x]; } return x; };
  std::unordered_map<std::string, uint32_t> pos;
  for (uint32_t k = 0; k < p.v.size(); k++) { std::string key((const char*)&p.v[k].px, 12); auto it = pos.emplace(key, k); if (!it.second) uf[root(k)] = root(it.first->second); }
  for (size_t t = 0; t + 2 < p.i.size(); t += 3) { uint32_t a = root(p.i[t]); uf[root(p.i[t + 1])] = a; uf[root(p.i[t + 2])] = a; }
  std::unordered_map<uint32_t, std::pair<V3, V3>> box;
  for (uint32_t x : p.i) { auto it = box.emplace(root(x), std::make_pair(P(p.v[x]), P(p.v[x]))); V3 q = P(p.v[x]); auto& b = it.first->second;
    b.first = {std::min(b.first.x, q.x), std::min(b.first.y, q.y), std::min(b.first.z, q.z)}; b.second = {std::max(b.second.x, q.x), std::max(b.second.y, q.y), std::max(b.second.z, q.z)}; }
  std::vector<uint32_t> big;
  for (size_t t = 0; t + 2 < p.i.size(); t += 3) { auto& b = box[root(p.i[t])]; V3 d = b.second - b.first; if (std::sqrt(dot(d, d)) >= minSize) big.insert(big.end(), {p.i[t], p.i[t + 1], p.i[t + 2]}); }
  if (big.empty()) big = p.i;
  if (big.size() / 3 <= target) return big;
  std::vector<uint32_t> out(big.size()); float err = 0;
  size_t n = meshopt_simplify(out.data(), big.data(), big.size(), &p.v[0].px, p.v.size(), sizeof(Vertex), target * 3, .05f, 0, &err); out.resize(n);
  if (n > target * 4) { std::vector<uint32_t> s(n); size_t m = meshopt_simplifySloppy(s.data(), out.data(), n, &p.v[0].px, p.v.size(), sizeof(Vertex), target * 3, .06f, &err); if (m) { s.resize(m); return s; } }
  return out;
}

template <class T> static void put(FILE* f, const T& v) { fwrite(&v, sizeof(T), 1, f); }

int main(int argc, char** argv) {
  if (argc < 7) { fprintf(stderr, "cook_tree <gltf> <out.dm> <name> <atlas.png> <cell> <barkTris>\n"); return 2; }
  const char* in = argv[1]; std::string name = argv[3]; float cell = (float)atof(argv[5]); size_t barkBudget = (size_t)atoi(argv[6]);
  std::string dir = in; dir = dir.substr(0, dir.find_last_of('/') + 1);
  cgltf_options opt{}; cgltf_data* d = nullptr;
  if (cgltf_parse_file(&opt, in, &d) != cgltf_result_success || cgltf_load_buffers(&opt, d, in) != cgltf_result_success) { fprintf(stderr, "плохой glTF: %s\n", in); return 1; }

  std::vector<Mat> mats(d->materials_count);
  for (size_t k = 0; k < d->materials_count; k++) {
    const cgltf_material& m = d->materials[k]; Mat& mt = mats[k]; mt.name = m.name ? m.name : "";
    mt.leaf = mt.name.find("leaves") != std::string::npos || mt.name.find("twig") != std::string::npos;
    const cgltf_texture_view& tv = m.pbr_metallic_roughness.base_color_texture;
    if (tv.texture && tv.texture->image && tv.texture->image->uri) {
      int w, h, c; uint8_t* px = stbi_load((dir + tv.texture->image->uri).c_str(), &w, &h, &c, 4);
      if (px) { mt.img = {w, h, std::vector<uint8_t>(px, px + (size_t)w * h * 4)}; stbi_image_free(px); }
    }
  }

  // сборка геометрии по узлам: каждый узел — отдельный вариант дерева
  struct Tree { std::vector<Vertex> V; std::vector<Tri> T; };
  std::vector<Tree> trees;
  for (size_t ni = 0; ni < d->nodes_count; ni++) {
    cgltf_node& nd = d->nodes[ni]; if (!nd.mesh) continue;
    float M[16]; cgltf_node_transform_world(&nd, M); trees.emplace_back(); Tree& tr = trees.back();
    for (size_t pi = 0; pi < nd.mesh->primitives_count; pi++) {
      cgltf_primitive& pr = nd.mesh->primitives[pi]; if (pr.type != cgltf_primitive_type_triangles || !pr.indices) continue;
      const cgltf_accessor *AP = nullptr, *AN = nullptr, *AT = nullptr;
      for (size_t a = 0; a < pr.attributes_count; a++) { auto& at = pr.attributes[a];
        if (at.type == cgltf_attribute_type_position) AP = at.data; else if (at.type == cgltf_attribute_type_normal) AN = at.data; else if (at.type == cgltf_attribute_type_texcoord && at.index == 0) AT = at.data; }
      if (!AP) continue;
      int mat = pr.material ? (int)(pr.material - d->materials) : 0; uint32_t base = (uint32_t)tr.V.size();
      for (size_t k = 0; k < AP->count; k++) {
        float p[3] = {0, 0, 0}, n[3] = {0, 1, 0}, t[2] = {0, 0};
        cgltf_accessor_read_float(AP, k, p, 3); if (AN) cgltf_accessor_read_float(AN, k, n, 3); if (AT) cgltf_accessor_read_float(AT, k, t, 2);
        Vertex v{}; v.w[0] = 255; v.col[0] = v.col[1] = v.col[2] = v.col[3] = 255;
        v.px = M[0] * p[0] + M[4] * p[1] + M[8] * p[2] + M[12]; v.py = M[1] * p[0] + M[5] * p[1] + M[9] * p[2] + M[13]; v.pz = M[2] * p[0] + M[6] * p[1] + M[10] * p[2] + M[14];
        V3 nn = norm({M[0] * n[0] + M[4] * n[1] + M[8] * n[2], M[1] * n[0] + M[5] * n[1] + M[9] * n[2], M[2] * n[0] + M[6] * n[1] + M[10] * n[2]});
        v.nx = nn.x; v.ny = nn.y; v.nz = nn.z; v.u = t[0]; v.v = t[1]; tr.V.push_back(v);
      }
      for (size_t k = 0; k + 2 < pr.indices->count; k += 3) tr.T.push_back({base + (uint32_t)cgltf_accessor_read_index(pr.indices, k), base + (uint32_t)cgltf_accessor_read_index(pr.indices, k + 1), base + (uint32_t)cgltf_accessor_read_index(pr.indices, k + 2), mat});
    }
  }
  if (trees.empty()) return 1;

  // пучки: клетки пространства, в которых есть листья
  struct Cluster { V3 c, u, v, n; std::vector<uint32_t> near; int leaves = 0; };
  std::vector<std::vector<Cluster>> clusters(trees.size()); std::vector<V3> crownC(trees.size()), crownH(trees.size()); std::vector<float> lo0(trees.size() * 3), height(trees.size());
  for (size_t ti = 0; ti < trees.size(); ti++) {
    Tree& tr = trees[ti];
    // начало координат — у основания ствола
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}, tx = 0, tz = 0; int tn = 0;
    for (auto& v : tr.V) { const float p[3] = {v.px, v.py, v.pz}; for (int a = 0; a < 3; a++) { lo[a] = std::min(lo[a], p[a]); hi[a] = std::max(hi[a], p[a]); } }
    for (auto& t : tr.T) if (!mats[t.mat].leaf) { const Vertex& v = tr.V[t.a]; if (v.py < lo[1] + .25f) { tx += v.px; tz += v.pz; tn++; } }
    float cx = tn ? tx / tn : (lo[0] + hi[0]) * .5f, cz = tn ? tz / tn : (lo[2] + hi[2]) * .5f;
    for (auto& v : tr.V) { v.px -= cx; v.py -= lo[1]; v.pz -= cz; }
    height[ti] = hi[1] - lo[1];
    std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
    auto key = [&](int x, int y, int z) { return (uint64_t)(x + 2048) << 40 | (uint64_t)(y + 2048) << 20 | (uint64_t)(z + 2048); };
    std::vector<V3> cen(tr.T.size()); V3 llo{1e30f, 1e30f, 1e30f}, lhi{-1e30f, -1e30f, -1e30f};
    for (uint32_t t = 0; t < tr.T.size(); t++) {
      V3 c = (P(tr.V[tr.T[t].a]) + P(tr.V[tr.T[t].b]) + P(tr.V[tr.T[t].c])) * (1.f / 3); cen[t] = c;
      grid[key((int)std::floor(c.x / cell), (int)std::floor(c.y / cell), (int)std::floor(c.z / cell))].push_back(t);
      if (mats[tr.T[t].mat].leaf) { llo = {std::min(llo.x, c.x), std::min(llo.y, c.y), std::min(llo.z, c.z)}; lhi = {std::max(lhi.x, c.x), std::max(lhi.y, c.y), std::max(lhi.z, c.z)}; }
    }
    crownC[ti] = (llo + lhi) * .5f; crownH[ti] = (lhi - llo) * .5f;
    std::vector<uint64_t> keys; for (auto& kv : grid) keys.push_back(kv.first); std::sort(keys.begin(), keys.end());
    std::vector<int> counts;
    for (uint64_t k : keys) {
      Cluster cl; V3 sum; std::vector<V3> pts;
      for (uint32_t t : grid[k]) if (mats[tr.T[t].mat].leaf) { sum = sum + cen[t]; pts.push_back(cen[t]); cl.leaves++; }
      if (cl.leaves < 4) continue;
      cl.c = sum * (1.f / cl.leaves);
      V3 major, minor; axes(pts, cl.c, major, minor);
      V3 out = cl.c - crownC[ti]; if (dot(minor, out + V3{0, .3f, 0}) < 0) minor = minor * -1;
      cl.n = norm(minor); cl.u = norm(major - cl.n * dot(major, cl.n)); cl.v = cross(cl.n, cl.u);
      int gx = (int)std::floor(cl.c.x / cell), gy = (int)std::floor(cl.c.y / cell), gz = (int)std::floor(cl.c.z / cell);
      for (int x = gx - 1; x <= gx + 1; x++) for (int y = gy - 1; y <= gy + 1; y++) for (int z = gz - 1; z <= gz + 1; z++) {
        auto it = grid.find(key(x, y, z)); if (it == grid.end()) continue;
        for (uint32_t t : it->second) { V3 r = cen[t] - cl.c; if (dot(r, r) < cell * cell * .62f) cl.near.push_back(t); }
      }
      counts.push_back(cl.leaves); clusters[ti].push_back(std::move(cl));
    }
    std::sort(counts.begin(), counts.end());
  }

  // атлас из 16 снимков самых «представительных» пучков первого дерева
  const int TILE = 384, GRID = 4, AW = TILE * GRID;
  std::vector<uint8_t> atlas((size_t)AW * AW * 4, 0);
  std::vector<const Cluster*> order; for (auto& c : clusters[0]) order.push_back(&c);
  if (order.empty()) { fprintf(stderr, "нет листьев\n"); return 1; }
  std::sort(order.begin(), order.end(), [](const Cluster* a, const Cluster* b) { return a->leaves > b->leaves; });
  int median = order[order.size() / 2]->leaves;
  for (int k = 0; k < GRID * GRID; k++) {
    const Cluster& cl = *order[(size_t)(order.size() * (.03f + .5f * k / (GRID * GRID)))];
    render(atlas, AW, (k % GRID) * TILE, (k / GRID) * TILE, TILE, trees[0].V, trees[0].T, cl.near, mats, cl.c, cl.u, cl.v, cl.n, cell * .78f);
  }
  stbi_write_png(argv[4], AW, AW, 4, atlas.data(), AW * 4);

  FILE* f = fopen(argv[2], "wb"); if (!f) return 1;
  fwrite("DM01", 1, 4, f); put(f, (uint32_t)trees.size());
  size_t total0 = 0;
  for (size_t ti = 0; ti < trees.size(); ti++) {
    Tree& tr = trees[ti]; float H = std::max(height[ti], .1f);
    auto windW = [&](float y) { float t = std::clamp(y / H, 0.f, 1.f); return (uint8_t)(255 * t * t); };
    // ---- кора по материалам ----
    std::map<int, Part> bark;
    { std::map<int, std::unordered_map<uint32_t, uint32_t>> remap;
      for (auto& t : tr.T) { if (mats[t.mat].leaf) continue; Part& p = bark[t.mat]; auto& rm = remap[t.mat];
        for (uint32_t x : {t.a, t.b, t.c}) { auto it = rm.emplace(x, (uint32_t)p.v.size()); if (it.second) { Vertex v = tr.V[x]; v.col[3] = windW(v.py) / 2; p.v.push_back(v); } p.i.push_back(it.first->second); } } }
    size_t barkTris = 0; for (auto& kv : bark) barkTris += kv.second.i.size() / 3;
    // ---- карточки кроны ----
    Part cards; std::vector<uint32_t> lod[3]; uint32_t seed = 977 + (uint32_t)ti;
    auto card = [&](std::vector<uint32_t>& out, const Cluster& cl, V3 u, V3 v, float half, int tile) {
      V3 rel = cl.c - crownC[ti];
      V3 shell{rel.x / std::max(crownH[ti].x * crownH[ti].x, .01f), rel.y / std::max(crownH[ti].y * crownH[ti].y, .01f), rel.z / std::max(crownH[ti].z * crownH[ti].z, .01f)};
      V3 n = norm(norm(shell) * .75f + cl.n * .25f + V3{0, .28f, 0});
      float q = std::sqrt((rel.x / crownH[ti].x) * (rel.x / crownH[ti].x) + (rel.y / crownH[ti].y) * (rel.y / crownH[ti].y) + (rel.z / crownH[ti].z) * (rel.z / crownH[ti].z));
      float ao = .5f + .5f * std::clamp((q - .25f) / .7f, 0.f, 1.f);
      ao *= .82f + .18f * std::clamp(rel.y / std::max(crownH[ti].y, .1f) * .5f + .5f, 0.f, 1.f);
      uint32_t base = (uint32_t)cards.v.size(); const int N = 2;
      V3 w = norm(cross(u, v));
      for (int j = 0; j <= N; j++) for (int i = 0; i <= N; i++) {
        float a = (float)i / N * 2 - 1, b = (float)j / N * 2 - 1;
        // лёгкий купол: карточка не выглядит плоской
        V3 p = cl.c + u * (a * half) + v * (-b * half) + w * ((1 - .5f * (a * a + b * b)) * half * .28f);
        V3 nn = norm(n + u * (a * .35f) + v * (-b * .35f));
        Vertex vt{}; vt.w[0] = 255; vt.px = p.x; vt.py = p.y; vt.pz = p.z; vt.nx = nn.x; vt.ny = nn.y; vt.nz = nn.z;
        vt.u = (tile % GRID + .004f + .992f * i / N) / GRID; vt.v = (tile / GRID + .004f + .992f * j / N) / GRID;
        vt.col[0] = vt.col[1] = vt.col[2] = (uint8_t)(ao * 255); vt.col[3] = windW(p.y);
        cards.v.push_back(vt);
      }
      for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) { uint32_t a = base + j * (N + 1) + i, b = a + 1, c = a + N + 1, e = c + 1; out.insert(out.end(), {a, c, b, b, c, e}); }
    };
    for (const Cluster& cl : clusters[ti]) {
      float size = std::clamp(std::sqrt((float)cl.leaves / std::max(median, 1)), .55f, 1.12f);
      float half = cell * .78f * size;
      float roll = (frnd(seed) - .5f) * .8f, cs = std::cos(roll), sn = std::sin(roll);
      V3 u = cl.u * cs + cl.v * sn, v = cl.v * cs - cl.u * sn;
      int tile = rnd(seed) % 16;
      card(lod[0], cl, u, v, half, tile);
      if (frnd(seed) < .6f) card(lod[0], cl, u, norm(cl.n + v * ((frnd(seed) - .5f) * .6f)), half * .78f, rnd(seed) % 16);
      if (frnd(seed) < .34f) card(lod[1], cl, u, v, half * 1.6f, tile);
      if (frnd(seed) < .09f) { card(lod[2], cl, u, v, half * 2.7f, tile); card(lod[2], cl, u, cl.n, half * 2.1f, rnd(seed) % 16); }
    }
    if (lod[1].empty()) lod[1] = lod[0];
    if (lod[2].empty()) lod[2] = lod[1];

    float blo[3] = {1e30f, 0, 1e30f}, bhi[3] = {-1e30f, 0, -1e30f};
    for (auto& v : cards.v) { blo[0] = std::min(blo[0], v.px); bhi[0] = std::max(bhi[0], v.px); bhi[1] = std::max(bhi[1], v.py); blo[2] = std::min(blo[2], v.pz); bhi[2] = std::max(bhi[2], v.pz); }
    float box[6] = {blo[0], 0, blo[2], bhi[0], bhi[1], bhi[2]}; fwrite(box, 4, 6, f);
    put(f, (uint32_t)bark.size() + 1);
    auto writePart = [&](const std::string& key, uint32_t flags, std::vector<Vertex>& verts, std::vector<uint32_t> l[3]) {
      std::vector<uint32_t> remap(verts.size(), ~0u); std::vector<Vertex> used;
      for (int k = 0; k < 3; k++) for (auto& x : l[k]) { if (remap[x] == ~0u) { remap[x] = (uint32_t)used.size(); used.push_back(verts[x]); } x = remap[x]; }
      char kb[48] = {0}; snprintf(kb, sizeof kb, "%s", key.c_str()); fwrite(kb, 1, 48, f);
      put(f, flags); put(f, (uint32_t)used.size()); fwrite(used.data(), sizeof(Vertex), used.size(), f);
      for (int k = 0; k < 3; k++) { put(f, (uint32_t)l[k].size()); fwrite(l[k].data(), 4, l[k].size(), f); }
    };
    for (auto& kv : bark) {
      Part& p = kv.second; size_t share = std::max<size_t>(96, barkBudget * (p.i.size() / 3) / std::max<size_t>(barkTris, 1));
      std::vector<uint32_t> l[3];
      l[0] = simplifyBark(p, share, H * .03f); l[1] = simplifyBark(p, share / 4, H * .09f); l[2] = simplifyBark(p, share / 14, H * .2f);
      total0 += l[0].size() / 3;
      writePart(name + "_" + std::to_string(kv.first), 8, p.v, l);
    }
    total0 += lod[0].size() / 3;
    writePart(name + "_cards", 1 | 2 | 8, cards.v, lod);
  }
  fclose(f);
  for (size_t k = 0; k < d->materials_count; k++) {
    if (mats[k].leaf) continue;
    const cgltf_material& m = d->materials[k];
    auto uri = [](const cgltf_texture_view& tv) -> const char* { return tv.texture && tv.texture->image && tv.texture->image->uri ? tv.texture->image->uri : "-"; };
    printf("MAT\t%s_%zu\t0\t%s\t%s\t%s\t1\t1\t1\t1\n", name.c_str(), k, uri(m.pbr_metallic_roughness.base_color_texture), uri(m.normal_texture), uri(m.pbr_metallic_roughness.metallic_roughness_texture));
  }
  printf("TRIS\t%zu\t%zu\n", trees.size(), total0);
  cgltf_free(d); return 0;
}
