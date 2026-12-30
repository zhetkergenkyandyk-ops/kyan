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
  int type = 0;                         // 0 точечный, 1 прожектор, 2 площадной (прямоугольник; светит вдоль dir)
  vec3 pos, dir{0, -1, 0}, color{1, 1, 1}; float energy = 1, range = 5, atten = 1, angle = 45, angleAtt = 1;
  float size = .1f;                     // радиус источника (м): мягкость теней и ширина бликов
  bool godotFalloff = false;            // затухание как в Godot ((1 − d/r)^atten / d²) вместо физического (1/d² с плавным окном)
  vec3 axisX{1, 0, 0}, axisY{0, 1, 0}; float width = 1, height = .5f; bool twoSided = false;   // площадной: оси (единичные) и размеры (м)
  bool shadow = false; float shadowBias = 1; uint64_t id = 0;   // id — для стабильного места в атласе теней
};
float lightReach(const Light& L);       // радиус влияния вокруг pos (площадной — дальность + полудиагональ)
struct Sun { bool on = false; vec3 dir{.4f, .8f, .3f}; vec3 color{1, 1, 1}; float energy = 1; bool shadows = true; float angular = .5f; float maxDist = 100; float bias = 1; bool pcss = true; bool vsm = true; };   // vsm — виртуальные тени (страницы по запросу пикселей)
struct Env {
  int bg = 1;                      // 0 физическое небо, 1 процедурное, 2 цвет
  vec3 clear{.3f, .3f, .3f}; float skyEnergy = 1;
  vec3 skyTop{.047f, .171f, .571f}, skyHor{.448f, .591f, .787f}, groundBot{.022f, .019f, .016f}, groundHor{.319f, .381f, .479f}; float skyCurve = .15f;
  float mie = 1, turbidity = 1.2f; vec3 physGround{.1f, .07f, .034f};
  int ambSource = 0; vec3 ambColor{0, 0, 0}; float ambEnergy = 1, reflEnergy = 1;
  int tonemap = 0; float exposure = 1, white = 1;
  bool glow = false; int glowMode = 0; float glowIntensity = .8f, glowThreshold = 1, glowBloom = 0;   // glowMode: 0 рассеяние в объективе (энергия сохраняется), 1 сложение (порог)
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
  int rt = 0; float rtDist = 80;                                                                                                 // аппаратные лучи: 0 выкл, 1 тени, 2 всё (тени, отражения, непрямой свет и AO)
};
// частицы на видеокарте (GPUParticles3D): частицы живут в буферах видеокарты (шаг — вычислительный шейдер, рисование — indirect),
// процессор только ведёт часы испускателя. Каждая ячейка рождается раз в цикл (цикл = время жизни) со своей фазой.
struct Emitter {
  uint64_t key = 0;                    // постоянный номер испускателя (его буферы на видеокарте)
  uint32_t step = 0, gen = 0;          // step изменился — видеокарта делает шаг (иначе только рисует); gen изменился — все частицы гаснут
  uint32_t amount = 0; int cycle = 0;  // ячеек; номер цикла, от которого отсчитаны t0, t1
  float t0 = 0, t1 = 0, dt = 0, time = 0;   // часы испускания до и после шага (с, от начала цикла cycle); шаг движения; время для турбулентности
  mat4 M, prevM;                       // испускатель сейчас и на прошлом шаге
  bool emitting = true, oneShot = false;
  float lifetime = 1, lifeRand = 0, explosiveness = 0;
  int shape = 0; float radius = .5f; vec3 box{1, 1, 1}; vec3 dir{0, 1, 0}; float spread = .5f, vmin = 2, vmax = 4;
  vec3 gravity{0, -9.8f, 0}; float damping = 0, turbulence = 0, turbScale = 1;
  bool collide = false; float floorY = 0, bounce = .3f, friction = .3f;
  int mode = 0;                        // 0 — спрайты со сложением (огонь, искры), 1 — спрайты с прозрачностью (дым, пыль), 2 — сферы, 3 — кубы (сетки — в GBuffer)
  float scale0 = .1f, scale1 = .02f, sizeRand = 0; vec4 col0{1, 1, 1, 1}, col1{1, 1, 1, 0};   // цвета линейные, a — непрозрачность
  float emission = 2;                  // спрайты со сложением — яркость; остальные — доля своего света (сетки: свечение = цвет × сила)
  bool lit = true;                     // спрайты с прозрачностью: свет неба и солнца с тенью
  float softness = .4f, stretch = 0, spin = 0; uint32_t tex = 0;   // мягкость у поверхностей (м), растяжение по скорости (с), вращение (рад/с), текстура спрайта
  uint32_t seed = 1;
  MeshRef mesh;                        // сетка частицы (виды 2, 3)
  AABB bounds;                         // где могут оказаться частицы (отсечение по пирамиде вида)
  int draw = -1;                       // номер «заместителя» в списке рисунков (без геометрии): материал сеток и номер для выбора мышью
  // частицы, посчитанные на процессоре (жидкость и газ Fluid3D): ext — extCount записей по 8 float (положение, возраст; скорость, время жизни);
  // шаг видеокарты не делается — данные копируются, когда меняется step. Указатель живёт до конца кадра
  const float* ext = nullptr; uint32_t extCount = 0;
};
int particleCount(uint64_t key);       // живых частиц испускателя (с задержкой в несколько кадров; −1 — неизвестно)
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
void rewind(View* v);                  // как в самом первом кадре: и история, и счётчик кадров — одинаковые условия дают одинаковую картинку
void setScale(View* v, float s);       // масштаб рендера 0.25..2: меньше 1 — TAA восстанавливает полное разрешение, больше 1 — суперсэмплинг
float viewScale(View* v);               // действующий масштаб (с учётом maxScale)
float maxScale(View* v);                // верхняя граница масштаба для размера вида: внутренняя картинка не больше 4K (200% в 1080p, ~150% в 1440p)
// автомасштаб (динамическое разрешение): держит время кадра видеокарты в бюджете целевой частоты кадров,
// масштаб — между lo и hi (выше 1 — суперсэмплинг: запас видеокарты уходит на чёткость)
struct AutoScale { float scale = 0, gpu = 0; int tick = 0; };
float autoScale(AutoScale& a, float lo, float hi, int targetFps);
void setOcclusion(bool on);
void setClusterGPU(bool on);            // кластерная геометрия: проверка видимости кластеров на видеокарте (выкл — только выбор уровня на процессоре)
// точные настройки рендера поверх пресета качества (0 — как в пресете): задаются из настроек проекта
struct Tuning {
  int shadowRes = 0;             // разрешение карты теней солнца: 0 — по качеству (2048, на ультра 4096), иначе 512…16384
  float shadowDistScale = 1;     // множитель дальности теней солнца (0,05…20)
  float geomErrorPx = 0;         // кластерная геометрия: допустимая ошибка упрощения на экране, пикселей (0 — по качеству; 0,1…16)
  float exposureEV = 0;          // поправка экспозиции, ступеней EV (−10…10): +1 — вдвое ярче
  int ssrSteps = 0;              // шагов отражений в экранном пространстве (0 — по качеству; 1…1024)
  float lodDistScale = 1;        // множитель расстояния смены уровней детализации LOD (0,05…20): больше — детальнее вдали
  int rtSoftware = 0;            // лучи: 0 — авто (аппаратные, а без RT-ядер — программные), 1 — всегда программные, 2 — только аппаратные
  // ---- лучи (RT) ----
  int rtMode = -1;               // −1 — по пресету и сцене, 0 — без лучей, 1 — только тени лучами, 2 — всё лучами (тени, AO, непрямой свет, отражения)
  int rtGiRays = 1;              // лучей непрямого света и AO на пиксель за кадр (1…16)
  int rtReflRays = 1;            // лучей отражений на пиксель за кадр (1…16)
  int rtShadowRays = 1;          // лучей тени на пиксель за кадр — к солнцу и к каждой лампе (1…16): больше — чище полутень
  float rtHistory = 0;           // накопление по кадрам: сколько кадров усредняется (0 — по умолчанию: GI — 32, отражения — по шероховатости; 1…128)
  int rtScreenSteps = 8;         // шагов короткого луча по экрану перед лучом по сцене (0…64; 0 — сразу по сцене)
  float rtGiDist = 0;            // дальность лучей непрямого света, м (0 — из сцены; 1…2000)
  float rtReflDist = 1000;       // дальность лучей отражений, м (1…20000)
  float rtReflRoughMax = .75f;   // отражения лучами — до этой шероховатости, шероховатее — кубкарта (0…1)
  int fxRes = 0;                 // AO, непрямой свет и отражения: 0 — по пресету (полное в «кино»), 1 — половинное разрешение, 2 — полное
  bool rtReference = false;      // эталон: непрямой свет и отражения — полными путями без кэша и шумоподавления (очень медленно; камера должна стоять)
  bool rcOn = true;              // мировой кэш света: лучи берут готовый свет из ячеек, отскоков бесконечно много, все лампы — с тенями
  float rcCell = .25f;           // ячейка кэша у камеры, м (0,05…4): мельче — точнее, крупнее — быстрее и ровнее
  int rcHistory = 32;            // сколько кадров копится свет в ячейке (4…250): больше — ровнее, меньше — быстрее отклик на перемены света
  int rcCells = 131072;          // ячеек в таблице (16384…1048576; по 48 байт)
  float rcBudget = .06f;        // сколько ячеек обновлять за кадр — доля от числа лучей непрямого света (0,01…4)
  int denoisePasses = 4;         // проходов шумоподавления непрямого света (0…5), каждый следующий вдвое шире
  float denoiseSharp = 1;        // чёткость шумоподавления (0,1…10): больше — меньше размывает, но больше шума
  // ---- LOD ----
  int lodMode = 0;               // 0 — по размеру на экране (пиксели), 1 — по расстоянию до камеры (м), 2 — всегда один уровень
  float lod1Px = 90, lod2Px = 28;     // режим 0: ниже стольких пикселей (радиус объекта на экране) — LOD1, ниже — LOD2
  float lod1Dist = 30, lod2Dist = 80; // режим 1: дальше стольких метров — LOD1, дальше — LOD2
  int lodFixed = 0;              // режим 2: какой уровень (0 — полная сетка)
  int lodBias = 0;               // сдвиг уровня (−2…2): +1 — везде на уровень проще, −1 — детальнее
  float thinDistScale = 1;       // прореживание травы и рассыпанных объектов: множитель дальности (0 — не прореживать)
  // ---- тени и свет ----
  int lampShadows = 16;          // сколько ближайших ламп отбрасывают тени картами (0…64): атлас растёт по мере надобности
  int lampShadowRes = 512;       // разрешение грани карты теней лампы (128…2048)
  float cascadeSplit[3] = {.1f, .2f, .5f};   // границы каскадов теней солнца — доли дальности теней (возрастают, 0,005…0,99)
  float shadowBiasScale = 1;     // множитель смещения теней (0…10): меньше — тени плотнее к предмету, но возможны полосы
  int shadowTaps = 16;           // выборок сглаживания тени у ближнего каскада (1…16), у дальних — вдвое меньше
  int contactSteps = 10;         // шагов контактных теней (1…64)
  float contactLenScale = 1;     // длина контактных теней, × (0,05…20)
  int ssaoSamples = 16;          // выборок экранного AO (1…64)
  int ssgiSamples = 12;          // выборок экранного непрямого света (1…64)
  float ssaoRadiusScale = 1, ssaoPowerScale = 1;   // множители радиуса и силы AO всех сцен
  bool vsmOn = true;             // виртуальные тени солнца (там, где их включила сцена)
  float vsmBias = 0;             // их чёткость: −1 — вдвое резче, +1 — вдвое мягче и дешевле
  int vsmPages = 64;             // страниц теней за кадр (4…64): меньше — ровнее кадр, но тени уточняются дольше
  float vsmDynDist = 40;         // до скольких метров тени подвижных предметов — отдельной картой каждый кадр
  // ---- сглаживание и чёткость ----
  bool taaOn = true;             // временное сглаживание
  float taaHistory = .9f;        // доля накопленной картинки (0…0,98): больше — чище, меньше — отзывчивее
  float taaClamp = 1;            // строгость проверки истории, × (0,25…4): меньше — меньше шлейфов, больше — меньше мерцания
  float mipBias = 0;             // сдвиг мип-уровней текстур (−3…3): −1 — резче, +1 — мягче
  int anisotropy = 16;           // анизотропная фильтрация (1…16)
  bool texNearest = false;       // текстуры без сглаживания: чёткие пиксели (пиксельная графика)
  float sharpenAdd = 0;          // добавка к резкости всех сцен (−1…1)
  // ---- экранные эффекты ----
  float ssrThickScale = 1;       // толщина предметов для отражений по экрану, ×
  float bloomScale = 1; int bloomLevels = 6;       // свечение: сила, ×; уровней (1…6) — ширина ореола
  float motionBlurScale = 1; int motionBlurSamples = 8; float motionBlurMax = 48;   // размытие движения: сила, выборок, наибольшая длина в пикселях
  float dofScale = 1, grainScale = 1, chromaticScale = 1, vignetteScale = 1, fogScale = 1, volFogScale = 1, windScale = 1;   // множители эффектов всех сцен
  bool dither = true;            // дрожание в последнем знаке — без полос на небе
  int cloudRes = 0, cloudParts = 0; float cloudSteps = 36;   // облака: ширина панорамы (0 — по качеству: 1024, на ультра 2048); на сколько кадров растянут пересчёт (0 — по качеству); шагов луча
  int volSlices = 64, volTile = 16;                // объёмный туман: срезов глубины (16…128) и размер плитки, пикселей (8…32)
  int vxRes = 64;                // объёмный непрямой свет: вокселей по стороне уровня (32, 64, 96, 128)
  // ---- цвет (доступность) ----
  float gamma = 1, brightness = 1, contrast = 1, saturation = 1;   // поверх коррекции сцены
  int colorBlind = 0; float colorBlindK = 1;       // помощь при дальтонизме: 1 протанопия, 2 дейтеранопия, 3 тританопия; сила
  // ---- автоэкспозиция ----
  float aeSpeedUp = 1.6f, aeSpeedDown = .9f, aeMin = -6, aeMax = 9, aeGrey = .18f;   // привыкание к яркому и к тёмному; пределы яркости, EV; средний серый
  // ---- отсечение ----
  bool occlusion = true;         // не рисовать закрытое другими предметами
  float cullPx = 0;              // не рисовать предметы мельче стольких пикселей (0…32; 0 — рисовать всё)
  float shadowCullPx = 0;        // то же для теней солнца: размер в текселях карты
  float maxDrawDist = 0;         // не рисовать дальше стольких метров (0 — без предела)
  int lightTile = 32;            // плитка кластеров света, пикселей (16…128)
};
void setTuning(const Tuning& t);
const Tuning& tuning();
void setQuality(View* v, int q);        // пресет качества: 0 низкое, 1 среднее, 2 высокое (как задано в сцене), 3 ультра, 4 ультра с лучами (RT: всё), 5 кино (эффекты в полном разрешении)
bool rtAvailable();                     // лучи есть: аппаратные или программные (BVH в шейдерах — для видеокарт без RT-ядер)
bool rtSoftwareActive();                // сейчас лучи программные
void rtForget(VkBuffer b);              // буфер сетки удаляется: забыть её ускоряющие структуры
int viewQuality(View* v);
// рисует вид в его итоговую картинку; slot — номер блока кадра (каждому виду в кадре — свой)
void render(VkCommandBuffer c, View* v, int slot, const Camera& cam, const std::vector<Draw>& draws, const std::vector<Light>& lights,
            const Sun& sun, const Env& env, float time, float dt, const Overlay& ov, const std::vector<Emitter>* emitters = nullptr, const std::vector<uint64_t>* ids = nullptr);   // ids[i] — номер содержимого draws[i] (0 или нет — неизвестно): тот же номер — тот же рисунок, видеокарта берёт его из прошлого кадра
