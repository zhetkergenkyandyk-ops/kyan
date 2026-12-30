#include "vk.h"
#include "../core/util.h"
#ifdef __ANDROID__
#include <android/native_window.h>
#include <vulkan/vulkan_android.h>
#include "../platform/app.h"
#else
#include <GLFW/glfw3.h>
#endif
#include <cstring>
#include <algorithm>
#include <map>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include "gen_spv.inc"
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#define VKF_DEF(n) PFN_##n n = nullptr;
VKF_GLOBAL(VKF_DEF) VKF_INSTANCE(VKF_DEF) VKF_DEVICE(VKF_DEF) VKF_RT(VKF_DEF)
PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr = nullptr;

namespace gpu {
VkInstance inst = VK_NULL_HANDLE; VkPhysicalDevice phys = VK_NULL_HANDLE; VkDevice dev = VK_NULL_HANDLE; VkQueue queue = VK_NULL_HANDLE; uint32_t qfam = 0;
VkPhysicalDeviceProperties props{}; bool rtSupported = false, fragStores = false, multiDraw = false, indepBlend = false; std::string deviceName;
VkSampler samplers[S_COUNT]{}; VkPipelineLayout layout = VK_NULL_HANDLE;
static VkSurfaceKHR s_surf = VK_NULL_HANDLE; static GLFWwindow* s_win = nullptr; static bool s_vsync = true;
static VkPresentModeKHR s_mode = VK_PRESENT_MODE_FIFO_KHR; static int s_modeLogged = -1;
// время процессора: ожидание за кадр (захват картинки, забор кадра в полёте, показ, ввод, ограничитель) и длина кадра
using Clk = std::chrono::steady_clock;
static double s_waitAcc = 0; static float s_waitLast = 0, s_frameLast = 0; static Clk::time_point s_lastEnd; static bool s_haveEnd = false;
static float s_hist[1024]; static int s_histN = 0, s_histHead = 0;   // время последних кадров (мс): 1% low, график
static inline double msSince(Clk::time_point t) { return std::chrono::duration<double, std::milli>(Clk::now() - t).count(); }
static VkSwapchainKHR s_sc = VK_NULL_HANDLE; static std::vector<VkImage> s_scImg; static VkFormat s_scFmt; static VkExtent2D s_scExt; static bool s_scDirty = false;
// встроенный Vulkan (программный lavapipe внутри APK): драйвер напрямую, без загрузчика и без поверхности окна;
// готовый кадр копируется в память и выводится процессором (на Android — в ANativeWindow)
int wantGpu = -1, queueDepth = FRAMES; bool preferIntegrated = false;
static bool s_cpu = false; static std::string s_driver; static Image s_cpuImg; static Buffer s_cpuBuf[FRAMES]; static uint32_t s_cpuW[FRAMES], s_cpuH[FRAMES]; static bool s_cpuPend[FRAMES];
static CpuPresentFn s_cpuFn = nullptr;
void setCpuPresent(CpuPresentFn fn) { s_cpuFn = fn; }
bool cpuMode() { return s_cpu; }
static VkDescriptorSetLayout s_set0L = VK_NULL_HANDLE, s_set1L = VK_NULL_HANDLE; static VkDescriptorPool s_pool = VK_NULL_HANDLE;
static VkPhysicalDeviceMemoryProperties s_mem{};
static bool s_int64 = false;

// ---------- память: блоки по типам; раздача с конца + список освобождённых кусков ----------
// (раньше раздача была только линейной: удалённые буферы/картинки навсегда занимали место в блоке)
struct Block { VkDeviceMemory mem; VkDeviceSize size, used; uint8_t* map; std::map<VkDeviceSize, VkDeviceSize> free; };   // free: начало → длина
static std::map<uint64_t, std::vector<Block>> s_blocks;   // ключ: тип памяти | (картинка << 32)
static void blockFree(Block& b, VkDeviceSize o, VkDeviceSize n) {
  if (!n) return;
  auto nx = b.free.lower_bound(o);
  if (nx != b.free.end() && o + n == nx->first) { n += nx->second; nx = b.free.erase(nx); }   // слить с соседом справа
  if (nx != b.free.begin()) { auto pv = std::prev(nx); if (pv->first + pv->second == o) { o = pv->first; n += pv->second; b.free.erase(pv); } }   // и слева
  if (o + n == b.used) b.used = o; else b.free[o] = n;   // кусок в конце — просто сдвигаем границу
}
static bool blockFit(Block& b, VkDeviceSize sz, VkDeviceSize al, VkDeviceSize& out) {
  for (auto it = b.free.begin(); it != b.free.end(); ++it) {
    VkDeviceSize s = it->first, e = s + it->second, o = (s + al - 1) / al * al;
    if (o + sz > e) continue;
    b.free.erase(it); if (o > s) b.free[s] = o - s; if (o + sz < e) b.free[o + sz] = e - (o + sz);
    out = o; return true;
  }
  VkDeviceSize o = (b.used + al - 1) / al * al; if (o + sz > b.size) return false;
  if (o > b.used) b.free[b.used] = o - b.used;   // зазор выравнивания — тоже в список
  b.used = o + sz; out = o; return true;
}
static void subFree(VkDeviceMemory mem, VkDeviceSize off, VkDeviceSize n) {
  for (auto& kv : s_blocks) for (auto& b : kv.second) if (b.mem == mem) { blockFree(b, off, n); return; }
}
static uint32_t memType(uint32_t bits, VkMemoryPropertyFlags want) {
  for (uint32_t i = 0; i < s_mem.memoryTypeCount; i++) if ((bits & (1u << i)) && (s_mem.memoryTypes[i].propertyFlags & want) == want) return i;
  return UINT32_MAX;
}
static VkDeviceMemory rawAlloc(VkDeviceSize n, uint32_t type, bool addr) {
  VkMemoryAllocateFlagsInfo fi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO}; fi.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
  VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.allocationSize = n; ai.memoryTypeIndex = type; if (addr) ai.pNext = &fi;
  VkDeviceMemory m = VK_NULL_HANDLE; if (vkAllocateMemory(dev, &ai, nullptr, &m) != VK_SUCCESS) { logf("Vulkan: нет памяти (%.1f МБ)", n / 1048576.0); return VK_NULL_HANDLE; }
  return m;
}
static bool subAlloc(VkMemoryRequirements rq, VkMemoryPropertyFlags want, bool image, VkDeviceMemory& mem, VkDeviceSize& off, uint8_t*& map) {
  uint32_t t = memType(rq.memoryTypeBits, want); if (t == UINT32_MAX && (want & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) t = memType(rq.memoryTypeBits, 0);
  if (t == UINT32_MAX) return false;
  bool host = (s_mem.memoryTypes[t].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0;
  auto& v = s_blocks[(uint64_t)t | ((uint64_t)image << 32)];
  VkDeviceSize al = std::max<VkDeviceSize>(rq.alignment, 256);
  for (auto& b : v) { VkDeviceSize o; if (blockFit(b, rq.size, al, o)) { mem = b.mem; off = o; map = b.map ? b.map + o : nullptr; return true; } }
  VkDeviceSize bs = std::max<VkDeviceSize>(host ? 64ull << 20 : 256ull << 20, rq.size);
  Block b{rawAlloc(bs, t, !image), bs, 0, nullptr, {}}; if (!b.mem) return false;
  if (host) vkMapMemory(dev, b.mem, 0, VK_WHOLE_SIZE, 0, (void**)&b.map);
  b.used = rq.size; v.push_back(b); mem = b.mem; off = 0; map = b.map; return true;
}

Buffer buffer(VkDeviceSize size, VkBufferUsageFlags usage, bool host, bool dedicated) {
  Buffer B; B.size = size;
  usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;   // TRANSFER_SRC: программные лучи копируют сетки на процессор
  VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; ci.size = std::max<VkDeviceSize>(size, 16); ci.usage = usage; ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  if (vkCreateBuffer(dev, &ci, nullptr, &B.buf) != VK_SUCCESS) { logf("Vulkan: буфер не создан"); return B; }
  VkMemoryRequirements rq; vkGetBufferMemoryRequirements(dev, B.buf, &rq);
  VkMemoryPropertyFlags want = host ? (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT) : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
  VkDeviceMemory mem; VkDeviceSize off = 0; uint8_t* map = nullptr;
  if (dedicated) { uint32_t t = memType(rq.memoryTypeBits, want); mem = t == UINT32_MAX ? VK_NULL_HANDLE : rawAlloc(rq.size, t, true); if (host && mem) vkMapMemory(dev, mem, 0, VK_WHOLE_SIZE, 0, (void**)&map); B.own = mem; }
  else if (!subAlloc(rq, want, false, mem, off, map)) { logf("Vulkan: память для буфера"); vkDestroyBuffer(dev, B.buf, nullptr); B.buf = VK_NULL_HANDLE; return B; }
  else { B.sub = mem; B.subOff = off; B.subSize = rq.size; }
  if (dedicated && !mem) { vkDestroyBuffer(dev, B.buf, nullptr); B.buf = VK_NULL_HANDLE; return B; }
  vkBindBufferMemory(dev, B.buf, mem, off); B.map = map;
  VkBufferDeviceAddressInfo ai{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO}; ai.buffer = B.buf; B.addr = vkGetBufferDeviceAddress(dev, &ai);
  return B;
}
// отложенное удаление (ресурс может ещё использоваться кадрами в полёте)
struct Dead { int frames; VkBuffer b; VkImage i; VkImageView v; std::vector<VkImageView> lv; VkDeviceMemory m; VkAccelerationStructureKHR as;
  VkDeviceMemory sub = VK_NULL_HANDLE; VkDeviceSize subOff = 0, subSize = 0; };   // sub — кусок общего блока: вернуть в блок
static std::vector<Dead> s_dead;
void destroy(Buffer& b) { if (!b.buf) return; s_dead.push_back({FRAMES + 1, b.buf, VK_NULL_HANDLE, VK_NULL_HANDLE, {}, b.own, VK_NULL_HANDLE, b.sub, b.subOff, b.subSize}); b = Buffer(); }
static bool isDepth(VkFormat f) { return f == VK_FORMAT_D32_SFLOAT || f == VK_FORMAT_D16_UNORM || f == VK_FORMAT_D24_UNORM_S8_UINT || f == VK_FORMAT_D32_SFLOAT_S8_UINT; }
Image image(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, uint32_t mips, uint32_t layers, bool cube) {
  Image I; I.w = w; I.h = h; I.fmt = fmt; I.mips = mips; I.layers = layers; I.cube = cube; I.depth = isDepth(fmt);
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; ci.imageType = VK_IMAGE_TYPE_2D; ci.format = fmt; ci.extent = {w, h, 1}; ci.mipLevels = mips; ci.arrayLayers = layers;
  ci.samples = VK_SAMPLE_COUNT_1_BIT; ci.tiling = VK_IMAGE_TILING_OPTIMAL; ci.usage = usage; ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED; if (cube) ci.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
  if (vkCreateImage(dev, &ci, nullptr, &I.img) != VK_SUCCESS) { logf("Vulkan: картинка %ux%u не создана", w, h); return I; }
  VkMemoryRequirements rq; vkGetImageMemoryRequirements(dev, I.img, &rq);
  bool rt = (usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT)) != 0;
  VkDeviceMemory mem; VkDeviceSize off = 0; uint8_t* map;
  if (rt) { mem = rawAlloc(rq.size, memType(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT), false); I.own = mem; }
  else if (!subAlloc(rq, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true, mem, off, map)) { vkDestroyImage(dev, I.img, nullptr); I.img = VK_NULL_HANDLE; return I; }
  else { I.sub = mem; I.subOff = off; I.subSize = rq.size; }
  if (!mem) { vkDestroyImage(dev, I.img, nullptr); I.img = VK_NULL_HANDLE; return I; }
  vkBindImageMemory(dev, I.img, mem, off);
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image = I.img; vi.format = fmt;
  vi.viewType = cube ? VK_IMAGE_VIEW_TYPE_CUBE : layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
  vi.subresourceRange = {(VkImageAspectFlags)(I.depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), 0, mips, 0, layers};
  vkCreateImageView(dev, &vi, nullptr, &I.view);
  if (layers > 1 && (usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)))
    for (uint32_t l = 0; l < layers; l++) { vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.subresourceRange = {vi.subresourceRange.aspectMask, 0, 1, l, 1}; VkImageView v; vkCreateImageView(dev, &vi, nullptr, &v); I.layerViews.push_back(v); }
  return I;
}
Image image3D(uint32_t w, uint32_t h, uint32_t d, VkFormat fmt, VkImageUsageFlags usage, uint32_t mips) {
  Image I; I.w = w; I.h = h; I.d = d; I.fmt = fmt; I.mips = std::max(mips, 1u);
  VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; ci.imageType = VK_IMAGE_TYPE_3D; ci.format = fmt; ci.extent = {w, h, d}; ci.mipLevels = I.mips; ci.arrayLayers = 1;
  ci.samples = VK_SAMPLE_COUNT_1_BIT; ci.tiling = VK_IMAGE_TILING_OPTIMAL; ci.usage = usage; ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
  if (vkCreateImage(dev, &ci, nullptr, &I.img) != VK_SUCCESS) { logf("Vulkan: 3D-картинка не создана"); return I; }
  VkMemoryRequirements rq; vkGetImageMemoryRequirements(dev, I.img, &rq);
  VkDeviceMemory mem = rawAlloc(rq.size, memType(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT), false); I.own = mem;
  if (!mem) { vkDestroyImage(dev, I.img, nullptr); I.img = VK_NULL_HANDLE; return I; }
  vkBindImageMemory(dev, I.img, mem, 0);
  VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image = I.img; vi.format = fmt; vi.viewType = VK_IMAGE_VIEW_TYPE_3D; vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, I.mips, 0, 1};
  vkCreateImageView(dev, &vi, nullptr, &I.view);
  if (I.mips > 1) for (uint32_t m = 0; m < I.mips; m++) { vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, m, 1, 0, 1}; VkImageView v; vkCreateImageView(dev, &vi, nullptr, &v); I.layerViews.push_back(v); }
  return I;
}
void destroy(Image& im) { if (!im.img) return; s_dead.push_back({FRAMES + 1, VK_NULL_HANDLE, im.img, im.view, im.layerViews, im.own, VK_NULL_HANDLE, im.sub, im.subOff, im.subSize}); im = Image(); }
static void reapDead(bool all) {
  for (size_t i = 0; i < s_dead.size(); i++) {
    if (!all && --s_dead[i].frames > 0) continue;
    auto& d = s_dead[i];
    if (d.as) vkDestroyAccelerationStructureKHR(dev, d.as, nullptr);
    if (d.b) vkDestroyBuffer(dev, d.b, nullptr); for (auto v : d.lv) vkDestroyImageView(dev, v, nullptr); if (d.v) vkDestroyImageView(dev, d.v, nullptr); if (d.i) vkDestroyImage(dev, d.i, nullptr);
    if (d.m) vkFreeMemory(dev, d.m, nullptr);
    if (d.sub) subFree(d.sub, d.subOff, d.subSize);
    s_dead.erase(s_dead.begin() + i); i--;
  }
}

