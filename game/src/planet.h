// Поверхность планеты: рельеф, симуляция влаги по ветру, вода и лава, растительность, месторождения, небо и погода.
#pragma once
#include "assets.h"
#include "galaxy.h"
#include <unordered_map>

struct Deposit { vec3 pos; int res = 0; float amount = 3; float yaw = 0, scale = 1; int id = 0; };

struct Planet {
  static constexpr int N = 1025;         // вершин по стороне
  static constexpr float SIZE = 2048;    // м
  static constexpr int CHUNK = 64;       // клеток в куске
  static constexpr int MG = 256;         // сетка климата
  PlanetDesc desc; SystemDesc sys; int index = 0;
  std::vector<float> h;                  // высоты
  std::vector<float> moist, fert;        // влага почвы и плодородие (MG×MG)
  float waterLevel = -1000; bool water = false, lava = false;
  vec3 landing;                          // ровное место посадки
  std::vector<Deposit> deposits;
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
  void collide(vec3& p, float radius) const;      // стволы деревьев и крупные камни
  void sky(Frame& f, float dayT, float time);    // солнце, небо, туман, облака, тела на небе
  void weather(Frame& f, float dt, vec3 eye);
  ~Planet() { freeMeshes(); }

private:
  struct Chunk { std::unique_ptr<GpuMesh> lod[4]; vec3 center; };
  struct Inst { vec3 p; float yaw, scale, tilt; uint16_t species, variant; };
  struct Species {
    int kind = 0;                        // 0 модель, 2 инопланетное
    const assets::Model* model = nullptr; vec3 tint{1, 1, 1};
    std::unique_ptr<GpuMesh> mesh[3][3]; rnd::Material mat[3]; int nparts = 0, nvars = 1;
    float view = 200, baseScale = 1, sink = 0; bool shadow = true; float glow = 0;
    float trunk = 0; bool leafTint = false;   // радиус ствола; оттенок только листве
    vec3 stretch{1, 1, 1}; bool living = false;   // приспособление к миру: рост и толщина
  };
  struct Rule { float density, mMin, mMax, slope, sMin, sMax; };   // правила расселения вида (шт. на гектар)
  std::vector<Rule> rules;
  std::vector<Chunk> chunks;
  std::unique_ptr<GpuMesh> farRing, plane;
  std::vector<Species> species;
  std::vector<std::vector<Inst>> scatter;   // по кускам
  // трава: кустики из настоящих травинок вокруг игрока, клетками по 12 м
  struct Tuft { mat4 M; vec3 p; float size; uint8_t set, variant, tone; float rank; };
  std::unordered_map<uint32_t, std::vector<Tuft>> tufts;
  const assets::Model* grassModel[8] = {};          // 0..1 — трава, 2..5 — цветы, 6 — камешки, 7 — веточки
  vec3 litterTint{1, 1, 1}; float litter = 0, litterTwigs = 0;
  std::vector<uint8_t> grassVars[8];     // только крупные кустики из набора
  vec3 flowerTint{1, 1, 1}; float flowers = 0;
  vec3 grassTint[3] = {{1, 1, 1}, {1, 1, 1}, {1, 1, 1}};
  float grassStep = 0, grassSize = 1;
  void drawGrass(Frame& f);
  rnd::Material terrainMat, farMat, waterMat;
  std::unique_ptr<GpuMesh> crystal[3];
  Particles rain, dust, ash, fireflies;
  vec3 tintA{1, 1, 1}, tintB{1, 1, 1}, tintC{1, 1, 1}, tintD{1, 1, 1}, grassA{.1f, .2f, .04f}, grassB{.3f, .45f, .1f}, leaf{.14f, .3f, .05f}, leaf2{.3f, .42f, .08f};
  std::string layers[4]; float tiles[4] = {4, 6, 4, 5}, roughs[4] = {.9f, .8f, .9f, .6f};
  float rawHeight(float x, float z) const;
  void simulateClimate();
  void palette();
  vec4 weights(float x, float z, float ny) const;
  void buildChunk(int cx, int cz, int lod, MeshData& m) const;
  void buildFlora();
  void placeFlora();
  void placeDeposits();
};
