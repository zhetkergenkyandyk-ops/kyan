#include "renderer.h"
#include "../core/util.h"
#include <cstring>
#include <cmath>

namespace rnd {
static const VkFormat F_ALB = VK_FORMAT_R8G8B8A8_SRGB, F_NRM = VK_FORMAT_R16G16B16A16_SFLOAT, F_VEL = VK_FORMAT_R16G16_SFLOAT, F_EM = VK_FORMAT_R16G16B16A16_SFLOAT,
  F_D = VK_FORMAT_D32_SFLOAT, F_HDR = VK_FORMAT_R16G16B16A16_SFLOAT, F_R8 = VK_FORMAT_R8_UNORM, F_OUT = VK_FORMAT_R8G8B8A8_UNORM;
static const VkImageUsageFlags U_RT = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

struct FrameUBO {
  mat4 view, proj, viewProj, invViewProj, prevViewProj, viewProjNJ, invView;
  mat4 shadow[4];
  vec4 splits, camPos, sunDir, sunCol, res, jitter, fog, fogCol, amb, skyTop, skyHor, groundBot, groundHor, shadowP, atmo, ssao, ssr, misc, clear;
};
static_assert(sizeof(FrameUBO) <= gpu::UBO_SLOT, "UBO");
struct PCMesh {
  uint32_t tAlb, tNrm, tORM, tEm; vec4 albedo; vec4 emission; float rough, metal, alphaCut, ao; vec4 uv; int flags, cascade, p0, p1; float rim, rimTint, cc, ccR;
};
static_assert(sizeof(PCMesh) <= 128, "PC");
struct Inst { mat4 M, P; vec4 tint, extra; };
struct GLight { vec4 posRange, color, dirCos, params; };

struct View {
  int w = 0, h = 0; uint32_t outTex = 0;
  gpu::Image alb, nrm, vel, em, depth, hdr, ao[2], ssr, taa[2], out, lumLog, lum[2], bloom[6]; int nBloom = 0;
  int cur = 0; bool reset = true; mat4 prevVP; bool hasPrev = false; uint32_t frame = 0;
};

static VkPipeline pMesh, pMeshDS, pShadow, pLight, pLutT, pLutM, pLutS, pSkyCube, pPrefilter, pSSAO, pBlur, pSSR, pTAA, pLumLog, pLumAd, pBDown, pBUp, pPost, pGrid;
static gpu::Image lutT, lutM, lutS, skyCube, envCube, shadowMap;
static std::vector<VkImageView> envFaceViews;   // [mip*6 + face]
static const int CUBE = 128; static int cubeMips = 1, envMips = 6;
static int shadowRes = 2048;
static uint64_t s_skyHash = 0, s_lutHash = 0; static bool s_inited = false;
static Stats s_stats;
Stats lastStats() { return s_stats; }

static uint64_t hashBytes(const void* p, size_t n, uint64_t h = 1469598103934665603ull) { const uint8_t* b = (const uint8_t*)p; for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; } return h; }