// ---------- bindless ----------
static VkDescriptorSet s_set0[FRAMES][UBO_SLOTS]; static uint32_t s_nTex = 1; static Buffer s_ubo[FRAMES]; static std::vector<uint32_t> s_freeTex; static VkImageView s_whiteView = VK_NULL_HANDLE;
static bool s_hasAniso = false;
static VkSampler makeSampler(VkFilter f, VkSamplerAddressMode a, bool mip, bool cmp, float aniso) {
  VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; s.magFilter = s.minFilter = f; s.mipmapMode = f == VK_FILTER_LINEAR ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
  s.addressModeU = s.addressModeV = s.addressModeW = a; s.maxLod = mip ? VK_LOD_CLAMP_NONE : 0.f;
  if (aniso > 1 && s_hasAniso) { s.anisotropyEnable = VK_TRUE; s.maxAnisotropy = std::min(aniso, props.limits.maxSamplerAnisotropy); }
  if (cmp) { s.compareEnable = VK_TRUE; s.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL; s.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE; }
  VkSampler r; vkCreateSampler(dev, &s, nullptr, &r); return r;
}
static std::vector<std::pair<VkImageView, Samp>> s_texAt;   // что стоит на каждом номере: при смене фильтрации записывается заново
void setTex(uint32_t idx, VkImageView view, Samp s) {
  if (s_texAt.size() <= idx) s_texAt.resize(idx + 1, {VK_NULL_HANDLE, S_LINEAR_REPEAT}); s_texAt[idx] = {view, s};
  VkDescriptorImageInfo ii{samplers[s], view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  for (int f = 0; f < FRAMES * UBO_SLOTS; f++) { VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w.dstSet = s_set0[f / UBO_SLOTS][f % UBO_SLOTS]; w.dstBinding = 1; w.dstArrayElement = idx; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &ii; vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr); }
}
uint32_t addTex(VkImageView view, Samp s) {
  if (!s_freeTex.empty()) { uint32_t i = s_freeTex.back(); s_freeTex.pop_back(); setTex(i, view, s); return i; }
  if (s_nTex >= MAXTEX) { loge("Vulkan: bindless переполнен"); return 0; } uint32_t i = s_nTex++; setTex(i, view, s); return i; }
static int s_aniso = 16; static bool s_near = false; static void refilter(int n);
void setNearest(bool on) { if (on != s_near) { s_near = on; if (dev) refilter(s_aniso); } }
void setAnisotropy(int n) { n = std::min(std::max(n, 1), 16); if (n == s_aniso) return; s_aniso = n; if (dev) refilter(n); }
static void refilter(int n) {
  waitIdle(); vkDestroySampler(dev, samplers[S_LINEAR_REPEAT], nullptr); samplers[S_LINEAR_REPEAT] = makeSampler(s_near ? VK_FILTER_NEAREST : VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, true, false, s_near ? 1.f : (float)n);
  const auto at = s_texAt; for (uint32_t i = 0; i < MAXTEX; i++) { VkImageView w = i < at.size() && at[i].first ? at[i].first : s_whiteView; Samp q = i < at.size() ? at[i].second : S_LINEAR_REPEAT; if (q == S_LINEAR_REPEAT) setTex(i, w, q); }
}
uint32_t addTexRun(const std::vector<VkImageView>& views, Samp s) { const uint32_t n = (uint32_t)views.size(), a = s_nTex; if (a + n > MAXTEX) return 0; s_nTex += n; for (uint32_t i = 0; i < n; i++) setTex(a + i, views[i], s); return a; }
void freeTex(uint32_t idx) { if (idx == 0 || idx >= s_nTex) return; setTex(idx, s_whiteView, S_LINEAR_REPEAT); s_freeTex.push_back(idx); }

// ---------- кадр ----------
struct Frame { VkCommandPool pool; VkCommandBuffer cmd, xfer; VkFence fence; VkSemaphore acq; bool xferUsed; Buffer stage, scratch; VkDeviceSize stageUsed, scratchUsed;
  std::vector<Buffer> scratchOld; };   // scratchOld — прежние буферы кадра после роста (живут, пока кадр не завершён)
static VkBufferUsageFlags s_scratchUsage = 0;
static Frame s_f[FRAMES]; static int s_cur = 0; static uint32_t s_img = 0; static std::vector<VkSemaphore> s_done; static bool s_recording = false;
static VkCommandPool s_immPool; static VkCommandBuffer s_imm; static VkFence s_immFence;
// таймер GPU: метки времени на кадр (0 — начало, далее — после каждого прохода), читаются, когда кадр в этом слоте завершён
static const int MAXMARKS = 48; static VkQueryPool s_qp = VK_NULL_HANDLE; static bool s_tsOk = false;
static int s_nMarks[FRAMES] = {}; static const char* s_markNames[FRAMES][MAXMARKS]; static float s_gpuMs = 0; static std::vector<std::pair<const char*, float>> s_marks;
static const VkDeviceSize STAGE = 96ull << 20, SCRATCH = 48ull << 20;
int frame() { return s_cur; }
VkCommandBuffer cmd() { return s_f[s_cur].cmd; }
VkDescriptorSet frameSet() { return s_set0[s_cur][0]; }
Buffer& frameUBO() { return s_ubo[s_cur]; }
void* frameSlot(int slot) { return s_ubo[s_cur].map + (size_t)slot * UBO_SLOT; }
void bindFrameSlot(VkCommandBuffer c, int slot) {
  vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &s_set0[s_cur][slot], 0, nullptr);
  vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1, &s_set0[s_cur][slot], 0, nullptr); }
Slice scratch(VkDeviceSize n, VkDeviceSize align) {
  Frame& F = s_f[s_cur]; VkDeviceSize o = (F.scratchUsed + align - 1) / align * align;
  if (o + n > F.scratch.size) {   // не хватило: новый буфер вдвое больше, прежний доживает до конца кадра (на него уже ссылаются команды)
    VkDeviceSize sz = std::max(F.scratch.size * 2, n + align); F.scratchOld.push_back(F.scratch);
    F.scratch = buffer(sz, s_scratchUsage, true, true); o = 0; logf("Vulkan: буфер кадра увеличен до %zu МБ", (size_t)(sz >> 20));
  }
  F.scratchUsed = o + n; return {F.scratch.buf, o, F.scratch.map + o, F.scratch.addr + o};
}
void memoryBarrier(VkCommandBuffer c);
static void beginXfer() { Frame& F = s_f[s_cur]; if (F.xferUsed) return; VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT; vkBeginCommandBuffer(F.xfer, &bi); F.xferUsed = true;
  memoryBarrier(F.xfer); }   // прошлые кадры могли читать эти области (переиспользование слотов)
