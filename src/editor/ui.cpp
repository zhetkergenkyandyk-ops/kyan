#include "i18n.h"
#include "ui.h"
#include "../core/util.h"
#include "../gfx/res.h"
#ifndef __ANDROID__
#include <imgui_impl_glfw.h>
#endif
#include <stb_image.h>
#include <cstring>
#include <algorithm>
#include <unordered_map>
#ifndef __ANDROID__
#include <GLFW/glfw3.h>
#else
#include "../platform/app.h"
#include <imgui_internal.h>
#endif

#include "gen_icons.inc"
#include "gen_fonts.inc"

namespace ui {
ImFont* fontMain = nullptr; ImFont* fontBold = nullptr; ImFont* fontMono = nullptr; ImFont* fontTitle = nullptr; ImFont* fontHud = nullptr;
static VkPipeline s_pipe = VK_NULL_HANDLE; static uint32_t s_fontTex = 0, s_iconTex = 0; static float s_scale = 1;
static std::unordered_map<std::string, IconRect> s_icons;
static std::string s_ini;
float scale() { return s_scale; }

namespace col {
ImU32 base, dark1, dark2, dark3, accent, accent2, text, textDim, border, sel, axisX, axisY, axisZ;
}
static ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

// флаги текстуры кодируются в старших битах ImTextureID: бит 32 — непрозрачная (альфа = 1)
ImTextureID tex(uint32_t b) { return (ImTextureID)((uint64_t)b | (1ull << 32)); }
ImTextureID texAlpha(uint32_t b) { return (ImTextureID)(uint64_t)b; }

static void addFonts(float sz) {
  ImGuiIO& io = ImGui::GetIO(); io.Fonts->Clear();
  static const ImWchar lat[] = {0x0020, 0x024F, 0x2000, 0x22FF, 0x2190, 0x21FF, 0x25A0, 0x25FF, 0};
  static const ImWchar cyr[] = {0x0400, 0x052F, 0x2DE0, 0x2DFF, 0xA640, 0xA69F, 0};
  // расширения: казахский, украинский, сербский… (кириллица) и турецкий, польский, чешский, вьетнамский… (латиница)
  static const ImWchar latX[] = {0x0100, 0x024F, 0x0259, 0x0259, 0x1E00, 0x1EFF, 0x2C60, 0x2C7F, 0xA720, 0xA7FF, 0};
  static const ImWchar cyrX[] = {0x0400, 0x052F, 0x1C80, 0x1C8F, 0x2DE0, 0x2DFF, 0xA640, 0xA69F, 0};
  struct Src { const unsigned char* d; size_t n; };
  auto add = [&](Src a, Src b, Src ax, Src bx, float size) {
    ImFontConfig c; c.FontDataOwnedByAtlas = false; c.OversampleH = 2; c.OversampleV = 1; c.PixelSnapH = false;
    ImFont* f = io.Fonts->AddFontFromMemoryTTF((void*)a.d, (int)a.n, size, &c, lat);
    ImFontConfig m = c; m.MergeMode = true; io.Fonts->AddFontFromMemoryTTF((void*)b.d, (int)b.n, size, &m, cyr);
    io.Fonts->AddFontFromMemoryTTF((void*)bx.d, (int)bx.n, size, &m, cyrX);   // недостающие буквы: әғқңөұүһ…
    io.Fonts->AddFontFromMemoryTTF((void*)ax.d, (int)ax.n, size, &m, latX);   // ğşİ ąęł ő…
    return f;
  };
#define QF(x) Src{x, sizeof x}
  fontMain = add(QF(kFontSansLat), QF(kFontSansCyr), QF(kFontSansLatX), QF(kFontSansCyrX), sz);
  fontBold = add(QF(kFontBoldLat), QF(kFontBoldCyr), QF(kFontBoldLatX), QF(kFontBoldCyrX), sz);
  fontMono = add(QF(kFontMonoLat), QF(kFontMonoCyr), QF(kFontMonoLatX), QF(kFontMonoCyrX), sz);
  fontTitle = add(QF(kFontBoldLat), QF(kFontBoldCyr), QF(kFontBoldLatX), QF(kFontBoldCyrX), sz * 1.45f);
  fontHud = add(QF(kFontBoldLat), QF(kFontBoldCyr), QF(kFontBoldLatX), QF(kFontBoldCyrX), 48.f);   // надписи игры (масштабируются)
#undef QF
  io.FontDefault = fontMain;
  // символы, которых нет в подмножестве Noto Sans: → ✓ ● — рисуем сами
  struct CG { ImWchar c; int id; float size; }; std::vector<CG> cg;
  for (ImFont* f : {fontMain, fontBold, fontTitle, fontMono}) { float size = f == fontTitle ? sz * 1.45f : sz;
    for (ImWchar c : {(ImWchar)0x2192, (ImWchar)0x2713, (ImWchar)0x25CF}) { if (f == fontMono && f->FindGlyphNoFallback(c)) continue;
      int gw = (int)std::ceil(c == 0x2192 ? size * .78f : size * .62f);
      cg.push_back({c, io.Fonts->AddCustomRectFontGlyph(f, c, gw, (int)std::ceil(size), gw + size * .1f, {size * .05f, 0}), size}); } }
  unsigned char* px; int w, h; io.Fonts->GetTexDataAsRGBA32(&px, &w, &h);
  auto segD = [](float px_, float py, float ax, float ay, float bx, float by) { float vx = bx - ax, vy = by - ay, t = ((px_ - ax) * vx + (py - ay) * vy) / (vx * vx + vy * vy); t = t < 0 ? 0 : t > 1 ? 1 : t;
    float dx = px_ - ax - vx * t, dy = py - ay - vy * t; return std::sqrt(dx * dx + dy * dy); };
  for (auto& g : cg) { const ImFontAtlasCustomRect* r = io.Fonts->GetCustomRectByIndex(g.id); if (!r || !r->IsPacked()) continue;
    float W = r->Width, H = r->Height, th = std::max(1.2f, g.size * .075f), cy = H * .6f;
    for (int y = 0; y < r->Height; y++) for (int x = 0; x < r->Width; x++) { int cov = 0;
      for (int sy = 0; sy < 4; sy++) for (int sx = 0; sx < 4; sx++) { float X = x + (sx + .5f) / 4, Y = y + (sy + .5f) / 4; bool in = false;
        if (g.c == 0x2192) in = segD(X, Y, W * .06f, cy, W * .9f, cy) < th * .5f || segD(X, Y, W * .92f, cy, W * .62f, cy - H * .2f) < th * .5f || segD(X, Y, W * .92f, cy, W * .62f, cy + H * .2f) < th * .5f;
        else if (g.c == 0x2713) in = segD(X, Y, W * .1f, cy, W * .4f, cy + H * .17f) < th * .55f || segD(X, Y, W * .4f, cy + H * .17f, W * .92f, cy - H * .3f) < th * .55f;
        else { float dx = X - W * .5f, dy = Y - cy; in = dx * dx + dy * dy < (W * .36f) * (W * .36f); }
        cov += in; }
      unsigned char* d = px + ((r->Y + y) * w + r->X + x) * 4; d[0] = d[1] = d[2] = 255; d[3] = (unsigned char)(cov * 255 / 16); } }
  if (s_fontTex) gpu::freeTex(s_fontTex);
  s_fontTex = texFromRGBA(px, w, h, false, false, GL_CLAMP_TO_EDGE);
  io.Fonts->SetTexID(texAlpha(s_fontTex));
}

void applyTheme(float sc) {
  // тема Quanta: глубокий тёмно-синий, неоновый циан и фиолетовый (цвета логотипа)
  col::base = rgb(22, 31, 46); col::dark1 = rgb(15, 22, 34); col::dark2 = rgb(12, 18, 28); col::dark3 = rgb(8, 12, 20);
  col::accent = rgb(54, 214, 245); col::accent2 = rgb(150, 112, 255); col::text = rgb(214, 224, 238); col::textDim = rgb(124, 139, 163); col::border = rgb(38, 54, 78);
  col::sel = rgb(54, 214, 245, 56); col::axisX = rgb(255, 72, 96); col::axisY = rgb(120, 230, 60); col::axisZ = rgb(64, 150, 255);
  ImGuiStyle& s = ImGui::GetStyle(); s = ImGuiStyle();
  s.WindowPadding = {7, 7}; s.FramePadding = {7, 4}; s.ItemSpacing = {6, 5}; s.ItemInnerSpacing = {5, 4}; s.IndentSpacing = 14;
  s.ScrollbarSize = 10; s.GrabMinSize = 9; s.WindowBorderSize = 1; s.ChildBorderSize = 1; s.PopupBorderSize = 1; s.FrameBorderSize = 0; s.TabBorderSize = 0;
  s.WindowRounding = 6; s.ChildRounding = 5; s.FrameRounding = 5; s.PopupRounding = 6; s.ScrollbarRounding = 8; s.GrabRounding = 5; s.TabRounding = 5;
  s.WindowTitleAlign = {0, .5f}; s.WindowMenuButtonPosition = ImGuiDir_None; s.SeparatorTextBorderSize = 1; s.DockingSeparatorSize = 4;
  s.TabBarBorderSize = 1; s.TabBarOverlineSize = 2;
  ImVec4* c = s.Colors; auto V = [](ImU32 u) { return v4(u); };
  c[ImGuiCol_Text] = V(col::text); c[ImGuiCol_TextDisabled] = V(col::textDim);
  c[ImGuiCol_WindowBg] = V(col::base); c[ImGuiCol_ChildBg] = {0, 0, 0, 0}; c[ImGuiCol_PopupBg] = V(rgb(19, 28, 43, 250));
  c[ImGuiCol_Border] = V(col::border); c[ImGuiCol_BorderShadow] = {0, 0, 0, 0};
  c[ImGuiCol_FrameBg] = V(col::dark1); c[ImGuiCol_FrameBgHovered] = V(rgb(24, 36, 54)); c[ImGuiCol_FrameBgActive] = V(rgb(30, 44, 68));
  c[ImGuiCol_TitleBg] = V(col::dark2); c[ImGuiCol_TitleBgActive] = V(col::dark2); c[ImGuiCol_TitleBgCollapsed] = V(col::dark2);
  c[ImGuiCol_MenuBarBg] = V(col::dark3); c[ImGuiCol_ScrollbarBg] = {0, 0, 0, 0}; c[ImGuiCol_ScrollbarGrab] = V(rgb(44, 62, 90));
  c[ImGuiCol_ScrollbarGrabHovered] = V(rgb(60, 84, 120)); c[ImGuiCol_ScrollbarGrabActive] = V(col::accent);
  c[ImGuiCol_CheckMark] = V(col::accent); c[ImGuiCol_SliderGrab] = V(rgb(54, 214, 245, 200)); c[ImGuiCol_SliderGrabActive] = V(col::accent2);
  c[ImGuiCol_Button] = V(rgb(28, 42, 63)); c[ImGuiCol_ButtonHovered] = V(rgb(36, 56, 86)); c[ImGuiCol_ButtonActive] = V(rgb(74, 62, 140));
  c[ImGuiCol_Header] = V(rgb(54, 214, 245, 46)); c[ImGuiCol_HeaderHovered] = V(rgb(54, 214, 245, 22)); c[ImGuiCol_HeaderActive] = V(rgb(150, 112, 255, 80));
  c[ImGuiCol_Separator] = V(col::border); c[ImGuiCol_SeparatorHovered] = V(col::accent); c[ImGuiCol_SeparatorActive] = V(col::accent2);
  c[ImGuiCol_ResizeGrip] = {0, 0, 0, 0}; c[ImGuiCol_ResizeGripHovered] = V(col::accent); c[ImGuiCol_ResizeGripActive] = V(col::accent2);
  c[ImGuiCol_Tab] = V(col::dark2); c[ImGuiCol_TabHovered] = V(rgb(30, 44, 66)); c[ImGuiCol_TabSelected] = V(col::base); c[ImGuiCol_TabSelectedOverline] = V(col::accent);
  c[ImGuiCol_TabDimmed] = V(col::dark2); c[ImGuiCol_TabDimmedSelected] = V(col::base); c[ImGuiCol_TabDimmedSelectedOverline] = V(rgb(150, 112, 255, 160));
  c[ImGuiCol_DockingPreview] = V(rgb(54, 214, 245, 90)); c[ImGuiCol_DockingEmptyBg] = V(col::dark3);
  c[ImGuiCol_TableHeaderBg] = V(col::dark1); c[ImGuiCol_TableBorderStrong] = V(col::border); c[ImGuiCol_TableBorderLight] = V(rgb(30, 42, 62));
  c[ImGuiCol_TableRowBg] = {0, 0, 0, 0}; c[ImGuiCol_TableRowBgAlt] = V(rgb(255, 255, 255, 7));
  c[ImGuiCol_TextSelectedBg] = V(rgb(54, 214, 245, 80)); c[ImGuiCol_DragDropTarget] = V(col::accent2); c[ImGuiCol_NavHighlight] = V(col::accent);
  c[ImGuiCol_ModalWindowDimBg] = {0.02f, 0.03f, 0.06f, .6f}; c[ImGuiCol_PlotHistogram] = V(col::accent2); c[ImGuiCol_PlotLines] = V(col::accent);
  s.ScaleAllSizes(sc);
}

bool init(GLFWwindow* w, float sc, const std::string& iniPath) {
  s_scale = sc; s_ini = iniPath;
  IMGUI_CHECKVERSION(); ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
  io.ConfigWindowsMoveFromTitleBarOnly = true; io.ConfigDockingWithShift = false;
  io.IniFilename = s_ini.empty() ? nullptr : s_ini.c_str();
  io.BackendRendererName = "quanta_vulkan"; io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;
  applyTheme(sc);
  addFonts(std::round(15.f * sc));
  i18n::init();   // язык интерфейса (перевод подставляется при рисовании текста)
  // иконки
  int iw, ih, ic; uint8_t* px = stbi_load_from_memory(kIconAtlasPng, (int)sizeof kIconAtlasPng, &iw, &ih, &ic, 4);
  if (px) { s_iconTex = texFromRGBA(px, iw, ih, false, false, GL_CLAMP_TO_EDGE); stbi_image_free(px); }
  for (auto& r : kIconRects) s_icons[r.name] = r;
#ifndef __ANDROID__
  ImGui_ImplGlfw_InitForOther(w, true);
#else
  (void)w; io.BackendPlatformName = "quanta_android"; io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
#endif
  gpu::PipeDesc d; d.vs = "imgui.vert"; d.fs = "imgui.frag"; d.colors = {VK_FORMAT_R8G8B8A8_UNORM}; d.blend = gpu::B_ALPHA; d.vl = gpu::VL_IMGUI;
  s_pipe = gpu::graphics(d);
  return s_pipe != VK_NULL_HANDLE;
}
#ifndef __ANDROID__
void shutdown() { ImGui_ImplGlfw_Shutdown(); ImGui::DestroyContext(); }
void newFrame() { ImGui_ImplGlfw_NewFrame(); ImGui::NewFrame(); }
#else
// Android без Vulkan 1.3: текст рисуется процессором прямо в буфер окна (RGBA8), шрифт — тот же, что в интерфейсе
void cpuText(uint32_t* px, int w, int h, int stride, const std::string& text, float size) {
  static ImFontAtlas* atlas = nullptr; static ImFont* f = nullptr; static float made = 0;
  if (!atlas || made != size) {
    delete atlas; atlas = new ImFontAtlas(); made = size;
    static const ImWchar lat[] = {0x0020, 0x024F, 0x2000, 0x206F, 0}; static const ImWchar cyr[] = {0x0400, 0x052F, 0};
    ImFontConfig c; c.FontDataOwnedByAtlas = false; c.OversampleH = c.OversampleV = 1; c.PixelSnapH = true; f = atlas->AddFontFromMemoryTTF((void*)kFontSansLat, (int)sizeof kFontSansLat, size, &c, lat);
    ImFontConfig m = c; m.MergeMode = true; atlas->AddFontFromMemoryTTF((void*)kFontSansCyr, (int)sizeof kFontSansCyr, size, &m, cyr);
    atlas->AddFontFromMemoryTTF((void*)kFontSansCyrX, (int)sizeof kFontSansCyrX, size, &m, cyr);
  }
  unsigned char* a; int aw, ah; atlas->GetTexDataAsAlpha8(&a, &aw, &ah);
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) px[y * stride + x] = 0xFF1C1610u;   // тёмно-синий фон (ABGR)
  float margin = size * 2, x = margin, y = margin, lineH = size * 1.35f;
  const char* t = text.c_str(); const char* end = t + text.size();
  auto wordWidth = [&](const char* p) { float ww = 0; while (p < end && *p != ' ' && *p != '\n') { unsigned c; p += ImTextCharFromUtf8(&c, p, end); ww += f->FindGlyph((ImWchar)c)->AdvanceX; } return ww; };
  while (t < end) {
    if (*t == '\n') { x = margin; y += lineH; t++; continue; }
    if (*t == ' ' && x + wordWidth(t + 1) + f->FindGlyph(' ')->AdvanceX > w - margin) { x = margin; y += lineH; t++; continue; }
    unsigned c; t += ImTextCharFromUtf8(&c, t, end); const ImFontGlyph* g = f->FindGlyph((ImWchar)c); if (!g) continue;
    int gx0 = (int)(x + g->X0), gy0 = (int)(y + g->Y0), gw = (int)(g->X1 - g->X0), gh = (int)(g->Y1 - g->Y0);
    for (int j = 0; j < gh; j++) for (int i = 0; i < gw; i++) {
      int X = gx0 + i, Y = gy0 + j; if (X < 0 || Y < 0 || X >= w || Y >= h) continue;
      int ax = std::min(aw - 1, (int)((g->U0 + (g->U1 - g->U0) * (i + .5f) / gw) * aw)), ay = std::min(ah - 1, (int)((g->V0 + (g->V1 - g->V0) * (j + .5f) / gh) * ah));
      unsigned al = a[ay * aw + ax]; if (!al) continue;
      uint32_t& d = px[Y * stride + X]; unsigned r = d & 255, gg = (d >> 8) & 255, b = (d >> 16) & 255;
      r += (235 - (int)r) * al / 255; gg += (238 - (int)gg) * al / 255; b += (245 - (int)b) * al / 255;
      d = 0xFF000000u | (b << 16) | (gg << 8) | r;
    }
    x += g->AdvanceX;
  }
}
// Android: размер экрана, время и касание (как левая кнопка мыши) — из app
void shutdown() { ImGui::DestroyContext(); }
void newFrame() {
  ImGuiIO& io = ImGui::GetIO(); static double last = app::time(); double t = app::time();
  io.DisplaySize = {(float)std::max(app::width, 1), (float)std::max(app::height, 1)}; io.DeltaTime = (float)std::max(t - last, 1e-4); last = t;
  io.AddMousePosEvent((float)app::in.mx, (float)app::in.my); io.AddMouseButtonEvent(0, app::in.mb[0]);
  ImGui::NewFrame();
}
#endif

