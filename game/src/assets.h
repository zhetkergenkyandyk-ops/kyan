// Ассеты игры: наборы PBR-текстур, модели .dm, строитель процедурных сеток, частицы.
#pragma once
#include "base.h"
#include "render/mesh.h"
#include "render/renderer.h"
#include <memory>

namespace assets {
extern std::string root;                       // папка assets
bool init(const std::string& exeDir);

struct TexSet { uint32_t col = 0, nrm = 0, orm = 0, em = 0; };
const TexSet& tex(const std::string& name);     // grass, rock, metal_plate…
uint32_t texture(const std::string& file, bool srgb, bool keepCoverage = false);

struct Part { std::unique_ptr<GpuMesh> lod[3]; rnd::Material mat; bool blend = false; };
struct Variant { AABB box; std::vector<Part> parts; };
struct Model { std::vector<Variant> vars; float height() const; };
const Model* model(const std::string& name);    // nullptr — нет файла

rnd::Material pbr(const std::string& set, vec3 tint = {1, 1, 1}, float rough = 1, float metal = 0, vec2 uvScale = {1, 1});
rnd::Material flat(vec3 color, float rough = .6f, float metal = 0, vec3 emission = {0, 0, 0});
}

// ---------------- сетки ----------------
namespace mg {
void append(MeshData& dst, const MeshData& src, const mat4& M, vec3 color = {1, 1, 1});
// брусок со скруглёнными рёбрами; UV — в метрах
MeshData roundBox(vec3 size, float radius, int seg = 2);
MeshData tube(const std::vector<vec3>& path, const std::vector<float>& radius, int sides, bool caps = true);
MeshData ellipsoid(vec3 r, int radial = 20, int rings = 14);
MeshData lathe(const std::vector<vec2>& profile, int radial);   // profile: (радиус, высота) снизу вверх
void finish(MeshData& d);                       // границы
void computeNormals(MeshData& d);
}

std::unique_ptr<GpuMesh> upload(const MeshData& d);

// ---------------- кадр ----------------
struct Frame {
  std::vector<rnd::Draw> draws;
  std::vector<rnd::Light> lights;
  std::vector<rnd::Emitter> emitters;
  bool snow = false;   // модели, добавленные при этом признаке, припорошены снегом
  rnd::Env env; rnd::Sun sun; rnd::Camera cam;
  vec3 eye() const { return cam.pos; }
  rnd::Draw& add(const GpuMesh* m, const mat4& M, const rnd::Material& mat, bool shadow = true);
  // модель с уровнями детализации по расстоянию
  void addModel(const assets::Model* m, int variant, const mat4& M, vec3 tint = {1, 1, 1}, float lodScale = 1, bool shadow = true, const rnd::Material* over = nullptr, bool leafTint = false);
  void light(vec3 pos, vec3 color, float energy, float range, bool shadow = false, uint64_t id = 0);
};

// испускатель частиц на видеокарте: сам ведёт часы
struct Particles {
  rnd::Emitter e; double time = 0; uint32_t step = 0;
  Particles();
  void tick(Frame& f, float dt, const mat4& M, bool emitting = true);
};
