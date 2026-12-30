// Quanta: разбор команд «Авто-персонажу» по-русски и по-английски: «подбеги к ящику и перепрыгни его»,
// «сделай 3 шага назад, потом поклонись». Что понял — список команд по порядку; движение выполняет игра
// (game/behaviors.cpp), позы и жесты — сам персонаж (scene/auto_char.cpp).
#pragma once
#include <string>
#include <vector>

namespace cmds {
enum Type { Pose,      // действие AutoAnim: phrase — фраза для него
            Gesture,   // анимация по частям тела (готовая или своя из Lua): phrase — имя
            Move, Goto, Follow, Away, Around, Jump, Turn, Look, Stop, StandUp, Wait, Wander };
enum JumpMode { JumpAuto, JumpOver, JumpOnto, JumpOff, JumpBack, JumpSide, JumpUp, JumpForward };
struct Cmd {
  Type type = Pose;
  std::string phrase;             // Pose / Gesture
  std::string target;             // слово-цель («ящику»); "@me" — к игроку или камере
  std::string overlay;            // жест на ходу («беги и маши»): имя анимации или фраза AutoAnim
  bool overlayPose = false;       // overlay — фраза AutoAnim, а не анимация
  JumpMode jump = JumpAuto;
  char dir = 0;                   // 'F' 'B' 'L' 'R'
  float dist = 0, angle = 0, seconds = 0, speed = 1, power = 1;
  int repeat = 1; bool run = false;
};
struct Result { std::vector<Cmd> list; std::vector<std::string> unknown; };
// custom — названия своих анимаций и выученных слов (они важнее встроенного словаря)
Result parse(const std::string& text, const std::vector<std::string>& custom = {});
// слово без падежного окончания, в нижнем регистре — чтобы «к ящику» нашло объект «Ящик»
std::string stem(const std::string& word);
}
