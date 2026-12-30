// Quanta RenderingDevice: тонкий слой над Vulkan 1.3 (по идее Godot 4).
// dynamic rendering + synchronization2, bindless-текстуры (descriptor indexing), push-дескрипторы,
// адреса буферов, ускоряющие структуры для трассировки лучей (если поддерживаются).
// Набор 0: кадр (UBO) + все текстуры; набор 1: push-дескрипторы прохода; push-константы 128 байт.
#pragma once
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <string>
#include <vector>
#include <cstdint>
#include "../core/math.h"

#define VKF_GLOBAL(X) X(vkCreateInstance) X(vkEnumerateInstanceExtensionProperties) X(vkEnumerateInstanceLayerProperties) X(vkEnumerateInstanceVersion)
#define VKF_INSTANCE(X) X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceProperties2) X(vkGetPhysicalDeviceFeatures2) \
  X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkGetPhysicalDeviceMemoryProperties) X(vkEnumerateDeviceExtensionProperties) X(vkCreateDevice) X(vkGetDeviceProcAddr) \
  X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X(vkGetPhysicalDeviceSurfaceFormatsKHR) X(vkGetPhysicalDeviceSurfacePresentModesKHR) \
  X(vkDestroySurfaceKHR) X(vkGetPhysicalDeviceFormatProperties)
#define VKF_DEVICE(X) X(vkDestroyDevice) X(vkGetDeviceQueue) X(vkDeviceWaitIdle) X(vkQueueWaitIdle) X(vkQueueSubmit2) X(vkQueuePresentKHR) \
  X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR) \
  X(vkCreateCommandPool) X(vkDestroyCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkResetCommandBuffer) X(vkResetCommandPool) \
  X(vkCreateFence) X(vkDestroyFence) X(vkWaitForFences) X(vkResetFences) X(vkCreateSemaphore) X(vkDestroySemaphore) \
  X(vkAllocateMemory) X(vkFreeMemory) X(vkMapMemory) X(vkUnmapMemory) X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) \
  X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory) X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateSampler) X(vkDestroySampler) \
  X(vkCreateShaderModule) X(vkDestroyShaderModule) X(vkCreateGraphicsPipelines) X(vkCreateComputePipelines) X(vkDestroyPipeline) X(vkCreatePipelineCache) X(vkDestroyPipelineCache) X(vkGetPipelineCacheData) X(vkCreatePipelineLayout) X(vkDestroyPipelineLayout) \
  X(vkCreateDescriptorSetLayout) X(vkDestroyDescriptorSetLayout) X(vkCreateDescriptorPool) X(vkDestroyDescriptorPool) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) \
  X(vkCmdBeginRendering) X(vkCmdEndRendering) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdPushConstants) X(vkCmdPushDescriptorSetKHR) \
  X(vkCmdBindVertexBuffers) X(vkCmdBindIndexBuffer) X(vkCmdDraw) X(vkCmdDrawIndexed) X(vkCmdDispatch) X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdSetDepthBias) \
  X(vkCmdPipelineBarrier2) X(vkCmdCopyBuffer) X(vkCmdCopyBufferToImage) X(vkCmdCopyImageToBuffer) X(vkCmdBlitImage) X(vkCmdClearColorImage) X(vkCmdFillBuffer) X(vkCmdUpdateBuffer) X(vkCmdCopyImage) X(vkCmdDrawIndexedIndirect) X(vkCmdDrawIndirect) \
  X(vkGetBufferDeviceAddress) X(vkCreateQueryPool) X(vkDestroyQueryPool) X(vkCmdResetQueryPool) X(vkCmdWriteTimestamp2) X(vkGetQueryPoolResults)
#define VKF_RT(X) X(vkCreateAccelerationStructureKHR) X(vkDestroyAccelerationStructureKHR) X(vkGetAccelerationStructureBuildSizesKHR) \
  X(vkCmdBuildAccelerationStructuresKHR) X(vkGetAccelerationStructureDeviceAddressKHR)
#define VKF_DECL(n) extern PFN_##n n;
VKF_GLOBAL(VKF_DECL) VKF_INSTANCE(VKF_DECL) VKF_DEVICE(VKF_DECL) VKF_RT(VKF_DECL)
extern PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;

