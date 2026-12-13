// Quanta: модели других форматов через Assimp — FBX, OBJ, DAE, 3DS, BLEND, STL, PLY, X, 3MF, LWO, MD2/MD3/MD5, IFC, …
// Сцена переводится в GLB в памяти (меши, материалы, текстуры, узлы, скелеты, анимации) и грузится как обычный .glb.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace imp {
// файл модели, который читает Assimp (а не cgltf/.vzm/.nsub), — по расширению
bool isForeign(const std::string& path);
// расширения для диалогов: "*.fbx *.obj …"
const std::string& patterns();
// короткий список для подсказок: "FBX, OBJ, DAE, 3DS, BLEND, …"
const std::string& formatNames();
struct Opt {
  bool pngImages = false;                       // все картинки — PNG/JPEG (для .glb, который откроют другие программы)
  std::vector<std::string>* deps = nullptr;     // сюда — все файлы, которые понадобились (материалы, текстуры, .bin)
};
// путь — для поиска соседних файлов (.mtl, текстуры); bytes — содержимое самого файла
bool toGlb(const std::string& path, const std::vector<uint8_t>& bytes, std::vector<uint8_t>& glb, std::string& err, std::string* info = nullptr, const Opt& opt = {});
}
