#pragma once
// What the mixer does to a session: routing, inserts, sends, faders, channel copies, snapshots. Plain functions, no audio and no screen.
//
// Keys this part keeps in `extra`
//   Session: "panLaw" (dB at the centre), "soloMode" (0 in place, 1 after-fader listen, 2 pre-fader listen), "noDelayComp",
//            "io" (names of inputs and outputs), "snapshots", "autoSuspend" (see autowrite.h)
//   Track:   "routing" (a folder that carries audio), "cue" (a headphone mix, never bounced), "dualPan" and "panR", "midiCh",
//            "freeze" (see tracks.h), "mods", "trim" and "autoSuspend" (see autowrite.h)
#include "core/model.h"
#include <map>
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

// ---- Inserts and sends. Moving or copying one brings its automation and modulators along. Slots count from 0; a slot past the end means last.
Insert* findInsert(Track& t, Id insert); const Insert* findInsert(const Track& t, Id insert);
Id trackOfInsert(const Session& s, Id insert);
Id addInsert(Session& s, Id track, const std::string& type, const std::string& name = {}, int slot = 99); // 0 when all ten are taken
bool removeInsert(Session& s, Id track, Id insert);
bool moveInsert(Session& s, Id from, Id insert, Id to, int slot);
Id copyInsert(Session& s, Id from, Id insert, Id to, int slot);
bool replaceInsert(Session& s, Id track, Id insert, const std::string& type, const std::string& name); // another effect in the same slot, old automation goes
Id addSend(Session& s, Id track, Id dest, bool pre = false, float db = 0);                         // 0 when all ten are taken or it would feed back
bool removeSend(Session& s, Id track, Id send);
bool moveSend(Session& s, Id from, Id send, Id to, int slot);
Id copySend(Session& s, Id from, Id send, Id to, int slot);
const Send* sendTo(const Track& t, Id dest);                                                        // for mixing sends on the faders

// ---- Faders. Position 0..1 along the slot, 0 dB a little over three quarters up, with most of the travel where mixing happens.
float faderPos(float db); float faderDb(float pos);
std::string dbText(float db);                                 // "-6.2", "+3.0", "-inf"
bool parseDb(const std::string& text, float& db);             // "-6", "+3 dB", "-inf"
std::string panText(float pan);                               // "<30", "C", "100>"
bool parsePan(const std::string& text, float& pan);           // "L30", "30 left", "-30", "C"
void nudgeFaders(Session& s, const std::map<Id, float>& start, float deltaDb); // moves several together from where they began, so offsets survive the ends of the travel

// ---- Meters
enum class MeterKind : uint8_t { Peak, Rms, Vu, K12, K14, K20 };
const char* meterName(MeterKind k);
float meterPos(MeterKind k, float db);                        // dB full scale to 0..1 up the meter
const std::vector<float>& meterMarks(MeterKind k);            // where to draw numbers, in the scale's own units
float meterRef(MeterKind k);                                  // dB full scale that reads 0

// ---- Copying a channel
enum ChannelPart : unsigned { PartVol = 1, PartPan = 2, PartMute = 4, PartInserts = 8, PartSends = 16, PartRoute = 32, PartAuto = 64, PartLook = 128, PartGroup = 256, PartAll = 511 };
void pasteChannel(Session& s, const Track& from, Id to, unsigned parts, std::vector<std::string>* skipped = nullptr); // PartAuto: automation of the parts chosen. skipped: connections left out because they would feed back

// ---- Snapshots: the mix as it was, kept in the session
struct Snapshot { Id id = 0; std::string name; Json tracks; };
std::vector<Snapshot> snapshots(const Session& s);
Id takeSnapshot(Session& s, const std::string& name);
bool applySnapshot(Session& s, Id snap, unsigned parts, const std::set<Id>& only = {}); // only: these tracks, or all when empty
bool renameSnapshot(Session& s, Id snap, const std::string& name); bool deleteSnapshot(Session& s, Id snap);
std::vector<std::string> compareSnapshot(const Session& s, Id snap); // one plain line per difference: "Vocal: volume -3.0 dB, was -5.2 dB"

// ---- Who belongs to whom
std::vector<Id> spill(const Session& s, Id master);           // tracks under a VCA or in a folder, or feeding a bus
float vcaDb(const Session& s, const Track& t);                // what the VCAs above add

// ---- Names of inputs, outputs and destinations
struct IoPath { std::string name; int first = 0, count = 2; bool operator==(const IoPath&) const = default; };
struct IoSetup { std::vector<IoPath> in, out; bool operator==(const IoSetup&) const = default; };
IoSetup defaultIo(int inputs, int outputs);                   // singles and pairs with plain numbers
IoSetup ioSetup(const Session& s); void setIoSetup(Session& s, const IoSetup& io);
Json ioToJson(const IoSetup& io); IoSetup ioFromJson(const Json& j);
std::string destName(const Session& s, Id dest);              // "Main mix", "Reverb", "Headphones"
std::string inputName(const Session& s, const std::string& input, int channels); // "In 1-2", "Drum bus", "No input"
} // namespace daw