// отправить накопленные загрузки и дождаться (при переполнении буфера загрузки)
static void flushXfer() {
  Frame& F = s_f[s_cur]; if (!F.xferUsed) return;
  vkEndCommandBuffer(F.xfer);
  VkCommandBufferSubmitInfo cb{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO}; cb.commandBuffer = F.xfer;
  VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2}; si.commandBufferInfoCount = 1; si.pCommandBufferInfos = &cb;
  vkResetFences(dev, 1, &s_immFence); vkQueueSubmit2(queue, 1, &si, s_immFence); vkWaitForFences(dev, 1, &s_immFence, VK_TRUE, UINT64_MAX);
  vkResetCommandBuffer(F.xfer, 0); F.xferUsed = false; F.stageUsed = 0;
}
static VkDeviceSize stageAlloc(size_t n) {
  Frame& F = s_f[s_cur]; VkDeviceSize o = (F.stageUsed + 15) / 16 * 16;
  if (o + n > STAGE) { flushXfer(); o = 0; }
  if (n > STAGE) { logf("Vulkan: загрузка больше буфера (%zu)", n); return UINT64_MAX; }
  F.stageUsed = o + n; return o;
}
void upload(Buffer& dst, VkDeviceSize off, const void* data, size_t n) {
  if (!n) return;
  if (dst.map) { std::memcpy(dst.map + off, data, n); return; }
  // большие куски — по частям
  size_t done = 0;
  while (done < n) {
    size_t part = std::min<size_t>(n - done, STAGE / 2);
    VkDeviceSize o = stageAlloc(part); Frame& F = s_f[s_cur]; std::memcpy(F.stage.map + o, (const uint8_t*)data + done, part);
    beginXfer(); VkBufferCopy bc{o, off + done, part}; vkCmdCopyBuffer(F.xfer, F.stage.buf, dst.buf, 1, &bc);
    done += part;
  }
}
static VkImageAspectFlags aspectOf(const Image& im) { return im.depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT; }
static void barrierImg(VkCommandBuffer c, Image& im, VkImageLayout from, VkImageLayout to, int baseMip, int nMips, int baseLayer = 0, int nLayers = -1) {
  VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
  b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
  b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; b.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
  b.oldLayout = from; b.newLayout = to; b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = im.img;
  b.subresourceRange = {aspectOf(im), (uint32_t)baseMip, nMips < 0 ? VK_REMAINING_MIP_LEVELS : (uint32_t)nMips, (uint32_t)baseLayer, nLayers < 0 ? VK_REMAINING_ARRAY_LAYERS : (uint32_t)nLayers};
  VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; di.imageMemoryBarrierCount = 1; di.pImageMemoryBarriers = &b; vkCmdPipelineBarrier2(c, &di);
}
void transition(VkCommandBuffer c, Image& im, VkImageLayout to, int baseMip, int nMips) {
  if (im.layout == to && nMips < 0) return;
  barrierImg(c, im, im.layout, to, baseMip, nMips); if (nMips < 0) im.layout = to;
}
void memoryBarrier(VkCommandBuffer c) {
  VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}; b.srcStageMask = b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT; b.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
  VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; di.memoryBarrierCount = 1; di.pMemoryBarriers = &b; vkCmdPipelineBarrier2(c, &di);
}
static void genMipsCmd(VkCommandBuffer c, Image& im) {
  int w = im.w, h = im.h;
  for (uint32_t m = 1; m < im.mips; m++) {
    barrierImg(c, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m - 1, 1);
    VkImageBlit bl{}; bl.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m - 1, 0, im.layers}; bl.srcOffsets[1] = {w, h, 1};
    int nw = std::max(1, w / 2), nh = std::max(1, h / 2); bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, 0, im.layers}; bl.dstOffsets[1] = {nw, nh, 1};
    vkCmdBlitImage(c, im.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, im.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
    barrierImg(c, im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, m - 1, 1);
    w = nw; h = nh;
  }
  barrierImg(c, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, im.mips - 1, 1);
  im.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
}
void genMips(VkCommandBuffer c, Image& im) {
  if (im.mips <= 1) return;
  barrierImg(c, im, im.layout, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, -1); genMipsCmd(c, im);
}
void clearColor(VkCommandBuffer c, Image& im, vec4 v) {
  transition(c, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL); VkClearColorValue cv{}; cv.float32[0] = v.x; cv.float32[1] = v.y; cv.float32[2] = v.z; cv.float32[3] = v.w;
  VkImageSubresourceRange r{VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS}; vkCmdClearColorImage(c, im.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &cv, 1, &r);
}
// место для загрузки: в общем буфере кадра, а если кусок слишком большой (раньше — сбой/пустая текстура) — отдельный временный буфер
struct StageRef { VkBuffer buf; VkDeviceSize off; uint8_t* ptr; };
static StageRef stageGet(size_t n) {
  if (n <= STAGE / 2) { VkDeviceSize o = stageAlloc(n); Frame& F = s_f[s_cur]; return {F.stage.buf, o, F.stage.map + o}; }
  Buffer tmp = buffer(n, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, true);
  if (!tmp.buf || !tmp.map) { logf("Vulkan: нет памяти для загрузки (%.1f МБ)", n / 1048576.0); destroy(tmp); return {VK_NULL_HANDLE, 0, nullptr}; }
  StageRef r{tmp.buf, 0, tmp.map}; destroy(tmp); return r;   // удаление отложенное: буфер доживёт, пока кадр с этой загрузкой не завершится
}
void uploadImage(Image& im, const void* px, size_t n, bool genMips) {
  StageRef sr = stageGet(n); if (!sr.ptr) return; std::memcpy(sr.ptr, px, n);
  beginXfer(); Frame& F = s_f[s_cur];
  barrierImg(F.xfer, im, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, -1);
  VkBufferImageCopy bc{}; bc.bufferOffset = sr.off; bc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, im.layers}; bc.imageExtent = {im.w, im.h, im.d};
  vkCmdCopyBufferToImage(F.xfer, sr.buf, im.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bc);
  if (genMips && im.mips > 1) genMipsCmd(F.xfer, im);
  else { barrierImg(F.xfer, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, -1); im.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; }
}
void uploadImageMips(Image& im, const std::vector<std::pair<const void*, size_t>>& levels) {
  beginXfer(); Frame& F0 = s_f[s_cur];
  barrierImg(F0.xfer, im, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, -1);
  uint32_t w = im.w, h = im.h;
  for (size_t m = 0; m < levels.size(); m++) {
    StageRef sr = stageGet(levels[m].second); beginXfer(); Frame& F = s_f[s_cur];   // после сброса переполненного буфера раскладка картинки уже TRANSFER_DST
    if (sr.ptr) {
      std::memcpy(sr.ptr, levels[m].first, levels[m].second);
      VkBufferImageCopy bc{}; bc.bufferOffset = sr.off; bc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)m, 0, 1}; bc.imageExtent = {w, h, 1};
      vkCmdCopyBufferToImage(F.xfer, sr.buf, im.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bc);
    }
    w = std::max(1u, w / 2); h = std::max(1u, h / 2);
  }
  barrierImg(s_f[s_cur].xfer, im, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, -1); im.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
}

static void prepareSlot();
// размер буфера кадра окна (Android — размер ANativeWindow)
static void fbSize(int& w, int& h) {
#ifdef __ANDROID__
  if (s_cpu) { w = app::width; h = app::height; return; }   // размер кадра задаёт приложение (уменьшенный для программного рендера)
  ANativeWindow* nw = (ANativeWindow*)app::nativeWindow(); w = nw ? ANativeWindow_getWidth(nw) : 0; h = nw ? ANativeWindow_getHeight(nw) : 0;
#else
  glfwGetFramebufferSize(s_win, &w, &h);
#endif
}
static bool createSurface() {
#ifdef __ANDROID__
  auto cr = (PFN_vkCreateAndroidSurfaceKHR)vkGetInstanceProcAddr(inst, "vkCreateAndroidSurfaceKHR"); if (!cr || !app::nativeWindow()) return false;
  VkAndroidSurfaceCreateInfoKHR ci{VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR}; ci.window = (ANativeWindow*)app::nativeWindow();
  return cr(inst, &ci, nullptr, &s_surf) == VK_SUCCESS;
#else
  return glfwCreateWindowSurface(inst, s_win, nullptr, &s_surf) == VK_SUCCESS;
#endif
}
// ---------- swapchain ----------
static void createSwapchain() {
  if (s_cpu) {   // без swapchain: кадр нужного размера читается в память
    int fw, fh; fbSize(fw, fh); s_scExt = {(uint32_t)std::max(1, fw), (uint32_t)std::max(1, fh)}; s_scFmt = VK_FORMAT_R8G8B8A8_UNORM; s_scDirty = false;
    if (s_modeLogged != 1000) { s_modeLogged = 1000; logf("Vulkan: показ кадров — %s", presentName()); }
    return;
  }
  VkSurfaceCapabilitiesKHR caps; vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys, s_surf, &caps);
  int fw, fh; fbSize(fw, fh);
  VkExtent2D ext = caps.currentExtent.width != 0xFFFFFFFFu ? caps.currentExtent : VkExtent2D{(uint32_t)std::max(1, fw), (uint32_t)std::max(1, fh)};
  if (ext.width == 0 || ext.height == 0) ext = {(uint32_t)std::max(1, fw), (uint32_t)std::max(1, fh)};
#ifdef __ANDROID__
  // без поворота заранее: картинку поворачивает система, а размер — в текущей ориентации экрана
  if (caps.currentTransform & (VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR | VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR)) std::swap(ext.width, ext.height);
#endif
  uint32_t n = 0; vkGetPhysicalDeviceSurfaceFormatsKHR(phys, s_surf, &n, nullptr); std::vector<VkSurfaceFormatKHR> fmts(n); vkGetPhysicalDeviceSurfaceFormatsKHR(phys, s_surf, &n, fmts.data());
  VkSurfaceFormatKHR f = fmts[0]; for (auto& x : fmts) if (x.format == VK_FORMAT_B8G8R8A8_UNORM || x.format == VK_FORMAT_R8G8B8A8_UNORM) { f = x; break; }
  uint32_t pm = 0; vkGetPhysicalDeviceSurfacePresentModesKHR(phys, s_surf, &pm, nullptr); std::vector<VkPresentModeKHR> modes(pm); vkGetPhysicalDeviceSurfacePresentModesKHR(phys, s_surf, &pm, modes.data());
  // без синхронизации: MAILBOX — кадры без ограничения и без разрывов (показывается последний готовый), иначе IMMEDIATE
  VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
  if (!s_vsync) for (auto m : modes) { if (m == VK_PRESENT_MODE_MAILBOX_KHR) { mode = m; break; } if (m == VK_PRESENT_MODE_IMMEDIATE_KHR) mode = m; }
  s_mode = mode;
  if (s_modeLogged != (int)mode) { s_modeLogged = (int)mode; logf("Vulkan: показ кадров — %s", presentName()); }
  VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR}; ci.surface = s_surf; ci.minImageCount = std::max(caps.minImageCount, 3u); if (caps.maxImageCount) ci.minImageCount = std::min(ci.minImageCount, caps.maxImageCount);
  ci.imageFormat = f.format; ci.imageColorSpace = f.colorSpace; ci.imageExtent = ext; ci.imageArrayLayers = 1; ci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
  ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.preTransform = caps.currentTransform; ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
#ifdef __ANDROID__
  if (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) ci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
  if (!(caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR))
    for (auto a : {VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR, VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR, VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR}) if (caps.supportedCompositeAlpha & a) { ci.compositeAlpha = a; break; }
