#include "ui/settings_theme.h"
#include <algorithm>
#include <cmath>
namespace daw::ui {
static Theme g; static float g_scale = 1; static ImGuiStyle g_base; static bool g_have = false;
const Theme& theme() { return g; }
float px(float v) { return std::round(v * g_scale); }
ImFont* boldFont() { auto& f = ImGui::GetIO().Fonts->Fonts; return f.Size > 1 ? f[1] : f[0]; }
ImFont* monoFont() { auto& f = ImGui::GetIO().Fonts->Fonts; return f.Size > 2 ? f[2] : f[0]; }
static ImU32 hex(uint32_t c) { return IM_COL32(c >> 16 & 255, c >> 8 & 255, c & 255, 255); }
ImU32 rgb(uint32_t c) { return hex(c); }
ImU32 alpha(ImU32 c, float a) { return (c & 0x00ffffff) | (ImU32(std::clamp(float(c >> 24) * a, 0.f, 255.f)) << 24); }
ImU32 mixColour(ImU32 a, ImU32 b, float k) { ImU32 o = 0; for (int s = 0; s < 32; s += 8) o |= ImU32(float(a >> s & 255) + (float(b >> s & 255) - float(a >> s & 255)) * k + 0.5f) << s; return o; }
ImU32 inkOn(ImU32 c) { float l = .299f * float(c & 255) + .587f * float(c >> 8 & 255) + .114f * float(c >> 16 & 255); return l > 140 ? hex(0x14161a) : hex(0xf4f5f7); }
void applyTheme(App& app) {
  auto& s = ImGui::GetStyle(); if (!g_have) { g_base = s; g_have = true; }
  std::string name = app.settings["theme"].s("dark"); bool high = app.settings["contrast"].b(); g_scale = std::clamp(app.settings["uiScale"].f(1), .75f, 2.5f); g.dark = name != "light";
  if (g.dark) { g.back = hex(high ? 0x000000 : 0x1b1d21); g.panel = hex(high ? 0x0c0d0f : 0x22252a); g.raised = hex(high ? 0x23272d : 0x2f343b); g.slot = hex(high ? 0x000000 : 0x17191c); g.line = hex(high ? 0x8a929d : 0x363b43); g.text = hex(high ? 0xffffff : 0xe6e8eb); g.dim = hex(high ? 0xd0d5db : 0x979ea8);
    g.accent = hex(high ? 0xffc566 : 0xf2b45a); g.green = hex(high ? 0x6dff8c : 0x63c174); g.amber = hex(0xe9a23b); g.red = hex(high ? 0xff6b60 : 0xe5584f); g.blue = hex(high ? 0x7cc4ff : 0x5fa8dc); g.violet = hex(0xa98be0); g.meterBack = hex(high ? 0x000000 : 0x131518); }
  else { g.back = hex(high ? 0xffffff : 0xe6e8eb); g.panel = hex(high ? 0xffffff : 0xf3f4f6); g.raised = hex(high ? 0xf0f0f0 : 0xffffff); g.slot = hex(high ? 0xffffff : 0xdfe2e6); g.line = hex(high ? 0x4a5058 : 0xbfc5cd); g.text = hex(high ? 0x000000 : 0x1c2026); g.dim = hex(high ? 0x2c3138 : 0x59616c);
    g.accent = hex(high ? 0x8a5000 : 0xb8740f); g.green = hex(0x2c8a43); g.amber = hex(0xc07a10); g.red = hex(high ? 0xb01a10 : 0xcf3b31); g.blue = hex(0x2878b4); g.violet = hex(0x7452b8); g.meterBack = hex(0xc9ced5); }
  int m = int(app.settings["meterColours"].i(0)); // 0 green to red, 1 safe for colour-blind eyes, 2 one colour
  g.meterLow = hex(m == 1 ? 0x3f8fd0 : m == 2 ? 0x9aa4b0 : g.dark ? 0x4fae62 : 0x3b9a50); g.meterMid = hex(m == 1 ? 0xe3c04a : m == 2 ? 0xb9c1cb : 0xdcb545); g.meterHigh = hex(m == 1 ? 0xf07a2b : m == 2 ? 0xffffff : 0xe5584f);
  if (m == 2 && !g.dark) { g.meterLow = hex(0x59616c); g.meterMid = hex(0x3a4048); g.meterHigh = hex(0x101214); }
  ImGuiStyle n = g_base; n.FontSizeBase = s.FontSizeBase; n._NextFrameFontSizeBase = s._NextFrameFontSizeBase; n.FontScaleDpi = s.FontScaleDpi; n.ScaleAllSizes(g_scale); n.FontScaleMain = g_scale; auto c = [&](int i, ImU32 v) { n.Colors[i] = ImGui::ColorConvertU32ToFloat4(v); };
  ImU32 hov = mixColour(g.raised, g.text, .10f), act = mixColour(g.raised, g.text, .20f), deep = g.dark ? mixColour(g.back, IM_COL32(0, 0, 0, 255), .22f) : mixColour(g.back, IM_COL32(0, 0, 0, 255), .06f);
  c(ImGuiCol_Text, g.text); c(ImGuiCol_TextDisabled, g.dim); c(ImGuiCol_WindowBg, g.back); c(ImGuiCol_ChildBg, g.back); c(ImGuiCol_PopupBg, g.panel); c(ImGuiCol_Border, g.line); c(ImGuiCol_FrameBg, g.dark ? mixColour(g.back, g.text, .07f) : g.raised); c(ImGuiCol_FrameBgHovered, hov); c(ImGuiCol_FrameBgActive, act);
  c(ImGuiCol_TitleBg, deep); c(ImGuiCol_TitleBgActive, deep); c(ImGuiCol_TitleBgCollapsed, deep); c(ImGuiCol_MenuBarBg, deep); c(ImGuiCol_Button, g.raised); c(ImGuiCol_ButtonHovered, hov); c(ImGuiCol_ButtonActive, act); c(ImGuiCol_Header, mixColour(g.back, g.accent, .22f)); c(ImGuiCol_HeaderHovered, mixColour(g.back, g.text, .13f)); c(ImGuiCol_HeaderActive, mixColour(g.back, g.accent, .32f));
  c(ImGuiCol_CheckMark, g.accent); c(ImGuiCol_SliderGrab, g.accent); c(ImGuiCol_SliderGrabActive, g.accent); c(ImGuiCol_Tab, deep); c(ImGuiCol_TabHovered, hov); c(ImGuiCol_TabSelected, g.dark ? g.raised : g.back); c(ImGuiCol_TabDimmed, deep); c(ImGuiCol_TabDimmedSelected, mixColour(g.back, g.raised, .6f)); c(ImGuiCol_TabSelectedOverline, g.accent); c(ImGuiCol_TabDimmedSelectedOverline, alpha(g.accent, 0));
  c(ImGuiCol_Separator, g.line); c(ImGuiCol_DockingEmptyBg, deep); c(ImGuiCol_NavCursor, g.accent); c(ImGuiCol_PlotHistogram, g.accent); c(ImGuiCol_TextSelectedBg, alpha(g.accent, .4f)); c(ImGuiCol_ScrollbarBg, alpha(g.back, 0)); c(ImGuiCol_ScrollbarGrab, mixColour(g.back, g.text, .22f)); c(ImGuiCol_ScrollbarGrabHovered, mixColour(g.back, g.text, .32f)); c(ImGuiCol_ScrollbarGrabActive, mixColour(g.back, g.text, .42f)); c(ImGuiCol_TableHeaderBg, g.panel); c(ImGuiCol_TableBorderLight, g.line); c(ImGuiCol_TableBorderStrong, g.line); c(ImGuiCol_TableRowBgAlt, alpha(g.text, .025f)); c(ImGuiCol_ResizeGrip, alpha(g.line, 0)); c(ImGuiCol_ModalWindowDimBg, IM_COL32(0, 0, 0, 120));
  s = n;
}
void tip(App& app, const char* text, const char* command) {
  if (!app.settings["tooltips"].b(true) || !ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) return;
  std::string k; if (command) if (auto* c = app.command(command)) k = c->keys; if (!ImGui::BeginTooltip()) return;
  ImGui::PushTextWrapPos(px(320)); ImGui::TextUnformatted(text); if (!k.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, g.accent); ImGui::TextUnformatted(k.c_str()); ImGui::PopStyleColor(); } ImGui::PopTextWrapPos(); ImGui::EndTooltip();
}
void clipText(ImDrawList* d, ImVec2 a, ImVec2 b, ImU32 col, const std::string& t, float align, ImFont* f, float size) {
  if (t.empty() || b.x <= a.x) return; ImFont* font = f ? f : ImGui::GetFont(); float sz = size > 0 ? size : ImGui::GetFontSize(), w = b.x - a.x; ImVec2 m = font->CalcTextSizeA(sz, FLT_MAX, 0, t.c_str()); const char* end = t.c_str() + t.size(); std::string cut; const char* s = t.c_str();
  if (m.x > w) { float dots = font->CalcTextSizeA(sz, FLT_MAX, 0, "..").x; if (w <= dots) return; const char* rest = nullptr; font->CalcTextSizeA(sz, w - dots, 0, s, end, &rest); cut.assign(s, rest ? rest : end); while (!cut.empty() && cut.back() == ' ') cut.pop_back(); cut += ".."; s = cut.c_str(); end = s + cut.size(); m = font->CalcTextSizeA(sz, FLT_MAX, 0, s, end); align = 0; }
  d->AddText(font, sz, {std::floor(a.x + (w - m.x) * align), std::floor(a.y + (b.y - a.y - m.y) * .5f)}, col, s, end);
}
static bool press(const char* id, ImVec2 size, bool enabled, ImU32 fill, ImU32& ink, bool lit) {
  if (!enabled) ImGui::BeginDisabled(); bool hit = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav); if (!enabled) ImGui::EndDisabled();
  ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); auto* d = ImGui::GetWindowDrawList(); ImU32 f = lit ? fill : g.raised; if (ImGui::IsItemActive()) f = mixColour(f, g.text, .22f); else if (enabled && ImGui::IsItemHovered()) f = mixColour(f, g.text, .12f); if (!enabled) f = alpha(f, .5f);
  d->AddRectFilled(a, b, f, px(3)); if (!g.dark) d->AddRect(a, b, g.line, px(3)); ink = !enabled ? alpha(g.dim, .6f) : lit ? inkOn(fill) : g.text; return hit;
}
bool button(const char* id, const char* label, ImVec2 size, bool lit, ImU32 col, bool enabled) {
  ImU32 ink; bool hit = press(id, size, enabled, col ? col : g.accent, ink, lit); ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); clipText(ImGui::GetWindowDrawList(), {a.x + px(3), a.y}, {b.x - px(3), b.y}, ink, label, .5f); return hit;
}
bool iconButton(const char* id, const char*, Icon icon, ImVec2 size, bool lit, ImU32 col, bool enabled) {
  ImU32 c = col ? col : g.accent, ink; bool hit = press(id, size, enabled, c, ink, lit); if (icon == Icon::Record && !lit && enabled) ink = g.red; ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); drawIcon(ImGui::GetWindowDrawList(), icon, {(a.x + b.x) / 2, (a.y + b.y) / 2}, std::min(size.x, size.y) * .28f, ink); return hit;
}
void drawIcon(ImDrawList* d, Icon i, ImVec2 c, float r, ImU32 col) {
  float t = std::max(1.f, r * .22f); auto tri = [&](float x, float dir) { d->AddTriangleFilled({x - dir * r * .6f, c.y - r * .9f}, {x + dir * r * .6f, c.y}, {x - dir * r * .6f, c.y + r * .9f}, col); if (dir < 0) d->AddTriangleFilled({x + r * .6f, c.y + r * .9f}, {x - r * .6f, c.y}, {x + r * .6f, c.y - r * .9f}, col); };
  switch (i) {
  case Icon::Zero: d->AddRectFilled({c.x - r, c.y - r * .9f}, {c.x - r + t * 1.4f, c.y + r * .9f}, col); tri(c.x + r * .25f, -1); break;
  case Icon::End: d->AddRectFilled({c.x + r - t * 1.4f, c.y - r * .9f}, {c.x + r, c.y + r * .9f}, col); tri(c.x - r * .25f, 1); break;
  case Icon::Back: tri(c.x - r * .5f, -1); tri(c.x + r * .55f, -1); break;
  case Icon::Forward: tri(c.x - r * .55f, 1); tri(c.x + r * .5f, 1); break;
  case Icon::Stop: d->AddRectFilled({c.x - r * .75f, c.y - r * .75f}, {c.x + r * .75f, c.y + r * .75f}, col, r * .15f); break;
  case Icon::Play: d->AddTriangleFilled({c.x - r * .65f, c.y - r}, {c.x + r, c.y}, {c.x - r * .65f, c.y + r}, col); break;
  case Icon::Record: d->AddCircleFilled(c, r * .85f, col, 24); break;
  case Icon::Loop: { float w = r * 1.15f, h = r * .7f; d->AddRect({c.x - w, c.y - h}, {c.x + w, c.y + h}, col, h, 0, t); d->AddTriangleFilled({c.x - r * .35f, c.y - h - r * .42f}, {c.x + r * .35f, c.y - h}, {c.x - r * .35f, c.y - h + r * .42f}, col); break; }
  case Icon::Click: d->AddQuad({c.x - r * .8f, c.y + r}, {c.x + r * .8f, c.y + r}, {c.x + r * .35f, c.y - r}, {c.x - r * .35f, c.y - r}, col, t); d->AddLine({c.x, c.y + r * .5f}, {c.x + r * .85f, c.y - r * .8f}, col, t); break;
  case Icon::Count: for (int k = 0; k < 4; ++k) d->AddRectFilled({c.x - r + r * .55f * float(k), c.y - r * (k ? .45f : .9f)}, {c.x - r + r * .55f * float(k) + t, c.y + r * .8f}, col); break;
  case Icon::Gear: d->AddCircle(c, r * .55f, col, 20, t); for (int k = 0; k < 8; ++k) { float a = float(k) * .7854f; d->AddLine({c.x + std::cos(a) * r * .7f, c.y + std::sin(a) * r * .7f}, {c.x + std::cos(a) * r, c.y + std::sin(a) * r}, col, t); } break;
  case Icon::Plus: d->AddLine({c.x - r * .8f, c.y}, {c.x + r * .8f, c.y}, col, t); d->AddLine({c.x, c.y - r * .8f}, {c.x, c.y + r * .8f}, col, t); break;
  case Icon::Search: d->AddCircle({c.x - r * .2f, c.y - r * .2f}, r * .6f, col, 20, t); d->AddLine({c.x + r * .25f, c.y + r * .25f}, {c.x + r * .9f, c.y + r * .9f}, col, t * 1.3f); break;
  case Icon::Eye: d->AddEllipse(c, {r, r * .6f}, col, 0, 24, t); d->AddCircleFilled(c, r * .3f, col); break;
  case Icon::Lock: d->AddRectFilled({c.x - r * .7f, c.y - r * .1f}, {c.x + r * .7f, c.y + r * .9f}, col, r * .15f); d->AddCircle({c.x, c.y - r * .1f}, r * .45f, col, 16, t); break;
  case Icon::Snow: for (int k = 0; k < 3; ++k) { float a = float(k) * 1.0472f + .5236f; d->AddLine({c.x - std::cos(a) * r, c.y - std::sin(a) * r}, {c.x + std::cos(a) * r, c.y + std::sin(a) * r}, col, t); } break;
  case Icon::Speaker: d->AddRectFilled({c.x - r, c.y - r * .35f}, {c.x - r * .5f, c.y + r * .35f}, col); d->AddQuadFilled({c.x - r * .5f, c.y - r * .35f}, {c.x + r * .1f, c.y - r * .9f}, {c.x + r * .1f, c.y + r * .9f}, {c.x - r * .5f, c.y + r * .35f}, col); d->PathArcTo({c.x + r * .1f, c.y}, r * .75f, -.8f, .8f, 10); d->PathStroke(col, 0, t); break;
  }
}
bool textBox(const char* id, const char* hint, std::string& text, ImGuiInputTextFlags flags) { // grows with what is typed
  text.reserve(std::max<size_t>(text.capacity(), 32));
  return ImGui::InputTextWithHint(id, hint, text.data(), text.capacity() + 1, flags | ImGuiInputTextFlags_CallbackResize, [](ImGuiInputTextCallbackData* d) { if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) { auto& s = *static_cast<std::string*>(d->UserData); s.resize(size_t(d->BufTextLen)); d->Buf = s.data(); } return 0; }, &text);
}
static std::string g_said; void announce(App&, const std::string& text) { g_said = text; }
const std::string& announced() { return g_said; }
} // namespace daw::ui
