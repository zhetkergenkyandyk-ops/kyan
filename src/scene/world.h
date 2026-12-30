// Сцена → то, что рисует рендер: сетки, материалы, свет, окружение; текстуры и модели проекта; выбор лучом
#pragma once
#include <unordered_map>
#include <cstring>
#include "node.h"
#include <functional>
#include "../render/renderer.h"

namespace world {
struct Frame {
  std::vector<rnd::Draw> draws; std::vector<Node*> drawNodes;   // drawNodes[i] — узел draws[i]
  // первые meshN рисунков — сетки сцены на постоянных местах: неподвижное не собирается заново. slotId — номер содержимого места: тот же номер — тот же рисунок
  std::vector<uint64_t> slotId; size_t meshN = 0, meshCur = 0; uint64_t tick = 0, prevTick = 0; size_t busy = 0;   // busy — сколько встретилось такого, что надо обходить каждый кадр
  std::vector<mat4> bones; std::vector<std::pair<uint32_t, uint32_t>> boneFix;   // кости скелетов кадра; (рисунок → смещение) до привязки указателей
  std::vector<rnd::Light> lights; rnd::Sun sun; rnd::Env env;
  std::vector<rnd::Emitter> emitters;                    // частицы на видеокарте (GPUParticles3D)
  bool hasSun = false, hasEnv = false; Node* camera = nullptr; Node* firstCamera = nullptr;
  mat4 cameraG;                                          // матрица камеры такой, какой её нарисовали (со сглаживанием физики)
  // сглаживание физики (игра): local узлов между двумя шагами физики — вместо их настоящего local (только для рисования)
  const std::unordered_map<const Node*, mat4>* interp = nullptr;
  double gameTime = -1;                                  // игра: время игры (пауза и замедление останавливают и «Авто-персонажа»)
  vec3 eye; float eyePx = 0, posePx = 0; int poses = 8;  // толпа: взгляд прошлого кадра, точек на метр в метре от него; персонажи мельче posePx делят poses готовых фаз шага
  vec3 viewPos; bool viewKnown = false;                  // откуда смотрят (вьюпорт редактора): детализация ландшафта; иначе — камера сцены
};
struct Preview {                                         // солнце и окружение предпросмотра (если в сцене их нет)
  bool sun = true, env = true;
  float sunAlt = 60, sunAz = 150, sunEnergy = 1; vec3 sunColor{1, 1, 1}; bool sunShadows = true; float shadowDist = 100;
  int sky = 1; int tonemap = 4; float exposure = 1, white = 6; bool glow = true, ssao = true, ssr = false, fog = false, autoExposure = false, volumetric = false, clouds = false, ssil = false; float fogDensity = .01f;
  int rt = 0;   // трассировка лучей: 0 выкл, 1 тени, 2 всё
};
void collect(Node* root, Frame& out, const Preview* preview);
rnd::Env envFrom(const Node* we);
uint32_t texture(const std::string& res, bool srgb);
void textureSize(const std::string& res, int& w, int& h);   // размер загруженной текстуры (0 — не загружена)   // кэш, перезагрузка при изменении файла
GpuMesh* meshOf(const Node* n);                         // процедурная сетка (или nullptr)
AABB localBox(const Node* n);                           // границы сетки/формы в своих координатах
AABB worldBox(const Node* n);
enum RayMode { RAY_ALL = 0, RAY_HELPERS = 1 };   // RAY_HELPERS — только то, чего нет в буфере номеров рисунков: значки света/камер/меток и формы столкновений
bool raycast(Node* root, vec3 ro, vec3 rd, Node** hit, float* t, bool editor, const std::function<bool(const Node*)>& skip = nullptr, int mode = RAY_ALL);   // skip — пропустить узел (и его ветку)
bool rayTri(vec3 ro, vec3 rd, vec3 a, vec3 b, vec3 c, float& t);
void triangles(const Node* meshInstance, std::vector<vec3>& out);   // треугольники сетки в своих координатах (по 3 точки)
void tick();                                            // раз в кадр: проверка изменённых файлов
// повтор (Array3D) и разброс (Scatter3D): места копий детей в координатах узла (root — для посадки на ландшафт)
void copyLayout(const Node* n, const Node* root, std::vector<mat4>& out);
// путь (Path3D): ломаная через дочерние метки в координатах пути (плавный — сглажена), замкнутый — последняя точка = первая
void pathPoints(const Node* path, std::vector<vec3>& out);   // точки кривой пути в осях самого Path3D
}
