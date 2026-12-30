// Quanta: привязки Lua 5.4 — узлы, векторы, сигналы, ввод, физика, сцены (API в духе GDScript)
#pragma once
#include "runtime.h"

namespace lapi {
void open(game::Runtime* R);                   // создать lua_State и зарегистрировать API
void configure(game::Runtime* R);              // сборщик мусора, сторож зависаний, зерно случайности — из настроек проекта, до первого скрипта
void close(game::Runtime* R);
bool attach(game::Runtime* R, Node* n);        // загрузить скрипт узла (окружение, export, self)
void connectScene(game::Runtime* R, Node* n);  // подключения сигналов из сцены
bool has(game::Runtime* R, Node* n, const char* fn);
void call(game::Runtime* R, Node* n, const char* fn);                 // _ready, _exit_tree
void callDt(game::Runtime* R, Node* n, const char* fn, double dt);    // _process, _physics_process
void callInput(game::Runtime* R, Node* n, const game::InputEvent& e);
void emit(game::Runtime* R, Node* n, const std::string& sig, Node* arg);
void emitVar(game::Runtime* R, Node* n, const std::string& sig, const Var& v);
void forget(game::Runtime* R, Node* n);         // узел удалён: освободить окружение и сигналы
void watchMemory(game::Runtime* R);             // предел памяти скриптов из настроек
void tick(game::Runtime* R);                    // сопрограммы и отложенные вызовы
size_t memoryKB(game::Runtime* R);
void setGlobal(game::Runtime* R, const std::string& name, Node* n);   // автозагрузка: глобальное имя узла
void setVar(game::Runtime* R, Node* n, const std::string& name, const Var& v);   // живое изменение переменной скрипта
bool exec(game::Runtime* R, const std::string& code, Node* self, std::string& out);    // консоль: выполнить строку, out — результат или ошибка

// для редактора
struct Export { std::string name; Var def; };
bool scriptExports(const std::string& code, const std::string& chunk, std::vector<Export>& out, std::string* err);
bool checkSyntax(const std::string& code, const std::string& chunk, int* line, std::string* msg);
std::vector<std::string> methodsOf(const std::string& cls);    // для справки и автодополнения
struct DocEntry { std::string name, sig, desc; };
struct DocClass { std::string name, desc; std::vector<DocEntry> methods; };
const std::vector<DocClass>& docs();
// ленивый мир: _wake(секунд) — сколько прошло, _sleep() — на сколько можно уснуть; heard — слушает ли кто-то сигналы узла
void wakeCall(game::Runtime* R, Node* n, double seconds); double sleepFor(game::Runtime* R, Node* n); bool heard(game::Runtime* R, Node* n);
}
