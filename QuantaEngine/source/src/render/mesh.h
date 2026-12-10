// Процедурные сетки (как PrimitiveMesh в Godot) и кэш сеток на видеокарте
#pragma once
#include "model.h"
#include <string>
#include <vector>
#include <functional>

struct MeshData { std::vector<Vertex> v; std::vector<uint32_t> i; AABB box; };
struct GpuMesh {
  gpu::Buffer buf; VkDeviceSize iOff = 0; uint32_t count = 0; AABB box;
  std::vector<vec3> pos; std::vector<uint32_t> idx;   // для выбора мышью и столкновений
  uint64_t lastUse = 0;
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
// сетка по ключу (параметры → строка); генератор вызывается один раз
GpuMesh* get(const std::string& key, const std::function<MeshData()>& gen);
GpuMesh* upload(const MeshData& d);   // без кэша (владелец — вызывающий; удалить через release)
void release(GpuMesh* m);
int collect();                         // выгрузить давно не нужные (возвращает, сколько выгружено)
uint64_t frameNo();
void nextFrame();
}
