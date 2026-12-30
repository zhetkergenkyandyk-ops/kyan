// Quanta: программные лучи (для видеокарт без RT-ядер — встроенные, старые, мобильные).
// Сетки читаются с видеокарты один раз (через несколько кадров после первого появления), по ним строится BVH на процессоре
// и кладётся в общий буфер (привязка 29). Каждый кадр — BVH экземпляров (привязка 25). Шейдеры — shaders/rt_sw.glsl.
#pragma once
#include "../gfx/vk.h"
#include "../core/math.h"
#include <vector>

namespace swrt {
struct Inst { mat4 M; uint32_t root = 0; uint32_t custom = 0, mask = 0; bool alpha = false; AABB box; };   // box — сетки (в её пространстве)
// корень BLAS сетки (номер vec4 в общем буфере) или false — ещё не готова (копия запрошена, будет через несколько кадров)
// budget — сколько треугольников ещё можно запросить в этом кадре
bool blas(VkCommandBuffer c, uint64_t key, VkBuffer buf, VkDeviceSize vOff, uint32_t nv, uint32_t stride, VkDeviceSize iOff, uint32_t cnt,
          uint32_t& budget, uint32_t& root, AABB& box);
// верхний уровень кадра и привязки 25 и 29; false — пусто
bool top(const std::vector<Inst>& inst, gpu::Desc& topD, gpu::Desc& botD);
void tick(uint64_t frame);   // в начале кадра (номер кадра; повторный вызов в том же кадре — ничего): готовые копии → BVH; уборка давно не нужных сеток
void forget(VkBuffer b);     // буфер сетки удаляется
int meshes();                // сеток в буфере
size_t bytes();              // размер общего буфера
}
