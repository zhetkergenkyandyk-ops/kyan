// Quanta: отложенный рендер произвольных сцен. Каждый «вид» (окно редактора, окно игры) — свои цели и история TAA.
#pragma once
#include "../gfx/vk.h"
#include "mesh.h"
#include <vector>

namespace rnd {
struct Material {
  vec4 albedo{1, 1, 1, 1};
  uint32_t tAlb = 0, tNrm = 0, tORM = 0, tEm = 0;   // bindless (0 — белая)
  float rough = 1, metal = 0, normalScale = 1, aoK = 1, alphaCut = .5f;
  vec3 emission{0, 0, 0};                            // цвет·энергия
  vec4 uv{1, 1, 0, 0};                               // масштаб, смещение
  int flags = 0;                                     // 1 отсечение по альфе, 2 без освещения, 4 трипланар, 8 цвет вершин, 16 смешивание (стекло, вода),
                                                     // 32 ветер, 64 листва (нормаль не переворачивается, свет просвечивает)
  float refract = 0;                                 // преломление прозрачных (0 — обычное смешивание)
  int kind = 0;                                      // 1 — вода (бегущая рябь)
  float wind = 0;                                    // флаг 32: качание на ветру — размах (м) при весе вершины 1 (вес — альфа цвета вершины)
  bool doubleSided = false;
};
struct MeshRef { VkBuffer buf = VK_NULL_HANDLE; VkDeviceSize vOff = 0, iOff = 0; uint32_t count = 0; };
struct Draw {
  VkBuffer buf = VK_NULL_HANDLE; VkDeviceSize vOff = 0, iOff = 0; uint32_t count = 0;
  mat4 M, prevM; vec4 tint{1, 1, 1, 1}; Material mat; bool castShadow = true; AABB box;   // box — в мире
  bool closed = false;                 // замкнутая сетка: в тенях отсекаются задние грани
  MeshRef lod[3]; int nLod = 0;        // упрощённые варианты (для дальних объектов); у кластерных — срезы иерархии
  const clu::Mesh* clu = nullptr;      // кластерная геометрия: индексы buf/iOff — кластеры всех уровней, count — исходный уровень
  const mat4* bones = nullptr; int nBones = 0;   // скелет: nBones матриц кадра, сразу за ними — столько же прошлого кадра
  float thinFar = 0; uint32_t thinUnit = 0;      // прореживание вдаль (трава): рисуется доля элементов по thinUnit индексов, к thinFar — ноль
  uint8_t outline = 0;                 // редактор: 1 — выделен (оранжевая обводка), 2 — под курсором, 3 — и то и другое
};
struct Light {
  int type = 0; vec3 pos, dir{0, -1, 0}, color{1, 1, 1}; float energy = 1, range = 5, atten = 1, angle = 45, angleAtt = 1;
  bool shadow = false; float shadowBias = 1; uint64_t id = 0;   // id — для стабильного места в атласе теней
};
struct Sun { bool on = false; vec3 dir{.4f, .8f, .3f}; vec3 color{1, 1, 1}; float energy = 1; bool shadows = true; float angular = .5f; float maxDist = 100; float bias = 1; bool pcss = true; bool vsm = true; };   // vsm — виртуальные тени (страницы по запросу пикселей)
struct Env {
  int bg = 1;                      // 0 физическое небо, 1 процедурное, 2 цвет
  vec3 clear{.3f, .3f, .3f}; float skyEnergy = 1;
  vec3 skyTop{.047f, .171f, .571f}, skyHor{.448f, .591f, .787f}, groundBot{.022f, .019f, .016f}, groundHor{.319f, .381f, .479f}; float skyCurve = .15f;
  float mie = 1, turbidity = 1.2f; vec3 physGround{.1f, .07f, .034f};
  int ambSource = 0; vec3 ambColor{0, 0, 0}; float ambEnergy = 1, reflEnergy = 1;
  int tonemap = 0; float exposure = 1, white = 1;
  bool glow = false; float glowIntensity = .8f, glowThreshold = 1, glowBloom = 0;
  bool ssao = false; float ssaoRadius = 1, ssaoIntensity = 2, ssaoPower = 1.5f;
  bool ssr = false; int ssrSteps = 64; float ssrThickness = .5f, ssrFade = .15f;
  bool fog = false; vec3 fogColor{.518f, .553f, .608f}; float fogDensity = .01f, fogHeight = 0, fogHeightDensity = 0, fogSunScatter = 0;
  bool volumetric = false; float volDensity = .03f, volAnisotropy = .6f, volLength = 64, volIntensity = 1;   // лучи света в тумане (по карте теней солнца)
  bool contactShadows = true;                                                                                 // контактные тени солнца (по буферу глубины)
  float chromatic = 0, grain = 0;                                                                             // хроматическая аберрация, зерно плёнки
  bool clouds = false; float cloudCover = .45f, cloudDensity = 1, cloudHeight = 1500, cloudThick = 2200, cloudWind = 12, cloudWindDir = 30; bool cloudShadows = true;   // объёмные облака
  bool ssil = false; float ssilIntensity = 1;                                                                 // непрямой свет (отскоки)
  int giMethod = 1; float giDistance = 50;                                                                    // 0 — по экрану (SSGI), 1 — объёмный (воксели вокруг камеры, дальность — м)
  float motionBlur = 0; bool dof = false; float dofFocus = 10, dofAperture = .5f;                             // размытие движения, глубина резкости
  bool autoExposure = false;
  bool adjust = false; float bright = 1, contrast = 1, satur = 1;
  float sharpen = .25f, vignette = 0;
  float windDir = 30, windStrength = 1, windSpeed = 1;                                                        // ветер: трава и деревья (направление — градусы)
};
struct Camera { mat4 view; vec3 pos; float fov = 75, znear = .05f, zfar = 4000; bool ortho = false; float size = 10; };
struct Overlay { bool grid = false; int debug = 0; };   // debug: 0 обычный, 1 без освещения, 2 нормали, 3 освещение, 4 AO
struct View;
// выбор мышью по видеокарте (вьюпорт редактора): каждый пиксель знает номер рисунка (Draw) и глубину.
// Область под курсором копируется в память процессора и приходит через FRAMES кадров (без остановки видеокарты).
struct PickResult {
  bool valid = false; uint32_t tag = 0;      // tag — что передал pickRequest (номер кадра редактора: по нему ищется список рисунков)
  int x = 0, y = 0, w = 0, h = 0, rw = 0, rh = 0;   // область в пикселях внутреннего разрешения rw×rh
  mat4 invVP;                                // обратная матрица вида·проекции того кадра (глубина → точка в мире)
  std::vector<uint32_t> px;                  // по 2 числа на пиксель: номер рисунка + 1 (0 — пусто) и глубина (биты float, обратный Z)
  // номер рисунка в точке u, v (доли вида 0..1) и глубина; false — вне области или пусто
  bool covers(float u, float v) const;            // точка u, v (доли вида) — внутри скопированной области
  bool at(float u, float v, uint32_t& draw, float& depth) const;
  bool worldAt(float u, float v, vec3& p) const;   // точка поверхности в мире (по глубине)
};
void setPicking(View* v, bool on);                 // завести буфер номеров (только для вьюпорта редактора)
void pickRequest(View* v, float u0, float v0, float u1, float v1, uint32_t tag);   // какую область скопировать в этом кадре (доли вида)
const PickResult& pickResult(View* v);             // последний готовый результат

struct View;
void init();
void shutdown();
View* newView();
void freeView(View* v);
void resize(View* v, int w, int h);
uint32_t viewTex(View* v);              // bindless-индекс итоговой картинки (для ImGui)
gpu::Image* viewImage(View* v);
void viewSize(View* v, int& w, int& h);
void resetHistory(View* v);
void setScale(View* v, float s);       // масштаб рендера 0.25..1 (внутреннее разрешение; TAA восстанавливает полное)
float viewScale(View* v);
void setOcclusion(bool on);
void setClusterGPU(bool on);            // кластерная геометрия: проверка видимости кластеров на видеокарте (выкл — только выбор уровня на процессоре)
void setQuality(View* v, int q);        // пресет качества: 0 низкое, 1 среднее, 2 высокое (как задано в сцене), 3 ультра
int viewQuality(View* v);             // отсечение объектов, закрытых другими (по глубине прошлых кадров)
// рисует вид в его итоговую картинку; slot — номер блока кадра (каждому виду в кадре — свой)
void render(VkCommandBuffer c, View* v, int slot, const Camera& cam, const std::vector<Draw>& draws, const std::vector<Light>& lights,
            const Sun& sun, const Env& env, float time, float dt, const Overlay& ov);
mat4 projection(const Camera& cam, float aspect);   // без дрожания, Y перевёрнут (Vulkan)
struct Stats { int draws = 0, tris = 0, shadowDraws = 0, objects = 0, shadowObjects = 0, cascadesDrawn = 0, lightShadows = 0, lightShadowsDrawn = 0, transparent = 0, occluded = 0, giVoxelized = 0, giInjected = 0, vsmPages = 0, vsmDrawn = 0, vsmReq = 0, vsmDynObjs = 0;
  int cluObjects = 0, cluCand = 0, cluCandTris = 0, cluDrawn = 0, cluTris = 0; bool cluGPU = false;   // кластерная геометрия: объектов, кластеров после выбора уровня, видимых после проверки глубины (с задержкой в 2 кадра)
  float vsmBias = 0; };   // draws — вызовы (после объединения), objects — объекты
Stats lastStats();
}
