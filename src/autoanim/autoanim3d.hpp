// AutoAnim 3D: модель или картинка -> тип существа -> скелет в объёме -> анимация в реальном времени.
// Оси: x вбок, y вверх, z вперёд (персонаж смотрит в +z).
#pragma once
#include "autoanim.hpp"
#include <functional>

namespace aa {
struct V3 { float x = 0, y = 0, z = 0; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
struct M3 { float m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; };             // поворот, по строкам
M3 operator*(const M3& a, const M3& b);
V3 operator*(const M3& a, V3 v);

constexpr int MaxJoints3 = 20;                                       // основные кости, которыми управляют движения; всего костей сколько угодно

struct Mesh3 {
    std::vector<V3> pos, normal; std::vector<V2> uv; std::vector<int> tris;
};
struct Skin3 { int bone[4]; float weight[4]; };
using Joint3 = Node;                                                 // кость i идёт от parent к i и вращается вокруг parent

struct Character3 {
    Kind kind = Limbless;
    std::array<float, KindCount> prob{};
    Mesh3 mesh;                                                      // размер 1, повёрнут лицом в +z
    std::vector<Joint3> joints; std::vector<V3> rest; std::vector<Skin3> skin;
    std::vector<int> order; int core = 0;                            // порядок обхода и число основных костей
    float groundPad = 0;
    std::vector<int> probe;                                          // выборка вершин для поиска опоры без полного скиннинга
    Character flat;                                                  // плоская проекция скелета для движений, видео и набросков

    // Любая модель: вершины и треугольники. Y вверх. Старый скелет не нужен.
    static Character3 fromMesh(Mesh3 m, const Brain& brain, int forceKind = -1, int bones = 0);
    // Объёмный герой из плоской картинки. backTexture: картинка для спины, uv ссылаются на обе половины (лицо слева, спина справа).
    static Character3 fromImage(const Image& im, const Brain& brain, Image& atlas, int forceKind = -1, int bones = 0);
    // человек с уже известными суставами и весами (встроенный манекен): лицом в +z, суставы в порядке skeleton(Humanoid) + носки
    static Character3 fromRig(Mesh3 m, std::vector<V3> joints, std::vector<Skin3> weights);
    bool ok() const { return !rest.empty(); }
    std::string why;                                                 // почему скелет именно такой
    void detail(int bones = 0);                                      // 0 = решает сама; число только для особых случаев
    void bind();                                                     // пересчитать веса по суставам
};

struct Pose3 {
    std::array<float, MaxJoints3> f{}, o{};   // гуманоид: угол вперёд и в сторону; остальные: два поворота кости
    float lean = 0, side = 0, twist = 0;      // корпус
    float headYaw = 0;                        // поворот головы, + влево (задаёт только игра)
    float curlR = .3f, curlL = .3f;           // пальцы: 0 раскрыты, 1 кулак
    float lift = 0, rot = 0, roll = 0, spin = 0, sx = 1, sy = 1, dx = 0;
};

class Animator3 {
public:
    void attach(const Character3* c);
    std::vector<Clip> clips;
    bool describe(const std::string& utf8, bool restart = false);    // «бежит вперёд и машет рукой, потом прыгает»
    void play(std::vector<Step> steps);
    void control(float x, float z, bool run, bool jump, bool attack, bool crouch); // направление в мире
    void followPath(std::vector<V3> groundPath);
    void holdPose(const Pose& sketchPose);
    void update(float dt);

    const std::vector<V3>& vertices() const { return out_; }
    const std::vector<V3>& normals() const { return nrm_; }
    const std::vector<V3>& joints() const { return jw_; }
    V3 position; float yaw = 0;                                      // куда смотрит: 0 = +z
    float viewYaw = 0;                                               // угол камеры: «вперёд» в тексте значит «от камеры»
    std::string status() const;
    // Для экспорта: повороты костей и корень без смещения по миру
    struct Frame { std::vector<M3> bone; std::vector<V3> off; V3 root; float sx, sy; };   // вершина = bone*v + off
    const Frame& frame() const { return fr_; }

    // --- управление из игры (движок сам двигает объект) ---
    bool inPlace = false;                 // без смещения по миру и без CPU-скиннинга: кости уходят на видеокарту
    bool noLift = false;                  // высоту задаёт физика игры (прыжок настоящий)
    float holdU = -1;                     // >= 0: застыть на этой доле действия (поза в воздухе)
    V3 carry;                             // насколько объект сдвинулся за кадр (в осях модели): косы и хвосты отстают
    void drive(const Step& s);            // «сейчас делай это»: то же действие не начинается заново, меняется только стиль
    float gaitSpeed() const { return vx_; }   // своя скорость шага, ростов в секунду (по опорной ноге)
    Act acting() const;                   // что делает сейчас
    std::function<void(Pose3&)> post;     // игра добавляет своё поверх позы (свои анимации по частям тела)
private:
    const Character3* c_ = nullptr; Animator text_;
    std::vector<Step> q_; size_t qi_ = 0; std::string last_;
    float t_ = 0, phase_ = 0, vx_ = 0, want_ = 0, plant_ = 0; int planted_ = -1, key_ = -1, ctlKey_ = -1; bool fresh_ = true, ctl_ = false, hold_ = false;
    Pose3 cur_, off_, held_; std::vector<V3> path_; float pathS_ = 0;
    std::vector<V3> out_, nrm_, jw_, tip_, sag_, sagV_; bool still_ = true; Frame fr_;
    Pose3 target(const Step& s, float dt, float& len, bool& loops);
    void head(const Step& s);
    void solve(const Pose3& p, float dt);
};

// GLB со скелетом, весами и запечёнными анимациями: Unity, Unreal, Godot, Blender.
struct BakeClip { std::string name, text; float seconds; };
bool exportGlb(const std::string& path, const Character3& c, const std::vector<BakeClip>& anims, const std::vector<Clip>& learned,
               const std::vector<uint8_t>& texturePng, const std::vector<std::array<float, 4>>& vertexColors);
} // namespace aa
