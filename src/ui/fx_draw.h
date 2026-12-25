#pragma once
// Colours and small drawing helpers for the effect window's pictures. All colours come from the theme, so light and dark both work.
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
namespace daw::fx {
inline ImVec4 blend(ImVec4 a, ImVec4 b, float t) { return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t}; }
inline ImU32 u32(ImVec4 c, float a = 1) { c.w *= a; return ImGui::ColorConvertFloat4ToU32(c); }
struct Ink {
  ImVec4 text, dim, bg, field, line, accent, in, out, cut, good; bool light;
  Ink() {
    auto& c = ImGui::GetStyle().Colors; text = c[ImGuiCol_Text]; ImVec4 w = c[ImGuiCol_WindowBg]; light = w.x + w.y + w.z > 1.5f; dim = c[ImGuiCol_TextDisabled]; bg = blend(w, light ? ImVec4(1, 1, 1, 1) : ImVec4(0, 0, 0, 1), light ? .5f : .3f); bg.w = 1; field = c[ImGuiCol_FrameBg]; line = c[ImGuiCol_Border]; accent = c[ImGuiCol_CheckMark];
    in = light ? ImVec4(.42f, .50f, .60f, 1) : ImVec4(.44f, .55f, .67f, 1); out = accent; cut = light ? ImVec4(.80f, .28f, .22f, 1) : ImVec4(.92f, .42f, .36f, 1); good = light ? ImVec4(.16f, .55f, .35f, 1) : ImVec4(.38f, .76f, .52f, 1);
  }
};
inline ImU32 bandColour(int k, float a = 1) { static const ImVec4 c[8] = {{.95f, .47f, .42f, 1}, {.96f, .66f, .32f, 1}, {.88f, .82f, .36f, 1}, {.50f, .80f, .44f, 1}, {.33f, .78f, .74f, 1}, {.38f, .64f, .95f, 1}, {.62f, .54f, .95f, 1}, {.90f, .50f, .82f, 1}}; return u32(c[k & 7], a); }
struct Plot { // a framed picture with axes; x and y are values, mapped by the two functions below
  ImVec2 a, b; ImDrawList* dl; float s; // corners of the inside, scale
  Plot(ImVec2 size, float scale, float left = 0, float bottom = 0, float right = 0) : s(scale) { ImVec2 o = ImGui::GetCursorScreenPos(); dl = ImGui::GetWindowDrawList(); Ink k; dl->AddRectFilled(o, {o.x + size.x, o.y + size.y}, u32(k.bg), 6 * s); dl->AddRect(o, {o.x + size.x, o.y + size.y}, u32(k.line), 6 * s); a = {o.x + (6 + left) * s, o.y + 6 * s}; b = {o.x + size.x - (6 + right) * s, o.y + size.y - (6 + bottom) * s}; dl->PushClipRect({o.x + 1, o.y + 1}, {o.x + size.x - 1, o.y + size.y - 1}, true); }
  ~Plot() { dl->PopClipRect(); } Plot(const Plot&) = delete; Plot& operator=(const Plot&) = delete;
  float w() const { return b.x - a.x; } float h() const { return b.y - a.y; }
  float logX(float v, float lo, float hi) const { return a.x + w() * std::log(v / lo) / std::log(hi / lo); }
  float fromLogX(float px, float lo, float hi) const { return lo * std::pow(hi / lo, std::clamp((px - a.x) / w(), 0.f, 1.f)); }
  float linX(float v, float lo, float hi) const { return a.x + w() * (v - lo) / (hi - lo); }
  float y(float v, float lo, float hi) const { return b.y - h() * (v - lo) / (hi - lo); }
  float fromY(float py, float lo, float hi) const { return lo + (hi - lo) * std::clamp((b.y - py) / h(), 0.f, 1.f); }
  void label(float x, float yy, const char* t, ImU32 c, float ax = 0, float ay = 0, float size = 11) const { auto* f = ImGui::GetFont(); ImVec2 z = f->CalcTextSizeA(size * s, 1e9f, 0, t); dl->AddText(f, size * s, {x - z.x * ax, yy - z.y * ay}, c, t); }
  void freqGrid(float lo, float hi, bool text = true) const { Ink k; static const float major[] = {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 40000}; for (float f : major) if (f >= lo && f <= hi) { float x = std::round(logX(f, lo, hi)); dl->AddLine({x, a.y}, {x, b.y}, u32(k.line, .7f)); if (text) { char t[16]; if (f >= 1000) snprintf(t, 16, "%gk", double(f / 1000)); else snprintf(t, 16, "%g", double(f)); label(std::clamp(x, a.x + 6 * s, b.x - 8 * s), b.y + 3 * s, t, u32(k.dim), .5f); } } }
  void line(const std::vector<ImVec2>& p, ImU32 c, float width = 1.5f) const { dl->AddPolyline(p.data(), int(p.size()), c, 0, width * s); }
  void fill(const std::vector<ImVec2>& p, float base, ImU32 c) const { for (size_t i = 1; i < p.size(); ++i) dl->AddQuadFilled(p[i - 1], p[i], {p[i].x, base}, {p[i - 1].x, base}, c); } // between the line and a level
};
inline void smallText(const char* t, ImVec2 at, ImU32 c, float size) { ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), size, at, c, t); }
} // namespace daw::fx
