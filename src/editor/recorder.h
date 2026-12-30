// Quanta: запись движений в реальном времени («кукольная анимация»). Жмёте F9, двигаете объекты мышью (или играете) —
// движения сразу становятся ключами AnimationPlayer: лишние ключи убираются, дрожь руки сглаживается.
#pragma once
#include <string>

namespace ed {
namespace rec {
bool active();                 // идёт запись или отсчёт
void toggle();                 // начать / закончить (F9)
void stop();                   // закончить и сохранить ключи
void cancel();                 // закончить без сохранения
void abortInEditor();          // отменить запись в редакторе (перед запуском игры, отменой действия); запись из игры не трогает
void tick(float dt);           // каждый кадр редактора
void toolbar();                // кнопки на панели «Анимация»
}
// панель «Анимация»: какой проигрыватель и анимация открыты
void animCurrent(unsigned long long& player, std::string& name);
void animShow(unsigned long long player, const std::string& name);
void animStopPreview();        // вернуть объекты, изменённые просмотром
}
