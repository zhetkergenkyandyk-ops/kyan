// Quanta Editor: иерархия, проект, свойства, вьюпорт, скрипты, запуск игры
#pragma once
#include <string>
#include "../gfx/vk.h"

namespace ed {
bool openProject(const std::string& dir);   // папка с project.quanta
void frame(VkCommandBuffer c, float dt);     // весь интерфейс кадра (между ui::newFrame и ui::render)
void shutdown();
bool wantsQuit();                            // закрыть программу (с подтверждением несохранённого)
bool wantsManager();                         // вернуться в менеджер проектов
void requestClose();                         // окно закрывают — спросить про несохранённое
std::string title();
double idleWait();                           // сколько можно ждать ввода перед следующим кадром (0 — рисовать сразу)
// снимки для проверки: открыть демо-сцену и вкладку
void testSetup(int workspace, bool play);
}
namespace pm {   // менеджер проектов
void frame(float dt);
bool chosen(std::string& dir, bool& run);    // выбран проект (run — запустить игру, а не редактор)
void addRecent(const std::string& dir);
bool createProject(const std::string& dir, const std::string& name, int tmpl, std::string* err);   // tmpl: 0 пустой, 1 базовый уровень
}
