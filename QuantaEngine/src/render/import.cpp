// Quanta: модели других форматов через Assimp → GLB в памяти (см. import.h)
#include "import.h"
#include "vzm.h"
#include "../core/util.h"
#include <assimp/Importer.hpp>
#include <assimp/IOStream.hpp>
#include <assimp/IOSystem.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <assimp/config.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>

extern "C" unsigned char* stbi_write_png_to_mem(const unsigned char* pixels, ptrdiff_t stride_bytes, int x, int y, int n, int* out_len);

namespace imp {
namespace {
std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }

// ---------------- список форматов (у самого Assimp) ----------------
struct Formats { std::set<std::string> ext; std::string pat, names; };
const Formats& formats() {
  static Formats F = [] {
    Formats f; aiString all; Assimp::Importer().GetExtensionList(all);   // "*.3ds;*.obj;…"
    // свои загрузчики важнее; общие расширения (xml, txt, …) — не модели в проекте
    static const std::set<std::string> skip = {".gltf", ".glb", ".vzm", ".nsub", ".xml", ".txt", ".zip", ".pk3", ".bin", ".json", ".dat", ".raw", ".mat", ".ter", ".hmp", ".scn", ".bvh", ".md5anim", ".md5camera", ".vta", ".mot", ".mesh", ".mesh.xml"};
    std::string s = all.C_Str(); size_t i = 0;
    while (i < s.size()) { size_t j = s.find(';', i); if (j == std::string::npos) j = s.size();
      std::string e = lower(s.substr(i, j - i)); i = j + 1; if (e.rfind("*.", 0) == 0) e = e.substr(1); else continue;
      if (e.size() < 2 || skip.count(e)) continue; f.ext.insert(e); }
    static const char* first[] = {".fbx", ".obj", ".dae", ".3ds", ".blend", ".stl", ".ply", ".x", ".3mf", ".lwo", ".ase", ".ms3d", ".md2", ".md3", ".md5mesh", ".b3d", ".ifc", ".off", ".dxf", ".x3d", ".ac", ".smd", ".ogex", ".cob", ".mdl", ".irrmesh", ".wrl"};
    std::vector<std::string> order; for (auto e : first) if (f.ext.count(e)) order.push_back(e);
    for (auto& e : f.ext) if (std::find(order.begin(), order.end(), e) == order.end()) order.push_back(e);
    for (auto& e : order) { if (!f.pat.empty()) f.pat += ' '; f.pat += "*" + e; }
    int n = 0; for (auto& e : order) { if (n == 12) { f.names += " и др."; break; } if (n) f.names += ", "; std::string u = e.substr(1); for (auto& c : u) c = (char)toupper((unsigned char)c); f.names += u; n++; }
    return f;
  }();
  return F;
}

// ---------------- файлы для Assimp: через fs (пути UTF-8, пакеты pck://), с записью прочитанного ----------------
struct MemStream : Assimp::IOStream {
  std::vector<uint8_t> d; size_t pos = 0;
  size_t Read(void* buf, size_t size, size_t count) override {
    if (!size) return 0; size_t n = std::min(count, (d.size() - pos) / size); std::memcpy(buf, d.data() + pos, n * size); pos += n * size; return n; }
  size_t Write(const void*, size_t, size_t) override { return 0; }
  aiReturn Seek(size_t off, aiOrigin o) override { size_t p = o == aiOrigin_SET ? off : o == aiOrigin_CUR ? pos + off : d.size() + off; if (p > d.size()) return aiReturn_FAILURE; pos = p; return aiReturn_SUCCESS; }
  size_t Tell() const override { return pos; }
  size_t FileSize() const override { return d.size(); }
  void Flush() override {}
};
struct FsIO : Assimp::IOSystem {
  std::string mainPath; const std::vector<uint8_t>* mainBytes = nullptr; std::vector<std::string>* deps = nullptr;
  static std::string norm(const char* p) { std::string s = p; for (auto& c : s) if (c == '\\') c = '/'; return s; }
  bool Exists(const char* p) const override { std::string s = norm(p); return s == mainPath || fs::exists(s); }
  char getOsSeparator() const override { return '/'; }
  Assimp::IOStream* Open(const char* p, const char* mode) override {
    if (mode && (std::strchr(mode, 'w') || std::strchr(mode, 'a'))) return nullptr;
    std::string s = norm(p); auto* st = new MemStream;
    if (s == mainPath && mainBytes) st->d = *mainBytes;
    else if (!fs::readBytes(s, st->d)) { delete st; return nullptr; }
    else if (deps && std::find(deps->begin(), deps->end(), s) == deps->end()) deps->push_back(s);
    return st;
  }
  void Close(Assimp::IOStream* f) override { delete f; }
};

// ---------------- сборка GLB ----------------
// строка JSON: неверный UTF-8 (имена в Latin-1/CP1251 из старых OBJ/3DS) — байты как Latin-1
std::string utf8(const std::string& s) {
  std::string o; size_t i = 0;
  while (i < s.size()) { unsigned char c = (unsigned char)s[i]; int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
    bool ok = n >= 0 && i + n < s.size() + (n == 0 ? 1 : 0); for (int k = 1; ok && k <= n; k++) ok = i + k < s.size() && ((unsigned char)s[i + k] >> 6) == 2;
    if (ok && n >= 0) { o.append(s, i, n + 1); i += n + 1; } else { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); i++; } }
  return o;
}
std::string jstr(const std::string& s0) {
  std::string s = utf8(s0), o = "\"";
  for (unsigned char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += (char)c; } else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; } else o += (char)c; }
  return o + "\"";
}
std::string jf(double v) { if (!std::isfinite(v)) v = 0; char b[32]; snprintf(b, sizeof b, "%.9g", v); return b; }
struct Glb {
  std::vector<uint8_t> bin; std::vector<std::string> views, accessors, images, textures, materials, meshes, nodes, skins, anims;
  int view(const void* p, size_t n, int target = 0) {
    while (bin.size() % 4) bin.push_back(0);
    size_t off = bin.size(); bin.insert(bin.end(), (const uint8_t*)p, (const uint8_t*)p + n);
    std::string v = "{\"buffer\":0,\"byteOffset\":" + std::to_string(off) + ",\"byteLength\":" + std::to_string(n);
    if (target) v += ",\"target\":" + std::to_string(target);
    views.push_back(v + "}"); return (int)views.size() - 1;
  }
  int acc(int v, int comp, size_t count, const char* type, const std::string& extra = "") {
    accessors.push_back("{\"bufferView\":" + std::to_string(v) + ",\"componentType\":" + std::to_string(comp) + ",\"count\":" + std::to_string(count) + ",\"type\":\"" + type + "\"" + extra + "}");
    return (int)accessors.size() - 1;
  }
  int floats(const std::vector<float>& f, int ncomp, const char* type, int target = 0, bool minmax = false) {
    int v = view(f.data(), f.size() * 4, target); std::string ex;
    if (minmax && !f.empty()) { std::vector<float> lo(ncomp, 1e30f), hi(ncomp, -1e30f);
      for (size_t i = 0; i < f.size(); i++) { lo[i % ncomp] = std::min(lo[i % ncomp], f[i]); hi[i % ncomp] = std::max(hi[i % ncomp], f[i]); }
      ex = ",\"min\":["; for (int k = 0; k < ncomp; k++) ex += (k ? "," : "") + jf(lo[k]); ex += "],\"max\":["; for (int k = 0; k < ncomp; k++) ex += (k ? "," : "") + jf(hi[k]); ex += "]"; }
    return acc(v, 5126, f.size() / ncomp, type, ex);
  }
  static std::string list(const std::vector<std::string>& v) { std::string s = "["; for (size_t i = 0; i < v.size(); i++) { if (i) s += ','; s += v[i]; } return s + "]"; }
  std::vector<uint8_t> finish(int rootScene) {
    while (bin.size() % 4) bin.push_back(0);
    std::string j = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"Quanta import (Assimp)\"},\"scene\":0,\"scenes\":[{\"nodes\":[" + std::to_string(rootScene) + "]}]";
    j += ",\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + "}]";
    auto put = [&](const char* k, const std::vector<std::string>& v) { if (!v.empty()) j += std::string(",\"") + k + "\":" + list(v); };
    put("bufferViews", views); put("accessors", accessors); put("images", images); put("textures", textures); put("materials", materials);
    put("meshes", meshes); put("nodes", nodes); put("skins", skins); put("animations", anims);
    j += "}"; while (j.size() % 4) j += ' ';
    std::vector<uint8_t> o; auto u32 = [&](uint32_t x) { for (int k = 0; k < 4; k++) o.push_back((uint8_t)(x >> (8 * k))); };
    u32(0x46546C67); u32(2); u32((uint32_t)(12 + 8 + j.size() + 8 + bin.size()));
    u32((uint32_t)j.size()); u32(0x4E4F534A); o.insert(o.end(), j.begin(), j.end());
    u32((uint32_t)bin.size()); u32(0x004E4942); o.insert(o.end(), bin.begin(), bin.end());
    return o;
  }
};

