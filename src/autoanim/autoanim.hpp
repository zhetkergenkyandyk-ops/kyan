// AutoAnim: картинка -> тип существа -> скелет -> анимация в реальном времени.
// Ядро на чистом C++17, без внешних библиотек.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace aa {

struct V2 { float x = 0, y = 0; };
inline V2 operator+(V2 a, V2 b) { return {a.x + b.x, a.y + b.y}; }
inline V2 operator-(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
inline V2 operator*(V2 a, float k) { return {a.x * k, a.y * k}; }

struct Image { int w = 0, h = 0; std::vector<uint8_t> rgba; };       // 4 байта на пиксель
struct Mask  { int w = 0, h = 0; std::vector<uint8_t> v; };          // 1 = персонаж

enum Kind { Humanoid, Quadruped, Winged, Serpent, ManyLegs, Limbless, KindCount };
const char* kindName(Kind k);
constexpr int MaxJoints = 18;

// ---------- Восприятие ----------
Mask segment(const Image& im, float tolerance = 38);                 // отделить персонажа от фона

struct Guess {
    Kind kind = Limbless;
    std::array<float, KindCount> prob{};
    std::vector<V2> joints;                                          // в пикселях картинки
};

class Brain {                                                        // свёрточная сеть, 2 млн весов
public:
    bool load(const std::string& path);
    bool loadMemory(const void* data, size_t bytes);                  // веса, встроенные в программу
    Guess look(const Mask& m, int forceKind = -1) const;             // -1: тип решает сама сеть
    bool ready() const { return !w_.empty(); }
private:
    std::vector<float> w_;
};

// ---------- Персонаж ----------
struct Joint { const char* name; int parent; int role; bool rigid; bool followsTrunk; int layer; };
const std::vector<Joint>& skeleton(Kind k);

struct Vertex { V2 pos, uv; int bone[4]; float weight[4]; };

// Кость готового скелета. Первые кости основные, дальше идут дополнительные: их может быть сколько угодно.
enum Drive : uint8_t { DriveCore, DriveBend, DriveLoose, DriveFinger, DriveCopy };
struct Node {
    std::string name; int parent = -1; bool rigid = false;
    Drive drive = DriveCore;             // Bend: часть изгиба основной кости, Loose: пружинит, Finger: сгибается, Copy: повторяет другую
    int core = 0, follow = -1;           // чья часть; чей поворот повторяет
    float t = 1, side = 0; int group = 0; // group: одна цепочка = одна группа
};

struct Character {
    Kind kind = Limbless;
    std::array<float, KindCount> prob{};
    std::vector<V2> rest;                // суставы в покое: рост/длина = 1, ось y вниз
    std::vector<float> restAngle;        // угол кости: 0 = вниз, + = вправо
    std::vector<Vertex> verts;
    std::vector<int> tris;               // отсортированы от дальних к ближним
    float groundPad = 0, legLength = .4f;
    bool mirrored = false;               // исходник смотрел влево
    Mask mask; std::vector<V2> pixelJoints; float scale = 1; V2 origin;
    std::vector<Node> nodes; std::vector<V2> nodeRest; std::vector<int> order;   // полный скелет, веса вершин ссылаются на него
    int bones = 0;                       // 0 = решает сама; число только для особых случаев

    static Character build(const Image& im, const Brain& brain, int forceKind = -1, int bones = 0);
    void rebuild(const std::vector<V2>& pixelJoints);                // после ручной правки костей
    bool saveLabel(const std::string& path) const;                   // пример для дообучения
    std::string toJson() const;                                      // меш, веса и скелет для своего движка
};

// ---------- Движение ----------
struct Pose {
    std::array<float, MaxJoints> w{};    // поворот кости относительно покоя
    float lift = 0, rot = 0, sx = 1, sy = 1, dx = 0;
};

struct Clip {                            // движение, выученное из видео или набросков
    std::string name; Kind kind = Humanoid; float fps = 15; bool loop = true;
    std::vector<Pose> frames;
    bool save(const std::string& path) const;
    static bool load(const std::string& path, Clip& out);
};
Clip learnFromVideo(const std::vector<Image>& frames, float fps, const Character& ch, const Brain& b, std::string name);
bool poseFromSketch(const Image& sketch, const Character& ch, const Brain& b, Pose& out);
Clip clipFromPoses(const std::vector<Pose>& keys, float secondsPerKey, Kind k, std::string name);

enum Act { Idle, Walk, Run, Jump, Crouch, Slash, Punch, Kick, Wave, Dance, Die, Hit, Sit, Sleep, Fly, Swim,
           Climb, Roll, Spin, Cast, Throw, Block, Cheer, Push, Crawl, Sneak, Learned, ActCount };

struct Style { float speed = 1, amp = 1, droop = 0, bounce = 0, sway = 0, limp = 0; };

struct Step {                            // один шаг сценария
    Act base = Idle, over = ActCount;    // over: действие рук поверх движения ног
    int clip = -1, repeat = 1, dir = 0;  // dir: -1 влево, 1 вправо, 0 как было
    char heading = 0;                    // для 3D: 'L', 'R', 'F' вперёд, 'B' назад
    float seconds = 0;                   // 0 = по умолчанию
    Style style;
};

class Animator {
public:
    void attach(const Character* c);
    std::vector<Clip> clips;

    // «бежит вправо и машет рукой, потом прыгает». Можно вызывать каждый кадр: повтор той же фразы игнорируется.
    bool describe(const std::string& utf8, bool restart = false);
    std::vector<Step> parse(const std::string& utf8) const;
    void play(std::vector<Step> steps);
    void control(float moveX, bool run, bool jump, bool attack, bool crouch); // клавиатура или геймпад
    void followPath(std::vector<V2> path);                           // нарисованный путь, координаты мира
    void holdPose(const Pose& p);

    void update(float dt);
    const std::vector<V2>& vertices() const { return out_; }         // готовые вершины в мире
    const std::vector<V2>& joints() const { return jw_; }
    V2 position{0, 0};
    float facing = 1;
    std::string status() const;
    std::string bakeJson(const std::string& text, float seconds, float fps) const;
private:
    const Character* c_ = nullptr;
    std::vector<Step> q_; size_t qi_ = 0; std::string last_;
    float t_ = 0, phase_ = 0, vx_ = 0; int planted_ = -1; float plantX_ = 0; int punch_ = 0;
    Pose cur_, off_; bool fresh_ = true; int key_ = -1;
    std::vector<V2> path_; float pathS_ = 0; bool hold_ = false; Pose held_;
    bool ctl_ = false; int ctlKey_ = -1;
    std::vector<V2> out_, jw_, tip_, sag_, sagV_; bool still_ = true;
    Pose target(const Step& s, float dt, float& len, bool& loops);
    void restartStep();
    void solve(const Pose& p, float dt);
};
const char* actName(Act a);
void evalAct(const Character& c, Act a, Pose& p, float phase, float t, float u, const Style& st); // одна поза одного действия
} // namespace aa
