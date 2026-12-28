// Поверхность планеты: рельеф, симуляция влаги по ветру, вода и лава, растительность, месторождения, небо и погода.
#pragma once
#include "assets.h"
#include "galaxy.h"
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <set>
#include <thread>
#include <unordered_map>

struct Deposit { vec3 pos; int res = 0; float amount = 3; float yaw = 0, scale = 1; int id = 0; };

// погода — фронты идут по расписанию планеты: облака, дождь, метель, песчаная буря, гроза
struct Weather {
  float cloud = 0, rain = 0, snow = 0, sand = 0, ash = 0, storm = 0;
  float flash = 0;          // вспышка молнии, 1 → 0
  vec3 bolt; int boltKind = 0; bool struck = false;   // куда ударило; struck — только что (для грома)
  const char* name = "ясно";
  float overcast() const { return clampf(std::max(std::max(rain, snow), std::max(sand, ash * .7f)), 0, 1); }
  float vision() const { return 1 - .5f * clampf(std::max(std::max(sand, snow * .9f), rain * .6f), 0, 1); }   // во столько раз хуже видно
};

struct Planet {
  // мир без краёв: куски 128×128 м строятся вокруг игрока в отдельном потоке и выгружаются позади
  static constexpr float CELL = 2;       // м между вершинами
  static constexpr int CHUNK = 64;       // клеток в куске
  static constexpr float SPAN = CHUNK * CELL;
  static constexpr int VIEW = 7;         // кусков в каждую сторону от игрока
  static constexpr int CG = 9;           // узлов климата на кусок по стороне
  PlanetDesc desc; SystemDesc sys; int index = 0;
  float waterLevel = -1000; bool water = false, lava = false;
  vec3 landing;                          // ровное место первой посадки
  vec3 ship;                             // где корабль стоит сейчас: вокруг не растут деревья, туда не суются хищники
  void park(vec3 at);                    // сесть в новом месте: расчистить площадку
  std::vector<Deposit> deposits;         // у корабля — всегда; дальние появляются вместе со своим куском
  std::function<void(Deposit&)> onDeposit;   // игра возвращает выработанный остаток
  static constexpr int FAR_ID = 1 << 29; // номера дальних месторождений
  float detail = 1;
  std::string floraTraits;   // как растения приспособились к этому миру (для сканера)                      // густота и дальность травы (от качества графики)

  void generate(const SystemDesc& s, int planet);
  float height(float x, float z) const;
  vec3 normal(float x, float z) const;
  float moisture(float x, float z) const;
  float temperature(float x, float z) const;   // °C с поправкой на высоту
  float fertility(float x, float z) const;