bool isPng(const std::vector<uint8_t>& b) { return b.size() > 8 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G'; }
bool isJpg(const std::vector<uint8_t>& b) { return b.size() > 3 && b[0] == 0xFF && b[1] == 0xD8; }
// есть ли в картинке канал прозрачности (по заголовку, без раскодирования)
bool hasAlpha(const std::vector<uint8_t>& b) {
  if (isPng(b)) { if (b.size() > 25 && (b[25] == 6 || b[25] == 4)) return true;
    for (size_t i = 8; i + 8 < b.size() && i < 4096; ) { uint32_t len = (uint32_t)b[i] << 24 | b[i + 1] << 16 | b[i + 2] << 8 | b[i + 3]; if (!std::memcmp(&b[i + 4], "tRNS", 4)) return true; if (!std::memcmp(&b[i + 4], "IDAT", 4)) break; i += 12 + len; }
    return false; }
  if (b.size() > 18 && (b[2] == 2 || b[2] == 10) && b[16] == 32 && (b[17] & 15)) return true;   // TGA 32 бит с альфой
  if (b.size() > 128 && !std::memcmp(b.data(), "DDS ", 4)) { uint32_t f = b[84] | b[85] << 8 | b[86] << 16 | (uint32_t)b[87] << 24;
    return f == 0x33545844 || f == 0x35545844 || f == 0x32545844 || f == 0x34545844 || (b[80] & 1); }
  return false;
}
std::vector<uint8_t> toPng(const uint8_t* rgba, int w, int h) {
  int n = 0; unsigned char* p = stbi_write_png_to_mem(rgba, (ptrdiff_t)w * 4, w, h, 4, &n);
  std::vector<uint8_t> o; if (p) { o.assign(p, p + n); free(p); } return o;
}

struct Conv {
  const aiScene* sc = nullptr; std::string path, dir; Opt opt; Glb g;
  std::map<std::string, int> imgByKey; std::vector<bool> imgAlpha; std::vector<std::string> missing;
  std::map<std::string, int> nodeIdx; int nTexOk = 0;

  // ---- картинки ----
  bool readTex(const std::string& raw, std::vector<uint8_t>& out, std::string& key) {
    if (const aiTexture* t = sc->GetEmbeddedTexture(raw.c_str())) {
      key = "*" + std::to_string((uintptr_t)t);
      if (!t->mHeight) { out.assign((const uint8_t*)t->pcData, (const uint8_t*)t->pcData + t->mWidth); return !out.empty(); }
      std::vector<uint8_t> px((size_t)t->mWidth * t->mHeight * 4);
      for (size_t i = 0; i < (size_t)t->mWidth * t->mHeight; i++) { const aiTexel& c = t->pcData[i]; px[i * 4] = c.r; px[i * 4 + 1] = c.g; px[i * 4 + 2] = c.b; px[i * 4 + 3] = c.a; }
      out = toPng(px.data(), (int)t->mWidth, (int)t->mHeight); return !out.empty();
    }
    std::string r = raw; for (auto& c : r) if (c == '\\') c = '/';
    while (r.rfind("./", 0) == 0) r = r.substr(2);
    if (r.rfind("file://", 0) == 0) r = r.substr(7);
    std::string base = r.substr(r.find_last_of('/') + 1), stem = base.substr(0, base.rfind('.'));
    std::vector<std::string> cand;
    auto add = [&](const std::string& c) { if (!c.empty() && std::find(cand.begin(), cand.end(), c) == cand.end()) cand.push_back(c); };
    bool absPath = !r.empty() && (r[0] == '/' || (r.size() > 1 && r[1] == ':'));
    if (!absPath) add(fs::join(dir, r)); else add(r);
    for (const char* sub : {"", "textures/", "Textures/", "texture/", "tex/", "../textures/", "../Textures/", "../", "images/", "maps/"}) add(fs::join(dir, std::string(sub) + base));
    for (auto& c : cand) if (fs::readBytes(c, out)) { key = c; if (opt.deps) opt.deps->push_back(c); return true; }
    // без учёта регистра и с другим расширением (FBX часто ссылается на .psd/.tif, а рядом лежит .png)
    std::string lb = lower(base), ls = lower(stem);
    for (const char* sub : {"", "textures", "Textures", "texture", "tex", "images", "maps"}) {
      std::string d = *sub ? fs::join(dir, sub) : dir; if (!fs::isDir(d)) continue;
      std::string hit;
      for (auto& e : fs::list(d)) { if (e.dir) continue; std::string ln = lower(e.name); if (ln == lb) { hit = e.name; break; } }
      if (hit.empty()) for (auto& e : fs::list(d)) { if (e.dir) continue; std::string ln = lower(e.name);
        if (ln.rfind(ls + ".", 0) == 0 && ln.size() > ls.size() + 1) { std::string x = ln.substr(ls.size()); if (x == ".png" || x == ".jpg" || x == ".jpeg" || x == ".tga" || x == ".bmp" || x == ".dds" || x == ".webp" || x == ".psd" || x == ".gif") { hit = e.name; break; } } }
      if (!hit.empty() && fs::readBytes(fs::join(d, hit), out)) { key = fs::join(d, hit); if (opt.deps) opt.deps->push_back(key); return true; }
    }
    return false;
  }
  int image(const std::string& raw) {
    std::vector<uint8_t> b; std::string key;
    if (!readTex(raw, b, key)) { if (std::find(missing.begin(), missing.end(), raw) == missing.end()) missing.push_back(raw); return -1; }
    auto it = imgByKey.find(key); if (it != imgByKey.end()) return it->second;
    bool alpha = hasAlpha(b);
    if (opt.pngImages && !isPng(b) && !isJpg(b)) {   // TGA, DDS, PSD, BMP… → PNG
      int w, h; std::string e; uint8_t* px = vzm::decodeImage(b.data(), b.size(), &w, &h, &e);
      if (!px) { missing.push_back(raw + " (" + e + ")"); return -1; }
      b = toPng(px, w, h); free(px);
    }
    int v = g.view(b.data(), b.size());
    g.images.push_back("{\"bufferView\":" + std::to_string(v) + ",\"mimeType\":\"" + (isJpg(b) ? "image/jpeg" : "image/png") + "\"}");
    g.textures.push_back("{\"source\":" + std::to_string(g.images.size() - 1) + "}");
    imgAlpha.push_back(alpha); nTexOk++;
    return imgByKey[key] = (int)g.textures.size() - 1;
  }
  int texOf(const aiMaterial* m, std::initializer_list<aiTextureType> types, std::string* name = nullptr) {
    for (aiTextureType t : types) { aiString s; if (m->GetTextureCount(t) > 0 && m->GetTexture(t, 0, &s) == AI_SUCCESS && s.length) { if (name) *name = lower(s.C_Str()); return image(s.C_Str()); } }
    return -1;
  }
  // металличность и шероховатость отдельными картинками → одна (G — шероховатость, B — металличность, как в glTF)
  int mrFromSeparate(const aiMaterial* m) {
    aiString rs, ms; bool hr = m->GetTextureCount(aiTextureType_DIFFUSE_ROUGHNESS) && m->GetTexture(aiTextureType_DIFFUSE_ROUGHNESS, 0, &rs) == AI_SUCCESS;
    bool hm = m->GetTextureCount(aiTextureType_METALNESS) && m->GetTexture(aiTextureType_METALNESS, 0, &ms) == AI_SUCCESS;
    if (!hr && !hm) return -1;
    std::string key = std::string("mr:") + (hr ? rs.C_Str() : "") + "|" + (hm ? ms.C_Str() : "");
    auto it = imgByKey.find(key); if (it != imgByKey.end()) return it->second;
    auto load = [&](const aiString& s, int& w, int& h) -> uint8_t* { std::vector<uint8_t> b; std::string k; if (!readTex(s.C_Str(), b, k)) { missing.push_back(s.C_Str()); return nullptr; } return vzm::decodeImage(b.data(), b.size(), &w, &h); };
    int rw = 0, rh = 0, mw = 0, mh = 0; uint8_t* R = hr ? load(rs, rw, rh) : nullptr; uint8_t* M = hm ? load(ms, mw, mh) : nullptr;
    if (!R && !M) return -1;
    int w = R ? rw : mw, h = R ? rh : mh; std::vector<uint8_t> px((size_t)w * h * 4, 255);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { size_t o = ((size_t)y * w + x) * 4;
      if (R) px[o + 1] = R[((size_t)y * rh / h * rw + (size_t)x * rw / w) * 4];
      if (M) px[o + 2] = M[((size_t)y * mh / h * mw + (size_t)x * mw / w) * 4]; }
    if (R) free(R); if (M) free(M);
    std::vector<uint8_t> png = toPng(px.data(), w, h); if (png.empty()) return -1;
    int v = g.view(png.data(), png.size()); g.images.push_back("{\"bufferView\":" + std::to_string(v) + ",\"mimeType\":\"image/png\"}");
    g.textures.push_back("{\"source\":" + std::to_string(g.images.size() - 1) + "}"); imgAlpha.push_back(false); nTexOk++;
    return imgByKey[key] = (int)g.textures.size() - 1;
  }

  // ---- материалы ----
  std::vector<bool> matTextured, matAnyTex;
  void material(const aiMaterial* m) {
    aiString nm; m->Get(AI_MATKEY_NAME, nm);
    aiColor4D base(1, 1, 1, 1); bool hasBase = m->Get(AI_MATKEY_BASE_COLOR, base) == AI_SUCCESS;
    if (!hasBase) { aiColor3D d(1, 1, 1); if (m->Get(AI_MATKEY_COLOR_DIFFUSE, d) == AI_SUCCESS) base = aiColor4D(d.r, d.g, d.b, 1); }
    float opacity = 1; if (m->Get(AI_MATKEY_OPACITY, opacity) != AI_SUCCESS) opacity = 1;
    if (opacity <= .01f) opacity = 1;   // «невидимый» материал — почти всегда ошибка экспорта (FBX), а не замысел
    std::string baseName; int tBase = texOf(m, {aiTextureType_BASE_COLOR, aiTextureType_DIFFUSE}, &baseName);
    if (tBase >= 0 && base.r + base.g + base.b < .01f) base = aiColor4D(1, 1, 1, base.a);   // чёрный цвет при текстуре — текстура и есть цвет
    float metal = 0, rough = .8f; bool hasM = m->Get(AI_MATKEY_METALLIC_FACTOR, metal) == AI_SUCCESS, hasR = m->Get(AI_MATKEY_ROUGHNESS_FACTOR, rough) == AI_SUCCESS;
    if (!hasR) { float gl; float sh;
      if (m->Get(AI_MATKEY_GLOSSINESS_FACTOR, gl) == AI_SUCCESS) rough = 1 - gl;
      else if (m->Get(AI_MATKEY_SHININESS, sh) == AI_SUCCESS && sh > 0) rough = std::sqrt(2.f / (std::min(sh, 2048.f) + 2.f));
      rough = std::clamp(rough, .05f, 1.f); }
    if (!hasM) metal = 0;
    metal = std::clamp(std::isfinite(metal) ? metal : 0.f, 0.f, 1.f); rough = std::clamp(std::isfinite(rough) ? rough : .8f, 0.f, 1.f);
    for (float* c : {&base.r, &base.g, &base.b, &base.a}) *c = std::clamp(std::isfinite(*c) ? *c : 1.f, 0.f, 1.f);
    aiColor3D em(0, 0, 0); m->Get(AI_MATKEY_COLOR_EMISSIVE, em); float emI = 1; m->Get(AI_MATKEY_EMISSIVE_INTENSITY, emI);
    int two = 0; m->Get(AI_MATKEY_TWOSIDED, two);
    std::string nName; int tNorm = texOf(m, {aiTextureType_NORMALS, aiTextureType_NORMAL_CAMERA}, &nName);
    if (tNorm < 0) {   // map_bump в OBJ — часто карта нормалей; серую карту высот как нормали брать нельзя
      aiString s; if (m->GetTextureCount(aiTextureType_HEIGHT) && m->GetTexture(aiTextureType_HEIGHT, 0, &s) == AI_SUCCESS) { std::string l = lower(s.C_Str());
        if (l.find("norm") != std::string::npos || l.find("nrm") != std::string::npos || l.find("_n.") != std::string::npos || l.find("-n.") != std::string::npos) tNorm = image(s.C_Str()); } }
    int tEm = texOf(m, {aiTextureType_EMISSION_COLOR, aiTextureType_EMISSIVE});
    int tAO = texOf(m, {aiTextureType_AMBIENT_OCCLUSION, aiTextureType_LIGHTMAP});
    int tMR = texOf(m, {aiTextureType_GLTF_METALLIC_ROUGHNESS}); if (tMR < 0) tMR = mrFromSeparate(m);
    if (tMR >= 0) { if (!hasM && m->GetTextureCount(aiTextureType_METALNESS)) metal = 1; if (!hasR && m->GetTextureCount(aiTextureType_DIFFUSE_ROUGHNESS)) rough = 1; }
    bool opacityTex = m->GetTextureCount(aiTextureType_OPACITY) > 0;
    std::string s = "{\"name\":" + jstr(nm.C_Str()) + ",\"pbrMetallicRoughness\":{\"baseColorFactor\":[" + jf(base.r) + "," + jf(base.g) + "," + jf(base.b) + "," + jf(base.a * opacity) + "]";
    s += ",\"metallicFactor\":" + jf(metal) + ",\"roughnessFactor\":" + jf(rough);
    if (tBase >= 0) s += ",\"baseColorTexture\":{\"index\":" + std::to_string(tBase) + "}";
    if (tMR >= 0) s += ",\"metallicRoughnessTexture\":{\"index\":" + std::to_string(tMR) + "}";
    s += "}";
    if (tNorm >= 0) s += ",\"normalTexture\":{\"index\":" + std::to_string(tNorm) + "}";
    if (tAO >= 0) s += ",\"occlusionTexture\":{\"index\":" + std::to_string(tAO) + "}";
    if (tEm >= 0 || em.r + em.g + em.b > 0) { aiColor3D e = tEm >= 0 && em.r + em.g + em.b <= 0 ? aiColor3D(1, 1, 1) : em; s += ",\"emissiveFactor\":[" + jf(std::min(e.r * emI, 1.f)) + "," + jf(std::min(e.g * emI, 1.f)) + "," + jf(std::min(e.b * emI, 1.f)) + "]"; }
    if (tEm >= 0) s += ",\"emissiveTexture\":{\"index\":" + std::to_string(tEm) + "}";
    if (base.a * opacity < .99f) s += ",\"alphaMode\":\"BLEND\"";
    else if (opacityTex || (tBase >= 0 && imgAlpha[tBase])) s += ",\"alphaMode\":\"MASK\",\"alphaCutoff\":0.5";
    if (two) s += ",\"doubleSided\":true";
    g.materials.push_back(s + "}"); matTextured.push_back(tBase >= 0); matAnyTex.push_back(tBase >= 0 || tNorm >= 0 || tEm >= 0 || tAO >= 0 || tMR >= 0);
  }

  // ---- меш → примитив; skin — для скелетных мешей (кости → суставы скина) ----
  std::string prim(const aiMesh* me, std::vector<int>* joints, std::vector<aiMatrix4x4>* ibm) {
    size_t nv = me->mNumVertices; std::vector<float> P(nv * 3), N, T, C; std::vector<uint32_t> I;
    for (size_t i = 0; i < nv; i++) { P[i * 3] = me->mVertices[i].x; P[i * 3 + 1] = me->mVertices[i].y; P[i * 3 + 2] = me->mVertices[i].z; }
    if (me->mNormals) { N.resize(nv * 3); for (size_t i = 0; i < nv; i++) { aiVector3D n = me->mNormals[i]; float l = n.Length(); if (!(l > 1e-12f)) n = aiVector3D(0, 1, 0); else n /= l; N[i * 3] = n.x; N[i * 3 + 1] = n.y; N[i * 3 + 2] = n.z; } }
    if (me->mTextureCoords[0]) { T.resize(nv * 2); for (size_t i = 0; i < nv; i++) { T[i * 2] = me->mTextureCoords[0][i].x; T[i * 2 + 1] = me->mTextureCoords[0][i].y; } }
    // цвет вершин — только без текстуры цвета и если он не сплошь чёрный (в FBX слой цвета часто служебный)
    if (me->mColors[0] && !(me->mMaterialIndex < matTextured.size() && matTextured[me->mMaterialIndex])) {
      float sum = 0; for (size_t i = 0; i < nv; i++) sum += me->mColors[0][i].r + me->mColors[0][i].g + me->mColors[0][i].b;
      if (sum > nv * .03f) { C.resize(nv * 4); for (size_t i = 0; i < nv; i++) { const aiColor4D& c = me->mColors[0][i]; C[i * 4] = std::clamp(c.r, 0.f, 1.f); C[i * 4 + 1] = std::clamp(c.g, 0.f, 1.f); C[i * 4 + 2] = std::clamp(c.b, 0.f, 1.f); C[i * 4 + 3] = std::clamp(c.a, 0.f, 1.f); } }
    }
    for (unsigned f = 0; f < me->mNumFaces; f++) { const aiFace& F = me->mFaces[f]; if (F.mNumIndices != 3) continue;
      if (F.mIndices[0] >= nv || F.mIndices[1] >= nv || F.mIndices[2] >= nv) continue; I.insert(I.end(), F.mIndices, F.mIndices + 3); }
    if (I.empty()) return "";
    std::string a = "{\"attributes\":{\"POSITION\":" + std::to_string(g.floats(P, 3, "VEC3", 34962, true));
    if (!N.empty()) a += ",\"NORMAL\":" + std::to_string(g.floats(N, 3, "VEC3", 34962));
    if (T.empty() && me->mMaterialIndex < matAnyTex.size() && matAnyTex[me->mMaterialIndex]) T.assign(nv * 2, 0.f);   // текстура без UV: нули (по стандарту нужен TEXCOORD_0)
    if (!T.empty()) a += ",\"TEXCOORD_0\":" + std::to_string(g.floats(T, 2, "VEC2", 34962));
    if (!C.empty()) a += ",\"COLOR_0\":" + std::to_string(g.floats(C, 4, "VEC4", 34962));
    if (joints && me->mNumBones) {
      std::vector<uint16_t> J(nv * 4, 0); std::vector<float> W(nv * 4, 0);
      for (unsigned b = 0; b < me->mNumBones; b++) { const aiBone* bo = me->mBones[b]; auto it = nodeIdx.find(bo->mName.C_Str());
        int ji = (int)joints->size(); joints->push_back(it != nodeIdx.end() ? it->second : -1); ibm->push_back(bo->mOffsetMatrix);
        for (unsigned k = 0; k < bo->mNumWeights; k++) { unsigned v = bo->mWeights[k].mVertexId; float w = bo->mWeights[k].mWeight; if (v >= nv || !(w > 0)) continue;
          int slot = 0; for (int s = 1; s < 4; s++) if (W[v * 4 + s] < W[v * 4 + slot]) slot = s;   // четыре самых весомых
          if (w > W[v * 4 + slot]) { W[v * 4 + slot] = w; J[v * 4 + slot] = (uint16_t)ji; } } }
      for (size_t v = 0; v < nv; v++) { float s = W[v * 4] + W[v * 4 + 1] + W[v * 4 + 2] + W[v * 4 + 3]; if (s <= 0) { W[v * 4] = 1; J[v * 4] = 0; s = 1; } for (int k = 0; k < 4; k++) W[v * 4 + k] /= s; }
      int vj = g.view(J.data(), J.size() * 2, 34962); a += ",\"JOINTS_0\":" + std::to_string(g.acc(vj, 5123, nv, "VEC4"));
      a += ",\"WEIGHTS_0\":" + std::to_string(g.floats(W, 4, "VEC4", 34962));
    }
    int vi = g.view(I.data(), I.size() * 4, 34963);
    a += "},\"indices\":" + std::to_string(g.acc(vi, 5125, I.size(), "SCALAR"));
    if (me->mMaterialIndex < g.materials.size()) a += ",\"material\":" + std::to_string(me->mMaterialIndex);
    return a + "}";
  }

  // ---- узлы ----
  std::vector<const aiNode*> flat; std::vector<int> parentOf;
  void collect(const aiNode* n, int parent) { int me = (int)flat.size(); flat.push_back(n); parentOf.push_back(parent); nodeIdx.emplace(n->mName.C_Str(), me); for (unsigned c = 0; c < n->mNumChildren; c++) collect(n->mChildren[c], me); }
  static std::string trs(const aiMatrix4x4& m) {
    aiVector3D s, t; aiQuaternion r; m.Decompose(s, r, t); r.Normalize();
    return ",\"translation\":[" + jf(t.x) + "," + jf(t.y) + "," + jf(t.z) + "],\"rotation\":[" + jf(r.x) + "," + jf(r.y) + "," + jf(r.z) + "," + jf(r.w) + "],\"scale\":[" + jf(s.x) + "," + jf(s.y) + "," + jf(s.z) + "]";
  }

  bool run(std::string& err, std::string* info) {
    for (unsigned i = 0; i < sc->mNumMaterials; i++) material(sc->mMaterials[i]);
    collect(sc->mRootNode, -1);
    const int nBase = (int)flat.size();
    std::vector<std::vector<int>> kids(nBase); for (int i = 1; i < nBase; i++) kids[parentOf[i]].push_back(i);
    std::vector<std::string> extraNodes;   // скелетные меши: отдельный узел на меш (у каждого свой скин)
    std::map<std::vector<unsigned>, int> meshCache; std::vector<int> nodeMesh(nBase, -1);
    size_t tris = 0, skinned = 0;
    for (int i = 0; i < nBase; i++) {
      const aiNode* n = flat[i]; std::vector<unsigned> plain;
      for (unsigned k = 0; k < n->mNumMeshes; k++) { unsigned mi = n->mMeshes[k]; if (mi >= sc->mNumMeshes) continue; const aiMesh* me = sc->mMeshes[mi];
        if (!(me->mPrimitiveTypes & aiPrimitiveType_TRIANGLE)) continue;
        tris += me->mNumFaces;
        if (!me->mNumBones) { plain.push_back(mi); continue; }
        std::vector<int> joints; std::vector<aiMatrix4x4> ibm; std::string p = prim(me, &joints, &ibm); if (p.empty()) continue;
        bool ok = true; for (int j : joints) if (j < 0) ok = false;
        g.meshes.push_back("{\"name\":" + jstr(me->mName.C_Str()) + ",\"primitives\":[" + p + "]}");
        std::string node = "{\"name\":" + jstr(std::string(me->mName.length ? me->mName.C_Str() : "mesh") + "_skin") + ",\"mesh\":" + std::to_string(g.meshes.size() - 1);
        if (ok && !joints.empty()) {
          std::vector<float> M; for (auto& m : ibm) { aiMatrix4x4 t = m; t.d1 = t.d2 = t.d3 = 0; t.d4 = 1; t.Transpose(); const float* f = &t.a1; M.insert(M.end(), f, f + 16); }
          int ia = g.floats(M, 16, "MAT4");
          std::string js; for (size_t j = 0; j < joints.size(); j++) js += (j ? "," : "") + std::to_string(joints[j]);
          g.skins.push_back("{\"inverseBindMatrices\":" + std::to_string(ia) + ",\"joints\":[" + js + "]}");
          node += ",\"skin\":" + std::to_string(g.skins.size() - 1); skinned++;
        }
        extraNodes.push_back(node + "}"); kids[i].push_back(nBase + (int)extraNodes.size() - 1);
      }
      if (plain.empty()) continue;
      auto it = meshCache.find(plain); if (it != meshCache.end()) { nodeMesh[i] = it->second; continue; }
      std::string ps; for (unsigned mi : plain) { std::string p = prim(sc->mMeshes[mi], nullptr, nullptr); if (p.empty()) continue; if (!ps.empty()) ps += ","; ps += p; }
      if (ps.empty()) continue;
      g.meshes.push_back("{\"name\":" + jstr(n->mName.C_Str()) + ",\"primitives\":[" + ps + "]}");
      nodeMesh[i] = meshCache[plain] = (int)g.meshes.size() - 1;
    }
    if (g.meshes.empty()) { err = "в файле нет треугольников (только точки, линии или пусто)"; return false; }
    for (int i = 0; i < nBase; i++) {
      std::string s = "{\"name\":" + jstr(flat[i]->mName.C_Str()) + trs(flat[i]->mTransformation);
      if (nodeMesh[i] >= 0) s += ",\"mesh\":" + std::to_string(nodeMesh[i]);
      if (!kids[i].empty()) { s += ",\"children\":["; for (size_t k = 0; k < kids[i].size(); k++) s += (k ? "," : "") + std::to_string(kids[i][k]); s += "]"; }
      g.nodes.push_back(s + "}");
    }
    for (auto& e : extraNodes) g.nodes.push_back(e);
    // ---- анимации ----
    for (unsigned ai = 0; ai < sc->mNumAnimations; ai++) {
      const aiAnimation* A = sc->mAnimations[ai]; double tps = A->mTicksPerSecond > 0 ? A->mTicksPerSecond : 25.0;
      std::vector<std::string> samplers, channels;
      for (unsigned c = 0; c < A->mNumChannels; c++) {
        const aiNodeAnim* ch = A->mChannels[c]; auto it = nodeIdx.find(ch->mNodeName.C_Str()); if (it == nodeIdx.end()) continue;
        auto chan = [&](unsigned nk, auto getT, int nc, auto getV, const char* pathName, bool step) {
          if (!nk) return; std::vector<float> t, v; double last = -1e30;
          for (unsigned k = 0; k < nk; k++) { double tt = getT(k) / tps; if (tt <= last) continue; last = tt; t.push_back((float)tt); float o[4]; getV(k, o); v.insert(v.end(), o, o + nc); }
          int in = g.floats(t, 1, "SCALAR", 0, true), out = g.floats(v, nc, nc == 4 ? "VEC4" : "VEC3");
          samplers.push_back("{\"input\":" + std::to_string(in) + ",\"output\":" + std::to_string(out) + ",\"interpolation\":\"" + (step ? "STEP" : "LINEAR") + "\"}");
          channels.push_back("{\"sampler\":" + std::to_string(samplers.size() - 1) + ",\"target\":{\"node\":" + std::to_string(it->second) + ",\"path\":\"" + pathName + "\"}}");
        };
        chan(ch->mNumPositionKeys, [&](unsigned k) { return ch->mPositionKeys[k].mTime; }, 3, [&](unsigned k, float* o) { auto& x = ch->mPositionKeys[k].mValue; o[0] = x.x; o[1] = x.y; o[2] = x.z; }, "translation", ch->mNumPositionKeys && ch->mPositionKeys[0].mInterpolation == aiAnimInterpolation_Step);
        chan(ch->mNumRotationKeys, [&](unsigned k) { return ch->mRotationKeys[k].mTime; }, 4, [&](unsigned k, float* o) { auto x = ch->mRotationKeys[k].mValue; x.Normalize(); o[0] = x.x; o[1] = x.y; o[2] = x.z; o[3] = x.w; }, "rotation", ch->mNumRotationKeys && ch->mRotationKeys[0].mInterpolation == aiAnimInterpolation_Step);
        chan(ch->mNumScalingKeys, [&](unsigned k) { return ch->mScalingKeys[k].mTime; }, 3, [&](unsigned k, float* o) { auto& x = ch->mScalingKeys[k].mValue; o[0] = x.x; o[1] = x.y; o[2] = x.z; }, "scale", ch->mNumScalingKeys && ch->mScalingKeys[0].mInterpolation == aiAnimInterpolation_Step);
      }
      if (channels.empty()) continue;
      std::string name = A->mName.length ? A->mName.C_Str() : "anim" + std::to_string(ai);
      g.anims.push_back("{\"name\":" + jstr(name) + ",\"samplers\":" + Glb::list(samplers) + ",\"channels\":" + Glb::list(channels) + "}");
    }
    if (info) { char b[256]; snprintf(b, sizeof b, "треугольников %zu, мешей %u (со скелетом %zu), материалов %u, текстур %d, анимаций %zu", tris, sc->mNumMeshes, skinned, sc->mNumMaterials, nTexOk, g.anims.size()); *info = b;
      if (!missing.empty()) { *info += "; не найдены текстуры:"; for (size_t i = 0; i < missing.size() && i < 6; i++) *info += " " + missing[i]; if (missing.size() > 6) *info += " …"; } }
    return true;
  }
};
// форматы, где «вверх» — ось Z (САПР, 3D-печать, 3ds Max, Blender); Assimp их не поворачивает
bool zUp(const std::string& e) { return e == ".3ds" || e == ".cob" || e == ".scn" || e == ".stl" || e == ".3mf" || e == ".amf" || e == ".blend" || e == ".dxf" || e == ".ifc" || e == ".ifczip" || e == ".max"; }
std::mutex s_lock;   // Assimp::Importer на поток свой, но кэш расширений и журнал — общие; модели грузятся по одной
}  // namespace

