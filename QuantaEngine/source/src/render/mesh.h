// Процедурные сетки (как PrimitiveMesh в Godot) и кэш сеток на видеокарте
#pragma once
#include "model.h"
#include "cluster.h"
#include <memory>
#include <string>
#include <vector>
#include <functional>

struct MeshData { std::vector<Vertex> v; std::vector<uint32_t> i; AABB box; };
struct GpuMesh {
  gpu::Buffer buf; VkDeviceSize iOff = 0; uint32_t count = 0; AABB box;
  std::vector<vec3> pos; std::vector<uint32_t> idx;   // для выбора мышью и столкновений
  std::shared_ptr<bvh::Tree> tree;   // BVH по pos/idx для лучей (строится при первом луче)
  uint64_t lastUse = 0;
  std::shared_ptr<clu::Mesh> clu;   // кластерная геометрия (тяжёлые сетки): индексы в буфере — кластеры всех уровней и срезы
};
namespace meshes {
MeshData box(vec3 size, int subX = 0, int subY = 0, int subZ = 0);
MeshData sphere(float radius, float height, int radial, int rings, bool hemisphere = false);
MeshData capsule(float radius, float height, int radial, int rings);
MeshData cylinder(float top, float bottom, float height, int radial, int rings, bool capTop = true, bool capBottom = true);
MeshData plane(vec2 size, int subW = 0, int subD = 0);
MeshData quad(vec2 size);
MeshData prism(float leftToRight, vec3 size);
MeshData torus(float inner, float outer, int rings, int ringSeg);
MeshData stairs(vec3 size, int steps);                          // лестница: ступени поднимаются к −Z
MeshData tube(float inner, float outer, float height, int radial);   // труба: полый цилиндр
MeshData arch(vec3 size, float thickness, int radial);          // арка: проём с полукруглым верхом
// сетка по ключу (параметры → строка); генератор вызывается один раз
// clusters — строить кластерную геометрию, если треугольников не меньше clu::MINTRI
GpuMesh* get(const std::string& key, const std::function<MeshData()>& gen, bool clusters = false);
GpuMesh* upload(const MeshData& d, bool clusters = false);   // без кэша (владелец — вызывающий; удалить через release)
MeshData rock(vec3 size, int detail, int seed, float roughness);   // скала: шум на икосфере (detail 1..9: 20·4^detail треугольников)
bool clustersEnabled(); void setClustersEnabled(bool on);   // выключено — тяжёлые сетки грузятся обычным способом
std::shared_ptr<clu::Mesh> buildClusters(const std::vector<Vertex>& V, const std::vector<uint32_t>& I);   // nullptr — мала или не вышло
void release(GpuMesh* m);
int collect();                         // выгрузить давно не нужные (возвращает, сколько выгружено)
uint64_t frameNo();
void nextFrame();
}
