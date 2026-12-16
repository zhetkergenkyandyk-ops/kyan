// Внутреннее состояние редактора (общее для панелей)
#pragma once
#include "editor.h"
#include "ui.h"
#include "../core/util.h"
#include "../scene/node.h"
#include "../scene/world.h"
#include "../render/renderer.h"
#include "../game/runtime.h"
#include "../game/lua_api.h"
#include <memory>
#include <map>
#include <set>
#include <functional>
#include <imgui_stdlib.h>
#include <TextEditor.h>
namespace ed {
struct Cam {
  vec3 pivot{0, .5f, 0}; float dist = 7, yaw = .75f, pitch = -.42f; bool ortho = false; float fov = 75;
  mat4 basis() const { return rotY(yaw) * rotX(pitch); }
  vec3 fwd() const { return -basis().col(2); }
  vec3 eye() const { return pivot - fwd() * dist; }
  mat4 view() const { mat4 B = basis(); vec3 e = eye(); B.m[12] = e.x; B.m[13] = e.y; B.m[14] = e.z; return inverse(B); }
};
struct SceneTab {
  std::unique_ptr<Node> root; std::string path;          // res://…tscn ("" — не сохранена)
  std::string stable, saved;                              // текст на момент последней фиксации / сохранения
  struct Snap { std::string text, label; std::vector<std::string> sel; };
  std::vector<Snap> undo, redo; std::vector<uint64_t> sel;
  Cam cam; bool camInit = false, pending = false; std::string pendingLabel;
  bool dirty() const { return pending || stable != saved; }
  std::string name() const;
};
struct ScriptTab {
  std::string path; std::unique_ptr<TextEditor> te; std::string saved; int64_t mtime = 0;
  int errLine = 0; std::string errMsg; std::string checked; double editT = 0; bool isDirty = false, conflict = false;
  bool dirty() const { return isDirty; }
};
struct ScriptInfo { int64_t mt = -1; std::vector<lapi::Export> ex; std::string err; };

struct State {
  std::string projDir; game::Settings cfg;
  std::vector<std::unique_ptr<SceneTab>> tabs; int cur = -1, selectTab = -1;
  int ws = 1;                                             // 0 2D, 1 3D, 2 Скрипт, 3 Игра
  std::vector<std::unique_ptr<ScriptTab>> scripts; int curScript = -1;
  // игра
  std::unique_ptr<game::Runtime> game; rnd::View* gameView = nullptr; bool remote = false; uint64_t remoteSel = 0; std::string gameScene;
  bool gameFocusReq = false;
  rnd::View* view3d = nullptr; rnd::View* preview = nullptr;
  // вывод
  struct Line { LogLevel lv; std::string text; int count = 1; };
  std::vector<Line> log; bool logToBottom = true; bool logShow[4] = {true, true, true, true}; std::string logSearch;
  int nErr = 0, nWarn = 0;
  // разное
  bool quit = false, manager = false, closeAsked = false; std::string clipboard; float dt = 1 / 60.f; double time = 0;
  std::vector<std::string> recentScenes, recentTypes;
  // окна
  bool winSettings = false, winExport = false, winAbout = false, winDocs = false, winEditorSettings = false, winQuickOpen = false;
  std::string docsFocus;
  // вьюпорт
  bool previewSun = true, previewEnv = true, showGrid = true, showGizmos = true, showStats = false, realtime = true; int debugMode = 0;
  bool showPolys = true;  // счётчик полигонов в правом нижнем углу вьюпорта и окна игры; запоминается в editor_settings.cfg
  int viewQuality = -1;   // качество вьюпорта (−1 — ещё не выбрано: «Ультра (RT)», без лучей — «Ультра»); запоминается в editor_settings.cfg
  float viewScale = -1;   // масштаб рендера вьюпорта (до 2 — суперсэмплинг; 0 — «Авто»: запас видеокарты — на чёткость; −1 — ещё не выбран); запоминается
  bool vsync = false, bgEconomy = false;   // настройки редактора: вертикальная синхронизация, экономия в фоне (обе выключены — без ограничений)
  int tool = 1; bool localSpace = false, snap = false; float snapT = 1, snapR = 15, snapS = .1f; bool camPreview = false;
  float flySpeed = 4; world::Preview pv;
  // точность (Настройки редактора → Точность; запоминаются в editor_settings.cfg)
  int numDecimals = 4, angDecimals = 2;   // знаков после запятой в числах и углах
  float dragSpeed = 1;                     // множитель скорости перетаскивания чисел (Shift — ×10, Alt — ×0,1)
  bool allProps = true;                    // показывать все свойства сразу (без «Ещё N свойств»)
  float nudgeT = .1f;                      // шаг стрелок/PgUp/PgDn при выключенной привязке, м
  bool trimZeros = false;                  // не показывать нули в конце (1,5 вместо 1,5000)
  bool wheelStep = true;                   // Ctrl + колесо над числом — шаг ± (Shift ×10, Alt ×0,1)
  bool stepButtons = false;                // кнопки − и + у чисел
  bool overMax = true;                     // формулой можно задать больше рекомендуемого максимума (не у углов и долей)
  bool colorNumbers = true;                // цвет — сразу числами R G B A (0–1), а не только образцом
  bool showWorld = true;                   // строки «в мире» у 3D-объектов внутри родителя
  bool lockScale = false;                  // масштаб и размер меняются пропорционально по всем осям
  float labelFrac = .42f;                  // ширина столбца подписей в инспекторе (доля ширины)
  // оболочка: панели и инструменты
  // по умолчанию открыто только нужное каждый день; остальное — «Вид → Панели» или кнопка «Панели» слева
  bool pAssets = false, pProfiler = false, pConsole = false, pRender = false, pSearch = false, pTodo = false, pStats = false, pCheck = false, pParts = true;
  bool pNode = true, pHistory = false, pDebugger = false;  // «События», «История», «Отладчик» (открывается сам при ошибке в игре)
  bool winPalette = false, zen = false; int toastN = 0; std::string toast; double toastT = -10;
  std::vector<float> frameHist; std::vector<std::string> consoleHist; struct CLine { int kind; std::string text; }; std::vector<CLine> console;
  // файловая система
  std::string fsDir = "res://", fsSel; uint64_t fsGen = 0;
  std::map<std::string, ScriptInfo> scriptInfo;
  float uiScale = 1; int layoutVersion = 0; bool resetLayout = false;
  bool gizmoUsing = false;
  bool dragSurface = true;                               // перетаскивание мышью ставит объект на поверхность под курсором
  std::string notice; bool noticeOpen = false;
  uint64_t inspectId = 0;                                // что показывает инспектор (объект), 0 — выделенный
};
extern State S;

// сцена и выделение
SceneTab* tab();
Node* root();
Node* findId(uint64_t id);
Node* selected();
std::vector<Node*> selection();
std::vector<Node*> topSelection();                         // без потомков выделенных
void select(Node* n, bool add = false);
void deselect();
bool isSelected(const Node* n);
void changed(const char* label);                           // правка → точка отмены в конце кадра
void commit();
void undo(); void redo(); void undoTo(int index);         // index — сколько оставить в undo
void markAllDirty();
// файлы сцен
void newScene();
bool openScene(const std::string& res);
bool saveTab(SceneTab* t, bool as);
void saveAll();
void closeTab(int i, bool force = false);
void addRecentScene(const std::string& res);
// объекты
Node* addNode(const std::string& type, Node* parent, bool selectIt = true);
void deleteSelection();
void duplicateSelection();
void copySelection(bool cut);
void pasteNodes();
Node* instanceScene(const std::string& res, Node* parent);
void changeType(Node* n, const std::string& type);
void makeRoot(Node* n);
void saveBranch(Node* n, const std::string& res);
// запуск
void play(int mode, const std::string& custom = "");     // 0 главная сцена, 1 текущая, 2 указанная
void stopGame();
// скрипты
void openScript(const std::string& res, int line = 0);
void saveScripts();
bool scriptsDirty();
void attachScriptDialog(Node* n);
const ScriptInfo& scriptInfo(const std::string& res);
std::string scriptTemplate(const std::string& type, bool empty);
// диалоги
void ask(const std::string& title, const std::string& text, const std::vector<std::string>& buttons, std::function<void(int)> cb);
void notice(const std::string& text);
void resDialog(bool save, const std::string& title, const std::string& filter, const std::string& def, std::function<void(const std::string&)> cb);
void openCreateDialog(int mode, Node* target = nullptr);  // 0 добавить ребёнка, 1 корень, 2 сменить тип
bool quickPick(const char* id, const std::string& filter, std::string& out);   // всплывающий список файлов
std::vector<std::string> projectFiles(const std::string& filter = "");
void importExternal(const std::vector<std::string>& paths, const std::string& toRes);
std::string pickExternalFile(const std::string& title, const std::string& patterns);   // системный диалог: файл вне проекта
// панели
void sceneDock(); void inspectorDock(); void nodeDock(); void historyDock(); void fsDock();
void viewport3d(VkCommandBuffer c); void canvas2d(); void scriptWorkspace(); void gameWorkspace(VkCommandBuffer c);
void outputPanel(); void debuggerPanel();
void assetsPanel(); void profilerPanel(); void consolePanel(); void renderPanel(); void renderPopupBody(); const char* qualityName(int q); void searchPanel(); void todoPanel(); void statsPanel(); void checkerPanel(); int checkBeforePlay();
void menuBarTools(); void activityBar(); void statusBar(); void commandPalette(); void showToast(const std::string& t);
void openFolderExternally(const std::string& dir); void drawExtraPanels(); void panelsMenu(); void openPanel(const char* id); void testConsole(const std::string& code);
std::string openPanelsList(); void setOpenPanels(const std::string& list);   // открытые панели — в editor_state.cfg проекта
void requestInstance();                                                        // «Добавить экземпляр сцены…» (выбор в «Иерархии»)
void toProjectManager();                                                       // в список проектов (спросит про несохранённое)
void openResFile(const std::string& res); void resFileMenu(const std::string& res, bool dir);
void createDialog(); void scriptDialogs(); void docsWindow(); void fsDialogs();
// оформление
const char* classIcon(const std::string& type);
const char* classTitle(const std::string& type);   // «Модель», «Коллайдер»… (имя класса, если названия нет)
const char* fileIcon(const std::string& path);
bool toolButton(const char* id, const char* icon, const char* tip, bool active = false);
void sectionHeader(const char* text, const char* icon);
std::string humanName(const std::string& prop);
Node* inspected();
void openInspectorFor(Node* n);
// предпросмотр окна игры (рамка в 2D)
vec2 gameSize();
// быстрое создание (create.cpp)
struct QuickItem { const char* id; const char* icon; const char* title; const char* group; const char* desc = ""; const char* tags = ""; };   // tags — слова для поиска
void partsPanel();                                         // панель «Части»: плитки с поиском, щелчок — создать, перетаскивание во вьюпорт — поставить
bool fuzzyMatch(const std::string& hay, const std::string& q);   // все слова запроса есть в строке (без учёта регистра, кириллица тоже)
const std::vector<QuickItem>& quickItems();
void controlDefaults(Node* n);                             // размеры нового элемента интерфейса
Node* ensureRoot3D();                                      // корень 3D-сцены (создаётся, если сцена пуста)
Node* quickCreate(const std::string& id, const vec3* at = nullptr, bool surface = true);   // at — точка в мире (иначе перед камерой)
void starterScene(int kind);                               // 0 3D-мир, 1 открытый мир, 2 пустой 3D, 3 интерфейс, 4 витрина графики, 5 витрина природы
bool quickCreateMenu(const vec3* at);                      // пункты меню «Создать» (внутри BeginMenu/BeginPopup)
// точные поля чисел (numfield.cpp): перетаскивание (Shift ×10, Alt ×0,1), Ctrl+щелчок или двойной щелчок — ввод формулы
// с единицами («25 см», «1/3», «+=0,5», «45°»), Ctrl+колесо — шаг; значение хранится полностью
struct NumOpt {
  double mn = -1e300, mx = 1e300;          // диапазон перетаскивания (рекомендуемый)
  double hardMn = -1e300, hardMx = 1e300;  // что можно задать формулой
  double step = 0;                         // шаг колеса и кнопок (0 — скорость перетаскивания)
  int decimals = 4; std::string prefix, suffix;   // показ (prefix — отступ под подпись оси)
  bool angle = false;                      // поле в градусах (единицы rad/turn переводятся)
  bool fill = false;                       // полоса заполнения (доли 0–1)
  bool buttons = false;                    // кнопки − и +
};
bool numDouble(const char* id, double& v, float speed, const NumOpt& o, float width);
bool numInt(const char* id, int64_t& v, float speed, int64_t mn, int64_t mx, float width, const char* suffix = "");
bool numEditing();                                         // открыт ввод формулы (Esc закрывает его, а не окно)
void numHelpTooltip();                                     // подсказка по формулам и единицам
std::string numFormat(double v, int decimals, const std::string& suffix, bool active);   // «%.4f м» (без нулей в конце, если так настроено)
}
