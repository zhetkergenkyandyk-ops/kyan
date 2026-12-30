// Текстуры и геометрия поверх Vulkan.
// Текстура — индекс в bindless-массиве (0 — белая). Геометрия всех моделей — в больших общих буферах с адресами (растр + лучи).
#pragma once
#include "vk.h"
#include <string>
#include <vector>
#include "../core/math.h"

typedef uint32_t GLuint; typedef unsigned GLenum;
#define GL_REPEAT 0x2901
#define GL_CLAMP_TO_EDGE 0x812F

GLuint texFromRGBA(const uint8_t* rgba, int w, int h, bool srgb, bool mips = true, GLenum wrap = GL_REPEAT);
extern int texMaxSize;   // крупнее этого текстуры с мип-уровнями уменьшаются при загрузке (0 — как есть)
GLuint texFromFile(const std::string& path, bool srgb, int* ow = nullptr, int* oh = nullptr);
GLuint texFromMips(const std::vector<std::vector<uint8_t>>& levels, int w, int h, bool srgb, GLenum wrap = GL_REPEAT);   // мипы готовы заранее (RGBA8, от большего к меньшему)
gpu::Image* texImage(GLuint id);

struct GeoAlloc { VkBuffer buf = VK_NULL_HANDLE; VkDeviceSize off = 0; VkDeviceAddress addr = 0; gpu::Buffer* owner = nullptr; };
GeoAlloc geoAlloc(VkDeviceSize n);                          // кусок общего буфера геометрии (выравнивание 256)
void geoUpload(const GeoAlloc& a, const void* data, size_t n);
