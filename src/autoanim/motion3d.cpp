// Движения в объёме, переходы, скиннинг и экспорт GLB.
#include "autoanim3d.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>
namespace aa {
static const float PI = 3.14159265f;
static M3 RX(float a) { float c = std::cos(a), s = std::sin(a); return {{1, 0, 0, 0, c, -s, 0, s, c}}; }
static M3 RY(float a) { float c = std::cos(a), s = std::sin(a); return {{c, 0, s, 0, 1, 0, -s, 0, c}}; }
static M3 RZ(float a) { float c = std::cos(a), s = std::sin(a); return {{c, -s, 0, s, c, 0, 0, 0, 1}}; }
static M3 T(const M3& a) { return {{a.m[0], a.m[3], a.m[6], a.m[1], a.m[4], a.m[7], a.m[2], a.m[5], a.m[8]}}; }
static float len(V3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
static M3 arc(V3 a, V3 b) {                            // кратчайший поворот a -> b
    a = a * (1 / std::max(len(a), 1e-9f)); b = b * (1 / std::max(len(b), 1e-9f)); V3 v{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; float c = a.x * b.x + a.y * b.y + a.z * b.z; if (c < -.9999f) return RX(PI); float k = 1 / (1 + c);
    return {{v.x * v.x * k + c, v.x * v.y * k - v.z, v.x * v.z * k + v.y, v.x * v.y * k + v.z, v.y * v.y * k + c, v.y * v.z * k - v.x, v.x * v.z * k - v.y, v.y * v.z * k + v.x, v.z * v.z * k + c}};
}
static bool loco(Act a) { return a == Walk || a == Run || a == Fly || a == Swim || a == Push || a == Crawl || a == Sneak; }
static float ease(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3 - 2 * t); }
static float pulse(float u, float a, float b) { return ease(u / a) * (1 - ease((u - b) / (1 - b))); }
static float actLen(Act a) { switch (a) { case Jump: return .95f; case Slash: return .7f; case Punch: return .42f; case Kick: return .7f; case Hit: return .6f; case Roll: return .8f; case Die: return 1.4f; case Cast: return 1.2f; case Throw: return .8f; default: return 0; } }

// ================= Гуманоид =================
// Правая рука и нога = сторона x < 0 (персонаж смотрит на нас): суставы 3,4 и 7,8
struct H {
    Pose3& p; float t, ph, A; const Style& s;
    void bone(int j, float f, float o) { p.f[j] = f; p.o[j] = o; }
    void armR(float f, float o, float ef, float eo) { bone(3, f, o); bone(4, ef, eo); }
    void armL(float f, float o, float ef, float eo) { bone(5, f, o); bone(6, ef, eo); }
    void legR(float f, float o, float knee) { bone(7, f, o); bone(8, f - knee, o * .6f); }
    void legL(float f, float o, float knee) { bone(9, f, o); bone(10, f - knee, o * .6f); }
};
static float S(float x) { return std::sin(x); }
static void human(H& h, Act a, float u) {
    float t = h.t, ph = h.ph, A = h.A, br = S(t * 2.1f); Pose3& p = h.p;
    auto stand = [&](float q) { h.legR(1.15f * q + .02f, .07f + .12f * q, 2.05f * q + .05f); h.legL(1.15f * q + .02f, .07f + .12f * q, 2.05f * q + .05f); };
    stand(0); h.armR(.02f, .16f + .02f * br, .22f, .1f); h.armL(.02f, .16f + .02f * br, .22f, .1f); p.lean = .012f * br; p.f[2] = -.01f * br;
    auto gait = [&](float th, float knee, float lean, float arm, float bend) {
        float c1 = std::max(0.f, std::cos(ph + .25f)), c2 = std::max(0.f, -std::cos(ph + .25f)), lm = 1 - .55f * h.s.limp;
        h.legR(th * S(ph) + .05f, .05f, .08f + knee * c1); h.legL(-th * lm * S(ph) + .05f, .05f, .08f + knee * lm * c2);
        h.armR(-arm * S(ph), .14f, -arm * S(ph) + bend, .02f); h.armL(arm * S(ph), .14f, arm * S(ph) + bend, .02f); p.lean = lean + .02f * S(2 * ph); p.f[2] = -lean * .7f; p.twist = arm * .22f * S(ph); p.side = .03f * S(ph);
    };
    switch (a) {
    case Walk: gait(.46f * A, .85f * A, .05f, .5f * A, .25f); break;
    case Run: gait(.72f * A, 1.6f * A, .2f, .8f * A, 1.4f); p.lift = .05f * A * std::max(0.f, -std::cos(2 * ph)); break;
    case Sneak: gait(.42f * A, .5f, .5f, .15f, 1.1f); for (int j : {7, 9}) p.f[j] += .55f; for (int j : {8, 10}) p.f[j] -= .5f; p.f[2] = -.5f; break;
    case Push: gait(.42f, .7f, .45f, 0, 0); h.armR(1.9f, .08f, 1.95f, .02f); h.armL(1.9f, .08f, 1.95f, .02f); break;
    case Jump: { float sq = u < .22f ? S(u / .22f * PI) : u > .8f ? S((u - .8f) / .2f * PI) * .8f : 0, f = std::clamp((u - .2f) / .62f, 0.f, 1.f), air = S(f * PI); stand(sq * .75f + air * .45f); p.lift = .42f * A * 4 * f * (1 - f); p.lean = .45f * sq; float r = -1.f * sq + 2.7f * air; h.armR(r, .2f + .25f * air, r + .3f, .1f); h.armL(r, .2f + .25f * air, r + .3f, .1f); } break;
    case Crouch: { float e = ease(t / .25f); stand(.85f * e); p.lean = .45f * e; p.f[2] = -.35f * e; h.armR(.6f * e, .2f, 1.5f * e + .2f, 0); h.armL(.6f * e, .2f, 1.5f * e + .2f, 0); } break;
    case Kick: { float w = pulse(u, .42f, .55f), ch = ease(u / .18f) * (1 - ease((u - .2f) / .2f)); h.legR((1.65f * w + .3f * ch) * std::min(A, 1.3f), .1f, 1.5f * ch + .08f); h.legL(-.05f, .08f, .25f * w + .05f); p.lean = -.35f * w; p.f[2] = .25f * w; p.twist = .35f * w; h.armR(-.7f * w, .5f * w + .16f, -.3f * w + .3f, .3f * w); h.armL(.9f * w, .4f * w + .16f, 1.8f * w + .2f, 0); } break;
    case Dance: { float q = t * 5.2f, k = .5f + .5f * S(q), m = 1 - k; int part = int(q / (4 * PI)) % 3; stand(.16f + .1f * std::fabs(S(q))); p.side = .16f * S(q); p.twist = .3f * S(q); h.legR(.25f + .6f * k, .16f, 1.f * k + .3f); h.legL(.25f + .6f * m, .16f, 1.f * m + .3f); p.lift = .02f * std::fabs(S(q)); p.o[2] = -.18f * S(q);
        if (part == 0) { h.armR(.2f, .4f + 2.1f * k, .3f, .7f + 2.1f * k); h.armL(.2f, .4f + 2.1f * m, .3f, .7f + 2.1f * m); } else if (part == 1) { h.armR(1.5f, .5f, 2.4f + .6f * S(q * 2), 0); h.armL(1.5f, .5f, 2.4f - .6f * S(q * 2), 0); } else { h.armR(0, 1.5f + .3f * S(q), 0, 2.4f + .7f * S(q * 2)); h.armL(0, 1.5f - .3f * S(q), 0, 2.4f - .7f * S(q * 2)); } } break;
    case Die: { float e = ease(u / .55f), hit = pulse(u, .12f, .2f); e *= e; stand(.4f * pulse(u, .25f, .4f)); p.rot = -PI / 2 * e; p.lean = -.12f * hit; h.legR(.1f + .25f * e, .12f + .1f * e, .5f * e); h.legL(.03f, .1f + .15f * e, .08f); h.armR(.9f * hit, .3f + .9f * e, .9f * hit + .15f, .3f + 1.1f * e); h.armL(.9f * hit, .3f + .7f * e, .9f * hit + .1f, .3f + .4f * e); p.lift = .015f * e; } break;
    case Sleep: { float e = ease(t / .9f); p.rot = -PI / 2 * e; h.legR(.1f + .5f * e, .1f, 1.1f * e); h.armR(.25f * e, .3f, 1.f * e + .1f, -.7f * e); h.armL(.05f, .3f + .8f * e, .05f, 2.3f * e); p.lean = .015f * S(t * 1.4f); p.lift = .015f * e; } break;
    case Hit: { float w = std::exp(-u * 4) * std::min(1.f, u * 14); stand(.3f * w); p.lean = -.6f * w * A; p.f[2] = -.4f * w; p.twist = .5f * w; h.armR(.9f * w, .16f + .7f * w, 1.4f * w + .2f, .5f * w); h.armL(.7f * w, .16f + .9f * w, 1.2f * w + .2f, .7f * w); p.dx = -.5f * w; } break;
    case Sit: { float e = ease(t / .45f); h.legR(1.55f * e, .14f, 1.5f * e); h.legL(1.5f * e, .14f, 1.42f * e); p.lean = .06f * e + .015f * br; h.armR(.55f * e, .14f, 1.25f * e + .1f, 0); h.armL(.55f * e, .14f, 1.25f * e + .1f, 0); } break;
    case Fly: { float e = ease(t / .6f), q = S(t * 2.4f); p.lift = .55f * e + .035f * q; p.rot = 1.2f * e; h.armR(2.9f * e, .12f, 3.f * e, .06f); h.armL(.1f, .2f, .12f, .15f); h.legR(-.08f, .05f, .12f + .05f * q); h.legL(-.03f, .05f, .3f - .05f * q); p.f[2] = -.9f * e; p.roll = .08f * q; } break;
    case Swim: { float e = ease(t / .4f), q = t * 4.2f * h.s.speed; p.lift = .3f + .02f * S(q); p.rot = 1.42f * e; p.f[2] = -.6f; float a1 = -q, a2 = -q + PI; h.armR(a1, .15f, a1 - .25f, .1f); h.armL(a2, .15f, a2 - .25f, .1f); float k = .28f * S(q * 2.4f); h.legR(k, .04f, .12f + std::max(0.f, -k)); h.legL(-k, .04f, .12f + std::max(0.f, k)); p.roll = .22f * S(q); } break;
    case Climb: { float q = t * 4 * h.s.speed, k = .5f + .5f * S(q), m = 1 - k; h.armR(2.1f + .7f * k, .2f, 2.7f + .35f * k, .1f); h.armL(2.1f + .7f * m, .2f, 2.7f + .35f * m, .1f); h.legR(.35f + 1.f * m, .2f, .6f + 1.f * m); h.legL(.35f + 1.f * k, .2f, .6f + 1.f * k); p.side = .06f * S(q); p.lift = std::min(1.f, t * .25f) + .02f * std::fabs(S(q)); } break;
    case Roll: { float w = pulse(u, .16f, .82f); p.rot = 2 * PI * ease((u - .06f) / .82f); h.legR(2.1f * w, .1f, 2.4f * w); h.legL(2.1f * w, .1f, 2.4f * w); p.lean = .75f * w; p.f[2] = .6f * w; h.armR(1.5f * w, .2f, 2.4f * w, -.3f * w); h.armL(1.5f * w, .2f, 2.4f * w, -.3f * w); } break;
    case Spin: p.spin = t * 7 * h.s.speed; h.armR(0, 1.45f, 0, 1.5f); h.armL(0, 1.45f, 0, 1.5f); h.legR(.1f, .06f, .9f); break;
    case Crawl: { float s = S(ph); p.lean = 1.38f; p.f[2] = -1.f; h.legR(.4f * s + .15f, .1f, 1.55f); h.legL(-.4f * s + .15f, .1f, 1.55f); h.armR(1.38f - .4f * s, .12f, 1.5f - .4f * s, .05f); h.armL(1.38f + .4f * s, .12f, 1.5f + .4f * s, .05f); } break;
    default: break;
    }
}
static void humanUpper(H& h, Act a, float u, int side) {
    float t = h.t; Pose3& p = h.p;
    switch (a) {
    case Slash: { float w = ease(u / .32f), c = ease((u - .34f) / .16f), r = ease((u - .68f) / .32f); float f = 2.75f * w - 2.1f * c, o = .55f * w - .75f * c; h.armR(f * (1 - r) + .02f, o * (1 - r) + .16f * r, (f + .75f * w * (1 - c) + .15f * c) * (1 - r) + .22f, o * (1 - r)); h.armL(.5f * w * (1 - r), .3f, 1.3f * w * (1 - r) + .2f, .05f); p.twist += (-.45f * w + 1.05f * c) * (1 - r); p.lean += (-.12f * w + .42f * c) * (1 - r) * std::min(h.A, 1.4f); } break;
    case Punch: { float w = pulse(u, .28f, .42f); float gf = .55f, ge = 2.35f; auto hitArm = [&](bool right) { float f = gf + 1.f * w, e = ge - .8f * w; if (right) h.armR(f, .12f, e, -.12f * w); else h.armL(f, .12f, e, -.12f * w); }; if (side) { h.armR(gf, .15f, ge, -.1f); hitArm(false); p.twist += -.5f * w; } else { h.armL(gf, .15f, ge, -.1f); hitArm(true); p.twist += .5f * w; } p.lean += .16f * w * h.A; } break;
    case Wave: h.armR(.15f, 2.05f, .15f, 2.75f + .45f * S(t * 9 * h.s.speed)); p.o[2] += .08f * S(t * 4.5f); break;
    case Cast: { float e = pulse(u, .4f, .85f), ch = pulse(u, .25f, .32f), k = .04f * S(t * 38) * e; h.armR(1.5f * e + k, .2f + .5f * ch, 1.6f * e + .2f, .9f * ch); h.armL(1.5f * e - k, .2f + .5f * ch, 1.6f * e + .2f, .9f * ch); p.lean += -.2f * ch + .14f * e; } break;
    case Throw: { float w = ease(u / .36f), c = ease((u - .38f) / .16f), r = ease((u - .7f) / .3f); float f = 2.3f * w - 1.3f * c, o = .7f * w - .6f * c; h.armR(f * (1 - r), o * (1 - r) + .16f * r, (f + 1.3f * w * (1 - c)) * (1 - r) + .22f, .2f * w * (1 - r)); h.armL(1.4f * w * (1 - c), .2f, 1.5f * w * (1 - c) + .2f, .1f); p.twist += (-.6f * w + 1.2f * c) * (1 - r); p.lean += (-.25f * w + .6f * c) * (1 - r); } break;
    case Block: { float e = ease(t / .12f); h.armR(1.15f * e, .15f, 2.6f * e, -.35f * e); h.armL(1.3f * e, .15f, 2.7f * e, -.35f * e); p.lean += .12f * e; p.f[2] += .1f; } break;
    case Cheer: { float q = std::fabs(S(t * 6)); h.armR(.1f, 2.4f + .3f * q, .1f, 2.75f + .2f * q); h.armL(.1f, 2.4f + .3f * q, .1f, 2.75f + .2f * q); p.f[2] -= .15f; p.lift += .07f * q; } break;
    default: break;
    }
}
// ================= Остальные тела =================
static void from2D(const Character3& c, const Pose& q, Pose3& p) {
    for (int i = 0; i < MaxJoints; i++) p.f[i] = q.w[i];
    p.lift = q.lift; p.rot = q.rot; p.sx = q.sx; p.sy = q.sy; p.dx = q.dx; (void)c;
}
static void serpent(Pose3& p, Act a, float u, float t, float ph, const Style& s) {
    float A = s.amp; auto wave = [&](float amp, float f) { for (int i = 1; i < 8; i++) p.o[i] = amp * S(f + i * .95f) * (.45f + i * .09f); }; wave(.12f, -t * 2);
    auto rise = [&](float e, float q) { p.f[1] = (-.25f + .25f * q) * e; p.f[2] = (-1.35f - .1f * q) * e; p.f[3] = -1.15f * e; };
    switch (a) {
    case Walk: case Crawl: case Push: case Sneak: wave(.5f * A, ph); break;
    case Run: wave(.68f * A, ph); break;
    case Fly: case Swim: case Climb: wave(.45f * A, -t * 7 * s.speed); p.lift = .35f + .03f * S(t * 3); if (a == Climb) p.rot = -.8f; break;
    case Slash: case Punch: case Kick: case Throw: case Cast: { float w = ease(u / .35f), f = pulse(std::max(0.f, u - .3f) / .7f, .15f, .3f); wave(.35f * w, 1); rise(w * (1 - .75f * f) * (1 - ease((u - .8f) / .2f)), -.4f); p.dx = -.4f * (u < .3f) + 2.6f * f * (u < .55f); } break;
    case Dance: case Wave: case Cheer: case Block: case Sit: { float e = ease(t / .5f), q = S(t * 5); rise(e, a == Sit ? 0 : q); p.o[1] = .5f * S(t * 2.5f) * e * (a != Sit); p.o[2] = .35f * S(t * 2.5f - .5f) * e * (a != Sit); } break;
    case Die: p.roll = PI * ease(u / .5f); break;
    case Sleep: for (int i = 1; i < 8; i++) p.o[i] = ease(t) * i * .85f; break;
    default: break;
    }
}
static void crawler(Pose3& p, Act a, float u, float t, float ph, const Style& s) {
    // f = взмах вперёд, o = подъём лапы
    auto each = [&](auto fn) { for (int d = 0; d < 2; d++) for (int i = 0; i < 4; i++) fn(2 + d * 8 + i * 2, d, i); }; each([&](int k, int d, int i) { p.o[k] = .02f * S(t * 2 + i + d); });
    auto go = [&](float amp) { each([&](int k, int d, int i) { float f = ph + PI * ((i + d) & 1); p.f[k] = p.f[k + 1] = amp * S(f); float up = std::max(0.f, std::cos(f)); p.o[k] = .4f * up; p.o[k + 1] = .15f * up; }); };
    switch (a) {
    case Walk: case Sneak: case Push: case Crawl: go(.26f * s.amp); break;
    case Run: case Climb: case Swim: case Fly: go(.38f * s.amp); if (a != Run) p.lift = .3f; break;
    case Slash: case Punch: case Kick: case Throw: case Cast: case Wave: case Block: case Cheer: { bool hold = a == Wave || a == Block || a == Cheer; float e = hold ? ease(t / .2f) : pulse(u, .3f, .5f), q = S(t * 10) * .25f * hold; each([&](int k, int d, int i) { if (i == 0) { p.o[k] = (1.f + q * (d ? 1 : -1)) * e; p.o[k + 1] = (1.4f + q) * e; p.f[k] = p.f[k + 1] = .35f * e; } }); p.rot = -.22f * e; p.dx = (!hold && u > .28f && u < .55f) ? 1.4f : 0; } break;
    case Dance: each([&](int k, int d, int i) { p.o[k] = .35f * std::max(0.f, S(t * 6 + i * 1.6f + d * PI)); p.o[k + 1] = p.o[k] * .6f; }); p.spin = .5f * S(t * 2); p.sy = 1; break;
    case Die: { float e = ease(u / .5f); p.roll = PI * e; p.lift = .25f * S(std::min(u / .5f, 1.f) * PI); each([&](int k, int, int) { p.o[k] = -.5f * e; p.o[k + 1] = 1.1f * e; }); } break;
    case Sit: case Sleep: case Crouch: { float e = ease(t / .4f); each([&](int k, int, int) { p.o[k] = .5f * e; p.o[k + 1] = .25f * e; }); } break;
    default: break;
    }
}
static void evalAct3(const Character3& c, Act a, Pose3& p, float ph, float t, float u, const Style& st) {
    if (c.kind == Humanoid) { H h{p, t, ph, st.amp, st}; human(h, a, u); return; }
    if (c.kind == Serpent || c.kind == ManyLegs) { if (c.kind == Serpent) serpent(p, a, u, t, ph, st); else crawler(p, a, u, t, ph, st); if (a == Jump) { float f = std::clamp((u - .22f) / .58f, 0.f, 1.f), q = u < .22f ? S(u / .22f * PI) : u > .8f ? S((u - .8f) / .2f * PI) : 0; p.lift = .45f * st.amp * 4 * f * (1 - f); p.sy = 1 - .2f * q; } if (a == Roll) { p.rot = 2 * PI * ease(u); p.lift += .12f * S(u * PI); } if (a == Hit) { float w = std::exp(-u * 4) * std::min(1.f, u * 14); p.rot = -.3f * w; p.dx = -.7f * w; } }
    else { Pose q; evalAct(c.flat, a, q, ph, t, u, st); from2D(c, q, p); if (a == Spin) p.sx = 1; }
    if (a == Spin) p.spin = t * 7 * st.speed;
}
static void fromSketch(const Character3& c, const Pose& q, bool sideways, Pose3& p) {   // 2D-поза из видео или наброска
    if (c.kind != Humanoid) { if (c.kind == Serpent) for (int i = 0; i < 8; i++) p.o[i] = -q.w[i]; else if (c.kind == ManyLegs) for (int i = 2; i < 18; i++) p.o[i] = q.w[i] * (i < 10 ? 1 : -1); else from2D(c, q, p); p.lift = q.lift; p.dx = q.dx; return; }
    for (int i = 3; i < 11; i++) { float th = c.flat.restAngle[i] - q.w[i]; if (sideways) { p.f[i] = th; p.o[i] = i < 7 ? .1f : .04f; } else { p.f[i] = 0; p.o[i] = (i == 3 || i == 4 || i == 7 || i == 8) ? -th : th; } }
    if (sideways) { p.lean = q.w[1]; p.f[2] = q.w[2]; } else { p.side = q.w[1]; p.o[2] = q.w[2]; } p.lift = q.lift; p.dx = sideways ? q.dx : 0;
}

// ================= Проигрывание =================
template <class F> static void zip(Pose3& a, const Pose3& b, F f) { for (int i = 0; i < MaxJoints3; i++) { f(a.f[i], b.f[i]); f(a.o[i], b.o[i]); } f(a.lean, b.lean); f(a.side, b.side); f(a.twist, b.twist); f(a.lift, b.lift); f(a.rot, b.rot); f(a.roll, b.roll); f(a.spin, b.spin); f(a.sx, b.sx); f(a.sy, b.sy); f(a.curlR, b.curlR); f(a.curlL, b.curlL); }
static float wrap(float a) { return std::remainder(a, 2 * PI); }
void Animator3::attach(const Character3* c) { c_ = c; text_.attach(c ? &c->flat : nullptr); q_ = {Step()}; qi_ = 0; t_ = phase_ = vx_ = want_ = 0; planted_ = key_ = ctlKey_ = -1; fresh_ = true; ctl_ = hold_ = false; path_.clear(); last_.clear(); position.y = 0; sag_.clear(); if (c_ && c_->ok()) update(0); }
void Animator3::head(const Step& s) { switch (s.heading) { case 'L': want_ = viewYaw - PI / 2; break; case 'R': want_ = viewYaw + PI / 2; break; case 'F': want_ = viewYaw + PI; break; case 'B': want_ = viewYaw; break; default: break; } }
void Animator3::play(std::vector<Step> s) { if (s.empty()) return; q_ = std::move(s); qi_ = 0; hold_ = ctl_ = false; ctlKey_ = -1; path_.clear(); t_ = 0; planted_ = -1; head(q_[0]); }
bool Animator3::describe(const std::string& s, bool re) { if (!re && s == last_) return true; text_.clips = clips; auto p = text_.parse(s); if (p.empty()) return false; play(std::move(p)); last_ = s; return true; }
void Animator3::followPath(std::vector<V3> p) { if (p.size() < 2) return; play({Step()}); path_ = std::move(p); pathS_ = 0; last_.clear(); }
void Animator3::holdPose(const Pose& p) { held_ = Pose3(); fromSketch(*c_, p, false, held_); held_.lift = held_.dx = 0; hold_ = true; path_.clear(); last_.clear(); want_ = 0; }
void Animator3::control(float x, float z, bool run, bool jump, bool attack, bool crouch) {
    bool mv = std::hypot(x, z) > .1f, any = mv || jump || attack || crouch; if (!any && !ctl_) return; if (mv) want_ = std::atan2(x, z);
    if (ctl_ && qi_ < q_.size()) { const Step& s = q_[qi_]; if ((s.base == Jump || s.over == Slash) && t_ < actLen(s.over != ActCount ? s.over : s.base) * .95f) { ctlKey_ = -1; return; } }
    Step s; s.base = jump ? Jump : mv ? (crouch ? Sneak : run ? Run : Walk) : crouch ? Crouch : Idle; if (attack) s.over = Slash; int key = s.base * 100 + s.over; if (key == ctlKey_ && !jump && !attack) return; play({s}); last_.clear(); ctl_ = true; ctlKey_ = key;
}
void Animator3::drive(const Step& s) {
    if (!hold_ && path_.empty() && q_.size() == 1 && qi_ == 0 && q_[0].base == s.base && q_[0].over == s.over && q_[0].clip == s.clip) { q_[0].style = s.style; return; }
    play({s}); last_.clear();
}
Act Animator3::acting() const { if (q_.empty()) return Idle; const Step& s = q_[qi_]; return s.over != ActCount && s.base == Idle ? s.over : s.base; }
Pose3 Animator3::target(const Step& s, float dt, float& L, bool& loops) {
    Pose3 p; Act main = s.over != ActCount ? s.over : s.base; float sp = s.style.speed; L = actLen(main) / sp; loops = L == 0;
    if (s.base == Learned && s.clip >= 0 && s.clip < (int)clips.size() && !clips[s.clip].frames.empty()) {
        const Clip& c = clips[s.clip]; float n = (float)c.frames.size(), f = t_ * c.fps * sp; L = n / c.fps / sp; loops = c.loop; f = c.loop ? std::fmod(f, n) : std::min(f, n - 1); size_t i = std::min((size_t)f, c.frames.size() - 1), j = c.loop ? (i + 1) % c.frames.size() : std::min(i + 1, c.frames.size() - 1); float k = f - i, mean = 0; for (auto& q : c.frames) mean += q.dx / n;
        Pose q; for (int b = 0; b < MaxJoints; b++) q.w[b] = c.frames[i].w[b] + wrap(c.frames[j].w[b] - c.frames[i].w[b]) * k; q.lift = c.frames[i].lift + (c.frames[j].lift - c.frames[i].lift) * k; q.dx = c.frames[i].dx; fromSketch(*c_, q, std::fabs(mean) > .25f, p); return p;
    }
    float hz = s.base == Run ? 1.55f : s.base == Walk ? 1.f : s.base == Sneak ? .7f : .85f; hz *= c_->kind == Quadruped ? (s.base == Run ? 1.35f : 1.1f) : c_->kind == ManyLegs ? 1.7f : c_->kind == Limbless ? 1.2f : 1.f;
    phase_ = std::fmod(phase_ + dt * hz * sp * 2 * PI * (c_->kind == Serpent ? -1 : 1), 2 * PI * 1000);
    if (phase_ < 0 && c_->kind == Limbless) phase_ += 2 * PI;
    float B = actLen(s.base) / sp, u = B > 0 ? (t_ >= B * s.repeat ? 1 : std::fmod(t_, B) / B) : 0; if (holdU >= 0) u = holdU; evalAct3(*c_, s.base, p, phase_, t_ * (loco(s.base) ? 1 : sp), u, s.style);
    if (s.over != ActCount) {
        float v = L > 0 ? (t_ >= L * s.repeat ? 1 : std::fmod(t_, L) / L) : 0; int side = L > 0 ? int(t_ / L) & 1 : 0;
        if (c_->kind == Humanoid) { H h{p, t_, phase_, s.style.amp, s.style}; humanUpper(h, s.over, v, side); }
        else if (s.base == Idle) { p = Pose3(); evalAct3(*c_, s.over, p, phase_, t_, v, s.style); }
        else { Pose3 q; evalAct3(*c_, s.over, q, phase_, t_, v, s.style); const auto& sk = skeleton(c_->kind); for (size_t i = 0; i < sk.size(); i++) if (sk[i].role != 3 && sk[i].role != 6) p.f[i] = q.f[i], p.o[i] = q.o[i]; p.dx = q.dx; }
    }
    if (c_->kind == Humanoid) {                          // кисти: кулак в драке, раскрытая ладонь в приветствии
        auto fist = [&](float r, float l) { p.curlR = r; p.curlL = l; }; if (s.base == Run) fist(.7f, .7f); else if (s.base == Climb || s.base == Kick) fist(.75f, .75f); else if (s.base == Crawl || s.base == Push || s.base == Swim || s.base == Fly) fist(.05f, .05f); else if (s.base == Dance) fist(.35f + .3f * S(t_ * 5), .35f - .3f * S(t_ * 5));
        if (s.over == Slash || s.over == Punch) fist(1, s.over == Punch ? 1 : .5f); else if (s.over == Block) fist(1, 1); else if (s.over == Wave) p.curlR = 0; else if (s.over == Cast || s.over == Cheer) fist(.05f, .05f); else if (s.over == Throw) p.curlR = t_ < .45f * L ? .8f : 0;
    }
    const Style& m = s.style; if (s.base != Die && s.base != Sleep) {
        if (c_->kind == Humanoid) { p.lean += .24f * m.droop; p.f[2] += .45f * m.droop; } else if (c_->kind == Quadruped) p.f[2] += .5f * m.droop;
        float q = t_ * 2.3f; p.lift += .05f * m.bounce * std::fabs(S(loco(s.base) ? phase_ : t_ * 6)); p.roll += .16f * m.sway * S(q) + .05f * m.sway * S(q * 2.7f); p.spin += .15f * m.sway * S(q * .7f); }
    return p;
}
void Animator3::update(float dt) {
    if (!c_ || !c_->ok() || q_.empty()) return;
    dt = std::clamp(dt, 0.f, .05f); float L; bool loops; Pose3 p; bool pathing = !path_.empty(); t_ += dt;
    if (hold_) p = held_;
    else if (pathing) {
        float total = 0; for (size_t i = 1; i < path_.size(); i++) total += len(path_[i] - path_[i - 1]);
        float s = pathS_; V3 at = path_.back(), tan; for (size_t i = 1; i < path_.size(); i++) { V3 d = path_[i] - path_[i - 1]; float l = len(d); if (s <= l && l > 0) { at = path_[i - 1] + d * (s / l); tan = d * (1 / l); break; } s -= l; }
        if (len(tan) > .1f) want_ = std::atan2(tan.x, tan.z);
        Step st; st.base = c_->kind == Winged ? Fly : Run; if (q_[0].base != st.base) q_ = {st}, qi_ = 0;
        p = target(st, dt, L, loops); position.x = at.x; position.z = at.z; if (pathS_ >= total) { path_.clear(); q_ = {Step()}; qi_ = 0; t_ = 0; }
    } else {
        p = target(q_[qi_], dt, L, loops); const Step& s = q_[qi_]; bool last = qi_ + 1 >= q_.size(); float end = s.seconds > 0 ? s.seconds : loops ? (last ? 1e9f : (s.base == Learned ? L * std::max(2, s.repeat) : 2.f * s.repeat)) : L * s.repeat;
        if (t_ >= end && !(last && s.base == Die)) { if (!last) { qi_++; head(q_[qi_]); } else { Step n; n.base = (loco(s.base) && s.over != ActCount && s.seconds <= 0) ? s.base : Idle; n.style = s.style; q_ = {n}; qi_ = 0; ctlKey_ = -1; } t_ = 0; planted_ = -1; p = target(q_[qi_], 0, L, loops); }
    }
    int now = hold_ ? -7 : (int)qi_ * 1000 + q_[qi_].base * 30 + q_[qi_].over;
    if (fresh_) { off_ = Pose3(); off_.sx = off_.sy = off_.curlR = off_.curlL = 0; fresh_ = false; }
    else if (now != key_ || (t_ <= dt * 1.01f && !pathing)) { off_ = cur_; zip(off_, p, [](float& a, float b) { a -= b; }); auto w = [](float& a, float) { a = wrap(a); }; float l = off_.lift, sx = off_.sx, sy = off_.sy, cr = off_.curlR, cl = off_.curlL; zip(off_, off_, w); off_.lift = l; off_.curlR = cr; off_.curlL = cl; off_.sx = sx; off_.sy = sy; }
    key_ = now; float k = std::exp(-dt * 11); zip(off_, off_, [&](float& a, float) { a *= k; }); cur_ = p; zip(cur_, off_, [](float& a, float b) { a += b; });
    yaw += wrap(want_ - yaw) * std::min(1.f, dt * 9); if (post) { Pose3 q = cur_; post(q); solve(q, dt); } else solve(cur_, dt);
    if (hold_) return;
    const Step& s = q_[qi_]; Act a = s.base; float v = 0; bool legged = c_->kind == Humanoid || c_->kind == Quadruped;
    if (legged && (a == Walk || a == Run || a == Push || a == Sneak || a == Crawl)) {          // скорость задаёт опорная нога
        const int F[2][4] = {{8, 10, 8, 10}, {5, 7, 9, 11}}; int f = 0; float lo = 1e9f; for (int j : F[c_->kind == Quadruped]) if (jw_[j].y < lo) lo = jw_[j].y, f = j;
        V3 d = jw_[f] - position; float z = d.x * std::sin(yaw) + d.z * std::cos(yaw); if (f == planted_ && dt > 0) { float w = (plant_ - z) / dt; if (w > 0 && cur_.lift < .02f) vx_ += (std::min(w, 4.f) - vx_) * std::min(1.f, dt * 14); } planted_ = f; plant_ = z; v = vx_;
    } else { planted_ = -1; if (a != Jump) { float g = c_->kind == Limbless ? (std::fmod(phase_ / (2 * PI), 1.f) < .3f ? 0 : 1.2f) : 1.f, sp = s.style.speed; vx_ = a == Walk || a == Crawl || a == Push || a == Sneak ? .5f * sp * g : a == Run ? 1.1f * sp * g : a == Fly ? 1.3f * sp : a == Swim ? .6f * sp : a == Roll ? 1.3f * sp : 0; } v = vx_; }
    if (pathing) { pathS_ += dt * std::max(v, .4f); return; }
    if (inPlace) return;
    float go = (v + p.dx) * dt; position.x += go * std::sin(yaw); position.z += go * std::cos(yaw); solve(cur_, 0);
}
static std::array<float, 4> quat(const M3& a) {
    const float* m = a.m; float t = m[0] + m[4] + m[8]; std::array<float, 4> q; if (t > 0) { float s = std::sqrt(t + 1) * 2; q = {(m[7] - m[5]) / s, (m[2] - m[6]) / s, (m[3] - m[1]) / s, s / 4}; } else if (m[0] > m[4] && m[0] > m[8]) { float s = std::sqrt(1 + m[0] - m[4] - m[8]) * 2; q = {s / 4, (m[1] + m[3]) / s, (m[2] + m[6]) / s, (m[7] - m[5]) / s}; } else if (m[4] > m[8]) { float s = std::sqrt(1 + m[4] - m[0] - m[8]) * 2; q = {(m[1] + m[3]) / s, s / 4, (m[5] + m[7]) / s, (m[2] - m[6]) / s}; } else { float s = std::sqrt(1 + m[8] - m[0] - m[4]) * 2; q = {(m[2] + m[6]) / s, (m[5] + m[7]) / s, s / 4, (m[3] - m[1]) / s}; }
    float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]); for (float& v : q) v /= l; return q;
}
static M3 fromQuat(std::array<float, 4> q) { float a = q[0], b = q[1], c = q[2], w = q[3]; return {{1 - 2 * (b * b + c * c), 2 * (a * b - c * w), 2 * (a * c + b * w), 2 * (a * b + c * w), 1 - 2 * (a * a + c * c), 2 * (b * c - a * w), 2 * (a * c - b * w), 2 * (b * c + a * w), 1 - 2 * (a * a + b * b)}}; }
static M3 mix(const M3& a, const M3& b, float t) { if (t >= 1) return b; auto p = quat(a), q = quat(b); float c = p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3]; if (c < 0) { c = -c; for (float& v : q) v = -v; } float u = 1 - t, v = t; if (c < .9995f) { float w = std::acos(c), s = std::sin(w); u = std::sin(u * w) / s; v = std::sin(v * w) / s; } std::array<float, 4> r; float l = 0; for (int i = 0; i < 4; i++) r[i] = p[i] * u + q[i] * v, l += r[i] * r[i]; l = std::sqrt(l); for (float& x : r) x /= l; return fromQuat(r); }
void Animator3::solve(const Pose3& p, float dt) {
    const auto& J = c_->joints; const auto& R = c_->rest; int n = (int)J.size(), nc = c_->core; const auto& sk = skeleton(c_->kind); auto& M = fr_.bone; M.resize(n);
    // 1. повороты основных костей от движения. Родитель здесь по схеме тела, а не по раздробленной цепочке
    auto par = [&](int i) { return i < (int)sk.size() ? sk[i].parent : i == 15 ? 8 : 10; };
    M3 root = RY(p.spin) * RX(p.rot) * RZ(p.roll), trunk = RX(p.lean) * RY(p.twist) * RZ(-p.side); M[0] = root; bool set[MaxJoints3] = {true};
    auto B = [](float f, float o, float s) { return RX(-f) * RZ(s * o); };
    for (int left = nc - 1, g = 0; left > 0 && g < 24; g++) for (int i = 1; i < nc; i++) if (!set[i] && set[par(i)]) {
        int q = par(i); M3 r;
        if (J[i].rigid) r = M[q];
        else if (c_->kind == Humanoid) {
            if (i == 1) r = root * trunk; else if (i == 2) r = root * trunk * RY(p.headYaw) * RX(p.f[2]) * RZ(-p.o[2]);
            else if (i >= 15) r = root * RX(-.35f * p.f[q]);                                  // стопа меньше наклоняется, чем голень
            else { float s = i == 3 || i == 4 || i == 7 || i == 8 ? -1.f : 1.f; V3 v = R[i] - R[q]; bool arm = i < 7; float o0, f0 = 0; if (arm) o0 = std::atan2(s * v.x, -v.y); else { o0 = std::atan2(s * v.x, std::hypot(v.y, v.z)); f0 = std::atan2(v.z, -v.y); }
                M3 b0 = B(f0, o0, s); M3 l = B(p.f[i], p.o[i], s) * T(b0) * arc(v, b0 * V3{0, -1, 0}); r = arm ? root * trunk * l : root * l; }
        }
        else if (c_->kind == Quadruped) r = root * RX(p.f[i] + (sk[i].followsTrunk ? p.f[1] : 0));
        else if (c_->kind == Winged) r = root * RZ(-p.f[i]);
        else if (c_->kind == Serpent) r = root * RY(p.o[i]) * RX(p.f[i]);
        else if (c_->kind == ManyLegs) { float s = i < 2 ? 0 : (R[i - i % 2].x < R[0].x ? -1.f : 1.f); r = root * RY(-s * p.f[i]) * RZ(s * p.o[i]); }
        else r = root * RX(p.f[i]);
        if (c_->kind != Humanoid && p.headYaw != 0 && i == (c_->kind == Quadruped ? 2 : c_->kind == Winged || c_->kind == ManyLegs ? 1 : -1)) r = r * RY(p.headYaw);
        M[i] = r; set[i] = true; left--; }
    // 2. весь скелет, сколько бы в нём ни было костей: части изгиба, пальцы, пружинящие цепочки
    std::vector<V3> P(n); float cy = std::cos(yaw), sn = std::sin(yaw); if ((int)sag_.size() != n) tip_.assign(n, {}), sag_.assign(n, {}), sagV_.assign(n, {}), still_ = true;
    for (int i : c_->order) {
        const Node& a = J[i]; if (a.parent < 0) { P[i] = {}; continue; } V3 d = R[i] - R[a.parent];
        if (i >= nc) switch (a.drive) {
            case DriveBend: { int q = par(a.core); M[i] = mix(M[q < 0 ? 0 : q], M[a.core], a.t); } break;
            case DriveFinger: { float cl = a.side < 0 ? p.curlR : p.curlL; float step = a.t - (a.follow >= 0 && J[a.follow].group == a.group ? J[a.follow].t : 0); M[i] = M[a.follow] * RZ(-a.side * cl * 3.6f * step); } break;
            case DriveLoose: { M3 b = M[a.follow]; V3 u = b * d, at = P[a.parent] + u, w{position.x + at.x * cy + at.z * sn, position.y + at.y + p.lift, position.z - at.x * sn + at.z * cy}; float L = len(d); V3& o = sag_[i]; V3& v = sagV_[i];
                if (dt > 0) { if (!still_) { V3 mv = w - tip_[i] + V3{carry.x * cy + carry.z * sn, carry.y, -carry.x * sn + carry.z * cy}; float ml = len(mv), lim = .12f; if (ml > lim) mv = mv * (lim / ml); o = o - mv * .4f; } float k = 190 - 60 * a.t, z = 15; v = v + (o * -k - v * z) * dt; o = o + v * dt; float l = len(o), mx = L * .4f; if (l > mx) o = o * (mx / l), v = v * .6f; tip_[i] = w; }
                V3 q{o.x * cy - o.z * sn, o.y, o.x * sn + o.z * cy}; M[i] = arc(u, u + q) * b; } break;
            default: M[i] = M[a.follow >= 0 ? a.follow : a.core]; }
        P[i] = P[a.parent] + M[i] * d;
    }
    if (dt > 0) still_ = false;
    float lo = 1e9f; for (int i = 0; i < nc; i++) if (i < 15 || c_->kind != Humanoid) lo = std::min(lo, P[i].y);
    float sy = p.sy, sx = p.sx * (c_->kind == Limbless ? 1 + (1 - sy) * .55f : 1 + (1 - sy) * .35f), base = lo - c_->groundPad; const auto& v = c_->mesh.pos; const auto& vn = c_->mesh.normal; out_.resize(v.size()); nrm_.resize(v.size()); std::vector<V3> T0(n); for (int b = 0; b < n; b++) { int q = J[b].parent < 0 ? b : J[b].parent; T0[b] = P[q] - M[b] * R[q]; }
    fr_.off = T0; const float lift = noLift ? 0 : p.lift;
    if (inPlace && !c_->probe.empty()) {   // только выборка вершин: где сейчас самая нижняя точка тела
        float low = 1e9f; for (int i : c_->probe) { const Skin3& k = c_->skin[i]; float y = 0; for (int e = 0; e < 4; e++) { float w = k.weight[e]; if (w < 1e-4f) continue; y += ((M[k.bone[e]] * v[i]).y + T0[k.bone[e]].y) * w; } low = std::min(low, y); }
        bool stand = (c_->kind == Humanoid || c_->kind == Quadruped) && std::fabs(p.rot) + std::fabs(p.roll) < .3f; base = stand ? std::min(base, low + .006f) : low;
        jw_.resize(n); for (int i = 0; i < n; i++) { float x = P[i].x * sx, z = P[i].z * sx; jw_[i] = {x * cy + z * sn, (P[i].y - base) * sy + lift, -x * sn + z * cy}; }
        fr_.root = {0, lift - base * sy, 0}; fr_.sx = sx; fr_.sy = sy; return;
    }
    float deep = 1e9f; for (size_t i = 0; i < v.size(); i++) { const Skin3& k = c_->skin[i]; V3 a, m; for (int e = 0; e < 4; e++) { float w = k.weight[e]; if (w < 1e-4f) continue; const M3& b = M[k.bone[e]]; a = a + (b * v[i] + T0[k.bone[e]]) * w; m = m + b * vn[i] * w; } out_[i] = a; nrm_[i] = m; deep = std::min(deep, a.y); }
    bool legged = (c_->kind == Humanoid || c_->kind == Quadruped) && std::fabs(p.rot) + std::fabs(p.roll) < .3f; base = legged ? std::min(base, deep + .006f) : deep;      // лёжа опора по самой нижней точке
    auto world = [&](V3 a) { float x = a.x * sx, z = a.z * sx; return V3{position.x + x * cy + z * sn, position.y + (a.y - base) * sy + p.lift, position.z - x * sn + z * cy}; };
    for (size_t i = 0; i < out_.size(); i++) { out_[i] = world(out_[i]); V3 m = nrm_[i]; nrm_[i] = {m.x * cy + m.z * sn, m.y, -m.x * sn + m.z * cy}; } jw_.resize(n); for (int i = 0; i < n; i++) jw_[i] = world(P[i]);
    fr_.root = {0, p.lift - base * sy, 0}; fr_.sx = sx; fr_.sy = sy;
}
std::string Animator3::status() const {
    if (hold_) return "поза с наброска";
    if (!path_.empty()) return "идёт по нарисованному пути";
    if (q_.empty()) return "";
    const Step& s = q_[qi_]; std::string r = s.base == Learned && s.clip >= 0 && s.clip < (int)clips.size() ? clips[s.clip].name : actName(s.base); if (s.over != ActCount) r = s.base == Idle ? actName(s.over) : r + " + " + actName(s.over); if (q_.size() > 1) r += "  (" + std::to_string(qi_ + 1) + " из " + std::to_string(q_.size()) + ")"; return r;
}