struct GLFWwindow;
namespace gpu {
constexpr int FRAMES = 3;          // кадров в полёте: процессор готовит следующие кадры, пока видеокарта рисует — она не простаивает
constexpr uint32_t MAXTEX = 4096;  // bindless-текстур
constexpr int UBO_SLOTS = 4;       // блоков кадра (видов) в одном кадре
constexpr uint32_t UBO_SLOT = 2048;
extern VkInstance inst; extern VkPhysicalDevice phys; extern VkDevice dev; extern VkQueue queue; extern uint32_t qfam;
extern VkPhysicalDeviceProperties props;
extern bool rtSupported;           // аппаратные лучи: ускоряющие структуры + ray query
extern bool fragStores;            // запись в storage-картинки из фрагментного шейдера (вокселизация)
extern bool multiDraw;             // много косвенных вызовов одной командой и firstInstance в них (кластерная геометрия)
extern bool indepBlend;            // разное смешивание у целей одного прохода (прозрачные + номера объектов)
extern std::string deviceName;

struct Buffer { VkBuffer buf = VK_NULL_HANDLE; VkDeviceSize off = 0, size = 0; uint8_t* map = nullptr; VkDeviceAddress addr = 0; VkDeviceMemory own = VK_NULL_HANDLE;
  VkDeviceMemory sub = VK_NULL_HANDLE; VkDeviceSize subOff = 0, subSize = 0; };   // sub — кусок общего блока памяти (возвращается при destroy)
struct Image {
  VkImage img = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; VkDeviceMemory own = VK_NULL_HANDLE;
  VkDeviceMemory sub = VK_NULL_HANDLE; VkDeviceSize subOff = 0, subSize = 0;   // кусок общего блока памяти
  VkFormat fmt = VK_FORMAT_UNDEFINED; uint32_t w = 0, h = 0, d = 1, mips = 1, layers = 1; bool cube = false, depth = false;   // d — глубина 3D-картинки
  VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED; std::vector<VkImageView> layerViews;   // слои/грани — для рендера
  uint32_t tex = 0;   // индекс в bindless (0 — нет)
};
enum Samp { S_LINEAR_REPEAT = 0, S_LINEAR_CLAMP, S_NEAREST_CLAMP, S_SHADOW, S_LINEAR_REPEAT_NOMIP, S_COUNT };
extern VkSampler samplers[S_COUNT];
extern VkPipelineLayout layout;    // общий для всех конвейеров

extern int wantGpu; extern bool preferIntegrated;   // какую видеокарту взять (−1 — лучшую); встроенная — ради батареи
extern int queueDepth;                              // кадров в очереди (1…3): меньше — быстрее отклик, больше — ровнее
bool init(GLFWwindow* w, bool vsync);
bool surfaceRecreate();
// встроенный Vulkan (драйвер из APK / QUANTA_VKDRIVER): нет окна Vulkan — готовый кадр RGBA8 отдаётся функции вывода
using CpuPresentFn = void (*)(const uint8_t* rgba, int w, int h);
void setCpuPresent(CpuPresentFn fn);
bool cpuMode();
void surfaceRelease();    // Android: окно уходит — освободить поверхность   // Android: окно приложения создано заново
void shutdown();
void waitIdle();
// ---- ресурсы ----
Buffer buffer(VkDeviceSize size, VkBufferUsageFlags usage, bool host, bool dedicated = false);
void destroy(Buffer& b);
Image image(uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, uint32_t mips = 1, uint32_t layers = 1, bool cube = false);
void destroy(Image& im);
Image image3D(uint32_t w, uint32_t h, uint32_t d, VkFormat fmt, VkImageUsageFlags usage, uint32_t mips = 1);   // объёмная текстура; мипы > 1 — виды каждого мипа в layerViews
uint32_t addTex(VkImageView view, Samp s);          // зарегистрировать в bindless, вернуть индекс
void setAnisotropy(int n); void setNearest(bool on);   // setNearest — текстуры без сглаживания (пиксельная графика)   // анизотропная фильтрация текстур материалов (1…16)
uint32_t addTexRun(const std::vector<VkImageView>& views, Samp s);   // подряд идущие номера (0 — нет места)
void setTex(uint32_t idx, VkImageView view, Samp s);
void freeTex(uint32_t idx);                         // вернуть индекс (станет белой)
// загрузка данных (во время кадра — через командный буфер кадра, иначе — сразу)
void upload(Buffer& dst, VkDeviceSize off, const void* data, size_t n);
void uploadImage(Image& im, const void* px, size_t n, bool genMips);   // уровень 0 (+ мипы блитами)
void uploadImageMips(Image& im, const std::vector<std::pair<const void*, size_t>>& levels);
// ---- кадр ----
VkCommandBuffer beginFrame();      // ожидание, захват swapchain; возвращает командный буфер кадра
void endFrame(Image& final);       // final → swapchain, отправка, показ
int frame();                       // индекс кадра в полёте
VkCommandBuffer cmd();
VkDescriptorSet frameSet();        // набор 0 текущего кадра
Buffer& frameUBO();
void* frameSlot(int slot);          // блок кадра для вида slot (0..UBO_SLOTS-1)
void bindFrameSlot(VkCommandBuffer c, int slot);
bool resized(int& w, int& h);
void setVsync(bool on);           // пересоздать swapchain при смене
bool vsyncOn();
const char* presentName();         // режим показа кадров (для статистики): «без ограничения», «вертикальная синхронизация»
// время кадра на процессоре: кадр (между концами кадров) и сколько из него ушло на ожидание (видеокарты, показа, ввода, ограничителя)
void addWaitMs(double ms);         // ожидание вне Vulkan (ввод, ограничитель кадров) — тоже не работа процессора
float frameMs();
float waitMs();
float cpuMs();                     // кадр минус ожидание: работа процессора
// ровность кадра: история времени последних 1024 кадров; средняя частота, 1% и 0,1% low (средняя частота самых медленных кадров), худший кадр
struct FrameLows { float avgFps = 0, low1 = 0, low01 = 0, maxMs = 0; int n = 0; };
FrameLows frameLows();
int frameHistory(float* out, int max);   // последние кадры (мс), по порядку; возвращает число
void resetFrameHistory();                // начать счёт заново (смена режима, загрузка сцены)
// временный хост-буфер на кадр (экземпляры, кости, частицы, UI)
struct Slice { VkBuffer buf; VkDeviceSize off; uint8_t* ptr; VkDeviceAddress addr; };
Slice scratch(VkDeviceSize n, VkDeviceSize align = 256);
// ---- синхронизация ----
void transition(VkCommandBuffer c, Image& im, VkImageLayout to, int baseMip = 0, int nMips = -1);
void memoryBarrier(VkCommandBuffer c);   // всё → всё (буферы, AS)
void genMips(VkCommandBuffer c, Image& im);                 // цепочка мипов из уровня 0 (блиты)
void clearColor(VkCommandBuffer c, Image& im, vec4 v);
// ---- конвейеры ----
enum VLayout { VL_NONE = 0, VL_MODEL, VL_TERRAIN, VL_UI, VL_IMGUI };
enum Blend { B_NONE = 0, B_ALPHA, B_ADD, B_PREMUL, B_MAX };   // B_MAX — наибольшее из старого и нового (маски-флаги)
struct PipeDesc {
  std::string vs, fs; std::vector<VkFormat> colors; VkFormat depth = VK_FORMAT_UNDEFINED;
  bool depthTest = false, depthWrite = false; VkCompareOp cmp = VK_COMPARE_OP_GREATER; VkCullModeFlags cull = VK_CULL_MODE_NONE; VkFrontFace front = VK_FRONT_FACE_COUNTER_CLOCKWISE;
  Blend blend = B_NONE; VLayout vl = VL_NONE; bool depthBias = false, depthClamp = false;
};
VkPipeline graphics(const PipeDesc& d);
VkPipeline compute(const std::string& cs);
void savePipelineCache();          // кэш конвейеров → диск (сам сохраняется через пару секунд после создания новых)
// ---- проход рисования ----
struct Att { Image* im; int layer = -1; bool clear = false; VkClearValue cv{}; VkImageView view = VK_NULL_HANDLE; };   // view — своя (мип/грань)
void beginPass(VkCommandBuffer c, std::initializer_list<Att> colors, Att* depth, uint32_t w, uint32_t h);
void endPass(VkCommandBuffer c);
void bindPipe(VkCommandBuffer c, VkPipeline p, bool compute = false);
void push(VkCommandBuffer c, const void* data, uint32_t n);
// push-дескрипторы набора 1: 0..19 — текстуры, 20..23 — storage-картинки, 24..27 и 29..31 — storage-буферы, 28 — ускоряющая структура
// general — текстура читается в раскладке GENERAL (её же пишут вычислительные проходы: воксели GI)
struct Desc { int binding; Image* im = nullptr; Samp s = S_LINEAR_CLAMP; VkImageView view = VK_NULL_HANDLE; VkBuffer buf = VK_NULL_HANDLE; VkDeviceSize off = 0, range = VK_WHOLE_SIZE; VkAccelerationStructureKHR as = VK_NULL_HANDLE; bool general = false; };
void bind(VkCommandBuffer c, const Desc* ds, size_t n, bool compute = false);
inline void bind(VkCommandBuffer c, std::initializer_list<Desc> ds, bool compute = false) { bind(c, ds.begin(), ds.size(), compute); }
void fullscreen(VkCommandBuffer c);
// ---- ускоряющие структуры ----
struct AS { VkAccelerationStructureKHR as = VK_NULL_HANDLE; Buffer buf; VkDeviceAddress addr = 0; };
// BLAS из треугольников (позиции float3 со смещением 0 и шагом stride)
// dst — собрать заново в ту же структуру (та же сетка: скелетные — каждый кадр); fast — быстрая сборка вместо быстрого обхода
AS buildBLAS(VkCommandBuffer c, VkDeviceAddress vtx, uint32_t nVerts, uint32_t stride, VkDeviceAddress idx, uint32_t nTris, bool opaque = true, AS* dst = nullptr, bool fast = false);
void destroy(AS& a);
// TLAS из экземпляров (буфер VkAccelerationStructureInstanceKHR на устройстве)
void buildTLAS(VkCommandBuffer c, AS& tlas, VkDeviceAddress instances, uint32_t count, uint32_t& capacity);
// ---- снимок ----
bool readback(Image& im, std::vector<uint8_t>& rgba);   // RGBA8
// ---- таймер GPU ----
float gpuMs();                                              // весь кадр (последний завершённый)
void gpuMark(VkCommandBuffer c, const char* name);          // метка после прохода (имя — статическая строка)
const std::vector<std::pair<const char*, float>>& gpuMarks();   // время каждого прохода (мс)
}
