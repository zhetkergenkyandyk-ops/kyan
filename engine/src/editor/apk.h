// Экспорт игры в APK для Android без Android SDK: редактор сам пишет двоичный AndroidManifest.xml,
// resources.arsc (значок), архив с выравниванием (zipalign) и подписывает APK (схема v2, RSA 2048 + SHA-256).
// Движок для Android — готовая библиотека android/arm64-v8a/libquanta.so рядом с редактором.
#pragma once
#include <string>
#include <vector>
#include <cstdint>

namespace apk {
struct Options {
  std::string out;                 // путь .apk
  std::string package;             // com.company.game
  std::string label;               // название под значком
  int versionCode = 1; std::string versionName = "1.0";
  int orientation = 0;             // 0 — альбомная, 1 — книжная, 2 — любая (поворот экрана)
  std::string libPath;             // libquanta.so (arm64-v8a)
  std::string vulkanPath;          // libvulkan_lvp.so — встроенный программный Vulkan 1.3 для устройств без него (пусто — не класть)
  std::vector<uint8_t> pack;       // пак игры (QPCK) → assets/game.pck
  std::string cfg;                 // assets/android.cfg — качество и экранное управление
  std::vector<uint8_t> iconPng;    // значок (PNG, лучше 192×192 или 512×512)
};
bool build(const Options& o, std::string* err);
std::string libPath();             // где лежит libquanta.so для этой установки редактора (пусто — нет)
std::string bundledVulkanPath();   // libvulkan_lvp.so рядом с libquanta.so (пусто — нет)
std::string keyPath();             // ключ подписи (создаётся при первом экспорте): одинаковый ключ — можно ставить обновления поверх
bool validPackage(const std::string& p);
std::string defaultPackage(const std::string& projectName);
}
