#include "model.h"
#include "mesh.h"
#include "../core/util.h"
#include "vzm.h"
#include "nsub.h"
#include "import.h"
#include <cgltf.h>
#include <thread>
#include "../core/jobs.h"
#include <map>
#include <cstring>
#include <atomic>
#include <functional>
#include <cctype>
#include <tuple>

static GLuint s_white = 0, s_flat = 0, s_mr = 0, s_black = 0;
static GLuint mk1(uint8_t r, uint8_t g, uint8_t b, uint8_t a, bool srgb) { uint8_t px[4] = {r, g, b, a}; return texFromRGBA(px, 1, 1, srgb, false); }
GLuint whiteTex() { if (!s_white) s_white = mk1(255, 255, 255, 255, true); return s_white; }
GLuint flatNormalTex() { if (!s_flat) s_flat = mk1(128, 128, 255, 255, false); return s_flat; }
GLuint defaultMRTex() { if (!s_mr) s_mr = mk1(255, 255, 255, 255, false); return s_mr; }
GLuint blackTex() { if (!s_black) s_black = mk1(0, 0, 0, 255, true); return s_black; }

void Model::computeGlobals(const std::vector<vec3>& T, const std::vector<quat>& R, const std::vector<vec3>& S, std::vector<mat4>& out) const {
  out.resize(nodes.size());
  for (int i : order) {
    const MNode& n = nodes[i];
    mat4 L = n.hasMatrix ? n.matrix : TRS(T[i], R[i], S[i]);
    out[i] = n.parent >= 0 ? out[n.parent] * L : L;
  }
}

void sampleChannel(const Channel& c, float t, float* out) {
  int n = c.path == 1 ? 4 : 3; size_t last = c.t.size() - 1; bool cub = c.interp == 2;
  if (t <= c.t[0] || last == 0) { size_t o = cub ? n : 0; for (int k = 0; k < n; k++) out[k] = c.v[o + k]; return; }
  if (t >= c.t[last]) { size_t o = cub ? last * n * 3 + n : last * n; for (int k = 0; k < n; k++) out[k] = c.v[o + k]; return; }
  size_t lo = 0, hi = last; while (hi - lo > 1) { size_t m = (lo + hi) >> 1; if (c.t[m] <= t) lo = m; else hi = m; }
  float dt = c.t[hi] - c.t[lo], u = dt > 0 ? (t - c.t[lo]) / dt : 0;
  if (c.interp == 1) { for (int k = 0; k < n; k++) out[k] = c.v[lo * n + k]; return; }
  if (cub) {
    float u2 = u * u, u3 = u2 * u; size_t a = lo * n * 3, b = hi * n * 3;
    for (int k = 0; k < n; k++) { float p0 = c.v[a + n + k], m0 = c.v[a + 2 * n + k] * dt, p1 = c.v[b + n + k], m1 = c.v[b + k] * dt; out[k] = (2 * u3 - 3 * u2 + 1) * p0 + (u3 - 2 * u2 + u) * m0 + (-2 * u3 + 3 * u2) * p1 + (u3 - u2) * m1; }
    if (n == 4) { quat q = qnorm({out[0], out[1], out[2], out[3]}); out[0] = q.x; out[1] = q.y; out[2] = q.z; out[3] = q.w; }
    return;
  }
  if (n == 4) { quat q = slerp({c.v[lo * 4], c.v[lo * 4 + 1], c.v[lo * 4 + 2], c.v[lo * 4 + 3]}, {c.v[hi * 4], c.v[hi * 4 + 1], c.v[hi * 4 + 2], c.v[hi * 4 + 3]}, u); out[0] = q.x; out[1] = q.y; out[2] = q.z; out[3] = q.w; return; }
  for (int k = 0; k < n; k++) out[k] = c.v[lo * n + k] + (c.v[hi * n + k] - c.v[lo * n + k]) * u;
}

