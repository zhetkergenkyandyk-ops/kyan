// Quanta: «Живая анимация» (узел LiveAnimation3D) — движения считаются на лету, без ключевых кадров.
// Узел кладётся внутрь объекта и добавляет к нему ВИЗУАЛЬНУЮ добавку (сдвиг, поворот, растяжение): она накладывается
// только на время отрисовки (apply → кадр → restore), поэтому физика, скрипты и сохранённая сцена её не видят.
// Пружина следит за положением объекта — отсюда «желе» и инерция: объект реагирует на настоящее движение.
#pragma once
#include "node.h"
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace live {
enum Style { FLOAT, BREATHE, HOP, SWAY, JITTER, JELLY, INERTIA, CUSTOM };

struct State {
  bool init = false; double t = 0; float seed = 0;
  vec3 x, v;                       // пружина, догоняющая объект (мировые координаты)
  vec3 k, kv;                      // толчок (kick) — отдельная пружина вокруг нуля
  // результат шага — добавка к родителю
  vec3 dPos, dRot, sMul{1, 1, 1};
};

void step(Node* n, State& s, float dt);                 // посчитать добавку на этот кадр
void kick(State& s, vec3 velocity);                     // толкнуть (удар, выстрел, приземление)

// Наложение на время отрисовки. interp — матрицы сглаживания физики (если объект рисуется по ним)
class Layer {
public:
  void apply(Node* n, const State& s, std::unordered_map<const Node*, mat4>* interp = nullptr);
  void restore();
  ~Layer() { restore(); }
private:
  struct Saved { Node* node; bool had[3]; Var val[3]; };
  std::vector<Saved> saved;
};

// ---- предпросмотр в редакторе (состояния хранятся здесь, сцена не меняется) ----
void previewStep(Node* root, float dt);
void previewApply(Node* root, Layer& layer);
const State* previewState(uint64_t liveNodeId);
bool previewActive(Node* root);                         // есть ли что показывать (редактору рисовать кадры непрерывно)
void previewReset();
}