#endif
  ci.presentMode = mode; ci.clipped = VK_TRUE; ci.oldSwapchain = s_sc;
  VkSwapchainKHR sc; if (vkCreateSwapchainKHR(dev, &ci, nullptr, &sc) != VK_SUCCESS) { logf("Vulkan: swapchain не создан"); return; }
  if (s_sc) vkDestroySwapchainKHR(dev, s_sc, nullptr);
  s_sc = sc; s_scFmt = f.format; s_scExt = ext;
  vkGetSwapchainImagesKHR(dev, s_sc, &n, nullptr); s_scImg.resize(n); vkGetSwapchainImagesKHR(dev, s_sc, &n, s_scImg.data());
  for (auto s : s_done) vkDestroySemaphore(dev, s, nullptr); s_done.resize(n);
  VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; for (auto& s : s_done) vkCreateSemaphore(dev, &si, nullptr, &s);
  s_scDirty = false;
}
// Android: окно пересоздаётся после сворачивания — новая поверхность и swapchain
bool surfaceRecreate() {
  if (!dev) return false;
  if (s_cpu) { s_scDirty = true; return true; }
  vkDeviceWaitIdle(dev);
  if (s_sc) { vkDestroySwapchainKHR(dev, s_sc, nullptr); s_sc = VK_NULL_HANDLE; }
  if (s_surf) { vkDestroySurfaceKHR(inst, s_surf, nullptr); s_surf = VK_NULL_HANDLE; }
  if (!createSurface()) { logf("Vulkan: поверхность окна не создана"); return false; }
  VkBool32 ok = VK_FALSE; vkGetPhysicalDeviceSurfaceSupportKHR(phys, qfam, s_surf, &ok);
  createSwapchain(); return s_sc != VK_NULL_HANDLE;
}
void surfaceRelease() {   // и после неудачного init: окно освобождается, чтобы в него можно было рисовать процессором
  if (dev) { vkDeviceWaitIdle(dev); if (s_sc) { vkDestroySwapchainKHR(dev, s_sc, nullptr); s_sc = VK_NULL_HANDLE; } }
  if (s_surf && inst && vkDestroySurfaceKHR) { vkDestroySurfaceKHR(inst, s_surf, nullptr); s_surf = VK_NULL_HANDLE; }
}
void setVsync(bool on) { if (on != s_vsync) { s_vsync = on; s_scDirty = true; } }
bool vsyncOn() { return s_vsync; }
const char* presentName() {
  if (s_cpu) return "встроенный Vulkan: вывод через процессор";
  switch (s_mode) { case VK_PRESENT_MODE_MAILBOX_KHR: return "без ограничения (MAILBOX, без разрывов)"; case VK_PRESENT_MODE_IMMEDIATE_KHR: return "без ограничения (IMMEDIATE)";
    case VK_PRESENT_MODE_FIFO_RELAXED_KHR: return "вертикальная синхронизация (FIFO_RELAXED)"; default: return s_vsync ? "вертикальная синхронизация (FIFO)" : "вертикальная синхронизация (FIFO): других режимов нет"; }
}
void addWaitMs(double ms) { if (ms > 0) s_waitAcc += ms; }
float frameMs() { return s_frameLast; }
float waitMs() { return s_waitLast; }
float cpuMs() { return std::max(s_frameLast - s_waitLast, 0.f); }
bool resized(int& w, int& h) { w = (int)s_scExt.width; h = (int)s_scExt.height; return true; }

// ---------- инициализация ----------
static void* s_lib = nullptr;
static bool loadLoader() {
  if (!s_driver.empty()) {   // драйвер напрямую (интерфейс ICD), без загрузчика
#ifdef _WIN32
    s_lib = (void*)LoadLibraryA(s_driver.c_str()); if (!s_lib) { logf("Vulkan: драйвер %s не загружен", s_driver.c_str()); return false; }
    auto sym = [](const char* n) { return (void*)GetProcAddress((HMODULE)s_lib, n); };
#else
    s_lib = dlopen(s_driver.c_str(), RTLD_NOW | RTLD_LOCAL); if (!s_lib) { const char* e = dlerror(); logf("Vulkan: драйвер %s не загружен: %s", s_driver.c_str(), e ? e : "?"); return false; }
    auto sym = [](const char* n) { return dlsym(s_lib, n); };
#endif
    typedef VkResult(VKAPI_PTR * Neg)(uint32_t*);
    if (auto neg = (Neg)sym("vk_icdNegotiateLoaderICDInterfaceVersion")) { uint32_t v = 5; neg(&v); }
    vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)sym("vk_icdGetInstanceProcAddr");
    if (!vkGetInstanceProcAddr) vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)sym("vkGetInstanceProcAddr");
    if (!vkGetInstanceProcAddr) return false;
#define VKF_LG2(n) n = (PFN_##n)vkGetInstanceProcAddr(nullptr, #n);
    VKF_GLOBAL(VKF_LG2)
    return vkCreateInstance != nullptr;
  }
#ifdef _WIN32
  s_lib = (void*)LoadLibraryA("vulkan-1.dll"); if (!s_lib) return false;
  vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)(void*)GetProcAddress((HMODULE)s_lib, "vkGetInstanceProcAddr");
#else
  s_lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL); if (!s_lib) s_lib = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL); if (!s_lib) return false;
  vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)dlsym(s_lib, "vkGetInstanceProcAddr");
#endif
  if (!vkGetInstanceProcAddr) return false;
#define VKF_LG(n) n = (PFN_##n)vkGetInstanceProcAddr(nullptr, #n);
  VKF_GLOBAL(VKF_LG)
  return vkCreateInstance != nullptr;
}
static bool hasExt(const std::vector<VkExtensionProperties>& v, const char* n) { for (auto& e : v) if (!std::strcmp(e.extensionName, n)) return true; return false; }

// ---- кэш конвейеров на диске: со второго запуска шейдеры не компилируются заново (старт редактора и игры быстрее) ----
static VkPipelineCache s_pcache = VK_NULL_HANDLE; static int s_pcQuiet = -1, s_pipeN = 0; static double s_pipeMs = 0; static size_t s_pcLoaded = 0;
static std::string pcachePath() { return fs::join(fs::configDir(), "pipelines.bin"); }
static void pcacheLoad() {
  std::vector<uint8_t> data; VkPipelineCacheCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
  const char* off = getenv("QUANTA_NO_PCACHE");
  if (!(off && *off == '1') && fs::readBytes(pcachePath(), data) && data.size() >= 16 + VK_UUID_SIZE) {
    // заголовок: длина, версия, производитель, устройство, UUID — кэш другой видеокарты или драйвера не подаём (драйвер начнёт с нуля)
    uint32_t hl, ver, ven, did; std::memcpy(&hl, &data[0], 4); std::memcpy(&ver, &data[4], 4); std::memcpy(&ven, &data[8], 4); std::memcpy(&did, &data[12], 4);
    if (hl >= 16 + VK_UUID_SIZE && ver == VK_PIPELINE_CACHE_HEADER_VERSION_ONE && ven == props.vendorID && did == props.deviceID && !std::memcmp(&data[16], props.pipelineCacheUUID, VK_UUID_SIZE)) {
      ci.initialDataSize = data.size(); ci.pInitialData = data.data(); s_pcLoaded = data.size(); }
  }
  if (vkCreatePipelineCache(dev, &ci, nullptr, &s_pcache) != VK_SUCCESS) {
    ci.initialDataSize = 0; ci.pInitialData = nullptr; s_pcLoaded = 0; if (vkCreatePipelineCache(dev, &ci, nullptr, &s_pcache) != VK_SUCCESS) s_pcache = VK_NULL_HANDLE; }
}
void savePipelineCache() {
  if (!s_pcache || s_pcQuiet < 0) return;
  s_pcQuiet = -1;
  size_t n = 0; if (vkGetPipelineCacheData(dev, s_pcache, &n, nullptr) != VK_SUCCESS || !n) return;
  std::vector<uint8_t> d(n); if (vkGetPipelineCacheData(dev, s_pcache, &n, d.data()) != VK_SUCCESS) return;
  fs::mkdirs(fs::configDir()); std::string p = pcachePath(), tmp = p + ".tmp";
  if (fs::writeBytes(tmp, d.data(), n)) { std::remove(p.c_str()); if (std::rename(tmp.c_str(), p.c_str()) != 0) fs::writeBytes(p, d.data(), n); }
  static bool told = false;
  if (!told) { told = true; logf("Vulkan: конвейеров %d, создание %.0f мс%s; кэш конвейеров сохранён (%zu КБ)", s_pipeN, s_pipeMs, s_pcLoaded ? " (из кэша на диске)" : "", n / 1024); }
}
static double nowMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static bool initImpl();
// неудачная попытка: всё созданное — убрать, чтобы попробовать другой драйвер
static void initReset() {
  if (dev && vkDestroyDevice) vkDestroyDevice(dev, nullptr);
  if (s_surf && inst && vkDestroySurfaceKHR) vkDestroySurfaceKHR(inst, s_surf, nullptr);
  if (inst && vkDestroyInstance) vkDestroyInstance(inst, nullptr);
  dev = VK_NULL_HANDLE; s_surf = VK_NULL_HANDLE; inst = VK_NULL_HANDLE; phys = VK_NULL_HANDLE; queue = VK_NULL_HANDLE; s_sc = VK_NULL_HANDLE; s_scImg.clear(); s_done.clear();
  rtSupported = false; vkGetInstanceProcAddr = nullptr; s_lib = nullptr;   // библиотеку не выгружаем: её потоки могли остаться
}
bool init(GLFWwindow* win, bool vsync) {
  s_win = win; s_vsync = vsync;
  if (const char* d = getenv("QUANTA_VKDRIVER")) if (*d) { s_driver = d; s_cpu = true; }
  if (initImpl()) return true;
#ifdef __ANDROID__
  // на устройстве нет Vulkan 1.3 — встроенный программный Vulkan 1.3 (lavapipe) из APK
  if (!s_cpu && !getenv("QUANTA_NO_BUNDLED_VK")) {
    logf("Vulkan: системного Vulkan 1.3 нет — включаю встроенный (программный, на процессоре)");
    initReset(); s_driver = "libvulkan_lvp.so"; s_cpu = true;
    if (initImpl()) return true;
  }
#endif
  return false;
}
static bool initImpl() {
  if (!loadLoader()) { logf("Vulkan: загрузчик не найден — обновите драйвер видеокарты"); return false; }
  uint32_t ver = VK_API_VERSION_1_0; if (vkEnumerateInstanceVersion) vkEnumerateInstanceVersion(&ver);
  if (ver < VK_API_VERSION_1_3) { logf("Vulkan: нужна версия 1.3 (есть %u.%u)", VK_VERSION_MAJOR(ver), VK_VERSION_MINOR(ver)); return false; }
#ifdef __ANDROID__
  std::vector<const char*> exts{VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME};
#else
  uint32_t ne = 0; const char** ge = glfwGetRequiredInstanceExtensions(&ne); std::vector<const char*> exts(ge, ge + ne);
#endif
  if (s_cpu) exts.clear();   // без окна: поверхность не нужна
  std::vector<const char*> layers;
  if (getenv("QUANTA_VKVALID")) { uint32_t nl = 0; vkEnumerateInstanceLayerProperties(&nl, nullptr); std::vector<VkLayerProperties> L(nl); vkEnumerateInstanceLayerProperties(&nl, L.data());
    for (auto& l : L) if (!std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation")) layers.push_back("VK_LAYER_KHRONOS_validation");
    if (!layers.empty()) exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME); }
  VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO}; ai.pApplicationName = "Quanta"; ai.pEngineName = "Quanta Engine"; ai.apiVersion = VK_API_VERSION_1_3;
  VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ici.pApplicationInfo = &ai; ici.enabledExtensionCount = (uint32_t)exts.size(); ici.ppEnabledExtensionNames = exts.data();
  ici.enabledLayerCount = (uint32_t)layers.size(); ici.ppEnabledLayerNames = layers.data();
  if (vkCreateInstance(&ici, nullptr, &inst) != VK_SUCCESS) { logf("Vulkan: экземпляр не создан"); return false; }