static VkPipeline fsPipe(const char* f, VkFormat out, gpu::Blend b = gpu::B_NONE) { gpu::PipeDesc x; x.vs = "fs.vert"; x.fs = f; x.colors = {out}; x.blend = b; return gpu::graphics(x); }
void init() {
  if (s_inited) return;
  gpu::PipeDesc d; std::vector<VkFormat> gb{F_ALB, F_NRM, F_VEL, F_EM};
  d = {}; d.vs = "mesh.vert"; d.fs = "mesh.frag"; d.colors = gb; d.depth = F_D; d.depthTest = d.depthWrite = true; d.cmp = VK_COMPARE_OP_GREATER; d.cull = VK_CULL_MODE_BACK_BIT; d.front = VK_FRONT_FACE_COUNTER_CLOCKWISE; d.vl = gpu::VL_MODEL; pMesh = gpu::graphics(d);
  d.cull = VK_CULL_MODE_NONE; pMeshDS = gpu::graphics(d);
  d = {}; d.vs = "mesh_sh.vert"; d.fs = "mesh_sh.frag"; d.depth = F_D; d.depthTest = d.depthWrite = true; d.cmp = VK_COMPARE_OP_LESS_OR_EQUAL; d.vl = gpu::VL_MODEL; d.depthBias = true; d.depthClamp = true; pShadow = gpu::graphics(d);
  pLight = fsPipe("light.frag", F_HDR); pLutT = fsPipe("lut_t.frag", F_HDR); pLutM = fsPipe("lut_m.frag", F_HDR); pLutS = fsPipe("lut_s.frag", F_HDR);
  pSkyCube = fsPipe("skycube.frag", F_HDR); pPrefilter = fsPipe("prefilter.frag", F_HDR); pSSAO = fsPipe("ssao.frag", F_R8); pBlur = fsPipe("blur.frag", F_R8);
  pSSR = fsPipe("ssr.frag", F_HDR); pTAA = fsPipe("taa.frag", F_HDR); pLumLog = fsPipe("lum_log.frag", VK_FORMAT_R16G16_SFLOAT); pLumAd = fsPipe("lum_ad.frag", VK_FORMAT_R32_SFLOAT);
  pBDown = fsPipe("bloom_down.frag", F_HDR); pBUp = fsPipe("bloom_up.frag", F_HDR, gpu::B_ADD); pPost = fsPipe("post.frag", F_OUT); pGrid = fsPipe("grid.frag", F_OUT, gpu::B_ALPHA);
  lutT = gpu::image(256, 64, F_HDR, U_RT); lutM = gpu::image(32, 32, F_HDR, U_RT); lutS = gpu::image(200, 120, F_HDR, U_RT);
  cubeMips = 1 + (int)std::log2((float)CUBE);
  skyCube = gpu::image(CUBE, CUBE, F_HDR, U_RT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, cubeMips, 6, true);
  envCube = gpu::image(CUBE, CUBE, F_HDR, U_RT, envMips, 6, true);
  for (int m = 0; m < envMips; m++) for (int f = 0; f < 6; f++) {
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image = envCube.img; vi.format = F_HDR; vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)m, 1, (uint32_t)f, 1}; VkImageView v; vkCreateImageView(gpu::dev, &vi, nullptr, &v); envFaceViews.push_back(v);
  }
  shadowMap = gpu::image(shadowRes, shadowRes, F_D, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, 4);
  s_inited = true;
}
void shutdown() {}

