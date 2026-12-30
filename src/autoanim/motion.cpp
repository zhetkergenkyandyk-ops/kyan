// Движение: разбор описания, процедурные анимации для каждого типа тела, плавные переходы, скиннинг.
#include "autoanim.hpp"
#include <algorithm>
#include <cmath>
#include <sstream>
namespace aa {
static const float PI = 3.14159265f;
const char* actName(Act a) {
    static const char* n[] = {"стоит", "идёт", "бежит", "прыгает", "присел", "рубит", "бьёт кулаком", "бьёт ногой", "машет", "танцует", "падает", "получил удар", "сидит", "спит", "летит", "плывёт",
        "лезет вверх", "кувырок", "кружится", "колдует", "бросает", "защищается", "радуется", "толкает", "ползёт", "крадётся", "выученное", ""};
    return n[a];
}
static bool upper(Act a) { return a == Slash || a == Punch || a == Wave || a == Cast || a == Throw || a == Block || a == Cheer; }
static bool loco(Act a) { return a == Walk || a == Run || a == Fly || a == Swim || a == Push || a == Crawl || a == Sneak || a == Climb; }

// ================= Понимание текста =================
static std::u32string decode(const std::string& s) {
    std::u32string o;
    for (size_t i = 0; i < s.size();) { unsigned char c = s[i]; int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4; char32_t v = n == 1 ? c : c & (0xFF >> (n + 1));
        for (int k = 1; k < n && i + k < s.size(); k++) v = (v << 6) | (s[i + k] & 0x3F);
        i += n; if (v >= 'A' && v <= 'Z') v += 32;
        if (v >= 0x410 && v <= 0x42F) v += 32;
        if (v == 0x401 || v == 0x451) v = 0x435;
        o += v; }
    return o;
}
static bool starts(const std::u32string& w, const std::u32string& p) { return w.compare(0, p.size(), p) == 0; }
struct Word { const char32_t* stem; Act act; };
static const Word WORDS[] = {   // начала слов; длинные стоят раньше коротких
    {U"подпрыг", Jump}, {U"прыг", Jump}, {U"прыж", Jump}, {U"скач", Jump}, {U"скак", Jump}, {U"jump", Jump}, {U"hop", Jump}, {U"leap", Jump},
    {U"крад", Sneak}, {U"подкрад", Sneak}, {U"sneak", Sneak}, {U"ползет", Crawl}, {U"ползи", Crawl}, {U"ползти", Crawl}, {U"ползает", Crawl}, {U"ползут", Crawl}, {U"crawl", Crawl},
    {U"присед", Crouch}, {U"присел", Crouch}, {U"пригн", Crouch}, {U"пригиб", Crouch}, {U"crouch", Crouch}, {U"squat", Crouch},
    {U"бежи", Run}, {U"бежа", Run}, {U"бега", Run}, {U"бегу", Run}, {U"бег", Run}, {U"беги", Run}, {U"побеж", Run}, {U"убега", Run}, {U"пробеж", Run}, {U"мчит", Run}, {U"несет", Run}, {U"спринт", Run}, {U"галоп", Run}, {U"run", Run}, {U"sprint", Run},
    {U"идет", Walk}, {U"иди", Walk}, {U"идти", Walk}, {U"идут", Walk}, {U"ходи", Walk}, {U"ходь", Walk}, {U"шага", Walk}, {U"гуля", Walk}, {U"брод", Walk}, {U"бредет", Walk}, {U"подход", Walk}, {U"марш", Walk}, {U"walk", Walk}, {U"go", Walk},
    {U"рубит", Slash}, {U"руби", Slash}, {U"режет", Slash}, {U"меч", Slash}, {U"атак", Slash}, {U"замах", Slash}, {U"slash", Slash}, {U"attack", Slash}, {U"кусает", Slash}, {U"укус", Slash}, {U"клюет", Slash}, {U"жалит", Slash},
    {U"кулак", Punch}, {U"боксир", Punch}, {U"дерет", Punch}, {U"бьет", Punch}, {U"бей", Punch}, {U"удар", Punch}, {U"дар", Punch}, {U"punch", Punch}, {U"hit", Punch}, {U"fight", Punch},
    {U"пинает", Kick}, {U"пинок", Kick}, {U"пни", Kick}, {U"kick", Kick}, {U"маше", Wave}, {U"маха", Wave}, {U"помах", Wave}, {U"машу", Wave}, {U"здоров", Wave}, {U"привет", Wave}, {U"wave", Wave},
    {U"танц", Dance}, {U"пляш", Dance}, {U"dance", Dance}, {U"умир", Die}, {U"умер", Die}, {U"погиб", Die}, {U"пада", Die}, {U"упа", Die}, {U"fall", Die}, {U"die", Die}, {U"dead", Die},
    {U"ранен", Hit}, {U"получа", Hit}, {U"получи", Hit}, {U"урон", Hit}, {U"вздраг", Hit}, {U"hurt", Hit}, {U"damage", Hit}, {U"сади", Sit}, {U"сиди", Sit}, {U"сел", Sit}, {U"сядь", Sit}, {U"sit", Sit},
    {U"спит", Sleep}, {U"спать", Sleep}, {U"спи", Sleep}, {U"лежи", Sleep}, {U"ложит", Sleep}, {U"лег", Sleep}, {U"засып", Sleep}, {U"sleep", Sleep}, {U"lie", Sleep},
    {U"лети", Fly}, {U"лета", Fly}, {U"взлет", Fly}, {U"пари", Fly}, {U"fly", Fly}, {U"плыв", Swim}, {U"плава", Swim}, {U"swim", Swim}, {U"лезет", Climb}, {U"лезь", Climb}, {U"карабк", Climb}, {U"взбира", Climb}, {U"climb", Climb},
    {U"кувыр", Roll}, {U"перекат", Roll}, {U"сальто", Roll}, {U"кати", Roll}, {U"roll", Roll}, {U"flip", Roll}, {U"кружи", Spin}, {U"крути", Spin}, {U"верти", Spin}, {U"вращ", Spin}, {U"spin", Spin},
    {U"колд", Cast}, {U"магi", Cast}, {U"маги", Cast}, {U"заклин", Cast}, {U"cast", Cast}, {U"magic", Cast}, {U"броса", Throw}, {U"броси", Throw}, {U"кида", Throw}, {U"кину", Throw}, {U"метает", Throw}, {U"throw", Throw},
    {U"блок", Block}, {U"защищ", Block}, {U"закрыв", Block}, {U"block", Block}, {U"радуе", Cheer}, {U"ликует", Cheer}, {U"побед", Cheer}, {U"cheer", Cheer}, {U"celebrat", Cheer},
    {U"толка", Push}, {U"push", Push}, {U"стои", Idle}, {U"стоя", Idle}, {U"стой", Idle}, {U"стоп", Idle}, {U"ждет", Idle}, {U"замер", Idle}, {U"остан", Idle}, {U"idle", Idle}, {U"stop", Idle}, {U"stand", Idle}, {U"wait", Idle}};

std::vector<Step> Animator::parse(const std::string& utf8) const {
    std::u32string s = decode(utf8); std::vector<std::u32string> tok; std::u32string cur;
    auto flush = [&] { if (!cur.empty()) tok.push_back(cur); cur.clear(); };
    for (char32_t c : s) { bool letter = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (c >= 0x430 && c <= 0x44F); if (letter) cur += c; else { flush(); if (c == ',' || c == '.' || c == ';' || c == '>' || c == '\n') tok.push_back(U","); } }
    flush();
    // выученные движения узнаются по названию
    std::vector<int> learned(tok.size(), -1); std::vector<char> eaten(tok.size(), 0);
    for (size_t k = 0; k < clips.size(); k++) { std::vector<std::u32string> nm; std::u32string w; for (char32_t c : decode(clips[k].name) + U" ") { if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || (c >= 0x430 && c <= 0x44F)) w += c; else if (!w.empty()) { nm.push_back(w.substr(0, w.size() > 4 ? std::max<size_t>(4, w.size() - 2) : w.size())); w.clear(); } }
        if (nm.empty() || (c_ && clips[k].kind != c_->kind)) continue;
        for (size_t i = 0; i + nm.size() <= tok.size(); i++) { bool ok = true; for (size_t j = 0; j < nm.size(); j++) if (!starts(tok[i + j], nm[j]) || eaten[i + j]) ok = false; if (ok) { learned[i] = (int)k; for (size_t j = 0; j < nm.size(); j++) eaten[i + j] = 1; } } }
    std::vector<Step> out; Step st; Style mood; bool has = false, neg = false, sync = false; int num = 0, dir = 0; char head = 0; Style loc = mood;
    auto apply = [&](Step& x) { x.style = loc; if (dir) x.dir = dir; if (head) x.heading = head; };
    auto push = [&] { if (has) { apply(st); out.push_back(st); } st = Step(); has = false; loc = mood; dir = 0; head = 0; };
    auto add = [&](Act a, int clip) {
        if (neg) { neg = false; return; }
        if (has && a == st.base && a != Learned) return;
        if (has && a == Punch && st.over == Slash) return;                      // «бьёт мечом»
        if (has && st.over == Punch && a == Slash) { st.over = Slash; return; }
        if (has && st.over == a) return;
        if (has && st.base == Hit && a == Punch) return;                       // «получает удар»
        bool canMerge = has && a != Learned && st.base != Learned && ((upper(a) && st.over == ActCount) || (sync && !upper(a) && st.over != ActCount && st.base == Idle));
        if (has && !canMerge) { int keep = st.dir ? st.dir : dir; char kh = head; push(); st.dir = keep; st.heading = kh; }
        if (upper(a)) st.over = a; else st.base = a;
        st.clip = clip; has = true; sync = false;
        if (num > 0) { st.repeat = std::min(num, 50); num = 0; }
    };
    for (size_t i = 0; i < tok.size(); i++) {
        const auto& w = tok[i]; auto is = [&](std::initializer_list<const char32_t*> l) { for (auto p : l) if (starts(w, p)) return true; return false; }; auto eq = [&](std::initializer_list<const char32_t*> l) { for (auto p : l) if (w == p) return true; return false; };
        if (learned[i] >= 0) { add(Learned, learned[i]); continue; }
        if (eaten[i]) continue;
        if (eq({U",", U"потом", U"затем", U"then", U"после", U"дальше"})) { push(); neg = false; continue; }
        if (eq({U"не", U"not", U"без", U"dont"})) { neg = true; continue; }
        if (eq({U"и", U"and", U"while", U"пока", U"одновременно", U"с", U"в"})) { sync = true; continue; }
        if (w[0] >= '0' && w[0] <= '9') { num = 0; for (char32_t c : w) if (c >= '0' && c <= '9' && num < 1000) num = num * 10 + int(c - '0'); continue; }
        const char32_t* nums[] = {U"один", U"два", U"три", U"четыре", U"пять", U"шесть", U"семь", U"восемь", U"девять", U"десять"}; bool isNum = false;
        for (int k = 0; k < 10; k++) if (w == nums[k]) { num = k + 1; isNum = true; }
        if (w == U"дважды" || w == U"twice") { num = 2; isNum = true; if (has) { st.repeat = 2; num = 0; } }
        if (w == U"трижды") { num = 3; isNum = true; if (has) { st.repeat = 3; num = 0; } }
        if (isNum) continue;
        if (is({U"секунд", U"second"}) || eq({U"сек", U"с"})) { if (num) st.seconds = (float)std::min(num, 120); num = 0; continue; }
        if (eq({U"раз", U"раза", U"times"})) { if (num) st.repeat = std::min(num, 50); num = 0; continue; }
        if (is({U"назад", U"back"})) { dir = -1; head = 'B'; continue; }
        if (is({U"вперед", U"forward"})) { dir = 1; head = 'F'; continue; }
        if (is({U"влево", U"налево", U"left"})) { dir = -1; head = 'L'; continue; }
        if (is({U"вправо", U"направо", U"right"})) { dir = 1; head = 'R'; continue; }
        if (is({U"быстр", U"стремит", U"резко", U"fast", U"quick"})) { loc.speed *= 1.45f; continue; }
        if (is({U"медлен", U"тихо", U"осторож", U"slow", U"careful"})) { loc.speed *= .6f; continue; }
        if (is({U"сильн", U"мощн", U"высок", U"широк", U"яростн", U"злобн", U"strong", U"high", U"angr"})) { loc.amp *= 1.35f; continue; }
        if (is({U"слаб", U"слегка", U"чуть", U"weak"})) { loc.amp *= .6f; continue; }
        if (is({U"груст", U"печал", U"уныл", U"sad"})) { loc.droop = 1; loc.speed *= .75f; loc.amp *= .75f; continue; }
        if (is({U"устал", U"измуч", U"tired"})) { loc.droop = .8f; loc.sway = .4f; loc.speed *= .65f; loc.amp *= .8f; continue; }
        if (is({U"весел", U"радостн", U"счастлив", U"happ", U"joy"})) { loc.bounce = 1; loc.amp *= 1.15f; continue; }
        if (is({U"пьян", U"шата", U"drunk"})) { loc.sway = 1; loc.speed *= .8f; continue; }
        if (is({U"хрома", U"limp"})) { loc.limp = 1; loc.speed *= .8f; if (!has) add(Walk, -1); continue; }
        if (is({U"ног"}) && has && st.over == Punch) { st.over = ActCount; st.base = Kick; continue; }   // «бьёт ногой»
        for (auto& k : WORDS) if (starts(w, k.stem)) { add(k.act, -1); break; }
    }
    push(); return out;
}

