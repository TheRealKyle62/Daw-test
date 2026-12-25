#pragma once
// Colours, sizes, tooltips and a few small controls shared by the screens. Read theme() while drawing and it follows the chosen theme.
#include "app/app.h"
#include "imgui.h"
#include <string>
namespace daw::ui {
struct Theme {
  bool dark = true;
  ImU32 back, panel, raised, slot, line, text, dim;            // window, strip or box, button, empty hole, borders, words, quiet words
  ImU32 accent, green, amber, red, blue, violet;               // amber accent, play, warn, record and mute, solo-safe blue, automation
  ImU32 meterLow, meterMid, meterHigh, meterBack;
};
const Theme& theme();
void applyTheme(App& app);                                     // after "theme", "uiScale", "contrast" or "meterColours" change in settings
float px(float v);                                             // a size at 100 %, in pixels of the chosen interface scale
ImFont* boldFont(); ImFont* monoFont();
ImU32 mixColour(ImU32 a, ImU32 b, float k); ImU32 alpha(ImU32 c, float a);
ImU32 rgb(uint32_t argb);                                      // Track::color for drawing
ImU32 inkOn(ImU32 back);                                       // black or white, whichever reads better

// Tooltip for the last item: the text, and the shortcut of the command when it has one. Can be turned off in Settings.
void tip(App& app, const char* text, const char* command = nullptr);
// Flat button that can be lit. Returns true when pressed. Works with the keyboard and is announced by name.
bool button(const char* id, const char* label, ImVec2 size, bool lit = false, ImU32 colour = 0, bool enabled = true);
enum class Icon { Zero, Back, Stop, Play, Forward, End, Record, Loop, Click, Count, Gear, Plus, Search, Eye, Lock, Snow, Speaker };
bool iconButton(const char* id, const char* name, Icon icon, ImVec2 size, bool lit = false, ImU32 colour = 0, bool enabled = true);
void drawIcon(ImDrawList* d, Icon icon, ImVec2 centre, float r, ImU32 colour);
void clipText(ImDrawList* d, ImVec2 a, ImVec2 b, ImU32 colour, const std::string& text, float align = 0, ImFont* font = nullptr, float size = 0); // one line, cut with an ellipsis. align 0..1
bool textBox(const char* id, const char* hint, std::string& text, ImGuiInputTextFlags flags = 0);
void announce(App& app, const std::string& text);              // for screen readers and the status line
const std::string& announced();
} // namespace daw::ui