static void allocView(View* v) {
  int w = v->w, h = v->h;
  for (gpu::Image* im : {&v->alb, &v->nrm, &v->vel, &v->em, &v->depth, &v->hdr, &v->ao[0], &v->ao[1], &v->ssr, &v->taa[0], &v->taa[1], &v->out, &v->lumLog, &v->lum[0], &v->lum[1]}) gpu::destroy(*im);
  for (auto& b : v->bloom) gpu::destroy(b);
  v->alb = gpu::image(w, h, F_ALB, U_RT); v->nrm = gpu::image(w, h, F_NRM, U_RT); v->vel = gpu::image(w, h, F_VEL, U_RT); v->em = gpu::image(w, h, F_EM, U_RT);
  v->depth = gpu::image(w, h, F_D, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
  v->hdr = gpu::image(w, h, F_HDR, U_RT); v->ao[0] = gpu::image(w, h, F_R8, U_RT | VK_IMAGE_USAGE_TRANSFER_DST_BIT); v->ao[1] = gpu::image(w, h, F_R8, U_RT);
  v->ssr = gpu::image(w, h, F_HDR, U_RT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
  for (int i = 0; i < 2; i++) v->taa[i] = gpu::image(w, h, F_HDR, U_RT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
  v->out = gpu::image(w, h, F_OUT, U_RT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  v->lumLog = gpu::image(128, 128, VK_FORMAT_R16G16_SFLOAT, U_RT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 8);
  for (int i = 0; i < 2; i++) v->lum[i] = gpu::image(1, 1, VK_FORMAT_R32_SFLOAT, U_RT);
  v->nBloom = 0; int bw = w / 2, bh = h / 2;
  while (v->nBloom < 6 && bw >= 4 && bh >= 4) { v->bloom[v->nBloom++] = gpu::image(bw, bh, F_HDR, U_RT | VK_IMAGE_USAGE_TRANSFER_DST_BIT); bw /= 2; bh /= 2; }
  if (!v->outTex) v->outTex = gpu::addTex(v->out.view, gpu::S_LINEAR_CLAMP); else gpu::setTex(v->outTex, v->out.view, gpu::S_LINEAR_CLAMP);
  v->reset = true;
}
View* newView() { View* v = new View(); return v; }
void freeView(View* v) {
  if (!v) return; gpu::waitIdle();
  for (gpu::Image* im : {&v->alb, &v->nrm, &v->vel, &v->em, &v->depth, &v->hdr, &v->ao[0], &v->ao[1], &v->ssr, &v->taa[0], &v->taa[1], &v->out, &v->lumLog, &v->lum[0], &v->lum[1]}) gpu::destroy(*im);
  for (auto& b : v->bloom) gpu::destroy(b);
  if (v->outTex) gpu::freeTex(v->outTex); delete v;
}
void resize(View* v, int w, int h) {
  w = std::max(w, 8); h = std::max(h, 8); if (w == v->w && h == v->h) return;
  gpu::waitIdle(); v->w = w; v->h = h; allocView(v);
}
uint32_t viewTex(View* v) { return v ? v->outTex : 0; }
gpu::Image* viewImage(View* v) { return v ? &v->out : nullptr; }
void viewSize(View* v, int& w, int& h) { w = v ? v->w : 0; h = v ? v->h : 0; }
void resetHistory(View* v) { if (v) v->reset = true; }

mat4 projection(const Camera& cam, float aspect) {
  mat4 p;
  if (cam.ortho) {
    float hh = cam.size * .5f, hw = hh * aspect, n = cam.znear, f = cam.zfar;
    p = mat4(); p.m[0] = 1 / hw; p.m[5] = 1 / hh; p.m[10] = 1 / (f - n); p.m[14] = f / (f - n);   // обратный Z: ближняя → 1, дальняя → 0
  } else p = perspectiveRevZ(cam.fov * PI / 180.f, aspect, cam.znear);
  p.m[5] = -p.m[5];   // Vulkan: Y экрана вниз
  return p;
}

static void fsPass(VkCommandBuffer c, gpu::Image& dst, VkPipeline p, std::initializer_list<gpu::Desc> ds, const void* pc = nullptr, uint32_t pcn = 0, VkImageView view = VK_NULL_HANDLE, uint32_t w = 0, uint32_t h = 0) {
  for (auto& d : ds) if (d.binding < 20 && d.im) gpu::transition(c, *d.im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  gpu::Att a{&dst, -1, false}; a.view = view; gpu::beginPass(c, {a}, nullptr, w ? w : dst.w, h ? h : dst.h);
  gpu::bindPipe(c, p); if (ds.size()) gpu::bind(c, ds); if (pc) gpu::push(c, pc, pcn); gpu::fullscreen(c);
  gpu::endPass(c);
}
static gpu::Desc T(int b, gpu::Image& im, gpu::Samp s = gpu::S_LINEAR_CLAMP) { gpu::Desc d; d.binding = b; d.im = &im; d.s = s; return d; }
static float halton(int i, int b) { float f = 1, r = 0; while (i > 0) { f /= b; r += f * (i % b); i /= b; } return r; }
static vec3 lin(vec3 c) { auto f = [](float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); }; return {f(c.x), f(c.y), f(c.z)}; }

// каскады теней: вписать срез пирамиды камеры в сферу, привязка к текселям (без мерцания)
static void cascades(const Camera& cam, float aspect, const Sun& sun, mat4 out[4], float splits[4]) {
  float far = std::max(sun.maxDist, 1.f), n0 = cam.znear;
  float sp[5] = {n0, far * .1f, far * .2f, far * .5f, far};
  vec3 L = sun.dir; vec3 up = std::fabs(L.y) > .98f ? vec3(1, 0, 0) : vec3(0, 1, 0);
  mat4 iv = inverse(cam.view); float th = std::tan(cam.fov * PI / 360.f);
  for (int c = 0; c < 4; c++) {
    float n = sp[c], f = sp[c + 1]; splits[c] = f;
    vec3 pts[8]; int k = 0;
    for (float z : {n, f}) for (int sy = -1; sy <= 1; sy += 2) for (int sx = -1; sx <= 1; sx += 2) {
      vec3 p = cam.ortho ? vec3(sx * cam.size * .5f * aspect, sy * cam.size * .5f, -z) : vec3(sx * th * aspect * z, sy * th * z, -z);
      pts[k++] = xformPoint(iv, p);
    }
    vec3 ctr{0, 0, 0}; for (auto& p : pts) ctr += p; ctr = ctr / 8.f;
    float rad = 0; for (auto& p : pts) rad = std::max(rad, length(p - ctr)); rad = std::ceil(rad * 16.f) / 16.f;
    mat4 lv = lookAt({0, 0, 0}, -L, up);
    float tex = 2 * rad / shadowRes; vec3 o = xformPoint(lv, ctr);
    float cx = std::floor(o.x / tex) * tex, cy = std::floor(o.y / tex) * tex, dz = -o.z;
    mat4 pr = orthoZO(cx - rad, cx + rad, cy - rad, cy + rad, dz - std::max(far * 2.f, 200.f), dz + rad + 50.f);
    out[c] = pr * lv;
  }
}
static bool boxInFrustum(const Frustum& f, const AABB& b, int planes = 5) {
  for (int i = 0; i < planes; i++) { const vec4& p = f.pl[i];
    vec3 v{p.x >= 0 ? b.hi.x : b.lo.x, p.y >= 0 ? b.hi.y : b.lo.y, p.z >= 0 ? b.hi.z : b.lo.z};
    if (p.x * v.x + p.y * v.y + p.z * v.z + p.w < 0) return false; }
  return true;
}
static PCMesh pcOf(const Material& m, int cascade) {
  PCMesh p{}; p.tAlb = m.tAlb; p.tNrm = m.tNrm; p.tORM = m.tORM; p.tEm = m.tEm; p.albedo = m.albedo; p.emission = vec4(m.emission, m.tNrm ? m.normalScale : 0.f);
  p.rough = m.rough; p.metal = m.metal; p.alphaCut = m.alphaCut; p.ao = m.aoK; p.uv = m.uv; p.flags = m.flags; p.cascade = cascade; return p;
}

void render(VkCommandBuffer c, View* v, int slot, const Camera& cam, const std::vector<Draw>& draws, const std::vector<Light>& lights,
            const Sun& sunIn, const Env& env, float time, float dt, const Overlay& ov) {
  if (!v || v->w <= 0) return;
  init();
  s_stats = Stats();
  int W = v->w, H = v->h; float aspect = (float)W / H;
  gpu::bindFrameSlot(c, slot);
  Sun sun = sunIn; sun.dir = normalize(sun.dir);
  // ---- матрицы ----
  mat4 proj = projection(cam, aspect);
  vec2 jit{0, 0};
  if (!v->reset || v->frame > 0) { int i = (int)(v->frame % 8) + 1; jit = {(halton(i, 2) - .5f) * 2.f / W, (halton(i, 3) - .5f) * 2.f / H}; }
  mat4 projJ = proj; if (cam.ortho) { projJ.m[12] += jit.x; projJ.m[13] += jit.y; } else { projJ.m[8] += jit.x; projJ.m[9] += jit.y; }
  mat4 vpNJ = proj * cam.view, vp = projJ * cam.view;
  if (v->reset || !v->hasPrev) v->prevVP = vpNJ;
  FrameUBO F{};
  F.view = cam.view; F.proj = projJ; F.viewProj = vp; F.invViewProj = inverse(vp); F.prevViewProj = v->prevVP; F.viewProjNJ = vpNJ; F.invView = inverse(cam.view);
  float splits[4] = {1, 2, 3, 4}; mat4 shVP[4];
  bool sunShadows = sun.on && sun.shadows && sun.energy > 0;
  if (sunShadows) cascades(cam, aspect, sun, shVP, splits);
  for (int i = 0; i < 4; i++) F.shadow[i] = shVP[i];
  F.splits = {splits[0], splits[1], splits[2], splits[3]};
  F.camPos = vec4(cam.pos, time);
  vec3 sunC = sun.color * (sun.energy * PI);
  F.sunDir = vec4(sun.dir, sunShadows ? 1.f : 0.f); F.sunCol = vec4(sun.on ? sunC : vec3(PI, PI, PI), sun.on ? 1.f : 0.f);
  F.res = {(float)W, (float)H, 1.f / W, 1.f / H}; F.jitter = {jit.x, jit.y, (float)v->frame, cam.ortho ? 1.f : 0.f};
  F.fog = {env.fogDensity, env.fogHeightDensity, env.fogHeight, env.fogSunScatter}; F.fogCol = vec4(lin(env.fogColor), env.fog ? 1.f : 0.f);
  F.amb = vec4(lin(env.ambColor), (float)env.ambSource);
  F.skyTop = vec4(lin(env.skyTop), (float)env.bg); F.skyHor = vec4(lin(env.skyHor), env.skyEnergy);
  F.groundBot = vec4(lin(env.bg == 0 ? env.physGround : env.groundBot), env.skyCurve); F.groundHor = vec4(lin(env.groundHor), std::max(sun.angular, .2f) * PI / 360.f);
  F.shadowP = {1.f / shadowRes, sun.pcss ? 1.f : 0.f, sun.bias, std::tan(std::max(sun.angular, .05f) * PI / 360.f) * 2.f};
  F.atmo = {env.mie, env.turbidity, 6.360f + std::max(cam.pos.y, 1.f) * 1e-6f, (float)(envMips - 1)};
  F.ssao = {env.ssaoRadius, env.ssaoIntensity * .5f, env.ssaoPower, env.ssao ? 1.f : 0.f};
  F.ssr = {env.ssr ? 1.f : 0.f, (float)env.ssrSteps, env.ssrThickness, env.ssrFade};
  F.misc = {env.ambEnergy, env.reflEnergy, (float)std::min<size_t>(lights.size(), 512), (float)ov.debug};
  F.clear = vec4(lin(env.clear), ov.grid ? 1.f : 0.f);
  std::memcpy(gpu::frameSlot(slot), &F, sizeof(F));

  // ---- небо: таблицы атмосферы и кубкарта окружения (только при изменении) ----
  {
    struct { int bg; float mie, turb; vec3 sd; } lk{env.bg, env.mie, env.turbidity, sun.dir};
    uint64_t lh = hashBytes(&lk, sizeof(lk));
    if (lh != s_lutHash) {
      if (s_lutHash == 0 || true) { fsPass(c, lutT, pLutT, {}); fsPass(c, lutM, pLutM, {T(0, lutT)}); }
      vec4 vpos{0, 6.360f + 2e-6f, 0, 0}; fsPass(c, lutS, pLutS, {T(0, lutT), T(1, lutM)}, &vpos, 16);
      s_lutHash = lh; s_skyHash = 0;
    }
    struct { vec4 a[8]; float e; int bg; vec3 sc; } sk{{F.skyTop, F.skyHor, F.groundBot, F.groundHor, F.sunDir, F.sunCol, F.clear, F.atmo}, env.skyEnergy, env.bg, sunC};
    sk.a[6].w = 0;
    uint64_t sh = hashBytes(&sk, sizeof(sk)) ^ s_lutHash;
    if (sh != s_skyHash) {
      gpu::transition(c, lutS, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); gpu::transition(c, lutT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      for (int f = 0; f < 6; f++) {
        gpu::Att a{&skyCube, f, false}; gpu::beginPass(c, {a}, nullptr, CUBE, CUBE);
        gpu::bindPipe(c, pSkyCube); gpu::Desc sv = T(13, lutS, gpu::S_LINEAR_REPEAT), tt = T(14, lutT); gpu::bind(c, {sv, tt}); int face = f; gpu::push(c, &face, 4); gpu::fullscreen(c);
        gpu::endPass(c);
      }
      gpu::genMips(c, skyCube); skyCube.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
      gpu::transition(c, envCube, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
      for (int m = 0; m < envMips; m++) for (int f = 0; f < 6; f++) {
        uint32_t s = std::max(1, CUBE >> m);
        struct { int face; float rough, res, mips; } pc{f, (float)m / (envMips - 1), (float)CUBE, (float)cubeMips};
        gpu::Att a{&envCube, -1, false}; a.view = envFaceViews[m * 6 + f]; gpu::beginPass(c, {a}, nullptr, s, s);
        gpu::bindPipe(c, pPrefilter); gpu::bind(c, {T(0, skyCube)}); gpu::push(c, &pc, sizeof(pc)); gpu::fullscreen(c); gpu::endPass(c);
      }
      gpu::transition(c, envCube, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      s_skyHash = sh;
    }
  }

  // ---- экземпляры ----
  Frustum fr; fr.fromVP(vpNJ);
  std::vector<int> vis; vis.reserve(draws.size());
  for (size_t i = 0; i < draws.size(); i++) if (draws[i].count && (!draws[i].box.valid() || boxInFrustum(fr, draws[i].box, cam.ortho ? 4 : 5))) vis.push_back((int)i);
  gpu::Slice inst = gpu::scratch(std::max<size_t>(draws.size(), 1) * sizeof(Inst), 256);
  for (size_t i = 0; i < draws.size(); i++) { Inst I{draws[i].M, draws[i].prevM, draws[i].tint, vec4(0, 0, 0, 0)}; std::memcpy(inst.ptr + i * sizeof(Inst), &I, sizeof(Inst)); }
  gpu::Desc instD; instD.binding = 24; instD.buf = inst.buf; instD.off = inst.off; instD.range = std::max<size_t>(draws.size(), 1) * sizeof(Inst);
  auto drawOne = [&](const Draw& d, uint32_t idx) {
    VkDeviceSize vo = d.vOff; vkCmdBindVertexBuffers(c, 0, 1, &d.buf, &vo); vkCmdBindIndexBuffer(c, d.buf, d.iOff, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(c, d.count, 1, 0, 0, idx);
  };

  // ---- тени ----
  if (sunShadows) {
    Frustum cf[4]; for (int k = 0; k < 4; k++) cf[k].fromVP(shVP[k]);
    for (int k = 0; k < 4; k++) {
      gpu::Att da{&shadowMap, k, true}; da.cv.depthStencil = {1.f, 0};
      gpu::beginPass(c, {}, &da, shadowRes, shadowRes);
      vkCmdSetDepthBias(c, 1.25f * sun.bias, 0.f, 1.75f * sun.bias);
      gpu::bindPipe(c, pShadow); gpu::bind(c, {instD});
      for (size_t i = 0; i < draws.size(); i++) { const Draw& d = draws[i]; if (!d.castShadow || !d.count || (d.mat.flags & 2)) continue;
        if (d.box.valid() && !boxInFrustum(cf[k], d.box, 4)) continue;
        PCMesh p = pcOf(d.mat, k); gpu::push(c, &p, sizeof(p)); drawOne(d, (uint32_t)i); s_stats.shadowDraws++; }
      gpu::endPass(c);
    }
  } else { gpu::Att da{&shadowMap, -1, true}; da.cv.depthStencil = {1.f, 0}; gpu::beginPass(c, {}, &da, shadowRes, shadowRes); gpu::endPass(c); }

  // ---- GBuffer ----
  {
    VkClearValue z{}; gpu::Att a0{&v->alb, -1, true, z}, a1{&v->nrm, -1, true, z}, a2{&v->vel, -1, true, z}, a3{&v->em, -1, true, z};
    gpu::Att da{&v->depth, -1, true}; da.cv.depthStencil = {0.f, 0};
    gpu::beginPass(c, {a0, a1, a2, a3}, &da, W, H);
    VkPipeline curP = VK_NULL_HANDLE;
    for (int i : vis) { const Draw& d = draws[i]; VkPipeline p = d.mat.doubleSided ? pMeshDS : pMesh;
      if (p != curP) { gpu::bindPipe(c, p); gpu::bind(c, {instD}); curP = p; }
      PCMesh pc = pcOf(d.mat, 0); gpu::push(c, &pc, sizeof(pc)); drawOne(d, (uint32_t)i); s_stats.draws++; s_stats.tris += d.count / 3; }
    gpu::endPass(c);
  }
  gpu::Image& prevTAA = v->taa[v->cur ^ 1]; gpu::Image& curTAA = v->taa[v->cur];
  if (v->reset) { gpu::clearColor(c, prevTAA, {0, 0, 0, 1}); }
  // ---- SSAO ----
  if (env.ssao) {
    fsPass(c, v->ao[0], pSSAO, {T(5, v->nrm, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP)});
    vec2 d1{1.f / W, 0}, d2{0, 1.f / H};
    fsPass(c, v->ao[1], pBlur, {T(0, v->ao[0]), T(7, v->depth, gpu::S_NEAREST_CLAMP)}, &d1, 8);
    fsPass(c, v->ao[0], pBlur, {T(0, v->ao[1]), T(7, v->depth, gpu::S_NEAREST_CLAMP)}, &d2, 8);
  } else gpu::clearColor(c, v->ao[0], {1, 1, 1, 1});
  // ---- SSR ----
  if (env.ssr && !v->reset) fsPass(c, v->ssr, pSSR, {T(0, prevTAA), T(5, v->nrm, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP)});
  else gpu::clearColor(c, v->ssr, {0, 0, 0, 0});
  // ---- освещение ----
  {
    size_t nl = std::min<size_t>(lights.size(), 512);
    gpu::Slice ls = gpu::scratch(std::max<size_t>(nl, 1) * sizeof(GLight), 256);
    for (size_t i = 0; i < nl; i++) { const Light& L = lights[i]; GLight g;
      g.posRange = vec4(L.pos, std::max(L.range, .01f)); g.color = vec4(L.color * (L.energy * PI), 0);
      float outer = std::cos(std::min(L.angle, 89.9f) * PI / 180.f), inner = std::cos(std::min(L.angle, 89.9f) * PI / 180.f * (1.f - std::min(L.angleAtt, 1.f) * .5f));
      g.dirCos = vec4(normalize(L.dir), outer); g.params = {inner, (float)L.type, std::max(L.atten, .001f), 0}; std::memcpy(ls.ptr + i * sizeof(GLight), &g, sizeof(g)); }
    gpu::Desc ld; ld.binding = 26; ld.buf = ls.buf; ld.off = ls.off; ld.range = std::max<size_t>(nl, 1) * sizeof(GLight);
    std::initializer_list<gpu::Desc> ds{T(4, v->alb, gpu::S_NEAREST_CLAMP), T(5, v->nrm, gpu::S_NEAREST_CLAMP), T(6, v->em, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP),
      T(8, shadowMap, gpu::S_SHADOW), T(9, shadowMap, gpu::S_NEAREST_CLAMP), T(10, envCube), T(11, v->ao[0]), T(12, v->ssr), T(13, lutS, gpu::S_LINEAR_REPEAT), T(14, lutT), ld};
    fsPass(c, v->hdr, pLight, ds);
  }
  // ---- TAA ----
  { int rs = v->reset ? 1 : 0; fsPass(c, curTAA, pTAA, {T(0, v->hdr), T(1, prevTAA), T(2, v->vel, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP)}, &rs, 4); }
  // ---- автоэкспозиция ----
  gpu::Image& lumCur = v->lum[v->cur]; gpu::Image& lumPrev = v->lum[v->cur ^ 1];
  if (env.autoExposure) {
    fsPass(c, v->lumLog, pLumLog, {T(0, curTAA)}, nullptr, 0);
    gpu::genMips(c, v->lumLog); v->lumLog.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    struct { float dt; int reset; float mip; } pc{dt, v->reset ? 1 : 0, (float)(v->lumLog.mips - 1)};
    fsPass(c, lumCur, pLumAd, {T(0, v->lumLog), T(1, lumPrev)}, &pc, sizeof(pc));
  } else gpu::clearColor(c, lumCur, {0, 0, 0, 0});
  // ---- свечение ----
  if (env.glow && v->nBloom > 0) {
    for (int i = 0; i < v->nBloom; i++) {
      gpu::Image& src = i == 0 ? curTAA : v->bloom[i - 1];
      struct { vec2 tx; int first; float rad; float thr; } pc{{1.f / src.w, 1.f / src.h}, i == 0 ? 1 : 0, 1, env.glowThreshold};
      fsPass(c, v->bloom[i], pBDown, {T(0, src)}, &pc, sizeof(pc));
    }
    for (int i = v->nBloom - 1; i > 0; i--) {
      struct { vec2 tx; int first; float rad; float thr; } pc{{1.f / v->bloom[i].w, 1.f / v->bloom[i].h}, 0, 1, 0};
      fsPass(c, v->bloom[i - 1], pBUp, {T(0, v->bloom[i])}, &pc, sizeof(pc));
    }
  } else if (v->nBloom > 0) gpu::clearColor(c, v->bloom[0], {0, 0, 0, 0});
  // ---- финал ----
  {
    struct { float bloomK, exposure, white; int tonemap; float bright, contrast, satur; int autoExp; float sharpen, vignette; vec2 texel; } pc{
      env.glow ? env.glowIntensity * .25f : 0.f, env.exposure, env.white, env.tonemap, env.adjust ? env.bright : 1.f, env.adjust ? env.contrast : 1.f, env.adjust ? env.satur : 1.f,
      env.autoExposure ? 1 : 0, env.sharpen, env.vignette, {1.f / W, 1.f / H}};
    gpu::Image& bl = v->nBloom > 0 ? v->bloom[0] : v->ao[0];
    fsPass(c, v->out, pPost, {T(0, curTAA), T(1, bl), T(2, lumCur)}, &pc, sizeof(pc));
  }
  // ---- сетка редактора ----
  if (ov.grid) {
    struct { float plane; int axis; float step0, opacity; } pc{0, 0, 1, 1};
    fsPass(c, v->out, pGrid, {T(7, v->depth, gpu::S_NEAREST_CLAMP)}, &pc, sizeof(pc));
  }
  gpu::transition(c, v->out, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  v->prevVP = vpNJ; v->hasPrev = true; v->reset = false; v->frame++; v->cur ^= 1;
}
}
