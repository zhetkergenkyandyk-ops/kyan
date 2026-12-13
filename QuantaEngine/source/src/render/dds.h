// Картинки DDS → RGBA8 (malloc, освобождать free()): BC1–BC5, BC7, несжатые
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
namespace dds {
bool isDds(const uint8_t* p, size_t n);
uint8_t* decode(const uint8_t* p, size_t n, int* w, int* h, std::string* err = nullptr);
}
