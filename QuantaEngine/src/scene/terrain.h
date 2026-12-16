// Quanta: ландшафт (Terrain3D) — карта высот и карта четырёх слоёв, генератор рельефа (холмы, горы, остров, озеро, плато) с эрозией,
// куски 64×64 клетки с четырьмя уровнями детализации по расстоянию и «юбками» против щелей между ними, файл .terrain (сжатый),
// кисти с отменой (ревизии данных: в сцене хранится data_rev, история правок — в памяти), высота и лучи для физики,
// травы и деревьев (они садятся на рельеф).
// Данные общие у всех узлов с одним data_id: игра, запущенная из редактора, видит правки сразу, без сохранения.
// Нетронутый кистями рельеф (ревизия 0) — это просто результат генератора: файла не нужно, он строится заново по параметрам.
#pragma once
#include "node.h"
#include "../render/renderer.h"
#include <memory>
#include <string>
#include <vector>

namespace terrain {
constexpr int CHUNK = 64;       // клеток в куске по стороне
constexpr int NLOD = 4;         // уровни детализации куска: шаг 1, 2, 4, 8 клеток
constexpr int NLAYER = 4;       // слоёв покраски

struct Gen {                    // параметры генератора: нетронутый рельеф (ревизия 0) — их функция
  int type = 0, n = 513, seed = 1; float height = 40, size = 256, rough = .5f, erosion = .5f;
  bool operator==(const Gen& o) const { return type == o.type && n == o.n && seed == o.seed && height == o.height && size == o.size && rough == o.rough && erosion == o.erosion; }
  bool operator!=(const Gen& o) const { return !(*this == o); }
  bool sameShape(const Gen& o) const { return type == o.type && n == o.n && seed == o.seed && rough == o.rough && erosion == o.erosion; }   // отличаются только масштабы
};
struct Gpu;                     // сетки кусков на видеокарте (внутреннее)
struct Step;                    // шаг истории правок (внутреннее)
struct Data {
  int n = 0; float size = 256;                     // вершин по стороне (2^k+1); сторона, м
  std::vector<float> h;                            // высоты, м (строки по Z)
  std::vector<uint32_t> splat;                     // веса слоёв в вершине: байты 0..3 — слои 1..4, сумма 255
  float minH = 0, maxH = 0;
  uint32_t rev = 0, ver = 1, gver = 1;             // rev — ревизия правок (0 — как дал генератор gen); ver — любое изменение; gver — «земля» для травы и деревьев
  Gen gen;
  std::vector<uint32_t> chunkVer;                  // версия каждого куска (растёт при правке куска)
  std::vector<float> chunkLo, chunkHi;             // наименьшая и наибольшая высота куска
  std::string key, file;                           // ключ в реестре; путь к файлу (абсолютный), если данные записаны
  bool dirty = false;                              // файл устарел (или его нет, а рельеф правили)
  uint64_t lastUse = 0, owner = 0;                 // owner — serial узла, который ведёт данные (редактор); только он перестраивает рельеф по параметрам
  std::shared_ptr<Gpu> gpu;
  std::vector<std::shared_ptr<Step>> hist; size_t histBytes = 0;
  float cell() const { return n > 1 ? size / (float)(n - 1) : 1.f; }
  int chunks() const { return n > 1 ? (n - 1) / CHUNK : 0; }
  float at(int x, int z) const { return h[(size_t)clampi(z, 0, n - 1) * n + (size_t)clampi(x, 0, n - 1)]; }
  float height(float x, float z) const;            // координаты узла, м — как у сетки (два треугольника на клетку)
  vec3 normal(float x, float z) const;             // гладкая нормаль (по соседним высотам)
  vec4 weights(float x, float z) const;            // веса слоёв 0..1 в точке
  bool inside(float x, float z) const { float hs = size * .5f; return x >= -hs && x <= hs && z >= -hs && z <= hs; }
  bool ray(vec3 o, vec3 d, float maxT, float& t, vec3* nrm) const;   // луч в координатах узла (d — не обязательно единичный)
  void touch(int x0, int z0, int x1, int z1);      // правка в прямоугольнике вершин: версии кусков, границы высот
  void bounds();                                   // пересчитать minH/maxH и границы кусков
  void allStale();                                 // все куски устарели (сменились размер или сетка)
};
bool isTerrain(const Node* n);
std::shared_ptr<Data> dataOf(const Node* n);       // данные узла: из памяти, из файла или от генератора
std::shared_ptr<Data> findData(const Node* n);     // только если уже есть в памяти
Gen genOf(const Node* n);
AABB localBox(const Node* n);
rnd::Material material(const Node* n);             // материал слоёв (упакован в поля Material, вид 2 — ландшафт)
// рисунки кусков: детализация — по расстоянию до view (камера)
void draws(Node* n, const mat4& G, const mat4& prevG, vec3 view, const rnd::Material& mat, bool castShadow, std::vector<rnd::Draw>& out, std::vector<Node*>& outNodes);
bool raycast(const Node* n, const mat4& G, vec3 ro, vec3 rd, float maxT, float& t, vec3* nrm = nullptr);   // мир (t — в единицах rd)
// ландшафты сцены для травы и деревьев: находятся перед сбором кадра
void beginScene(Node* root);
// высота рельефа под точкой мира (мир); grass — вес слоя 1 («трава») в этой точке
bool groundAt(const Node* root, vec3 wp, float& h, vec3* nrm = nullptr, float* grass = nullptr);
bool anyIn(const Node* root);
uint32_t groundGen();                              // меняется, когда рельеф правят (по окончании мазка) или ландшафт сдвигают
void tick();                                       // раз в кадр: уборка данных и списков сцен
// редактор: сохранение сцены, отмена/повтор, копии узлов
int saveAll(Node* root, const std::string& sceneAbs);   // записать изменённые данные ландшафтов сцены (перед сохранением сцены); вернёт число файлов
void sceneLoaded(Node* root);                      // сцена загружена или восстановлена отменой: данные → ревизии узлов (data_rev)
void syncRev(Node* n);
void makeUnique(Node* n);                          // копия узла (Ctrl+D, вставка): свои данные, а не общие с оригиналом
bool edited(const Node* n);                        // рельеф правили кистями (параметры генератора тогда не применяются сами)
// кисти (редактор)
enum Tool { RAISE, LOWER, SMOOTH, FLATTEN, NOISE, PAINT, NTOOL };
struct Brush { int tool = RAISE; float radius = 8, strength = .5f, falloff = .6f; int layer = 0; float target = 0; bool targetSet = false; };
void strokeBegin(Node* n);
void strokeApply(Node* n, vec3 local, Brush& b, float dt);   // local — точка в координатах узла
bool strokeEnd(Node* n);                           // true — рельеф изменился, узлу выставлен новый data_rev
bool regenerate(Node* n);                          // заново из генератора (правка: отменяется)
bool repaint(Node* n);                             // раскрасить слои по высоте и склонам заново (правка: отменяется)
const char* toolName(int t);
const char* toolTip(int t);
std::string layerTitle(const Node* n, int k);      // «Трава», «Скалы»… для кнопок покраски
vec3 layerColor(const Node* n, int k);             // средний цвет слоя (sRGB 0..1) — для кнопок
}
