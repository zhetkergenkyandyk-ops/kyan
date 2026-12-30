#include "renderer.h"
#include "swrt.h"
#include "cluster.h"
#include "../core/util.h"
#include "cloudnoise.h"
#include "../core/jobs.h"
#include "ltc_data.inc"
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <algorithm>
#include <unordered_map>

namespace rnd {
static const VkFormat F_ALB = VK_FORMAT_R8G8B8A8_SRGB, F_NRM = VK_FORMAT_R16G16B16A16_SFLOAT, F_VEL = VK_FORMAT_R16G16_SFLOAT, F_EM = VK_FORMAT_R16G16B16A16_SFLOAT,
  F_D = VK_FORMAT_D32_SFLOAT, F_HDR = VK_FORMAT_R16G16B16A16_SFLOAT, F_AO = VK_FORMAT_R16G16_SFLOAT, F_OUT = VK_FORMAT_R8G8B8A8_UNORM, F_PICK = VK_FORMAT_R32G32_UINT,
  F_SELM = VK_FORMAT_R8G8_UNORM;
static const VkImageUsageFlags U_RT = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

struct FrameUBO {
  mat4 view, proj, viewProj, invViewProj, prevViewProj, viewProjNJ, invView;
  mat4 shadow[4];
  vec4 splits, camPos, sunDir, sunCol, res, jitter, fog, fogCol, amb, skyTop, skyHor, groundBot, groundHor, shadowP, atmo, ssao, ssr, misc, clear;
  vec4 cluster, vol, fx, pshadow, volz, cloud0, cloud1, gi, wind;
  vec4 vxL[4], vx;   // объёмный GI: уровни вокселей (угол, размер вокселя) и параметры
  mat4 vsmV; vec4 vsmW[10], vsm, vsmZ, vsmD;   // виртуальные тени: поворот света, окна уровней, параметры, карта подвижных
  vec4 rt;                                     // аппаратные лучи: тени, отражения, непрямой свет и AO, дальность лучей GI
  vec4 ltc;                                    // bindless: таблицы LTC (площадной свет), первый слой глубины атласа ламп, мягкие тени ламп по размеру
  vec4 tune;                                   // x — сдвиг мипов текстур (апскейл)
  vec4 q0, q1, q2;                             // точные настройки: лучей GI/отражений/теней на пиксель и накопление; шаги лучей по экрану, порог отражений, контактные тени; выборки AO, GI и тени
};
static_assert(sizeof(FrameUBO) <= gpu::UBO_SLOT, "UBO");
// экземпляр: матрицы + материал (раньше материал шёл в push-константах, и каждый объект был отдельным вызовом)
struct Inst { mat4 M, P; vec4 tint; uint32_t tex[4]; vec4 albedo, emission, rmac, uv; int32_t flags[4]; };
static_assert(sizeof(Inst) == 240, "Inst");
struct PCMesh { mat4 vp; vec4 lightPos; };
struct GLight { vec4 posRange, color, dirCos, params, axX, axY; };   // как Light в shaders/lights.glsl

// виртуальные тени солнца: 10 уровней-окон по 32×32 страницы (128² текселей), каждый уровень вдвое крупнее; атлас 4096² — 1024 страницы
static const int VSM_P = 128, VSM_W = 32, VSM_NL = 10, VSM_AP = 32, VSM_NP = VSM_AP * VSM_AP, VSM_SP = 8, VSM_DR = 2048;   // VSM_SP² страниц — за кадр (рисуются в малую цель и копируются в атлас)
static const float VSM_T0 = 1.f / 1024.f;   // тексель уровня 0 (м): уровень 0 — 4 м вокруг камеры, уровень 9 — 2 км
struct VsmPage { int l = -1, ix = 0, iy = 0; uint64_t sig = 0; uint32_t used = 0; bool ok = false; };   // место в атласе: чья страница, подпись объектов, когда просили
struct VsmMeta { int win[VSM_NL][2]; uint64_t lsig = 0; bool valid = false; };                        // окна, с которыми пиксели просили страницы
// то, что нужно для отсечения: 32 байта на объект вместо чтения всего рисунка (меняется вместе с ним)
struct Lite { AABB box; uint32_t bits = 0, pad = 0; };
enum { L_CASTS = 1, L_BOX = 2, L_MOVED = 4, L_BONES = 8, L_THIN = 16, L_FWD = 32, L_LOD = 64 };
struct LB { float x0, y0, s0, x1, y1, s1; uint32_t i; int maxL; };   // коробка объекта в пространстве света: xy — место, s — глубина вдоль луча
struct View {
  int w = 0, h = 0, rw = 0, rh = 0; float scale = 1; uint32_t outTex = 0; int quality = 2;   // w×h — выход, rw×rh — внутреннее разрешение (масштаб рендера)
  bool fullFx = false;   // «кино»: AO, непрямой свет и отражения — в полном внутреннем разрешении, а не в половинном
  gpu::Image alb, nrm, vel, em, depth, hdr, ao[2], gi[2], ssr, taa[2], dofOut, fwdCopy, out, lumLog, lum[2], bloom[6]; int nBloom = 0;
  gpu::Image vol[2], volInt; int volCur = 0; bool volValid = false;   // объёмный туман: фроксели (2 кадра — для репроекции) и интеграл
  gpu::Image cloud; uint32_t cloudN = 0; vec3 cloudAt[64], cloudSun; vec4 cloud0;   // панорама облаков: сколько кадров копится, где был взгляд относительно облаков
  int cur = 0; bool reset = true; mat4 prevVP; bool hasPrev = false; uint32_t frame = 0;
  // отсечение невидимых: иерархическая глубина кадра → буфер процессора (читается через FRAMES кадров, когда GPU уже закончил)
  gpu::Image hiz[2]; int hizCur = 0; bool hizPrevOK = false; int hizPW = 0, hizPH = 0; mat4 hizPrevVP; gpu::Buffer hizBuf[gpu::FRAMES];   // hiz: этот кадр и прошлый (проверка кластеров)
  struct HizMeta { mat4 vp; int w = 0, h = 0, rw = 0, rh = 0; bool valid = false; } hizMeta[gpu::FRAMES];
  std::vector<float> hizCPU; HizMeta hizUse;
  // объёмный GI: уровни вокселей вокруг камеры стопкой по Z (альбедо, нормаль, свечение → излучение с мипами) и тень солнца на весь объём
  gpu::Image vxAlb, vxNrm, vxEm, vxRad, vxSh; vec3 vxOrg[4]; float vxVs0 = 0; uint64_t vxSig[4] = {}, vxShSig = 0; uint32_t vxDone[4] = {}, vxSeen = 0; int vxRR = 0; bool vxValid = false;
  // виртуальные тени: атлас страниц, запросы пикселей (GPU → процессор через FRAMES кадров), места атласа и таблица уровень → место
  gpu::Image vsmAtlas, vsmStage, vsmDyn; gpu::Buffer vsmReq, vsmHost[gpu::FRAMES]; VsmMeta vsmMeta[gpu::FRAMES];
  std::vector<VsmPage> vsmPh; std::vector<int> vsmSlot; uint64_t vsmG = 0; float vsmZN = 0, vsmZF = 0, vsmBias = 0; uint32_t vsmTick = 0;
  // кластерная геометрия: команды рисования (два прохода) и счётчики видимых (читаются через FRAMES кадров)
  gpu::Buffer cluCmd[gpu::FRAMES], cluStat[gpu::FRAMES]; bool cluStatOK[gpu::FRAMES] = {};
  // выбор мышью (вьюпорт редактора): номер рисунка + глубина в каждом пикселе; запрошенная область → буфер процессора (читается через FRAMES кадров)
  bool pick = false; gpu::Image pickImg; gpu::Buffer pickBuf[gpu::FRAMES]; PickResult pickRes;
  gpu::Image selMask, selDepth;   // обводка: маска выделенных/наведённых и её глубина (рисуются без остальных объектов)
  // аппаратные лучи: TLAS вида (каждый кадр), истории половинного разрешения (AO с глубиной, непрямой свет, отражения)
  gpu::AS tlas; uint32_t tlasCap = 0; gpu::Image rtAO[2], rtGI[2], rtRefl[2], rtAux[2], reflTmp[2]; int rtCur = 0; uint32_t rtSeen = 0; bool rtValid = false;
  gpu::Buffer instBuf; std::vector<uint64_t> instId, dHash; std::vector<Lite> lite; std::vector<uint32_t> cnt; std::vector<LB> lbAll; mat4 lbView;   // экземпляры объектов на видеокарте, номера их содержимого и подписи для кэша теней
  gpu::Buffer rtTab; std::vector<uint64_t> rtIds; uint64_t rtSig = 0; size_t rtN = 0;   // таблица экземпляров для лучей; из каких рисунков собрана сцена
  gpu::Buffer rcStat[gpu::FRAMES]; bool rcStatOK[gpu::FRAMES] = {}; float rcShare = 1;   // сколько ячеек просят обновления — какую долю обновлять за кадр
  gpu::Buffer rcBuf; bool rcFresh = false; uint64_t rcSig = 0; size_t rcScene = 0; int rcHold = 0;   // мировой кэш света; подписи огней и сцены лучей: по ним видно, что старый свет пора забыть
  struct PickMeta { int x = 0, y = 0, w = 0, h = 0, rw = 0, rh = 0; mat4 invVP; uint32_t tag = 0; bool valid = false; } pickMeta[gpu::FRAMES];
  bool pickWant = false; float pu0 = 0, pv0 = 0, pu1 = 0, pv1 = 0; uint32_t pickTag = 0;
  Stats stats;   // статистика последнего кадра этого вида (счётчик полигонов)
};

static VkPipeline pMesh, pMeshDS, pShadow, pShadowDS, pShadowA, pLight, pLutT, pLutM, pLutS, pSkyCube, pPrefilter, pSSAO, pAODepth, pBlur, pSSR, pTAA, pLumLog, pLumAd, pBDown, pBUp, pPost, pGrid, pVolInject, pVolInt, pClouds, pSSGI, pBlurGI, pDOF, pFwd, pFwdDS, pCopyD, pHiZ, pVoxel, pVxClear, pVxInject, pVxMip, pVxGI, pVsmMark, pCluCull;
static VkPipeline pPartSim = VK_NULL_HANDLE, pPartBB = VK_NULL_HANDLE, pPartMesh = VK_NULL_HANDLE, pPartMeshPick = VK_NULL_HANDLE;   // частицы на видеокарте
static VkPipeline pLightRT = VK_NULL_HANDLE, pRtGI = VK_NULL_HANDLE, pRtRefl = VK_NULL_HANDLE, pRtSkin = VK_NULL_HANDLE;   // аппаратные лучи (если устройство умеет)
static VkPipeline pLightSW = VK_NULL_HANDLE, pRtGISW = VK_NULL_HANDLE, pRtReflSW = VK_NULL_HANDLE;   // программные лучи (BVH в шейдерах)
static VkPipeline pRC = VK_NULL_HANDLE, pRCSW = VK_NULL_HANDLE, pAtrous = VK_NULL_HANDLE, pAtrousRefl = VK_NULL_HANDLE;   // мировой кэш света; шумоподавление
static VkPipeline cLightRT = VK_NULL_HANDLE, cRtGI = VK_NULL_HANDLE, cRtRefl = VK_NULL_HANDLE;       // выбранные на этот кадр
static VkPipeline pMeshPick = VK_NULL_HANDLE, pMeshDSPick = VK_NULL_HANDLE, pFwdPick = VK_NULL_HANDLE, pFwdDSPick = VK_NULL_HANDLE, pOutline = VK_NULL_HANDLE, pSelMask = VK_NULL_HANDLE; static bool s_pickPipes = false;   // только для вьюпорта редактора (создаются при первом выборе)
static gpu::Image lutT, lutM, lutS, skyCube, envCube, shadowMap, pointShadow, volDummy, cloudNoise, vsmDummy;
static gpu::Image ltcTex[2]; static uint32_t s_ltc[2] = {0, 0}, s_psRaw = 0; static bool s_psRawOK = false;   // площадной свет (LTC); слои атласа ламп в bindless (PCSS)
static int PSRES = 512, PSLOTS = 0;   // атлас теней ламп: мест по 6 граней — растёт, когда ламп с тенями больше (lampSlots)
// место атласа → лампа и подписи граней
struct PSlot { uint64_t id = 0; bool used = false; uint64_t sig[6] = {}; mat4 vp[6]; };
static std::vector<PSlot> s_ps;
static void lampSlots(int n, int res) {   // атлас не меньше чем на n ламп
  res = std::min(std::max(res, 128), 2048); int k = 4; while (k < n) k *= 2; k = std::min(std::max(k, res == PSRES ? PSLOTS : 4), 64);
  if (k == PSLOTS && res == PSRES) return;
  if (PSLOTS) { if (s_psRawOK) for (int l = 0; l < PSLOTS * 6; l++) gpu::freeTex(s_psRaw + (uint32_t)l); gpu::destroy(pointShadow); }
  PSRES = res; PSLOTS = k; s_ps.assign(k, PSlot());
  pointShadow = gpu::image(PSRES, PSRES, F_D, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, PSLOTS * 6);
  s_psRaw = gpu::addTexRun(pointShadow.layerViews, gpu::S_NEAREST_CLAMP); s_psRawOK = s_psRaw != 0;
}
static std::vector<VkImageView> envFaceViews;   // [mip*6 + face]
static const int CUBE = 128; static int cubeMips = 1, envMips = 6;
static int shadowRes = 2048;
static uint64_t s_skyHash = 0, s_lutHash = 0; static bool s_inited = false;
static Stats s_stats; static bool s_occlusion = true, s_cluGPU = true;
void setOcclusion(bool on) { s_occlusion = on; }
void setClusterGPU(bool on) { s_cluGPU = on; }
Stats lastStats() { return s_stats; }
Stats viewStats(View* v) { return v ? v->stats : Stats(); }

static uint64_t hashBytes(const void* p, size_t n, uint64_t h = 1469598103934665603ull) { const uint8_t* b = (const uint8_t*)p; for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ull; } return h; }

