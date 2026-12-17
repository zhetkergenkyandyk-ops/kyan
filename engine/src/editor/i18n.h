#pragma once
// Языки интерфейса редактора. Исходные строки — русские прямо в коде; перевод подставляется на лету,
// когда ImGui измеряет и рисует текст (крючок GImGuiTextHook), поэтому переводится весь интерфейс без правки окон.
// Словари: tools/lang/<код>.tsv → src/editor/gen_lang.inc (tools/lang_build.py).
#include <string>
#include <vector>

struct Node;

namespace i18n {
struct Lang { const char* code; const char* name; const char* english; };
const std::vector<Lang>& languages();       // ru — исходный, без перевода
void init();                                // язык из настроек (или системы) и крючок в ImGui
void setLanguage(const std::string& code);  // сразу и запоминается в language.cfg
const std::string& language();
float coverage(const std::string& code);    // доля строк интерфейса, переведённых именно на этот язык (0…1)
std::string tr(const std::string& s);        // перевод одной строки так же, как в интерфейсе
void localizeNames(Node* root);              // имена новых объектов из палитры — на языке интерфейса (и пути суставов/телепортов)
bool languageCombo(const char* id, float width);   // выпадающий список языков (родные названия, доля перевода)
}
