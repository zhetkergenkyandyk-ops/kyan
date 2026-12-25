// Конвертер glTF → .dm для «Дрейфа»: запекает преобразования узлов, режет наборы на варианты,
// упрощает до бюджета треугольников и строит три уровня детализации.
//   cook_model <model.gltf> <out.dm> <имя> <бюджет> <split 0|1>
// В stdout — список материалов и их картинок (их раскладывает tools/cook_assets.py).
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
#include <meshoptimizer/meshoptimizer.h>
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

struct Part { int mat = 0; std::vector<Vertex> v; std::vector<uint32_t> i; };
struct Variant { std::map<int, Part> parts; };

static void weld(Part& p) {
  struct H { size_t operator()(const std::string& s) const { return std::hash<std::string>()(s); } };
  std::unordered_map<std::string, uint32_t, H> m; std::vector<Vertex> out; std::vector<uint32_t> remap(p.v.size());
  for (size_t k = 0; k < p.v.size(); k++) {
    std::string key((const char*)&p.v[k], sizeof(Vertex));
    auto it = m.find(key);
    if (it == m.end()) { it = m.emplace(key, (uint32_t)out.size()).first; out.push_back(p.v[k]); }
    remap[k] = it->second;
  }
  for (auto& x : p.i) x = remap[x];
  p.v.swap(out);
}

static uint32_t findRoot(std::vector<uint32_t>& u, uint32_t x) { while (u[x] != x) { u[x] = u[u[x]]; x = u[x]; } return x; }

// Листва: сетка из тысяч отдельных листьев не упрощается по рёбрам. Убираем часть листьев целиком,
// а оставшиеся немного увеличиваем, чтобы крона не редела на вид.
static bool gPlant = false;   // наземные растения: листья растут от основания, нормали смотрят вверх

static void thinFoliage(Part& p, size_t targetTris) {
  std::vector<uint32_t> u(p.v.size()); std::iota(u.begin(), u.end(), 0u);
  std::unordered_map<std::string, uint32_t> pos;
  for (uint32_t k = 0; k < p.v.size(); k++) { std::string key((const char*)&p.v[k].px, 12); auto it = pos.emplace(key, k); if (!it.second) u[findRoot(u, k)] = findRoot(u, it.first->second); }
  for (size_t t = 0; t + 2 < p.i.size(); t += 3) { uint32_t a = findRoot(u, p.i[t]); u[findRoot(u, p.i[t + 1])] = a; u[findRoot(u, p.i[t + 2])] = a; }
  std::map<uint32_t, std::vector<uint32_t>> comp;
  for (size_t t = 0; t + 2 < p.i.size(); t += 3) { auto& c = comp[findRoot(u, p.i[t])]; c.push_back(p.i[t]); c.push_back(p.i[t + 1]); c.push_back(p.i[t + 2]); }
  size_t tris = p.i.size() / 3; if (tris <= targetTris || comp.size() < 8) return;
  float keep = (float)targetTris / (float)tris, grow = std::min(1.7f, std::sqrt(1.f / keep));
  std::vector<uint32_t> out; float acc = 0; uint32_t seed = 12345;
  std::vector<const std::vector<uint32_t>*> list; for (auto& kv : comp) list.push_back(&kv.second);
  for (size_t k = list.size(); k > 1; k--) { seed = seed * 1664525u + 1013904223u; std::swap(list[k - 1], list[seed % k]); }
  std::vector<char> moved(p.v.size(), 0);
  for (auto* c : list) {
    acc += keep * (float)(c->size() / 3); if (acc < 1) continue;
    float cx = 0, cy = 0, cz = 0; for (uint32_t x : *c) { cx += p.v[x].px; cy += p.v[x].py; cz += p.v[x].pz; }
    float n = (float)c->size(); cx /= n; cy /= n; cz /= n;
    if (gPlant) for (uint32_t x : *c) cy = std::min(cy, p.v[x].py);   // травинка растёт из своего корня
    for (uint32_t x : *c) if (!moved[x]) { moved[x] = 1; Vertex& v = p.v[x]; v.px = cx + (v.px - cx) * grow; v.py = cy + (v.py - cy) * grow; v.pz = cz + (v.pz - cz) * grow; }
    out.insert(out.end(), c->begin(), c->end()); acc -= (float)(c->size() / 3);
  }
  if (!out.empty()) p.i.swap(out);
}

static std::vector<uint32_t> simplify(const Part& p, const std::vector<uint32_t>& src, size_t targetTris, bool allowSloppy) {
  if (src.size() / 3 <= targetTris) return src;
  std::vector<uint32_t> out(src.size()); float err = 0;
  size_t n = meshopt_simplify(out.data(), src.data(), src.size(), &p.v[0].px, p.v.size(), sizeof(Vertex), targetTris * 3, 0.03f, 0, &err);
  out.resize(n);
  if (allowSloppy && n > targetTris * 3 * 2) {
    std::vector<uint32_t> s(out.size());
    size_t m = meshopt_simplifySloppy(s.data(), out.data(), out.size(), &p.v[0].px, p.v.size(), sizeof(Vertex), targetTris * 3, 0.08f, &err);
    if (m > 0) { s.resize(m); return s; }
  }
  return out;
}

