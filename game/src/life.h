// Внешний вид живности: сглаженная поверхность вокруг скелета, позы, раны и кровь на шкуре.
// Повадки и физика — в eco.h.
#pragma once
#include "eco.h"
#include <map>

// гладкая сетка вокруг набора «костей» (капсул) — тем же способом, что тела зверей; годится и для перчаток
MeshData sdfMesh(const std::vector<Bone>& bones, int res, float blend);

struct Fauna : Ecosystem {
  struct Look {
    std::unique_ptr<GpuMesh> skin, gloss, glow;
    rnd::Material skinMat, glossMat, glowMat;
    MeshData body;                       // копия шкуры на процессоре — чтобы пачкать кровью
  };
  std::vector<Look> looks;
  void spawn(const Planet& p);
  void clear();
  // шаг экосистемы и анимация
  Events update(const Planet& p, float dt, const Prey& me, bool night);
  void draw(Frame& f);
  ~Fauna() { clear(); }

private:
  struct Stain { std::unique_ptr<GpuMesh> mesh; uint32_t life = 0, rev = 0; };
  std::map<int, Stain> stains;           // окровавленные копии шкуры раненых
  void pose(const Planet& p, Beast& b);
  const GpuMesh* skinOf(int i);
};
