#pragma once
// What the mixer does to a session: routing, inserts, sends, faders, channel copies, snapshots. Plain functions, no audio and no screen.
//
// Keys this part keeps in `extra`
//   Session: "panLaw" (dB at the centre), "soloMode" (0 in place, 1 after-fader listen, 2 pre-fader listen), "noDelayComp",
//            "io" (names of inputs and outputs), "snapshots", "autoSuspend" (see autowrite.h)
//   Track:   "routing" (a folder that carries audio), "cue" (a headphone mix, never bounced), "dualPan" and "panR", "midiCh",
//            "freeze" (see tracks.h), "mods", "trim" and "autoSuspend" (see autowrite.h)
#include "core/model.h"
#include <set>
namespace daw {
constexpr int kMaxInserts = 10, kMaxSends = 10;
constexpr float kTopDb = 12; // top of every fader

// ---- Destinations. Track::out, Track::outs and Send::dest hold a track id, 0 for the main mix, or an output of the audio device.
constexpr Id kDeviceOut = Id(1) << 62, kListenBus = Id(1) << 61; // kListenBus: the solo-listen bus, only for asking the engine for its meter
constexpr Id deviceOut(int first, int count = 2) { return kDeviceOut | Id(first) << 8 | Id(count); } // first is counted from 0
constexpr bool isDeviceOut(Id d) { return (d & kDeviceOut) != 0; }
constexpr int deviceFirst(Id d) { return int(d >> 8 & 255); }
constexpr int deviceCount(Id d) { return int(d & 255); }

Id mainMaster(const Session& s);                    // the master fader that `out == 0` goes through, 0 when the session has none
Id masterOn(const Session& s, Id dest);             // the master fader that controls a bus or a device output (its `out` names it), 0 when none does
Id resolveDest(const Session& s, Id from, Id dest); // where a connection really lands once master fader and folders have had their say. 0: straight out
bool carriesAudio(const Track& t);                  // audible kinds and routing folders
bool isCue(const Track& t);
bool isMutedByParents(const Session& s, const Track& t); // a muted VCA or basic folder above it
std::vector<Id> loopThrough(const Session& s, Id from, Id to); // the loop that sending `from` into `to` would close, starting at `to` and ending at `from`. Empty: no loop
bool wouldFeedBack(const Session& s, Id from, Id to);
std::set<Id> feeders(const Session& s, Id track);   // everything that reaches this track by output, send, sidechain or follower. Sending the track to any of them would feed back

// ---- Dual pan: two knobs on a stereo track, one for each side. Track::pan is the left knob then.
bool dualPan(const Track& t);
float panRight(const Track& t);
void setDualPan(Track& t, bool on);
void setPanRight(Track& t, float v);
} // namespace daw