template <class T> static void put(FILE* f, const T& v) { fwrite(&v, sizeof(T), 1, f); }

int main(int argc, char** argv) {
  if (argc < 6) { fprintf(stderr, "cook_model <gltf> <out> <name> <budget> <split>\n"); return 2; }
  const char* in = argv[1]; const char* outPath = argv[2]; std::string name = argv[3];
  size_t budget = (size_t)atoi(argv[4]); bool split = atoi(argv[5]) != 0;
  gPlant = argc > 6 && atoi(argv[6]) != 0;
  cgltf_options opt{}; cgltf_data* d = nullptr;
  if (cgltf_parse_file(&opt, in, &d) != cgltf_result_success || cgltf_load_buffers(&opt, d, in) != cgltf_result_success || cgltf_validate(d) != cgltf_result_success) { fprintf(stderr, "плохой glTF: %s\n", in); return 1; }

  std::vector<Variant> vars; if (!split) vars.emplace_back();
  for (size_t ni = 0; ni < d->nodes_count; ni++) {
    cgltf_node& nd = d->nodes[ni]; if (!nd.mesh) continue;
    float M[16]; cgltf_node_transform_world(&nd, M);
    if (split) vars.emplace_back();
    Variant& var = vars.back();
    for (size_t pi = 0; pi < nd.mesh->primitives_count; pi++) {
      cgltf_primitive& pr = nd.mesh->primitives[pi]; if (pr.type != cgltf_primitive_type_triangles) continue;
      const cgltf_accessor *P = nullptr, *N = nullptr, *T = nullptr;
      for (size_t a = 0; a < pr.attributes_count; a++) {
        auto& at = pr.attributes[a];
        if (at.type == cgltf_attribute_type_position) P = at.data;
        else if (at.type == cgltf_attribute_type_normal) N = at.data;
        else if (at.type == cgltf_attribute_type_texcoord && at.index == 0) T = at.data;
      }
      if (!P) continue;
      int mat = pr.material ? (int)(pr.material - d->materials) : 0;
      Part& part = var.parts[mat]; part.mat = mat; uint32_t base = (uint32_t)part.v.size();
      for (size_t k = 0; k < P->count; k++) {
        float p[3] = {0, 0, 0}, n[3] = {0, 1, 0}, t[2] = {0, 0};
        cgltf_accessor_read_float(P, k, p, 3); if (N) cgltf_accessor_read_float(N, k, n, 3); if (T) cgltf_accessor_read_float(T, k, t, 2);
        Vertex v{}; v.w[0] = 255; v.col[0] = v.col[1] = v.col[2] = v.col[3] = 255;
        v.px = M[0] * p[0] + M[4] * p[1] + M[8] * p[2] + M[12]; v.py = M[1] * p[0] + M[5] * p[1] + M[9] * p[2] + M[13]; v.pz = M[2] * p[0] + M[6] * p[1] + M[10] * p[2] + M[14];
        float nx = M[0] * n[0] + M[4] * n[1] + M[8] * n[2], ny = M[1] * n[0] + M[5] * n[1] + M[9] * n[2], nz = M[2] * n[0] + M[6] * n[1] + M[10] * n[2];
        float l = std::sqrt(nx * nx + ny * ny + nz * nz); if (l < 1e-8f) { ny = 1; l = 1; }
        v.nx = nx / l; v.ny = ny / l; v.nz = nz / l; v.u = t[0]; v.v = t[1]; part.v.push_back(v);
      }
      size_t ic = pr.indices ? pr.indices->count : P->count;
      for (size_t k = 0; k < ic; k++) part.i.push_back(base + (uint32_t)(pr.indices ? cgltf_accessor_read_index(pr.indices, k) : k));
    }
    if (split && var.parts.empty()) vars.pop_back();
  }

  FILE* f = fopen(outPath, "wb"); if (!f) { fprintf(stderr, "не записать %s\n", outPath); return 1; }
  fwrite("DM01", 1, 4, f); put(f, (uint32_t)vars.size());
  size_t totalOut = 0;
  for (auto& var : vars) {
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f}; size_t tris = 0;
    for (auto& kv : var.parts) { tris += kv.second.i.size() / 3; for (auto& v : kv.second.v) { const float p[3] = {v.px, v.py, v.pz}; for (int a = 0; a < 3; a++) { lo[a] = std::min(lo[a], p[a]); hi[a] = std::max(hi[a], p[a]); } } }
    // начало координат — в центре основания
    float cx = (lo[0] + hi[0]) * .5f, cz = (lo[2] + hi[2]) * .5f, by = lo[1];
    for (auto& kv : var.parts) for (auto& v : kv.second.v) { v.px -= cx; v.py -= by; v.pz -= cz; }
    float box[6] = {lo[0] - cx, 0, lo[2] - cz, hi[0] - cx, hi[1] - by, hi[2] - cz}; fwrite(box, 4, 6, f);
    put(f, (uint32_t)var.parts.size());
    for (auto& kv : var.parts) {
      Part& p = kv.second; weld(p);
      const cgltf_material* m = d->materials_count ? &d->materials[p.mat] : nullptr;
      if (gPlant) for (auto& v : p.v) {   // свет на траве — как на луге, а не как на отдельных пластинках
        float h = std::clamp(v.py / std::max(hi[1] - by, .01f), 0.f, 1.f);
        float nx = v.nx * .35f, ny = v.ny * .35f + .75f, nz = v.nz * .35f, l = std::sqrt(nx * nx + ny * ny + nz * nz);
        v.nx = nx / l; v.ny = ny / l; v.nz = nz / l;
        v.col[0] = v.col[1] = v.col[2] = (uint8_t)(255 * (.55f + .45f * std::sqrt(h))); v.col[3] = (uint8_t)(255 * h * h);
      }
      bool mask = m && (m->alpha_mode == cgltf_alpha_mode_mask || (gPlant && m->alpha_mode != cgltf_alpha_mode_opaque) || gPlant), blend = m && m->alpha_mode == cgltf_alpha_mode_blend, dbl = m && m->double_sided;
      size_t share = std::max<size_t>(64, budget * (p.i.size() / 3) / std::max<size_t>(tris, 1));
      if (mask) thinFoliage(p, share);
      std::vector<uint32_t> l0 = simplify(p, p.i, share, !mask);
      std::vector<uint32_t> l1 = simplify(p, l0, std::max<size_t>(32, share / 4), !mask);
      std::vector<uint32_t> l2 = simplify(p, l1, std::max<size_t>(16, share / 16), !mask);
      if (mask) { Part q = p; q.i = l0; thinFoliage(q, std::max<size_t>(48, share / 3)); std::vector<Vertex> base = p.v; p.v.insert(p.v.end(), q.v.begin(), q.v.end());
        l1 = q.i; for (auto& x : l1) x += (uint32_t)base.size(); Part r = q; thinFoliage(r, std::max<size_t>(24, share / 9)); uint32_t off = (uint32_t)p.v.size(); p.v.insert(p.v.end(), r.v.begin(), r.v.end()); l2 = r.i; for (auto& x : l2) x += off; }
      // оставить только использованные вершины
      std::vector<uint32_t> remap(p.v.size(), ~0u); std::vector<Vertex> used;
      for (auto* l : {&l0, &l1, &l2}) for (auto& x : *l) { if (remap[x] == ~0u) { remap[x] = (uint32_t)used.size(); used.push_back(p.v[x]); } x = remap[x]; }
      std::string key = name + "_" + std::to_string(p.mat);
      char kb[48] = {0}; snprintf(kb, sizeof kb, "%s", key.c_str()); fwrite(kb, 1, 48, f);
      put(f, (uint32_t)((mask ? 1u : 0u) | (dbl || gPlant ? 2u : 0u) | (blend && !gPlant ? 4u : 0u) | (gPlant ? 8u : 0u)));
      put(f, (uint32_t)used.size()); fwrite(used.data(), sizeof(Vertex), used.size(), f);
      for (auto* l : {&l0, &l1, &l2}) { put(f, (uint32_t)l->size()); fwrite(l->data(), 4, l->size(), f); }
      totalOut += l0.size() / 3;
    }
  }
  fclose(f);
  for (size_t k = 0; k < d->materials_count; k++) {
    const cgltf_material& m = d->materials[k];
    auto uri = [](const cgltf_texture_view& tv) -> const char* { return tv.texture && tv.texture->image && tv.texture->image->uri ? tv.texture->image->uri : "-"; };
    printf("MAT\t%s_%zu\t%d\t%s\t%s\t%s\t%.4f\t%.4f\t%.4f\t%.4f\n", name.c_str(), k, gPlant || m.alpha_mode == cgltf_alpha_mode_mask ? 1 : 0,
           m.has_pbr_metallic_roughness ? uri(m.pbr_metallic_roughness.base_color_texture) : "-", uri(m.normal_texture),
           m.has_pbr_metallic_roughness ? uri(m.pbr_metallic_roughness.metallic_roughness_texture) : "-",
           m.has_pbr_metallic_roughness ? m.pbr_metallic_roughness.base_color_factor[0] : 1.f, m.has_pbr_metallic_roughness ? m.pbr_metallic_roughness.base_color_factor[1] : 1.f,
           m.has_pbr_metallic_roughness ? m.pbr_metallic_roughness.base_color_factor[2] : 1.f, m.has_pbr_metallic_roughness ? m.pbr_metallic_roughness.base_color_factor[3] : 1.f);
  }
  printf("TRIS\t%zu\t%zu\n", vars.size(), totalOut);
  cgltf_free(d); return 0;
}