// ================= GLB =================
static std::string esc(const std::string& s) { std::string o; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; if ((unsigned char)c >= 32) o += c; } return o; }
bool exportGlb(const std::string& path, const Character3& c, const std::vector<BakeClip>& anims, const std::vector<Clip>& learned, const std::vector<uint8_t>& png, const std::vector<std::array<float, 4>>& colors) {
    if (!c.ok()) return false; std::vector<uint8_t> bin; std::ostringstream views, acc; int nv = 0, na = 0;
    auto view = [&](const void* d, size_t n, int target) { while (bin.size() % 4) bin.push_back(0); views << (nv ? "," : "") << "{\"buffer\":0,\"byteOffset\":" << bin.size() << ",\"byteLength\":" << n; if (target) views << ",\"target\":" << target; views << "}"; bin.insert(bin.end(), (const uint8_t*)d, (const uint8_t*)d + n); return nv++; };
    auto accessor = [&](int v, int type, size_t n, const char* k, const std::string& extra = "") { acc << (na ? "," : "") << "{\"bufferView\":" << v << ",\"componentType\":" << type << ",\"count\":" << n << ",\"type\":\"" << k << "\"" << extra << "}"; return na++; };
    const auto& m = c.mesh; size_t n = m.pos.size(); int J = (int)c.joints.size(); V3 a{1e9f, 1e9f, 1e9f}, b{-1e9f, -1e9f, -1e9f}; for (auto& p : m.pos) { a = {std::min(a.x, p.x), std::min(a.y, p.y), std::min(a.z, p.z)}; b = {std::max(b.x, p.x), std::max(b.y, p.y), std::max(b.z, p.z)}; }
    std::ostringstream mm; mm << ",\"min\":[" << a.x << "," << a.y << "," << a.z << "],\"max\":[" << b.x << "," << b.y << "," << b.z << "]";
    int aP = accessor(view(m.pos.data(), n * 12, 34962), 5126, n, "VEC3", mm.str()); std::vector<V3> nn = m.normal; for (auto& q : nn) { float l = len(q); q = l > 1e-9f ? q * (1 / l) : V3{0, 1, 0}; } int aN = accessor(view(nn.data(), n * 12, 34962), 5126, n, "VEC3"), aU = accessor(view(m.uv.data(), n * 8, 34962), 5126, n, "VEC2");
    std::vector<uint16_t> jn(n * 4); std::vector<float> wt(n * 4); for (size_t i = 0; i < n; i++) for (int k = 0; k < 4; k++) { jn[i * 4 + k] = c.skin[i].weight[k] > 0 ? uint16_t(c.skin[i].bone[k]) : 0; wt[i * 4 + k] = c.skin[i].weight[k]; }
    int aJ = accessor(view(jn.data(), n * 8, 34962), 5123, n, "VEC4"), aW = accessor(view(wt.data(), n * 16, 34962), 5126, n, "VEC4"), aC = colors.size() == n ? accessor(view(colors.data(), n * 16, 34962), 5126, n, "VEC4") : -1; std::vector<uint32_t> ix(m.tris.begin(), m.tris.end()); int aI = accessor(view(ix.data(), ix.size() * 4, 34963), 5125, ix.size(), "SCALAR");
    auto pivot = [&](int i) { return c.rest[c.joints[i].parent < 0 ? i : c.joints[i].parent]; }; std::vector<float> ib(size_t(J) * 16, 0); for (int i = 0; i < J; i++) { float* q = &ib[i * 16]; q[0] = q[5] = q[10] = q[15] = 1; V3 p = pivot(i); q[12] = -p.x; q[13] = -p.y; q[14] = -p.z; } int aB = accessor(view(ib.data(), ib.size() * 4, 0), 5126, J, "MAT4");
    // узлы: 0 = сетка, 1 = корень (место и сжатие), 2.. = кости
    std::ostringstream nodes; nodes << "{\"name\":\"mesh\",\"mesh\":0,\"skin\":0},{\"name\":\"root\",\"children\":[2]}";
    for (int i = 0; i < J; i++) { V3 t = c.joints[i].parent < 0 ? c.rest[i] : pivot(i) - pivot(c.joints[i].parent); nodes << ",{\"name\":\"" << esc(c.joints[i].name) << "\",\"translation\":[" << t.x << "," << t.y << "," << t.z << "]"; std::string ch; for (int j = 0; j < J; j++) if (c.joints[j].parent == i) ch += (ch.empty() ? "" : ",") + std::to_string(j + 2); if (!ch.empty()) nodes << ",\"children\":[" << ch << "]"; nodes << "}"; }
    std::ostringstream an; bool firstA = true; const float fps = 30;
    for (auto& cl : anims) {
        Animator3 A; A.clips = learned; A.attach(&c); if (!A.describe(cl.text, true)) continue; int N = std::max(2, int(cl.seconds * fps) + 1); std::vector<float> tm(N); std::vector<V3> tr(N), sc(N); std::vector<std::vector<std::array<float, 4>>> rt(J, std::vector<std::array<float, 4>>(N)); for (int k = 0; k < 15; k++) A.update(1 / 60.f);
        for (int f = 0; f < N; f++) { tm[f] = f / fps; const auto& F = A.frame(); V3 r0 = c.rest[0]; tr[f] = {F.root.x - r0.x * F.sx, F.root.y - r0.y * F.sy, F.root.z - r0.z * F.sx}; sc[f] = {F.sx, F.sy, F.sx}; for (int i = 0; i < J; i++) { int p = c.joints[i].parent; auto q = quat(p < 0 ? F.bone[i] : T(F.bone[p]) * F.bone[i]); if (f) { auto& o = rt[i][f - 1]; if (q[0] * o[0] + q[1] * o[1] + q[2] * o[2] + q[3] * o[3] < 0) for (float& v : q) v = -v; } rt[i][f] = q; } A.update(1 / fps); }
        std::ostringstream tx; tx << ",\"min\":[0],\"max\":[" << tm.back() << "]"; int aT = accessor(view(tm.data(), N * 4, 0), 5126, N, "SCALAR", tx.str()), ns = 0; std::ostringstream ss, cc; auto chan = [&](int ac, int node, const char* what) { ss << (ns ? "," : "") << "{\"input\":" << aT << ",\"output\":" << ac << ",\"interpolation\":\"LINEAR\"}"; cc << (ns ? "," : "") << "{\"sampler\":" << ns << ",\"target\":{\"node\":" << node << ",\"path\":\"" << what << "\"}}"; ns++; };
        chan(accessor(view(tr.data(), N * 12, 0), 5126, N, "VEC3"), 1, "translation"); chan(accessor(view(sc.data(), N * 12, 0), 5126, N, "VEC3"), 1, "scale"); for (int i = 0; i < J; i++) chan(accessor(view(rt[i].data(), N * 16, 0), 5126, N, "VEC4"), i + 2, "rotation");
        an << (firstA ? "" : ",") << "{\"name\":\"" << esc(cl.name) << "\",\"samplers\":[" << ss.str() << "],\"channels\":[" << cc.str() << "]}"; firstA = false;
    }
    int img = png.empty() ? -1 : view(png.data(), png.size(), 0); std::ostringstream j; std::string joints; for (int i = 0; i < J; i++) joints += (i ? "," : "") + std::to_string(i + 2);
    j << "{\"asset\":{\"version\":\"2.0\",\"generator\":\"AutoAnim 3D\"},\"scene\":0,\"scenes\":[{\"nodes\":[0,1]}],\"nodes\":[" << nodes.str() << "],\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":" << aP << ",\"NORMAL\":" << aN << ",\"TEXCOORD_0\":" << aU << ",\"JOINTS_0\":" << aJ << ",\"WEIGHTS_0\":" << aW; if (aC >= 0) j << ",\"COLOR_0\":" << aC;
    j << "},\"indices\":" << aI << ",\"material\":0}]}],\"materials\":[{\"doubleSided\":true,\"pbrMetallicRoughness\":{\"metallicFactor\":0,\"roughnessFactor\":0.9";
    if (img >= 0) j << ",\"baseColorTexture\":{\"index\":0}";
    j << "}}]";
    if (img >= 0) j << ",\"textures\":[{\"source\":0}],\"images\":[{\"mimeType\":\"image/png\",\"bufferView\":" << img << "}]";
    j << ",\"skins\":[{\"inverseBindMatrices\":" << aB << ",\"skeleton\":2,\"joints\":[" << joints << "]}]";
    if (!firstA) j << ",\"animations\":[" << an.str() << "]";
    while (bin.size() % 4) bin.push_back(0); j << ",\"accessors\":[" << acc.str() << "],\"bufferViews\":[" << views.str() << "],\"buffers\":[{\"byteLength\":" << bin.size() << "}]}";
    std::string js = j.str(); while (js.size() % 4) js += ' '; std::ofstream o(path, std::ios::binary); auto u32 = [&](uint32_t v) { o.write((char*)&v, 4); }; u32(0x46546C67); u32(2); u32(uint32_t(28 + js.size() + bin.size())); u32((uint32_t)js.size()); u32(0x4E4F534A); o.write(js.data(), (std::streamsize)js.size()); u32((uint32_t)bin.size()); u32(0x004E4942); o.write((char*)bin.data(), (std::streamsize)bin.size()); return bool(o);
}
} // namespace aa