#define VKF_LI(n) n = (PFN_##n)vkGetInstanceProcAddr(inst, #n);
  VKF_INSTANCE(VKF_LI)
  if (!layers.empty()) {   // отладка: сообщения слоя проверки → журнал
    auto cr = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(inst, "vkCreateDebugUtilsMessengerEXT");
    VkDebugUtilsMessengerCreateInfoEXT mi{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    mi.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    mi.pfnUserCallback = [](VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* d, void*) -> VkBool32 {
      static int n = 0; if (n++ < 400) logf("VK: %s", d->pMessage); return VK_FALSE; };
    VkDebugUtilsMessengerEXT m; if (cr) cr(inst, &mi, nullptr, &m);
  }
  if (!s_cpu && !createSurface()) { logf("Vulkan: поверхность окна не создана"); return false; }
  // выбор устройства: дискретное с 1.3 и нужными расширениями
  uint32_t nd = 0; vkEnumeratePhysicalDevices(inst, &nd, nullptr); std::vector<VkPhysicalDevice> devs(nd); vkEnumeratePhysicalDevices(inst, &nd, devs.data());
  int best = -1; int bestScore = -1;
  for (uint32_t i = 0; i < nd; i++) {
    VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(devs[i], &p); if (p.apiVersion < VK_API_VERSION_1_3) continue;
    uint32_t n = 0; vkEnumerateDeviceExtensionProperties(devs[i], nullptr, &n, nullptr); std::vector<VkExtensionProperties> e(n); vkEnumerateDeviceExtensionProperties(devs[i], nullptr, &n, e.data());
    if ((!s_cpu && !hasExt(e, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) || !hasExt(e, VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME)) continue;
    int sc = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1;
    if (hasExt(e, VK_KHR_RAY_QUERY_EXTENSION_NAME)) sc += 1;
    logf("Vulkan: видеокарта %u — %s%s", i, p.deviceName, p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? " (дискретная)" : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? " (встроенная)" : "");
    if (preferIntegrated && p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) sc += 10; if (wantGpu == (int)i) sc += 50;
    if (const char* g = getenv("QUANTA_GPU")) if (atoi(g) == (int)i) sc += 100;   // QUANTA_GPU=<номер> — выбрать видеокарту вручную
    if (sc > bestScore) { bestScore = sc; best = (int)i; }
  }
  if (best < 0) { logf("Vulkan: нет видеокарты с Vulkan 1.3"); return false; }
  phys = devs[best]; vkGetPhysicalDeviceProperties(phys, &props); deviceName = props.deviceName; vkGetPhysicalDeviceMemoryProperties(phys, &s_mem); logf("Vulkan: рисует %s", props.deviceName);
  uint32_t nq = 0; vkGetPhysicalDeviceQueueFamilyProperties(phys, &nq, nullptr); std::vector<VkQueueFamilyProperties> qf(nq); vkGetPhysicalDeviceQueueFamilyProperties(phys, &nq, qf.data());
  bool qok = false;
  for (uint32_t i = 0; i < nq; i++) { VkBool32 pres = s_cpu ? VK_TRUE : VK_FALSE; if (!s_cpu) vkGetPhysicalDeviceSurfaceSupportKHR(phys, i, s_surf, &pres); if ((qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && (qf[i].queueFlags & VK_QUEUE_COMPUTE_BIT) && pres) { qfam = i; qok = true; break; } }
  if (!qok) { logf("Vulkan: у видеокарты нет очереди «графика + вычисления + вывод в окно»"); return false; }
  uint32_t n = 0; vkEnumerateDeviceExtensionProperties(phys, nullptr, &n, nullptr); std::vector<VkExtensionProperties> e(n); vkEnumerateDeviceExtensionProperties(phys, nullptr, &n, e.data());
  // возможности
  VkPhysicalDeviceRayQueryFeaturesKHR rqf{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
  VkPhysicalDeviceAccelerationStructureFeaturesKHR asf{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR}; asf.pNext = &rqf;
  VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES}; f13.pNext = &asf;
  VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES}; f12.pNext = &f13;
  VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; f2.pNext = &f12;
  vkGetPhysicalDeviceFeatures2(phys, &f2);
  rtSupported = hasExt(e, VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) && hasExt(e, VK_KHR_RAY_QUERY_EXTENSION_NAME) && hasExt(e, VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME)
             && asf.accelerationStructure && rqf.rayQuery && f12.bufferDeviceAddress && f2.features.shaderInt64;
  if (getenv("QUANTA_NORT")) rtSupported = false;   // проверка запасного пути: как на видеокарте без лучей
  s_int64 = f2.features.shaderInt64;
  if (!f13.dynamicRendering || !f13.synchronization2 || !f12.bufferDeviceAddress || !f12.runtimeDescriptorArray || !f12.descriptorBindingPartiallyBound) { logf("Vulkan: устройство без нужных возможностей 1.3"); return false; }
  // включаем
  VkPhysicalDeviceRayQueryFeaturesKHR rqe{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR}; rqe.rayQuery = VK_TRUE;
  VkPhysicalDeviceAccelerationStructureFeaturesKHR ase{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR}; ase.accelerationStructure = VK_TRUE; ase.pNext = &rqe;
  VkPhysicalDeviceVulkan13Features e13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES}; e13.dynamicRendering = VK_TRUE; e13.synchronization2 = VK_TRUE; e13.maintenance4 = f13.maintenance4;
  if (rtSupported) e13.pNext = &ase;
  VkPhysicalDeviceVulkan12Features e12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES}; e12.pNext = &e13;
  e12.bufferDeviceAddress = VK_TRUE; e12.runtimeDescriptorArray = VK_TRUE; e12.descriptorBindingPartiallyBound = VK_TRUE; e12.shaderSampledImageArrayNonUniformIndexing = f12.shaderSampledImageArrayNonUniformIndexing;
  e12.descriptorBindingSampledImageUpdateAfterBind = f12.descriptorBindingSampledImageUpdateAfterBind; e12.descriptorBindingUpdateUnusedWhilePending = f12.descriptorBindingUpdateUnusedWhilePending;
  e12.descriptorIndexing = f12.descriptorIndexing; e12.scalarBlockLayout = f12.scalarBlockLayout; e12.hostQueryReset = f12.hostQueryReset;
  VkPhysicalDeviceFeatures2 e2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2}; e2.pNext = &e12;
  e2.features.samplerAnisotropy = f2.features.samplerAnisotropy; e2.features.shaderInt64 = f2.features.shaderInt64; e2.features.depthClamp = f2.features.depthClamp;
  e2.features.independentBlend = f2.features.independentBlend; e2.features.fragmentStoresAndAtomics = f2.features.fragmentStoresAndAtomics; e2.features.imageCubeArray = f2.features.imageCubeArray;
  fragStores = f2.features.fragmentStoresAndAtomics == VK_TRUE;
  indepBlend = f2.features.independentBlend == VK_TRUE;
  e2.features.multiDrawIndirect = f2.features.multiDrawIndirect; e2.features.drawIndirectFirstInstance = f2.features.drawIndirectFirstInstance;
  multiDraw = f2.features.multiDrawIndirect && f2.features.drawIndirectFirstInstance && !getenv("QUANTA_NOMDI");
  std::vector<const char*> dex{VK_KHR_SWAPCHAIN_EXTENSION_NAME, VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME};
  if (s_cpu) dex.erase(dex.begin());
  if (rtSupported) { dex.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME); dex.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME); dex.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME); }
  float prio = 1; VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}; qi.queueFamilyIndex = qfam; qi.queueCount = 1; qi.pQueuePriorities = &prio;
  VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO}; dci.pNext = &e2; dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qi; dci.enabledExtensionCount = (uint32_t)dex.size(); dci.ppEnabledExtensionNames = dex.data();
  if (vkCreateDevice(phys, &dci, nullptr, &dev) != VK_SUCCESS) { logf("Vulkan: устройство не создано"); return false; }
