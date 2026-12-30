// Quanta: анимации «Авто-персонажа», заданные частями тела (голова, руки, ноги, корпус…): ключевыми кадрами или
// из Lua. Накладываются поверх позы, которую строит AutoAnim, поэтому работают на любой модели с поставленными костями.
#pragma once
#include "../autoanim/autoanim3d.hpp"
#include <memory>
#include <string>
#include <vector>

namespace poses {
enum Ch : uint8_t { Lean, Side, Twist, Lift, Flip, Roll, Spin, Crouch, Squash, FistR, FistL, HeadF, HeadTurn, HeadS,
  ArmRF, ArmRS, ElbowR, ElbowRS, ArmLF, ArmLS, ElbowL, ElbowLS, LegRF, LegRS, KneeR, LegLF, LegLS, KneeL,
  TailF, TailS, Wings, PawsF, PawsB, JointF, JointS, ChCount };
struct Value { Ch ch = Lean; float v = 0, w = 1; std::string joint; };   // углы в градусах, высота в метрах; w — вес (0 — поза не тронута)
using Pose = std::vector<Value>;
struct Key { float t = 0; Pose values; };                                // ключ без частей — «вернуться в обычную позу»
struct Anim { std::vector<Key> keys; float length = 1; bool loop = false; };

// часть тела и уточнение по-русски или по-английски («рука_п», «вбок»); пустое уточнение — главный угол части
bool add(Pose& out, const std::string& part, const std::string& sub, float v);
Pose sample(const Anim& a, float t);
// наложить на позу. metres — метров в единице скелета; upperOnly — только руки, голова и корпус (на ходу)
void apply(const Pose& pose, const aa::Character3& ch, aa::Pose3& p, float metres, bool upperOnly);
std::shared_ptr<const Anim> builtin(const std::string& name);           // готовые жесты: поклон, кивок, хлопки…
}
