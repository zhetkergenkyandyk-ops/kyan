#include "swrt.h"
#include "../core/bvh.h"
#include <unordered_map>
#include <algorithm>
#include <cstring>

namespace swrt {
static uint32_t asU(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }
static float asF(uint32_t u) { float f; std::memcpy(&f, &u, 4); return f; }
static const uint32_t LEAF = 0x80000000u;

// сетка: узлы и треугольники с номерами относительно её начала (при сборке общего буфера к ним прибавляется смещение)
struct Entry { std::vector<vec4> data; uint32_t nodeWords = 0; AABB box; uint32_t base = 0; uint64_t used = 0; VkBuffer src = VK_NULL_HANDLE; bool placed = false; };
struct Pending { gpu::Buffer host; uint32_t nv = 0, stride = 0, cnt = 0; VkDeviceSize iAt = 0; uint64_t at = 0; VkBuffer src = VK_NULL_HANDLE; };
static std::unordered_map<uint64_t, Entry> s_ready;
static std::unordered_map<uint64_t, Pending> s_pend;
static gpu::Buffer s_buf; static size_t s_used = 0;   // общий буфер (в vec4) и сколько занято
static size_t s_garbage = 0; static bool s_rebuild = false; static uint64_t s_frame = 0;

// дерево сетки → vec4 (узлы, затем треугольники в порядке листьев); номера — от начала записи
static void flatten(const bvh::Tree& T, const std::vector<vec3>& P, const std::vector<uint32_t>& I, Entry& e) {
  uint32_t nn = (uint32_t)T.nodes.size(), triAt = nn * 2;
  e.data.assign(triAt + (size_t)T.ntri * 3, vec4(0, 0, 0, 0)); e.nodeWords = triAt; e.box = T.box;
  for (uint32_t i = 0; i < nn; i++) { const auto& n = T.nodes[i];
    uint32_t a, b; if (n.l < 0) { a = triAt + n.first * 3; b = n.count | LEAF; } else { a = (uint32_t)n.l * 2; b = (uint32_t)n.r * 2; }
    e.data[i * 2] = vec4(n.b.lo.x, n.b.lo.y, n.b.lo.z, asF(a)); e.data[i * 2 + 1] = vec4(n.b.hi.x, n.b.hi.y, n.b.hi.z, asF(b)); }
  for (uint32_t k = 0; k < T.ntri; k++) { uint32_t t = T.order[k]; vec3 a = P[I[t * 3]], b = P[I[t * 3 + 1]], c = P[I[t * 3 + 2]];
    e.data[triAt + k * 3] = vec4(a.x, a.y, a.z, asF(t)); e.data[triAt + k * 3 + 1] = vec4(b.x, b.y, b.z, 0); e.data[triAt + k * 3 + 2] = vec4(c.x, c.y, c.z, 0); }
}
// запись в общий буфер со смещением base: номера узлов и треугольников — абсолютные
static void place(Entry& e, std::vector<vec4>& out, uint32_t base) {
  e.base = base; size_t at = out.size(); out.insert(out.end(), e.data.begin(), e.data.end());
  for (uint32_t i = 0; i < e.nodeWords; i += 2) { vec4& A = out[at + i]; vec4& B = out[at + i + 1];
    A.w = asF(asU(A.w) + base); uint32_t b = asU(B.w); if (!(b & LEAF)) B.w = asF(b + base); }
  e.placed = true;
}
static void grow(size_t words) {
  if (s_buf.buf && s_buf.size >= words * 16) return;
  gpu::destroy(s_buf); s_buf = gpu::buffer(std::max<size_t>(words * 16 * 3 / 2, 4u << 20), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, true);
  s_rebuild = true;   // новый буфер — всё заново
}
static void rebuildAll() {
  std::vector<vec4> all; all.reserve(s_used);
  for (auto& kv : s_ready) place(kv.second, all, (uint32_t)all.size());
  grow(all.size() + 1); s_used = all.size(); s_garbage = 0; s_rebuild = false;
  if (!all.empty()) gpu::upload(s_buf, 0, all.data(), all.size() * 16);
}

void tick(uint64_t now) {
  if (now == s_frame) return; s_frame = now;
  for (auto it = s_pend.begin(); it != s_pend.end();) {
    Pending& p = it->second; if (s_frame < p.at + gpu::FRAMES + 2) { ++it; continue; }   // копия ещё не готова (кадр в полёте)
    std::vector<vec3> P(p.nv); std::vector<uint32_t> I(p.cnt);
    const uint8_t* m = p.host.map;
    if (m) { for (uint32_t i = 0; i < p.nv; i++) std::memcpy(&P[i], m + (size_t)i * p.stride, 12); std::memcpy(I.data(), m + p.iAt, (size_t)p.cnt * 4); }
    for (auto& x : I) x = std::min(x, p.nv ? p.nv - 1 : 0u);
    Entry e; e.src = p.src; e.used = s_frame;
    if (m && p.cnt >= 3) { bvh::Tree T; T.build(P.data(), I.data(), p.cnt / 3); if (!T.empty()) flatten(T, P, I, e); }
    gpu::destroy(p.host);
    if (!e.data.empty()) {
      std::vector<vec4> one; place(e, one, (uint32_t)s_used);
      if (!s_buf.buf || (s_used + one.size()) * 16 > s_buf.size) { s_ready[it->first] = std::move(e); grow(s_used + one.size() + 1); }
      else { gpu::upload(s_buf, s_used * 16, one.data(), one.size() * 16); s_used += one.size(); s_ready[it->first] = std::move(e); }
    }
    it = s_pend.erase(it);
  }
  // уборка: сетка не нужна 900 кадров — место в буфере освобождается при следующей пересборке
  if (s_frame % 120 == 0) for (auto it = s_ready.begin(); it != s_ready.end();) if (it->second.used + 900 < s_frame) { s_garbage += it->second.data.size(); it = s_ready.erase(it); } else ++it;
  if (s_garbage > (4u << 20) / 16 && s_garbage * 2 > s_used) s_rebuild = true;
  if (s_rebuild) rebuildAll();
}

bool blas(VkCommandBuffer c, uint64_t key, VkBuffer buf, VkDeviceSize vOff, uint32_t nv, uint32_t stride, VkDeviceSize iOff, uint32_t cnt,
          uint32_t& budget, uint32_t& root, AABB& box) {
  auto it = s_ready.find(key);
  if (it != s_ready.end()) { if (!it->second.placed) return false; it->second.used = s_frame; root = it->second.base; box = it->second.box; return true; }
  if (s_pend.count(key) || !buf || !nv || cnt < 3) return false;
  if (cnt / 3 > budget && budget < 1000000) return false;   // в этом кадре уже много запрошено — в следующих
  budget -= std::min(budget, cnt / 3);
  Pending p; p.nv = nv; p.stride = stride; p.cnt = cnt; p.at = s_frame; p.src = buf;
  VkDeviceSize vb = (VkDeviceSize)nv * stride; p.iAt = (vb + 15) / 16 * 16;
  p.host = gpu::buffer(p.iAt + (VkDeviceSize)cnt * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true, false);
  if (!p.host.buf || !p.host.map) { gpu::destroy(p.host); return false; }
  VkBufferCopy r[2] = {{vOff, p.host.off, vb}, {iOff, p.host.off + p.iAt, (VkDeviceSize)cnt * 4}};
  vkCmdCopyBuffer(c, buf, p.host.buf, 2, r);
  s_pend[key] = std::move(p);
  return false;
}

// верхний уровень: BVH по коробкам экземпляров (середина по длинной оси), листья — до 2 экземпляров
bool top(const std::vector<Inst>& inst, gpu::Desc& topD, gpu::Desc& botD) {
  if (inst.empty() || !s_buf.buf || s_rebuild) return false;
  size_t n = inst.size();
  std::vector<AABB> wb(n); std::vector<vec3> cen(n); std::vector<uint32_t> ord(n);
  for (size_t i = 0; i < n; i++) { const AABB& b = inst[i].box; AABB w;
    for (int k = 0; k < 8; k++) w.add(xformPoint(inst[i].M, {k & 1 ? b.hi.x : b.lo.x, k & 2 ? b.hi.y : b.lo.y, k & 4 ? b.hi.z : b.lo.z}));
    wb[i] = w; cen[i] = (w.lo + w.hi) * .5f; ord[i] = (uint32_t)i; }
  struct Nd { AABB b; int l = -1, r = -1; uint32_t first = 0, count = 0; };
  std::vector<Nd> nodes; nodes.reserve(n * 2);
  struct Job { int node; uint32_t first, count; }; std::vector<Job> st; nodes.push_back(Nd()); st.push_back({0, 0, (uint32_t)n});
  while (!st.empty()) {
    Job j = st.back(); st.pop_back(); AABB b, cb;
    for (uint32_t i = j.first; i < j.first + j.count; i++) { b.add(wb[ord[i]].lo); b.add(wb[ord[i]].hi); cb.add(cen[ord[i]]); }
    nodes[j.node].b = b; nodes[j.node].first = j.first; nodes[j.node].count = j.count;
    if (j.count <= 2) continue;
    vec3 e = cb.hi - cb.lo; int ax = e.x > e.y ? (e.x > e.z ? 0 : 2) : (e.y > e.z ? 1 : 2); uint32_t mid = j.first + j.count / 2;
    std::nth_element(ord.begin() + j.first, ord.begin() + mid, ord.begin() + j.first + j.count, [&](uint32_t a, uint32_t c) { return cen[a][ax] < cen[c][ax]; });
    int l = (int)nodes.size(); nodes.push_back(Nd()); int r = (int)nodes.size(); nodes.push_back(Nd());
    nodes[j.node].l = l; nodes[j.node].r = r;
    st.push_back({r, mid, j.first + j.count - mid}); st.push_back({l, j.first, mid - j.first});
  }
  uint32_t instAt = (uint32_t)nodes.size() * 2;
  std::vector<vec4> out(instAt + n * 7);
  for (size_t i = 0; i < nodes.size(); i++) { const Nd& d = nodes[i]; uint32_t a, b;
    if (d.l < 0) { a = instAt + d.first * 7; b = d.count | LEAF; } else { a = (uint32_t)d.l * 2; b = (uint32_t)d.r * 2; }
    out[i * 2] = vec4(d.b.lo.x, d.b.lo.y, d.b.lo.z, asF(a)); out[i * 2 + 1] = vec4(d.b.hi.x, d.b.hi.y, d.b.hi.z, asF(b)); }
  for (size_t k = 0; k < n; k++) { const Inst& I = inst[ord[k]]; mat4 W = inverse(I.M); vec4* o = &out[instAt + k * 7];
    for (int r = 0; r < 3; r++) { o[r] = vec4(W.m[0 * 4 + r], W.m[1 * 4 + r], W.m[2 * 4 + r], W.m[3 * 4 + r]); o[3 + r] = vec4(I.M.m[0 * 4 + r], I.M.m[1 * 4 + r], I.M.m[2 * 4 + r], I.M.m[3 * 4 + r]); }
    o[6] = vec4(asF(I.root), asF(I.custom), asF(I.mask), asF(I.alpha ? 1u : 0u)); }
  gpu::Slice s = gpu::scratch(out.size() * 16, 256); std::memcpy(s.ptr, out.data(), out.size() * 16);
  topD = gpu::Desc(); topD.binding = 25; topD.buf = s.buf; topD.off = s.off; topD.range = out.size() * 16;
  botD = gpu::Desc(); botD.binding = 29; botD.buf = s_buf.buf; botD.off = 0; botD.range = std::max<size_t>(s_used, 1) * 16;
  return true;
}
void forget(VkBuffer b) {
  if (!b) return;
  for (auto it = s_ready.begin(); it != s_ready.end();) if (it->second.src == b) { s_garbage += it->second.data.size(); it = s_ready.erase(it); } else ++it;
  for (auto it = s_pend.begin(); it != s_pend.end();) if (it->second.src == b) { gpu::destroy(it->second.host); it = s_pend.erase(it); } else ++it;
}
int meshes() { return (int)s_ready.size(); }
size_t bytes() { return s_buf.size; }
}
