// Quanta: запуск игры — дерево узлов, скрипты Lua, физика, таймеры, ввод, интерфейс поверх игры.
// Используется и внутри редактора (вкладка «Игра»), и в экспортированной игре.
#pragma once
#include "../scene/node.h"
#include "behaviors.h"
#include "crowd.h"
#include "night.h"
#include "../scene/world.h"
#include "physics.h"
#include <imgui.h>
#include <unordered_map>
#include <map>
#include <set>
#include <unordered_set>

struct lua_State;
namespace game {
// ---------------- настройки проекта (project.quanta) ----------------
struct Settings {
  std::string name = "Новый проект", mainScene, description;
  int width = 1152, height = 648; bool fullscreen = false;
  int frameLimit = 0;      // частота кадров: 0 — без ограничения (сколько тянет видеокарта), -1 — вертикальная синхронизация,
                           // -2 — синхронизация и на 3 кадра ниже частоты монитора (G-Sync/FreeSync), N — не больше N кадров/с
  bool framePacing = true; // ровный шаг времени: при ограничении кадров время кадра для анимации и физики — ровно период (дрожание часов не дёргает движение)
  bool frameStats = false; // поверх игры: частота кадров, 1% и 0,1% low, график времени кадра
  bool polyCounter = true; // поверх игры: счётчик полигонов в правом нижнем углу (в кадре и в сцене)
  float gravity = 9.8f; vec4 clearColor{.3f, .3f, .3f, 1};
  vec3 gravityDir{0, -1, 0};   // направление тяжести
  int physicsTps = 60;         // шагов физики в секунду
  crowd::Config crowd;         // «общий мозг толпы»
  lazy::Config lazy;           // «ленивый мир»: что не видно, то не обновляется
  int maxPhysicsSteps = 6;     // больше шагов за кадр не делается (иначе физика идёт медленнее настоящего времени)
  phys::Config phys;           // точные настройки решателя
  bool physInterp = true;  // сглаживание физики: между шагами физики (60 в секунду) положения тел и персонажей интерполируются — плавно при любой частоте кадров
  int quality = 4;         // качество графики: 0 низкое, 1 среднее, 2 высокое, 3 ультра, 4 ультра с лучами, 5 кино
  float renderScale = 1;   // масштаб рендера 3D (0.5..2): меньше — быстрее (TAA восстанавливает полное разрешение), больше 1 — суперсэмплинг
  float timeScale = 1;     // скорость игрового времени при запуске (0,0001…100); из Lua — Engine.time_scale
  float maxFrameDelta = .1f; // наибольший шаг времени кадра, с (0,001…1): после долгого кадра игра не «прыгает» дальше этого
  rnd::Tuning tune;          // точные настройки рендера поверх пресета качества
  bool dynamicRes = false; int targetFps = 60; float minScale = .5f;   // динамическое разрешение: масштаб снижается до minScale, пока видеокарта не успевает к целевому FPS, а с запасом растёт до renderScale
  // окно
  bool resizable = true, borderless = false, alwaysOnTop = false, maximized = false; int minWidth = 0, minHeight = 0; float windowOpacity = 1;
  int cursorMode = 0;      // мышь при запуске: 0 видна, 1 скрыта, 2 захвачена
  bool pauseUnfocused = false, muteUnfocused = false; int unfocusedFps = 0;   // окно не в фокусе: пауза, тишина, предел кадров (0 — как обычно)
  // звук
  float masterDb = 0, doppler = 0, soundDistScale = 1, pitchScale = 1; bool audioOn = true;
  // ввод
  float padDeadzone = .15f, padCurve = 1, padSens = 1, stickThreshold = .5f, triggerThreshold = .5f, mouseSens = 1; bool padInvertY = false;
  // скрипты
  float scriptHang = 5;    // скрипт висит дольше стольких секунд — ошибка вместо зависшей игры (0 — не следить)
  bool gcGenerational = true; int gcPause = 200, gcStep = 100; int maxErrors = 200;
  float particleScale = 1; // множитель числа частиц у всех испускателей
  // интерфейс игры (Control)
  int uiStretch = 0; float uiScale = 1, uiMin = 0, uiMax = 0, uiOpacity = 1, uiMargin = 0, label3dScale = 1; bool uiInteger = false, uiVisible = true;   // uiStretch: 0 целиком, 1 заполнить, 2 по высоте, 3 по ширине, 4 без масштаба
  // свет и камера во всех сценах
  float sunScale = 1, lampScale = 1, lampRange = 1, ambientScale = 1, reflectScale = 1, bounceScale = 1, skyScale = 1, fovAdd = 0, shakeScale = 1; int maxLights = 0;
  // железо
  int workers = 0, gpuIndex = -1, gpuQueue = 3, texMax = 0; bool gpuSaver = false;
  // игра целиком
  std::string version = "1.0", author; bool escQuits = false, logFile = false; int seed = 0, fixedFps = 0, luaMemory = 0;
  // звук и ввод: дополнительно
  int maxVoices = 0, sampleRate = 0, audioLatency = 0; float rolloff = 1, soundFade = 0, mouseSmooth = 0, wheelScale = 1; bool mouseInvertY = false, padOn = true, padSwap = false;
  night::Options night;    // «ночной оптимизатор»: с чем запускать бота
  std::vector<std::pair<std::string, std::vector<std::string>>> actions;   // действие → клавиши («W», «Space», «Mouse Left», «Pad A», «Pad LX-»)
  std::vector<std::pair<std::string, std::string>> autoload;              // имя → res://скрипт.lua (глобальные синглтоны)
};
void defaultActions(Settings& s);
bool loadSettings(const std::string& projectDir, Settings& s);
bool saveSettings(const std::string& projectDir, const Settings& s);
// ---------------- реестр настроек ----------------
// Каждая настройка описана один раз (settings.cpp): по таблице работают загрузка, сохранение, окно настроек с поиском, ключ --set и ProjectSettings в Lua
struct Setting {
  enum Kind { Bool, Int, Float, Enum, Color, Vec3, Text } kind; size_t at;          // at — смещение поля в Settings
  double lo = 0, hi = 0; const char* fmt = nullptr; const char* zero = nullptr;     // пределы; вид числа; подпись нуля («по качеству»)
  std::vector<std::pair<int, const char*>> opts; bool log = false;                  // варианты списка; ползунок в логарифмической шкале
  const char *sec = "", *key = "", *tab = "", *group = "", *label = "", *tip = "";
  bool (*show)(const Settings&) = nullptr;                                          // когда показывать (nullptr — всегда)
  void* ptr(Settings& s) const { return (char*)&s + at; } const void* ptr(const Settings& s) const { return (const char*)&s + at; }
  std::string path() const { return std::string(sec) + "/" + key; }
};
struct SettingPreset { const char *tab, *group, *label, *tip; void (*apply)(Settings&); };
const std::vector<Setting>& settingsTable(); const std::vector<SettingPreset>& settingPresets();
const Setting* findSetting(const std::string& path);   // «rendering/shadows/bias_scale»; раздел можно не писать, если ключ один такой
Var settingValue(const Settings& s, const Setting& d); bool setSettingValue(Settings& s, const Setting& d, const Var& v);   // с проверкой пределов
bool settingChanged(const Settings& s, const Setting& d); void resetSetting(Settings& s, const Setting& d);
extern std::vector<std::pair<std::string, std::string>> settingOverrides;   // из командной строки: --set ключ=значение
std::string keyName(int code);
// камера из объекта Camera3D: G — его мировое преобразование (как нарисовано), aspect — ширина/высота кадра.
// Учитывает режим поля зрения (по вертикали/горизонтали/фокусное расстояние), сдвиги h_offset/v_offset
void cameraFromNode(const Node* cn, mat4 G, float aspect, rnd::Camera& cam);
void applyLight(const Settings& s, world::Frame& f, vec3 eye);   // множители света из настроек проекта
int keyCode(const std::string& name);       // -1 — неизвестно
std::vector<std::string> allKeyNames();

// ---------------- события ввода ----------------
struct InputEvent { int type = 0; int code = 0; bool pressed = false, echo = false; vec2 pos, rel; };   // type: 0 клавиша, 1 кнопка мыши, 2 движение мыши, 3 колесо

struct ScriptError { std::string file; int line = 0; std::string msg; int count = 1; double time = 0; };

// ---------------- интерфейс поверх игры (Control) ----------------
namespace hud {
struct Rect { ImVec2 a, b; };
Rect rectOf(const Node* c, ImVec2 origin, ImVec2 size, float scale);
// рисует все Control-узлы дерева; при interactive — кнопки реагируют на мышь (pressed → emit)
using Emit = std::function<void(Node*, const char*, const Var*)>;   // сигнал с одним значением (toggled, value_changed…) или без
void draw(ImDrawList* dl, Node* root, ImVec2 origin, ImVec2 size, float scale, bool interactive,
          const Emit& emit, ImVec2 mouse, bool mouseDown, bool mouseReleased);
bool typing();         // в игре печатают в поле ввода (LineEdit) — клавиши не уходят в действия
extern ImFont* font;   // крупный шрифт для надписей игры
}

struct Runtime {
  Settings cfg;
  std::unique_ptr<Node> scene; std::string scenePath;           // текущая сцена (корень дерева)
  std::vector<std::unique_ptr<Node>> orphans;                    // созданы скриптом, ещё не в дереве
  std::vector<std::unique_ptr<Node>> autoloads;                  // синглтоны
  std::unordered_map<uint64_t, Node*> nodes;                     // все живые узлы
  lua_State* L = nullptr; bool memoryWarned = false, watched = false;
  phys::World world;
  // ввод (состояние для игры)
  bool key[1024] = {}, prevKey[1024] = {};
  // «только что нажато/отпущено» для _physics_process: копится между шагами физики, чтобы нажатие
  // не срабатывало по нескольку раз за кадр (несколько шагов) и не терялось (кадр без шага физики)
  bool physJustP[1024] = {}, physJustR[1024] = {}; vec2 mouse, motion, motionWas; float wheel = 0; int mouseMode = 0;   // 0 видимый, 1 скрытый, 2 захвачен
  float axis[8] = {}; std::vector<InputEvent> events;
  bool focused = false;
  // время
  double time = 0; float physAcc = 0; uint64_t frames = 0, physFrames = 0; float fps = 0, timeScale = 1;
  bool paused = false, quit = false, started = false, embedded = true;
  std::string changeTo; bool reload = false;
  // кадр
  rnd::Camera cam; mat4 view, proj; ImVec2 vpPos, vpSize{1, 1}; world::Frame frame;
  std::vector<ScriptError> errors; int errorsTotal = 0;
  // таймеры узлов Timer
  struct TimerSt { double left = 0; bool running = false; };
  std::unordered_map<uint64_t, TimerSt> timers;
  std::set<uint64_t> noProcess, noPhysics;                      // set_process(false)
  struct Pending { int ref = -1; double wake = 0; uint64_t node = 0; };
  std::vector<Pending> waiting;                                  // сопрограммы, ждущие время
  std::vector<int> threadPool;
  struct Delayed { double at; int fn; };
  std::vector<Delayed> delayed;                                  // create_timer(t, f)
  struct RayRes { bool hit = false; vec3 pos, normal; uint64_t collider = 0; };
  std::unordered_map<uint64_t, RayRes> rays; void updateRay(Node* n); bool wasPaused = false;
  float msScripts = 0, msPhysics = 0, msRender = 0;                // профайлер (сглаженные мс за кадр)
  // бюджет физики (см. update): средний шаг, шагов в прошлом кадре и разрешено сейчас; доля настоящего времени, которую физика успевает
  float msStep = 0, msUpdate = 0, physSpeed = 1, physLost = 0; int lastSteps = 0, maxSteps = 6; double speedReal = 0;
  // строка для «Статистики кадра»: на что уходит кадр на процессоре и что его ограничивает
  std::string perfLine() const;
  // подсказка в журнал, если кадров мало, а упор — в один поток процессора (не чаще раза в 30 с); вызывается раз в кадр
  void perfHint();
  double hintAt = -100, slowSince = -1;
  crowd::State crowd;                                            // карта проходимости, поля путей, общие решения
  struct Thought { int now = -1, old = -1; double at = -1e9; }; std::unordered_map<std::string, Thought> thoughts;   // brain() в Lua: решение и предыдущее (ссылки)
  beh::Data beh;                                                  // поведения: состояние, образцы спавнеров
  std::map<std::string, Var, std::less<>> vars;                  // переменные игры: game_get/game_set в Lua, «Подбираемое», {имя} в надписях
  // перевод игры: res://translations.csv (ключ,ru,en,kk,…) — tr("ключ") в Lua, надписи с текстом-ключом переводятся сами
  std::string locale; std::map<std::string, std::map<std::string, std::string>> translations;   // язык → (ключ → текст)
  void loadTranslations();
  std::string tr(const std::string& key) const;                  // перевод на текущий язык (нет — ключ как есть)
  std::string expand(const std::string& text) const;             // tr + подстановка {переменных}
  rnd::AutoScale dyn;                                               // динамическое разрешение: текущий масштаб, сглаженное время видеокарты
  // узлы со скриптами и лучами — готовыми списками: дерево обходится, только когда в нём что-то добавили или убрали
  struct Lists { uint64_t tree = 0, script = 0; const Node* root = nullptr; std::vector<uint64_t> scripts, rays; bool fluids = false; } lists; uint64_t scriptVer = 1; const Lists& listed();
  float stepDt = 1 / 60.f; bool inPhysics = false;              // шаг текущего вызова (_process / _physics_process)
  // сглаживание физики: узлы, сдвинутые последним шагом физики (local до и после шага, tver после); при рисовании — промежуточное
  // положение по доле накопленного времени до следующего шага. Сдвинутые после шага (в _process, из Lua) рисуются как есть
  struct Interp { uint32_t tver = 0; mat4 a, b; };
  std::unordered_map<uint64_t, Interp> interp; std::unordered_map<const Node*, mat4> interpL;
  std::vector<Node::Moved> moved; uint64_t bornAt = 0;            // кого сдвинул этот шаг; узлы новее bornAt появились на нём же
  std::unordered_set<uint64_t> interpSkip; bool interpTick = false;   // сброшены (телепорт) во время шага — этот шаг не сглаживается
  void interpBefore(); void interpAfter(); void interpFrame();
  void resetInterpolation(Node* n) { interp.erase(n->id); if (interpTick) interpSkip.insert(n->id); }

