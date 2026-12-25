#include "ragdoll.h"
#include <algorithm>
#include <cmath>

std::shared_ptr<Ragdoll> makeRagdoll(const BeastKind& k, const Beast& b, const mat4& M, vec3 velocity) {
  auto g = std::make_shared<Ragdoll>();
  int n = (int)k.bones.size(); float s = b.scale();
  g->ends.assign((size_t)n, {0, 0});
  std::vector<vec3> rest;
  auto world = [&](int bone, vec3 at) { mat4 W = bone < (int)b.bones.size() ? M * b.bones[(size_t)bone] : M; return (W * vec4(at, 1)).xyz(); };
  auto point = [&](int bone, vec3 at, float radius) {
    rest.push_back(at); g->p.push_back(world(bone, at)); g->r.push_back(std::max(.02f, radius * s));
    return (int)g->p.size() - 1;
  };
  auto link = [&](int a, int c, float lo, float hi, float stiff) { float d = length(rest[(size_t)a] - rest[(size_t)c]) * s; g->links.push_back({(uint8_t)a, (uint8_t)c, d * lo, d * hi, stiff}); };
  auto rigid = [&](int a, int c, float stiff = 1) { link(a, c, 1, 1, stiff); };
  auto bone = [&](int j, int a, int c) { g->ends[(size_t)j] = {(uint8_t)a, (uint8_t)c}; };
  const std::vector<Bone>& B = k.bones;

  // хребет, шея, голова, челюсть, хвост — одинаковы у всех
  int rear = point(0, B[0].a, B[0].ra), mid = point(0, B[0].b, B[0].rb), front = point(1, B[1].b, B[1].rb);
  bone(0, rear, mid); bone(1, mid, front);
  int neck = point(2, B[2].b, B[2].rb), snout = point(3, B[3].b, B[3].rb);
  bone(2, front, neck); bone(3, neck, snout);
  int ja = point(4, B[4].a, B[4].ra), jb = point(4, B[4].b, B[4].rb); bone(4, ja, jb);
  int t1 = point(5, B[5].b, B[5].rb), t2 = point(6, B[6].b, B[6].rb), t3 = point(7, B[7].b, B[7].rb);
  bone(5, rear, t1); bone(6, t1, t2); bone(7, t2, t3);

  std::vector<int> torso{rear, mid, front};
  if (k.diet != 2) {
    std::vector<int> hips;
    for (const auto& lg : k.leg) hips.push_back(point(lg.bone, B[(size_t)lg.bone].a, B[(size_t)lg.bone].ra * .6f));
    for (size_t i = 0; i < k.leg.size(); i++) {
      int j = k.leg[i].bone, h = hips[i];
      int knee = point(j, B[(size_t)j].b, B[(size_t)j].rb), foot = point(j + 1, B[(size_t)j + 1].b, B[(size_t)j + 1].rb), toe = point(j + 2, B[(size_t)j + 2].b, B[(size_t)j + 2].rb);
      bone(j, h, knee); bone(j + 1, knee, foot); bone(j + 2, foot, toe);
      rigid(h, knee); rigid(knee, foot); rigid(foot, toe);
      float full = (length(rest[(size_t)h] - rest[(size_t)knee]) + length(rest[(size_t)knee] - rest[(size_t)foot])) * s;
      g->links.push_back({(uint8_t)h, (uint8_t)foot, full * .42f, full * .97f, 1});   // колено гнётся в разумных пределах
      link(knee, toe, .72f, 1.12f, .5f);
      link(mid, knee, .6f, 1.4f, .35f); link(rear, knee, .6f, 1.4f, .25f);             // бедро не проворачивается вокруг
      link(mid, foot, .55f, 1.5f, .2f);
    }
    for (int h : hips) torso.push_back(h);
    if (hips.size() >= 2) { g->sideA = hips[0]; g->sideB = hips[1]; }
  } else {
    int tip[2];
    for (int w = 0; w < 2; w++) {
      int j = 8 + w * 2;
      int root = point(j, B[(size_t)j].a, B[(size_t)j].ra), elbow = point(j, B[(size_t)j].b, B[(size_t)j].rb), end = point(j + 1, B[(size_t)j + 1].b, B[(size_t)j + 1].rb);
      bone(j, root, elbow); bone(j + 1, elbow, end);
      rigid(root, elbow); rigid(elbow, end); link(root, end, .35f, 1.f, .6f); link(mid, elbow, .5f, 1.15f, .15f);
      torso.push_back(root); tip[w] = root;
    }
    g->sideA = tip[0]; g->sideB = tip[1];
  }
  for (size_t i = 0; i < torso.size(); i++) for (size_t j = i + 1; j < torso.size(); j++) rigid(torso[i], torso[j], (torso[i] == rear && torso[j] == front) ? .45f : .9f);
  rigid(front, neck); link(mid, neck, .78f, 1.12f, .4f); rigid(neck, snout); link(front, snout, .7f, 1.08f, .25f);
  rigid(neck, ja); rigid(snout, ja); rigid(neck, jb); rigid(snout, jb); rigid(ja, jb);
  rigid(rear, t1); rigid(t1, t2); rigid(t2, t3); link(mid, t1, .72f, 1.08f, .35f); link(rear, t2, .72f, 1.f, .25f); link(t1, t3, .7f, 1.f, .2f);

  g->prev.resize(g->p.size());
  for (size_t i = 0; i < g->p.size(); i++) g->prev[i] = g->p[i] - velocity * (1.f / 120);
  return g;
}