// ================= Процедурные движения =================
static float ease(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3 - 2 * t); }
static float pulse(float u, float a, float b) { return ease(u / a) * (1 - ease((u - b) / (1 - b))); }
struct Body {
    const Character& c; Pose& p; float ph, t, A; const Style& s;
    void dir(int j, float th) { p.w[j] = -(th - c.restAngle[j]); }           // поставить кость под углом: 0 вниз, + вперёд
    void add(int j, float d) { p.w[j] += d; }
};
static void armL(Body& b, float a, float f) { b.dir(3, a); b.dir(4, f); }
static void armR(Body& b, float a, float f) { b.dir(5, a); b.dir(6, f); }
static void legs(Body& b, float a, float ka, float d, float kd) { b.dir(7, a); b.dir(8, a - ka); b.dir(9, d); b.dir(10, d - kd); }

static void human(Body& b, Act a, float u) {
    float t = b.t, ph = b.ph, A = b.A; auto S = [](float x) { return std::sin(x); };
    float br = S(t * 2.1f);
    auto stand = [&](float sq) { b.dir(7, -.1f - .85f * sq); b.dir(8, -.06f + .55f * sq); b.dir(9, .1f + .85f * sq); b.dir(10, .06f - .55f * sq); };
    stand(0); armL(b, -.28f - .03f * br, -.18f); armR(b, .28f + .03f * br, .2f); b.p.w[1] = .012f * br;
    auto gait = [&](float th, float knee, float lean, float arm, float bend) {
        float c1 = std::max(0.f, std::cos(ph + .25f)), c2 = std::max(0.f, -std::cos(ph + .25f)), lm = 1 - .55f * b.s.limp;
        legs(b, th * S(ph) + .06f, .07f + knee * c1, th * lm * -S(ph) + .06f, .07f + knee * lm * c2);
        armL(b, -arm * S(ph) - .1f, -arm * S(ph) - .1f + bend); armR(b, arm * S(ph) + .1f, arm * S(ph) + .1f + bend);
        b.p.w[1] = lean + .02f * S(2 * ph); b.p.w[2] = -lean * .6f;
    };
    switch (a) {
    case Walk: gait(.44f * A, .85f * A, .05f, .4f * A, .22f); break;
    case Run: gait(.88f * A, 1.6f * A, .24f, .8f * A, 1.35f); b.p.lift = .055f * A * std::max(0.f, -std::cos(2 * ph)); break;
    case Sneak: { gait(.4f * A, .7f, .5f, .15f, .9f); for (int j : {7, 9}) b.add(j, -.55f); for (int j : {8, 10}) b.add(j, .5f); b.p.w[2] = -.4f; } break;
    case Push: gait(.42f, .7f, .42f, 0, 0); armL(b, 1.75f, 1.95f); armR(b, 1.8f, 2.f); break;
    case Jump: { float sq = u < .22f ? S(u / .22f * PI) : u > .8f ? S((u - .8f) / .2f * PI) * .8f : 0, f = std::clamp((u - .2f) / .62f, 0.f, 1.f), air = S(f * PI); stand(sq * .9f + air * .45f); b.p.lift = .46f * A * 4 * f * (1 - f); float up = .3f + air * 2.1f - sq * .5f; armL(b, -up, -up - .25f); armR(b, up, up + .25f); b.p.w[1] = sq * .2f; } break;
    case Crouch: { float e = ease(t / .25f); stand(e); b.p.w[1] = .22f * e; b.p.w[2] = -.15f * e; armL(b, -.5f, .3f * e); armR(b, .5f, -.2f * e + .2f); } break;
    case Kick: { float w = pulse(u, .4f, .55f); b.dir(9, .1f + 1.55f * w * std::min(A, 1.3f)); b.dir(10, .06f - 1.f * ease(u / .16f) * (1 - ease((u - .16f) / .2f)) + 1.5f * w); b.dir(7, -.12f); b.dir(8, -.2f); b.p.w[1] = -.32f * w; armL(b, -.9f * w - .3f, -.2f); armR(b, .4f + .6f * w, 1.2f * w); } break;
    case Dance: { float q = t * 5.2f; b.p.w[1] = .16f * S(q); b.p.w[2] = -.2f * S(q); float k = .5f + .5f * S(q), m = 1 - k; bool alt = std::fmod(q, 8 * PI) > 4 * PI;
        if (alt) { armL(b, -1.6f - .3f * S(q), -2.9f + .6f * S(q)); armR(b, 1.6f - .3f * S(q), 2.9f + .6f * S(q)); } else { armL(b, -.5f - 2.f * k, -.9f - 2.f * k); armR(b, .5f + 2.f * m, .9f + 2.f * m); }
        b.dir(7, -.2f - .55f * k); b.dir(8, -.1f + .7f * k); b.dir(9, .2f + .55f * m); b.dir(10, .1f - .7f * m); b.p.lift = .03f * std::fabs(S(q)); } break;
    case Die: { float e = ease(u / .55f), hit = pulse(u, .12f, .2f); e = e * e; b.p.rot = -PI / 2 * e; b.p.w[1] = .1f * hit; stand(.5f * pulse(u, .25f, .4f)); armL(b, -.4f - .8f * hit + .3f * e, -.3f - .8f * hit + .25f * e); armR(b, .4f + .5f * e, .3f + .1f * e); b.p.lift = .03f * e + .02f * std::max(0.f, S((u - .55f) / .2f * PI)) * (u > .55f && u < .75f); } break;
    case Sleep: { float e = ease(t / .9f); b.p.rot = -PI / 2 * e; b.p.w[1] = .02f * S(t * 1.4f); stand(0); b.dir(9, .1f + .6f * e); b.dir(10, .1f - .3f * e); armL(b, -.3f + .2f * e, -.25f + .2f * e); armR(b, .3f + .3f * e, .3f - .2f * e); b.p.lift = .03f * e; } break;
    case Hit: { float w = std::exp(-u * 4) * std::min(1.f, u * 14); b.p.w[1] = -.55f * w * A; b.p.w[2] = -.35f * w; armL(b, -.3f - .9f * w, -.2f - .4f * w); armR(b, .3f + 1.2f * w, .2f + .7f * w); stand(.35f * w); b.p.dx = -.5f * w; } break;
    case Sit: { float e = ease(t / .45f); legs(b, .05f + 1.4f * e, 1.4f * e, .1f + 1.5f * e, 1.45f * e); b.p.w[1] = -.05f * e + .015f * br; armL(b, .35f * e, 1.1f * e); armR(b, .45f, 1.2f * e); } break;
    case Fly: { float q = S(t * 7); b.p.lift = .5f * ease(t / .6f) + .04f * S(t * 3); b.p.rot = .75f * ease(t / .6f); armL(b, -1.6f - .55f * q, -1.6f - .8f * S(t * 7 - .7f)); armR(b, 1.6f + .55f * q, 1.6f + .8f * S(t * 7 - .7f)); legs(b, -.12f, .3f + .1f * q, .08f, .4f - .1f * q); } break;
    case Swim: { float q = t * 4.2f * b.s.speed; b.p.lift = .28f + .03f * S(q); b.p.rot = 1.32f * ease(t / .4f); armL(b, std::fmod(q, 2 * PI) + .2f, std::fmod(q, 2 * PI) + .5f); armR(b, std::fmod(q + PI, 2 * PI) + .2f, std::fmod(q + PI, 2 * PI) + .5f); float k = .3f * S(q * 2.4f); legs(b, k, .15f + std::max(0.f, -k), -k, .15f + std::max(0.f, k)); b.p.w[2] = -.6f; } break;
    case Climb: { float q = t * 4 * b.s.speed, k = .5f + .5f * S(q), m = 1 - k; armL(b, -2.2f - .75f * k, -2.6f - .5f * k); armR(b, 2.2f + .75f * m, 2.6f + .5f * m); b.dir(7, -.25f - .9f * m); b.dir(8, .1f + .5f * m); b.dir(9, .25f + .9f * k); b.dir(10, -.1f - .5f * k); b.p.w[1] = .06f * S(q); b.p.lift = std::min(.7f, t * .22f) + .02f * std::fabs(S(q)); } break;
    case Roll: { float w = pulse(u, .18f, .8f); b.p.rot = 2 * PI * ease((u - .08f) / .8f); legs(b, 1.7f * w, 2.2f * w, 1.9f * w, 2.3f * w); b.p.w[1] = .75f * w; b.p.w[2] = .5f * w; armL(b, 1.2f * w, 2.2f * w); armR(b, 1.4f * w, 2.3f * w); } break;
    case Spin: { float q = t * 7 * b.s.speed; b.p.sx = std::cos(q); if (std::fabs(b.p.sx) < .12f) b.p.sx = b.p.sx < 0 ? -.12f : .12f; armL(b, -1.35f, -1.5f); armR(b, 1.35f, 1.5f); stand(.12f); } break;
    case Crawl: { float s = S(ph); b.p.w[1] = 1.32f; b.p.w[2] = -.95f; legs(b, .35f * s + .1f, 1.5f, -.35f * s + .1f, 1.5f); armL(b, 1.32f - .4f * s, 1.32f - .4f * s + .1f); armR(b, 1.32f + .4f * s, 1.32f + .4f * s + .1f); } break;
    default: break;
    }
}
static void humanUpper(Body& b, Act a, float u, int side) {
    float t = b.t; auto S = [](float x) { return std::sin(x); };
    switch (a) {
    case Slash: { float wind = ease(u / .3f), cut = ease((u - .32f) / .16f), back = ease((u - .65f) / .35f); float th = .3f + 2.7f * wind - 2.45f * cut * std::min(b.A, 1.2f); th += (.28f - th) * back; armR(b, th, th + .5f * wind - .35f * cut); armL(b, -.5f - .4f * cut, -.2f + .5f * wind); b.add(1, (-.2f * wind + .5f * cut) * (1 - back)); } break;
    case Punch: { float w = pulse(u, .28f, .42f); if (side) { armL(b, 1.45f * w + .5f, 1.5f * w + 2.1f * (1 - w)); armR(b, .7f, 2.4f); } else { armR(b, 1.5f * w + .5f, 1.55f * w + 2.3f * (1 - w)); armL(b, -.3f, 2.f); } b.add(1, .24f * w * b.A); } break;
    case Wave: armR(b, 2.35f, 2.85f + .5f * S(t * 9 * b.s.speed)); b.add(2, .08f * S(t * 4.5f)); break;
    case Cast: { float e = pulse(u, .35f, .85f), k = .05f * S(t * 38) * e; armL(b, -.4f + 2.1f * e + k, -.2f + 2.f * e); armR(b, .4f + 1.4f * e - k, .3f + 1.6f * e); b.add(1, -.22f * pulse(u, .25f, .3f) + .12f * e); } break;
    case Throw: { float w = ease(u / .35f), f = ease((u - .38f) / .16f), r = ease((u - .7f) / .3f); float th = -.3f - 1.7f * w + 3.6f * f; th += (.28f - th) * r; armR(b, .3f + 2.4f * w - 1.7f * f - .7f * r, .3f + 3.3f * w - 2.f * f - 1.3f * r); armL(b, .9f * w * (1 - r) - .3f, 1.1f * w * (1 - r) - .2f); b.add(1, (-.3f * w + .65f * f) * (1 - r)); } break;
    case Block: { float e = ease(t / .12f); armL(b, .2f * e - .3f, 2.3f * e); armR(b, .75f * e, 2.7f * e); b.add(1, -.1f * e); } break;
    case Cheer: { float q = std::fabs(S(t * 6)); armL(b, -2.5f - .3f * q, -2.8f - .2f * q); armR(b, 2.5f + .3f * q, 2.8f + .2f * q); b.add(2, -.1f); b.p.lift += .08f * q; } break;
    default: break;
    }
}
static void beast(Body& b, Act a, float u) {
    float t = b.t, ph = b.ph, A = b.A; auto S = [](float x) { return std::sin(x); };
    auto leg = [&](int k, float th, float bend) { b.dir(k, b.c.restAngle[k] * .35f + th); b.dir(k + 1, b.c.restAngle[k + 1] * .5f + th - bend); };
    auto still = [&] { for (int k : {4, 6, 8, 10}) { b.p.w[k] = b.p.w[k + 1] = 0; } };
    still(); b.p.w[1] = .01f * S(t * 2); b.p.w[2] = .04f * S(t * 1.3f); b.p.w[3] = .18f * S(t * 3);
    auto step = [&](int k, float f, float th, float bend) { leg(k, th * S(f), .05f + bend * std::max(0.f, std::cos(f + .25f))); };
    switch (a) {
    case Walk: case Push: case Sneak: case Crawl: { float th = (a == Walk ? .38f : .3f) * A, low = a == Walk || a == Push ? 0 : .5f; step(10, ph, th, .7f); step(6, ph + PI * .5f, th, .8f); step(8, ph + PI, th, .7f); step(4, ph + PI * 1.5f, th, .8f); if (b.s.limp > 0) leg(6, .5f, 1.1f);
        for (int k : {4, 6, 8, 10}) { b.add(k, -low); b.add(k + 1, low); } b.p.w[1] = .02f * S(2 * ph); b.p.w[2] = .07f * S(2 * ph + .6f) + low * .4f; b.p.w[3] = .25f * S(ph); } break;
    case Run: { float th = .85f * A; step(4, ph, th, 1.2f); step(6, ph - .55f, th, 1.2f); step(8, ph + PI + .3f, th * .95f, .9f); step(10, ph + PI - .2f, th * .95f, .9f); b.p.w[1] = .12f * S(ph + .5f) * A; b.p.w[2] = -.1f * S(ph + .5f); b.p.w[3] = -.4f + .3f * S(ph); b.p.lift = .07f * A * std::max(0.f, S(ph + .9f)); } break;
    case Jump: { float f = std::clamp((u - .2f) / .62f, 0.f, 1.f), air = S(f * PI); b.p.lift = .42f * A * 4 * f * (1 - f); b.p.rot = -.38f * std::cos(f * PI) * (f > 0 && f < 1) ; float sq = u < .2f ? S(u / .2f * PI) : u > .82f ? S((u - .82f) / .18f * PI) : 0; for (int k : {4, 6}) leg(k, .9f * air - .5f * sq, .6f * air - 1.1f * sq); for (int k : {8, 10}) leg(k, -.9f * air + .5f * sq, .2f * air + 1.1f * sq); b.p.w[3] = -.5f * air; } break;
    case Crouch: { float e = ease(t / .25f); for (int k : {4, 6, 8, 10}) { b.add(k, -.8f * e); b.add(k + 1, .8f * e); } b.p.w[2] = .25f * e; } break;
    case Slash: case Punch: case Throw: { float w = ease(u / .3f), f = pulse(std::max(0.f, u - .25f) / .75f, .2f, .35f); b.p.w[1] = .1f * w - .25f * f; b.p.w[2] = -.3f * w * (1 - f) + .5f * f; for (int k : {8, 10}) leg(k, -.35f * f, 0); for (int k : {4, 6}) leg(k, .55f * f, .2f * f); b.p.dx = 1.1f * f * (u < .6f); } break;
    case Kick: { float w = pulse(u, .4f, .55f); b.p.rot = .35f * w; for (int k : {8, 10}) leg(k, -1.35f * w * A, .25f * w); } break;
    case Wave: case Cheer: case Cast: { float e = ease(t / .25f); leg(6, 1.2f * e, -.5f * S(t * 9) * e); b.p.w[2] = -.15f * e; b.p.w[3] = .5f * S(t * 9); if (a == Cheer) b.p.lift = .09f * std::fabs(S(t * 6)); } break;
    case Dance: case Block: { float e = ease(t / .4f), q = S(t * 6); b.p.w[1] = -.95f * e + .08f * q; b.p.w[2] = .55f * e; leg(4, (1.2f + .4f * q) * e, .7f * e); leg(6, (1.2f - .4f * q) * e, .7f * e); leg(8, .1f + .15f * q, .2f); leg(10, .1f - .15f * q, .2f); b.p.w[3] = .5f * q; } break;
    case Sit: { float e = ease(t / .4f); b.p.w[1] = -.62f * e; b.p.w[2] = .5f * e; for (int k : {8, 10}) { b.dir(k, 1.25f * e); b.dir(k + 1, -.9f * e); } for (int k : {4, 6}) leg(k, 0, 0); } break;
    case Die: case Sleep: { float e = ease(a == Die ? u / .4f : t / .8f); for (int k : {4, 6}) { b.dir(k, 1.35f * e); b.dir(k + 1, 1.45f * e); } for (int k : {8, 10}) { b.dir(k, -1.3f * e); b.dir(k + 1, -1.4f * e); } b.p.w[2] = .55f * e + (a == Sleep ? .02f * S(t * 1.5f) : 0); b.p.w[3] = (a == Die ? -.4f : .1f) * e; if (a == Sleep) b.p.sy = 1 + .015f * S(t * 1.5f); } break;
    case Hit: { float w = std::exp(-u * 4) * std::min(1.f, u * 14); b.p.w[1] = -.22f * w; b.p.w[2] = -.5f * w; b.p.dx = -.6f * w; } break;
    case Fly: case Swim: { float q = t * 6; b.p.lift = (a == Fly ? .4f : .2f) + .04f * S(t * 3); step(4, q, .6f, .7f); step(6, q + PI, .6f, .7f); step(8, q + PI, .6f, .7f); step(10, q, .6f, .7f); b.p.w[2] = -.2f; } break;
    default: break;
    }
}
static void winged(Body& b, Act a, float u) {
    float t = b.t, A = b.A; auto S = [](float x) { return std::sin(x); };
    auto wing = [&](float up, float tip) { b.p.w[3] = up; b.p.w[4] = tip; b.p.w[5] = -up; b.p.w[6] = -tip; };
    auto flap = [&](float f, float amp) { wing(amp * S(t * f), amp * 1.35f * S(t * f - .85f)); };
    float hz = 8.5f * b.s.speed, hover = .34f + .035f * S(t * hz + 2.2f);
    b.p.lift = hover; flap(hz * .75f, .4f); b.p.w[2] = .1f * S(t * 3);
    switch (a) {
    case Walk: case Sneak: flap(hz, .45f * A); b.p.rot = .12f; break;
    case Run: case Fly: case Swim: case Push: flap(hz * 1.35f, .62f * A); b.p.rot = a == Run ? .38f : .24f; b.p.lift = hover + .12f; break;
    case Jump: case Climb: { float f = a == Climb ? .5f : S(std::clamp(u, 0.f, 1.f) * PI); flap(hz * 1.8f, .75f); b.p.lift = hover + .5f * f * A; } break;
    case Slash: case Punch: case Kick: case Throw: { float w = ease(u / .3f), f = pulse(std::max(0.f, u - .28f) / .72f, .2f, .3f); wing(.8f * w - .9f * f, 1.f * w - 1.3f * f); b.p.rot = -.3f * w * (1 - f) + .8f * f; b.p.lift = hover + .12f * w - .3f * f; b.p.dx = 2.6f * f * (u < .6f); } break;
    case Cast: case Cheer: case Wave: flap(hz * 2, .3f); b.add(3, .45f); b.add(5, -.45f); b.p.lift += .06f * S(t * 6); break;
    case Block: { float e = ease(t / .15f); wing(-1.1f * e, -2.2f * e); } break;
    case Dance: flap(hz, .5f); b.p.rot = .35f * S(t * 4); b.p.dx = .8f * std::cos(t * 4); break;
    case Die: { float e = ease(u / .6f); wing(.9f * e, 1.3f * e); b.p.rot = 2.6f * e; b.p.lift = hover * (1 - e * e); } break;
    case Sleep: case Sit: case Crouch: { float e = ease(t / .5f); wing(-1.05f * e, -1.45f * e + .03f * S(t * 2)); b.p.lift = hover * (1 - e); b.p.w[2] = 0; } break;
    default: break;
    }
}
static void serpent(Body& b, Act a, float u) {
    float t = b.t, A = b.A; auto wave = [&](float straight, float amp, float f) { for (int i = 1; i < 8; i++) { float th = -PI / 2; float d = std::remainder(b.c.restAngle[i] - th, 2 * PI); b.p.w[i] = d * straight + amp * std::sin(f + i * .95f) * (.45f + i * .09f); } };
    wave(.25f, .06f, t * 2);
    switch (a) {
    case Walk: case Sneak: case Crawl: case Push: wave(.75f, .42f * A, b.ph); break;
    case Run: wave(.85f, .6f * A, b.ph); break;
    case Fly: case Swim: case Climb: wave(.85f, .4f * A, t * 7 * b.s.speed); b.p.lift = .3f + .04f * std::sin(t * 3); b.p.rot = a == Climb ? -.7f : 0; break;
    case Slash: case Punch: case Kick: case Throw: case Cast: { float w = ease(u / .35f), f = pulse(std::max(0.f, u - .3f) / .7f, .15f, .3f); wave(.6f, .5f * w * (1 - f), 2); b.add(1, -.9f * w * (1 - .7f * f)); b.add(2, -.7f * w * (1 - .7f * f)); b.p.dx = -.5f * (u < .3f) + 3.f * f * (u < .55f); } break;
    case Dance: case Wave: case Cheer: case Block: { float e = ease(t / .5f), q = std::sin(t * 5); wave(.6f, .1f, t * 3); b.add(1, (-.95f + .3f * q) * e); b.add(2, (-1.45f - .2f * q) * e); b.add(3, -1.1f * e); } break;
    case Die: case Sleep: wave(1.f * ease(t), .02f * (a == Sleep), t); if (a == Die) b.p.sy = 1 - .3f * ease(u); break;
    default: break;
    }
}
static void crawler(Body& b, Act a, float u) {
    float t = b.t, A = b.A; auto S = [](float x) { return std::sin(x); };
    auto each = [&](auto fn) { for (int s = 0; s < 2; s++) for (int i = 0; i < 4; i++) fn(2 + s * 8 + i * 2, s, i, s ? -1.f : 1.f); };   // последний аргумент: знак «вверх»
    each([&](int k, int s, int i, float up) { b.p.w[k] = up * .03f * S(t * 2 + i + s); b.p.w[k + 1] = 0; });
    auto go = [&](float amp) { each([&](int k, int s, int i, float up) { float f = b.ph + PI * ((i + s) & 1); b.p.w[k] = amp * S(f) + up * .35f * std::max(0.f, std::cos(f)); b.p.w[k + 1] = amp * .8f * S(f) + up * .2f * std::max(0.f, std::cos(f)); }); b.p.lift = .012f * std::fabs(S(b.ph)); };
    switch (a) {
    case Walk: case Sneak: case Push: case Crawl: go(.24f * A); break;
    case Run: case Climb: case Swim: case Fly: go(.36f * A); if (a != Run) b.p.lift += .3f; break;
    case Slash: case Punch: case Kick: case Throw: case Cast: case Wave: case Block: case Cheer: { float e = a == Wave || a == Block || a == Cheer ? ease(t / .2f) : pulse(u, .3f, .55f); float q = S(t * 10) * .25f; each([&](int k, int, int i, float up) { if (i == 0) { b.p.w[k] = up * (.9f + q) * e; b.p.w[k + 1] = up * (.6f + q) * e; } }); b.p.rot = -.1f * e; b.p.dx = (a < Wave && u > .3f && u < .55f) ? 1.6f : 0; } break;
    case Dance: each([&](int k, int s, int i, float up) { b.p.w[k] = up * .4f * S(t * 6 + i * 1.5f + s); b.p.w[k + 1] = b.p.w[k]; }); b.p.rot = .12f * S(t * 3); break;
    case Die: { float e = ease(u / .5f); b.p.rot = PI * e; b.p.lift = .25f * S(std::min(u / .5f, 1.f) * PI); each([&](int k, int, int, float up) { b.p.w[k] = -up * .5f * e; b.p.w[k + 1] = -up * 1.7f * e; }); } break;
    case Sit: case Sleep: case Crouch: { float e = ease(t / .4f); each([&](int k, int, int, float up) { b.p.w[k] = up * .4f * e; b.p.w[k + 1] = up * .15f * e; }); } break;
    default: break;
    }
}
static void lump(Body& b, Act a, float u) {
    float t = b.t, A = b.A, f = std::fmod(b.ph / (2 * PI), 1.f); auto S = [](float x) { return std::sin(x); };
    b.p.sy = 1 + .025f * S(t * 2.4f);
    auto hop = [&](float h) { float air = f < .3f ? 0 : S((f - .3f) / .7f * PI); b.p.lift = h * air; float sq = f < .3f ? S(f / .3f * PI) : 0; b.p.sy = 1 - .3f * sq + .14f * air; float w = .12f * (f < .3f ? 0 : std::cos((f - .3f) / .7f * PI)); b.p.w[1] = w; b.p.w[2] = w * 1.8f; };
    switch (a) {
    case Walk: case Sneak: case Push: case Crawl: hop(.16f * A); break;
    case Run: hop(.3f * A); break;
    case Fly: case Swim: case Climb: b.p.lift = .4f + .05f * S(t * 3); b.p.w[2] = .15f * S(t * 3); break;
    case Slash: case Punch: case Kick: case Throw: case Cast: { float w = ease(u / .3f), g = pulse(std::max(0.f, u - .28f) / .72f, .15f, .3f); b.p.w[1] = -.25f * w + .6f * g; b.p.w[2] = -.45f * w + 1.f * g; b.p.sy = 1 - .15f * w + .25f * g; b.p.dx = 2.2f * g * (u < .6f); } break;
    case Dance: case Wave: case Cheer: b.p.w[1] = .2f * S(t * 6); b.p.w[2] = .45f * S(t * 6 - .5f); b.p.lift = .1f * std::fabs(S(t * 6)); break;
    case Die: b.p.sy = 1 - .72f * ease(u / .5f); break;
    case Sit: case Sleep: case Crouch: case Block: b.p.sy = 1 - .3f * ease(t / .3f) + .02f * S(t * 1.6f); break;
    default: break;
    }
}
static void common(Body& b, Act a, float u) {             // приёмы, одинаковые для любого тела
    if (b.c.kind == Humanoid) return;
    auto S = [](float x) { return std::sin(x); };
    if (a == Jump && b.c.kind != Quadruped && b.c.kind != Winged) { float f = std::clamp((u - .22f) / .58f, 0.f, 1.f), sq = u < .22f ? S(u / .22f * PI) : u > .8f ? S((u - .8f) / .2f * PI) : 0; b.p.lift = .5f * b.A * 4 * f * (1 - f); b.p.sy = 1 - .28f * sq + .12f * S(f * PI); }
    if (a == Roll) { b.p.rot = 2 * PI * ease(u); b.p.lift += .12f * S(u * PI); }
    if (a == Spin) { b.p.sx = std::cos(b.t * 7 * b.s.speed); if (std::fabs(b.p.sx) < .12f) b.p.sx = b.p.sx < 0 ? -.12f : .12f; }
    if (a == Hit && b.c.kind != Quadruped) { float w = std::exp(-u * 4) * std::min(1.f, u * 14); b.p.rot += -.3f * w; b.p.dx = -.7f * w; b.p.sy *= 1 - .12f * w; }
}
static float length(Act a) {
    switch (a) { case Jump: return .95f; case Slash: return .6f; case Punch: return .42f; case Kick: return .65f; case Hit: return .6f; case Roll: return .75f; case Die: return 1.3f; case Cast: return 1.1f; case Throw: return .75f; default: return 0; }
}