#define VKF_LD(n) n = (PFN_##n)vkGetDeviceProcAddr(dev, #n);
  VKF_DEVICE(VKF_LD)
  if (rtSupported) { VKF_RT(VKF_LD) }
  if (!vkCmdPushDescriptorSetKHR) { logf("Vulkan: нет push-дескрипторов"); return false; }
  vkGetDeviceQueue(dev, qfam, 0, &queue);
  logf("Vulkan %u.%u: %s, трассировка лучей: %s", VK_VERSION_MAJOR(props.apiVersion), VK_VERSION_MINOR(props.apiVersion), props.deviceName, rtSupported ? "есть" : "нет");
  // сэмплеры
  s_hasAniso = e2.features.samplerAnisotropy;
  samplers[S_LINEAR_REPEAT] = makeSampler(s_near ? VK_FILTER_NEAREST : VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, true, false, s_near ? 1.f : (float)s_aniso);
  samplers[S_LINEAR_CLAMP] = makeSampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, true, false, 1);
  samplers[S_NEAREST_CLAMP] = makeSampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, true, false, 1);
  samplers[S_SHADOW] = makeSampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, false, true, 1);
  samplers[S_LINEAR_REPEAT_NOMIP] = makeSampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, false, false, 1);
  // наборы дескрипторов
  VkShaderStageFlags all = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
  {
    VkDescriptorSetLayoutBinding b[2]{}; b[0] = {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, all, nullptr}; b[1] = {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAXTEX, all, nullptr};
    VkDescriptorBindingFlags bf[2] = {0, VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT | VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT};
    if (!e12.descriptorBindingUpdateUnusedWhilePending) bf[1] &= ~VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT;   // флаг допустим, только если возможность включена
    if (!e12.descriptorBindingSampledImageUpdateAfterBind) bf[1] = VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT;
    VkDescriptorSetLayoutBindingFlagsCreateInfo fi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO}; fi.bindingCount = 2; fi.pBindingFlags = bf;
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; li.pNext = &fi; li.bindingCount = 2; li.pBindings = b;
    if (e12.descriptorBindingSampledImageUpdateAfterBind) li.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    vkCreateDescriptorSetLayout(dev, &li, nullptr, &s_set0L);
    VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, FRAMES * UBO_SLOTS}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, MAXTEX * FRAMES * UBO_SLOTS}};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO}; pi.maxSets = FRAMES * UBO_SLOTS; pi.poolSizeCount = 2; pi.pPoolSizes = ps;
    if (e12.descriptorBindingSampledImageUpdateAfterBind) pi.flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    vkCreateDescriptorPool(dev, &pi, nullptr, &s_pool);
    VkDescriptorSetLayout ls[FRAMES * UBO_SLOTS]; for (auto& l : ls) l = s_set0L;
    VkDescriptorSetAllocateInfo ai2{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO}; ai2.descriptorPool = s_pool; ai2.descriptorSetCount = FRAMES * UBO_SLOTS; ai2.pSetLayouts = ls;
    if (vkAllocateDescriptorSets(dev, &ai2, &s_set0[0][0]) != VK_SUCCESS) { loge("Vulkan: наборы дескрипторов не выделены"); return false; }
  }
  {
    std::vector<VkDescriptorSetLayoutBinding> b;
    for (uint32_t i = 0; i < 20; i++) b.push_back({i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, all, nullptr});
    for (uint32_t i = 20; i < 24; i++) b.push_back({i, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, all, nullptr});
    for (uint32_t i = 24; i < 28; i++) b.push_back({i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr});
    if (rtSupported) b.push_back({28, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 1, all, nullptr});
    for (uint32_t i = 29; i < 32; i++) b.push_back({i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr});   // ещё буферы: кости, кластеры, страницы теней
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO}; li.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR; li.bindingCount = (uint32_t)b.size(); li.pBindings = b.data();
    vkCreateDescriptorSetLayout(dev, &li, nullptr, &s_set1L);
  }
  {
    pcacheLoad();
    VkDescriptorSetLayout sl[2] = {s_set0L, s_set1L}; VkPushConstantRange pr{all, 0, 128};
    VkPipelineLayoutCreateInfo li{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO}; li.setLayoutCount = 2; li.pSetLayouts = sl; li.pushConstantRangeCount = 1; li.pPushConstantRanges = &pr;
    vkCreatePipelineLayout(dev, &li, nullptr, &layout);
  }
  // кадры
  for (int f = 0; f < FRAMES; f++) {
    Frame& F = s_f[f]; VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pc.queueFamilyIndex = qfam;
    vkCreateCommandPool(dev, &pc, nullptr, &F.pool);
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; ca.commandPool = F.pool; ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ca.commandBufferCount = 1;
    vkAllocateCommandBuffers(dev, &ca, &F.cmd); vkAllocateCommandBuffers(dev, &ca, &F.xfer);
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; fi.flags = VK_FENCE_CREATE_SIGNALED_BIT; vkCreateFence(dev, &fi, nullptr, &F.fence);
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; vkCreateSemaphore(dev, &si, nullptr, &F.acq);
    VkBufferUsageFlags su = VK_BUFFER_USAGE_TRANSFER_SRC_BIT; F.stage = buffer(STAGE, su, true, true); F.stageUsed = 0; F.xferUsed = false;
    VkBufferUsageFlags scu = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (rtSupported) scu |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
    F.scratch = buffer(SCRATCH, scu, true, true); F.scratchUsed = 0; s_scratchUsage = scu;
    s_ubo[f] = buffer(UBO_SLOT * UBO_SLOTS, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true, true);
    for (int sl = 0; sl < UBO_SLOTS; sl++) {
      VkDescriptorBufferInfo bi{s_ubo[f].buf, (VkDeviceSize)sl * UBO_SLOT, UBO_SLOT}; VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w.dstSet = s_set0[f][sl]; w.dstBinding = 0; w.descriptorCount = 1; w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; w.pBufferInfo = &bi;
      vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr); }
  }
  { VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pc.queueFamilyIndex = qfam; vkCreateCommandPool(dev, &pc, nullptr, &s_immPool);
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; ca.commandPool = s_immPool; ca.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ca.commandBufferCount = 1; vkAllocateCommandBuffers(dev, &ca, &s_imm);
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; vkCreateFence(dev, &fi, nullptr, &s_immFence); }
  { uint32_t nq = 0; vkGetPhysicalDeviceQueueFamilyProperties(phys, &nq, nullptr); std::vector<VkQueueFamilyProperties> qf(nq); vkGetPhysicalDeviceQueueFamilyProperties(phys, &nq, qf.data());
    s_tsOk = qfam < nq && qf[qfam].timestampValidBits > 0 && props.limits.timestampPeriod > 0;
    if (s_tsOk) { VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO}; qi.queryType = VK_QUERY_TYPE_TIMESTAMP; qi.queryCount = FRAMES * MAXMARKS; s_tsOk = vkCreateQueryPool(dev, &qi, nullptr, &s_qp) == VK_SUCCESS; } }
  createSwapchain(); prepareSlot();
  // текстура 0 — белая
  { Image w1 = image(1, 1, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT); uint32_t px = 0xffffffffu; uploadImage(w1, &px, 4, false);
    s_whiteView = w1.view; std::vector<VkDescriptorImageInfo> all(MAXTEX, VkDescriptorImageInfo{samplers[S_LINEAR_REPEAT], w1.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
    for (int f = 0; f < FRAMES * UBO_SLOTS; f++) { VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; w.dstSet = s_set0[f / UBO_SLOTS][f % UBO_SLOTS]; w.dstBinding = 1; w.descriptorCount = MAXTEX; w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = all.data(); vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr); }
    s_nTex = 1; static Image keep; keep = w1; }
  return true;
}
void waitIdle() { if (dev) vkDeviceWaitIdle(dev); }
void shutdown() { if (!dev) return; vkDeviceWaitIdle(dev); reapDead(true); }

// ---------- кадр ----------
VkCommandBuffer beginFrame() {
  Frame& F = s_f[s_cur];
  if (s_scDirty) { vkDeviceWaitIdle(dev); createSwapchain(); }
  if (s_cpu) s_img = 0;
  else {
  Clk::time_point tw = Clk::now();
  VkResult r = vkAcquireNextImageKHR(dev, s_sc, UINT64_MAX, F.acq, VK_NULL_HANDLE, &s_img);
  s_waitAcc += msSince(tw);
  if (r == VK_ERROR_OUT_OF_DATE_KHR) { vkDeviceWaitIdle(dev); createSwapchain(); vkAcquireNextImageKHR(dev, s_sc, UINT64_MAX, F.acq, VK_NULL_HANDLE, &s_img); }
  else if (r == VK_SUBOPTIMAL_KHR) s_scDirty = true;
  }
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkBeginCommandBuffer(F.cmd, &bi); s_recording = true;
  memoryBarrier(F.cmd);   // загрузки этого кадра (командный буфер переноса идёт первым)
  if (s_tsOk) { vkCmdResetQueryPool(F.cmd, s_qp, s_cur * MAXMARKS, MAXMARKS); vkCmdWriteTimestamp2(F.cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, s_qp, s_cur * MAXMARKS); s_nMarks[s_cur] = 1; s_markNames[s_cur][0] = "start"; }
  bindFrameSlot(F.cmd, 0);
  return F.cmd;
}
static void prepareSlot() {
  Frame& F = s_f[s_cur];
  Clk::time_point tw = Clk::now();
  vkWaitForFences(dev, 1, &F.fence, VK_TRUE, UINT64_MAX);
  if (queueDepth < FRAMES) vkWaitForFences(dev, 1, &s_f[(s_cur + FRAMES - std::max(queueDepth, 1)) % FRAMES].fence, VK_TRUE, UINT64_MAX);   // короче очередь — свежее ввод: ждём до опроса мыши
  s_waitAcc += msSince(tw);
  // встроенный Vulkan: кадр этого слота готов — вывести его (на кадр позже: процессор готовит следующий, пока потоки драйвера рисуют)
  if (s_cpu && s_cpuPend[s_cur]) { s_cpuPend[s_cur] = false; if (s_cpuFn && s_cpuBuf[s_cur].map) s_cpuFn(s_cpuBuf[s_cur].map, (int)s_cpuW[s_cur], (int)s_cpuH[s_cur]);
    else if (const char* dump = getenv("QUANTA_CPUDUMP")) if (FILE* f = std::fopen(dump, "wb")) {   // проверка: последний кадр — в PPM
      uint32_t w = s_cpuW[s_cur], h = s_cpuH[s_cur]; std::fprintf(f, "P6 %u %u 255\n", w, h); const uint8_t* p = s_cpuBuf[s_cur].map;
      for (size_t i = 0; i < (size_t)w * h; i++) std::fwrite(p + i * 4, 1, 3, f); std::fclose(f); } }
  for (auto& b : F.scratchOld) destroy(b); F.scratchOld.clear();   // кадр в этом слоте завершён — прежние буферы больше не нужны
  if (s_tsOk && s_nMarks[s_cur] > 1) {
    int n = s_nMarks[s_cur]; uint64_t ts[MAXMARKS];
    if (vkGetQueryPoolResults(dev, s_qp, s_cur * MAXMARKS, n, sizeof(ts), ts, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
      double k = props.limits.timestampPeriod * 1e-6; s_marks.clear();
      for (int i = 1; i < n; i++) s_marks.push_back({s_markNames[s_cur][i], (float)((double)(ts[i] - ts[i - 1]) * k)});
      s_gpuMs = (float)((double)(ts[n - 1] - ts[0]) * k);
    }
    s_nMarks[s_cur] = 0;
  }
  vkResetCommandBuffer(F.cmd, 0); vkResetCommandBuffer(F.xfer, 0); F.xferUsed = false; F.stageUsed = 0; F.scratchUsed = 0;
}
static void frameDone() {
  int fw, fh; fbSize(fw, fh); if ((uint32_t)fw != s_scExt.width || (uint32_t)fh != s_scExt.height) s_scDirty = true;
  reapDead(false);
  s_cur = (s_cur + 1) % FRAMES; prepareSlot();
  Clk::time_point t = Clk::now();
  if (s_haveEnd) { s_frameLast = (float)std::chrono::duration<double, std::milli>(t - s_lastEnd).count(); s_waitLast = (float)std::min<double>(s_waitAcc, s_frameLast);
    s_hist[s_histHead] = s_frameLast; s_histHead = (s_histHead + 1) & 1023; s_histN = std::min(s_histN + 1, 1024); }
  s_waitAcc = 0; s_lastEnd = t; s_haveEnd = true;
}
// встроенный Vulkan: кадр → картинка RGBA8 размера окна → буфер в памяти (выводится, когда слот кадра освободится)
static void endFrameCpu(Image& fin) {
  Frame& F = s_f[s_cur]; VkCommandBuffer c = F.cmd; uint32_t w = s_scExt.width, h = s_scExt.height;
  transition(c, fin, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  Image* src = &fin;
  if (fin.w != w || fin.h != h || fin.fmt != VK_FORMAT_R8G8B8A8_UNORM) {
    if (s_cpuImg.w != w || s_cpuImg.h != h) { destroy(s_cpuImg); s_cpuImg = image(w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT); }
    barrierImg(c, s_cpuImg, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 1);
    VkImageBlit bl{}; bl.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; bl.srcOffsets[1] = {(int)fin.w, (int)fin.h, 1};
    bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; bl.dstOffsets[1] = {(int)w, (int)h, 1};
    vkCmdBlitImage(c, fin.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s_cpuImg.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
    barrierImg(c, s_cpuImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 0, 1); src = &s_cpuImg;
  }
  Buffer& B = s_cpuBuf[s_cur]; VkDeviceSize need = (VkDeviceSize)w * h * 4;
  if (B.size < need) { destroy(B); B = buffer(need, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, true); }
  if (B.buf) {
    VkBufferImageCopy r{}; r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageExtent = {w, h, 1};
    vkCmdCopyImageToBuffer(c, src->img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, B.buf, 1, &r);
    VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2}; mb.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT; mb.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT; mb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO}; di.memoryBarrierCount = 1; di.pMemoryBarriers = &mb; vkCmdPipelineBarrier2(c, &di);
    s_cpuW[s_cur] = w; s_cpuH[s_cur] = h; s_cpuPend[s_cur] = true;
  }
  gpuMark(c, "вывод");
  vkEndCommandBuffer(c); s_recording = false;
  VkCommandBufferSubmitInfo cbs[2]{}; int ncb = 0;
  if (F.xferUsed) { vkEndCommandBuffer(F.xfer); cbs[ncb].sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO; cbs[ncb++].commandBuffer = F.xfer; }
  cbs[ncb].sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO; cbs[ncb++].commandBuffer = c;
  VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2}; si.commandBufferInfoCount = (uint32_t)ncb; si.pCommandBufferInfos = cbs;
  vkResetFences(dev, 1, &F.fence); vkQueueSubmit2(queue, 1, &si, F.fence);
  frameDone();
}
void endFrame(Image& fin) {
  Frame& F = s_f[s_cur]; VkCommandBuffer c = F.cmd;
  if (s_pcQuiet >= 0 && ++s_pcQuiet > 120) savePipelineCache();   // новые конвейеры — на диск, когда их создание затихло
  if (s_cpu) { endFrameCpu(fin); return; }
  // финальная картинка → swapchain (блит с масштабом)
  Image sc; sc.img = s_scImg[s_img]; sc.fmt = s_scFmt; sc.w = s_scExt.width; sc.h = s_scExt.height;
  transition(c, fin, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  barrierImg(c, sc, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, 1);
  VkImageBlit bl{}; bl.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; bl.srcOffsets[1] = {(int)fin.w, (int)fin.h, 1};
  bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; bl.dstOffsets[1] = {(int)sc.w, (int)sc.h, 1};
  vkCmdBlitImage(c, fin.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, sc.img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
  barrierImg(c, sc, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, 0, 1);
  gpuMark(c, "вывод");
  vkEndCommandBuffer(c); s_recording = false;
  VkCommandBufferSubmitInfo cbs[2]{}; int ncb = 0;
  if (F.xferUsed) { vkEndCommandBuffer(F.xfer); cbs[ncb].sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO; cbs[ncb++].commandBuffer = F.xfer; }
  cbs[ncb].sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO; cbs[ncb++].commandBuffer = c;
  VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO}; wait.semaphore = F.acq; wait.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  VkSemaphoreSubmitInfo sig{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO}; sig.semaphore = s_done[s_img]; sig.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
  VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2}; si.waitSemaphoreInfoCount = 1; si.pWaitSemaphoreInfos = &wait; si.commandBufferInfoCount = (uint32_t)ncb; si.pCommandBufferInfos = cbs;
  si.signalSemaphoreInfoCount = 1; si.pSignalSemaphoreInfos = &sig;
  vkResetFences(dev, 1, &F.fence); vkQueueSubmit2(queue, 1, &si, F.fence);
  VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR}; pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &s_done[s_img]; pi.swapchainCount = 1; pi.pSwapchains = &s_sc; pi.pImageIndices = &s_img;
  Clk::time_point tw = Clk::now();
  VkResult r = vkQueuePresentKHR(queue, &pi); if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) s_scDirty = true;
  s_waitAcc += msSince(tw);
  frameDone();
}
int frameHistory(float* out, int max) {
  int n = std::min(s_histN, max);
  for (int i = 0; i < n; i++) out[i] = s_hist[(s_histHead - n + i + 1024) & 1023];
  return n;
}
void resetFrameHistory() { s_histN = 0; s_haveEnd = false; }
// «1% low» — средняя частота самого медленного 1% кадров (как в CapFrameX и MSI Afterburner): она и видна глазу как рывки
FrameLows frameLows() {
  FrameLows r; float v[1024]; int n = frameHistory(v, 1024); r.n = n; if (n < 2) return r;
  double sum = 0; for (int i = 0; i < n; i++) sum += v[i];
  r.avgFps = (float)(n * 1000.0 / std::max(sum, 1e-6));
  std::sort(v, v + n, [](float a, float b) { return a > b; });
  auto low = [&](int k) { k = std::max(k, 1); double s2 = 0; for (int i = 0; i < k; i++) s2 += v[i]; return (float)(k * 1000.0 / std::max(s2, 1e-6)); };
  r.low1 = low(n / 100); r.low01 = low(n / 1000); r.maxMs = v[0];
  return r;
}

