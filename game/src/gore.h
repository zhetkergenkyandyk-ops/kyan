// Кровь: брызги с физикой, кровяная взвесь, пятна на земле по рельефу и растекающиеся лужи под тушами.
#pragma once
#include "eco.h"
#include <deque>
#include <set>

struct Gore {
  void init();
  void clear();
  void burst(vec3 pos, vec3 dir, float amount);      // попадание: брызги по направлению удара и немного назад
  void update(const Planet& p, const Ecosystem& eco, float dt);
  void draw(Frame& f, float dt, vec3 eye);
  int splatCount() const { return (int)splats.size(); }

private:
  struct Drop { vec3 p, v; float r = .01f, age = 0; };
  struct Mist { vec3 p, v; float age = 0, life = .5f; };
  struct Splat { mat4 M; vec3 p; float age = 0; int shape = 0; };
  struct Pool { vec3 p; float radius = .5f, t = 0, next = 0; mat4 M; int shape = 0; };
  std::vector<Drop> drops;
  std::vector<Mist> mist;
  std::deque<Splat> splats;
  std::vector<Pool> pools;
  std::set<uint64_t> pooled;               // туши, под которыми лужа уже растекается
  std::unique_ptr<GpuMesh> shape[5], dropMesh;
  rnd::Material wet, dry;
  Particles spray;
  std::vector<float> ext;
  Rng rng{71};
  void splat(const Planet& p, vec3 at, float radius);
  mat4 ground(const Planet& p, vec3 at, float lift, float angle) const;   // оси пятна лежат на рельефе
};