// ================= Проигрывание =================
void Animator::attach(const Character* c) { c_ = c; sag_.clear(); fresh_ = true; off_ = Pose(); off_.sx = off_.sy = 0; planted_ = -1; vx_ = 0; path_.clear(); hold_ = false; ctl_ = false; ctlKey_ = -1; last_.clear(); position = {position.x, 0}; q_ = {Step()}; qi_ = 0; restartStep(); if (c_ && !c_->nodes.empty()) update(0); }
void Animator::restartStep() { t_ = 0; planted_ = -1; }
void Animator::play(std::vector<Step> s) { if (s.empty()) return; q_ = std::move(s); qi_ = 0; hold_ = false; path_.clear(); if (q_[0].dir) facing = (float)q_[0].dir; restartStep(); ctl_ = false; ctlKey_ = -1; }
bool Animator::describe(const std::string& s, bool restart) { if (!restart && s == last_) return true; auto p = parse(s); if (p.empty()) return false; play(std::move(p)); last_ = s; return true; }
void Animator::followPath(std::vector<V2> p) { if (p.size() < 2) return; path_ = std::move(p); pathS_ = 0; hold_ = false; position.x = path_[0].x; q_ = {Step()}; qi_ = 0; restartStep(); last_.clear(); }
void Animator::holdPose(const Pose& p) { held_ = p; hold_ = true; path_.clear(); last_.clear(); }
void Animator::control(float mx, bool run, bool jump, bool attack, bool crouch) {
    bool any = std::fabs(mx) > .1f || jump || attack || crouch; if (!any && !ctl_) return;
    if (ctl_ && qi_ < q_.size()) { const Step& s = q_[qi_]; float L = length(s.over != ActCount ? s.over : s.base); bool busy = (s.base == Jump || s.over == Slash) && t_ < L * .95f; if (busy) { if (std::fabs(mx) > .1f) facing = mx < 0 ? -1.f : 1.f; ctlKey_ = -1; return; } }
    Step s; bool mv = std::fabs(mx) > .1f; s.base = jump ? Jump : mv ? (crouch ? Sneak : run ? Run : Walk) : crouch ? Crouch : Idle; if (attack) s.over = Slash; if (mv) s.dir = mx < 0 ? -1 : 1;
    int key = s.base * 100 + s.over; if (mv) facing = (float)s.dir;
    if (key == ctlKey_ && !jump && !attack) return;
    play({s}); last_.clear(); ctl_ = true; ctlKey_ = key;
}
void evalAct(const Character& c, Act a, Pose& p, float ph, float t, float u, const Style& st) {
    Body b{c, p, ph, t, st.amp, st};
    switch (c.kind) { case Humanoid: human(b, a, u); break; case Quadruped: beast(b, a, u); break; case Winged: winged(b, a, u); break; case Serpent: serpent(b, a, u); break; case ManyLegs: crawler(b, a, u); break; default: lump(b, a, u); }
    common(b, a, u);
}
Pose Animator::target(const Step& s, float dt, float& len, bool& loops) {
    Pose p; Act main = s.over != ActCount ? s.over : s.base; float sp = s.style.speed; len = length(main) / sp; loops = len == 0;
    if (s.base == Learned && s.clip >= 0 && s.clip < (int)clips.size() && !clips[s.clip].frames.empty()) {
        const Clip& c = clips[s.clip]; float n = (float)c.frames.size(), f = t_ * c.fps * sp; len = n / c.fps / sp; loops = c.loop; f = c.loop ? std::fmod(f, n) : std::min(f, n - 1);
        size_t i = std::min((size_t)f, c.frames.size() - 1), j = c.loop ? (i + 1) % c.frames.size() : std::min(i + 1, c.frames.size() - 1); float k = f - i; const Pose &A = c.frames[i], &B = c.frames[j];
        for (int b = 0; b < MaxJoints; b++) p.w[b] = A.w[b] + std::remainder(B.w[b] - A.w[b], 2 * PI) * k;
        p.lift = A.lift + (B.lift - A.lift) * k; p.dx = A.dx + (B.dx - A.dx) * k; return p;
    }
    float hz = s.base == Run ? 1.55f : s.base == Walk ? 1.f : s.base == Sneak ? .7f : .85f;
    if (c_->kind == Quadruped) hz *= s.base == Run ? 1.35f : 1.1f;
    if (c_->kind == ManyLegs) hz *= 1.7f;
    if (c_->kind == Limbless) hz *= 1.2f;
    phase_ = std::fmod(phase_ + dt * hz * sp * 2 * PI * (c_->kind == Serpent ? -1 : 1), 2 * PI * 1000); if (c_->kind == Limbless && phase_ < 0) phase_ += 2 * PI;
    float L = length(s.base) / sp, u = L > 0 ? std::fmod(t_, L + 1e-4f) / L : 0; if (L > 0 && t_ >= L * s.repeat) u = 1;
    evalAct(*c_, s.base, p, phase_, t_ * (loco(s.base) ? 1 : sp), u, s.style);
    if (s.over != ActCount) {
        float O = len, v = O > 0 ? (t_ >= O * s.repeat ? 1 : std::fmod(t_, O) / O) : 0; int side = O > 0 ? int(t_ / O) & 1 : 0;
        if (c_->kind == Humanoid) { Body b{*c_, p, phase_, t_, s.style.amp, s.style}; humanUpper(b, s.over, v, side ^ punch_); }
        else if (s.base == Idle) evalAct(*c_, s.over, p, phase_, t_, v, s.style);
        else { Pose q; evalAct(*c_, s.over, q, phase_, t_, v, s.style); const auto& sk = skeleton(c_->kind); for (size_t i = 0; i < sk.size(); i++) if (sk[i].role != 3 && sk[i].role != 6) p.w[i] = q.w[i]; p.dx = q.dx; }
    }
    // настроение
    const Style& m = s.style; float q = t_ * 2.3f; bool lying = s.base == Die || s.base == Sleep;
    if (!lying) {
        if (c_->kind == Humanoid) { p.w[1] += .26f * m.droop; p.w[2] += .4f * m.droop; }
        else if (c_->kind == Quadruped) p.w[2] += .5f * m.droop;
        p.lift += .05f * m.bounce * std::fabs(std::sin(loco(s.base) ? phase_ : t_ * 6)); p.rot += .16f * m.sway * std::sin(q) + .05f * m.sway * std::sin(q * 2.7f);
        if (c_->kind == Humanoid && m.sway > .5f) { p.w[3] += .4f * std::sin(q * 1.3f); p.w[5] += .4f * std::sin(q * 1.1f + 1); }
    }
    return p;
}
template <class F> static void zip(Pose& a, const Pose& b, F f) { for (int i = 0; i < MaxJoints; i++) f(a.w[i], b.w[i]); f(a.lift, b.lift); f(a.rot, b.rot); f(a.sx, b.sx); f(a.sy, b.sy); }