mat4 projection(const Camera& cam, float aspect);   // без дрожания, Y перевёрнут (Vulkan)
struct Stats { int draws = 0, tris = 0, shadowDraws = 0, objects = 0, shadowObjects = 0, cascadesDrawn = 0, lightShadows = 0, lightShadowsDrawn = 0, transparent = 0, occluded = 0, giVoxelized = 0, giInjected = 0, vsmPages = 0, vsmDrawn = 0, vsmReq = 0, vsmDynObjs = 0;
  int cluObjects = 0, cluCand = 0, cluCandTris = 0, cluDrawn = 0, cluTris = 0; bool cluGPU = false;   // кластерная геометрия: объектов, кластеров после выбора уровня, видимых после проверки глубины (с задержкой в 2 кадра)
  int emitters = 0, particles = 0;   // частицы на видеокарте: испускателей в кадре и живых частиц (с задержкой в несколько кадров)
  int rtMode = 0, rtInstances = 0, rtBlas = 0; bool rtSoftware = false;   // лучи: режим кадра (0 — без лучей), экземпляров в TLAS, сеток с BLAS; программные ли
  long long sceneTris = 0;                        // полигонов (треугольников) во всех объектах вида при полной детализации — до отсечения и LOD
  float vsmBias = 0; };   // draws — вызовы (после объединения), objects — объекты; tris — треугольников нарисовано в кадре (после отсечения и LOD, с частицами)
Stats lastStats();                      // статистика последнего нарисованного вида (любого)
Stats viewStats(View* v);               // статистика последнего кадра этого вида (вьюпорт и окно игры рисуются в одном кадре — у каждого свои цифры)
}
