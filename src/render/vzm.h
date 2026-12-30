// Quanta: модели .vzm (формат Volnorez) — C++-версия vzm-decoder.js.
// VZM3 — свой контейнер (данные после метки «/*VZDATA» в .js-подобном файле), VZM2 — zip.
// Геометрия: адаптивный двоичный арифметический кодер (как в LZMA), LZ поверх чисел, предсказание параллелограммом,
// нормали по геометрии. Картинки: VZI (вейвлет CDF 9/7), VZJ (ДКП 8×8), VZL (без потерь), WebP, поканальный WebP, PNG/JPEG.
// Отличия от JS-версии: проверка границ и размеров (битый файл — сообщение, а не мусор/зависание), нет повторного
// сжатия картинок в PNG при загрузке в движок, поканальные WebP-текстуры собираются без браузера, всё — нативный код.
#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace vzm {
// похоже ли на .vzm (zip или блок данных VZM3)
bool isVzm(const uint8_t* p, size_t n);
// .vzm → GLB в памяти.
//   pngImages = true  — все картинки перекодируются в PNG (обычный .glb для любых программ);
//   pngImages = false — свои форматы картинок остаются как есть: их раскодирует загрузчик моделей (decodeImage) параллельно.
bool toGlb(const uint8_t* p, size_t n, std::vector<uint8_t>& glb, std::string& err, bool pngImages);
// содержимое контейнера
struct Entry { std::string name; uint32_t size = 0, len = 0; int method = 0; };
bool list(const uint8_t* p, size_t n, std::vector<Entry>& out, std::string& err);
bool unpack(const uint8_t* p, size_t n, std::map<std::string, std::vector<uint8_t>>& files, std::string& err);
// картинка → RGBA8 (malloc, освобождать free()); nullptr — формат не распознан или данные испорчены.
// Понимает VZI2/VZJ1/VZL1, поканальный WebP («QPLN»), WebP и всё, что читает stb_image (PNG, JPEG, TGA, BMP...).
uint8_t* decodeImage(const uint8_t* p, size_t n, int* w, int* h, std::string* err = nullptr);
}
