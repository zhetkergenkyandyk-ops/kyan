// реализации однофайловых библиотек
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#define CGLTF_IMPLEMENTATION
#include <cgltf.h>
// WebP (текстуры в .vzm): simplewebp — однофайловый декодер (BSD-3 + патентная лицензия WebM, текст — в конце файла)
#define SIMPLEWEBP_DISABLE_STDIO
#define SIMPLEWEBP_IMPLEMENTATION
#include <simplewebp.h>
// deflate с динамическими таблицами Хаффмана для .nsub (stb_image_write умеет только фиксированные — файлы на четверть больше)
#define SDEFL_IMPLEMENTATION
#include <sdefl.h>