void Animator::update(float dt) {
    if (!c_ || c_->nodes.empty() || q_.empty()) return;
    dt = std::clamp(dt, 0.f, .05f);
    float len; bool loops; Pose p; bool pathing = !path_.empty();
    if (hold_) p = held_;
    else if (pathing) {
        float total = 0; for (size_t i = 1; i < path_.size(); i++) total += std::hypot(path_[i].x - path_[i - 1].x, path_[i].y - path_[i - 1].y);
        float s = pathS_, sp = 1.5f; V2 at = path_.back(), tan{1, 0}; for (size_t i = 1; i < path_.size(); i++) { V2 d = path_[i] - path_[i - 1]; float l = std::hypot(d.x, d.y); if (s <= l && l > 0) { at = path_[i - 1] + d * (s / l); tan = d * (1 / l); break; } s -= l; }
        float h = std::max(0.f, -at.y); bool air = h > .1f; if (std::fabs(tan.x) > .2f) facing = tan.x < 0 ? -1.f : 1.f;
        pathS_ += dt * sp; Step st; st.base = c_->kind == Winged ? Fly : Run; if (q_[0].base != st.base) { q_ = {st}; }
        t_ += dt; p = target(st, dt, len, loops);
        if (air && c_->kind != Winged) { float up = std::clamp(-tan.y, -1.f, 1.f); Pose j; float k = std::clamp((h - .1f) / .15f, 0.f, 1.f); evalAct(*c_, Jump, j, 0, .5f, std::clamp(.5f - up * .16f, .3f, .7f), st.style); j.rot = -.25f * up; zip(p, j, [&](float& a, float b) { a += (b - a) * k; }); }
        p.lift = h + (c_->kind == Winged ? 0 : (air ? 0 : p.lift)); position.x = at.x; if (pathS_ >= total) { path_.clear(); play({Step()}); }
    } else {
        t_ += dt; p = target(q_[qi_], dt, len, loops); const Step& s = q_[qi_]; bool last = qi_ + 1 >= q_.size(); float end = s.seconds > 0 ? s.seconds : loops ? (last ? 1e9f : (s.base == Learned ? len * std::max(2, s.repeat) : 2.f * s.repeat)) : len * s.repeat;
        bool stay = last && s.base == Die;
        if (t_ >= end && !stay) { if (!last) { qi_++; if (q_[qi_].dir) facing = (float)q_[qi_].dir; } else { Step n; n.base = (loco(s.base) && s.over != ActCount && s.seconds <= 0) ? s.base : Idle; n.style = s.style; q_ = {n}; qi_ = 0; if (ctl_) ctlKey_ = -1; } restartStep(); p = target(q_[qi_], 0, len, loops); }
    }
    // плавный переход: разница между старой и новой позой гаснет, а не обрывается
    int now = hold_ ? -7 : pathing ? -9 : (int)qi_ * 1000 + q_[qi_].base * 30 + q_[qi_].over;
    if (fresh_) { off_ = Pose(); off_.sx = off_.sy = 0; cur_ = p; fresh_ = false; }
    else if (now != key_ || t_ <= dt * 1.01f) { off_ = cur_; zip(off_, p, [](float& a, float b) { a -= b; }); off_.rot = std::remainder(off_.rot, 2 * PI); for (float& w : off_.w) w = std::remainder(w, 2 * PI); }
    key_ = now; float k = std::exp(-dt * 11); Pose z; z.sx = z.sy = 0; zip(off_, z, [&](float& a, float) { a *= k; }); cur_ = p; zip(cur_, off_, [](float& a, float b) { a += b; });

    solve(cur_, dt);
    // скорость берётся из опорной ноги, поэтому стопы не скользят
    if (!pathing && !hold_) {
        const Step& s = q_[qi_]; float want = 0; bool legged = c_->kind == Humanoid || c_->kind == Quadruped; Act a = s.base;
        if (legged && (a == Walk || a == Run || a == Push || a == Sneak || a == Crawl)) {
            const int F[2][4] = {{8, 10, 8, 10}, {5, 7, 9, 11}}; int f = -1; float lo = -1e9f; for (int j : F[c_->kind == Quadruped]) if (jw_[j].y > lo) { lo = jw_[j].y; f = j; }
            float x = (jw_[f].x - position.x) * facing; if (f == planted_ && dt > 0) { float v = (plantX_ - x) / dt; if (v > 0 && cur_.lift < .02f) vx_ += (std::min(v, 4.f) - vx_) * std::min(1.f, dt * 14); } planted_ = f; plantX_ = x; want = vx_;
        } else {
            planted_ = -1; if (a != Jump) { float g = c_->kind == Limbless ? (std::fmod(phase_ / (2 * PI), 1.f) < .3f ? 0 : 1.2f) : 1.f; float sp = s.style.speed; vx_ = a == Walk || a == Crawl || a == Push || a == Sneak ? .55f * sp * g : a == Run ? 1.25f * sp * g : a == Fly ? 1.2f * sp : a == Swim ? .6f * sp : a == Roll ? 1.6f * sp : 0; }
            want = vx_;
        }
        position.x += (want + p.dx) * facing * dt;
        solve(cur_, 0);
    }
}
void Animator::solve(const Pose& p, float dt) {
    const auto& sk = skeleton(c_->kind); const auto& N = c_->nodes; const auto& R = c_->nodeRest; int nc = (int)sk.size(), n = (int)N.size(); std::vector<V2> P(n); std::vector<float> W(n, 0), C(n), S(n); bool done[MaxJoints] = {};
    // основные кости получают поворот от движения
    W[0] = p.rot; done[0] = true; bool trunk = nc > 1 && sk[1].role == 0;
    for (int left = nc - 1, guard = 0; left > 0 && guard < 20; guard++) for (int i = 1; i < nc; i++) if (!done[i] && done[sk[i].parent]) { W[i] = sk[i].rigid ? W[sk[i].parent] : p.rot + p.w[i] + (sk[i].followsTrunk && trunk ? p.w[1] : 0); done[i] = true; left--; }
    // дополнительные делят изгиб, повторяют соседа или пружинят
    if ((int)sag_.size() != n) tip_.assign(n, {}), sag_.assign(n, {}), sagV_.assign(n, {}), still_ = true;
    auto turn = [](V2 v, float a) { float c = std::cos(a), s = std::sin(a); return V2{v.x * c - v.y * s, v.x * s + v.y * c}; };
    for (int i : c_->order) {
        const Node& a = N[i]; if (a.parent < 0) { P[i] = {}; continue; } V2 d = R[i] - R[a.parent];
        if (i >= nc) { if (a.drive == DriveBend) { int q = std::max(0, sk[a.core].parent); W[i] = W[q] + std::remainder(W[a.core] - W[q], 2 * PI) * a.t; } else W[i] = W[a.follow >= 0 ? a.follow : a.core];
            if (a.drive == DriveLoose) { V2 u = turn(d, W[i]), at = P[a.parent] + u, w{position.x + at.x * facing, position.y + at.y - p.lift}; float L = std::hypot(d.x, d.y); V2 &o = sag_[i], &v = sagV_[i];
                if (dt > 0) { if (!still_) { V2 m = w - tip_[i]; float l = std::hypot(m.x, m.y); if (l > .12f) m = m * (.12f / l); o = o - m * .55f; } v = v + (o * -(160 - 70 * a.t) - v * 11) * dt; o = o + v * dt; float l = std::hypot(o.x, o.y), mx = L * .55f; if (l > mx) o = o * (mx / l), v = v * .6f; tip_[i] = w; }
                V2 e{u.x + o.x * facing, u.y + o.y}; W[i] += std::remainder(std::atan2(e.y, e.x) - std::atan2(u.y, u.x), 2 * PI); } }
        P[i] = P[a.parent] + turn(d, W[i]);
    }
    if (dt > 0) still_ = false;
    float lo = -1e9f; for (int i = 0; i < n; i++) { if (i < nc) lo = std::max(lo, P[i].y); C[i] = std::cos(W[i]); S[i] = std::sin(W[i]); }
    float gy = lo + c_->groundPad, sx = p.sx * (1 + (1 - p.sy) * .7f) * facing, sy = p.sy; if (c_->kind == Limbless) sx = p.sx * (2 - p.sy) * facing;
    auto world = [&](V2 v) { return V2{position.x + v.x * sx, position.y + (v.y - gy) * sy - p.lift}; };
    jw_.resize(n); for (int i = 0; i < n; i++) jw_[i] = world(P[i]);
    out_.resize(c_->verts.size());
    for (size_t k = 0; k < out_.size(); k++) { const Vertex& v = c_->verts[k]; V2 o; for (int m = 0; m < 4; m++) { int b = v.bone[m]; float w = v.weight[m]; if (w <= 0) continue; int q = N[b].parent < 0 ? b : N[b].parent; V2 d = v.pos - R[q]; o.x += w * (P[q].x + d.x * C[b] - d.y * S[b]); o.y += w * (P[q].y + d.x * S[b] + d.y * C[b]); } out_[k] = world(o); }
    if ((c_->kind != Humanoid && c_->kind != Quadruped) || std::fabs(p.rot) > .3f) {      // не проваливаться сквозь землю
        float deep = 0; for (auto& v : out_) deep = std::max(deep, v.y - position.y + p.lift); if (deep > 0) { for (auto& v : out_) v.y -= deep; for (auto& v : jw_) v.y -= deep; } }
}
std::string Animator::status() const {
    if (hold_) return "поза с наброска";
    if (!path_.empty()) return "движется по нарисованному пути";
    if (q_.empty()) return "";
    const Step& s = q_[qi_]; std::string r = s.base == Learned && s.clip >= 0 && s.clip < (int)clips.size() ? clips[s.clip].name : actName(s.base);
    if (s.over != ActCount) r = s.base == Idle ? actName(s.over) : r + " + " + actName(s.over);
    if (q_.size() > 1) r += "  (" + std::to_string(qi_ + 1) + " из " + std::to_string(q_.size()) + ")";
    return r;
}
std::string Animator::bakeJson(const std::string& text, float seconds, float fps) const {
    Animator a; a.clips = clips; a.attach(c_); a.describe(text, true); std::ostringstream o; int n = c_ ? int(seconds * fps) : 0; o << "{\"fps\":" << fps << ",\"frames\":[";
    for (int i = 0; i < n; i++) { for (int k = 0; k < 4; k++) a.update(1 / fps / 4); o << (i ? "," : "") << "["; for (size_t j = 0; j < a.jw_.size(); j++) o << (j ? "," : "") << "[" << a.jw_[j].x << "," << a.jw_[j].y << "]"; o << "]"; }
    o << "]}"; return o.str();
}
} // namespace aa
