// Модели glTF 2.0 (GLB): меши, PBR-материалы, узлы, скелеты, анимации
#pragma once
#include <string>
#include <vector>
#include <memory>
#include <unordered_map>
#include "../gfx/res.h"
#include "cluster.h"
namespace bvh { struct Tree; }

struct Material {
  GLuint albedo = 0, normal = 0, mr = 0, emissive = 0, occl = 0;
  vec4 baseColor{1, 1, 1, 1}; vec3 emissiveF{0, 0, 0};
  float rough = .7f, metal = 0, normalScale = 1, alphaCut = .5f;
  bool mask = false, blend = false, doubleSided = false;
  int kind = 0;   // 0 обычный, 2 листва (просвечивает), 3 кожа, 4 ткань
  std::string name;
};
// «сплошная» модель убирает прозрачность, но эти материалы — вырезанные по альфе карточки: без выреза они станут квадратами
inline bool keepsCutout(const Material& m) {
  if (m.kind == 2 || m.kind == 5) return true;
  std::string s = m.name; for (auto& c : s) c = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
  for (const char* k : {"hair", "lash", "brow", "leaf", "foliage", "fur", "grass", "fence", "twig"}) if (s.find(k) != std::string::npos) return true;
  return false;
}
struct Vertex { float px = 0, py = 0, pz = 0, nx = 0, ny = 1, nz = 0, u = 0, v = 0; uint8_t j[4] = {0, 0, 0, 0}; uint8_t w[4] = {255, 0, 0, 0}; uint8_t col[4] = {255, 255, 255, 255}; };   // 44 байта
struct Prim {
  VkBuffer buf = VK_NULL_HANDLE; VkDeviceSize vOff = 0, iOff = 0; VkDeviceAddress vAddr = 0, iAddr = 0; uint32_t nVerts = 0;
  int count = 0; int mat = 0; bool skinned = false; AABB box;
  gpu::AS blas; int rtGeom = -1;   // ускоряющая структура (строится по требованию) и запись в таблице геометрии для лучей
  std::vector<vec3> cpuPos; std::vector<uint32_t> cpuIdx;   // для коллизий (по желанию)
  std::vector<Vertex> cpuVerts;                             // все вершины (только для «Авто-персонажа»)
  bool hasUV = false;                                       // есть развёртка (не все вершины в одной точке текстуры)
  std::shared_ptr<bvh::Tree> tree;   // BVH для лучей (строится при первом луче)
  std::shared_ptr<clu::Mesh> clu;   // кластерная геометрия (тяжёлые части без скелета)
};
struct MNode { std::string name; int parent = -1, mesh = -1, skin = -1; vec3 t{0, 0, 0}; quat r; vec3 s{1, 1, 1}; bool hasMatrix = false; mat4 matrix; std::vector<int> children; };
struct Skin { std::vector<int> joints; std::vector<mat4> ibm; };
struct Channel { int node; int path; std::vector<float> t; std::vector<float> v; int interp; };   // path 0 T, 1 R, 2 S; interp 0 linear, 1 step, 2 cubic
struct Anim { std::string name; float len = 0; std::vector<Channel> ch; };

struct Model {
  std::string name;
  std::vector<Prim> prims; std::vector<std::vector<int>> meshPrims;   // меш → примитивы
  std::vector<Material> mats; std::vector<MNode> nodes; std::vector<int> order;   // order — от корней к листьям
  std::vector<Skin> skins; std::vector<Anim> anims; std::unordered_map<std::string, int> nodeByName;
  AABB box;          // в позе покоя (глобально)
  std::vector<mat4> restGlobal;
  bool keepCPU = false;
  void computeGlobals(const std::vector<vec3>& T, const std::vector<quat>& R, const std::vector<vec3>& S, std::vector<mat4>& out) const;
  int findNode(const std::string& n) const { auto it = nodeByName.find(n); return it == nodeByName.end() ? -1 : it->second; }
  int findAnim(const std::string& n) const { for (size_t i = 0; i < anims.size(); i++) if (anims[i].name == n) return (int)i; return -1; }
};
// загрузка (кэш по пути); keepCPU — сохранить вершины для коллизий.
// Форматы: .glb/.gltf, .vzm (Volnorez, распаковка в C++), .nsub (поверхность с уровнями подразбиения),
// FBX, OBJ, DAE, 3DS, BLEND, STL, PLY, X, 3MF и ещё ~40 форматов через Assimp (render/import.h).
// keepVerts — сохранить вершины целиком (для расстановки костей); такая копия не берётся из общего кэша
std::shared_ptr<Model> loadModel(const std::string& path, bool keepCPU = false, bool keepVerts = false);
// файл модели, которую понимает loadModel (по расширению)
bool isModelFile(const std::string& path);
// расширения моделей для диалогов выбора файла ("*.glb *.gltf *.vzm *.nsub")
const char* modelFilePatterns();
// данные аксессора glTF целиком внутри буфера (cgltf_accessor_read_* границ не проверяет)
struct cgltf_accessor;
bool gltfAccessorOK(const cgltf_accessor* a);
void sampleChannel(const Channel& c, float t, float* out);
// единичные текстуры по умолчанию
GLuint whiteTex(); GLuint flatNormalTex(); GLuint defaultMRTex(); GLuint blackTex();