bool isForeign(const std::string& path) { return formats().ext.count(fs::ext(path)) > 0; }
const std::string& patterns() { return formats().pat; }
const std::string& formatNames() { return formats().names; }

bool toGlb(const std::string& path, const std::vector<uint8_t>& bytes, std::vector<uint8_t>& glb, std::string& err, std::string* info, const Opt& opt) {
  std::lock_guard<std::mutex> lk(s_lock);
  try {
    Assimp::Importer im; auto* io = new FsIO; io->mainPath = FsIO::norm(path.c_str()); io->mainBytes = &bytes; io->deps = opt.deps; im.SetIOHandler(io);
    im.SetPropertyInteger(AI_CONFIG_PP_SBP_REMOVE, aiPrimitiveType_POINT | aiPrimitiveType_LINE);
    im.SetPropertyBool(AI_CONFIG_IMPORT_FBX_PRESERVE_PIVOTS, false);
    im.SetPropertyInteger(AI_CONFIG_PP_SBBC_MAX_BONES, 255);
    im.SetPropertyInteger(AI_CONFIG_PP_LBW_MAX_WEIGHTS, 4);
    im.SetPropertyFloat(AI_CONFIG_PP_GSN_MAX_SMOOTHING_ANGLE, 80.f);
    unsigned flags = aiProcess_Triangulate | aiProcess_JoinIdenticalVertices | aiProcess_GenSmoothNormals | aiProcess_SortByPType | aiProcess_LimitBoneWeights |
                     aiProcess_SplitByBoneCount | aiProcess_ValidateDataStructure | aiProcess_FlipUVs | aiProcess_FindInvalidData | aiProcess_GenUVCoords |
                     aiProcess_TransformUVCoords | aiProcess_ImproveCacheLocality | aiProcess_FindDegenerates;
    const aiScene* sc = im.ReadFile(io->mainPath, flags);
    if (!sc || !sc->mRootNode) { err = im.GetErrorString(); if (err.empty()) err = "Assimp не прочитал файл"; return false; }
    if (fs::ext(path) == ".fbx") {   // FBX: Assimp умножает корень на UnitScaleFactor (сантиметров в единице) — итог в сантиметрах; движку нужны метры
      aiMatrix4x4 k; aiMatrix4x4::Scaling(aiVector3D(.01f, .01f, .01f), k); const_cast<aiNode*>(sc->mRootNode)->mTransformation = k * sc->mRootNode->mTransformation; }
    if (zUp(fs::ext(path))) { aiMatrix4x4 r; aiMatrix4x4::RotationX(-1.57079632679f, r); const_cast<aiNode*>(sc->mRootNode)->mTransformation = r * sc->mRootNode->mTransformation; }
    Conv c; c.sc = sc; c.path = path; c.dir = fs::parent(io->mainPath); c.opt = opt;
    if (!c.run(err, info)) return false;
    glb = c.g.finish(0);
    return true;
  } catch (const std::bad_alloc&) { err = "не хватило памяти"; }
  catch (const std::exception& e) { err = e.what(); }
  return false;
}
}  // namespace imp