static VkPipeline fsPipe(const char* f, VkFormat out, gpu::Blend b = gpu::B_NONE) { gpu::PipeDesc x; x.vs = "fs.vert"; x.fs = f; x.colors = {out}; x.blend = b; return gpu::graphics(x); }
void init() {
  if (s_inited) return;
  gpu::PipeDesc d; std::vector<VkFormat> gb{F_ALB, F_NRM, F_VEL, F_EM};
  d = {}; d.vs = "mesh.vert"; d.fs = "mesh.frag"; d.colors = gb; d.depth = F_D; d.depthTest = d.depthWrite = true; d.cmp = VK_COMPARE_OP_GREATER; d.cull = VK_CULL_MODE_BACK_BIT; d.front = VK_FRONT_FACE_COUNTER_CLOCKWISE; d.vl = gpu::VL_MODEL; pMesh = gpu::graphics(d);
  d.cull = VK_CULL_MODE_NONE; pMeshDS = gpu::graphics(d);
  // тени: замкнутые сетки — с отсечением задних граней (проекция света не переворачивает Y, поэтому лицевые — по часовой),
  // остальные — без отсечения; фрагментный шейдер нужен только для отсечения по альфе
  d = {}; d.vs = "mesh_sh.vert"; d.depth = F_D; d.depthTest = d.depthWrite = true; d.cmp = VK_COMPARE_OP_LESS_OR_EQUAL; d.vl = gpu::VL_MODEL; d.depthBias = true; d.depthClamp = true;
  d.cull = VK_CULL_MODE_BACK_BIT; d.front = VK_FRONT_FACE_CLOCKWISE; pShadow = gpu::graphics(d);
  d.cull = VK_CULL_MODE_NONE; pShadowDS = gpu::graphics(d);
  d.fs = "mesh_sh.frag"; pShadowA = gpu::graphics(d);
  pLight = fsPipe("light.frag", F_HDR); pLutT = fsPipe("lut_t.frag", F_HDR); pLutM = fsPipe("lut_m.frag", F_HDR); pLutS = fsPipe("lut_s.frag", F_HDR);
  pSkyCube = fsPipe("skycube.frag", F_HDR); pPrefilter = fsPipe("prefilter.frag", F_HDR); pSSAO = fsPipe("ssao.frag", F_AO); pAODepth = fsPipe("ao_depth.frag", F_AO); pBlur = fsPipe("blur.frag", F_AO);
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
  lampSlots(1, 512);
  // таблицы LTC для площадного света (64×64, половинная точность)
  for (int i = 0; i < 2; i++) { ltcTex[i] = gpu::image(64, 64, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    gpu::uploadImage(ltcTex[i], i ? (const void*)kLTC2 : (const void*)kLTC1, sizeof(kLTC1), false); s_ltc[i] = gpu::addTex(ltcTex[i].view, gpu::S_LINEAR_CLAMP); }
  pVolInject = gpu::compute("vol_inject.comp"); pVolInt = gpu::compute("vol_int.comp");
  volDummy = gpu::image3D(4, 4, 4, F_HDR, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
  { gpu::PipeDesc f; f.vs = "mesh.vert"; f.fs = "mesh_fwd.frag"; f.colors = {F_HDR}; f.depth = F_D; f.depthTest = true; f.depthWrite = false; f.cmp = VK_COMPARE_OP_GREATER;
    f.cull = VK_CULL_MODE_BACK_BIT; f.front = VK_FRONT_FACE_COUNTER_CLOCKWISE; f.vl = gpu::VL_MODEL; f.blend = gpu::B_PREMUL; pFwd = gpu::graphics(f); f.cull = VK_CULL_MODE_NONE; pFwdDS = gpu::graphics(f); }
  pCopyD = fsPipe("copy_depth.frag", F_HDR); pHiZ = fsPipe("hiz.frag", VK_FORMAT_R32_SFLOAT);
  pClouds = gpu::compute("clouds.comp"); pBlurGI = fsPipe("blur_gi.frag", F_HDR); pDOF = fsPipe("dof.frag", F_HDR);
  { gpu::PipeDesc g; g.vs = "fs.vert"; g.fs = "ssgi.frag"; g.colors = {F_AO, F_HDR}; pSSGI = gpu::graphics(g); }
  // объёмный GI: вокселизация — без целей рендера, запись из фрагментного шейдера (если устройство умеет)
  if (gpu::fragStores) { gpu::PipeDesc x; x.vs = "mesh_vx.vert"; x.fs = "mesh_vx.frag"; x.vl = gpu::VL_MODEL; x.cull = VK_CULL_MODE_NONE; pVoxel = gpu::graphics(x); }
  pVxClear = gpu::compute("vx_clear.comp"); pVxInject = gpu::compute("vx_inject.comp"); pVxMip = gpu::compute("vx_mip.comp"); pVxGI = fsPipe("vxgi.frag", F_HDR);
  pVsmMark = gpu::compute("vsm_mark.comp");
  pCluCull = gpu::multiDraw ? gpu::compute("clu_cull.comp") : VK_NULL_HANDLE;
  vsmDummy = gpu::image(4, 4, F_D, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
  // частицы на видеокарте: шаг, спрайты (без буфера глубины: мягкость считается по глубине сцены), сетки в GBuffer
  pPartSim = gpu::compute("gpart.comp");
  { gpu::PipeDesc b; b.vs = "gpart_bb.vert"; b.fs = "gpart_bb.frag"; b.colors = {F_HDR}; b.blend = gpu::B_PREMUL; pPartBB = gpu::graphics(b); }
  { gpu::PipeDesc m; m.vs = "gpart_mesh.vert"; m.fs = "mesh.frag"; m.colors = gb; m.depth = F_D; m.depthTest = m.depthWrite = true; m.cmp = VK_COMPARE_OP_GREATER;
    m.cull = VK_CULL_MODE_BACK_BIT; m.front = VK_FRONT_FACE_COUNTER_CLOCKWISE; m.vl = gpu::VL_MODEL; pPartMesh = gpu::graphics(m); }
  { gpu::PipeDesc g; g.vs = "fs.vert"; g.fs = "atrous.frag"; g.colors = {F_AO, F_HDR}; pAtrous = gpu::graphics(g); } pAtrousRefl = fsPipe("atrous_refl.frag", F_HDR);
  // аппаратные лучи: освещение с тенями лучами, непрямой свет с AO (две цели), отражения, скелетные сетки для BLAS
  if (gpu::rtSupported) {
    pLightRT = fsPipe("light_rt.frag", F_HDR); { gpu::PipeDesc g; g.vs = "fs.vert"; g.fs = "rt_refl.frag"; g.colors = {F_HDR, F_HDR}; pRtRefl = gpu::graphics(g); } pRtSkin = gpu::compute("rt_skin.comp");
    { gpu::PipeDesc g; g.vs = "fs.vert"; g.fs = "rt_gi.frag"; g.colors = {F_HDR, F_HDR}; pRtGI = gpu::graphics(g); } pRC = gpu::compute("rc.comp");
    if (!pLightRT || !pRtGI || !pRtRefl) { pLightRT = pRtGI = pRtRefl = VK_NULL_HANDLE; logf("Лучи: конвейеры не созданы — освещение без лучей"); }
  }
  s_inited = true;
}
static Tuning s_tune = [] { Tuning t; if (getenv("QUANTA_SWRT")) t.rtSoftware = 1; return t; }();
static bool hwRT() { return gpu::rtSupported && pLightRT && s_tune.rtSoftware != 1; }
static bool swPipes() {   // программные — по первому требованию (на видеокартах с лучами обычно не нужны)
  static bool tried = false; if (tried) return pLightSW != VK_NULL_HANDLE; tried = true;
  pLightSW = fsPipe("light_swrt.frag", F_HDR); { gpu::PipeDesc g; g.vs = "fs.vert"; g.fs = "rt_refl_sw.frag"; g.colors = {F_HDR, F_HDR}; pRtReflSW = gpu::graphics(g); }
  { gpu::PipeDesc g; g.vs = "fs.vert"; g.fs = "rt_gi_sw.frag"; g.colors = {F_HDR, F_HDR}; pRtGISW = gpu::graphics(g); } pRCSW = gpu::compute("rc_sw.comp");
  if (!pLightSW || !pRtGISW || !pRtReflSW) { pLightSW = pRtGISW = pRtReflSW = VK_NULL_HANDLE; logf("Программные лучи: конвейеры не созданы"); return false; }
  logf("Программные лучи: включены (BVH в шейдерах)"); return true;
}
static bool swRT() { return !hwRT() && s_tune.rtSoftware != 2 && swPipes(); }
bool rtAvailable() { init(); return hwRT() || swRT(); }
bool rtSoftwareActive() { init(); return !hwRT() && swRT(); }
void shutdown() {}
// конвейеры выбора мышью: те же, что G-буфер и прозрачные, плюс цель с номерами рисунков; обводка — поверх итоговой картинки
static void pickPipes() {
  s_pickPipes = true;
  gpu::PipeDesc d; d.vs = "mesh.vert"; d.fs = "mesh_pick.frag"; d.colors = {F_ALB, F_NRM, F_VEL, F_EM, F_PICK}; d.depth = F_D; d.depthTest = d.depthWrite = true; d.cmp = VK_COMPARE_OP_GREATER;
  d.cull = VK_CULL_MODE_BACK_BIT; d.front = VK_FRONT_FACE_COUNTER_CLOCKWISE; d.vl = gpu::VL_MODEL; pMeshPick = gpu::graphics(d); d.cull = VK_CULL_MODE_NONE; pMeshDSPick = gpu::graphics(d);
  if (gpu::indepBlend) {   // прозрачные: цвет смешивается, номер — нет
    gpu::PipeDesc f; f.vs = "mesh.vert"; f.fs = "mesh_fwd_pick.frag"; f.colors = {F_HDR, F_PICK}; f.depth = F_D; f.depthTest = true; f.depthWrite = false; f.cmp = VK_COMPARE_OP_GREATER;
    f.cull = VK_CULL_MODE_BACK_BIT; f.front = VK_FRONT_FACE_COUNTER_CLOCKWISE; f.vl = gpu::VL_MODEL; f.blend = gpu::B_PREMUL; pFwdPick = gpu::graphics(f); f.cull = VK_CULL_MODE_NONE; pFwdDSPick = gpu::graphics(f); }
  { gpu::PipeDesc m; m.vs = "gpart_mesh.vert"; m.fs = "mesh_pick.frag"; m.colors = {F_ALB, F_NRM, F_VEL, F_EM, F_PICK}; m.depth = F_D; m.depthTest = m.depthWrite = true; m.cmp = VK_COMPARE_OP_GREATER;
    m.cull = VK_CULL_MODE_BACK_BIT; m.front = VK_FRONT_FACE_COUNTER_CLOCKWISE; m.vl = gpu::VL_MODEL; pPartMeshPick = gpu::graphics(m); }   // частицы-сетки: номер — их испускателя
  pOutline = fsPipe("outline.frag", F_OUT, gpu::B_ALPHA);
  // маска для обводки: только выделенные и наведённые, ближайшая глубина; флаги объединяются (MAX), обе стороны граней
  { gpu::PipeDesc s; s.vs = "mesh_sel.vert"; s.fs = "mesh_sel.frag"; s.colors = {F_SELM}; s.depth = F_D; s.depthTest = s.depthWrite = true; s.cmp = VK_COMPARE_OP_GREATER;
    s.cull = VK_CULL_MODE_NONE; s.vl = gpu::VL_MODEL; s.blend = gpu::B_MAX; pSelMask = gpu::graphics(s); }
  if (!pMeshPick || !pMeshDSPick) { pMeshPick = pMeshDSPick = VK_NULL_HANDLE; logf("Выбор мышью: буфер номеров недоступен — выбор лучом на процессоре"); }
}
void setPicking(View* v, bool on) {
  if (!v || v->pick == on) return; v->pick = on;
  if (!on) { gpu::destroy(v->pickImg); gpu::destroy(v->selMask); gpu::destroy(v->selDepth); for (auto& b : v->pickBuf) gpu::destroy(b); for (auto& m : v->pickMeta) m.valid = false; v->pickRes = PickResult(); }
}
void pickRequest(View* v, float u0, float v0, float u1, float v1, uint32_t tag) {
  if (!v || !v->pick) return;
  v->pickWant = true; v->pu0 = std::min(u0, u1); v->pv0 = std::min(v0, v1); v->pu1 = std::max(u0, u1); v->pv1 = std::max(v0, v1); v->pickTag = tag;
}
const PickResult& pickResult(View* v) { static PickResult none; return v ? v->pickRes : none; }
bool PickResult::covers(float u, float v) const {
  if (!valid || rw <= 0 || rh <= 0) return false;
  int px = (int)std::floor(u * rw), py = (int)std::floor(v * rh); return px >= x && py >= y && px < x + w && py < y + h;
}
bool PickResult::at(float u, float v, uint32_t& draw, float& depth) const {
  if (!valid || rw <= 0 || rh <= 0) return false;
  int px = (int)std::floor(u * rw), py = (int)std::floor(v * rh);
  if (px < x || py < y || px >= x + w || py >= y + h) return false;
  size_t k = ((size_t)(py - y) * w + (px - x)) * 2; if (k + 1 >= this->px.size()) return false;
  uint32_t id = this->px[k]; if (!id) return false;
  draw = id - 1; std::memcpy(&depth, &this->px[k + 1], 4); return true;
}
bool PickResult::worldAt(float u, float v, vec3& p) const {
  uint32_t d; float z; if (!at(u, v, d, z) || z <= 0) return false;
  float nx = (std::floor(u * rw) + .5f) / rw * 2.f - 1.f, ny = (std::floor(v * rh) + .5f) / rh * 2.f - 1.f;
  vec4 q = invVP * vec4(nx, ny, z, 1.f); if (std::fabs(q.w) < 1e-12f) return false;
  p = vec3(q.x, q.y, q.z) / q.w; return true;
}

// цели до TAA — во внутреннем разрешении (масштаб рендера). Пересоздаются без ожидания видеокарты (старые удаляются отложенно,
// когда записанные команды их уже не читают) и без сброса истории: TAA копит картинку в разрешении выхода, поэтому
// динамическое разрешение меняет масштаб на лету без мерцания. Фроксели, HiZ и цель копии прозрачных пересоздаются сами по размеру.
float maxScale(View* v) {
  if (!v || v->w <= 0 || v->h <= 0) return 2.f;
  double px = (double)v->w * v->h, cap = std::max(3840.0 * 2160.0, px);   // внутренняя картинка — не больше 4K по числу пикселей (или выхода, если он больше)
  return clampf((float)std::sqrt(cap / px), 1.f, 2.f);
}
static void allocInternal(View* v) {
  float s = std::min(v->scale, maxScale(v));   // суперсэмплинг ограничен: 200% в 1080p, около 150% в 1440p, в 4K — родное
  v->rw = std::max(8, (int)std::lround(v->w * s)); v->rh = std::max(8, (int)std::lround(v->h * s));
  int w = v->rw, h = v->rh;
  for (gpu::Image* im : {&v->alb, &v->nrm, &v->vel, &v->em, &v->depth, &v->hdr, &v->ao[0], &v->ao[1], &v->gi[0], &v->gi[1], &v->ssr}) gpu::destroy(*im);
  for (int i = 0; i < 2; i++) { gpu::destroy(v->rtAO[i]); gpu::destroy(v->rtGI[i]); gpu::destroy(v->rtRefl[i]); gpu::destroy(v->rtAux[i]); gpu::destroy(v->reflTmp[i]); } v->rtValid = false;   // истории лучей — заново по размеру
  v->volValid = false; v->hizPrevOK = false; for (auto& m : v->hizMeta) m.valid = false; v->hizUse.valid = false;
  v->alb = gpu::image(w, h, F_ALB, U_RT); v->nrm = gpu::image(w, h, F_NRM, U_RT); v->vel = gpu::image(w, h, F_VEL, U_RT); v->em = gpu::image(w, h, F_EM, U_RT);
  v->depth = gpu::image(w, h, F_D, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
  int hw = v->fullFx ? w : std::max(w / 2, 1), hh = v->fullFx ? h : std::max(h / 2, 1);   // AO — в половинном разрешении (в 4 раза меньше работы), в «кино» — в полном
  v->hdr = gpu::image(w, h, F_HDR, U_RT); v->ao[0] = gpu::image(hw, hh, F_AO, U_RT | VK_IMAGE_USAGE_TRANSFER_DST_BIT); v->ao[1] = gpu::image(hw, hh, F_AO, U_RT);
  v->ssr = gpu::image(hw, hh, F_HDR, U_RT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
  for (int i = 0; i < 2; i++) v->gi[i] = gpu::image(hw, hh, F_HDR, U_RT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);   // непрямой свет и отражения — в том же разрешении, что AO
}
static void allocView(View* v) {
  int ow = v->w, oh = v->h;
  for (gpu::Image* im : {&v->taa[0], &v->taa[1], &v->dofOut, &v->fwdCopy, &v->out, &v->lumLog, &v->lum[0], &v->lum[1]}) gpu::destroy(*im);
  for (auto& b : v->bloom) gpu::destroy(b);
  for (gpu::Image* im : {&v->vol[0], &v->vol[1], &v->volInt, &v->hiz[0], &v->hiz[1]}) gpu::destroy(*im);
  allocInternal(v);
  // история TAA и всё после неё — в разрешении выхода (TAA восстанавливает его из уменьшенной картинки)
  for (int i = 0; i < 2; i++) v->taa[i] = gpu::image(ow, oh, F_HDR, U_RT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
  v->out = gpu::image(ow, oh, F_OUT, U_RT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
  v->lumLog = gpu::image(128, 128, VK_FORMAT_R16G16_SFLOAT, U_RT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 8);
  for (int i = 0; i < 2; i++) v->lum[i] = gpu::image(1, 1, VK_FORMAT_R32_SFLOAT, U_RT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);   // очищается, когда автоэкспозиция выключена
  v->nBloom = 0; int bw = ow / 2, bh = oh / 2;
  while (v->nBloom < 6 && bw >= 4 && bh >= 4) { v->bloom[v->nBloom++] = gpu::image(bw, bh, F_HDR, U_RT | VK_IMAGE_USAGE_TRANSFER_DST_BIT); bw /= 2; bh /= 2; }
  if (!v->outTex) v->outTex = gpu::addTex(v->out.view, gpu::S_LINEAR_CLAMP); else gpu::setTex(v->outTex, v->out.view, gpu::S_LINEAR_CLAMP);
  v->reset = true;
}
View* newView() { View* v = new View(); return v; }
void freeView(View* v) {
  if (!v) return; gpu::waitIdle();
  for (gpu::Image* im : {&v->alb, &v->nrm, &v->vel, &v->em, &v->depth, &v->hdr, &v->ao[0], &v->ao[1], &v->gi[0], &v->gi[1], &v->ssr, &v->taa[0], &v->taa[1], &v->dofOut, &v->fwdCopy, &v->out, &v->lumLog, &v->lum[0], &v->lum[1]}) gpu::destroy(*im);
  for (auto& b : v->bloom) gpu::destroy(b);
  for (gpu::Image* im : {&v->vol[0], &v->vol[1], &v->volInt, &v->hiz[0], &v->hiz[1]}) gpu::destroy(*im);
  gpu::destroy(v->cloud);
  for (auto& b : v->hizBuf) gpu::destroy(b);
  for (auto& b : v->cluCmd) gpu::destroy(b); for (auto& b : v->cluStat) gpu::destroy(b);
  for (gpu::Image* im : {&v->vxAlb, &v->vxNrm, &v->vxEm, &v->vxRad, &v->vxSh, &v->vsmAtlas, &v->vsmStage, &v->vsmDyn}) gpu::destroy(*im);
  gpu::destroy(v->vsmReq); for (auto& b : v->vsmHost) gpu::destroy(b);
  gpu::destroy(v->pickImg); gpu::destroy(v->selMask); gpu::destroy(v->selDepth); for (auto& b : v->pickBuf) gpu::destroy(b);
  for (int i = 0; i < 2; i++) { gpu::destroy(v->rtAO[i]); gpu::destroy(v->rtGI[i]); gpu::destroy(v->rtRefl[i]); gpu::destroy(v->rtAux[i]); gpu::destroy(v->reflTmp[i]); } gpu::destroy(v->tlas); gpu::destroy(v->rcBuf); gpu::destroy(v->instBuf); gpu::destroy(v->rtTab); for (auto& b : v->rcStat) gpu::destroy(b);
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
void rewind(View* v) { if (!v) return; v->reset = true; v->frame = 0; v->hasPrev = v->hizPrevOK = v->rtValid = v->volValid = v->vxValid = false; v->rtSeen = v->vxSeen = v->cloudN = 0; }
void setScale(View* v, float s) {
  if (!v) return; s = clampf(s, .25f, 2.f); if (std::fabs(s - v->scale) < 1e-3f) return;
  float was = std::min(v->scale, maxScale(v)); v->scale = s;
  if (v->w > 0 && std::fabs(std::min(s, maxScale(v)) - was) > 1e-3f) allocInternal(v);   // история TAA сохраняется: смена масштаба на лету не мерцает
}
float viewScale(View* v) { return !v ? 1.f : v->w > 0 ? (float)v->rw / v->w : v->scale; }   // действующий масштаб (с учётом верхней границы)
// автомасштаб: время кадра видеокарты держится в бюджете целевого FPS (с запасом 8%), масштаб меняется шагами по 5%.
// Время примерно пропорционально числу пикселей (масштаб²): цель — масштаб·√(бюджет/время). Вверх — только если целый шаг
// укладывается в бюджет (иначе масштаб качался бы туда-обратно); после смены первые кадры пропускаются — замеры отстают на FRAMES кадров.
// Начинает со 100% (или с hi, если он меньше): с 200% слабая видеокарта показала бы первые кадры рывками
float autoScale(AutoScale& a, float lo, float hi, int targetFps) {
  lo = std::min(lo, hi); if (a.scale <= 0) a.scale = std::min(hi, 1.f);
  a.scale = clampf(a.scale, lo, hi);
  float g = gpu::gpuMs(); a.tick++;
  if (a.tick > 4 && g > 0) a.gpu = a.gpu > 0 ? a.gpu * .8f + g * .2f : g;
  if (a.tick < 20 || a.gpu <= 0) return a.scale;
  float budget = 1000.f / std::max(targetFps, 20) * .92f, k = budget / a.gpu;
  float tgt = a.scale * std::sqrt(clampf(k, .3f, 2.f)), ns = a.scale;
  if (k < .97f) ns = std::min(std::floor(tgt * 20.f + 1e-3f) / 20.f, a.scale - .05f);
  else if (k > 1.04f) ns = std::max(std::floor(tgt * 20.f + 1e-3f) / 20.f, a.scale);
  ns = clampf(ns, lo, hi);
  if (std::fabs(ns - a.scale) > 1e-3f) { a.scale = ns; a.gpu = 0; a.tick = 0; } else a.tick = 5;
  return a.scale;
}
static float clampT(float x, float lo, float hi) { return std::isfinite(x) ? std::min(std::max(x, lo), hi) : lo; }
void setTuning(const Tuning& t) {   // пределы отдельных чисел проверяет реестр настроек (game/settings.cpp), здесь — только связи между ними
  Tuning& u = s_tune; u = t; if (getenv("QUANTA_SWRT")) u.rtSoftware = 1;   // проверка: всегда программные
  if (u.shadowRes > 0) u.shadowRes = std::min(std::max(u.shadowRes, 512), 16384); if (u.geomErrorPx > 0) u.geomErrorPx = std::max(u.geomErrorPx, .1f); if (u.rtHistory > 0) u.rtHistory = std::max(u.rtHistory, 1.f);
  u.lod2Px = std::min(u.lod2Px, u.lod1Px); u.lod2Dist = std::max(u.lod2Dist, u.lod1Dist);
  u.cascadeSplit[0] = clampT(u.cascadeSplit[0], .005f, .97f); u.cascadeSplit[1] = clampT(u.cascadeSplit[1], u.cascadeSplit[0] + .005f, .98f); u.cascadeSplit[2] = clampT(u.cascadeSplit[2], u.cascadeSplit[1] + .005f, .99f);
  int vr = 32; while (vr < u.vxRes && vr < 128) vr *= 2; u.vxRes = vr; gpu::setAnisotropy(u.anisotropy); gpu::setNearest(u.texNearest);
}
const Tuning& tuning() { return s_tune; }
void setQuality(View* v, int q) { if (v) v->quality = std::min(std::max(q, 0), 5); }   // 4 — ультра с лучами (без лучей — как ультра), 5 — «кино»
int viewQuality(View* v) { return v ? v->quality : 2; }
// разрешение карты теней: «ультра» — 4096; старая карта удаляется не сразу (её могут читать уже записанные команды)
static std::vector<std::pair<gpu::Image, uint32_t>> s_grave; static uint32_t s_renderCalls = 0, s_lastUltra = 0;
static void setShadowRes(int res) {
  if (res == shadowRes) return;
  s_grave.push_back({shadowMap, s_renderCalls}); shadowRes = res;
  shadowMap = gpu::image(shadowRes, shadowRes, F_D, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, 4);
}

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
static void fsPassV(VkCommandBuffer c, gpu::Image& dst, VkPipeline p, const std::vector<gpu::Desc>& ds, const void* pc = nullptr, uint32_t pcn = 0) {   // то же, список собран по ходу
  for (auto& d : ds) if (d.binding < 20 && d.im) gpu::transition(c, *d.im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  gpu::Att a{&dst, -1, false}; gpu::beginPass(c, {a}, nullptr, dst.w, dst.h);
  gpu::bindPipe(c, p); if (!ds.empty()) gpu::bind(c, ds.data(), ds.size()); if (pc) gpu::push(c, pc, pcn); gpu::fullscreen(c);
  gpu::endPass(c);
}
static float halton(int i, int b) { float f = 1, r = 0; while (i > 0) { f /= b; r += f * (i % b); i /= b; } return r; }
static vec3 lin(vec3 c) { auto f = [](float x) { return x <= .04045f ? x / 12.92f : std::pow((x + .055f) / 1.055f, 2.4f); }; return {f(c.x), f(c.y), f(c.z)}; }

// каскады теней: вписать срез пирамиды камеры в сферу, привязка к текселям (без мерцания)
static void cascades(const Camera& cam, float aspect, const Sun& sun, mat4 out[4], float splits[4]) {
  float far = std::max(sun.maxDist, 1.f), n0 = cam.znear;
  const float* cs = s_tune.cascadeSplit; float sp[5] = {n0, std::max(far * cs[0], n0 * 1.01f), far * cs[1], far * cs[2], far};   // границы — из точных настроек (0,1 / 0,2 / 0,5)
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
    // центр привязан к крупной сетке (1/8 радиуса), а радиус расширен на полшага: срез камеры всегда внутри,
    // а матрица каскада не меняется, пока камера не сдвинется на целую клетку — кэш теней работает и при движении
    float step = rad / 8.f; rad += step * .5f;
    mat4 lv = lookAt({0, 0, 0}, -L, up);
    float tex = 2 * rad / shadowRes; vec3 o = xformPoint(lv, ctr);
    step = std::max(std::floor(step / tex), 1.f) * tex;
    float cx = std::floor(o.x / step + .5f) * step, cy = std::floor(o.y / step + .5f) * step, dz = std::floor(-o.z / step + .5f) * step;
    mat4 pr = orthoZO(cx - rad, cx + rad, cy - rad, cy + rad, dz - std::max(far * 2.f, 200.f), dz + rad + 50.f + step);
    out[c] = pr * lv;
  }
}
static bool boxInFrustum(const Frustum& f, const AABB& b, int planes = 5) {
  for (int i = 0; i < planes; i++) { const vec4& p = f.pl[i];
    vec3 v{p.x >= 0 ? b.hi.x : b.lo.x, p.y >= 0 ? b.hi.y : b.lo.y, p.z >= 0 ? b.hi.z : b.lo.z};
    if (p.x * v.x + p.y * v.y + p.z * v.z + p.w < 0) return false; }
  return true;
}
// ---- пакеты отрисовки: одинаковые сетки одним вызовом (инстансинг), порядок экземпляров — через remap ----
struct Item { int pipe; VkBuffer buf; VkDeviceSize vOff, iOff; uint32_t count; uint32_t draw; float dist; };
static bool itemLess(const Item& a, const Item& b) {
  if (a.pipe != b.pipe) return a.pipe < b.pipe; if (a.buf != b.buf) return a.buf < b.buf; if (a.iOff != b.iOff) return a.iOff < b.iOff;
  if (a.vOff != b.vOff) return a.vOff < b.vOff; if (a.count != b.count) return a.count < b.count; if (a.dist != b.dist) return a.dist < b.dist; return a.draw < b.draw;
}
static bool sameMesh(const Item& a, const Item& b) { return a.pipe == b.pipe && a.buf == b.buf && a.iOff == b.iOff && a.vOff == b.vOff && a.count == b.count; }
// экземпляры внутри пакета и сами пакеты идут от ближнего к дальнему: ранний тест глубины отбрасывает закрытое до шейдера
struct Run { uint32_t a, b; int pipe; float d; };
static gpu::Desc s_boneD;   // кости скелетов этого кадра (привязка 29)
static int drawItems(VkCommandBuffer c, std::vector<Item>& items, const VkPipeline* pipes, const gpu::Desc& instD, const PCMesh& pc, const gpu::Desc* extra = nullptr, int nExtra = 0) {
  if (items.empty()) return 0;
  std::sort(items.begin(), items.end(), itemLess);
  static std::vector<Run> runs; runs.clear();
  for (size_t i = 0; i < items.size();) { size_t j = i + 1; while (j < items.size() && sameMesh(items[i], items[j])) j++; runs.push_back({(uint32_t)i, (uint32_t)j, items[i].pipe, items[i].dist}); i = j; }
  std::sort(runs.begin(), runs.end(), [](const Run& x, const Run& y) { return x.pipe != y.pipe ? x.pipe < y.pipe : x.d < y.d; });
  gpu::Slice rs = gpu::scratch(items.size() * 4, 256); uint32_t* r = (uint32_t*)rs.ptr; uint32_t k = 0;
  for (auto& R : runs) for (uint32_t i = R.a; i < R.b; i++) r[k++] = items[i].draw;
  gpu::Desc rd; rd.binding = 25; rd.buf = rs.buf; rd.off = rs.off; rd.range = items.size() * 4;
  int curPipe = -1, calls = 0; VkBuffer vb = VK_NULL_HANDLE, ib = VK_NULL_HANDLE; VkDeviceSize vo = ~0ull, io = ~0ull; uint32_t first = 0;
  for (auto& R : runs) {
    const Item& it = items[R.a];
    if (it.pipe != curPipe) {
      gpu::bindPipe(c, pipes[it.pipe]); gpu::Desc ds[8] = {instD, rd, s_boneD}; int n = 3; for (int k = 0; k < nExtra && n < 8; k++) ds[n++] = extra[k];
      gpu::bind(c, ds, n); gpu::push(c, &pc, sizeof(pc)); curPipe = it.pipe; }
    if (it.buf != vb || it.vOff != vo) { vkCmdBindVertexBuffers(c, 0, 1, &it.buf, &it.vOff); vb = it.buf; vo = it.vOff; }
    if (it.buf != ib || it.iOff != io) { vkCmdBindIndexBuffer(c, it.buf, it.iOff, VK_INDEX_TYPE_UINT32); ib = it.buf; io = it.iOff; }
    vkCmdDrawIndexed(c, it.count, R.b - R.a, 0, 0, first); first += R.b - R.a; calls++;
  }
  return calls;
}
static float boxDist(const AABB& b, vec3 p) {   // расстояние от точки до коробки (0 — внутри)
  if (!b.valid()) return 0; vec3 q{std::max(std::max(b.lo.x - p.x, p.x - b.hi.x), 0.f), std::max(std::max(b.lo.y - p.y, p.y - b.hi.y), 0.f), std::max(std::max(b.lo.z - p.z, p.z - b.hi.z), 0.f)};
  return length(q);
}
static inline uint64_t mix64(uint64_t h, uint64_t v) { v *= 0x9e3779b97f4a7c15ull; v ^= v >> 29; h ^= v; h *= 0xbf58476d1ce4e5b9ull; return h ^ (h >> 31); }
static uint64_t hashWords(const void* p, size_t n, uint64_t h) { const uint8_t* b = (const uint8_t*)p; for (size_t i = 0; i + 8 <= n; i += 8) { uint64_t w; std::memcpy(&w, b + i, 8); h = mix64(h, w); } return h; }
float lightReach(const Light& L) { return L.type == 2 ? L.range + .5f * std::sqrt(L.width * L.width + L.height * L.height) : L.range; }
static mat4 perspZO(float fovy, float n, float f) {   // обычный Z (0 — ближняя), для теней ламп
  float t = 1.f / std::tan(fovy * .5f); mat4 r = mat4::zero(); r.m[0] = t; r.m[5] = t; r.m[10] = f / (n - f); r.m[11] = -1; r.m[14] = n * f / (n - f); return r;
}
static uint32_t* s_cnt = nullptr;   // число индексов каждого объекта после прореживания (трава вдали)
static const MeshRef& meshAt(size_t i, const Draw& d, int l, MeshRef& tmp) { if (l <= 0 || l > d.nLod) { tmp = {d.buf, d.vOff, d.iOff, s_cnt[i]}; return tmp; } return d.lod[l - 1]; }
// кластерная сетка: самый грубый срез, ошибка которого в мире не больше tol (тени, воксели — по размеру их текселя)
static int lodTol(const Draw& d, float tol) { return d.clu ? std::min(clu::cutFor(*d.clu, clu::maxScale(d.M), tol), d.nLod) : 0; }

// отсечение невидимых по глубине прошлых кадров (матрица — та, с которой та глубина нарисована: для неподвижных объектов точно)
static const int HIZ_B = 16;
static bool hizOccluded(const View* v, const AABB& b) {
  const auto& M = v->hizUse; if (!b.valid()) return false;
  float zmax = 0, x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (int k = 0; k < 8; k++) {
    vec4 q = M.vp * vec4(k & 1 ? b.hi.x : b.lo.x, k & 2 ? b.hi.y : b.lo.y, k & 4 ? b.hi.z : b.lo.z, 1.f);
    if (q.w <= 1e-3f) return false;   // коробка касается камеры
    float ix = q.x / q.w, iy = q.y / q.w, iz = q.z / q.w; zmax = std::max(zmax, iz);
    x0 = std::min(x0, ix); x1 = std::max(x1, ix); y0 = std::min(y0, iy); y1 = std::max(y1, iy);
  }
  float sx = M.rw / (float)HIZ_B, sy = M.rh / (float)HIZ_B;
  int tx0 = std::max(0, (int)std::floor((x0 * .5f + .5f) * sx) - 1), tx1 = std::min(M.w - 1, (int)std::floor((x1 * .5f + .5f) * sx) + 1);
  int ty0 = std::max(0, (int)std::floor((y0 * .5f + .5f) * sy) - 1), ty1 = std::min(M.h - 1, (int)std::floor((y1 * .5f + .5f) * sy) + 1);
  if (tx0 > tx1 || ty0 > ty1) return false;
  if ((tx1 - tx0 + 1) * (ty1 - ty0 + 1) > 320) return false;   // крупное на экране — почти всегда видно, не тратим время
  const float* d = v->hizCPU.data();
  for (int y = ty0; y <= ty1; y++) for (int x = tx0; x <= tx1; x++) if (d[y * M.w + x] <= zmax * 1.0005f) return false;
  return true;
}
// кэш каскадов: каскад перерисовывается, только если изменились его матрица или отбрасывающие тень объекты в нём;
// дальние каскады при движении камеры обновляются через кадр (2 — в чётные, 3 — в нечётные)
static mat4 s_casVP[4]; static uint64_t s_casSig[4] = {}; static int s_casRes = 0; static const View* s_casView = nullptr; static uint32_t s_casTick = 0; static vec3 s_casSun{0, 0, 0}; static float s_casDist = -1;

// ---- частицы на видеокарте: буферы испускателей живут между кадрами; шаг — раз на шаг часов испускателя (сколько бы видов его ни рисовали) ----
struct EmGPU { mat4 M, PM; vec4 t, sp, shp, dirE, vel, grav, col0, col1, look, look2, coll; int32_t u[4], u2[4]; vec4 mot; };   // gpart.glsl, привязка 27
struct GEm {
  gpu::Buffer parts, alive, args, rb[gpu::FRAMES]; bool rbOK[gpu::FRAMES] = {};   // ячейки (32 байта), список живых, команды indirect, счётчик → процессор
  uint32_t amount = 0, step = 0, gen = 0; bool fresh = true; uint64_t simFrame = ~0ull, used = 0; float dt = 0; int count = -1;
};
struct EmDraw { const Emitter* e; GEm* g; gpu::Desc pd; bool visible; float dist; };
static std::unordered_map<uint64_t, GEm> s_gem;
static const uint32_t PART_MAX = 4u << 20;   // ячеек на испускатель (4 млн — 128 МБ)
int particleCount(uint64_t key) { auto it = s_gem.find(key); return it == s_gem.end() ? -1 : it->second.count; }
static gpu::Desc bufD(int b, const gpu::Buffer& B, VkDeviceSize range = VK_WHOLE_SIZE) { gpu::Desc d; d.binding = b; d.buf = B.buf; d.off = 0; d.range = range; return d; }
static void freeGEm(GEm& g) { gpu::destroy(g.parts); gpu::destroy(g.alive); gpu::destroy(g.args); for (auto& b : g.rb) gpu::destroy(b); }
static void simParticles(VkCommandBuffer c, const std::vector<Emitter>& ems, std::vector<EmDraw>& out) {
  uint64_t fno = meshes::frameNo(); int fi = gpu::frame();
  static uint64_t lastGC = 0;
  if (fno > lastGC + 120) { lastGC = fno; for (auto it = s_gem.begin(); it != s_gem.end();) if (it->second.used + 600 < fno) { freeGEm(it->second); it = s_gem.erase(it); } else ++it; }
  static std::vector<size_t> todo, ext; todo.clear(); ext.clear();
  for (const Emitter& e : ems) {
    uint32_t n = std::min(e.amount, PART_MAX); if (!n) continue;
    GEm& g = s_gem[e.key];
    if (g.amount != n || !g.parts.buf) {
      freeGEm(g); g = GEm();
      g.parts = gpu::buffer((VkDeviceSize)n * 32, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, n > (1u << 17));
      g.alive = gpu::buffer((VkDeviceSize)n * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, n > (1u << 20));
      g.args = gpu::buffer(64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT, false);
      for (auto& b : g.rb) b = gpu::buffer(16, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
      if (!g.parts.buf || !g.alive.buf || !g.args.buf) { freeGEm(g); g = GEm(); logf("Частицы: нет памяти видеокарты на %u частиц", n); continue; }
      g.amount = n; g.gen = e.gen;
    }
    if (g.rbOK[fi] && g.rb[fi].map) g.count = (int)*(const uint32_t*)g.rb[fi].map;   // записано FRAMES кадров назад — видеокарта уже закончила
    if (g.gen != e.gen) { g.gen = e.gen; g.fresh = true; }
    g.used = fno;
    if (e.ext) {   // посчитаны на процессоре: копия в ячейки, живые — первые extCount по порядку
      if (g.fresh || g.step != e.step) { g.step = e.step; g.simFrame = fno; g.dt = e.dt; ext.push_back(out.size()); }
    } else if (g.fresh || g.step != e.step) { g.step = e.step; g.simFrame = fno; g.dt = e.dt; todo.push_back(out.size()); }
    EmGPU P{}; P.M = e.M; P.PM = e.prevM;
    float L = std::max(e.lifetime, .01f);
    P.t = {e.t0, e.t1, g.simFrame == fno ? e.dt : 0.f, L};
    P.sp = {clampf(e.lifeRand, 0, 1), clampf(e.explosiveness, 0, 1), clampf(e.spread, 0, PI), (float)e.shape};
    P.shp = {e.shape == 2 ? e.box.x : e.radius, e.box.y, e.box.z, e.oneShot ? 1.f : 0.f};
    P.dirE = vec4(e.dir, e.emitting ? 1.f : 0.f);
    P.vel = {e.vmin, std::max(e.vmin, e.vmax), std::max(e.damping, 0.f), std::max(e.turbulence, 0.f)};
    P.grav = vec4(e.gravity, std::max(e.turbScale, 1e-3f));
    P.col0 = e.col0; P.col1 = e.col1;
    P.look = {std::max(e.scale0, 0.f), std::max(e.scale1, 0.f), std::max(e.emission, 0.f), (float)e.mode};
    P.look2 = {std::max(e.softness, .001f), std::max(e.stretch, 0.f), e.spin, clampf(e.sizeRand, 0, 1)};
    P.coll = {e.floorY, clampf(e.bounce, 0, 1), std::max(e.friction, 0.f), e.collide ? 1.f : 0.f};
    P.u[0] = (int32_t)n; P.u[1] = (int32_t)e.seed; P.u[2] = e.cycle; P.u[3] = std::max(e.draw, 0);
    P.u2[0] = (int32_t)e.tex; P.u2[1] = e.lit ? 1 : 0;
    P.mot = {g.simFrame == fno ? g.dt : 0.f, std::fmod(e.time, 3600.f), 0, 0};
    gpu::Slice sl = gpu::scratch(sizeof(EmGPU), 256); std::memcpy(sl.ptr, &P, sizeof(P));
    gpu::Desc pd; pd.binding = 27; pd.buf = sl.buf; pd.off = sl.off; pd.range = sizeof(EmGPU);
    out.push_back({&e, &g, pd, true, 0});
  }
  if (!ext.empty()) {
    gpu::memoryBarrier(c);
    for (size_t k : ext) {
      GEm& g = *out[k].g; const Emitter& e = *out[k].e; uint32_t n = std::min(e.extCount, g.amount);
      if (g.fresh) { vkCmdFillBuffer(c, g.parts.buf, 0, VK_WHOLE_SIZE, 0); g.fresh = false; }
      if (n) {
        gpu::Slice ps = gpu::scratch((VkDeviceSize)n * 32, 16); std::memcpy(ps.ptr, e.ext, (size_t)n * 32);
        gpu::Slice as = gpu::scratch((VkDeviceSize)n * 4, 16); uint32_t* ai = (uint32_t*)as.ptr; for (uint32_t i = 0; i < n; i++) ai[i] = i;
        VkBufferCopy r1{ps.off, 0, (VkDeviceSize)n * 32}; vkCmdCopyBuffer(c, ps.buf, g.parts.buf, 1, &r1);
        VkBufferCopy r2{as.off, 0, (VkDeviceSize)n * 4}; vkCmdCopyBuffer(c, as.buf, g.alive.buf, 1, &r2);
      }
      if (n < g.amount && g.count != (int)n) vkCmdFillBuffer(c, g.parts.buf, (VkDeviceSize)n * 32, (VkDeviceSize)(g.amount - n) * 32, 0);   // ушедшие частицы — пустые ячейки
      uint32_t args[16] = {6, n, 0, 0, e.mesh.count, n, 0, 0, 0, 0, 0, 0, n, 0, 0, 0};
      vkCmdUpdateBuffer(c, g.args.buf, 0, sizeof(args), args); g.count = (int)n;
    }
    gpu::memoryBarrier(c);
  }
  if (todo.empty() || !pPartSim) return;
  gpu::memoryBarrier(c);   // прошлые чтения (рисование прошлых кадров) — до перезаписи
  for (size_t k : todo) {
    GEm& g = *out[k].g; const Emitter& e = *out[k].e;
    if (g.fresh) { vkCmdFillBuffer(c, g.parts.buf, 0, VK_WHOLE_SIZE, 0); g.fresh = false; }
    uint32_t init[16] = {6, e.mode == 1 ? g.amount : 0u, 0, 0, e.mesh.count, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};   // спрайты: 6 вершин; сетки: индексы сетки; экземпляры — после шага (дым — все ячейки по порядку)
    vkCmdUpdateBuffer(c, g.args.buf, 0, sizeof(init), init);
  }
  gpu::memoryBarrier(c);
  gpu::bindPipe(c, pPartSim, true);
  for (size_t k : todo) {
    GEm& g = *out[k].g;
    gpu::Desc ds[4] = {out[k].pd, bufD(30, g.parts), bufD(31, g.alive), bufD(26, g.args)}; gpu::bind(c, ds, 4, true);
    vkCmdDispatch(c, (g.amount + 255) / 256, 1, 1);
  }
  gpu::memoryBarrier(c);
  for (size_t k : todo) { GEm& g = *out[k].g; VkBufferCopy r{48, 0, 4}; vkCmdCopyBuffer(c, g.args.buf, g.rb[fi].buf, 1, &r); g.rbOK[fi] = true; }
  gpu::memoryBarrier(c);
}

// ---------------- аппаратные лучи (RT) ----------------
// BLAS — по сетке (буфер, смещения, число индексов), строится по требованию: новых — не больше RT_BUDGET треугольников за кадр
// (остальные — в следующих кадрах); не нужная 900 кадров — удаляется. Кластерные сетки — срез иерархии до 400 тыс. треугольников.
// Скелетные: положения вершин каждый кадр (вычислительный шейдер) и BLAS заново в той же структуре.
// TLAS — каждый кадр из рисунков вида: customIndex — запись RtInst (адреса вершин и индексов, материал),
// маска 1 — отбрасывает тень, 2 — видна в отражениях и непрямом свете; у материалов с отсечением по альфе — проверка альфы в шейдере.
struct RtInst { uint32_t vtx[2], idx[2], tex, nv; float alphaCut; uint32_t ntri; vec4 albedo, uv, emission; };   // nv/ntri — для проверки номеров в шейдере
static_assert(sizeof(RtInst) == 80, "RtInst");
struct RtBlas { gpu::AS as; uint64_t used = 0; VkBuffer buf = VK_NULL_HANDLE; };
struct RtSkin { gpu::AS as; gpu::Buffer pos; uint64_t used = 0; uint32_t nv = 0, tris = 0; VkBuffer buf = VK_NULL_HANDLE; };
static std::unordered_map<uint64_t, RtBlas> s_blas; static std::unordered_map<uint64_t, RtSkin> s_skin;
static std::unordered_map<VkBuffer, VkDeviceAddress> s_bufAddr;
static const uint32_t RT_BUDGET = 1500000;
static VkDeviceAddress bufAddr(VkBuffer b) {
  auto it = s_bufAddr.find(b); if (it != s_bufAddr.end()) return it->second;
  VkBufferDeviceAddressInfo ai{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO}; ai.buffer = b; VkDeviceAddress a = vkGetBufferDeviceAddress(gpu::dev, &ai);
  s_bufAddr[b] = a; return a;
}
void rtForget(VkBuffer b) {   // буфер сетки удаляется: его BLAS и адрес больше не годятся (номер буфера может достаться другой сетке)
  if (!b) return; s_bufAddr.erase(b); swrt::forget(b);
  for (auto it = s_blas.begin(); it != s_blas.end();) if (it->second.buf == b) { gpu::destroy(it->second.as); it = s_blas.erase(it); } else ++it;
  for (auto it = s_skin.begin(); it != s_skin.end();) if (it->second.buf == b) { gpu::destroy(it->second.as); gpu::destroy(it->second.pos); it = s_skin.erase(it); } else ++it;
}
static uint64_t blasKey(VkBuffer b, VkDeviceSize vo, VkDeviceSize io, uint32_t n) { return mix64(mix64(mix64((uint64_t)(uintptr_t)b, vo + 1), io + 7), n); }
// TLAS вида и таблица экземпляров (привязка 31); false — лучам не из чего строить сцену (тогда кадр — без лучей)
static bool rtBuildSW(VkCommandBuffer c, const std::vector<Draw>& draws, gpu::Desc& tabD, gpu::Desc& topD, gpu::Desc& botD);
static bool rtBuild(VkCommandBuffer c, View* v, const std::vector<Draw>& draws, const std::vector<uint32_t>& boneAt, gpu::Desc& tabD, const std::vector<uint64_t>* ids) {
  uint64_t now = meshes::frameNo(); size_t nd = draws.size(); uint32_t budget = RT_BUDGET; bool whole = true;
  auto table = [&] { tabD = gpu::Desc(); tabD.binding = 31; tabD.buf = v->rtTab.buf; tabD.off = v->rtTab.off; tabD.range = (VkDeviceSize)v->rtN * sizeof(RtInst); s_stats.rtInstances = (int)v->rtN; s_stats.rtBlas = (int)s_blas.size(); return true; };
  if (ids && nd && ids->size() == nd && v->rtN && v->tlas.as && v->rtIds == *ids) { for (auto& b : s_blas) b.second.used = now; return table(); }   // ничего не сдвинулось — структуры прошлого кадра
  struct Geo { uint32_t draw; gpu::AS* as; RtSkin* skin; VkDeviceAddress va, ia; uint32_t nv, cnt; };
  static std::vector<Geo> geo; geo.clear();
  for (size_t i = 0; i < nd; i++) {
    const Draw& d = draws[i]; const Material& m = d.mat;
    if (!d.count || !d.buf || d.thinUnit || (m.flags & 16) || d.iOff <= d.vOff) continue;   // трава, частицы, стекло и вода — без лучей
    VkDeviceSize iOff = d.iOff; uint32_t cnt = d.count;
    if (d.clu && cnt / 3 > 400000) { for (int k = 0; k < d.nLod; k++) { iOff = d.lod[k].iOff; cnt = d.lod[k].count; if (cnt / 3 <= 400000) break; } }
    if (cnt < 3) continue;
    uint32_t nv = (uint32_t)((d.iOff - d.vOff) / sizeof(Vertex)); if (!nv) continue;   // вершины лежат перед индексами
    VkDeviceAddress base = bufAddr(d.buf); if (!base) continue;
    Geo g{(uint32_t)i, nullptr, nullptr, base + d.vOff, base + iOff, nv, cnt};
    if (d.bones && d.nBones > 0 && pRtSkin) {
      RtSkin& s = s_skin[mix64(blasKey(d.buf, d.vOff, iOff, cnt), (uint64_t)(uintptr_t)d.bones)]; s.used = now; s.buf = d.buf;
      if (!s.pos.buf || s.nv != nv || s.tris != cnt / 3) { gpu::destroy(s.pos); gpu::destroy(s.as); s.nv = nv; s.tris = cnt / 3;
        s.pos = gpu::buffer((VkDeviceSize)nv * 12, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR, false); }
      g.skin = &s;
    } else {
      uint64_t k = blasKey(d.buf, d.vOff, iOff, cnt); auto it = s_blas.find(k);
      if (it == s_blas.end()) {
        if (cnt / 3 > budget && budget < RT_BUDGET) { whole = false; continue; }   // бюджет кадра исчерпан — сетка появится в лучах в следующих кадрах
        budget -= std::min(budget, cnt / 3);
        RtBlas b; b.as = gpu::buildBLAS(c, g.va, nv, sizeof(Vertex), g.ia, cnt / 3, true); b.buf = d.buf; if (!b.as.as) continue;
        it = s_blas.emplace(k, b).first;
      }
      it->second.used = now; g.as = &it->second.as;
    }
    geo.push_back(g);
  }
  // скелетные: вершины по костям → буферы положений, затем BLAS (быстрая сборка в ту же структуру)
  bool anySkin = false;
  for (auto& g : geo) if (g.skin) {
    if (!anySkin) { gpu::bindPipe(c, pRtSkin, true); gpu::bind(c, &s_boneD, 1, true); anySkin = true; }
    struct { uint32_t src[2], dst[2], n, boneOff, nBones, p1; } pc{{(uint32_t)g.va, (uint32_t)(g.va >> 32)}, {(uint32_t)g.skin->pos.addr, (uint32_t)(g.skin->pos.addr >> 32)}, g.nv, boneAt[g.draw], (uint32_t)draws[g.draw].nBones, 0};
    gpu::push(c, &pc, sizeof(pc)); vkCmdDispatch(c, (g.nv + 63) / 64, 1, 1);
  }
  if (anySkin) {
    gpu::memoryBarrier(c);
    for (auto& g : geo) if (g.skin) { RtSkin& s = *g.skin;
      s.as = gpu::buildBLAS(c, s.pos.addr, s.nv, 12, g.ia, s.tris, true, s.as.as ? &s.as : nullptr, true); g.as = &s.as; }
  }
  // экземпляры и таблица
  static std::vector<VkAccelerationStructureInstanceKHR> ins; ins.clear(); static std::vector<RtInst> tab; tab.clear();
  for (auto& g : geo) {
    if (!g.as || !g.as->as) continue;
    const Draw& d = draws[g.draw]; const Material& m = d.mat;
    VkAccelerationStructureInstanceKHR x{};
    for (int r = 0; r < 3; r++) for (int k = 0; k < 4; k++) x.transform.matrix[r][k] = d.M.m[k * 4 + r];
    x.instanceCustomIndex = (uint32_t)tab.size(); x.mask = (d.castShadow && !(m.flags & 2) ? 1u : 0u) | 2u; x.instanceShaderBindingTableRecordOffset = 0;
    x.flags = VK_GEOMETRY_INSTANCE_TRIANGLE_FACING_CULL_DISABLE_BIT_KHR | ((m.flags & 1) ? VK_GEOMETRY_INSTANCE_FORCE_NO_OPAQUE_BIT_KHR : VK_GEOMETRY_INSTANCE_FORCE_OPAQUE_BIT_KHR);
    x.accelerationStructureReference = g.as->addr; ins.push_back(x);
    RtInst t{}; t.vtx[0] = (uint32_t)g.va; t.vtx[1] = (uint32_t)(g.va >> 32); t.idx[0] = (uint32_t)g.ia; t.idx[1] = (uint32_t)(g.ia >> 32);
    t.tex = m.tAlb; t.nv = g.nv; t.alphaCut = (m.flags & 1) ? m.alphaCut : -1.f; t.ntri = g.cnt / 3;
    t.albedo = vec4(m.albedo.x * d.tint.x, m.albedo.y * d.tint.y, m.albedo.z * d.tint.z, m.albedo.w * d.tint.w); t.uv = m.uv; t.emission = vec4(m.emission, (float)m.tEm);
    if (m.kind == 2) { t.tex = 0; t.alphaCut = -2.f; t.albedo = vec4(1, 1, 1, 1); t.emission = vec4(0, 0, 0, 0); }   // ландшафт: цвет для лучей — в вершинах (средний по слоям), поля материала заняты слоями
    tab.push_back(t);
  }
  // уборка: давно не нужные BLAS и скелетные копии
  static uint64_t lastGC = 0;
  if (now > lastGC + 120) { lastGC = now;
    for (auto it = s_blas.begin(); it != s_blas.end();) if (it->second.used + 900 < now) { gpu::destroy(it->second.as); it = s_blas.erase(it); } else ++it;
    for (auto it = s_skin.begin(); it != s_skin.end();) if (it->second.used + 120 < now) { gpu::destroy(it->second.as); gpu::destroy(it->second.pos); it = s_skin.erase(it); } else ++it; }
  if (ins.empty()) return false;
  if (whole && ids && ids->size() == nd) v->rtIds = *ids; else v->rtIds.clear();
  uint64_t sig = hashWords(ins.data(), ins.size() * sizeof(ins[0]), hashWords(tab.data(), tab.size() * sizeof(RtInst), anySkin ? now : 1)); if (sig == v->rtSig && v->rtN == ins.size() && v->tlas.as && !anySkin) return table();
  v->rtSig = sig; v->rtN = ins.size();
  gpu::Slice is = gpu::scratch(ins.size() * sizeof(VkAccelerationStructureInstanceKHR), 256); std::memcpy(is.ptr, ins.data(), ins.size() * sizeof(VkAccelerationStructureInstanceKHR));
  gpu::memoryBarrier(c);   // прошлые чтения TLAS (прошлый вид или кадр) закончены, BLAS собраны
  gpu::buildTLAS(c, v->tlas, is.addr, (uint32_t)ins.size(), v->tlasCap);
  const VkDeviceSize tn = tab.size() * sizeof(RtInst); if (!v->rtTab.buf || v->rtTab.size < tn) { gpu::destroy(v->rtTab); v->rtTab = gpu::buffer(tn + tn / 2, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false); }
  gpu::Slice ts = gpu::scratch(tn, 256); std::memcpy(ts.ptr, tab.data(), tn); VkBufferCopy cp{ts.off, v->rtTab.off, tn}; vkCmdCopyBuffer(c, ts.buf, v->rtTab.buf, 1, &cp); gpu::memoryBarrier(c);
  return table();
}

// программные лучи: те же экземпляры и таблица RtInst, но BVH на процессоре (сетки читаются с видеокарты один раз); скелетные — пока без лучей
static bool rtBuildSW(VkCommandBuffer c, const std::vector<Draw>& draws, gpu::Desc& tabD, gpu::Desc& topD, gpu::Desc& botD) {
  swrt::tick(meshes::frameNo()); uint32_t budget = RT_BUDGET;
  static std::vector<swrt::Inst> ins; ins.clear(); static std::vector<RtInst> tab; tab.clear();
  for (const Draw& d : draws) {
    const Material& m = d.mat;
    if (!d.count || !d.buf || d.thinUnit || (m.flags & 16) || d.iOff <= d.vOff || d.bones) continue;
    VkDeviceSize iOff = d.iOff; uint32_t cnt = d.count;
    if (d.clu && cnt / 3 > 200000) { for (int k = 0; k < d.nLod; k++) { iOff = d.lod[k].iOff; cnt = d.lod[k].count; if (cnt / 3 <= 200000) break; } }
    if (cnt / 3 > 400000) continue;   // слишком тяжёлая для BVH на процессоре
    if (cnt < 3) continue;
    uint32_t nv = (uint32_t)((d.iOff - d.vOff) / sizeof(Vertex)); if (!nv) continue;
    VkDeviceAddress base = bufAddr(d.buf); if (!base) continue;
    uint32_t root = 0; AABB box;
    if (!swrt::blas(c, blasKey(d.buf, d.vOff, iOff, cnt), d.buf, d.vOff, nv, sizeof(Vertex), iOff, cnt, budget, root, box)) continue;
    swrt::Inst x; x.M = d.M; x.root = root; x.box = box; x.custom = (uint32_t)tab.size(); x.mask = (d.castShadow && !(m.flags & 2) ? 1u : 0u) | 2u; x.alpha = (m.flags & 1) != 0;
    ins.push_back(x);
    VkDeviceAddress va = base + d.vOff, ia = base + iOff;
    RtInst t{}; t.vtx[0] = (uint32_t)va; t.vtx[1] = (uint32_t)(va >> 32); t.idx[0] = (uint32_t)ia; t.idx[1] = (uint32_t)(ia >> 32);
    t.tex = m.tAlb; t.nv = nv; t.alphaCut = (m.flags & 1) ? m.alphaCut : -1.f; t.ntri = cnt / 3;
    t.albedo = vec4(m.albedo.x * d.tint.x, m.albedo.y * d.tint.y, m.albedo.z * d.tint.z, m.albedo.w * d.tint.w); t.uv = m.uv; t.emission = vec4(m.emission, (float)m.tEm);
    if (m.kind == 2) { t.tex = 0; t.alphaCut = -2.f; t.albedo = vec4(1, 1, 1, 1); t.emission = vec4(0, 0, 0, 0); }
    tab.push_back(t);
  }
  if (ins.empty() || !swrt::top(ins, topD, botD)) return false;
  gpu::Slice ts = gpu::scratch(tab.size() * sizeof(RtInst), 256); std::memcpy(ts.ptr, tab.data(), tab.size() * sizeof(RtInst));
  tabD = gpu::Desc(); tabD.binding = 31; tabD.buf = ts.buf; tabD.off = ts.off; tabD.range = tab.size() * sizeof(RtInst);
  s_stats.rtInstances = (int)ins.size(); s_stats.rtBlas = swrt::meshes();
  return true;
}

void render(VkCommandBuffer c, View* v, int slot, const Camera& cam, const std::vector<Draw>& draws, const std::vector<Light>& lights,
            const Sun& sunIn, const Env& envIn, float time, float dt, const Overlay& ov, const std::vector<Emitter>* emitters, const std::vector<uint64_t>* ids) {
  if (!v || v->w <= 0) return;
  init();
  s_stats = Stats();
  // ---- пресет качества: отключает дорогие эффекты сцены (низкое, среднее) или поднимает точность (ультра) ----
  Env env = envIn; Sun sunQ = sunIn; int q = v->quality; s_renderCalls++;
  // аппаратные лучи: «ультра (RT)» — всё лучами, иначе — как задано в окружении; на низком и среднем — без лучей
  int rtMode = q >= 4 ? 2 : std::min(std::max(env.rt, 0), 2); if (q <= 1) rtMode = 0;
  if (s_tune.rtMode >= 0) rtMode = s_tune.rtMode;   // точная настройка: лучи заданы явно, поверх пресета и сцены
  if (!rtAvailable()) rtMode = 0;
  // «кино» — «ультра (RT)», но AO, непрямой свет и отражения в полном разрешении и кластерная геометрия точнее (запас видеокарты — на картинку)
  const bool cine = q >= 5; const bool fullFx = s_tune.fxRes ? s_tune.fxRes == 2 : cine;
  if (fullFx != v->fullFx) { v->fullFx = fullFx; allocInternal(v); }
  q = std::min(q, 3);   // дальше «ультра (RT)» и «кино» — как ультра
  if (q <= 1) { if (env.giMethod == 0) env.ssil = false; sunQ.pcss = false; env.ssrSteps = std::min(env.ssrSteps, 32); env.dof = false; }
  if (q == 0) { env.ssil = false; env.ssao = false; env.ssr = false; env.volumetric = false; env.clouds = false; env.motionBlur = 0; env.contactShadows = false; }
  if (q == 3) { env.ssrSteps = std::max(env.ssrSteps * 2, 96); s_lastUltra = s_renderCalls; }
  // точные настройки проекта — поверх пресета
  if (s_tune.ssrSteps > 0) env.ssrSteps = s_tune.ssrSteps;
  const Tuning& T0 = s_tune; env.exposure *= std::exp2(T0.exposureEV) * (env.autoExposure ? T0.aeGrey / .18f : 1.f);
  env.ssaoRadius *= T0.ssaoRadiusScale; env.ssaoIntensity *= T0.ssaoPowerScale; env.ssrThickness *= T0.ssrThickScale; env.glowIntensity *= T0.bloomScale; env.motionBlur *= T0.motionBlurScale; env.dofAperture *= T0.dofScale;
  env.grain *= T0.grainScale; env.chromatic *= T0.chromaticScale; env.vignette *= T0.vignetteScale; env.fogDensity *= T0.fogScale; env.fogHeightDensity *= T0.fogScale; env.volDensity *= T0.volFogScale; env.windStrength *= T0.windScale;
  env.sharpen = clampf(env.sharpen + T0.sharpenAdd, 0.f, 1.f); sunQ.vsm = sunQ.vsm && T0.vsmOn;
  sunQ.maxDist *= s_tune.shadowDistScale; sunQ.bias *= s_tune.shadowBiasScale;
  if (s_tune.rtGiDist > 0) env.rtDist = s_tune.rtGiDist;
  for (size_t i = 0; i < s_grave.size();) if (s_renderCalls > s_grave[i].second + 8) { gpu::destroy(s_grave[i].first); s_grave.erase(s_grave.begin() + i); } else i++;
  if (s_tune.shadowRes > 0) setShadowRes(s_tune.shadowRes); else if (q == 3) setShadowRes(4096); else if (s_renderCalls > s_lastUltra + 240) setShadowRes(2048);
  if (s_casRes != shadowRes) { for (auto& sg : s_casSig) sg = 0; s_casRes = shadowRes; }
  int W = v->rw, H = v->rh; float aspect = (float)W / H;   // всё до TAA — во внутреннем разрешении
  gpu::bindFrameSlot(c, slot);
  if (v->pick) {   // выбор мышью: цель номеров во внутреннем разрешении; область, скопированная FRAMES кадров назад, уже готова
    if (!s_pickPipes) pickPipes();
    if (!v->pickImg.img || (int)v->pickImg.w != W || (int)v->pickImg.h != H) { gpu::destroy(v->pickImg); v->pickImg = gpu::image(W, H, F_PICK, U_RT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT); }
    int fi = gpu::frame(); auto& pm = v->pickMeta[fi];
    if (pm.valid && v->pickBuf[fi].map) {
      PickResult& r = v->pickRes; r.valid = true; r.tag = pm.tag; r.x = pm.x; r.y = pm.y; r.w = pm.w; r.h = pm.h; r.rw = pm.rw; r.rh = pm.rh; r.invVP = pm.invVP;
      const uint32_t* src = (const uint32_t*)v->pickBuf[fi].map; r.px.assign(src, src + (size_t)pm.w * pm.h * 2);
    }
    pm.valid = false;
  }
  // кости скелетов: одна копия на скелет (части модели делят его), текущие и прошлого кадра подряд
  static std::unordered_map<const mat4*, std::pair<uint32_t, uint32_t>> boneOff; boneOff.clear(); uint32_t nBonesAll = 0;   // скелет → (смещение, число костей)
  for (size_t i = 0; i < draws.size(); i++) if (draws[i].bones && draws[i].nBones > 0 && !boneOff.count(draws[i].bones)) { boneOff[draws[i].bones] = {nBonesAll, (uint32_t)draws[i].nBones}; nBonesAll += 2 * draws[i].nBones; }
  { gpu::Slice bs = gpu::scratch(std::max<size_t>(nBonesAll, 1) * sizeof(mat4), 256);
    for (auto& kv : boneOff) std::memcpy(bs.ptr + (size_t)kv.second.first * sizeof(mat4), kv.first, (size_t)kv.second.second * 2 * sizeof(mat4));
    s_boneD = gpu::Desc(); s_boneD.binding = 29; s_boneD.buf = bs.buf; s_boneD.off = bs.off; s_boneD.range = std::max<size_t>(nBonesAll, 1) * sizeof(mat4); }
  // ---- аппаратные лучи: сцена вида (BLAS по сеткам, TLAS из рисунков) — до выбора эффектов: не из чего строить — кадр без лучей ----
  gpu::Desc rtTab; rtTab.binding = 31; gpu::Desc rtAS; rtAS.binding = 28; gpu::Desc rtBot;
  const bool swMode = rtMode && !hwRT();   // без RT-ядер (или так выбрано в настройках) — программные лучи
  cLightRT = swMode ? pLightSW : pLightRT; cRtGI = swMode ? pRtGISW : pRtGI; cRtRefl = swMode ? pRtReflSW : pRtRefl;
  if (rtMode && swMode) {
    if (!rtBuildSW(c, draws, rtTab, rtAS, rtBot)) rtMode = 0;   // rtAS — верхний уровень (привязка 25), rtBot — сетки (29)
    gpu::gpuMark(c, "лучи: сцена (программные)");
  } else if (rtMode) {
    static std::vector<uint32_t> boneAt; boneAt.assign(draws.size(), 0);
    for (size_t i = 0; i < draws.size(); i++) if (draws[i].bones && draws[i].nBones > 0) boneAt[i] = boneOff[draws[i].bones].first;
    if (!rtBuild(c, v, draws, boneAt, rtTab, ids) || !v->tlas.as) rtMode = 0; else rtAS.as = v->tlas.as;
    rtBot = rtTab;   // у аппаратных третьей привязки нет — та же таблица ещё раз
    gpu::gpuMark(c, "лучи: сцена");
  }
  s_stats.rtSoftware = rtMode && swMode;
  const bool rtSh = rtMode >= 1, rtFx = rtMode >= 2;   // тени лучами; отражения, непрямой свет и AO лучами
  s_stats.rtMode = rtMode;
  Sun sun = sunQ; sun.dir = normalize(sun.dir);
  // ---- матрицы ----
  mat4 proj = projection(cam, aspect);
  vec2 jit{0, 0};
  // дрожание (Халтон 2, 3): при масштабировании фаз больше — 8 × (выход/вход)², как советуют FSR 2 и DLSS, иначе мелкие сдвиги пикселя выхода не покрываются
  int jPh = std::clamp((int)std::ceil(8.f * ((float)v->w / W) * ((float)v->h / H) - .01f), 8, 32);
  if (s_tune.taaOn && (!v->reset || v->frame > 0)) { int i = (int)(v->frame % jPh) + 1; jit = {(halton(i, 2) - .5f) * 2.f / W, (halton(i, 3) - .5f) * 2.f / H}; }
  mat4 projJ = proj; if (cam.ortho) { projJ.m[12] += jit.x; projJ.m[13] += jit.y; } else { projJ.m[8] += jit.x; projJ.m[9] += jit.y; }
  mat4 vpNJ = proj * cam.view, vp = projJ * cam.view;
  if (v->reset || !v->hasPrev) v->prevVP = vpNJ;
  FrameUBO F{};
  F.view = cam.view; F.proj = projJ; F.viewProj = vp; F.invViewProj = inverse(vp); F.prevViewProj = v->prevVP; F.viewProjNJ = vpNJ; F.invView = inverse(cam.view);
  float splits[4] = {1, 2, 3, 4}; mat4 shVP[4];
  bool sunShadows = sun.on && sun.shadows && sun.energy > 0;
  bool casDue[4] = {true, true, true, true};
  if (sunShadows) {
    mat4 fresh[4]; cascades(cam, aspect, sun, fresh, splits);
    bool force = s_casView != v || s_casSun.x != sun.dir.x || s_casSun.y != sun.dir.y || s_casSun.z != sun.dir.z || s_casDist != sun.maxDist;
    s_casTick++;
    for (int k = 0; k < 4; k++) { casDue[k] = force || k < 2 || (k == 2 && !(s_casTick & 1)) || (k == 3 && (s_casTick & 1)); if (casDue[k]) s_casVP[k] = fresh[k]; shVP[k] = s_casVP[k]; }
    s_casView = v; s_casSun = sun.dir; s_casDist = sun.maxDist;
  } else { for (auto& sg : s_casSig) sg = 0; s_casView = nullptr; }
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
  static const int s_dbgEnv = getenv("QUANTA_DEBUG") ? atoi(getenv("QUANTA_DEBUG")) : -1;   // режим отладки для проверок без редактора
  F.misc = {env.ambEnergy, env.reflEnergy, (float)std::min<size_t>(lights.size(), 512), (float)(s_dbgEnv >= 0 ? s_dbgEnv : ov.debug)};
  F.clear = vec4(lin(env.clear), ov.grid ? 1.f : 0.f);
  F.vol = {std::max(env.volDensity, 0.f), clampf(env.volAnisotropy, -.95f, .95f), std::max(env.volLength, 1.f), env.volumetric ? std::max(env.volIntensity, 0.f) : 0.f};
  bool giOn = env.ssil && env.giMethod == 0 && env.ssilIntensity > 0 && !v->reset && !rtFx;
  F.gi = {giOn ? 1.f : 0.f, std::max(env.ssilIntensity, 0.f), std::max(env.ssaoRadius * 2.5f, 1.5f), 0};
  F.fx = {env.contactShadows && sunShadows ? 1.f : 0.f, std::max(env.chromatic, 0.f), std::max(env.grain, 0.f), 1.f};   // с тенями лучами — тоже: трава не в TLAS
  F.pshadow = {1.f / PSRES, (float)PSLOTS, 0, 0};
  const int VOLZ = s_tune.volSlices, VTILE = s_tune.volTile; bool volOn = env.volumetric && env.volIntensity > 0 && env.volDensity > 0;
  float vzn = clampf(env.volLength * .008f, .1f, .5f), vzf = std::max(env.volLength, vzn * 4.f);
  F.volz = {vzn, std::log2(vzf / vzn), (float)VOLZ, volOn ? 1.f : 0.f};
  bool cloudsOn = env.clouds && env.bg <= 1;
  float wa = env.cloudWindDir * PI / 180.f, wo = time * env.cloudWind;
  F.cloud0 = {clampf(env.cloudCover, 0.f, 1.f), std::max(env.cloudDensity, 0.f), std::max(env.cloudHeight, 50.f), std::max(env.cloudThick, 50.f)};
  F.cloud1 = {std::cos(wa) * wo, std::sin(wa) * wo, env.cloudShadows && cloudsOn ? 1.f : 0.f, cloudsOn ? 1.f : 0.f};
  { float a = env.windDir * PI / 180.f, ws = std::max(env.windStrength, 0.f); F.wind = {std::cos(a) * ws, std::sin(a) * ws, std::max(env.windSpeed, 0.f), time - std::max(dt, 0.f)}; }
  // ---- объёмный GI: 4 уровня по 64³ вокселей вокруг камеры, каждый вдвое крупнее; углы привязаны к сетке через 8 вокселей ----
  const int VXR = s_tune.vxRes, VXNL = 4, VXMIPS = VXR >= 128 ? 7 : VXR >= 64 ? 6 : 5, VXSH = q >= 3 ? 2048 : 1024;
  bool vxOn = env.ssil && env.giMethod == 1 && env.ssilIntensity > 0 && pVoxel && pVxInject && !rtFx;
  if (rtFx) { F.ssao.w = 1.f; F.ssr.x = 0.f; }   // AO — из лучей непрямого света (всегда), отражения — лучами вместо SSR
  F.rt = {rtSh ? 1.f : 0.f, rtFx ? 1.f : 0.f, rtFx ? 1.f : 0.f, s_tune.rtGiDist > 0 ? s_tune.rtGiDist : clampf(env.rtDist, 10.f, 500.f)};
  { const Tuning& u = s_tune;   // точные настройки — в шейдеры (числа уже проверены в setTuning)
    F.q0 = {(float)u.rtGiRays, (float)u.rtReflRays, (float)u.rtShadowRays, u.rtHistory > 0 ? 1.f / u.rtHistory : 0.f};
    F.q1 = {(float)u.rtScreenSteps, u.rtReflRoughMax, (float)u.contactSteps, u.contactLenScale};
    F.q2 = {(float)u.ssaoSamples, (float)u.ssgiSamples, (float)u.shadowTaps, (float)u.lightTile}; }
  F.ltc = {(float)s_ltc[0], (float)s_ltc[1], (float)s_psRaw, s_psRawOK && q >= 2 ? 1.f : 0.f};   // мягкие тени ламп по размеру — с «Высокого»
  F.tune = {(W < v->w ? std::max(std::log2((float)W / v->w), -1.5f) : 0.f) + s_tune.mipBias, 0, s_tune.rtHistory > 0 ? s_tune.rtHistory - 1 : 31.f, 0};   // апскейл: мипы на log2(вход/выход) резче (как у DLSS) — TAA соберёт детали
  float vxVs0 = 2.f * clampf(env.giDistance, 8.f, 400.f) / (float)(VXR << (VXNL - 1));
  vec3 vxWant[VXNL];
  if (vxOn) {
    if (std::fabs(vxVs0 - v->vxVs0) > 1e-6f || v->frame > v->vxSeen + 1) { v->vxValid = false; v->vxVs0 = vxVs0; }   // другая дальность или GI был выключен — всё заново
    v->vxSeen = v->frame;
    for (int l = 0; l < VXNL; l++) { float vs = vxVs0 * (float)(1 << l), snap = vs * 8.f;
      vec3 cc{std::floor(cam.pos.x / snap + .5f) * snap, std::floor(cam.pos.y / snap + .5f) * snap, std::floor(cam.pos.z / snap + .5f) * snap};
      vxWant[l] = cc - vec3(vs, vs, vs) * (VXR * .5f) + vec3(vxVs0, vxVs0, vxVs0) * .5f; }   // сдвиг на полвокселя: пол на высоте 0 — в середине вокселя, а не на границе
  }
  if (cloudsOn && !cloudNoise.img) {   // шум облаков 64³ — один раз, при первом включении
    std::vector<uint8_t> nz; genCloudNoise(64, nz);
    cloudNoise = gpu::image3D(64, 64, 64, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    gpu::uploadImage(cloudNoise, nz.data(), nz.size(), false);
  }
  // F.cluster заполняется ниже (вместе со списками огней), блок копируется в конце подготовки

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
    // облака: панорама верхней полусферы (каждый кадр — ветер); свет неба — из той же модели неба
    if (cloudsOn) {
      const int cw = s_tune.cloudRes > 0 ? s_tune.cloudRes : q >= 4 ? 2048 : 1024, ch = cw / 4;
      if (!v->cloud.img || (int)v->cloud.w != cw) { gpu::destroy(v->cloud); v->cloud = gpu::image(cw, ch, F_HDR, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT); v->cloudN = 0; }
      const vec3 at{cam.pos.x + F.cloud1.x, cam.pos.y, cam.pos.z + F.cloud1.y}; const vec3 was = v->cloudAt[(v->cloudN + 63) & 63]; const float mv = length(at - was), sd = length(sun.dir - v->cloudSun);
      auto jump = [&](float a, float b) { return std::fabs(a - b) > .03f * std::max(std::fabs(a), std::fabs(b)); };
      // облака поменялись рывком (новая сцена, ползунок в редакторе, прыжок камеры) — вся панорама сразу; иначе по частям: чем быстрее движение, тем крупнее части
      if (mv > 300 || sd > .035f || jump(F.cloud0.x, v->cloud0.x) || jump(F.cloud0.y, v->cloud0.y) || jump(F.cloud0.z, v->cloud0.z) || jump(F.cloud0.w, v->cloud0.w)) v->cloudN = 0;
      int K = 1; float w = 1, lap = 0; const uint32_t n = v->cloudN;
      if (n) {
        const float texels = mv / std::max(F.cloud0.z - std::max(cam.pos.y, 0.f), 200.f) * (float)cw / 6.2832f; int most = s_tune.cloudParts > 0 ? s_tune.cloudParts : q >= 4 ? 32 : 16; if (n <= 16) most = std::min(most, 4);
        for (K = most; K > (texels > 10 ? 1 : 4) && (texels * K > 4 || sd * K > .026f);) K /= 2;
        lap = n <= 16 ? 1 + (float)((n - 1) / 4) : 5 + (float)((n - 17) / K); w = std::max(1.f / (lap + 1), .3f);
      }
      const vec3 mo = n ? at - v->cloudAt[(n - std::min<uint32_t>(n, K)) & 63] : vec3(0, 0, 0);
      struct { int g[4]; vec4 m, k; } pc{{cw, ch, K, n ? (int)((n - 1) % K) : 0}, {mo.x, mo.y, mo.z, w}, {lap, (float)s_tune.cloudSteps, 0, 0}};
      gpu::Desc o; o.binding = 20; o.im = &v->cloud; gpu::transition(c, v->cloud, VK_IMAGE_LAYOUT_GENERAL); gpu::bindPipe(c, pClouds, true);
      { gpu::Desc ds[] = {o, T(17, cloudNoise, gpu::S_LINEAR_REPEAT), T(13, lutS, gpu::S_LINEAR_REPEAT), T(14, lutT)}; gpu::bind(c, ds, 4, true); }
      gpu::push(c, &pc, sizeof(pc)); vkCmdDispatch(c, cw / 8 * (ch / 8) / K, 1, 1); gpu::memoryBarrier(c);
      v->cloudAt[n & 63] = at; v->cloudSun = sun.dir; v->cloud0 = F.cloud0; v->cloudN = n + 1 > 1u << 30 ? 64 : n + 1;
    }
    struct { vec4 a[8]; float e; int bg; vec3 sc; } sk{{F.skyTop, F.skyHor, F.groundBot, F.groundHor, F.sunDir, F.sunCol, F.clear, F.atmo}, env.skyEnergy, env.bg, sunC};
    sk.a[6].w = 0;
    uint64_t sh = hashBytes(&sk, sizeof(sk)) ^ s_lutHash;
    if (cloudsOn) {   // облака входят в окружение; при ветре кубкарта обновляется, когда облака сдвинулись на 400 м
      struct { vec4 c0; float bucket, sx, sz; } ck{F.cloud0, std::floor(wo / 400.f), std::floor(cam.pos.x / 2000.f), std::floor(cam.pos.z / 2000.f)};
      sh ^= hashBytes(&ck, sizeof(ck)) * 31;
    }
    if (sh != s_skyHash) {
      gpu::transition(c, lutS, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL); gpu::transition(c, lutT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      gpu::transition(c, cloudsOn ? v->cloud : lutM, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      for (int f = 0; f < 6; f++) {
        gpu::Att a{&skyCube, f, false}; gpu::beginPass(c, {a}, nullptr, CUBE, CUBE);
        gpu::bindPipe(c, pSkyCube); gpu::Desc sv = T(13, lutS, gpu::S_LINEAR_REPEAT), tt = T(14, lutT), cp = T(18, cloudsOn ? v->cloud : lutM, gpu::S_LINEAR_REPEAT); gpu::bind(c, {sv, tt, cp}); int face = f; gpu::push(c, &face, 4); gpu::fullscreen(c);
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

  gpu::gpuMark(c, "небо");
  // ---- экземпляры: все объекты один раз; LOD по размеру на экране ----
  Frustum fr; fr.fromVP(vpNJ);
  size_t nd = draws.size();
  // экземпляры живут в памяти видеокарты; каждый кадр переписываются только изменившиеся
  if (v->instBuf.size < nd * sizeof(Inst) || !v->instBuf.buf) { if (v->instBuf.buf) { gpu::waitIdle(); gpu::destroy(v->instBuf); } v->instBuf = gpu::buffer(std::max<size_t>(nd + nd / 2, 256) * sizeof(Inst), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false); v->instId.clear(); }
  static std::vector<uint32_t> dirty, dirtyAt; dirty.clear(); dirtyAt.assign(nd, ~0u); v->instId.resize(nd, 0); v->dHash.resize(nd, 0); v->lite.resize(nd); const std::vector<Lite>& lite = v->lite;
  for (size_t i = 0; i < nd; i++) { const uint64_t id = ids && i < ids->size() ? (*ids)[i] : 0; if (id && v->instId[i] == id) continue; v->instId[i] = id; dirtyAt[i] = (uint32_t)dirty.size(); dirty.push_back((uint32_t)i); }
  gpu::Slice inst = gpu::scratch(std::max<size_t>(dirty.size(), 1) * sizeof(Inst), 256);
  static std::vector<int> lodOf; std::vector<uint64_t>& dHash = v->dHash; lodOf.assign(nd, 0); if (v->cnt.size() != nd) v->cnt.resize(nd, 0); s_cnt = v->cnt.data();
  float pxScale = cam.ortho ? H / std::max(cam.size, 1e-3f) : H * .5f / std::tan(cam.fov * PI / 360.f);
  const float cluTau = s_tune.geomErrorPx > 0 ? s_tune.geomErrorPx : cine ? .5f : q >= 2 ? 1.f : q == 1 ? 2.f : 3.f;   // кластерная геометрия: допустимая ошибка на экране (пикселей)
  // по всем ядрам: каждый рисунок пишет только своё (экземпляр, LOD, число, подпись)
  jobs::each(nd, 256, [&](size_t i) {
    const Draw& d = draws[i]; const Material& m = d.mat; const bool fresh = dirtyAt[i] != ~0u;
    if (fresh) { Lite q; q.box = d.box; q.pad = d.count / 3; q.bits = (d.castShadow && d.count && !(m.flags & (2 | 16)) ? L_CASTS : 0) | (d.box.valid() ? L_BOX : 0) | (std::memcmp(&d.M, &d.prevM, sizeof(mat4)) ? L_MOVED : 0) | (d.bones ? L_BONES : 0) | (d.thinUnit ? L_THIN : 0) | (m.flags & 16 ? L_FWD : 0) | (d.nLod || d.clu ? L_LOD : 0); v->lite[i] = q; s_cnt[i] = d.count; Inst I; I.M = d.M; I.P = d.prevM; I.tint = d.tint; I.tex[0] = m.tAlb; I.tex[1] = m.tNrm; I.tex[2] = m.tORM; I.tex[3] = m.tEm;
    I.albedo = m.albedo; I.emission = vec4(m.emission, (m.tNrm || m.kind == 2) ? m.normalScale : 0.f); I.rmac = {m.rough, m.metal, m.alphaCut, m.aoK}; I.uv = m.uv; I.flags[0] = m.flags | (m.doubleSided ? 128 : 0); I.flags[1] = (m.flags & 32) ? (int)(clampf(m.wind, 0.f, 100.f) * 1000.f) : (int)(clampf(m.refract, 0.f, 1.f) * 1000.f); I.flags[2] = m.kind; I.flags[3] = 0;
    if (d.bones && d.nBones > 0) I.flags[3] = (int)((boneOff.find(d.bones)->second.first + 1u) | ((uint32_t)d.nBones << 20));   // find, не []: из потоков только чтение
    std::memcpy(inst.ptr + (size_t)dirtyAt[i] * sizeof(Inst), &I, sizeof(Inst)); }
    if (!fresh && !(lite[i].bits & (L_LOD | L_THIN))) { s_cnt[i] = lite[i].pad * 3; return; }
    s_cnt[i] = d.count;
    if (d.thinFar > 0 && d.thinUnit > 0 && d.box.valid() && s_tune.thinDistScale > 0) {   // прореживание: дальше — реже (8 ступеней — меньше разных длин, лучше инстансинг)
      float tf = d.thinFar * s_tune.thinDistScale, f = 1 - sstep(tf * .25f, tf, boxDist(d.box, cam.pos));
      if (f < .999f) { f = std::ceil(f * 8.f) / 8.f; uint32_t units = d.count / d.thinUnit; s_cnt[i] = (uint32_t)std::floor(units * f + .5f) * d.thinUnit; }
    }
    if (d.clu && d.box.valid()) {   // кластерная: срез с ошибкой не больше cluTau пикселей в ближайшей точке (для теней и запасного пути)
      float dist = std::max(boxDist(d.box, cam.pos), cam.znear); lodOf[i] = lodTol(d, (cam.ortho ? 1.f : dist) / pxScale * cluTau);
    } else if (d.nLod && d.box.valid()) {
      vec3 ctr = (d.box.lo + d.box.hi) * .5f; float r = length(d.box.hi - d.box.lo) * .5f;
      const Tuning& u = s_tune; int lv;
      if (u.lodMode == 2) lv = u.lodFixed;   // всегда один уровень
      else if (u.lodMode == 1) {             // по расстоянию от камеры до центра объекта (м); множитель дальности растягивает границы
        float dist = (cam.ortho ? cam.size : length(ctr - cam.pos)) / u.lodDistScale; lv = dist > u.lod2Dist ? 2 : dist > u.lod1Dist ? 1 : 0;
      } else {                               // по размеру на экране: радиус описанной сферы в пикселях
        float px = (cam.ortho ? r * pxScale : r / std::max(length(ctr - cam.pos) - r, 1e-3f) * pxScale) * u.lodDistScale; lv = px < u.lod2Px ? 2 : px < u.lod1Px ? 1 : 0;
      }
      lodOf[i] = std::min(std::min(std::max(lv + u.lodBias, 0), 2), d.nLod);
    }
    if (!fresh) return;
    // подпись объекта для кэша теней: матрица, сетка, альфа
    uint64_t h = hashWords(&d.M, sizeof(mat4), 0x51ed27u); h = mix64(h, (uint64_t)(uintptr_t)d.buf ^ (d.iOff << 1) ^ ((uint64_t)d.count << 40));
    h = mix64(h, (uint64_t)m.flags | ((uint64_t)m.tAlb << 8)); if (d.bones) h = hashWords(d.bones, (size_t)d.nBones * sizeof(mat4), h);   // анимация меняет тень
    float ac[2] = {m.alphaCut, m.albedo.w * d.tint.w}; uint64_t acw; std::memcpy(&acw, ac, 8); dHash[i] = mix64(h, acw);
  });
  if (s_tune.cullPx > 0 || s_tune.maxDrawDist > 0) jobs::each(nd, 512, [&](size_t i) { const Lite& d = lite[i]; if (!(d.bits & L_BOX) || !s_cnt[i]) return;   // мельче порога или дальше предела — не рисуется вовсе
    const float dist = boxDist(d.box, cam.pos), px = length(d.box.hi - d.box.lo) * .5f * pxScale / (cam.ortho ? 1.f : std::max(dist, 1e-3f)); if (px < s_tune.cullPx * .5f || (s_tune.maxDrawDist > 0 && dist > s_tune.maxDrawDist)) s_cnt[i] = 0; });
  for (const Lite& q : lite) s_stats.sceneTris += q.pad;   // полигонов в сцене: каждый объект целиком (у кластерных — исходная сетка)
  if (!dirty.empty()) {   // подряд идущие — одним куском
    static std::vector<VkBufferCopy> cp; cp.clear();
    for (size_t k = 0; k < dirty.size(); k++) { if (k && dirty[k] == dirty[k - 1] + 1) cp.back().size += sizeof(Inst); else cp.push_back({inst.off + k * sizeof(Inst), v->instBuf.off + (VkDeviceSize)dirty[k] * sizeof(Inst), sizeof(Inst)}); }
    gpu::memoryBarrier(c); vkCmdCopyBuffer(c, inst.buf, v->instBuf.buf, (uint32_t)cp.size(), cp.data()); gpu::memoryBarrier(c); }
  gpu::Desc instD; instD.binding = 24; instD.buf = v->instBuf.buf; instD.off = v->instBuf.off; instD.range = std::max<size_t>(nd, 1) * sizeof(Inst);
  // ---- частицы на видеокарте: шаг (вычислительный шейдер) и что из них видно этому виду ----
  static std::vector<EmDraw> emList; emList.clear();
  if (emitters && !emitters->empty()) {
    gpu::gpuMark(c, "кадр: начало"); simParticles(c, *emitters, emList); gpu::gpuMark(c, "частицы: шаг");
    for (auto& ed : emList) { const AABB& b = ed.e->bounds;
      ed.visible = !b.valid() || boxInFrustum(fr, b, cam.ortho ? 4 : 5); ed.dist = b.valid() ? length((b.lo + b.hi) * .5f - cam.pos) : 0.f;
      s_stats.emitters++; s_stats.particles += std::max(ed.g->count, 0);
      // полигоны частиц: спрайт — 2 треугольника, сфера или куб — треугольники сетки (живых — с задержкой в несколько кадров)
      long long pt = (long long)std::max(ed.g->count, 0) * (ed.e->mode >= 2 ? ed.e->mesh.count / 3 : 2u);
      s_stats.sceneTris += pt; if (ed.visible) s_stats.tris += (int)std::min(pt, 2000000000LL); }
  }
  static std::vector<Item> items; MeshRef tmp;
  auto shadowPipe = [](const Draw& d) { return (d.mat.flags & 1) ? 2 : d.closed ? 0 : 1; };
  VkPipeline shPipes[3] = {pShadow, pShadowDS, pShadowA};
  auto casts = [](const Draw& d) { return d.castShadow && d.count && !(d.mat.flags & (2 | 16)); };   // прореженные до нуля — ниже, по s_cnt

  // виртуальные тени: подвижные объекты у камеры (скелеты и сдвинутые в этом кадре) рисуются в свою карту каждый кадр —
  // ни в страницы, ни в каскады (иначе кэш перерисовывался бы каждый кадр)
  bool vsmOn = sunShadows && sun.vsm && q >= 2 && pVsmMark && !rtSh; float vsmDynR = std::min(sun.maxDist, s_tune.vsmDynDist);
  auto vsmDynamic = [&](size_t i) { const Lite& q = lite[i]; return vsmOn && (q.bits & L_BOX) && (q.bits & (L_BONES | L_MOVED)) && boxDist(q.box, cam.pos) < vsmDynR; };
  // ---- тени солнца (каскады, с кэшем) ----
  // с тенями лучами освещение каскады не читает — они нужны только туману, прозрачным и частицам
  bool casNeeded = !rtSh || volOn || (emitters && !emitters->empty());
  for (size_t i = 0; i < nd && !casNeeded; i++) if (lite[i].bits & L_FWD) casNeeded = true;
  if (sunShadows && !casNeeded) for (auto& sg : s_casSig) sg = 0;   // понадобятся снова — нарисуются заново
  if (sunShadows && casNeeded) {
    Frustum cf[4]; for (int k = 0; k < 4; k++) cf[k].fromVP(shVP[k]);
    // списки четырёх каскадов — параллельно (у каждого свой список и своя временная сетка), запись команд — по порядку
    static std::vector<Item> casItems[4]; uint64_t casSig[4];
    jobs::each(4, 1, [&](size_t k) {
      std::vector<Item>& it = casItems[k]; it.clear(); MeshRef tk; uint64_t sig = hashWords(&shVP[k], sizeof(mat4), 0x9a11u + (uint32_t)k);
      int lb = k >= 2 ? 1 : 0;
      const float casMin = s_tune.shadowCullPx * 2.f / std::max(length(vec3(shVP[k].m[0], shVP[k].m[4], shVP[k].m[8])) * shadowRes, 1e-6f);   // мельче стольких текселей карты — без тени
      for (size_t i = 0; i < nd; i++) { const Lite& q = lite[i]; if (!(q.bits & L_CASTS) || !s_cnt[i] || ((q.bits & L_BOX) && (!boxInFrustum(cf[k], q.box, 4) || length(q.box.hi - q.box.lo) < casMin)) || vsmDynamic(i)) continue; const Draw& d = draws[i];
        const MeshRef& mr = meshAt(i, d, std::min(lodOf[i] + lb, d.nLod), tk);
        float dk = d.box.valid() ? -dot((d.box.lo + d.box.hi) * .5f, sun.dir) : 0.f;
        it.push_back({shadowPipe(d), mr.buf, mr.vOff, mr.iOff, mr.count, (uint32_t)i, dk}); sig = mix64(sig, dHash[i] ^ ((uint64_t)mr.count << 20)); }
      casSig[k] = sig; });
    for (int k = 0; k < 4; k++) {
      std::vector<Item>& items = casItems[k]; uint64_t sig = casSig[k];
      s_stats.shadowObjects += (int)items.size();
      if (sig == s_casSig[k]) continue;   // ничего не изменилось — слой карты остаётся с прошлого раза
      gpu::Att da{&shadowMap, k, true}; da.cv.depthStencil = {1.f, 0};
      gpu::beginPass(c, {}, &da, shadowRes, shadowRes);
      vkCmdSetDepthBias(c, 1.25f * sun.bias, 0.f, 1.75f * sun.bias);
      PCMesh pc{shVP[k], vec4(0, 0, 0, 0)};
      s_stats.shadowDraws += drawItems(c, items, shPipes, instD, pc);
      gpu::endPass(c); s_casSig[k] = sig; s_stats.cascadesDrawn++;
    }
  }

  gpu::gpuMark(c, "каскады");
  // ---- виртуальные тени солнца: страницы, которые просили пиксели (FRAMES кадров назад), рисуются в атлас; готовые — из кэша,
  //      пока не изменились объекты в них. Таблица страниц — каждый кадр заново (по модулю 32: окно сдвигается — страницы остаются) ----
  gpu::Desc vsmT; vsmT.binding = 30;
  int vsmWin[VSM_NL][2] = {}; uint64_t vsmLSig = 0;
  if (vsmOn) {
    if (!v->vsmAtlas.img) {
      v->vsmAtlas = gpu::image(VSM_AP * VSM_P, VSM_AP * VSM_P, F_D, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
      v->vsmStage = gpu::image(VSM_SP * VSM_P, VSM_SP * VSM_P, F_D, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
      v->vsmReq = gpu::buffer(VSM_NL * VSM_W * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false);
      for (auto& b : v->vsmHost) b = gpu::buffer(VSM_NL * VSM_W * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, true);
      v->vsmPh.assign(VSM_NP, VsmPage()); v->vsmSlot.assign(VSM_NL * VSM_W * VSM_W, -1); v->vsmG = 0; v->vsmZN = v->vsmZF = 0;
      for (auto& m : v->vsmMeta) m.valid = false;
      v->vsmBias = q >= 3 ? -.5f : 0.f;
    }
    std::vector<VsmPage>& ph = v->vsmPh; std::vector<int>& slot = v->vsmSlot;
    vec3 L = sun.dir; vec3 up = std::fabs(L.y) > .98f ? vec3(1, 0, 0) : vec3(0, 1, 0); mat4 lv = lookAt({0, 0, 0}, -L, up);
    double clx = (double)lv.m[0] * cam.pos.x + (double)lv.m[4] * cam.pos.y + (double)lv.m[8] * cam.pos.z;   // камера в пространстве света (двойная точность)
    double cly = (double)lv.m[1] * cam.pos.x + (double)lv.m[5] * cam.pos.y + (double)lv.m[9] * cam.pos.z;
    double clz = (double)lv.m[2] * cam.pos.x + (double)lv.m[6] * cam.pos.y + (double)lv.m[10] * cam.pos.z;
    auto pageSize = [](int l) { return VSM_T0 * (float)(1 << l) * VSM_P; };
    for (int l = 0; l < VSM_NL; l++) { double ps = pageSize(l);
      vsmWin[l][0] = (int)std::floor(clx / ps) - VSM_W / 2; vsmWin[l][1] = (int)std::floor(cly / ps) - VSM_W / 2;
      F.vsmW[l] = vec4((float)(vsmWin[l][0] * ps - clx), (float)(vsmWin[l][1] * ps - cly), (float)(vsmWin[l][0] & (VSM_W - 1)), (float)(vsmWin[l][1] & (VSM_W - 1))); }
    vsmLSig = hashWords(&lv, sizeof(mat4), 0x75a1u);
    // отбрасывающие тень в пространстве света: xy — место, s — глубина вдоль луча; трава — только на мелких уровнях
    // подвижные у камеры (скелеты и сдвинутые в этом кадре) — не в страницы (они перерисовывались бы каждый кадр), а в свою карту кадра
    static std::vector<LB> lb, dyn; lb.clear(); dyn.clear();
    float zmin = 1e30f, zmax = -1e30f;
    std::vector<LB>& lbAll = v->lbAll; static std::vector<uint8_t> lbKind; lbAll.resize(nd); lbKind.assign(nd, 0); const bool lbSame = !std::memcmp(&v->lbView, &lv, sizeof lv); v->lbView = lv;
    jobs::each(nd, 512, [&](size_t i) { if ((lite[i].bits & (L_CASTS | L_BOX)) != (L_CASTS | L_BOX)) return; if (lbSame && dirtyAt[i] == ~0u) { lbKind[i] = vsmDynamic(i) ? 2 : 1; return; } const Draw& d = draws[i];   // коробки в пространстве света — по всем ядрам
      LB b{1e30f, 1e30f, 1e30f, -1e30f, -1e30f, -1e30f, (uint32_t)i, d.thinUnit ? 4 : VSM_NL - 1};
      for (int k = 0; k < 8; k++) { vec3 p = xformPoint(lv, {k & 1 ? d.box.hi.x : d.box.lo.x, k & 2 ? d.box.hi.y : d.box.lo.y, k & 4 ? d.box.hi.z : d.box.lo.z}); float sd = -p.z;
        b.x0 = std::min(b.x0, p.x); b.x1 = std::max(b.x1, p.x); b.y0 = std::min(b.y0, p.y); b.y1 = std::max(b.y1, p.y); b.s0 = std::min(b.s0, sd); b.s1 = std::max(b.s1, sd); }
      lbAll[i] = b; lbKind[i] = vsmDynamic(i) ? 2 : 1; });
    for (size_t i = 0; i < nd; i++) if (lbKind[i]) { const LB& b = lbAll[i]; zmin = std::min(zmin, b.s0); zmax = std::max(zmax, b.s1);
      if (lbKind[i] == 2) dyn.push_back(b); else lb.push_back(b); }
    if (zmin > zmax) { zmin = 0; zmax = 1; }
    // глубина — по всей сцене (с запасом и шагом 32 м): страницы не зависят от камеры; меняется — всё заново
    float zn = v->vsmZN, zf = v->vsmZF;
    if (!(zn <= zmin - 1.f && zf >= zmax + 1.f && zf - zn < 4.f * (zmax - zmin) + 128.f)) { zn = std::floor((zmin - 8.f) / 32.f) * 32.f; zf = std::ceil((zmax + 8.f) / 32.f) * 32.f; }
    uint64_t gs = mix64(mix64(vsmLSig, (uint64_t)(int64_t)zn * 131 + (uint64_t)(int64_t)zf), (uint64_t)(int64_t)(sun.bias * 1000.f));
    if (gs != v->vsmG) { for (auto& g : ph) g = VsmPage(); std::fill(slot.begin(), slot.end(), -1); v->vsmG = gs; v->vsmZN = zn; v->vsmZF = zf; }
    F.vsmV = lv; F.vsmZ = {(float)(zn + clz), 1.f / (zf - zn), (float)VSM_NL, (float)VSM_AP};
    // объект на уровне: не мельче текселя; сетка LOD — по размеру в текселях этого уровня (не зависит от камеры)
    auto lvOK = [&](const LB& b, int l) { return l <= b.maxL && std::max(b.x1 - b.x0, b.y1 - b.y0) >= VSM_T0 * (float)(1 << l) * .75f; };
    auto lvMesh = [&](const LB& b, int l) { const Draw& d = draws[b.i]; int lod = 0;
      if (d.clu) lod = lodTol(d, VSM_T0 * (float)(1 << l));
      else if (d.nLod) { float r = length(d.box.hi - d.box.lo) * .5f / (VSM_T0 * (float)(1 << l)); lod = std::min(r < 28 ? 2 : r < 90 ? 1 : 0, d.nLod); }
      return lod ? d.lod[lod - 1] : MeshRef{d.buf, d.vOff, d.iOff, d.count}; };
    auto lvHash = [&](const LB& b, const MeshRef& mr) { return mix64(dHash[b.i], ((uint64_t)mr.count << 20) ^ mr.iOff); };
    auto slotOf = [](int l, int ix, int iy) { return l * VSM_W * VSM_W + (iy & (VSM_W - 1)) * VSM_W + (ix & (VSM_W - 1)); };
    auto inWin = [&](int l, int ix, int iy) { return ix >= vsmWin[l][0] && iy >= vsmWin[l][1] && ix < vsmWin[l][0] + VSM_W && iy < vsmWin[l][1] + VSM_W; };
    auto holds = [&](int p, int l, int ix, int iy) { return p >= 0 && ph[p].l == l && ph[p].ix == ix && ph[p].iy == iy; };
    uint32_t tick = ++v->vsmTick;
    // запросы пикселей (кадр FRAMES назад, его окна) → нужные страницы текущих окон
    struct Want { int l, ix, iy; }; static std::vector<Want> want; want.clear(); int nReq = 0;
    { int fi = gpu::frame(); const VsmMeta& mt = v->vsmMeta[fi];
      if (mt.valid && mt.lsig == vsmLSig && v->vsmHost[fi].map) {
        const uint32_t* rq = (const uint32_t*)v->vsmHost[fi].map;
        for (int l = 0; l < VSM_NL; l++) for (int y = 0; y < VSM_W; y++) for (uint32_t bits = rq[l * VSM_W + y]; bits; bits &= bits - 1) {
          int ix = mt.win[l][0] + __builtin_ctz(bits), iy = mt.win[l][1] + y; nReq++;
          if (!inWin(l, ix, iy)) continue;
          int p = slot[slotOf(l, ix, iy)];
          if (holds(p, l, ix, iy)) { ph[p].used = tick; if (ph[p].ok) continue; }
          want.push_back({l, ix, iy});
        }
      } }
    // подписи готовых страниц окон: сумма подписей объектов над страницей (порядок не важен)
    static std::vector<uint64_t> nsig; nsig.assign(VSM_NP, 0);
    for (const LB& b : lb) for (int l = 0; l < VSM_NL; l++) { if (!lvOK(b, l)) continue; float ps = pageSize(l);
      int x0 = std::max((int)std::floor(b.x0 / ps), vsmWin[l][0]), x1 = std::min((int)std::floor(b.x1 / ps), vsmWin[l][0] + VSM_W - 1);
      int y0 = std::max((int)std::floor(b.y0 / ps), vsmWin[l][1]), y1 = std::min((int)std::floor(b.y1 / ps), vsmWin[l][1] + VSM_W - 1);
      if (x0 > x1 || y0 > y1) continue;
      uint64_t h = lvHash(b, lvMesh(b, l));
      for (int iy = y0; iy <= y1; iy++) for (int ix = x0; ix <= x1; ix++) { int p = slot[slotOf(l, ix, iy)]; if (holds(p, l, ix, iy)) nsig[p] += h; } }
    // устаревшие: нужные сейчас — перерисовать первыми, остальные — выбросить (нарисуются, когда попросят)
    struct Cand { int l, p; Want w; }; static std::vector<Cand> cand; cand.clear();
    for (int p = 0; p < VSM_NP; p++) { VsmPage& g = ph[p]; if (g.l < 0 || !g.ok || !inWin(g.l, g.ix, g.iy) || nsig[p] == g.sig) continue;
      if (g.used == tick) cand.push_back({g.l, p, {}}); else g.ok = false; }
    for (const Want& w : want) cand.push_back({w.l, -1, w});
    // за кадр — не больше клеток малой цели; устаревшие и новые вместе, мелкие уровни (ближние к камере) первыми
    std::stable_sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.l < b.l; });
    static std::vector<int> render; render.clear(); int budget = std::min(std::max(s_tune.vsmPages, 1), VSM_SP * VSM_SP);
    // место новой странице — своё по модулю, свободное или давно не нужное
    static std::vector<int> spare; spare.clear(); size_t spareAt = 0; bool spareBuilt = false;
    for (const Cand& cd : cand) {
      if ((int)render.size() >= budget) break;
      if (cd.p >= 0) { render.push_back(cd.p); continue; }
      const Want& w = cd.w;
      int s = slotOf(w.l, w.ix, w.iy), p = slot[s];
      if (p >= 0 && !holds(p, w.l, w.ix, w.iy) && inWin(ph[p].l, ph[p].ix, ph[p].iy)) p = -1;   // (место по модулю занято страницей этого же окна — не бывает)
      if (p < 0) {
        if (!spareBuilt) { for (int k = 0; k < VSM_NP; k++) if (ph[k].l < 0 || ph[k].used + 1 < tick) spare.push_back(k);
          std::sort(spare.begin(), spare.end(), [&](int a, int b) { return (ph[a].l < 0 ? 0u : ph[a].used + 1) < (ph[b].l < 0 ? 0u : ph[b].used + 1); }); spareBuilt = true; }
        while (spareAt < spare.size() && ph[spare[spareAt]].used == tick) spareAt++;
        if (spareAt >= spare.size()) continue;   // атлас полон тем, что нужно сейчас (устаревшие дальше в списке ещё перерисуются)
        p = spare[spareAt++];
        if (ph[p].l >= 0) { int os = slotOf(ph[p].l, ph[p].ix, ph[p].iy); if (slot[os] == p) slot[os] = -1; }
      }
      ph[p] = VsmPage(); ph[p].l = w.l; ph[p].ix = w.ix; ph[p].iy = w.iy; ph[p].used = tick; slot[s] = p; render.push_back(p);
    }
    // приспособление разрешения: просят больше, чем помещается, — уровни крупнее; меньше половины — обратно
    { float base = q >= 3 ? -.5f : 0.f;
      if (nReq > VSM_NP * 8 / 10) v->vsmBias = std::min(v->vsmBias + .25f, base + 2.f); else if (nReq < VSM_NP * 45 / 100) v->vsmBias = std::max(v->vsmBias - .05f, base); }
    float th = std::tan(cam.fov * PI / 360.f);
    F.vsm = {VSM_T0, cam.ortho ? cam.size / (float)H : 2.f * th / (float)H, v->vsmBias + s_tune.vsmBias, 1.f};
    // рисование страниц: каждая — свой прямоугольник атласа (очистка, окно вывода, объекты над ней)
    // рисование страниц: все страницы кадра — в малую цель (своя клетка на страницу, один проход), затем копии клеток в атлас:
    // большой атлас не бывает целью рисования (его не нужно загружать и сохранять целиком)
    if (!render.empty()) {
      gpu::Att da{&v->vsmStage, -1, true}; da.cv.depthStencil = {1.f, 0};
      gpu::beginPass(c, {}, &da, v->vsmStage.w, v->vsmStage.h);
      vkCmdSetDepthBias(c, 1.25f * sun.bias, 0.f, 1.75f * sun.bias);
      static std::vector<VkImageCopy> cps; cps.clear();
      for (size_t k = 0; k < render.size(); k++) { int p = render[k]; VsmPage& g = ph[p]; float ps = pageSize(g.l);
        int sx = (int)(k % VSM_SP) * VSM_P, sy = (int)(k / VSM_SP) * VSM_P;
        items.clear(); uint64_t sg = 0;
        for (const LB& b : lb) { if (!lvOK(b, g.l)) continue;
          if (g.ix < (int)std::floor(b.x0 / ps) || g.ix > (int)std::floor(b.x1 / ps) || g.iy < (int)std::floor(b.y0 / ps) || g.iy > (int)std::floor(b.y1 / ps)) continue;
          MeshRef mr = lvMesh(b, g.l); const Draw& d = draws[b.i];
          items.push_back({shadowPipe(d), mr.buf, mr.vOff, mr.iOff, mr.count, b.i, b.s0}); sg += lvHash(b, mr); }
        VkViewport vw{(float)sx, (float)sy, (float)VSM_P, (float)VSM_P, 0, 1}; vkCmdSetViewport(c, 0, 1, &vw);
        VkRect2D sc{{sx, sy}, {(uint32_t)VSM_P, (uint32_t)VSM_P}}; vkCmdSetScissor(c, 0, 1, &sc);
        PCMesh pc{orthoZO(g.ix * ps, (g.ix + 1) * ps, g.iy * ps, (g.iy + 1) * ps, zn, zf) * lv, vec4(0, 0, 0, 0)};
        s_stats.shadowDraws += drawItems(c, items, shPipes, instD, pc);
        g.sig = sg; g.ok = true; g.used = tick;
        VkImageCopy ic{}; ic.srcSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1}; ic.dstSubresource = ic.srcSubresource;
        ic.srcOffset = {sx, sy, 0}; ic.dstOffset = {(p % VSM_AP) * VSM_P, (p / VSM_AP) * VSM_P, 0}; ic.extent = {(uint32_t)VSM_P, (uint32_t)VSM_P, 1}; cps.push_back(ic);
      }
      gpu::endPass(c);
      gpu::transition(c, v->vsmStage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL); gpu::transition(c, v->vsmAtlas, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
      vkCmdCopyImage(c, v->vsmStage.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, v->vsmAtlas.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, (uint32_t)cps.size(), cps.data());
    }
    // карта подвижных объектов: квадрат вокруг них в пространстве света (сторона — ступенями 2^¼, угол — по текселям: края не дрожат)
    if (!dyn.empty()) {
      if (!v->vsmDyn.img) v->vsmDyn = gpu::image(VSM_DR, VSM_DR, F_D, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
      float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
      for (const LB& b : dyn) { x0 = std::min(x0, b.x0); y0 = std::min(y0, b.y0); x1 = std::max(x1, b.x1); y1 = std::max(y1, b.y1); }
      float side = std::exp2(std::ceil(std::log2(std::max(x1 - x0, y1 - y0) + .25f) * 4.f) / 4.f), tex = side / VSM_DR;
      double ox = std::floor(((x0 + x1) * .5 - side * .5) / tex) * tex, oy = std::floor(((y0 + y1) * .5 - side * .5) / tex) * tex;
      items.clear();
      for (const LB& b : dyn) { const Draw& d = draws[b.i]; int lod = 0;
        if (d.clu) lod = lodTol(d, tex);
        else if (d.nLod) { float r = length(d.box.hi - d.box.lo) * .5f / tex; lod = std::min(r < 28 ? 2 : r < 90 ? 1 : 0, d.nLod); }
        MeshRef mr = lod ? d.lod[lod - 1] : MeshRef{d.buf, d.vOff, d.iOff, d.count};
        items.push_back({shadowPipe(d), mr.buf, mr.vOff, mr.iOff, mr.count, b.i, b.s0}); }
      gpu::Att da{&v->vsmDyn, -1, true}; da.cv.depthStencil = {1.f, 0};
      gpu::beginPass(c, {}, &da, VSM_DR, VSM_DR);
      vkCmdSetDepthBias(c, 1.25f * sun.bias, 0.f, 1.75f * sun.bias);
      PCMesh pc{orthoZO((float)ox, (float)ox + side, (float)oy, (float)oy + side, zn, zf) * lv, vec4(0, 0, 0, 0)};
      s_stats.shadowDraws += drawItems(c, items, shPipes, instD, pc);
      gpu::endPass(c);
      F.vsmD = vec4((float)(ox - clx), (float)(oy - cly), 1.f / side, 1.f);
    }
    s_stats.vsmDynObjs = (int)dyn.size();
    // таблица страниц для шейдеров
    gpu::Slice ts = gpu::scratch(VSM_NL * VSM_W * VSM_W * 4, 256); uint32_t* tb = (uint32_t*)ts.ptr; int nOk = 0;
    for (int l = 0; l < VSM_NL; l++) for (int wy = 0; wy < VSM_W; wy++) for (int wx = 0; wx < VSM_W; wx++) {
      int ix = vsmWin[l][0] + wx, iy = vsmWin[l][1] + wy, s = slotOf(l, ix, iy), p = slot[s];
      bool ok = holds(p, l, ix, iy) && ph[p].ok; tb[s] = ok ? (uint32_t)p + 1u : 0u; nOk += ok; }
    vsmT.buf = ts.buf; vsmT.off = ts.off; vsmT.range = VSM_NL * VSM_W * VSM_W * 4;
    s_stats.vsmPages = nOk; s_stats.vsmDrawn = (int)render.size(); s_stats.vsmReq = nReq; s_stats.vsmBias = v->vsmBias;
  } else {
    for (auto& m : v->vsmMeta) m.valid = false;
    gpu::Slice ts = gpu::scratch(16, 256); std::memset(ts.ptr, 0, 16); vsmT.buf = ts.buf; vsmT.off = ts.off; vsmT.range = 16;
  }
  gpu::gpuMark(c, "вирт. тени");

  // ---- огни: выбор ламп с тенями и их места в атласе ----
  size_t nl = std::min<size_t>(lights.size(), 512);
  static std::vector<int> lslot; lslot.assign(nl, -1);
  {
    struct Cand { int li; float score; }; std::vector<Cand> cand;
    for (size_t i = 0; i < nl; i++) { const Light& L = lights[i]; if (!L.shadow || L.energy <= 0 || L.range <= 0) continue; if (!fr.sphere(L.pos, lightReach(L))) continue;
      cand.push_back({(int)i, length(L.pos - cam.pos) - lightReach(L)}); }
    if (rtSh && !volOn && !vxOn) cand.clear();   // тени ламп — лучами; атлас нужен только туману и объёмному GI
    std::sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.score < b.score; });
    const size_t maxLamp = (size_t)std::min(std::max(s_tune.lampShadows, 0), 64); if (cand.size() > maxLamp) cand.resize(maxLamp);
    if (!cand.empty()) { lampSlots((int)cand.size(), s_tune.lampShadowRes); F.pshadow = {1.f / PSRES, (float)PSLOTS, 0, 0}; F.ltc.z = (float)s_psRaw; }
    bool taken[64] = {};
    for (auto& cd : cand) for (int sl = 0; sl < PSLOTS; sl++) if (!taken[sl] && s_ps[sl].used && s_ps[sl].id == lights[cd.li].id) { lslot[cd.li] = sl; taken[sl] = true; break; }
    for (auto& cd : cand) if (lslot[cd.li] < 0) for (int sl = 0; sl < PSLOTS; sl++) if (!taken[sl]) { lslot[cd.li] = sl; taken[sl] = true; s_ps[sl].id = lights[cd.li].id; s_ps[sl].used = true; for (auto& sg : s_ps[sl].sig) sg = 0; break; }
    for (int sl = 0; sl < PSLOTS; sl++) if (!taken[sl]) { s_ps[sl].used = false; s_ps[sl].id = 0; }
    s_stats.lightShadows = (int)cand.size();
    static const vec3 fdir[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    static const vec3 fup[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, 1}, {0, 0, -1}, {0, 1, 0}, {0, 1, 0}};
    for (auto& cd : cand) {
      const Light& L = lights[cd.li]; PSlot& S = s_ps[lslot[cd.li]]; bool spot = L.type == 1; int faces = spot ? 1 : 6;   // площадной — куб из центра
      float zf = std::max(lightReach(L), .01f), zn = std::max(.02f, zf * .004f);   // как в шейдере (средняя глубина заслоняющих)
      float fov = spot ? std::min(2.f * std::min(L.angle, 89.f) * PI / 180.f + .08f, 3.0f) : 2.f * std::atan(1.f + 6.f / PSRES);
      mat4 P = perspZO(fov, zn, zf);
      static std::vector<uint32_t> near; near.clear();   // объекты в радиусе лампы — один раз на все грани
      for (size_t i = 0; i < nd; i++) if ((lite[i].bits & L_CASTS) && s_cnt[i] && (!(lite[i].bits & L_BOX) || boxDist(lite[i].box, L.pos) < zf)) near.push_back((uint32_t)i);
      for (int f = 0; f < faces; f++) {
        vec3 dir = spot ? normalize(L.dir) : fdir[f]; vec3 up = spot ? (std::fabs(dir.y) > .95f ? vec3(1, 0, 0) : vec3(0, 1, 0)) : fup[f];
        mat4 VP = P * lookAt(L.pos, L.pos + dir, up); S.vp[f] = VP;
        Frustum ff; ff.fromVP(VP);
        items.clear(); uint64_t sig = hashWords(&VP, sizeof(mat4), 0x7e57u + f); sig = mix64(sig, (uint64_t)(int64_t)(L.shadowBias * 1000.f));
        for (uint32_t i : near) { if ((lite[i].bits & L_BOX) && !boxInFrustum(ff, lite[i].box, 6)) continue; const Draw& d = draws[i];
          const MeshRef& mr = meshAt(i, d, std::min(lodOf[i] + 1, d.nLod), tmp);
          items.push_back({shadowPipe(d), mr.buf, mr.vOff, mr.iOff, mr.count, (uint32_t)i, boxDist(d.box, L.pos)}); sig = mix64(sig, dHash[i] ^ ((uint64_t)mr.count << 20)); }
        if (sig == S.sig[f]) continue;
        gpu::Att da{&pointShadow, lslot[cd.li] * 6 + f, true}; da.cv.depthStencil = {1.f, 0};
        gpu::beginPass(c, {}, &da, PSRES, PSRES);
        vkCmdSetDepthBias(c, 1.0f * L.shadowBias, 0.f, 1.5f * L.shadowBias);
        PCMesh pc{VP, vec4(L.pos, 1)};
        s_stats.shadowDraws += drawItems(c, items, shPipes, instD, pc);
        gpu::endPass(c); S.sig[f] = sig; s_stats.lightShadowsDrawn++;
      }
    }
  }
  gpu::gpuMark(c, "тени");

  // ---- GBuffer ----
  struct Fwd { uint32_t draw; float dist; }; static std::vector<Fwd> fwd;
  {
    int fi = gpu::frame(); auto& hm = v->hizMeta[fi];   // глубина, нарисованная FRAMES кадров назад (GPU её уже закончил)
    v->hizUse.valid = false;
    if (s_occlusion && s_tune.occlusion && hm.valid && !v->reset && hm.rw == W && hm.rh == H && v->hizBuf[fi].map) {
      v->hizCPU.resize((size_t)hm.w * hm.h); std::memcpy(v->hizCPU.data(), v->hizBuf[fi].map, v->hizCPU.size() * 4); v->hizUse = hm;
    }
  }
  // кластерная геометрия: срез иерархии для экземпляра — на процессоре (ошибка ≤ cluTau пикселей, пирамида видимости, задние грани);
  // видимость кластеров по глубине — на видеокарте в два прохода: по глубине прошлого кадра, затем отброшенные — по глубине этого
  struct CluCand { vec4 s, sp; uint32_t d[4]; }; struct CluReg { VkBuffer buf; VkDeviceSize vOff, iOff; int pipe; uint32_t start, n; };
  static std::vector<CluCand> cluC; static std::vector<CluReg> cluR; static std::vector<uint32_t> cluIds; static std::vector<clu::Hit> cluHits;
  cluC.clear(); cluR.clear(); cluIds.clear();
  gpu::Slice cluS{}; gpu::Desc cluIdD; cluIdD.binding = 25; bool cluGPU = false; const int fiC = gpu::frame();
  const bool pk = v->pick && pMeshPick && v->pickImg.img;   // вьюпорт редактора: ещё цель с номерами рисунков
  VkPipeline gp[2] = {pk ? pMeshPick : pMesh, pk ? pMeshDSPick : pMeshDS}; PCMesh gpc{mat4(), vec4(0, 0, 0, 0)};
  auto drawClu = [&](int pass) {   // команды прохода pass (их записала видеокарта); без неё — все выбранные кластеры напрямую
    gpu::Desc ds[3] = {instD, cluIdD, s_boneD}; uint32_t lim = std::max<uint32_t>(gpu::props.limits.maxDrawIndirectCount, 1u);
    for (const CluReg& R : cluR) {
      gpu::bindPipe(c, gp[R.pipe]); gpu::bind(c, ds, 3); gpu::push(c, &gpc, sizeof(gpc));
      vkCmdBindVertexBuffers(c, 0, 1, &R.buf, &R.vOff); vkCmdBindIndexBuffer(c, R.buf, R.iOff, VK_INDEX_TYPE_UINT32);
      if (cluGPU) for (uint32_t o = 0; o < R.n; o += lim) vkCmdDrawIndexedIndirect(c, v->cluCmd[fiC].buf, ((VkDeviceSize)pass * cluC.size() + R.start + o) * 20, std::min(lim, R.n - o), 20);
      else for (uint32_t k = 0; k < R.n; k++) { const CluCand& g = cluC[R.start + k]; vkCmdDrawIndexed(c, g.d[1], 1, g.d[0], 0, g.d[2]); }
      s_stats.draws++;
    }
  };
  auto cluCull = [&](int pass, const mat4& cvp, gpu::Image& hz, bool hzOK) {   // видимость → команды прохода pass
    size_t N = cluC.size(); int hw = (W + HIZ_B - 1) / HIZ_B, hh = (H + HIZ_B - 1) / HIZ_B;
    gpu::bindPipe(c, pCluCull, true);
    gpu::Desc dc; dc.binding = 24; dc.buf = cluS.buf; dc.off = cluS.off; dc.range = N * sizeof(CluCand);
    gpu::Desc dm; dm.binding = 25; dm.buf = v->cluCmd[fiC].buf; dm.range = (VkDeviceSize)N * 40;
    gpu::Desc dt; dt.binding = 26; dt.buf = v->cluStat[fiC].buf; dt.range = 16;
    gpu::Desc ds[4] = {dc, dm, dt, T(7, hz, gpu::S_NEAREST_CLAMP)}; gpu::bind(c, ds, 4, true);
    struct { mat4 vp; int a[4], b[4]; } cp{cvp, {(int)N, pass, hzOK ? 1 : 0, HIZ_B}, {hw, hh, W, H}}; gpu::push(c, &cp, sizeof(cp));
    vkCmdDispatch(c, (uint32_t)((N + 63) / 64), 1, 1); gpu::memoryBarrier(c);
  };
  {
    items.clear(); fwd.clear();
    // видимость (пирамида и глубина прошлых кадров) — по всем ядрам; списки — по порядку
    static std::vector<uint8_t> vis; vis.assign(nd, 0); const bool hizOn = v->hizUse.valid;
    jobs::each(nd, 512, [&](size_t i) { const Lite& d = lite[i]; if (!s_cnt[i] || ((d.bits & L_BOX) && !boxInFrustum(fr, d.box, cam.ortho ? 4 : 5))) return;
      vis[i] = hizOn && boxDist(d.box, cam.pos) > 1.5f && hizOccluded(v, d.box) ? 1 : 2; });
    for (size_t i = 0; i < nd; i++) { if (vis[i] != 2) { if (vis[i] == 1) s_stats.occluded++; continue; } const Draw& d = draws[i];
      if (d.mat.flags & 16) { fwd.push_back({(uint32_t)i, d.box.valid() ? length((d.box.lo + d.box.hi) * .5f - cam.pos) : 0.f}); continue; }   // прозрачные — после освещения
      if (d.clu && !d.bones && !(d.mat.flags & 32) && !d.thinUnit) { cluIds.push_back((uint32_t)i); continue; }   // кластерные — ниже
      const MeshRef& mr = meshAt(i, d, lodOf[i], tmp); items.push_back({d.mat.doubleSided ? 1 : 0, mr.buf, mr.vOff, mr.iOff, mr.count, (uint32_t)i, boxDist(d.box, cam.pos)}); s_stats.tris += mr.count / 3; }
    s_stats.objects = (int)(items.size() + cluIds.size()); s_stats.cluObjects = (int)cluIds.size();
    if (!cluIds.empty()) {   // одинаковые сетки подряд (одна команда на сетку), внутри — от ближних к дальним
      std::sort(cluIds.begin(), cluIds.end(), [&](uint32_t a, uint32_t b) { const Draw &A = draws[a], &B = draws[b];
        if (A.buf != B.buf) return A.buf < B.buf; if (A.iOff != B.iOff) return A.iOff < B.iOff; if (A.vOff != B.vOff) return A.vOff < B.vOff;
        if (A.mat.doubleSided != B.mat.doubleSided) return B.mat.doubleSided; float da = boxDist(A.box, cam.pos), db = boxDist(B.box, cam.pos); return da != db ? da < db : a < b; });
      clu::View cv; cv.cam = cam.pos; cv.fwd = normalize(-vec3(F.invView.col(2))); cv.pxScale = pxScale; cv.tau = cluTau; cv.znear = cam.znear;
      cv.ortho = cam.ortho; cv.planes = fr.pl; cv.nPlanes = cam.ortho ? 4 : 5;
      for (uint32_t i : cluIds) {
        const Draw& d = draws[i]; cluHits.clear(); clu::select(*d.clu, d.M, cv, !d.mat.doubleSided, cluHits); if (cluHits.empty()) continue;
        int pipe = d.mat.doubleSided ? 1 : 0;
        if (cluR.empty() || cluR.back().buf != d.buf || cluR.back().iOff != d.iOff || cluR.back().vOff != d.vOff || cluR.back().pipe != pipe) cluR.push_back({d.buf, d.vOff, d.iOff, pipe, (uint32_t)cluC.size(), 0});
        bool moved = std::memcmp(&d.M, &d.prevM, sizeof(mat4)) != 0; float scp = moved ? clu::maxScale(d.prevM) : 0.f;
        const uint32_t mh = (uint32_t)((uintptr_t)d.clu >> 4) * 40503u;
        for (const clu::Hit& h : cluHits) { const clu::Cluster& C = d.clu->cl[h.id]; CluCand g; g.s = vec4(h.c, h.r);
          uint32_t code = 1 + (((uint32_t)h.id * 2654435761u ^ mh) >> 8) % 255;   // цвет в режиме «Кластеры» (постоянный у кластера)
          g.sp = moved ? vec4(xformPoint(d.prevM, C.c), C.r * scp) : g.s; g.d[0] = C.first; g.d[1] = C.count; g.d[2] = (uint32_t)cluC.size(); g.d[3] = i | code << 24;
          cluC.push_back(g); s_stats.cluCandTris += (int)(C.count / 3); }
        cluR.back().n = (uint32_t)cluC.size() - cluR.back().start;
      }
      const size_t cap = (size_t)65535 * 64;   // предел числа групп одного запуска
      if (cluC.size() > cap) { cluC.resize(cap); while (!cluR.empty() && cluR.back().start >= cap) cluR.pop_back();
        if (!cluR.empty()) cluR.back().n = std::min<uint32_t>(cluR.back().n, (uint32_t)(cap - cluR.back().start)); }
      s_stats.cluCand = (int)cluC.size(); s_stats.tris += s_stats.cluCandTris;
    }
    if (!cluC.empty()) {
      gpu::Slice is = gpu::scratch(cluC.size() * 4, 256); for (size_t k = 0; k < cluC.size(); k++) ((uint32_t*)is.ptr)[k] = cluC[k].d[3];   // экземпляр = номер кластера → объект и код
      cluIdD.buf = is.buf; cluIdD.off = is.off; cluIdD.range = cluC.size() * 4;
      cluGPU = s_cluGPU && pCluCull;
    }
    s_stats.cluGPU = cluGPU;
    if (cluGPU) {   // проход 0: по глубине прошлого кадра (с прошлыми матрицами объектов и камеры)
      size_t N = cluC.size(); cluS = gpu::scratch(N * sizeof(CluCand), 256); std::memcpy(cluS.ptr, cluC.data(), N * sizeof(CluCand));
      VkDeviceSize need = (VkDeviceSize)N * 40;
      if (v->cluCmd[fiC].size < need) { gpu::destroy(v->cluCmd[fiC]); v->cluCmd[fiC] = gpu::buffer(std::max<VkDeviceSize>(need + need / 2, 1 << 16), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, false, true); }
      if (!v->cluStat[fiC].buf) v->cluStat[fiC] = gpu::buffer(64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, true);
      if (v->cluStatOK[fiC] && v->cluStat[fiC].map) { const uint32_t* st = (const uint32_t*)v->cluStat[fiC].map; s_stats.cluDrawn = (int)(st[0] + st[2]); s_stats.cluTris = (int)(st[1] + st[3]); }
      vkCmdFillBuffer(c, v->cluStat[fiC].buf, 0, 16, 0); gpu::memoryBarrier(c); v->cluStatOK[fiC] = true;
      int hp = v->hizCur ^ 1; bool prevOK = v->hizPrevOK && v->hizPW == W && v->hizPH == H && !v->reset && v->hiz[hp].img;
      gpu::Image& hz = prevOK ? v->hiz[hp] : vsmDummy; gpu::transition(c, hz, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      cluCull(0, prevOK ? v->hizPrevVP : vpNJ, hz, prevOK);
    }
    VkClearValue z{}; gpu::Att a0{&v->alb, -1, true, z}, a1{&v->nrm, -1, true, z}, a2{&v->vel, -1, true, z}, a3{&v->em, -1, true, z};
    gpu::Att da{&v->depth, -1, true}; da.cv.depthStencil = {0.f, 0};
    if (pk) { gpu::Att ap{&v->pickImg, -1, true, z}; gpu::beginPass(c, {a0, a1, a2, a3, ap}, &da, W, H); }
    else gpu::beginPass(c, {a0, a1, a2, a3}, &da, W, H);
    s_stats.draws = drawItems(c, items, gp, instD, gpc);
    if (!cluC.empty()) drawClu(0);
    for (auto& ed : emList) {   // частицы-сетки: экземпляры — живые частицы (их число записала видеокарта)
      const Emitter& e = *ed.e; VkPipeline pp = pk ? pPartMeshPick : pPartMesh;
      if (e.mode < 2 || !ed.visible || !e.mesh.count || e.draw < 0 || !pp) continue;
      gpu::bindPipe(c, pp); gpu::Desc ds[4] = {instD, ed.pd, bufD(30, ed.g->parts), bufD(31, ed.g->alive)}; gpu::bind(c, ds, 4); gpu::push(c, &gpc, sizeof(gpc));
      vkCmdBindVertexBuffers(c, 0, 1, &e.mesh.buf, &e.mesh.vOff); vkCmdBindIndexBuffer(c, e.mesh.buf, e.mesh.iOff, VK_INDEX_TYPE_UINT32);
      vkCmdDrawIndexedIndirect(c, ed.g->args.buf, 16, 1, 20); s_stats.draws++;
    }
    gpu::endPass(c);
  }
  // иерархическая глубина этого кадра: отсечение объектов на процессоре (буфер читается через FRAMES кадров) и кластеров на видеокарте
  if (s_occlusion || cluGPU) {
    int fi = gpu::frame(); int hw = (W + HIZ_B - 1) / HIZ_B, hh = (H + HIZ_B - 1) / HIZ_B;
    gpu::Image& hz = v->hiz[v->hizCur];
    if (!hz.img || (int)hz.w != hw || (int)hz.h != hh) { gpu::destroy(hz); hz = gpu::image(hw, hh, VK_FORMAT_R32_SFLOAT, U_RT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT); }
    struct { int b[4]; } hp{{HIZ_B, HIZ_B, W, H}};
    fsPass(c, hz, pHiZ, {T(7, v->depth, gpu::S_NEAREST_CLAMP)}, &hp, sizeof(hp));
    if (cluGPU) {   // проход 1: отброшенные по прошлому кадру — по глубине этого; видимые дорисовываются в тот же G-буфер
      gpu::transition(c, hz, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      cluCull(1, vpNJ, hz, true);
      { VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}; b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT; b.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT; b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;   // счётчики читаются процессором через FRAMES кадров
        VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; di.memoryBarrierCount = 1; di.pMemoryBarriers = &b; vkCmdPipelineBarrier2(c, &di); }
      gpu::Att b0{&v->alb, -1, false}, b1{&v->nrm, -1, false}, b2{&v->vel, -1, false}, b3{&v->em, -1, false}, bd{&v->depth, -1, false};
      if (pk) { gpu::Att bp{&v->pickImg, -1, false}; gpu::beginPass(c, {b0, b1, b2, b3, bp}, &bd, W, H); }
      else gpu::beginPass(c, {b0, b1, b2, b3}, &bd, W, H);
      drawClu(1); gpu::endPass(c);
      fsPass(c, hz, pHiZ, {T(7, v->depth, gpu::S_NEAREST_CLAMP)}, &hp, sizeof(hp));   // глубина — уже с дорисованным
    }
    if (s_occlusion) {
      VkDeviceSize need = (VkDeviceSize)hw * hh * 4;
      if (v->hizBuf[fi].size < need) { gpu::destroy(v->hizBuf[fi]); v->hizBuf[fi] = gpu::buffer(need, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, true); }
      gpu::transition(c, hz, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
      VkBufferImageCopy bc{}; bc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; bc.imageExtent = {(uint32_t)hw, (uint32_t)hh, 1};
      vkCmdCopyImageToBuffer(c, hz.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, v->hizBuf[fi].buf, 1, &bc);
      { VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}; b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT; b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT; b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; di.memoryBarrierCount = 1; di.pMemoryBarriers = &b; vkCmdPipelineBarrier2(c, &di); }
      auto& hm = v->hizMeta[fi]; hm.vp = vpNJ; hm.w = hw; hm.h = hh; hm.rw = W; hm.rh = H; hm.valid = true;
    }
    v->hizPrevOK = true; v->hizPW = W; v->hizPH = H; v->hizPrevVP = vpNJ; v->hizCur ^= 1;   // для следующего кадра это «прошлая» глубина
  } else v->hizPrevOK = false;
  // виртуальные тени: какие страницы нужны пикселям этого кадра → буфер процессора (прочитается через FRAMES кадров)
  if (vsmOn) {
    int fi = gpu::frame(); const uint32_t RQ = VSM_NL * VSM_W * 4;
    vkCmdFillBuffer(c, v->vsmReq.buf, 0, RQ, 0); gpu::memoryBarrier(c);
    for (gpu::Image* im : {&v->depth, &v->nrm, &v->em}) gpu::transition(c, *im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    gpu::bindPipe(c, pVsmMark, true);
    gpu::Desc rq; rq.binding = 31; rq.buf = v->vsmReq.buf; rq.range = RQ;
    gpu::Desc mds[] = {T(5, v->nrm, gpu::S_NEAREST_CLAMP), T(6, v->em, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP), rq}; gpu::bind(c, mds, 4, true);
    int o = (int)(v->frame & 3); int mpc[4] = {o & 1, o >> 1, W, H}; gpu::push(c, mpc, 16);
    vkCmdDispatch(c, ((W + 1) / 2 + 7) / 8, ((H + 1) / 2 + 7) / 8, 1);
    gpu::memoryBarrier(c);
    VkBufferCopy bc{0, 0, RQ}; vkCmdCopyBuffer(c, v->vsmReq.buf, v->vsmHost[fi].buf, 1, &bc);
    { VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}; b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT; b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
      b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT; b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
      VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; di.memoryBarrierCount = 1; di.pMemoryBarriers = &b; vkCmdPipelineBarrier2(c, &di); }
    VsmMeta& mt = v->vsmMeta[fi]; std::memcpy(mt.win, vsmWin, sizeof(vsmWin)); mt.lsig = vsmLSig; mt.valid = true;
  }
  gpu::gpuMark(c, "gbuffer");
  gpu::Image& prevTAA = v->taa[v->cur ^ 1]; gpu::Image& curTAA = v->taa[v->cur];
  if (v->reset) { gpu::clearColor(c, prevTAA, {0, 0, 0, 1}); }
  // ---- огни для шейдеров (освещение, лучи, туман): params.w — место в атласе теней; −0.5 — тень есть, но без атласа (лучами), −1 — без тени ----
  gpu::Slice ls = gpu::scratch(std::max<size_t>(nl, 1) * sizeof(GLight), 256);
  for (size_t i = 0; i < nl; i++) { const Light& L = lights[i]; GLight g;
    g.posRange = vec4(L.pos, std::max(lightReach(L), .01f)); g.color = vec4(L.color * (L.energy * PI), std::max(L.shadowBias, 0.f));
    float outer = std::cos(std::min(L.angle, 89.9f) * PI / 180.f), inner = std::cos(std::min(L.angle, 89.9f) * PI / 180.f * (1.f - std::min(L.angleAtt, 1.f) * .5f));
    vec3 dir = normalize(L.dir);
    g.dirCos = vec4(dir, outer); g.params = {inner, (float)L.type, L.godotFalloff ? std::max(L.atten, .001f) : 0.f, lslot[i] >= 0 ? (float)lslot[i] : (L.shadow ? -.5f : -1.f)};
    g.axX = vec4(0, 0, 0, std::max(L.size, 0.f)); g.axY = vec4(0, 0, 0, 0);
    if (L.type == 2) {   // полуоси; обход углов в шейдере — против часовой, если смотреть со стороны света: cross(Y, X) — туда, куда светит
      vec3 X = normalize(L.axisX) * (std::max(L.width, .01f) * .5f), Y = normalize(L.axisY) * (std::max(L.height, .01f) * .5f);
      if (dot(cross(Y, X), dir) < 0) X = X * -1.f;
      g.axX = vec4(X, std::max(L.size, 0.f)); g.axY = vec4(Y, L.twoSided ? 1.f : 0.f);
    }
    std::memcpy(ls.ptr + i * sizeof(GLight), &g, sizeof(g)); }
  gpu::Desc ld; ld.binding = 26; ld.buf = ls.buf; ld.off = ls.off; ld.range = std::max<size_t>(nl, 1) * sizeof(GLight);
  // ---- непрямой свет и AO лучами (половинное разрешение): один луч на пиксель, накопление по кадрам (история — без размытия),
  //      затем двустороннее размытие по глубине: AO → ao[0] (g — глубина), свет → gi[0] (a — доля видимого неба) ----
  const bool rtReset = v->reset || !v->rtValid || v->frame > v->rtSeen + 1;   // лучи были выключены — история устарела
  const int rtC = v->rtCur, rtP = v->rtCur ^ 1;
  gpu::Desc rcD; rcD.binding = 30;
  if (rtFx) {
    int hw = (int)v->ao[0].w, hh = (int)v->ao[0].h;
    for (int i = 0; i < 2; i++) if (!v->rtAO[i].img) {
      v->rtAO[i] = gpu::image(hw, hh, F_HDR, U_RT); v->rtGI[i] = gpu::image(hw, hh, F_HDR, U_RT); v->rtRefl[i] = gpu::image(hw, hh, F_HDR, U_RT); v->rtAux[i] = gpu::image(hw, hh, F_HDR, U_RT); v->reflTmp[i] = gpu::image(hw, hh, F_HDR, U_RT); }
    // мировой кэш света: обновить ячейки, которые читали последние кадры
    VkPipeline prc = swMode ? pRCSW : pRC; const bool rcOn = s_tune.rcOn && !s_tune.rtReference && prc && gpu::fragStores; uint32_t cells = 1; while (cells < (uint32_t)std::max(s_tune.rcCells, 1024)) cells <<= 1; if (!rcOn) cells = 1;
    if (!v->rcBuf.buf || v->rcBuf.size != (VkDeviceSize)cells * 48) { gpu::destroy(v->rcBuf); v->rcBuf = gpu::buffer((VkDeviceSize)cells * 48, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false); v->rcFresh = true; }
    if (v->rcFresh || v->reset) { vkCmdFillBuffer(c, v->rcBuf.buf, v->rcBuf.off, (VkDeviceSize)cells * 48, 0); gpu::memoryBarrier(c); v->rcFresh = false; }
    rcD.buf = v->rcBuf.buf; rcD.off = v->rcBuf.off; rcD.range = (VkDeviceSize)cells * 48;
    if (rcOn) {
      uint64_t sig = hashWords(ls.ptr, std::max<size_t>(nl, 1) * sizeof(GLight), 0x51u); sig = hashWords(&F.sunDir, 32, sig); // свет изменился — ячейки забывают старое быстрее; в сцене лучей стало намного больше или меньше предметов — сразу
      float cap = 255; if (sig != v->rcSig) { v->rcSig = sig; cap = 6; } const float ni = (float)s_stats.rtInstances + 1.f, oi = (float)v->rcScene;
      if (ni != oi) { v->rcScene = (size_t)ni; if (ni > oi * 1.25f || ni < oi * .8f) v->rcHold = 3; else cap = std::min(cap, 16.f); } if (v->rcHold) { v->rcHold--; cap = 0; }
      F.tune.y = std::max(s_tune.rcCell, .02f); F.tune.w = (float)std::min(std::max(s_tune.rcHistory, 1), 250);
      // бюджет: просят больше — каждая ячейка обновляется реже (сколько просили — видно через FRAMES кадров)
      const int fi = gpu::frame(); gpu::Buffer& sb = v->rcStat[fi]; if (!sb.buf) sb = gpu::buffer(16, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, true);
      if (v->rcStatOK[fi]) { const float want = (float)*(const uint32_t*)sb.map, have = std::max(hw * hh * s_tune.rcBudget, 512.f); v->rcShare = std::min(std::max(have / std::max(want, 1.f), .02f), 1.f); }
      struct { float cap, maxDist, share, p1; } rcp{cap, F.rt.w, v->rcShare, 0}; gpu::transition(c, envCube, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      gpu::bindPipe(c, prc, true); gpu::bind(c, {T(10, envCube), ld, rtAS, rtTab, rtBot, rcD}, true); gpu::push(c, &rcp, sizeof rcp); vkCmdDispatch(c, cells / 64, 1, 1); gpu::memoryBarrier(c);
      VkBufferCopy cc{v->rcBuf.off + 28, sb.off, 4}; vkCmdCopyBuffer(c, v->rcBuf.buf, sb.buf, 1, &cc); vkCmdFillBuffer(c, v->rcBuf.buf, v->rcBuf.off, 48, 0); gpu::memoryBarrier(c); v->rcStatOK[fi] = true; gpu::gpuMark(c, "лучи: кэш света");
    }
    if (s_tune.rtReference) { F.tune.y = -1; F.tune.z = 4000; F.q1.x = 0; }
    struct { int reset; float maxDist, aoR, pad; } gpc{rtReset ? 1 : 0, F.rt.w, std::max(env.ssaoRadius * 1.5f, .5f), 0};
    gpu::Desc gds[] = {T(0, v->rtAO[rtP], gpu::S_NEAREST_CLAMP), T(1, v->rtGI[rtP]), T(2, v->vel, gpu::S_NEAREST_CLAMP), T(3, prevTAA), T(5, v->nrm, gpu::S_NEAREST_CLAMP),
                       T(7, v->depth, gpu::S_NEAREST_CLAMP), T(10, envCube), ld, rtAS, rtTab, rtBot, rcD};
    for (auto& d : gds) if (d.binding < 20 && d.im) gpu::transition(c, *d.im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    gpu::Att a0{&v->rtAO[rtC], -1, false}, a1{&v->rtGI[rtC], -1, false}; gpu::beginPass(c, {a0, a1}, nullptr, hw, hh);
    gpu::bindPipe(c, cRtGI); gpu::bind(c, gds, sizeof(gds) / sizeof(gds[0])); gpu::push(c, &gpc, sizeof(gpc)); gpu::fullscreen(c); gpu::endPass(c);
    gpu::gpuMark(c, "лучи: GI");
    // шумоподавление: проходы à-trous (шаг 1, 2, 4, 8…); итог — в ao[0], gi[0]
    const int np = s_tune.rtReference ? 0 : std::max(std::min(s_tune.denoisePasses, 5), 0), tot = std::max(np, 1);
    for (int i = 0; i < tot; i++) { const int d = (tot - 1 - i) & 1; gpu::Image &sg = i ? v->gi[d ^ 1] : v->rtGI[rtC], &sa = i ? v->ao[d ^ 1] : v->rtAO[rtC];
      struct { float step, ao, sharp, last; } pc4{(float)(np ? 1 << i : 0), i < 2 && np ? 1.f : 0.f, std::max(s_tune.denoiseSharp, .05f), 0};
      gpu::Desc ds[] = {T(0, sg, gpu::S_NEAREST_CLAMP), T(1, sa, gpu::S_NEAREST_CLAMP), T(2, v->rtAO[rtC], gpu::S_NEAREST_CLAMP), T(5, v->nrm, gpu::S_NEAREST_CLAMP)};
      for (auto& q : ds) gpu::transition(c, *q.im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      gpu::beginPass(c, {gpu::Att{&v->ao[d], -1, false}, gpu::Att{&v->gi[d], -1, false}}, nullptr, hw, hh); gpu::bindPipe(c, pAtrous); gpu::bind(c, ds, 4); gpu::push(c, &pc4, sizeof pc4); gpu::fullscreen(c); gpu::endPass(c); }
  } else
  // ---- SSAO (половинное разрешение) ----
  if (giOn) {   // AO и непрямой свет — один проход (две цели), потом размытие обоих по глубине
    gpu::Desc gds[] = {T(0, prevTAA), T(5, v->nrm, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP)};
    for (auto& d : gds) gpu::transition(c, *d.im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    gpu::Att a0{&v->ao[0], -1, false}, a1{&v->gi[0], -1, false}; gpu::beginPass(c, {a0, a1}, nullptr, v->ao[0].w, v->ao[0].h);
    gpu::bindPipe(c, pSSGI); gpu::bind(c, gds, 3); gpu::fullscreen(c); gpu::endPass(c);
    vec2 d1{1.f / v->ao[0].w, 0}, d2{0, 1.f / v->ao[0].h};
    fsPass(c, v->ao[1], pBlur, {T(0, v->ao[0], gpu::S_NEAREST_CLAMP)}, &d1, 8);
    fsPass(c, v->ao[0], pBlur, {T(0, v->ao[1], gpu::S_NEAREST_CLAMP)}, &d2, 8);
    fsPass(c, v->gi[1], pBlurGI, {T(0, v->gi[0]), T(1, v->ao[0], gpu::S_NEAREST_CLAMP)}, &d1, 8);
    fsPass(c, v->gi[0], pBlurGI, {T(0, v->gi[1]), T(1, v->ao[0], gpu::S_NEAREST_CLAMP)}, &d2, 8);
  } else if (env.ssao) {
    fsPass(c, v->ao[0], pSSAO, {T(5, v->nrm, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP)});
    vec2 d1{1.f / v->ao[0].w, 0}, d2{0, 1.f / v->ao[0].h};
    fsPass(c, v->ao[1], pBlur, {T(0, v->ao[0], gpu::S_NEAREST_CLAMP)}, &d1, 8);
    fsPass(c, v->ao[0], pBlur, {T(0, v->ao[1], gpu::S_NEAREST_CLAMP)}, &d2, 8);
  } else if (env.ssr || vxOn) fsPass(c, v->ao[0], pAODepth, {T(7, v->depth, gpu::S_NEAREST_CLAMP)});   // глубина для масштабирования отражений и GI
  else gpu::clearColor(c, v->ao[0], {1, 1, 1, 1});
  gpu::gpuMark(c, rtFx ? "лучи: размытие" : "ssao");
  // ---- отражения: лучами (половинное разрешение, накопление по кадрам; свет в точке попадания — и непрямой этого кадра) или SSR ----
  gpu::Image* reflP = &v->ssr;
  if (rtFx) {
    struct { int reset; float maxDist, p0, p1; } rpc{rtReset ? 1 : 0, s_tune.rtReflDist, 0, 0};
    gpu::Desc rds[] = {T(0, v->rtRefl[rtP], gpu::S_NEAREST_CLAMP), T(1, v->gi[0]), T(2, v->vel, gpu::S_NEAREST_CLAMP), T(3, v->ao[0], gpu::S_NEAREST_CLAMP), T(4, v->rtAux[rtP], gpu::S_NEAREST_CLAMP), T(5, v->nrm, gpu::S_NEAREST_CLAMP),
                       T(7, v->depth, gpu::S_NEAREST_CLAMP), T(10, envCube), ld, rtAS, rtTab, rtBot, rcD};
    for (auto& d : rds) if (d.binding < 20 && d.im) gpu::transition(c, *d.im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    gpu::beginPass(c, {gpu::Att{&v->rtRefl[rtC], -1, false}, gpu::Att{&v->rtAux[rtC], -1, false}}, nullptr, v->rtRefl[rtC].w, v->rtRefl[rtC].h);
    gpu::bindPipe(c, cRtRefl); gpu::bind(c, rds, sizeof(rds) / sizeof(rds[0])); gpu::push(c, &rpc, sizeof(rpc)); gpu::fullscreen(c); gpu::endPass(c);
    const int np = s_tune.rtReference ? 0 : std::min(std::max(s_tune.denoisePasses, 0), 4); reflP = &v->rtRefl[rtC];
    for (int i = 0; i < np; i++) { struct { float step, ao, sharp, last; } pc4{(float)(1 << i), 0, std::max(s_tune.denoiseSharp, .05f), 0}; gpu::Image& dst = v->reflTmp[i & 1];
      fsPass(c, dst, pAtrousRefl, {T(0, *reflP, gpu::S_NEAREST_CLAMP), T(2, v->rtAux[rtC], gpu::S_NEAREST_CLAMP), T(5, v->nrm, gpu::S_NEAREST_CLAMP)}, &pc4, sizeof pc4); reflP = &dst; }
    gpu::gpuMark(c, "лучи: отражения");
    v->rtSeen = v->frame; v->rtValid = true; v->rtCur ^= 1;   // эта пара — история следующего кадра
  } else {
    if (env.ssr && !v->reset) fsPass(c, v->ssr, pSSR, {T(0, prevTAA), T(5, v->nrm, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP)});
    else gpu::clearColor(c, v->ssr, {0, 0, 0, 0});
    gpu::gpuMark(c, "ssr");
  }
  gpu::Image& reflImg = *reflP;
  // ---- освещение: кластеры огней (плитки 32×32 пикселя × 16 срезов глубины) ----
  {
    // кластеры
    const int TS = std::min(std::max(s_tune.lightTile, 16), 128), NS = 16; int tX = (W + TS - 1) / TS, tY = (H + TS - 1) / TS; size_t nC = (size_t)tX * tY * NS;
    float czn = std::max(cam.znear, .05f), czf = 1000.f; float sScale = NS / std::log2(czf / czn), sBias = -std::log2(czn) * sScale;
    auto sliceOf = [&](float z) { return std::min(std::max((int)std::floor(std::log2(std::max(z, 1e-4f)) * sScale + sBias), 0), NS - 1); };
    static std::vector<uint32_t> ccount; ccount.assign(nC, 0);
    struct Rect { int li, x0, x1, y0, y1, s0, s1; }; static std::vector<Rect> rects; rects.clear();
    // шар лампы в одном срезе — круг поменьше: плитки берутся по нему, а не по коробке всего шара (меньше ламп на пиксель)
    auto addSlices = [&](const Rect& A, const vec3& vc, float r) {
      for (int sl = A.s0; sl <= A.s1; sl++) { Rect q = A; q.s0 = q.s1 = sl;
        if (!cam.ortho) { const float zc = -vc.z, za = sl ? std::exp2((sl - sBias) / sScale) * .999f : 0.f, zb = sl < NS - 1 ? std::exp2((sl + 1 - sBias) / sScale) * 1.001f : 1e9f;
          const float dz = std::max(0.f, std::max(za - zc, zc - zb)); if (dz >= r) continue; const float rr = std::sqrt(r * r - dz * dz), z0 = std::max(za, zc - r), z1 = std::min(zb, zc + r);
          if (z0 > cam.znear) { auto span = [&](float m, float o, float c0, int n, int px, int& lo, int& hi) {   // пределы круга на экране: у ближней и дальней границы среза
              float a0 = m * (c0 - rr), a1 = m * (c0 + rr); if (a0 > a1) std::swap(a0, a1); const float l = std::min(a0 / z0, a0 / z1) - o, h = std::max(a1 / z0, a1 / z1) - o;
              lo = std::max(lo, (int)std::floor((l * .5f + .5f) * px / TS)); hi = std::min(hi, (int)std::floor(std::min((h * .5f + .5f) * px / TS, (float)n))); };
            span(proj.m[0], proj.m[8], vc.x, tX, W, q.x0, q.x1); span(proj.m[5], proj.m[9], vc.y, tY, H, q.y0, q.y1); if (q.x0 > q.x1 || q.y0 > q.y1) continue; } }
        rects.push_back(q); } };
    for (size_t i = 0; i < nl; i++) { const Light& L = lights[i]; float r = std::max(lightReach(L), .01f);
      if (L.energy <= 0 || !fr.sphere(L.pos, r)) continue;
      vec3 vc = xformPoint(cam.view, L.pos); float zc = -vc.z;
      Rect R{(int)i, 0, tX - 1, 0, tY - 1, sliceOf(zc - r), sliceOf(zc + r)};
      if (cam.ortho || zc - r > cam.znear) {
        float mnx = 1e9f, mny = 1e9f, mxx = -1e9f, mxy = -1e9f;
        for (int k = 0; k < 8; k++) { vec4 q = proj * vec4(vc.x + (k & 1 ? r : -r), vc.y + (k & 2 ? r : -r), vc.z + (k & 4 ? r : -r), 1.f);
          float ix = q.x / q.w, iy = q.y / q.w; mnx = std::min(mnx, ix); mxx = std::max(mxx, ix); mny = std::min(mny, iy); mxy = std::max(mxy, iy); }
        R.x0 = std::max(0, (int)std::floor((mnx * .5f + .5f) * W / TS)); R.x1 = std::min(tX - 1, (int)std::floor((mxx * .5f + .5f) * W / TS));
        R.y0 = std::max(0, (int)std::floor((mny * .5f + .5f) * H / TS)); R.y1 = std::min(tY - 1, (int)std::floor((mxy * .5f + .5f) * H / TS));
        if (R.x0 > R.x1 || R.y0 > R.y1) continue;
      }
      addSlices(R, vc, r);
    }
    for (auto& R : rects) for (int y = R.y0; y <= R.y1; y++) for (int x = R.x0; x <= R.x1; x++) { uint32_t& n = ccount[((size_t)R.s0 * tY + y) * tX + x]; if (n < 255) n++; }
    size_t total = nC; for (size_t k = 0; k < nC; k++) total += ccount[k];
    gpu::Slice cs = gpu::scratch(total * 4, 256); uint32_t* cl = (uint32_t*)cs.ptr;
    { uint32_t off = (uint32_t)nC; for (size_t k = 0; k < nC; k++) { cl[k] = (off << 8) | ccount[k]; off += ccount[k]; ccount[k] = 0; } }
    for (auto& R : rects) for (int y = R.y0; y <= R.y1; y++) for (int x = R.x0; x <= R.x1; x++) {
      size_t k = ((size_t)R.s0 * tY + y) * tX + x; uint32_t h = cl[k]; if (ccount[k] < (h & 255u)) cl[(h >> 8) + ccount[k]++] = (uint32_t)R.li; }
    gpu::Desc cd; cd.binding = 27; cd.buf = cs.buf; cd.off = cs.off; cd.range = total * 4;
    F.cluster = {(float)tX, (float)tY, sScale, sBias};
    std::memcpy(gpu::frameSlot(slot), &F, sizeof(F));
    // матрицы граней атласа теней ламп
    gpu::Slice ms = gpu::scratch(PSLOTS * 6 * sizeof(mat4), 256);
    for (int sl = 0; sl < PSLOTS; sl++) for (int f = 0; f < 6; f++) std::memcpy(ms.ptr + (sl * 6 + f) * sizeof(mat4), &s_ps[sl].vp[f], sizeof(mat4));
    gpu::Desc md; md.binding = 24; md.buf = ms.buf; md.off = ms.off; md.range = PSLOTS * 6 * sizeof(mat4);
    // ---- объёмный GI: воксели сцены вокруг камеры → свет в вокселях (каждый кадр — ещё отскок) → конусы из пикселей ----
    if (vxOn) {
      if ((int)v->vxRad.h != VXR) { for (gpu::Image* im : {&v->vxAlb, &v->vxNrm, &v->vxEm, &v->vxRad}) gpu::destroy(*im);
        VkImageUsageFlags u = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        v->vxAlb = gpu::image3D(VXR, VXR, VXR * VXNL, VK_FORMAT_R8G8B8A8_UNORM, u); v->vxNrm = gpu::image3D(VXR, VXR, VXR * VXNL, VK_FORMAT_R32_UINT, u);   // маска граней
        v->vxEm = gpu::image3D(VXR, VXR, VXR * VXNL, F_HDR, u); v->vxRad = gpu::image3D(VXR * 6, VXR, VXR * VXNL, F_HDR, u, VXMIPS);   // 6 направлений — полосами по X
        for (gpu::Image* im : {&v->vxAlb, &v->vxNrm, &v->vxEm, &v->vxRad}) { gpu::clearColor(c, *im, {0, 0, 0, 0}); gpu::transition(c, *im, VK_IMAGE_LAYOUT_GENERAL); }
        v->vxValid = false;
      }
      if (!v->vxSh.img || (int)v->vxSh.w != VXSH) { gpu::destroy(v->vxSh); v->vxSh = gpu::image(VXSH, VXSH, F_D, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT); v->vxShSig = 0; }
      auto overlap = [](const AABB& a, const AABB& b) { return a.lo.x <= b.hi.x && a.hi.x >= b.lo.x && a.lo.y <= b.hi.y && a.hi.y >= b.lo.y && a.lo.z <= b.hi.z && a.hi.z >= b.lo.z; };
      auto levelBox = [&](int l, vec3 o) { float S = vxVs0 * (float)(1 << l) * VXR; AABB b; b.lo = o; b.hi = o + vec3(S, S, S); return b; };
      // что попадает в воксели: непрозрачное и неподвижное по форме (без скелетов, травы и смешивания)
      static std::vector<uint32_t> vxd; vxd.clear();
      for (size_t i = 0; i < nd; i++) { const Draw& d = draws[i]; if (!d.count || !d.box.valid() || d.bones || d.thinUnit || (d.mat.flags & 16)) continue; vxd.push_back((uint32_t)i); }
      uint64_t sig[VXNL];
      for (int l = 0; l < VXNL; l++) { AABB b = levelBox(l, vxWant[l]); uint64_t h = hashWords(&b, sizeof(AABB), 0x6a09e667u + l);
        for (uint32_t i : vxd) if (overlap(draws[i].box, b)) h = mix64(h, dHash[i]);
        sig[l] = h; }
      // перевокселизация: сначала все уровни, потом не больше одного за кадр (самый давний из изменившихся)
      int revox[VXNL]; int nRev = 0;
      if (!v->vxValid) { for (int l = 0; l < VXNL; l++) revox[nRev++] = l; }
      else { int best = -1; for (int l = 0; l < VXNL; l++) if (sig[l] != v->vxSig[l] && (best < 0 || v->vxDone[l] < v->vxDone[best])) best = l; if (best >= 0) revox[nRev++] = best; }
      for (int k = 0; k < nRev; k++) { int l = revox[k]; v->vxOrg[l] = vxWant[l]; v->vxSig[l] = sig[l]; v->vxDone[l] = v->frame; }
      v->vxValid = true;
      for (int l = 0; l < VXNL; l++) F.vxL[l] = vec4(v->vxOrg[l], vxVs0 * (float)(1 << l));
      F.vx = {(float)VXR, (float)VXNL, std::max(env.ssilIntensity, 0.f), 1.f};
      std::memcpy(gpu::frameSlot(slot), &F, sizeof(F));
      // тень солнца на весь объём (кэш по подписи, как у каскадов)
      AABB big = levelBox(VXNL - 1, v->vxOrg[VXNL - 1]); mat4 svp;
      if (sunShadows) {
        vec3 L = sun.dir; vec3 up = std::fabs(L.y) > .98f ? vec3(1, 0, 0) : vec3(0, 1, 0); mat4 lv = lookAt({0, 0, 0}, -L, up);
        float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
        for (int k = 0; k < 8; k++) { vec3 q3 = xformPoint(lv, vec3(k & 1 ? big.hi.x : big.lo.x, k & 2 ? big.hi.y : big.lo.y, k & 4 ? big.hi.z : big.lo.z));
          x0 = std::min(x0, q3.x); x1 = std::max(x1, q3.x); y0 = std::min(y0, q3.y); y1 = std::max(y1, q3.y); z0 = std::min(z0, -q3.z); z1 = std::max(z1, -q3.z); }
        svp = orthoZO(x0, x1, y0, y1, z0 - 300.f, z1 + 1.f) * lv;
        Frustum sf; sf.fromVP(svp); items.clear(); uint64_t ssig = hashWords(&svp, sizeof(mat4), 0x5eed5u); ssig = mix64(ssig, (uint64_t)(int64_t)(sun.bias * 1000.f));
        for (size_t i = 0; i < nd; i++) { const Draw& d = draws[i]; if (!casts(d) || !s_cnt[i] || d.bones || d.thinUnit) continue;
          if (d.box.valid() && !boxInFrustum(sf, d.box, 4)) continue;
          const MeshRef& mr = meshAt(i, d, d.clu ? lodTol(d, (x1 - x0) / VXSH) : std::min(1, d.nLod), tmp);
          items.push_back({shadowPipe(d), mr.buf, mr.vOff, mr.iOff, mr.count, (uint32_t)i, 0.f}); ssig = mix64(ssig, dHash[i] ^ ((uint64_t)mr.count << 20)); }
        if (ssig != v->vxShSig) {
          gpu::Att da{&v->vxSh, -1, true}; da.cv.depthStencil = {1.f, 0};
          gpu::beginPass(c, {}, &da, VXSH, VXSH); vkCmdSetDepthBias(c, 1.25f * sun.bias, 0.f, 1.75f * sun.bias);
          PCMesh pc{svp, vec4(0, 0, 0, 0)}; s_stats.shadowDraws += drawItems(c, items, shPipes, instD, pc);
          gpu::endPass(c); v->vxShSig = ssig;
        }
      }
      gpu::Desc sA, sN, sE; sA.binding = 20; sA.im = &v->vxAlb; sN.binding = 21; sN.im = &v->vxNrm; sE.binding = 22; sE.im = &v->vxEm;
      gpu::Desc vxs[3] = {sA, sN, sE};
      if (nRev) {
        gpu::memoryBarrier(c);   // прошлые чтения вокселей закончены
        gpu::bindPipe(c, pVxClear, true); gpu::bind(c, vxs, 3, true);
        for (int k = 0; k < nRev; k++) { int pc4[4] = {revox[k], VXR, 0, 0}; gpu::push(c, pc4, 16); vkCmdDispatch(c, VXR / 4, VXR / 4, VXR / 4); }
        gpu::memoryBarrier(c);
        VkPipeline vpipe[1] = {pVoxel};
        for (int k = 0; k < nRev; k++) {
          int l = revox[k]; AABB b = levelBox(l, v->vxOrg[l]); float S = b.hi.x - b.lo.x; vec3 cc = (b.lo + b.hi) * .5f;
          items.clear();
          for (uint32_t i : vxd) { const Draw& d = draws[i]; if (!overlap(d.box, b)) continue;
            const MeshRef& mr = meshAt(i, d, d.clu ? lodTol(d, S / VXR * .5f) : std::min(l >= 2 ? 2 : 1, d.nLod), tmp); items.push_back({0, mr.buf, mr.vOff, mr.iOff, mr.count, i, 0.f}); }
          s_stats.giVoxelized++;
          if (items.empty()) continue;
          // три проекции вдоль осей (без геометрического шейдера): каждый треугольник попадает хотя бы в одну почти без потерь
          for (int ax = 0; ax < 3; ax++) {
            mat4 m = mat4::zero(); float k2 = 2.f / S, k1 = 1.f / S;
            if (ax == 0) { m.m[8] = k2; m.m[12] = -cc.z * k2; m.m[5] = k2; m.m[13] = -cc.y * k2; m.m[2] = k1; m.m[14] = -b.lo.x * k1; }        // вдоль X
            else if (ax == 1) { m.m[0] = k2; m.m[12] = -cc.x * k2; m.m[9] = k2; m.m[13] = -cc.z * k2; m.m[6] = k1; m.m[14] = -b.lo.y * k1; }   // вдоль Y
            else { m.m[0] = k2; m.m[12] = -cc.x * k2; m.m[5] = k2; m.m[13] = -cc.y * k2; m.m[10] = k1; m.m[14] = -b.lo.z * k1; }                // вдоль Z
            m.m[15] = 1;
            gpu::beginPass(c, {}, nullptr, VXR * 2, VXR * 2);   // вдвое чаще вокселей: тонкие детали не теряются
            PCMesh pc{m, vec4((float)l, 0, 0, 0)}; drawItems(c, items, vpipe, instD, pc, vxs, 3);
            gpu::endPass(c);
          }
        }
      }
      // свет в вокселях: перевокселизированные уровни + по очереди остальные (на высоком — 2 уровня за кадр, на ультра — все)
      int budget = q >= 3 ? VXNL : q == 2 ? 2 : 1; bool inj[VXNL] = {};
      for (int t = 0; t < budget; t++) inj[(v->vxRR + t) % VXNL] = true;
      v->vxRR = (v->vxRR + budget) % VXNL;
      for (int k = 0; k < nRev; k++) inj[revox[k]] = true;
      static std::vector<uint32_t> vli; vli.clear();
      for (size_t i = 0; i < nl; i++) { const Light& L = lights[i]; if (L.energy <= 0 || L.range <= 0 || boxDist(big, L.pos) > lightReach(L)) continue; vli.push_back((uint32_t)i); }
      if (vli.size() > 64) { std::sort(vli.begin(), vli.end(), [&](uint32_t a, uint32_t b) { return length(lights[a].pos - cam.pos) < length(lights[b].pos - cam.pos); }); vli.resize(64); }
      gpu::Slice lis = gpu::scratch(std::max<size_t>(vli.size(), 1) * 4, 256); if (!vli.empty()) std::memcpy(lis.ptr, vli.data(), vli.size() * 4);
      gpu::Desc lld; lld.binding = 27; lld.buf = lis.buf; lld.off = lis.off; lld.range = std::max<size_t>(vli.size(), 1) * 4;
      gpu::Desc oR; oR.binding = 23; oR.im = &v->vxRad; oR.view = v->vxRad.layerViews[0];
      gpu::Desc radS; radS.binding = 0; radS.view = v->vxRad.view; radS.general = true;
      struct { mat4 vp; int p[4]; vec4 q; } ipc{sunShadows ? svp : mat4(), {0, VXR, (int)vli.size(), sunShadows ? 1 : 0}, {1.f / VXSH, 0, 0, 0}};
      gpu::memoryBarrier(c);
      gpu::bindPipe(c, pVxInject, true);
      { gpu::Desc ids[] = {sA, sN, sE, oR, radS, T(8, v->vxSh, gpu::S_SHADOW), T(10, envCube), T(15, pointShadow, gpu::S_SHADOW), ld, lld, md}; gpu::bind(c, ids, 11, true); }
      for (int l = 0; l < VXNL; l++) if (inj[l]) { ipc.p[0] = l; gpu::push(c, &ipc, sizeof(ipc)); vkCmdDispatch(c, VXR / 4, VXR / 4, VXR / 4); s_stats.giInjected++; }
      gpu::memoryBarrier(c);
      // мипы обновлённых уровней (2×2×2 → 1)
      gpu::bindPipe(c, pVxMip, true);
      for (int m = 1; m < VXMIPS; m++) {
        gpu::Desc sd, dd; sd.binding = 20; sd.im = &v->vxRad; sd.view = v->vxRad.layerViews[m - 1]; dd.binding = 21; dd.im = &v->vxRad; dd.view = v->vxRad.layerViews[m];
        gpu::Desc mds[] = {sd, dd}; gpu::bind(c, mds, 2, true); int S = VXR >> m;
        for (int l = 0; l < VXNL; l++) if (inj[l]) { int pc4[4] = {l, S, 0, 0}; gpu::push(c, pc4, 16); vkCmdDispatch(c, (S + 3) / 4, (S + 3) / 4, (S + 3) / 4); }
        gpu::memoryBarrier(c);
      }
      gpu::gpuMark(c, "GI воксели");
      fsPass(c, v->gi[0], pVxGI, {radS, T(5, v->nrm, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP), T(10, envCube)});
      gpu::gpuMark(c, "GI конусы");
    }
    // ---- объёмный туман: фроксели (свет солнца и ламп с тенями) → интеграл вдоль лучей ----
    gpu::Image* volImg = &volDummy;
    if (volOn) {
      int gx = (W + VTILE - 1) / VTILE, gy = (H + VTILE - 1) / VTILE;
      if (!v->volInt.img || (int)v->volInt.w != gx || (int)v->volInt.h != gy) {
        for (gpu::Image* im : {&v->vol[0], &v->vol[1], &v->volInt}) { gpu::destroy(*im); *im = gpu::image3D(gx, gy, VOLZ, F_HDR, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT); }
        v->volValid = false;
      }
      gpu::Image& vc = v->vol[v->volCur]; gpu::Image& vp0 = v->vol[v->volCur ^ 1];
      uint32_t fi = v->frame; float jz = halton((int)(fi % 16) + 1, 2), jx = halton((int)(fi % 16) + 1, 3) - .5f, jy = halton((int)(fi % 16) + 1, 5) - .5f;
      struct { int grid[4]; vec4 zp, jit; } vpc{{gx, gy, VOLZ, v->volValid && !v->reset ? 1 : 0}, {vzn, std::log2(vzf / vzn), (float)VTILE, 0}, {jz, jx, jy, 0}};
      gpu::Desc o; o.binding = 20; o.im = &vc;
      gpu::bindPipe(c, pVolInject, true);
      { gpu::Desc vds[] = {o, T(0, vp0), T(8, shadowMap, gpu::S_SHADOW), T(10, envCube), T(15, pointShadow, gpu::S_SHADOW), ld, cd, md}; gpu::bind(c, vds, 8, true); }
      gpu::push(c, &vpc, sizeof(vpc)); vkCmdDispatch(c, (gx + 7) / 8, (gy + 7) / 8, VOLZ);
      gpu::Desc o2; o2.binding = 20; o2.im = &v->volInt;
      gpu::bindPipe(c, pVolInt, true);
      { gpu::Desc vds[] = {o2, T(0, vc)}; gpu::bind(c, vds, 2, true); }
      gpu::push(c, &vpc, sizeof(vpc)); vkCmdDispatch(c, (gx + 7) / 8, (gy + 7) / 8, 1);
      v->volCur ^= 1; v->volValid = true; volImg = &v->volInt;
    } else v->volValid = false;
    if (volOn) gpu::gpuMark(c, "объёмный туман");
    std::vector<gpu::Desc> ds{T(4, v->alb, gpu::S_NEAREST_CLAMP), T(5, v->nrm, gpu::S_NEAREST_CLAMP), T(6, v->em, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP),
      T(8, shadowMap, gpu::S_SHADOW), T(9, shadowMap, gpu::S_NEAREST_CLAMP), T(10, envCube), T(11, v->ao[0]), T(12, reflImg), T(13, lutS, gpu::S_LINEAR_REPEAT), T(14, lutT),
      T(15, pointShadow, gpu::S_SHADOW), T(16, *volImg), T(17, cloudsOn ? cloudNoise : volDummy, gpu::S_LINEAR_REPEAT), T(18, cloudsOn ? v->cloud : lutM, gpu::S_LINEAR_REPEAT), T(19, giOn || vxOn || rtFx ? v->gi[0] : v->ssr), ld, cd, md,
      T(2, vsmOn ? v->vsmAtlas : vsmDummy, gpu::S_NEAREST_CLAMP), T(3, vsmOn ? v->vsmAtlas : vsmDummy, gpu::S_SHADOW), vsmT,
      T(0, F.vsmD.w > .5f ? v->vsmDyn : vsmDummy, gpu::S_SHADOW), T(1, F.vsmD.w > .5f ? v->vsmDyn : vsmDummy, gpu::S_NEAREST_CLAMP)};
    if (rtSh) { ds.push_back(rtAS); ds.push_back(rtTab); ds.push_back(rtBot); }   // тени (и всё остальное) лучами — вариант освещения с TLAS
    fsPassV(c, v->hdr, rtSh ? cLightRT : pLight, ds);
    gpu::gpuMark(c, "свет");
    // ---- прозрачные: от дальних к ближним, поверх освещённой картинки; фон для преломления — копия HDR с глубиной ----
    if (!fwd.empty()) {
      if (!v->fwdCopy.img || (int)v->fwdCopy.w != W || (int)v->fwdCopy.h != H) { gpu::destroy(v->fwdCopy); v->fwdCopy = gpu::image(W, H, F_HDR, U_RT); }
      fsPass(c, v->fwdCopy, pCopyD, {T(0, v->hdr), T(7, v->depth, gpu::S_NEAREST_CLAMP)});
      std::sort(fwd.begin(), fwd.end(), [](const Fwd& a, const Fwd& b) { return a.dist > b.dist; });
      gpu::Slice rs = gpu::scratch(fwd.size() * 4, 256); uint32_t* r = (uint32_t*)rs.ptr; for (size_t k = 0; k < fwd.size(); k++) r[k] = fwd[k].draw;
      gpu::Desc rd; rd.binding = 25; rd.buf = rs.buf; rd.off = rs.off; rd.range = fwd.size() * 4;
      gpu::Desc fds[] = {T(0, v->fwdCopy), T(8, shadowMap, gpu::S_SHADOW), T(9, shadowMap, gpu::S_NEAREST_CLAMP), T(10, envCube), T(16, *volImg), instD, rd, ld, cd, s_boneD};
      for (auto& d : fds) if (d.binding < 20 && d.im) gpu::transition(c, *d.im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      const bool fpk = pk && pFwdPick;   // прозрачные тоже выбираются мышью (номер — во вторую цель)
      gpu::Att a{&v->hdr, -1, false}; gpu::Att da{&v->depth, -1, false};
      if (fpk) { gpu::Att ap{&v->pickImg, -1, false}; gpu::beginPass(c, {a, ap}, &da, W, H); } else gpu::beginPass(c, {a}, &da, W, H);
      int cur = -1; PCMesh pc{mat4(), vec4(0, 0, 0, 0)};
      for (size_t k = 0; k < fwd.size(); k++) {
        const Draw& d = draws[fwd[k].draw]; int pi = d.mat.doubleSided ? 1 : 0; const MeshRef& mr = meshAt(fwd[k].draw, d, lodOf[fwd[k].draw], tmp);
        if (pi != cur) { gpu::bindPipe(c, fpk ? (pi ? pFwdDSPick : pFwdPick) : (pi ? pFwdDS : pFwd)); gpu::bind(c, fds, 10); gpu::push(c, &pc, sizeof(pc)); cur = pi; }
        vkCmdBindVertexBuffers(c, 0, 1, &mr.buf, &mr.vOff); vkCmdBindIndexBuffer(c, mr.buf, mr.iOff, VK_INDEX_TYPE_UINT32);
        vkCmdDrawIndexed(c, mr.count, 1, 0, 0, (uint32_t)k); s_stats.tris += mr.count / 3;
      }
      gpu::endPass(c); s_stats.transparent = (int)fwd.size(); s_stats.draws += (int)fwd.size();
      gpu::gpuMark(c, "прозрачные");
    }
  }
  // ---- частицы-спрайты: поверх освещённой картинки (до TAA и свечения), от дальних испускателей к ближним ----
  if (!emList.empty()) gpu::gpuMark(c, "освещение");
  {
    static std::vector<const EmDraw*> bb; bb.clear();
    for (auto& ed : emList) if (ed.e->mode < 2 && ed.visible) bb.push_back(&ed);
    if (!bb.empty() && pPartBB) {
      std::sort(bb.begin(), bb.end(), [](const EmDraw* a, const EmDraw* b) { return a->dist > b->dist; });
      gpu::Desc tx[3] = {T(7, v->depth, gpu::S_NEAREST_CLAMP), T(8, shadowMap, gpu::S_SHADOW), T(10, envCube)};
      for (auto& d : tx) gpu::transition(c, *d.im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
      gpu::Att a{&v->hdr, -1, false}; gpu::beginPass(c, {a}, nullptr, W, H);
      gpu::bindPipe(c, pPartBB);
      for (const EmDraw* ed : bb) {
        gpu::Desc ds[6] = {ed->pd, bufD(30, ed->g->parts), bufD(31, ed->g->alive), tx[0], tx[1], tx[2]}; gpu::bind(c, ds, 6);
        vkCmdDrawIndirect(c, ed->g->args.buf, 0, 1, 16); s_stats.draws++;
      }
      gpu::endPass(c); gpu::gpuMark(c, "частицы");
    }
  }
  if (emList.empty()) gpu::gpuMark(c, "освещение");
  // ---- выбор мышью: запрошенная область буфера номеров → память процессора (прочитается через FRAMES кадров) ----
  if (pk && v->pickWant) {
    int fi = gpu::frame();
    int x0 = std::min(std::max((int)std::floor(v->pu0 * W), 0), W - 1), y0 = std::min(std::max((int)std::floor(v->pv0 * H), 0), H - 1);
    int x1 = std::min(std::max((int)std::ceil(v->pu1 * W), x0 + 1), W), y1 = std::min(std::max((int)std::ceil(v->pv1 * H), y0 + 1), H);
    int pw = x1 - x0, ph = y1 - y0; VkDeviceSize need = (VkDeviceSize)pw * ph * 8;
    if (v->pickBuf[fi].size < need) { gpu::destroy(v->pickBuf[fi]); v->pickBuf[fi] = gpu::buffer(std::max<VkDeviceSize>(need, 64 * 1024), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, true); }
    gpu::transition(c, v->pickImg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy bc{}; bc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; bc.imageOffset = {x0, y0, 0}; bc.imageExtent = {(uint32_t)pw, (uint32_t)ph, 1};
    vkCmdCopyImageToBuffer(c, v->pickImg.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, v->pickBuf[fi].buf, 1, &bc);
    { VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}; b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT; b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
      b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT; b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
      VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; di.memoryBarrierCount = 1; di.pMemoryBarriers = &b; vkCmdPipelineBarrier2(c, &di); }
    auto& pm = v->pickMeta[fi]; pm.x = x0; pm.y = y0; pm.w = pw; pm.h = ph; pm.rw = W; pm.rh = H; pm.invVP = F.invViewProj; pm.tag = v->pickTag; pm.valid = true;
    v->pickWant = false;
  }
  // ---- TAA ----
  { struct { int reset; float hist; vec2 out; float clamp; } pc{v->reset || !s_tune.taaOn ? 1 : 0, s_tune.taaHistory, {(float)v->w, (float)v->h}, s_tune.taaClamp};
    fsPass(c, curTAA, pTAA, {T(0, v->hdr), T(1, prevTAA), T(2, v->vel, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP)}, &pc, sizeof(pc)); }
  gpu::gpuMark(c, "taa");
  // ---- глубина резкости (после TAA, в разрешении выхода) ----
  bool dofOn = env.dof && env.dofAperture > 0;
  if (dofOn) {
    if (!v->dofOut.img) v->dofOut = gpu::image(std::max(v->w / 2, 1), std::max(v->h / 2, 1), F_HDR, U_RT);   // половинное разрешение
    struct { float focus, amount, maxR, pad; vec2 texel; } dp{std::max(env.dofFocus, .05f), clampf(env.dofAperture, 0.f, 1.f), 14.f * v->h / 1080.f + 2.f, 0, {1.f / v->w, 1.f / v->h}};
    fsPass(c, v->dofOut, pDOF, {T(0, curTAA), T(7, v->depth, gpu::S_NEAREST_CLAMP)}, &dp, sizeof(dp));
    gpu::gpuMark(c, "глубина резкости");
  }
  // ---- автоэкспозиция ----
  gpu::Image& lumCur = v->lum[v->cur]; gpu::Image& lumPrev = v->lum[v->cur ^ 1];
  if (env.autoExposure) {
    fsPass(c, v->lumLog, pLumLog, {T(0, curTAA)}, nullptr, 0);
    gpu::genMips(c, v->lumLog); v->lumLog.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    struct { float dt; int reset; float mip, up, down, lo, hi; } pc{dt, v->reset ? 1 : 0, (float)(v->lumLog.mips - 1), s_tune.aeSpeedUp, s_tune.aeSpeedDown, s_tune.aeMin, std::max(s_tune.aeMax, s_tune.aeMin)};
    fsPass(c, lumCur, pLumAd, {T(0, v->lumLog), T(1, lumPrev)}, &pc, sizeof(pc));
  } else gpu::clearColor(c, lumCur, {0, 0, 0, 0});
  // ---- свечение ----
  const int nB = std::min(v->nBloom, std::max(s_tune.bloomLevels, 1));
  if (env.glow && nB > 0) {
    for (int i = 0; i < nB; i++) {
      gpu::Image& src = i == 0 ? curTAA : v->bloom[i - 1];
      // рассеяние: порога нет (ореол — у всего, но слабый), а «светлячки» гасятся мягче — иначе блики солнца на металле не дали бы ореола;
      // сложение — как раньше: порог и полное подавление (rad у первого уровня — сила подавления)
      struct { vec2 tx; int first; float rad; float thr; } pc{{1.f / src.w, 1.f / src.h}, i == 0 ? 1 : 0, env.glowMode == 0 ? std::max(env.exposure, .01f) / 16.f : 1.f, env.glowMode == 0 ? 0.f : env.glowThreshold};
      fsPass(c, v->bloom[i], pBDown, {T(0, src)}, &pc, sizeof(pc));
    }
    for (int i = nB - 1; i > 0; i--) {
      struct { vec2 tx; int first; float rad; float thr; } pc{{1.f / v->bloom[i].w, 1.f / v->bloom[i].h}, 0, 1, 0};
      fsPass(c, v->bloom[i - 1], pBUp, {T(0, v->bloom[i])}, &pc, sizeof(pc));
    }
  } else if (v->nBloom > 0) gpu::clearColor(c, v->bloom[0], {0, 0, 0, 0});
  gpu::gpuMark(c, "экспоз.+свечение");
  // ---- финал ----
  {
    bool glowOn = env.glow && nB > 0;
    struct { float bloomK, exposure, white; int tonemap; float bright, contrast, satur; int autoExp; float sharpen, vignette; vec2 texel; float chromatic, grain, motionBlur, dof, bloomMix, bloomNorm, mbN, mbMax, dither, gamma, cbK; int cb; } pc{
      glowOn && env.glowMode == 1 ? env.glowIntensity * .25f : 0.f, env.exposure, env.white, env.tonemap, (env.adjust ? env.bright : 1.f) * s_tune.brightness, (env.adjust ? env.contrast : 1.f) * s_tune.contrast, (env.adjust ? env.satur : 1.f) * s_tune.saturation,
      env.autoExposure ? 1 : 0, std::min(env.sharpen + (v->scale < .99f ? .4f * (1.f - v->scale) : 0.f), 1.f), std::max(env.vignette, 0.f), {1.f / v->w, 1.f / v->h}, std::max(env.chromatic, 0.f), std::max(env.grain, 0.f),
      v->reset ? 0.f : clampf(env.motionBlur, 0.f, 1.f), dofOn ? 1.f : 0.f,
      glowOn && env.glowMode == 0 ? clampf(env.glowIntensity * .05f, 0.f, .6f) : 0.f, glowOn ? 1.f / nB : 0.f,
      (float)s_tune.motionBlurSamples, s_tune.motionBlurMax, s_tune.dither ? 1.f : 0.f, 1.f / std::max(s_tune.gamma, .1f), s_tune.colorBlindK, s_tune.colorBlind};   // рассеяние: доля света в ореол; ореол — среднее уровней
    gpu::Image& bl = v->nBloom > 0 ? v->bloom[0] : v->ao[0];
    fsPass(c, v->out, pPost, {T(0, curTAA), T(4, dofOn ? v->dofOut : bl), T(1, bl), T(2, lumCur), T(3, v->vel, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP)}, &pc, sizeof(pc));
  }
  // ---- сетка редактора ----
  if (ov.grid) {
    struct { float plane; int axis; float step0, opacity; } pc{0, 0, 1, 1};
    fsPass(c, v->out, pGrid, {T(7, v->depth, gpu::S_NEAREST_CLAMP)}, &pc, sizeof(pc));
  }
  // ---- обводка выделенного и наведённого (редактор): сначала маска только этих объектов, без остальных (как CustomDepth в UE5),
  //      затем линия по её краю — поэтому у выделенного пола не обводятся стоящие на нём колонны и ящики ----
  if (pk && pOutline && pSelMask && nd) {
    items.clear();
    for (size_t i = 0; i < nd; i++) { const Draw& d = draws[i];
      if (!d.outline || !s_cnt[i] || (d.box.valid() && !boxInFrustum(fr, d.box, cam.ortho ? 4 : 5))) continue;
      const MeshRef& mr = meshAt(i, d, lodOf[i], tmp); items.push_back({0, mr.buf, mr.vOff, mr.iOff, mr.count, (uint32_t)i, 0.f}); }
    if (!items.empty()) {
      if (!v->selMask.img || (int)v->selMask.w != W || (int)v->selMask.h != H) {
        gpu::destroy(v->selMask); gpu::destroy(v->selDepth);
        v->selMask = gpu::image(W, H, F_SELM, U_RT); v->selDepth = gpu::image(W, H, F_D, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
      }
      gpu::Slice ss = gpu::scratch(nd * 4, 256); uint32_t* sp = (uint32_t*)ss.ptr; for (size_t i = 0; i < nd; i++) sp[i] = draws[i].outline;
      gpu::Desc sd; sd.binding = 26; sd.buf = ss.buf; sd.off = ss.off; sd.range = nd * 4;
      gpu::Att ma{&v->selMask, -1, true}; ma.cv.color = {{0, 0, 0, 0}};
      gpu::Att mda{&v->selDepth, -1, true}; mda.cv.depthStencil = {0.f, 0};
      gpu::beginPass(c, {ma}, &mda, W, H);
      VkPipeline selP[3] = {pSelMask, pSelMask, pSelMask}; PCMesh mpc{vpNJ, vec4(0, 0, 0, 0)};   // без дрожания TAA: линия не мерцает
      drawItems(c, items, selP, instD, mpc, &sd, 1);
      gpu::endPass(c);
      struct { vec4 cs, ch; vec2 texel; int count, pad; } opc{{1.f, .57f, .12f, 1.f}, {.82f, .9f, 1.f, .8f}, {1.f / W, 1.f / H}, (int)nd, 0};
      fsPass(c, v->out, pOutline, {T(0, v->selMask, gpu::S_NEAREST_CLAMP), T(1, v->selDepth, gpu::S_NEAREST_CLAMP), T(7, v->depth, gpu::S_NEAREST_CLAMP)}, &opc, sizeof(opc));
    }
  }
  gpu::gpuMark(c, "финал");
  gpu::transition(c, v->out, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  v->prevVP = vpNJ; v->hasPrev = true; v->reset = false; v->frame++; v->cur ^= 1;
  v->stats = s_stats;
}
}