void pushRagdoll(Ragdoll& g, vec3 at, vec3 velocity, float radius) {
  for (size_t i = 0; i < g.p.size(); i++) {
    float w = saturate(1 - length(g.p[i] - at) / std::max(radius, .05f));
    if (w > 0) g.prev[i] -= velocity * (w / 120);
  }
  g.asleep = false; g.still = 0;
}

bool stepRagdoll(const Planet& p, Ragdoll& g, float dt) {
  if (g.asleep) return false;
  const float h = 1.f / 120;
  float grav = std::max(p.desc.gravity, 1.f);
  g.acc = std::min(g.acc + dt, 8 * h);
  for (; g.acc >= h; g.acc -= h) {
    float fastest = 0;
    for (size_t i = 0; i < g.p.size(); i++) {
      vec3 v = (g.p[i] - g.prev[i]) * .992f;
      float l = length(v); if (l > 14 * h) v *= 14 * h / l;   // никаких разлётов
      fastest = std::max(fastest, l / h);
      g.prev[i] = g.p[i]; g.p[i] += v + vec3(0, -grav * h * h, 0);
    }
    for (int it = 0; it < 6; it++) for (const Ragdoll::Link& c : g.links) {
      vec3 d = g.p[c.b] - g.p[c.a]; float l = length(d); if (l < 1e-5f) continue;
      float want = clampf(l, c.lo, c.hi); if (want == l) continue;
      vec3 fix = d * ((l - want) / l * .5f * c.k);
      g.p[c.a] += fix; g.p[c.b] -= fix;
    }
    for (size_t i = 0; i < g.p.size(); i++) {
      vec3& q = g.p[i];
      float ground = p.height(q.x, q.z) + g.r[i] * .85f;
      if (p.water && !p.lava) ground = std::max(ground, p.waterLevel - .12f);   // туша держится на воде
      if (q.y < ground) {
        q.y = ground;
        g.prev[i].x = lerpf(g.prev[i].x, q.x, .22f); g.prev[i].z = lerpf(g.prev[i].z, q.z, .22f);   // трение о землю
        if (g.prev[i].y < q.y) g.prev[i].y = lerpf(g.prev[i].y, q.y, .7f);
      }
    }
    for (int i : {1, 2}) { vec3 q = g.p[(size_t)i], was = q; p.collide(q, g.r[(size_t)i]); vec3 d = q - was; if (d.x != 0 || d.z != 0) { g.p[(size_t)i].x += d.x; g.p[(size_t)i].z += d.z; } }
    g.still = fastest < .12f ? g.still + h : 0;
    if (g.still > 1.2f) { g.asleep = true; g.prev = g.p; break; }
  }
  return true;
}

static mat4 frame(vec3 axis, vec3 hint) {
  vec3 y = normalize(axis), x = hint - y * dot(hint, y);
  if (dot(x, x) < 1e-8f) x = cross(y, std::fabs(y.y) < .9f ? vec3(0, 1, 0) : vec3(1, 0, 0));
  x = normalize(x); vec3 z = cross(x, y);
  mat4 m; m(0, 0) = x.x; m(1, 0) = x.y; m(2, 0) = x.z; m(0, 1) = y.x; m(1, 1) = y.y; m(2, 1) = y.z; m(0, 2) = z.x; m(1, 2) = z.y; m(2, 2) = z.z; return m;
}

void ragdollBones(const BeastKind& k, const Ragdoll& g, float s, vec3 origin, mat4* out) {
  vec3 side = g.p[(size_t)g.sideB] - g.p[(size_t)g.sideA], fwd = g.p[2] - g.p[0];
  for (size_t j = 0; j < k.bones.size(); j++) {
    vec3 a0 = k.bones[j].a, d0 = k.bones[j].b - a0;
    auto [ia, ib] = g.ends[j];
    vec3 a = g.p[ia], d = g.p[ib] - a;
    bool across = std::fabs(normalize(d0).x) > .8f;   // кость вдоль боковой оси (крыло, нога паука): опорой служит «вперёд»
    mat4 rest = frame(d0, across ? vec3(0, 0, 1) : vec3(1, 0, 0)), now = frame(d, across ? fwd : side);
    mat4 R; for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) R(r, c) = now(r, 0) * rest(c, 0) + now(r, 1) * rest(c, 1) + now(r, 2) * rest(c, 2);
    out[j] = translate(a - origin) * R * scale(vec3(s)) * translate(a0 * -1.f);
  }
}
