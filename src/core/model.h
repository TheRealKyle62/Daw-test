#pragma once
// The session. Plain data, no behaviour that touches audio or the screen.
// A Session is immutable once published: tracks are shared pointers, so an edit copies only the tracks it
// changes, undo is a pointer swap, and the audio engine can read any version safely.
#include "core/json.h"
#include "core/time.h"
#include <map>
#include <memory>
#include <string>
#include <vector>
namespace daw {
using Id = uint64_t; // 0 means none
constexpr float kMinDb = -144.f;
float dbToGain(float db); // kMinDb and below is silence
float gainToDb(float g);

enum class Shape : uint8_t { Linear, EqualPower, SCurve, Exp, Log, Hold };
float shapeAt(Shape s, float x); // rising 0..1
struct Fade { int64_t len = 0; Shape shape = Shape::EqualPower; bool operator==(const Fade&) const = default; };
struct Point { int64_t t = 0; float v = 0; Shape shape = Shape::Linear; bool operator==(const Point&) const = default; }; // shape runs to the next point
using Curve = std::vector<Point>;
float curveAt(const Curve& c, int64_t t, float def);

struct Note { double beat = 0, len = 1; uint8_t pitch = 60, vel = 100, relVel = 64, ch = 0; float prob = 1; bool mute = false; bool operator==(const Note&) const = default; };
struct MidiCtl { double beat = 0; uint8_t kind = 0, num = 0, ch = 0; float v = 0; bool operator==(const MidiCtl&) const = default; }; // kind: 0 CC, 1 bend (-1..1), 2 pressure, 3 poly pressure (num = key), 4 program
struct MidiData { std::vector<Note> notes; std::vector<MidiCtl> ctl; }; // sorted by beat, relative to the start of the clip's content

struct Media { Id id = 0; std::string name, path; int channels = 0; double rate = 48000; int64_t frames = 0; int64_t stamp = 0; bool video = false; Json meta; }; // path is relative to the session folder when inside it
struct Clip {
  Id id = 0; std::string name; Id media = 0;
  int64_t start = 0, len = 0;   // on the timeline
  int64_t offset = 0;           // into the media (or into the MIDI content, in samples)
  int64_t loopLen = 0;          // over 0: content of this length repeats, starting at offset
  float gainDb = 0; Curve gain; // gain line in dB, t relative to offset so it follows the audio
  Fade in, out;
  bool mute = false, lock = false, timeLock = false, reverse = false;
  int64_t sync = -1;            // sync point, relative to start
  uint32_t color = 0; int rating = 0; Id group = 0;
  std::shared_ptr<const MidiData> midi; // set for MIDI clips
  Json extra;                   // features keep their own clip data here (warp markers, clip effects, comments)
  int64_t end() const { return start + len; }
};
struct Playlist { Id id = 0; std::string name; std::vector<Clip> clips; int rating = 0; };
struct AutoLane { std::string target; Curve pts; bool on = true, show = false; int height = 60; };
// Lane targets: "vol" (dB), "pan" (-1..1), "mute" (0/1), "send:<id>:vol|pan|mute", "ins:<id>:<param>" in the parameter's own unit.
struct Insert { Id id = 0; std::string type, name; bool bypass = false; Json state; Id side = 0; std::map<std::string, float> params; }; // side: track feeding the sidechain
struct Send { Id id = 0, dest = 0; float db = 0, pan = 0; bool pre = false, mute = false; };
enum class TrackKind : uint8_t { Audio, Midi, Instrument, Aux, Master, Vca, Folder, Video };
enum class AutoMode : uint8_t { Off, Read, Touch, Latch, Write, TouchLatch };
struct Track {
  Id id = 0; std::string name; TrackKind kind = TrackKind::Audio; uint32_t color = 0xff6a9fb5;
  int channels = 2; float volDb = 0, pan = 0; bool mute = false, solo = false, soloSafe = false, arm = false, monitor = false, active = true, hidden = false, pinned = false, ticks = false;
  int height = 84; int64_t delay = 0; // manual delay in samples, either sign
  Id out = 0;                         // 0 goes to the master
  std::vector<Id> outs;               // extra outputs
  Id folder = 0, vca = 0; int group = 0; AutoMode autoMode = AutoMode::Read;
  std::vector<Insert> inserts; std::vector<Send> sends; std::vector<Playlist> lists{Playlist{}}; int list = 0;
  std::vector<AutoLane> autos; std::string comment; std::string input; // input device channel, for example "in:0" or "bus:<track id>"
  Json extra;
  std::vector<Clip>& clips() { return lists[size_t(list)].clips; }
  const std::vector<Clip>& clips() const { return lists[size_t(list)].clips; }
  AutoLane* lane(const std::string& target);
  const AutoLane* lane(const std::string& target) const;
  bool audible() const { return kind == TrackKind::Audio || kind == TrackKind::Instrument || kind == TrackKind::Aux || kind == TrackKind::Master; }
};
using TrackPtr = std::shared_ptr<const Track>;
struct Marker { Id id = 0; int64_t t = 0, len = 0; std::string name, note; uint32_t color = 0; int number = 0; Id track = 0; Json extra; };
struct Session {
  std::string name = "Untitled"; double rate = 48000; int bits = 24; FrameRate fps; int64_t startFrame = 0; // timecode shown at sample 0
  std::shared_ptr<const TempoMap> tempo = std::make_shared<TempoMap>();
  std::vector<TrackPtr> tracks; std::vector<std::shared_ptr<const Media>> media; std::vector<Marker> markers;
  Json extra; Id nextId = 1;
  Id newId() { return nextId++; }
  const Track* track(Id id) const;
  int trackIndex(Id id) const;
  Track* edit(Id id);           // private copy of one track to change; null if missing
  Track& add(Track t, int at = -1); // gives it an id when it has none
  const Media* findMedia(Id id) const;
  int64_t end() const;          // last sample used by any clip
  Json toJson() const;
  static bool fromJson(const Json& j, Session& out, std::string* err = nullptr);
};
using SessionPtr = std::shared_ptr<const Session>;
Json trackToJson(const Track& t); Track trackFromJson(const Json& j);
Json clipToJson(const Clip& c); Clip clipFromJson(const Json& j);
void sortClips(std::vector<Clip>& c);
// Three things a cut can leave behind. They live in Clip::extra and are read only through these, so every part of the program agrees.
int64_t loopPhase(const Clip& c);         // "phase": how far into its first round a looped clip starts
struct FadeCurve { Shape shape = Shape::Linear; float a = 0, b = 1; std::vector<float> own; float at(float x) const; }; // a..b: the part kept when a fade was cut in two; own: a drawn curve, evenly spaced
FadeCurve fadeCurve(const Clip& c, bool in); // "fadeIn", "fadeOut": {"a", "b", "own"}. at() rises 0..1, a fade out reads it backwards
bool joins(const Clip& a, const Clip& b); // b carries on with the very next sample of a, so the seam needs no fade
} // namespace daw