static std::map<std::string, std::weak_ptr<Model>> s_cache;
// общий кэш текстур по содержимому: одинаковые картинки в разных моделях (ткани, кожа, металл) грузятся один раз
static std::map<uint64_t, GLuint> s_texCache;
static uint64_t fnv64(const uint8_t* p, size_t n, uint64_t h = 1469598103934665603ull) {
  for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 1099511628211ull; }
  return h;
}

bool isModelFile(const std::string& path) { std::string e = fs::ext(path); return e == ".glb" || e == ".gltf" || e == ".vzm" || e == ".nsub" || imp::isForeign(path); }
const char* modelFilePatterns() { static const std::string p = "*.glb *.gltf *.vzm *.nsub " + imp::patterns(); return p.c_str(); }

// данные аксессора целиком внутри буфера: cgltf_accessor_read_* границ не проверяет, битый файл читал бы чужую память
bool gltfAccessorOK(const cgltf_accessor* a) {
  if (!a) return false;
  if (a->count == 0) return true;
  if (a->buffer_view) {
    const cgltf_buffer_view* v = a->buffer_view;
    if (!v->data && (!v->buffer || !v->buffer->data || v->offset > v->buffer->size || v->size > v->buffer->size - v->offset)) return false;
    cgltf_size es = cgltf_calc_size(a->type, a->component_type), st = a->stride ? a->stride : es;
    if (!es || a->offset > v->size || es > v->size - a->offset) return false;
    if ((a->count - 1) > (v->size - a->offset - es) / st) return false;
  }
  if (a->is_sparse) {
    const cgltf_accessor_sparse& sp = a->sparse; cgltf_size is = cgltf_component_size(sp.indices_component_type), vs = cgltf_calc_size(a->type, a->component_type);
    if (!sp.indices_buffer_view || !sp.values_buffer_view || !is || !sp.indices_buffer_view->buffer || !sp.values_buffer_view->buffer) return false;
    for (auto [bv, off, es] : {std::make_tuple(sp.indices_buffer_view, sp.indices_byte_offset, is), std::make_tuple(sp.values_buffer_view, sp.values_byte_offset, vs)}) {
      if (!bv->buffer->data || bv->offset > bv->buffer->size || bv->size > bv->buffer->size - bv->offset || off > bv->size || sp.count > (bv->size - off) / es) return false;
    }
  }
  return true;
}
// картинка текстуры: основная или из EXT_texture_webp
static cgltf_image* texImage(const cgltf_texture* t) { return t ? (t->image ? t->image : t->webp_image) : nullptr; }

