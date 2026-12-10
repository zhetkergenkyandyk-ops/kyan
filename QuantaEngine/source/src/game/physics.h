// Quanta: простая физика в духе Godot — StaticBody3D, CharacterBody3D (move_and_slide), RigidBody3D, Area3D, лучи
#pragma once
#include "../scene/node.h"
#include <vector>
#include <map>
#include <set>
#include <memory>
#include <functional>

namespace phys {
struct TriMesh;
struct Shape {
  int type = 0;            // 0 коробка, 1 сфера, 2 капсула (ось Y), 3 цилиндр (как капсула), 4 треугольники
  mat4 R;                  // мировое положение и поворот (без масштаба)
  vec3 half{.5f, .5f, .5f}; float r = .5f, h = 2;   // размеры с учётом масштаба
  AABB box; std::shared_ptr<TriMesh> tm;
  Node* node = nullptr;    // CollisionShape3D
};
struct Body {
  Node* n = nullptr; int kind = 0;   // 0 статическое, 1 персонаж, 2 твёрдое, 3 область
  std::vector<Shape> shapes; AABB box;
};
struct State {               // состояние тела между шагами
  bool onFloor = false, onWall = false, onCeil = false; vec3 floorN{0, 1, 0}, wallN; int sleep = 0;
  std::set<uint64_t> overlaps, touching; vec3 angVel;
};
struct Hit { vec3 pos, normal; Node* collider = nullptr; float t = 0; };

struct World {
  vec3 gravity{0, -9.8f, 0};
  std::vector<Body> bodies; std::map<uint64_t, State> state;
  std::function<void(Node* who, const char* signal, Node* other)> emit;   // body_entered / body_exited
  void sync(Node* root);                       // собрать тела и формы из дерева
  void step(float dt);                         // твёрдые тела и области
  bool moveAndSlide(Node* n, float dt);        // CharacterBody3D: velocity → движение со скольжением
  bool raycast(vec3 from, vec3 to, Hit& h, const std::vector<uint64_t>& exclude = {}) const;
  std::vector<Node*> overlapping(Node* area) const;
  State& st(Node* n) { return state[n->id]; }
  Body* body(Node* n);
};
// формы для отрисовки в редакторе (каркас): точки отрезков в мировых координатах
void shapeLines(const Node* shape, std::vector<vec3>& lines);
}
