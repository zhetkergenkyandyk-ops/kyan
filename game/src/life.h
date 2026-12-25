// Живность: строение тела выводится из условий планеты (гравитация, плотность воздуха, влага, холод, жара, радиация),
// сетка — сглаженная поверхность вокруг скелета, походка и повадки считаются на лету.
#pragma once
#include "gait.h"
#include "planet.h"

struct Bone { vec3 a, b; float ra = .1f, rb = .1f; };

struct BeastKind {
  std::string name, role, traits;     // название, образ жизни и приспособления — для сканера
  int diet = 0;                       // 0 травоядное, 1 хищник, 2 летун
  int legs = 4; float size = 1, speed = 2, run = 5, stride = 1, hipY = 1, bodyLen = 1, hp = 30, bite = 8;
  std::vector<Bone> bones;            // в позе привязки; смотрит в +Z
  struct Leg { int bone; vec3 hip, foot, pole; float l1, l2, phase; };
  std::vector<Leg> leg;
  std::unique_ptr<GpuMesh> skin, gloss, glow;
  rnd::Material skinMat, glossMat, glowMat;
  float voice = 1;                    // высота голоса
  gait::Body body;                    // пропорции для походки
};

struct Beast {
  int kind = 0; vec3 pos, goal, home; float yaw = 0, pitch = 0, speed = 0, phase = 0, timer = 0, head = 0, call = 5, bite = 0, hp = 30, t = 0;
  int state = 0;                      // 0 стоит/ест, 1 идёт, 2 убегает, 3 гонится, 4 мёртв
  std::vector<mat4> bones; mat4 M, prevM; bool fresh = true;
  gait::State gait; float acc = 0;    // физика походки под управлением нейросети
};

struct Fauna {
  std::vector<BeastKind> kinds;
  std::vector<Beast> beasts;
  struct Call { vec3 pos; float pitch; int diet; };
  std::vector<Call> calls;            // крики за последний шаг — для звука
  void spawn(const Planet& p);
  void clear();
  // шаг повадок и анимации; возвращает урон скафандру
  float update(const Planet& p, float dt, vec3 player, bool outside);
  void draw(Frame& f);
  // удар буром: true, если достал; хищник после этого отступает
  bool hit(vec3 eye, vec3 dir, float range, float damage);
  // животное под взглядом
  const BeastKind* look(vec3 eye, vec3 dir, float range, float* dist) const;
  ~Fauna() { clear(); }

private:
  Rng rng{1};
  void place(const Planet& p, Beast& b, vec3 around, float r0, float r1);
  void pose(const Planet& p, Beast& b);
};