static cgltf_result qRead(const cgltf_memory_options*, const cgltf_file_options*, const char* path, cgltf_size* size, void** data) {
  std::vector<uint8_t> b; if (!fs::readBytes(path, b)) return cgltf_result_file_not_found;
  void* p = malloc(b.size() ? b.size() : 1); if (!b.empty()) memcpy(p, b.data(), b.size()); *size = b.size(); *data = p; return cgltf_result_success;
}
static void qRelease(const cgltf_memory_options*, const cgltf_file_options*, void* data, cgltf_size) { free(data); }
std::shared_ptr<Model> loadModel(const std::string& path, bool keepCPU, bool keepVerts) {
  auto it = s_cache.find(path); if (!keepVerts && it != s_cache.end()) if (auto sp = it->second.lock()) return sp;
  std::vector<uint8_t> bytes; if (!fs::readBytes(path, bytes)) { logf("нет модели %s", path.c_str()); return nullptr; }
  {   // .vzm → GLB в памяти (картинки остаются в своих форматах — их раскодирует decodeImage ниже, параллельно)
    bool glbOrGltf = bytes.size() >= 4 && !std::memcmp(bytes.data(), "glTF", 4);
    for (size_t i = 0; !glbOrGltf && i < bytes.size() && i < 64; i++) { if (bytes[i] == '{') glbOrGltf = true; else if (!isspace(bytes[i]) && bytes[i] != 0xEF && bytes[i] != 0xBB && bytes[i] != 0xBF) break; }
    if (!glbOrGltf && imp::isForeign(path)) {   // FBX, OBJ, DAE, 3DS, BLEND, STL, … → GLB в памяти (Assimp)
      double t0 = nowSec(); std::vector<uint8_t> glb; std::string err, info;
      if (!imp::toGlb(path, bytes, glb, err, &info)) { logf("модель %s не читается: %s", path.c_str(), err.c_str()); return nullptr; }
      logf("импорт %s: %s, %.0f мс", path.c_str(), info.c_str(), (nowSec() - t0) * 1000);
      bytes.swap(glb);
    } else if (fs::ext(path) == ".nsub" || (!glbOrGltf && bytes.size() >= 4 && !std::memcmp(bytes.data(), "NSUB", 4))) {   // база + уровни уточнения → сетка
      double t0 = nowSec(); std::vector<uint8_t> glb; std::string err, info;
      if (!nsub::toGlb(bytes.data(), bytes.size(), glb, err, -1, &info)) { logf("NSUB: %s — %s", path.c_str(), err.c_str()); return nullptr; }
      logf("NSUB: %s — %s, %.0f мс", path.c_str(), info.c_str(), (nowSec() - t0) * 1000);
      bytes.swap(glb);
    } else if (fs::ext(path) == ".vzm" || (!glbOrGltf && vzm::isVzm(bytes.data(), bytes.size()))) {
      double t0 = nowSec(); std::vector<uint8_t> glb; std::string err;
      if (!vzm::toGlb(bytes.data(), bytes.size(), glb, err, false)) { logf("VZM: %s — %s", path.c_str(), err.c_str()); return nullptr; }
      logf("VZM: %s распакован за %.0f мс (%zu → %zu байт)", path.c_str(), (nowSec() - t0) * 1000, bytes.size(), glb.size());
      bytes.swap(glb);
    }
  }
  cgltf_options opt{}; opt.file.read = qRead; opt.file.release = qRelease; cgltf_data* d = nullptr;
  if (cgltf_parse(&opt, bytes.data(), bytes.size(), &d) != cgltf_result_success) { logf("glTF: ошибка %s", path.c_str()); return nullptr; }
  if (cgltf_load_buffers(&opt, d, path.c_str()) != cgltf_result_success) { logf("glTF: буферы %s", path.c_str()); cgltf_free(d); return nullptr; }
  auto M = std::make_shared<Model>(); M->name = path; M->keepCPU = keepCPU;

  // ---- картинки: какие цветовые, какие данные; декод параллельно ----
  size_t nimg = d->images_count; std::vector<int> srgb(nimg, -1);
  auto mark = [&](cgltf_texture* t, int s) { if (cgltf_image* im = texImage(t)) { size_t i = im - d->images; if (srgb[i] < 0) srgb[i] = s; } };
  for (size_t i = 0; i < d->materials_count; i++) {
    cgltf_material& m = d->materials[i];
    mark(m.pbr_metallic_roughness.base_color_texture.texture, 1); mark(m.emissive_texture.texture, 1);
    mark(m.normal_texture.texture, 0); mark(m.pbr_metallic_roughness.metallic_roughness_texture.texture, 0); mark(m.occlusion_texture.texture, 0);
  }
  struct Dec { uint8_t* px = nullptr; int w = 0, h = 0; };
  std::vector<Dec> dec(nimg); std::vector<GLuint> gltex(nimg, 0); std::vector<uint64_t> key(nimg, 0);
  // внешние картинки (общие текстуры тканей): путь относительно папки модели
  std::vector<std::vector<uint8_t>> ext(nimg);
  auto resolve = [&](const std::string& rel) { std::string dir = path.substr(0, path.find_last_of('/')); std::string r = rel;
    while (r.rfind("../", 0) == 0) { r = r.substr(3); size_t k = dir.find_last_of('/'); dir = k == std::string::npos ? "" : dir.substr(0, k); }
    return dir.empty() ? r : dir + "/" + r; };
  for (size_t i = 0; i < nimg; i++) {
    cgltf_image& im = d->images[i];
    if (!im.buffer_view && im.uri && std::strncmp(im.uri, "data:", 5) != 0) {
      std::string rp = resolve(im.uri); key[i] = fnv64((const uint8_t*)rp.data(), rp.size()) * 2 + (srgb[i] == 1 ? 1 : 0);
      auto f = s_texCache.find(key[i]); if (f != s_texCache.end()) { gltex[i] = f->second; continue; }
      if (!fs::readBytes(rp, ext[i])) logf("нет текстуры %s", rp.c_str());
      continue;
    }
    if (!im.buffer_view || !im.buffer_view->buffer->data) continue;
    if (im.buffer_view->offset > im.buffer_view->buffer->size || im.buffer_view->size > im.buffer_view->buffer->size - im.buffer_view->offset || !im.buffer_view->size) continue;
    const uint8_t* p = (const uint8_t*)im.buffer_view->buffer->data + im.buffer_view->offset;
    size_t n = im.buffer_view->size; uint64_t h = fnv64(p, std::min<size_t>(n, 65536)); h = fnv64(p + n - std::min<size_t>(n, 65536), std::min<size_t>(n, 65536), h ^ n);
    key[i] = h * 2 + (srgb[i] == 1 ? 1 : 0);
    auto f = s_texCache.find(key[i]); if (f != s_texCache.end()) gltex[i] = f->second;
  }
  jobs::each(nimg, 1, [&](size_t i) {   // картинки — по всем ядрам, по одной на задачу
        cgltf_image& im = d->images[i]; if (gltex[i]) return;
        // PNG/JPEG/…, WebP, свои форматы .vzm (VZI/VZJ/VZL, поканальные); в памяти — RGBA8
        if (!ext[i].empty()) { dec[i].px = vzm::decodeImage(ext[i].data(), ext[i].size(), &dec[i].w, &dec[i].h); return; }
        if (!im.buffer_view || !im.buffer_view->buffer->data) return;
        const cgltf_buffer_view* bv = im.buffer_view; if (bv->offset > bv->buffer->size || bv->size > bv->buffer->size - bv->offset) return;
        std::string err; dec[i].px = vzm::decodeImage((const uint8_t*)bv->buffer->data + bv->offset, bv->size, &dec[i].w, &dec[i].h, &err);
        if (!dec[i].px) logf("картинка %zu в %s не читается: %s", i, path.c_str(), err.c_str());
  });
  for (size_t i = 0; i < nimg; i++) if (dec[i].px) { gltex[i] = texFromRGBA(dec[i].px, dec[i].w, dec[i].h, srgb[i] == 1); free(dec[i].px); if (key[i]) s_texCache[key[i]] = gltex[i]; }
  auto tex = [&](cgltf_texture* t, GLuint def) { if (cgltf_image* im = texImage(t)) { GLuint g = gltex[im - d->images]; if (g) return g; } return def; };

  // ---- материалы ----
  for (size_t i = 0; i < d->materials_count; i++) {
    cgltf_material& m = d->materials[i]; Material mt; mt.name = m.name ? m.name : "";
    auto& pb = m.pbr_metallic_roughness;
    mt.albedo = tex(pb.base_color_texture.texture, whiteTex()); mt.normal = tex(m.normal_texture.texture, flatNormalTex());
    mt.mr = tex(pb.metallic_roughness_texture.texture, defaultMRTex()); mt.emissive = tex(m.emissive_texture.texture, whiteTex());
    mt.occl = tex(m.occlusion_texture.texture, whiteTex());
    mt.baseColor = {pb.base_color_factor[0], pb.base_color_factor[1], pb.base_color_factor[2], pb.base_color_factor[3]};
    float es = m.has_emissive_strength ? m.emissive_strength.emissive_strength : 1.f;
    mt.emissiveF = vec3(m.emissive_factor[0], m.emissive_factor[1], m.emissive_factor[2]) * es;
    if (!m.emissive_texture.texture && length(mt.emissiveF) > 0) mt.emissive = whiteTex();
    if (!m.emissive_texture.texture && length(mt.emissiveF) == 0) mt.emissive = blackTex();
    mt.rough = pb.roughness_factor; mt.metal = pb.metallic_factor; mt.normalScale = m.normal_texture.texture ? m.normal_texture.scale : 0;
    // BLEND: настоящее смешивание — только если прозрачен сам цвет (стекло); листва с альфой в текстуре остаётся отсечением (с тенями)
    mt.blend = m.alpha_mode == cgltf_alpha_mode_blend && m.pbr_metallic_roughness.base_color_factor[3] < .99f; mt.mask = m.alpha_mode != cgltf_alpha_mode_opaque && !mt.blend; mt.alphaCut = m.alpha_mode == cgltf_alpha_mode_mask ? m.alpha_cutoff : .45f; mt.doubleSided = m.double_sided;
    std::string ln = mt.name; for (auto& ch : ln) ch = (char)tolower(ch);
    if (ln.find("leaf") != std::string::npos || ln.find("foliage") != std::string::npos || ln.find("twig") != std::string::npos) mt.kind = 2;
    else if (ln.find("drygrass") != std::string::npos) mt.kind = 2;
    else if (ln == "water" || ln.rfind("water.", 0) == 0) mt.kind = 5;   // вода: бегущая рябь в шейдере
    else { static const char* cloth[] = {"tunic", "shawl", "cloak", "wrap", "gauze", "band", "sash", "veil", "hood", "shemagh", "turban", "trousers", "canvas", "seat"};
      for (auto c : cloth) if (ln.find(c) != std::string::npos) { mt.kind = 4; break; } }
    M->mats.push_back(mt);
  }
  if (M->mats.empty()) M->mats.push_back(Material{whiteTex(), flatNormalTex(), defaultMRTex(), blackTex(), whiteTex()});
  const int defMat = (int)M->mats.size(); M->mats.push_back(Material{whiteTex(), flatNormalTex(), defaultMRTex(), blackTex(), whiteTex()});

  // ---- меши ----
  for (size_t mi = 0; mi < d->meshes_count; mi++) {
    cgltf_mesh& me = d->meshes[mi]; std::vector<int> list;
    for (size_t pi = 0; pi < me.primitives_count; pi++) {
      cgltf_primitive& pr = me.primitives[pi]; if (pr.type != cgltf_primitive_type_triangles) continue;
      cgltf_accessor *ap = nullptr, *an = nullptr, *at = nullptr, *aj = nullptr, *aw = nullptr, *ad = nullptr;
      for (size_t a = 0; a < pr.attributes_count; a++) {
        auto& A = pr.attributes[a];
        if (A.type == cgltf_attribute_type_position) ap = A.data; else if (A.type == cgltf_attribute_type_normal) an = A.data;
        else if (A.type == cgltf_attribute_type_texcoord && A.index == 0) at = A.data; else if (A.type == cgltf_attribute_type_joints && A.index == 0) aj = A.data;
        else if (A.type == cgltf_attribute_type_weights && A.index == 0) aw = A.data;
        else if (A.type == cgltf_attribute_type_color && A.index == 0) ad = A.data;   // цвет вершин
      }
      if (!ap || !gltfAccessorOK(ap)) { if (ap) logf("%s: примитив пропущен — позиции за пределами буфера", path.c_str()); continue; }
      size_t nv = ap->count; std::vector<Vertex> V(nv); Prim P;
      for (cgltf_accessor** q : {&an, &at, &aj, &aw, &ad}) if (*q && (!gltfAccessorOK(*q) || (*q)->count < nv)) { logf("%s: испорченный атрибут вершин пропущен", path.c_str()); *q = nullptr; }
      if (pr.indices && !gltfAccessorOK(pr.indices)) { logf("%s: примитив пропущен — индексы за пределами буфера", path.c_str()); continue; }
      for (size_t v = 0; v < nv; v++) {
        float f[4] = {0, 0, 0, 0}; Vertex& vx = V[v];
        cgltf_accessor_read_float(ap, v, f, 3); vx.px = f[0]; vx.py = f[1]; vx.pz = f[2]; P.box.add({f[0], f[1], f[2]});
        if (an) { cgltf_accessor_read_float(an, v, f, 3); vx.nx = f[0]; vx.ny = f[1]; vx.nz = f[2]; } else { vx.ny = 1; }
        if (at) { cgltf_accessor_read_float(at, v, f, 2); vx.u = f[0]; vx.v = f[1]; }
        if (ad) { float q[4] = {1, 1, 1, 1}; cgltf_accessor_read_float(ad, v, q, std::min<size_t>(4, cgltf_num_components(ad->type))); for (int k = 0; k < 4; k++) vx.col[k] = (uint8_t)std::lround(std::clamp(q[k], 0.f, 1.f) * 255); }
        if (aj && aw) {
          cgltf_uint j[4] = {0, 0, 0, 0}; cgltf_accessor_read_uint(aj, v, j, 4); float w[4] = {0, 0, 0, 0}; cgltf_accessor_read_float(aw, v, w, 4);
          float s = w[0] + w[1] + w[2] + w[3]; if (s <= 0) { w[0] = 1; s = 1; }
          int acc = 0; for (int k = 0; k < 4; k++) { vx.j[k] = (uint8_t)std::min<cgltf_uint>(j[k], 255); int q = (int)std::lround(w[k] / s * 255); if (k == 3) q = std::max(0, 255 - acc); vx.w[k] = (uint8_t)std::clamp(q, 0, 255); acc += vx.w[k]; }
          P.skinned = true;
        }
      }
      for (auto& q : V) if (q.u != V[0].u || q.v != V[0].v) { P.hasUV = true; break; }
      std::vector<uint32_t> I;
      if (pr.indices) { I.resize(pr.indices->count); for (size_t k = 0; k < I.size(); k++) I[k] = (uint32_t)cgltf_accessor_read_index(pr.indices, k); }
      else { I.resize(nv); for (size_t k = 0; k < nv; k++) I[k] = (uint32_t)k; }
      I.resize(I.size() / 3 * 3);
      { bool bad = false; for (uint32_t x : I) if (x >= nv) { bad = true; break; }
        if (bad || I.empty()) { if (bad) logf("%s: примитив пропущен — индекс вершины вне диапазона", path.c_str()); continue; } }
      if (!an) {   // нормали по граням
        for (size_t k = 0; k + 2 < I.size(); k += 3) {
          Vertex &a = V[I[k]], &b = V[I[k + 1]], &c = V[I[k + 2]];
          vec3 n = cross(vec3(b.px - a.px, b.py - a.py, b.pz - a.pz), vec3(c.px - a.px, c.py - a.py, c.pz - a.pz));
          for (Vertex* q : {&a, &b, &c}) { q->nx += n.x; q->ny += n.y; q->nz += n.z; }
        }
        for (auto& q : V) { vec3 n = normalize({q.nx, q.ny, q.nz}); q.nx = n.x; q.ny = n.y; q.nz = n.z; }
      }
      // вывернутая сетка (обход треугольников против нормалей) видна «насквозь». Что именно неверно, решает знак
      // объёма: обход смотрит внутрь — меняем его, нормали смотрят внутрь — разворачиваем нормали
      if (an) {
        size_t bad = 0, all = I.size() / 3; double vol = 0; vec3 o = (P.box.lo + P.box.hi) * .5f;
        for (size_t k = 0; k + 2 < I.size(); k += 3) {
          const Vertex &a = V[I[k]], &b = V[I[k + 1]], &c = V[I[k + 2]];
          vec3 p(a.px, a.py, a.pz), q(b.px, b.py, b.pz), r(c.px, c.py, c.pz), fn = cross(q - p, r - p);
          if (dot(fn, vec3(a.nx + b.nx + c.nx, a.ny + b.ny + c.ny, a.nz + b.nz + c.nz)) < 0) bad++;
          vol += dot(p - o, cross(q - o, r - o));
        }
        if (bad * 5 > all * 4) {   // больше 80 % треугольников
          vec3 e = P.box.hi - P.box.lo; double tiny = 1e-6 * e.x * e.y * e.z;
          if (vol <= tiny) for (size_t k = 0; k + 2 < I.size(); k += 3) std::swap(I[k + 1], I[k + 2]);
          else for (auto& q : V) { q.nx = -q.nx; q.ny = -q.ny; q.nz = -q.nz; }
        }
      }
      P.mat = pr.material ? (int)(pr.material - d->materials) : defMat; P.count = (int)I.size();
      if (keepCPU) { P.cpuPos.reserve(nv); for (auto& q : V) P.cpuPos.push_back({q.px, q.py, q.pz}); P.cpuIdx = I; }
      if (keepVerts) { P.cpuVerts = V; P.cpuIdx = I; P.mat = P.mat < 0 ? defMat : P.mat; list.push_back((int)M->prims.size()); M->prims.push_back(std::move(P)); continue; }   // только для расчёта: в видеопамять не грузится
      // вершины и индексы — в общий буфер геометрии (одним куском)
      static_assert(sizeof(Vertex) == 44, "Vertex — 44 байта (раскладка конвейера)");
      if (!P.skinned && meshes::clustersEnabled()) P.clu = meshes::buildClusters(V, I);
      const std::vector<uint32_t>& IU = P.clu ? P.clu->idx : I; if (P.clu) P.count = (int)P.clu->baseCount;
      size_t vb = V.size() * sizeof(Vertex), ib = IU.size() * 4;
      GeoAlloc ga = geoAlloc(vb + ib); geoUpload(ga, V.data(), vb); GeoAlloc gi = ga; gi.off += vb; gi.addr += vb; geoUpload(gi, IU.data(), ib);
      P.buf = ga.buf; P.vOff = ga.off; P.iOff = ga.off + vb; P.vAddr = ga.addr; P.iAddr = ga.addr + vb; P.nVerts = (uint32_t)V.size();
      list.push_back((int)M->prims.size()); M->prims.push_back(std::move(P));
    }
    M->meshPrims.push_back(list);
  }
  // ---- узлы ----
  M->nodes.resize(d->nodes_count);
  for (size_t i = 0; i < d->nodes_count; i++) {
    cgltf_node& n = d->nodes[i]; MNode& N = M->nodes[i];
    N.name = n.name ? n.name : ""; M->nodeByName[N.name] = (int)i;
    N.parent = n.parent ? (int)(n.parent - d->nodes) : -1; N.mesh = n.mesh ? (int)(n.mesh - d->meshes) : -1; N.skin = n.skin ? (int)(n.skin - d->skins) : -1;
    if (n.has_translation) N.t = {n.translation[0], n.translation[1], n.translation[2]};
    if (n.has_rotation) N.r = {n.rotation[0], n.rotation[1], n.rotation[2], n.rotation[3]};
    if (n.has_scale) N.s = {n.scale[0], n.scale[1], n.scale[2]};
    if (n.has_matrix) { N.hasMatrix = true; memcpy(N.matrix.m, n.matrix, 64); }
    for (size_t c = 0; c < n.children_count; c++) N.children.push_back((int)(n.children[c] - d->nodes));
  }
  std::vector<int> roots; for (size_t i = 0; i < M->nodes.size(); i++) if (M->nodes[i].parent < 0) roots.push_back((int)i);
  std::function<void(int)> walk = [&](int i) { M->order.push_back(i); for (int c : M->nodes[i].children) walk(c); };
  for (int r : roots) walk(r);
  // ---- скины ----
  for (size_t i = 0; i < d->skins_count; i++) {
    cgltf_skin& s = d->skins[i]; Skin S;
    for (size_t j = 0; j < s.joints_count; j++) { S.joints.push_back((int)(s.joints[j] - d->nodes)); mat4 m; if (s.inverse_bind_matrices && j < s.inverse_bind_matrices->count && gltfAccessorOK(s.inverse_bind_matrices)) cgltf_accessor_read_float(s.inverse_bind_matrices, j, m.m, 16); S.ibm.push_back(m); }
    M->skins.push_back(S);
  }
  // ---- анимации ----
  for (size_t i = 0; i < d->animations_count; i++) {
    cgltf_animation& a = d->animations[i]; Anim A; A.name = a.name ? a.name : ("anim" + std::to_string(i));
    for (size_t c = 0; c < a.channels_count; c++) {
      cgltf_animation_channel& ch = a.channels[c]; if (!ch.target_node) continue;
      int path = ch.target_path == cgltf_animation_path_type_translation ? 0 : ch.target_path == cgltf_animation_path_type_rotation ? 1 : ch.target_path == cgltf_animation_path_type_scale ? 2 : -1;
      if (path < 0) continue;
      Channel C; C.node = (int)(ch.target_node - d->nodes); C.path = path;
      C.interp = ch.sampler->interpolation == cgltf_interpolation_type_step ? 1 : ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline ? 2 : 0;
      cgltf_accessor* in = ch.sampler->input; cgltf_accessor* out = ch.sampler->output;
      if (!gltfAccessorOK(in) || !gltfAccessorOK(out) || !in->count || out->count < in->count * (C.interp == 2 ? 3 : 1)) { logf("%s: испорченный канал анимации пропущен", M->name.c_str()); continue; }
      C.t.resize(in->count);
      for (size_t k = 0; k < in->count; k++) cgltf_accessor_read_float(in, k, &C.t[k], 1);
      int n = path == 1 ? 4 : 3; C.v.resize(out->count * n);
      for (size_t k = 0; k < out->count; k++) cgltf_accessor_read_float(out, k, &C.v[k * n], n);
      if (!C.t.empty()) A.len = std::max(A.len, C.t.back());
      A.ch.push_back(std::move(C));
    }
    if (A.len <= 0) A.len = 1e-3f;
    M->anims.push_back(std::move(A));
  }
  cgltf_free(d);
  // ---- поза покоя и габариты ----
  std::vector<vec3> T, S; std::vector<quat> R;
  for (auto& n : M->nodes) { T.push_back(n.t); R.push_back(n.r); S.push_back(n.s); }
  M->computeGlobals(T, R, S, M->restGlobal);
  for (size_t i = 0; i < M->nodes.size(); i++) {
    const MNode& n = M->nodes[i]; if (n.mesh < 0) continue;
    for (int pi : M->meshPrims[n.mesh]) {
      const Prim& p = M->prims[pi]; mat4 G = n.skin >= 0 ? mat4() : M->restGlobal[i];
      if (n.skin >= 0) { M->box.add({-.6f, 0, -.6f}); M->box.add({.6f, 1.9f, .6f}); continue; }
      for (int c = 0; c < 8; c++) M->box.add(xformPoint(G, {c & 1 ? p.box.hi.x : p.box.lo.x, c & 2 ? p.box.hi.y : p.box.lo.y, c & 4 ? p.box.hi.z : p.box.lo.z}));
    }
  }
  if (!M->box.valid()) { M->box.add({-.5f, 0, -.5f}); M->box.add({.5f, 1, .5f}); }
  if (!keepVerts) s_cache[path] = M;
  logf("модель %s: примитивов %zu, материалов %zu, узлов %zu, анимаций %zu", path.c_str(), M->prims.size(), M->mats.size(), M->nodes.size(), M->anims.size());
  return M;
}
