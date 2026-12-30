// Quanta: анимация по ключевым кадрам (узел AnimationPlayer, как в Godot).
// Анимации хранятся текстом в свойстве «animations» проигрывателя, по строке на запись:
//   anim <имя>|<длина, с>|<повтор 0/1>
//   track <путь от корня>|<свойство>|<сглаживание: 0 — ступенька, 1 — линейно, 2 — плавно>
//   key <время>|<значение в формате сцены: 1.5, Vector3(0, 1, 0), Color(1, 0, 0, 1), true>
// Корень путей — свойство root_node («..» — родитель проигрывателя). Один и тот же код и для игры, и для предпросмотра в редакторе.
#pragma once
#include "node.h"
#include <string>
#include <vector>

namespace anim {
struct Key { float t = 0; Var v; };
struct Track { std::string path, prop; int interp = 1; std::vector<Key> keys; };
struct Anim { std::string name; float length = 1; bool loop = false; std::vector<Track> tracks; };

std::vector<Anim> parse(const std::string& text);
std::string serialize(const std::vector<Anim>& list);
const Anim* find(const std::vector<Anim>& list, const std::string& name);
Var sample(const Track& tr, float t);                // значение дорожки в момент t
Node* rootOf(Node* player);                          // от кого считаются пути дорожек
Node* resolve(Node* player, const std::string& path);
void apply(Node* player, const Anim& a, float t);    // выставить все дорожки на момент t
void sortKeys(Track& tr);
}