// ---------- конвейеры ----------
static std::map<std::string, VkShaderModule> s_mods;
static VkShaderModule module(const std::string& name) {
  auto it = s_mods.find(name); if (it != s_mods.end()) return it->second;
  const SpvBlob* b = nullptr; for (auto& x : kSpv) if (name == x.name) { b = &x; break; }
  if (!b) { loge("Vulkan: нет шейдера %s", name.c_str()); return VK_NULL_HANDLE; }
  VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO}; ci.codeSize = b->bytes; ci.pCode = b->code;
  VkShaderModule m = VK_NULL_HANDLE; vkCreateShaderModule(dev, &ci, nullptr, &m); s_mods[name] = m; return m;
}
VkPipeline graphics(const PipeDesc& d) {
  VkPipelineShaderStageCreateInfo st[2]{}; int ns = 0;
  st[ns] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}; st[ns].stage = VK_SHADER_STAGE_VERTEX_BIT; st[ns].module = module(d.vs); st[ns++].pName = "main";
  if (!d.fs.empty()) { st[ns] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}; st[ns].stage = VK_SHADER_STAGE_FRAGMENT_BIT; st[ns].module = module(d.fs); st[ns++].pName = "main"; }
  for (int i = 0; i < ns; i++) if (!st[i].module) return VK_NULL_HANDLE;
  std::vector<VkVertexInputBindingDescription> vb; std::vector<VkVertexInputAttributeDescription> va;
  if (d.vl == VL_MODEL) { vb.push_back({0, 44, VK_VERTEX_INPUT_RATE_VERTEX});
    va = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12}, {2, 0, VK_FORMAT_R32G32_SFLOAT, 24}, {3, 0, VK_FORMAT_R8G8B8A8_UINT, 32}, {4, 0, VK_FORMAT_R8G8B8A8_UNORM, 36}, {5, 0, VK_FORMAT_R8G8B8A8_UNORM, 40}}; }
  else if (d.vl == VL_TERRAIN) { vb.push_back({0, 40, VK_VERTEX_INPUT_RATE_VERTEX}); va = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12}, {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 24}}; }
  else if (d.vl == VL_IMGUI) { vb.push_back({0, 20, VK_VERTEX_INPUT_RATE_VERTEX}); va = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32_SFLOAT, 8}, {2, 0, VK_FORMAT_R8G8B8A8_UNORM, 16}}; }
  else if (d.vl == VL_UI) { vb.push_back({0, 40, VK_VERTEX_INPUT_RATE_VERTEX}); va = {{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16}, {2, 0, VK_FORMAT_R32G32_SFLOAT, 32}}; }
  VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO}; vi.vertexBindingDescriptionCount = (uint32_t)vb.size(); vi.pVertexBindingDescriptions = vb.data(); vi.vertexAttributeDescriptionCount = (uint32_t)va.size(); vi.pVertexAttributeDescriptions = va.data();
  VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO}; ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
  VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO}; vp.viewportCount = vp.scissorCount = 1;
  VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO}; rs.polygonMode = VK_POLYGON_MODE_FILL; rs.cullMode = d.cull; rs.frontFace = d.front; rs.lineWidth = 1;
  rs.depthBiasEnable = d.depthBias; rs.depthClampEnable = d.depthClamp;
  VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO}; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
  VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO}; ds.depthTestEnable = d.depthTest; ds.depthWriteEnable = d.depthWrite; ds.depthCompareOp = d.cmp;
  std::vector<VkPipelineColorBlendAttachmentState> cb(d.colors.size());
  auto intFmt = [](VkFormat f) { return f == VK_FORMAT_R32_UINT || f == VK_FORMAT_R32G32_UINT || f == VK_FORMAT_R32G32B32A32_UINT || f == VK_FORMAT_R16_UINT || f == VK_FORMAT_R8_UINT || f == VK_FORMAT_R32_SINT; };
  for (size_t i = 0; i < cb.size(); i++) {
    auto& b = cb[i]; b = {}; b.colorWriteMask = 0xF;
    if (intFmt(d.colors[i])) continue;   // целочисленные цели (номера объектов) не смешиваются
    if (d.blend == B_ALPHA) { b.blendEnable = VK_TRUE; b.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA; b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; b.colorBlendOp = VK_BLEND_OP_ADD; b.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; b.alphaBlendOp = VK_BLEND_OP_ADD; }
    if (d.blend == B_ADD) { b.blendEnable = VK_TRUE; b.srcColorBlendFactor = b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE; b.colorBlendOp = VK_BLEND_OP_ADD; b.srcAlphaBlendFactor = b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE; b.alphaBlendOp = VK_BLEND_OP_ADD; }
    if (d.blend == B_PREMUL) { b.blendEnable = VK_TRUE; b.srcColorBlendFactor = VK_BLEND_FACTOR_ONE; b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; b.colorBlendOp = VK_BLEND_OP_ADD; b.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA; b.alphaBlendOp = VK_BLEND_OP_ADD; }
    if (d.blend == B_MAX) { b.blendEnable = VK_TRUE; b.srcColorBlendFactor = b.dstColorBlendFactor = VK_BLEND_FACTOR_ONE; b.colorBlendOp = VK_BLEND_OP_MAX; b.srcAlphaBlendFactor = b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE; b.alphaBlendOp = VK_BLEND_OP_MAX; }
  }
  VkPipelineColorBlendStateCreateInfo bs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO}; bs.attachmentCount = (uint32_t)cb.size(); bs.pAttachments = cb.data();
  std::vector<VkDynamicState> dyn{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR}; if (d.depthBias) dyn.push_back(VK_DYNAMIC_STATE_DEPTH_BIAS);
  VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO}; dy.dynamicStateCount = (uint32_t)dyn.size(); dy.pDynamicStates = dyn.data();
  VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO}; ri.colorAttachmentCount = (uint32_t)d.colors.size(); ri.pColorAttachmentFormats = d.colors.data(); ri.depthAttachmentFormat = d.depth;
  VkGraphicsPipelineCreateInfo pc{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO}; pc.pNext = &ri; pc.stageCount = (uint32_t)ns; pc.pStages = st; pc.pVertexInputState = &vi; pc.pInputAssemblyState = &ia;
  pc.pViewportState = &vp; pc.pRasterizationState = &rs; pc.pMultisampleState = &ms; pc.pDepthStencilState = &ds; pc.pColorBlendState = &bs; pc.pDynamicState = &dy; pc.layout = layout;
  double t0 = nowMs();
  VkPipeline p = VK_NULL_HANDLE; if (vkCreateGraphicsPipelines(dev, s_pcache, 1, &pc, nullptr, &p) != VK_SUCCESS) logf("Vulkan: конвейер %s/%s не создан", d.vs.c_str(), d.fs.c_str());
  s_pipeMs += nowMs() - t0; s_pipeN++; s_pcQuiet = 0;
  return p;
}
VkPipeline compute(const std::string& cs) {
  VkPipelineShaderStageCreateInfo st{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}; st.stage = VK_SHADER_STAGE_COMPUTE_BIT; st.module = module(cs); st.pName = "main"; if (!st.module) return VK_NULL_HANDLE;
  VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO}; ci.stage = st; ci.layout = layout;
  double t0 = nowMs();
  VkPipeline p = VK_NULL_HANDLE; if (vkCreateComputePipelines(dev, s_pcache, 1, &ci, nullptr, &p) != VK_SUCCESS) logf("Vulkan: вычислительный конвейер %s не создан", cs.c_str());
  s_pipeMs += nowMs() - t0; s_pipeN++; s_pcQuiet = 0;
  return p;
}
void beginPass(VkCommandBuffer c, std::initializer_list<Att> colors, Att* depth, uint32_t w, uint32_t h) {
  std::vector<VkRenderingAttachmentInfo> ca;
  for (auto& a : colors) {
    transition(c, *a.im, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);   // слои — вся картинка сразу (layout отслеживается целиком)
    VkRenderingAttachmentInfo r{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}; r.imageView = a.view ? a.view : a.layer < 0 ? a.im->view : a.im->layerViews[a.layer]; r.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    r.loadOp = a.clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD; r.storeOp = VK_ATTACHMENT_STORE_OP_STORE; r.clearValue = a.cv; ca.push_back(r);
  }
  VkRenderingAttachmentInfo dr{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
  if (depth) {
    transition(c, *depth->im, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL);
    dr.imageView = depth->view ? depth->view : depth->layer < 0 ? depth->im->view : depth->im->layerViews[depth->layer]; dr.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    dr.loadOp = depth->clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD; dr.storeOp = VK_ATTACHMENT_STORE_OP_STORE; dr.clearValue = depth->cv;
  }
  VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO}; ri.renderArea = {{0, 0}, {w, h}}; ri.layerCount = 1; ri.colorAttachmentCount = (uint32_t)ca.size(); ri.pColorAttachments = ca.data(); if (depth) ri.pDepthAttachment = &dr;
  vkCmdBeginRendering(c, &ri);
  VkViewport v{0, 0, (float)w, (float)h, 0, 1}; vkCmdSetViewport(c, 0, 1, &v); VkRect2D s{{0, 0}, {w, h}}; vkCmdSetScissor(c, 0, 1, &s);
}
void endPass(VkCommandBuffer c) { vkCmdEndRendering(c); }
void bindPipe(VkCommandBuffer c, VkPipeline p, bool comp) { vkCmdBindPipeline(c, comp ? VK_PIPELINE_BIND_POINT_COMPUTE : VK_PIPELINE_BIND_POINT_GRAPHICS, p); }
void push(VkCommandBuffer c, const void* data, uint32_t n) { vkCmdPushConstants(c, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT, 0, std::min(n, 128u), data); }
void bind(VkCommandBuffer c, const Desc* dp, size_t n, bool comp) {
  std::vector<VkWriteDescriptorSet> w; std::vector<VkDescriptorImageInfo> ii; std::vector<VkDescriptorBufferInfo> bi; std::vector<VkWriteDescriptorSetAccelerationStructureKHR> ai;
  ii.reserve(n); bi.reserve(n); ai.reserve(n);
  for (size_t k = 0; k < n; k++) { const Desc& d = dp[k];
    VkWriteDescriptorSet x{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}; x.dstBinding = (uint32_t)d.binding; x.descriptorCount = 1;
    if (d.binding < 20) { x.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; ii.push_back({samplers[d.s], d.view ? d.view : d.im->view, d.general ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}); x.pImageInfo = &ii.back(); }
    else if (d.binding < 24) { x.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE; if (comp && d.im) transition(c, *d.im, VK_IMAGE_LAYOUT_GENERAL); ii.push_back({VK_NULL_HANDLE, d.view ? d.view : d.im->view, VK_IMAGE_LAYOUT_GENERAL}); x.pImageInfo = &ii.back(); }
    else if (d.binding < 28 || d.binding >= 29) { x.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; bi.push_back({d.buf, d.off, d.range}); x.pBufferInfo = &bi.back(); }
    else { x.descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR; VkWriteDescriptorSetAccelerationStructureKHR a{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR}; a.accelerationStructureCount = 1; a.pAccelerationStructures = &d.as; ai.push_back(a); x.pNext = &ai.back(); }
    w.push_back(x);
  }
  if (comp) for (size_t k = 0; k < n; k++) if (dp[k].binding < 20 && dp[k].im && !dp[k].general) transition(c, *dp[k].im, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  vkCmdPushDescriptorSetKHR(c, comp ? VK_PIPELINE_BIND_POINT_COMPUTE : VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 1, (uint32_t)w.size(), w.data());
}
void fullscreen(VkCommandBuffer c) { vkCmdDraw(c, 3, 1, 0, 0); }

// ---------- ускоряющие структуры ----------
static Buffer s_asScratch;
static VkDeviceAddress asScratch(VkDeviceSize n) {
  if (s_asScratch.size < n) { destroy(s_asScratch); s_asScratch = buffer(std::max<VkDeviceSize>(n, 32ull << 20), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false, true); }
  VkDeviceSize al = 256; return (s_asScratch.addr + al - 1) / al * al;
}
AS buildBLAS(VkCommandBuffer c, VkDeviceAddress vtx, uint32_t nVerts, uint32_t stride, VkDeviceAddress idx, uint32_t nTris, bool opaque, AS* dst, bool fast) {
  AS a; if (!rtSupported || !nTris) return a;
  VkAccelerationStructureGeometryKHR g{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR}; g.geometryType = VK_GEOMETRY_TYPE_TRIANGLES_KHR; g.flags = opaque ? VK_GEOMETRY_OPAQUE_BIT_KHR : 0;
  auto& t = g.geometry.triangles; t.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_TRIANGLES_DATA_KHR; t.vertexFormat = VK_FORMAT_R32G32B32_SFLOAT; t.vertexData.deviceAddress = vtx; t.vertexStride = stride; t.maxVertex = nVerts - 1;
  t.indexType = VK_INDEX_TYPE_UINT32; t.indexData.deviceAddress = idx;
  VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR}; bi.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
  bi.flags = fast ? VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR : VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR; bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR; bi.geometryCount = 1; bi.pGeometries = &g;
  VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
  vkGetAccelerationStructureBuildSizesKHR(dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &nTris, &sz);
  if (dst && dst->as && dst->buf.size >= sz.accelerationStructureSize) a = *dst;   // та же сетка — та же структура
  else {
    if (dst) destroy(*dst);
    a.buf = buffer(sz.accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, false);
    VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR}; ci.buffer = a.buf.buf; ci.offset = 0; ci.size = sz.accelerationStructureSize; ci.type = VK_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL_KHR;
    vkCreateAccelerationStructureKHR(dev, &ci, nullptr, &a.as);
  }
  bi.dstAccelerationStructure = a.as; bi.scratchData.deviceAddress = asScratch(sz.buildScratchSize);
  VkAccelerationStructureBuildRangeInfoKHR rg{nTris, 0, 0, 0}; const VkAccelerationStructureBuildRangeInfoKHR* prg = &rg;
  vkCmdBuildAccelerationStructuresKHR(c, 1, &bi, &prg);
  memoryBarrier(c);   // общий scratch: последовательные сборки
  VkAccelerationStructureDeviceAddressInfoKHR ai{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR}; ai.accelerationStructure = a.as; a.addr = vkGetAccelerationStructureDeviceAddressKHR(dev, &ai);
  return a;
}
void destroy(AS& a) { if (!a.as) return; s_dead.push_back({FRAMES + 1, VK_NULL_HANDLE, VK_NULL_HANDLE, VK_NULL_HANDLE, {}, VK_NULL_HANDLE, a.as}); destroy(a.buf); a = AS(); }
void buildTLAS(VkCommandBuffer c, AS& tlas, VkDeviceAddress instances, uint32_t count, uint32_t& capacity) {
  if (!rtSupported) return;
  VkAccelerationStructureGeometryKHR g{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR}; g.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;
  g.geometry.instances.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR; g.geometry.instances.data.deviceAddress = instances;
  VkAccelerationStructureBuildGeometryInfoKHR bi{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR}; bi.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
  bi.flags = VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR; bi.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_BUILD_KHR; bi.geometryCount = 1; bi.pGeometries = &g;
  if (count > capacity || !tlas.as) {
    capacity = std::max(count, capacity * 2 + 256); destroy(tlas);
    VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
    vkGetAccelerationStructureBuildSizesKHR(dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &capacity, &sz);
    tlas.buf = buffer(sz.accelerationStructureSize, VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR, false, true);
    VkAccelerationStructureCreateInfoKHR ci{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR}; ci.buffer = tlas.buf.buf; ci.size = sz.accelerationStructureSize; ci.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR;
    vkCreateAccelerationStructureKHR(dev, &ci, nullptr, &tlas.as);
    asScratch(sz.buildScratchSize + 256);
  }
  VkAccelerationStructureBuildSizesInfoKHR sz{VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR};
  vkGetAccelerationStructureBuildSizesKHR(dev, VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR, &bi, &count, &sz);
  bi.dstAccelerationStructure = tlas.as; bi.scratchData.deviceAddress = asScratch(sz.buildScratchSize);
  VkAccelerationStructureBuildRangeInfoKHR rg{count, 0, 0, 0}; const VkAccelerationStructureBuildRangeInfoKHR* prg = &rg;
  vkCmdBuildAccelerationStructuresKHR(c, 1, &bi, &prg);
  memoryBarrier(c);
}

