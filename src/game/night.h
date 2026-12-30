// Quanta: «Ночной оптимизатор». Бот проходит уровни, по очереди упрощает объекты, материалы, источники света, эффекты и настройки
// и для каждого упрощения меряет, сколько миллисекунд сэкономлено и насколько изменилась картинка. Утром — список вроде
// «Убрать тень у 40 ламп: −1,8 мс, разницы не видно» с картинками до и после. Сам он в проекте ничего не меняет: бот не знает,
// что важно для игры, поэтому решает человек (окно «Ночной оптимизатор» в редакторе)
#pragma once
#include "../scene/node.h"
#include <string>
#include <vector>

namespace night {
struct Options {
  double minutes = 480; int views = 8, frames = 16, repeats = 4, width = 1280, height = 720; float tol = 3, play = 12;   // tol — порог заметности (уровней яркости из 255); play — сколько секунд игры пройти до осмотра
  bool shadows = true, lights = true, objects = true, materials = true, effects = true, settings = true; std::string scene;   // scene пуста — все уровни проекта
};
struct Change { std::string file, node, prop; Var from, to; };                    // file пуст — настройка проекта (prop — «раздел/ключ»)
struct Finding {
  std::string scene, kind, param; std::vector<Change> changes; std::vector<std::string> risks;
  float gpu = 0, cpu = 0, noise = 0, seen = 0, peak = 0; bool same = false; int view = 0; std::string before, after;   // мс: сколько сэкономлено и погрешность; seen — % изменившихся точек
  std::vector<float> each;                                                        // сколько даёт каждое изменение отдельно (если хватило времени)
};
struct Report { std::string when; double minutes = 0; int tests = 0, views = 0; bool finished = false; float frame = 0; std::vector<std::string> scenes; std::vector<Finding> list; };
std::string folder(const std::string& dir);                                       // <проект>/.quanta/night
std::string title(const std::string& kind, const std::string& param, int n);      // «Убрать тень у ламп: 40»
extern std::string (*translate)(const std::string&);                              // редактор подставляет свой перевод
const char* why(const std::string& kind);                                         // чем рискуем
bool save(const std::string& dir, const Report& r); bool load(const std::string& dir, Report& r);
struct Progress { std::string stage; int done = 0, total = 0; double left = 0; bool alive = false; }; Progress progress(const std::string& dir);
void stop(const std::string& dir);                                                // попросить бота закончить и записать, что успел
// насколько заметна разница двух картинок: доля точек (%), где она выше порога tol, и её величина на самых заметных
struct Diff { float seen = 0, peak = 0; }; Diff compare(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int w, int h, float tol);
int run(const std::string& dir, const Options& o); int test();
}