  void buildMeshes();
  void freeMeshes();
  void draw(Frame& f, float time);
  void stream(vec3 eye);                 // достроить мир вокруг точки (зовётся из draw)
  int loadedChunks() const { return (int)chunks.size(); }
  bool built(vec3 p) const { const Chunk* c = chunkAt((int)std::floor(p.x / SPAN), (int)std::floor(p.z / SPAN)); return c && c->lod[0]; }
  void collide(vec3& p, float radius) const;      // стволы деревьев и крупные камни
  void sky(Frame& f, float dayT, float time, float altitude = 0);    // солнце, небо, туман, облака, тела на небе
  void weather(Frame& f, float dt, vec3 eye);
  // времена года: ось наклонена, поэтому год — это тепло, холод, рост и увядание
  float yearLen = 1500, swing = 0, seasonTemp = 0, yearPhase = .06f;
  void setSeason(float time);
  int season() const;                  // 0 весна, 1 лето, 2 осень, 3 зима
  const char* seasonName() const;      // пусто, если времён года здесь нет
  float tempNow() const { return desc.tempC + seasonTemp; }
  float growth() const;                // 0.2..1 — как растёт трава при нынешней погоде
  vec3 seasonTint() const;             // желтизна осени и бурость зимы
  Weather wx; float forceFront = -1;     // forceFront — задать погоду вручную (для проверок)
  void tickWeather(float time, float dt, vec3 eye);
  float airTemp(float x, float z, float dayT) const;   // сейчас: с высотой, временем суток и погодой
  // исполинские природные объекты: арки, каменные столбы, кристаллы, светящиеся грибы, парящие глыбы
  enum { LM_ARCH, LM_SPIRES, LM_CRYSTAL, LM_SHROOM, LM_FLOAT, LM_COUNT };
  struct Landmark { vec3 p; float size = 1, yaw = 0; int type = -1, variant = 0; };
  const Landmark& landmark(int rx, int rz) const;
  static const char* landmarkName(int type);
  bool nearLandmark(vec3 p, float radius) const { vec3 q = p; collideMarks(q, radius); return q.x != p.x || q.z != p.z; }
  static constexpr float REGION = 420;
  // растения можно рубить топором и собирать руками
  enum { PY_NONE, PY_TREE, PY_BUSH, PY_HERB, PY_LOG, PY_ALIEN };
  struct Plant { uint64_t id = 0; int kind = PY_NONE; vec3 p; float scale = 1, radius = .4f, height = 1, dist = 0; };
  bool findPlant(vec3 eye, vec3 look, float reach, Plant& out) const;   // что под взглядом
  bool nearestPlant(vec3 from, int kind, Plant& out) const;
  void fell(const Plant& plant, vec3 dir);                              // срубить или сорвать: дерево падает
  std::function<bool(uint64_t)> felled;                                 // уже срублено — не растёт (спрашивает игра)
  ~Planet() { freeMeshes(); }

private:
  struct Inst { vec3 p; float yaw, scale, tilt; uint16_t species, variant; };
  struct Species {
    int kind = 0;                        // 0 модель, 2 инопланетное
    const assets::Model* model = nullptr; vec3 tint{1, 1, 1};
    std::unique_ptr<GpuMesh> mesh[3][3]; rnd::Material mat[3]; int nparts = 0, nvars = 1;
    float view = 200, baseScale = 1, sink = 0; bool shadow = true; float glow = 0;
    float trunk = 0; bool leafTint = false;   // радиус ствола; оттенок только листве
    int yield = 0;                       // что даёт при сборе (PY_*)
    vec3 stretch{1, 1, 1}; bool living = false;   // приспособление к миру: рост и толщина
  };
  struct Rule { float density, mMin, mMax, slope, sMin, sMax; };   // правила расселения вида (шт. на гектар)
  std::vector<Rule> rules;
  struct Falling { Inst in; float dir = 0, start = -1; };
  std::vector<Falling> falling;
  struct Chunk {
    int cx = 0, cz = 0;
    std::vector<float> h;                // высоты с полями в клетку: (CHUNK+3)²
    float moist[CG * CG] = {}, fert[CG * CG] = {};
    std::unique_ptr<GpuMesh> lod[4];
    std::vector<Inst> scatter; std::vector<Deposit> found;
  };
  struct Built { std::unique_ptr<Chunk> c; MeshData mesh[4]; };
  std::unordered_map<uint64_t, std::unique_ptr<Chunk>> chunks;
  static uint64_t key(int cx, int cz) { return (uint64_t)(uint32_t)cx << 32 | (uint32_t)cz; }
  const Chunk* chunkAt(int cx, int cz) const { auto it = chunks.find(key(cx, cz)); return it == chunks.end() ? nullptr : it->second.get(); }
  // фоновая постройка
  std::thread worker; std::mutex mx; std::condition_variable cv;
  std::deque<std::pair<int, int>> queue; std::vector<std::unique_ptr<Built>> ready; bool quit = false;
  std::set<uint64_t> pending;            // заказаны, но ещё не приняты (только главный поток)
  int drawX = 0, drawZ = 0; bool shown = false;   // середина окна, которое сейчас рисуется
  std::unique_ptr<Built> build(int cx, int cz) const;
  std::unique_ptr<Chunk> makeData(int cx, int cz) const;
  void accept(Built& b);
  void showWindow(int cx, int cz);
  void startWorker();
  void stopWorker();
  std::unique_ptr<GpuMesh> farRing, plane;
  std::vector<Species> species;
  // трава: кустики из настоящих травинок вокруг игрока, клетками по 12 м
  struct Tuft { mat4 M; vec3 p; float size; uint8_t set, variant, tone; float rank; };
  std::unordered_map<uint64_t, std::vector<Tuft>> tufts;
  const assets::Model* grassModel[8] = {};          // 0..1 — трава, 2..5 — цветы, 6 — камешки, 7 — веточки
  vec3 litterTint{1, 1, 1}; float litter = 0, litterTwigs = 0;
  std::vector<uint8_t> grassVars[8];     // только крупные кустики из набора
  vec3 flowerTint{1, 1, 1}; float flowers = 0;
  vec3 grassTint[3] = {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}};
  float grassStep = 0, grassSize = 1;
  // травостой: сплошной ковёр из настоящих травинок поверх редких отсканированных кустиков
  struct Sward { vec3 p; mat4 M; float rank, size; uint8_t var; vec3 tint; };
  std::unordered_map<uint64_t, std::vector<Sward>> swards; std::unique_ptr<GpuMesh> swardMesh[3][3]; vec3 swardCol{0};
  void drawSward(Frame& f);
  void drawGrass(Frame& f);
  rnd::Material terrainMat, farMat, waterMat;
  std::unique_ptr<GpuMesh> crystal[3];
  std::unique_ptr<GpuMesh> mark[LM_COUNT][3], glow[LM_COUNT][3], boltMesh[3];
  mutable std::unordered_map<uint64_t, Landmark> marks;
  std::vector<int> markTypes; rnd::Material markMat, glowMat;
  float nextBolt = 6;
  void buildMarks();
  void freeMarks();
  void drawMarks(Frame& f, float time);
  void collideMarks(vec3& p, float radius) const;
  Particles rain, dust, ash, fireflies;
  vec3 tintA{1, 1, 1}, tintB{1, 1, 1}, tintC{1, 1, 1}, tintD{1, 1, 1}, grassA{.1f, .2f, .04f}, grassB{.3f, .45f, .1f}, leaf{.14f, .3f, .05f}, leaf2{.3f, .42f, .08f};
  std::string layers[4]; float tiles[4] = {4, 6, 4, 5}, roughs[4] = {.9f, .8f, .9f, .6f};
  bool shaped = false;                   // место посадки выровнено
  float moistShift = 0;
  float reliefK = 1, scaleK = 1;        // характер рельефа этой планеты: высота гор и ширина форм
  float rawHeight(float x, float z) const;
  float shapeHeight(float x, float z) const;   // рельеф вместе с площадкой под корабль
  float rawMoisture(float x, float z) const;   // перенос влаги ветром вдоль пути воздуха
  void climate(float x, float z, float& m, float& f) const;
  float localHeight(const Chunk& c, float x, float z) const;
  vec3 localNormal(const Chunk& c, float x, float z) const;
  void palette();
  vec4 weights(float x, float z, float y, float ny, float m) const;
  void buildChunkMesh(const Chunk& c, int lod, MeshData& m) const;
  void buildFlora();
  void scatterChunk(Chunk& c) const;
  void clearPad(Chunk& c) const;
  void prune(Chunk& c) const;                        // убрать то, что уже срублено
  Plant plantOf(const Inst& in) const;
  mat4 instMatrix(const Inst& in) const;
  void depositsChunk(Chunk& c) const;
  void placeDeposits();
  void buildFar();
};
