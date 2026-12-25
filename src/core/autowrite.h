#pragma once
// Automation: what plays, what is switched off, modulators, and recording moves into lanes.
#include "core/model.h"
namespace daw {
// ---- Kinds of automation, for switching off by type.
enum AutoKind : unsigned { AutoVol = 1, AutoPan = 2, AutoMute = 4, AutoSendVol = 8, AutoSendPan = 16, AutoSendMute = 32, AutoFx = 64, AutoAll = 127 };
unsigned autoKind(const std::string& target);                  // the kind a lane target belongs to
unsigned suspended(const Session& s, const Track& t);          // kinds switched off for the whole session or for this track
void suspend(Session& s, Id track, unsigned kinds, bool off);  // track 0: the whole session
bool autoPlays(const Session& s, const Track& t, const AutoLane& l); // does this lane drive its control right now?

// ---- Modulators: movement added on top of a control or its automation. Kept in Track::extra["mods"].
enum class Wave : uint8_t { Sine, Triangle, SawUp, SawDown, Square, Smooth, Steps }; // Smooth and Steps are random, the same every time
struct Modulator {
  Id id = 0; bool on = true, follow = false; // follow: follows the level of a sound. Otherwise a repeating wave (LFO)
  std::string target;                        // a lane target of the same track
  float depth = 0;                           // at full swing: dB for levels, -1..1 for pans, share of the range for effect controls
  Wave wave = Wave::Sine; bool sync = true; double beats = 4, hz = 1; float phase = 0; // one cycle lasts `beats` or 1/hz seconds. phase 0..1
  Id source = 0; float attack = 10, release = 200, gainDb = 0; // follower: the track listened to (0: this one), times in ms, sensitivity
  bool operator==(const Modulator&) const = default;
};
std::vector<Modulator> modulators(const Track& t);
void setModulators(Track& t, const std::vector<Modulator>& m);
float waveAt(const Modulator& m, double beat, double sec);     // -1..1, from the position alone, so playing and exporting agree
} // namespace daw
