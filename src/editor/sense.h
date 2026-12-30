// Понимание кода Lua для редактора: области видимости, типы, члены, пути к объектам. Без окон — проверяется тестом (--sense-test).
// Разбор терпим к недописанному коду: подсказки нужны как раз тогда, когда строка ещё не закончена.
#pragma once
#include "../scene/node.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace sense {
enum Kind { METHOD, PROP, SIGNAL, CLASS, KEYWORD, SNIPPET, FUNC, LOCAL, VAR, NODE, FILE_, VALUE };
struct Type; using TypeP = std::shared_ptr<Type>;
struct Sym {
  std::string name, sig, desc; Kind kind = LOCAL; TypeP type; const char* snip = nullptr;
  int pos = -1, line = -1, from = 0, to = 1 << 30;   // место объявления (байт, строка) и где видно
};
struct Type {
  std::string t;                                      // number, string, bool, Vector3, класс объекта, table, function, Input…; пусто — неизвестно
  const Node* node = nullptr; std::string script;     // точный объект сцены; его скрипт
  TypeP elem, ret; std::shared_ptr<std::vector<Sym>> fields; bool weak = false;   // список чего; что возвращает; поля таблицы; weak — догадка по имени
};
struct World {   // что вокруг скрипта: сцена, действия, файлы проекта
  std::string path; const Node* self = nullptr;
  std::vector<std::string> actions, files; std::vector<std::pair<std::string, std::string>> autoload;
  std::function<std::string(const std::string&)> read; std::function<const Node*(const std::string&)> scene;   // текст файла; корень сцены
};
struct Item : Sym { int score = 0; bool colon = false; std::string icon; std::vector<int> hit; };   // colon — «.» перед именем заменить на «:»; hit — совпавшие буквы
struct Completion { std::vector<Item> items; int from = 0, to = 0; bool str = false, noCall = false; };   // байты [from, to) заменяются выбранным; noCall — нужна сама функция, без скобок
Completion complete(const std::string& text, int pos, const World& w, bool force);
struct Hint { std::string sig, desc; int arg = 0; };
bool callHint(const std::string& text, int pos, const World& w, Hint& h);                            // подпись функции, внутри скобок которой стоит курсор
struct Info { std::string title, desc, file; int line = -1, from = 0, to = 0; const Node* node = nullptr; };
bool about(const std::string& text, int pos, const World& w, Info& i);                               // что это за слово и где объявлено
struct Warn { int line, from, to; std::string msg; };                                                // байты внутри строки
std::vector<Warn> check(const std::string& text, const World& w);                                    // опечатки, которых не видит проверка синтаксиса
std::string friendlier(const std::string& lineText, const std::string& msg);                         // ошибка синтаксиса — с подсказкой, что исправить
int fuzzy(const std::string& name, const std::string& typed, std::vector<int>* hit = nullptr);       // 0 — не подходит; больше — лучше
struct Snip { const char* group; const char* name; const char* trig; const char* code; const char* desc; };
const std::vector<Snip>& snippets();
int zone(const std::string& text, int pos);   // 0 — код, 1 — внутри строки, 2 — комментарий
int missingEnds(const std::string& text);   // сколько блоков не закрыто словом end
int test(const std::vector<std::string>& files);   // --sense-test [файлы.lua]: без файлов — проверка подсказок, с файлами — замечания к ним
}
