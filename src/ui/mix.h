#pragma once
// The Mix window, and mixer pieces other screens may borrow.
#include "app/app.h"
#include "core/mix.h"
#include "imgui.h"
namespace daw {
struct Levels { int channels = 0; float peak[kMaxCh], hold[kMaxCh], rms[kMaxCh], vu[kMaxCh]; float top = kMinDb; bool clip = false; double until[kMaxCh]{}; Levels() { for (int c = 0; c < kMaxCh; ++c) peak[c] = hold[c] = rms[c] = vu[c] = kMinDb; } }; // in dB. peak falls smoothly, hold stays a moment, top is the highest since cleared
const Levels& levels(App& app, Id track);                     // read once a frame for everyone, so Edit and Mix agree
void clearClips(App& app);
void drawMeter(ImDrawList* d, ImVec2 a, ImVec2 b, const Levels& l, MeterKind kind); // one bar per channel, standing up or lying down after its shape
float dbOfAutomation(App& app, const Track& t, const std::string& target, float still); // the control's value now: the lane under the playhead while automation plays, else `still`
bool knob(const char* id, float& v, float lo, float hi, float def, float size, ImU32 colour, bool centre); // true while it moves; ImGui::IsItemDeactivated() after the last move
void outputMenu(App& app, Id track, Id now, const std::function<void(Id)>& choose, bool sends); // every place a track can go, with the reason when it cannot
std::set<Id> mixMates(App& app, Id track);                    // the tracks that move together with this one: its mix groups; Alt: every track, Alt+Shift: the selected ones
} // namespace daw