  Runtime(); ~Runtime();
  bool start(std::unique_ptr<Node> root, const std::string& path);   // дерево — копия сцены
  // dt — время кадра в секундах. Меньше 0 (по умолчанию) — Runtime сам меряет время между вызовами update по часам.
  // Раньше по умолчанию было 1/60: забытый dt привязывал время игры к числу кадров (при 240 к/с — в 4 раза быстрее)
  struct FrameIn { ImVec2 pos, size; bool focused = false, hovered = false; float dt = -1; };
  void update(const FrameIn& f);
  double clockPrev = -1;                                          // для FrameIn::dt < 0: время прошлого update (app::time)
  void render(VkCommandBuffer c, rnd::View* v, int slot, float dt);
  void drawHud(ImDrawList* dl, ImVec2 origin, ImVec2 size);
  void stop();
  // дерево
  Node* addChild(Node* parent, Node* child);                      // child — из сирот
  void enterTree(Node* n);                                        // скрипты, _ready (дети раньше родителей)
  void queueFree(Node* n);
  void flushFree();
  void registerNode(Node* n);
  void forget(Node* n);
  void emitSignal(Node* n, const std::string& sig, Node* arg = nullptr);
  void emitSignalVar(Node* n, const std::string& sig, const Var& v);   // сигнал с одним значением: toggled(вкл), value_changed(значение)…
  void applyWorld();   // тяготение и решатель физики — из настроек
  void error(const std::string& msg);
  bool actionPressed(const std::string& a, float* strength = nullptr) const;
  bool actionJust(const std::string& a, bool pressed) const;
  bool keyDown(int code) const;
  Node* currentCamera();
  void changeScene(const std::string& path);
  std::vector<uint64_t> pendingFree; bool weLocked = false, escReleased = false;
  bool mouseDownPrev = false;
};
int benchWorld(int n, double seconds); int worldTest(); int benchCrowd(int n, double seconds); int crowdTest(); std::unique_ptr<Node> livingWorld(int n, bool chars);   // world_test.cpp: замер и проверка без окна
extern Runtime* active;   // текущая запущенная игра (для привязок)
}
