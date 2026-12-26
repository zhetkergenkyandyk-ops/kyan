// То, что в руках у героя (бур, копьё, гвоздемёт, картечница, сканер), а также гвозди в полёте и сигнальные огни.
#pragma once
#include "eco.h"

enum Held { H_DRILL, H_SPEAR, H_NAILER, H_SHOTGUN, H_SCANNER, H_AXE, H_COUNT };

struct Arms {
  struct Blip { float x, y; int kind; };   // отметка на экране сканера: −1..1; 0 травоядное, 1 хищник, 2 туша
  struct Pose {
    int item = H_DRILL; vec3 eye, dir; vec3 up{0, 1, 0};
    float raise = 1, swing = 0, kick = 0, bob = 0, time = 0, flash = 0; bool working = false;
  };
  void init();
  void clear();
  float power = 1;      // во столько раз сильнее бьют дротики
  void shoot(vec3 from, vec3 vel);     // гвоздь
  // полёт гвоздей; возвращает true, если какой-то попал в зверя
  bool update(const Planet& p, Ecosystem& eco, float dt, const Prey& me, bool* killed);
  void drawWorld(Frame& f, const Ecosystem& eco, float dt);
  void drawHeld(Frame& f, const Pose& p, const std::vector<Blip>& blips);
  vec3 muzzle(const Pose& p) const;

private:
  struct Part { std::unique_ptr<GpuMesh> mesh; rnd::Material mat; mat4 M, prev; };
  struct Nail { vec3 p, v; float age = 0; bool stuck = false; };
  struct Stuck { int beast = 0; uint32_t life = 0; int bone = 0; mat4 local; };
  std::vector<Part> items[H_COUNT];
  std::vector<Nail> nails;
  std::vector<Stuck> stuck;
  std::unique_ptr<GpuMesh> nailMesh, stick, ball;
  rnd::Material nailMat, stickMat, fireMat, blipMat[3], flashMat;
  Particles sparks[4];
  mat4 hand(const Pose& p) const;
  static mat4 along(vec3 p, vec3 dir, vec3 up = {0, 1, 0});
};
