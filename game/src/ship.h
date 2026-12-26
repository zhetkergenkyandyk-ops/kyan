// Корабль: кабина изнутри, корпус снаружи, места взаимодействия и столкновения.
// Местные координаты: пол кабины y=0, нос — −Z, x∈[−3,3], z∈[−5,5].
#pragma once
#include "assets.h"
#include "systems.h"

enum StationType { ST_SEAT, ST_POWER, ST_O2, ST_ENGINE, ST_BENCH, ST_DOOR, ST_LAMP, ST_PANEL, ST_NOZZLE, ST_BREACH, ST_DOOR_OUT, ST_COUNT };
struct Station { int type; vec3 pos; float r; bool outside; const char* name; };

struct ShipLook {
  const Systems* sys = nullptr;
  float time = 0, door = 0;       // 0 закрыта, 1 открыта
  float thrust = 0;               // свечение двигателей
  bool inside = true, ramp = true;
  bool screensOn = true;
  int dents = 0;                  // пробоины на обшивке, которые заваривают снаружи
};

struct Ship {
  static constexpr float GROUND = -1.6f;   // земля под опорами в местных координатах
  static constexpr int DENTS = 10;
  struct Dent { vec3 pos, n; };            // место и нормаль обшивки
  static Dent dent(int i);
  static int dentCount(float hull) { return clampi((int)std::ceil((100 - hull) / 10.f - .05f), 0, DENTS); }
  std::vector<Station> stations;
  void build();
  void release();
  void draw(Frame& f, const mat4& world, const ShipLook& look);
  // внутри: сдвигает точку из мебели и стен
  void collideInside(vec3& p, float radius) const;
  // снаружи: корпус и опоры; возвращает высоту трапа под точкой или −1e9
  void collideOutside(vec3& p, float radius) const;
  float rampHeight(vec3 local) const;
  ~Ship() { release(); }

private:
  struct Batch { std::unique_ptr<GpuMesh> mesh; rnd::Material mat; bool shadow = true; };
  std::vector<Batch> inner, outer;
  std::unique_ptr<GpuMesh> door, lampMesh, ledBox, glass, ramp, flame, breach, crack, patch;
  rnd::Material doorMat, lampMat, glassMat, hullMat, ledMat[4], screenMat[4];
  std::unique_ptr<GpuMesh> screen;
  std::vector<AABB> solid;
  struct Prop { const assets::Model* m; mat4 M; int variant; };
  std::vector<Prop> props;
};
