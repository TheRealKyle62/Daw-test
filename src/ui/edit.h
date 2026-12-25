#pragma once
// The Edit window's shared state, and what other screens may use from it.
//   editPlace(): which track and time are under the mouse, for dropping files or library sounds onto the timeline.
//   editRulers(): add a ruler of your own (chords, arranger, scene names). It is drawn under the built-in ones.
//   editHooks() in core/edit.h: time-stretch trim and scrub.
#include "app/app.h"
#include "core/edit_audio.h"
#include "core/edit_tool.h"
#include "imgui.h"
namespace daw {
bool editPlace(App& app, float screenX, float screenY, Id& track, int64_t& at); // false when that is not over the timeline
struct ExtraRuler { std::string id, name; float height = 18; std::function<bool()> shown; std::function<void(ImDrawList*, ImVec2 a, ImVec2 b, const EditCanvas&)> draw; std::function<void(int64_t t, int clicks)> click; };
std::vector<ExtraRuler>& editRulers();
namespace editui {
struct ZoomSlot { double spp = 0; float wave = 1; int height = 84; };
struct State {
  EditPrefs p; EditDrag drag; std::set<Id> tracks; std::set<LaneRef> lanes; Clipboard clip; EditLayout rows; EditCanvas c; ImVec2 at{}; // at: screen place of the canvas
  std::map<Id, int> heights; int laneDrag = -1; Hit menuHit, hover; ZoomSlot slots[5], before; bool toggled = false; std::vector<Span> preview; // preview: what Strip Silence would keep, on the timeline
  Id audition = 0; int auditionList = -1; uint64_t auditionFor = 0; bool focused = false; std::string dialog; int fitRows = 0; double headerMs = 0, drawMs = 0; int clipsDrawn = 0;
};
State& st();
EditSel selNow(App& app); void setSel(App& app, const EditSel& s);
bool doEdit(App& app, const std::string& name, const std::function<bool(Edit&)>& f, const std::string& mergeKey = {}); // runs an edit on the selection, keeps the new selection, tells the user why when nothing happened
void savePrefs(App& app);
void place(App& app, int64_t t);                     // puts the insertion point there. Playback that is running carries on
void zoomTo(App& app, int64_t a, int64_t b); void zoomBy(App& app, double factor, float x = -1); void reveal(App& app, int64_t t); // x: canvas place that stays put
PeaksPtr peaksFor(App& app, Id media); void peaksTick(App& app);
std::string mediaFolder(App& app);                   // where rendered files go
void openDialog(App& app, const std::string& id); void drawDialogs(App& app);
void applyRepair(App& app, const EditDrag& d);
void clipMenu(App& app); void auditionTake(App& app, Id track, int list); void auditionTick(App& app);
void setLane(App& app, Id track, const std::string& target, bool show); void setView(App& app, Id track, const std::string& view);
// Drawing
struct Paint { ImDrawList* d; const Session& s; App& app; ImVec2 at; const EditCanvas& c; };
void drawRow(Paint& p, const EditRow& r, float y); void drawHeader(App& app, const Session& s, const EditRow& r, ImVec2 a, ImVec2 b);
ImU32 rowBack(bool alt);
} // namespace editui
} // namespace daw
