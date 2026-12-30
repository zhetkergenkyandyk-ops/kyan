// Quanta Engine — утилиты: журнал (с подпиской для панели «Вывод»), файлы, пути, время, ГСЧ
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <functional>
#include "math.h"

#define QUANTA_VERSION "1.03"                            // версия движка (окно «О движке», журнал, менеджер проектов)

enum class LogLevel { Info, Warning, Error, Script };
void logf(const char* fmt, ...);                         // информация
void logw(const char* fmt, ...);                         // предупреждение
void loge(const char* fmt, ...);                         // ошибка
void logMsg(LogLevel lv, const std::string& s);
// подписка: панель «Вывод» редактора получает все сообщения
void logSink(std::function<void(LogLevel, const std::string&)> f);

namespace fs {
bool readBytes(const std::string& path, std::vector<uint8_t>& out);
bool readText(const std::string& path, std::string& out);
bool writeText(const std::string& path, const std::string& s);
bool writeBytes(const std::string& path, const void* data, size_t n);
bool exists(const std::string& path);
int64_t mtimeUnix(const std::string& path);           // секунды Unix (для показа даты)
int64_t mtime(const std::string& path);                // время изменения (0 — нет файла)
bool copyFile(const std::string& from, const std::string& to);
bool isDir(const std::string& path);
bool mkdirs(const std::string& path);
bool remove(const std::string& path);                  // файл или пустая папка
bool rename(const std::string& from, const std::string& to);
struct Entry { std::string name; bool dir; uint64_t size; };
std::vector<Entry> list(const std::string& dir);       // папки первыми, по алфавиту
std::string join(const std::string& a, const std::string& b);
std::string parent(const std::string& p);
std::string filename(const std::string& p);
std::string ext(const std::string& p);                 // ".tscn" (нижний регистр)
std::string stem(const std::string& p);
std::string home();                                    // папка пользователя
std::string configDir();                               // %APPDATA%/Quanta или ~/.config/quanta
std::string exePath();
std::string normalize(const std::string& p);           // разделители '/'
// упакованный проект (экспортированная игра): пути «pck://…» читаются из памяти
bool mountPack(const std::string& file, uint64_t offset);
bool mountPackMem(const void* data, size_t size);          // пак из памяти (Android: из APK)   // файл .pck или exe со встроенным паком
bool packMounted();
bool writePack(const std::string& out, const std::string& srcDir, const std::vector<std::string>& files, bool append, std::string* err);
uint64_t embeddedPackOffset(const std::string& exe);     // 0 — нет встроенного пака
}

double nowSec();
std::string lowerU8(const std::string& s);   // в нижний регистр: латиница и кириллица, ё → е (для поиска)
float frand(); void frandSeed(uint32_t seed);
inline float frand(float a, float b) { return a + (b - a) * frand(); }
