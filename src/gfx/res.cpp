#include "res.h"
#include "../core/util.h"
#include <stb_image.h>
#include <map>
#include <memory>
#include <cmath>

static std::map<GLuint, std::unique_ptr<gpu::Image>> s_tex;

int texMaxSize = 0;
GLuint texFromRGBA(const uint8_t* rgba, int w, int h, bool srgb, bool mips, GLenum wrap) {
  if (!gpu::dev || w <= 0 || h <= 0) return 0;
  std::vector<uint8_t> small; while (mips && texMaxSize > 0 && std::max(w, h) > texMaxSize && w > 1 && h > 1) { const int W = w / 2, H = h / 2; std::vector<uint8_t> o((size_t)W * H * 4); for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) for (int c = 0; c < 4; c++) { const uint8_t* q = rgba + ((size_t)(y * 2) * w + x * 2) * 4 + c; o[((size_t)y * W + x) * 4 + c] = (uint8_t)((q[0] + q[4] + q[(size_t)w * 4] + q[(size_t)w * 4 + 4] + 2) / 4); } small.swap(o); rgba = small.data(); w = W; h = H; }
  uint32_t ml = mips ? 1 + (uint32_t)std::floor(std::log2((float)std::max(w, h))) : 1;
  auto im = std::make_unique<gpu::Image>(gpu::image((uint32_t)w, (uint32_t)h, srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM,
                                                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, ml));
  if (!im->img) return 0;
  gpu::uploadImage(*im, rgba, (size_t)w * h * 4, ml > 1);
  GLuint id = gpu::addTex(im->view, wrap == GL_CLAMP_TO_EDGE ? gpu::S_LINEAR_CLAMP : gpu::S_LINEAR_REPEAT);
  im->tex = id; s_tex[id] = std::move(im); return id;
}
GLuint texFromMips(const std::vector<std::vector<uint8_t>>& levels, int w, int h, bool srgb, GLenum wrap) {
  if (!gpu::dev || w <= 0 || h <= 0 || levels.empty()) return 0;
  if (texMaxSize > 0 && levels.size() > 1 && std::max(w, h) > texMaxSize) return texFromMips({levels.begin() + 1, levels.end()}, std::max(w / 2, 1), std::max(h / 2, 1), srgb, wrap);
  auto im = std::make_unique<gpu::Image>(gpu::image((uint32_t)w, (uint32_t)h, srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM,
                                                    VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, (uint32_t)levels.size()));
  if (!im->img) return 0;
  std::vector<std::pair<const void*, size_t>> lv; for (auto& l : levels) lv.push_back({l.data(), l.size()});
  gpu::uploadImageMips(*im, lv);
  GLuint id = gpu::addTex(im->view, wrap == GL_CLAMP_TO_EDGE ? gpu::S_LINEAR_CLAMP : gpu::S_LINEAR_REPEAT);
  im->tex = id; s_tex[id] = std::move(im); return id;
}
GLuint texFromFile(const std::string& path, bool srgb, int* ow, int* oh) {
  std::vector<uint8_t> b; if (!fs::readBytes(path, b)) { logw("нет картинки %s", path.c_str()); return 0; }
  int w, h, c; uint8_t* px = stbi_load_from_memory(b.data(), (int)b.size(), &w, &h, &c, 4); if (!px) return 0;
  GLuint t = texFromRGBA(px, w, h, srgb); stbi_image_free(px); if (ow) *ow = w; if (oh) *oh = h; return t;
}
gpu::Image* texImage(GLuint id) { auto it = s_tex.find(id); return it == s_tex.end() ? nullptr : it->second.get(); }

// ---- общий буфер геометрии ----
static std::vector<std::unique_ptr<gpu::Buffer>> s_geo; static VkDeviceSize s_geoUsed = 0; static const VkDeviceSize GEO = 128ull << 20;
GeoAlloc geoAlloc(VkDeviceSize n) {
  n = (n + 255) / 256 * 256;
  if (s_geo.empty() || s_geoUsed + n > s_geo.back()->size) {
    VkBufferUsageFlags u = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (gpu::rtSupported) u |= VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR;
    s_geo.push_back(std::make_unique<gpu::Buffer>(gpu::buffer(std::max(GEO, n), u, false, true))); s_geoUsed = 0;
  }
  GeoAlloc a; a.owner = s_geo.back().get(); a.buf = a.owner->buf; a.off = s_geoUsed; a.addr = a.owner->addr + s_geoUsed; s_geoUsed += n; return a;
}
void geoUpload(const GeoAlloc& a, const void* data, size_t n) { if (a.owner) gpu::upload(*a.owner, a.off, data, n); }