void render(VkCommandBuffer c, gpu::Image& target, ImVec4 clear) {
  ImGui::Render(); ImDrawData* dd = ImGui::GetDrawData();
  VkClearValue cv{}; cv.color = {{clear.x, clear.y, clear.z, 1}};
  gpu::Att a{&target, -1, true, cv};
  // все картинки, показанные в интерфейсе, должны быть в режиме чтения (виды рендерятся в этом же кадре)
  gpu::beginPass(c, {a}, nullptr, target.w, target.h);
  if (dd && dd->TotalVtxCount > 0) {
    gpu::Slice vs = gpu::scratch((size_t)dd->TotalVtxCount * sizeof(ImDrawVert), 256), is = gpu::scratch((size_t)dd->TotalIdxCount * sizeof(ImDrawIdx), 256);
    size_t vo = 0, io = 0;
    for (int n = 0; n < dd->CmdListsCount; n++) { const ImDrawList* l = dd->CmdLists[n];
      std::memcpy(vs.ptr + vo, l->VtxBuffer.Data, l->VtxBuffer.Size * sizeof(ImDrawVert)); std::memcpy(is.ptr + io, l->IdxBuffer.Data, l->IdxBuffer.Size * sizeof(ImDrawIdx));
      vo += l->VtxBuffer.Size * sizeof(ImDrawVert); io += l->IdxBuffer.Size * sizeof(ImDrawIdx); }
    gpu::bindPipe(c, s_pipe);
    vkCmdBindVertexBuffers(c, 0, 1, &vs.buf, &vs.off); vkCmdBindIndexBuffer(c, is.buf, is.off, sizeof(ImDrawIdx) == 2 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32);
    struct PC { float sx, sy, tx, ty; uint32_t tex, flags; } pc;
    ImVec2 fbs = dd->FramebufferScale; ImVec2 dp = dd->DisplayPos;
    float W = dd->DisplaySize.x, H = dd->DisplaySize.y;
    pc.sx = 2.f / W; pc.sy = 2.f / H; pc.tx = -1.f - dp.x * pc.sx; pc.ty = -1.f - dp.y * pc.sy;
    VkViewport vp{0, 0, (float)target.w, (float)target.h, 0, 1}; vkCmdSetViewport(c, 0, 1, &vp);
    int gv = 0, gi = 0;
    for (int n = 0; n < dd->CmdListsCount; n++) { const ImDrawList* l = dd->CmdLists[n];
      for (int ci = 0; ci < l->CmdBuffer.Size; ci++) { const ImDrawCmd& cmd = l->CmdBuffer[ci];
        if (cmd.UserCallback) { if (cmd.UserCallback != ImDrawCallback_ResetRenderState) cmd.UserCallback(l, &cmd); continue; }
        ImVec2 mn((cmd.ClipRect.x - dp.x) * fbs.x, (cmd.ClipRect.y - dp.y) * fbs.y), mx((cmd.ClipRect.z - dp.x) * fbs.x, (cmd.ClipRect.w - dp.y) * fbs.y);
        mn.x = std::max(mn.x, 0.f); mn.y = std::max(mn.y, 0.f); mx.x = std::min(mx.x, (float)target.w); mx.y = std::min(mx.y, (float)target.h);
        if (mx.x <= mn.x || mx.y <= mn.y) continue;
        VkRect2D sc{{(int32_t)mn.x, (int32_t)mn.y}, {(uint32_t)(mx.x - mn.x), (uint32_t)(mx.y - mn.y)}}; vkCmdSetScissor(c, 0, 1, &sc);
        uint64_t t = (uint64_t)cmd.GetTexID(); pc.tex = (uint32_t)(t & 0xffffffffu); pc.flags = (uint32_t)(t >> 32);
        gpu::push(c, &pc, sizeof(pc));
        vkCmdDrawIndexed(c, cmd.ElemCount, 1, cmd.IdxOffset + gi, (int32_t)(cmd.VtxOffset + gv), 0);
      }
      gv += l->VtxBuffer.Size; gi += l->IdxBuffer.Size; }
  }
  gpu::endPass(c);
}