// ---------- снимок ----------
bool readback(Image& im, std::vector<uint8_t>& rgba) {
  vkDeviceWaitIdle(dev);
  Buffer b = buffer((VkDeviceSize)im.w * im.h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, true);
  VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vkResetCommandBuffer(s_imm, 0); vkBeginCommandBuffer(s_imm, &bi);
  VkImageLayout old = im.layout; transition(s_imm, im, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
  VkBufferImageCopy bc{}; bc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; bc.imageExtent = {im.w, im.h, 1};
  vkCmdCopyImageToBuffer(s_imm, im.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.buf, 1, &bc);
  if (old != VK_IMAGE_LAYOUT_UNDEFINED) transition(s_imm, im, old);
  vkEndCommandBuffer(s_imm);
  VkCommandBufferSubmitInfo cb{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO}; cb.commandBuffer = s_imm;
  VkSubmitInfo2 si{VK_STRUCTURE_TYPE_SUBMIT_INFO_2}; si.commandBufferInfoCount = 1; si.pCommandBufferInfos = &cb;
  vkResetFences(dev, 1, &s_immFence); vkQueueSubmit2(queue, 1, &si, s_immFence); vkWaitForFences(dev, 1, &s_immFence, VK_TRUE, UINT64_MAX);
  rgba.assign(b.map, b.map + (size_t)im.w * im.h * 4);
  if (im.fmt == VK_FORMAT_B8G8R8A8_UNORM || im.fmt == VK_FORMAT_B8G8R8A8_SRGB) for (size_t i = 0; i < rgba.size(); i += 4) std::swap(rgba[i], rgba[i + 2]);
  vkDestroyBuffer(dev, b.buf, nullptr); vkFreeMemory(dev, b.own, nullptr);
  return true;
}
float gpuMs() { return s_gpuMs; }
void gpuMark(VkCommandBuffer c, const char* name) {
  if (!s_tsOk || c != s_f[s_cur].cmd || s_nMarks[s_cur] <= 0 || s_nMarks[s_cur] >= MAXMARKS) return;
  int i = s_nMarks[s_cur]++; s_markNames[s_cur][i] = name; vkCmdWriteTimestamp2(c, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, s_qp, s_cur * MAXMARKS + i);
}
const std::vector<std::pair<const char*, float>>& gpuMarks() { return s_marks; }
}
