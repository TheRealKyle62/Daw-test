#pragma once
// The effect window, and how to put your own picture or controls in it.
//
// Opening:  app.settings.set("fxTarget", insertId); app.run("fx.open");   // or fx::open(app, insertId)
//
// Every processor gets an automatic page built from its ParamInfo, grouped by ParamInfo::section. To add a picture above it, or to replace
// the page completely, register a display for the type id in any .cpp under src/ui:
//
//   static void drawReverb(fx::View& v, ImVec2 size) {                   // cursor is at the top left; stay inside `size`
//     auto* dl = ImGui::GetWindowDrawList(); ImVec2 o = ImGui::GetCursorScreenPos(); ...
//     if (auto* r = v.as<MyReverb>()) { ... r->someSnapshot.read() ... } // your own class, for scopes and meters
//     v.knob("size"); ImGui::SameLine(); v.choice("mode");              // ready-made controls, with undo, typing, automation and menus
//   }
//   REGISTER_FX_DISPLAY(reverb, {"reverb", drawReverb, 240});            // 240 pixels high at 100% scale, controls stay below
//   REGISTER_FX_DISPLAY(sampler, {"sampler", drawSampler, 520, 900, true}); // 900 wide, no automatic controls
//
// Rules: change parameters only through the View so undo, automation recording and the audio thread all hear about it. Drawing runs on
// the main thread; read audio through dsp/common/snapshot.h.
#include "app/app.h"
#include "dsp/common/params.h"
#include "imgui.h"
namespace daw::fx {
struct View { // one effect window while it is being drawn
  App& app; Id track = 0, insert = 0; std::shared_ptr<Processor> proc; const ProcInfo* info = nullptr; float scale = 1; // scale: multiply your pixel sizes by this
  template <class T> T* as() const { return dynamic_cast<T*>(proc.get()); }
  int find(const char* id) const;                 // parameter number, -1 when missing
  float get(int p) const;                         // the value being heard now, automation included
  float get(const char* id) const { int p = find(id); return p < 0 ? 0.f : get(p); }
  float stored(int p) const;                      // the value saved in the session
  bool automated(int p) const;
  // Changing. While the mouse is held, sets in a row are one undo step. Call release() when a drag of your own ends (the ready-made controls do).
  void set(int p, float v); void set(const char* id, float v) { if (int p = find(id); p >= 0) set(p, v); }
  void release();
  void setState(const std::string& undoName, const Json& state, const std::string& mergeKey = {}); // Insert::state
  Json state() const;
  // Ready-made controls, drawn at the cursor. Drag, Shift-drag for fine, double-click to type, Alt-click for the default, wheel, right-click for more.
  bool knob(int p, float size = 44); bool knob(const char* id, float size = 44) { int p = find(id); return p >= 0 && knob(p, size); }
  bool toggle(int p, float width = 0); bool toggle(const char* id, float width = 0) { int p = find(id); return p >= 0 && toggle(p, width); }
  bool choice(int p, float width = 0); bool choice(const char* id, float width = 0) { int p = find(id); return p >= 0 && choice(p, width); }
  bool value(int p, float width = 0);             // just the number, draggable
  void paramMenu(int p);                          // the right-click menu; call after your own item
  void controls(float width, const std::vector<std::string>& skip = {}); // the automatic page, leaving out the parameters you drew yourself
};
struct Display { std::string type; std::function<void(View&, ImVec2)> draw; float height = 200, width = 0; bool replacesControls = false; };
void addDisplay(Display d);
struct AddDisplay { explicit AddDisplay(Display d) { addDisplay(std::move(d)); } };
#define REGISTER_FX_DISPLAY(name, ...) static ::daw::fx::AddDisplay fxd_##name(::daw::fx::Display __VA_ARGS__);
void open(App& app, Id insert); void close(Id insert); bool isOpen(Id insert);

// Automation recording listens here. Called on press, on each move, and on release of any parameter. target is the lane name "ins:<id>:<param>".
enum class Touch { Down, Move, Up };
using TouchFn = std::function<void(App&, Id track, const std::string& target, float value, Touch)>;
std::vector<TouchFn>& onTouch();
// Extra lines in every parameter's right-click menu (MIDI learn, modulators). Draw ImGui::MenuItem calls.
using MenuFn = std::function<void(App&, Id track, Id insert, const ParamInfo&)>;
std::vector<MenuFn>& paramMenus();
} // namespace daw::fx