Icon icon(const char* name, bool big) {
  Icon r; std::string k = std::string(name) + (big || s_scale > 1.3f ? "@2" : "@1");
  auto it = s_icons.find(k); if (it == s_icons.end()) { it = s_icons.find(std::string(name) + "@1"); if (it == s_icons.end()) it = s_icons.find(name); }
  if (it == s_icons.end()) return r;
  const IconRect& q = it->second; r.tex = texAlpha(s_iconTex);
  r.uv0 = {(float)q.x / kIconAtlasW, (float)q.y / kIconAtlasH}; r.uv1 = {(float)(q.x + q.w) / kIconAtlasW, (float)(q.y + q.h) / kIconAtlasH};
  r.w = (float)q.w; r.h = (float)q.h; r.ok = true; return r;
}
void image(const char* name, float size, ImU32 tint) {
  Icon i = icon(name, size > 20 * s_scale); float s = size > 0 ? size : 16 * s_scale;
  if (!i.ok) { ImGui::Dummy({s, s}); return; }
  ImGui::Image(i.tex, {s, s}, i.uv0, i.uv1, v4(tint));
}
bool iconButton(const char* id, const char* iconName, const char* tip, bool active, float size) {
  Icon i = icon(iconName); float s = size > 0 ? size : 16 * s_scale;
  ImGui::PushID(id);
  if (active) ImGui::PushStyleColor(ImGuiCol_Button, v4(rgb(54, 214, 245, 50)));
  else ImGui::PushStyleColor(ImGuiCol_Button, {0, 0, 0, 0});
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, v4(rgb(255, 255, 255, 25))); ImGui::PushStyleColor(ImGuiCol_ButtonActive, v4(rgb(150, 112, 255, 110)));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {4 * s_scale, 4 * s_scale});
  bool r = i.ok ? ImGui::ImageButton("##b", i.tex, {s, s}, i.uv0, i.uv1, {0, 0, 0, 0}, active ? v4(col::accent) : ImVec4(1, 1, 1, 1)) : ImGui::Button(iconName);
  ImGui::PopStyleVar(); ImGui::PopStyleColor(3);
  if (tip && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", tip);
  ImGui::PopID(); return r;
}
void tooltip(const char* t) { if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", t); }
float frameStats(ImDrawList* dl, ImVec2 pos, float s, float graphW) {
  static gpu::FrameLows L; static double at = -1; double now = ImGui::GetTime();
  if (now - at > .5 || now < at) { L = gpu::frameLows(); at = now; }   // пересчёт дважды в секунду — цифры не мельтешат
  char b[160];
  if (L.n < 2) snprintf(b, sizeof b, "Кадров пока мало для 1%% low");
  else snprintf(b, sizeof b, "%.0f к/с   1%% low: %.0f   0,1%% low: %.0f   худший кадр: %.1f мс", L.avgFps, L.low1, L.low01, L.maxMs);
  ImVec2 ts = ImGui::CalcTextSize(b); float gw = graphW > 0 ? graphW : std::max(ts.x, 260 * s), gh = 46 * s, pad = 4 * s;
  dl->AddRectFilled({pos.x - pad, pos.y - pad * .5f}, {pos.x + gw + pad, pos.y + ts.y + gh + pad * 2.5f}, IM_COL32(20, 22, 28, 170), 3 * s);
  ImU32 tc = L.n >= 2 && L.low1 < L.avgFps * .7f ? IM_COL32(255, 214, 120, 255) : IM_COL32(200, 230, 255, 255);   // 1% low сильно ниже среднего — заметные рывки
  dl->AddText(pos, tc, b);
  float v[1024]; int n = gpu::frameHistory(v, 1024); int show = std::min(n, std::max((int)(gw / (2 * s)), 8)); if (show < 2) return ts.y + gh + pad * 2;
  const float* w = v + (n - show);
  float med[1024]; std::copy(w, w + show, med); std::nth_element(med, med + show / 2, med + show); float m = std::max(med[show / 2], .1f);
  float top = std::max(m * 2.5f, 1.f);   // шкала: 2,5 медианы — пики видны, а обычные кадры — на одной высоте
  ImVec2 g0{pos.x, pos.y + ts.y + pad}; float bw = gw / show;
  dl->AddLine({g0.x, g0.y + gh - gh * m / top}, {g0.x + gw, g0.y + gh - gh * m / top}, IM_COL32(255, 255, 255, 40));   // медиана
  for (int i = 0; i < show; i++) {
    float h = std::min(w[i] / top, 1.f) * gh; ImU32 c = w[i] > m * 2 ? IM_COL32(255, 90, 80, 230) : w[i] > m * 1.5f ? IM_COL32(255, 200, 90, 220) : IM_COL32(110, 200, 140, 200);
    dl->AddRectFilled({g0.x + i * bw, g0.y + gh - h}, {g0.x + (i + 1) * bw - (bw > 2 ? 1 : 0), g0.y + gh}, c);
  }
  return ts.y + gh + pad * 2.5f;
}
// 1234567 → «1 234 567»
static void groupDigits(long long n, char* out, size_t cap) {
  char t[32]; snprintf(t, sizeof t, "%lld", std::max(n, 0LL)); size_t L = strlen(t), o = 0;
  for (size_t i = 0; i < L && o + 2 < cap; i++) { if (i && (L - i) % 3 == 0) out[o++] = ' '; out[o++] = t[i]; }
  out[o] = 0;
}
void polyCounter(ImDrawList* dl, ImVec2 br, long long frameTris, long long sceneTris, float s) {
  const char* lab[2] = {"Полигонов в кадре", "в сцене"}; char num[2][40]; groupDigits(frameTris, num[0], sizeof num[0]); groupDigits(sceneTris, num[1], sizeof num[1]);
  float lw = 0, nw = 0, lh = ImGui::GetTextLineHeight();
  for (int i = 0; i < 2; i++) { lw = std::max(lw, ImGui::CalcTextSize(lab[i]).x); nw = std::max(nw, ImGui::CalcTextSize(num[i]).x); }
  float pad = 6 * s, gap = 10 * s, m = 8 * s, bw = lw + gap + nw + pad * 2, bh = lh * 2 + 2 * s + pad * 2;
  ImVec2 a{br.x - m - bw, br.y - m - bh};
  dl->AddRectFilled(a, {a.x + bw, a.y + bh}, IM_COL32(20, 22, 28, 170), 3 * s);
  for (int i = 0; i < 2; i++) {
    float y = a.y + pad + i * (lh + 2 * s);
    dl->AddText({a.x + pad + lw - ImGui::CalcTextSize(lab[i]).x, y}, IM_COL32(150, 160, 178, 255), lab[i]);                // подписи — по правому краю своего столбца
    dl->AddText({a.x + bw - pad - ImGui::CalcTextSize(num[i]).x, y}, i == 0 ? IM_COL32(200, 230, 255, 255) : IM_COL32(170, 190, 215, 255), num[i]);   // числа — по правому краю
  }
}
}
