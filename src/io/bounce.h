#pragma once
// Bounces: one render, any number of files from it. Runs on a worker thread while the session stays playable.
#include "engine/engine.h"
#include "io/audio_file.h"
#include "offline/loudness.h"
namespace daw {
struct BounceTarget { Format format = Format::Wav; int bits = 24; int kbps = 256; double rate = 0; }; // rate 0: the session's
struct BounceSpec {
  enum What : uint8_t { Mix, Stems, Tracks };                  // Stems: each item soloed through its buses and effect returns. Tracks: each item alone, straight out, without sends
  enum Level : uint8_t { AsIs, Peak, Loudness };
  SessionPtr session; What what = Mix; std::vector<Id> items; int64_t from = 0, to = 0; bool masterFx = true, monoAsMono = true, realTime = false; int channels = 2;
  double handles = 0;                                          // extra seconds each side
  double tail = 0;                                             // up to this many seconds after the end, stopping once it has rung out
  std::vector<BounceTarget> targets{BounceTarget{}}; Dither dither = Dither::Tpdf; Level level = AsIs; double lufs = -14, ceiling = -1; bool together = true; // together: stems share one gain so their balance stays
  std::string folder, naming = "{session} {name}"; int number = 1; AudioMeta meta; bool stamp = true; // stamp: write the timeline position into WAV files
};
struct BounceFile { std::string path, item; LoudnessResult heard; double gainDb = 0; int64_t clipped = 0; double seconds = 0; }; // heard: after the gain
struct BounceReport { std::vector<BounceFile> files; std::vector<std::string> notes; std::string text(const BounceSpec& s) const; };
bool runBounce(const BounceSpec& s, const MediaPool& pool, BounceReport& r, std::string* err = nullptr, const std::function<bool(double)>& progress = {});
// Names like "{session} {name} v{version}". Knows session name date time number version rate bits format start.
struct NameParts { std::string session, name, start; int number = 1, version = 1; double rate = 48000; int bits = 24; std::string format; };
std::string expandName(const std::string& pattern, const NameParts& p);
int nextVersion(const std::string& folder, const std::string& pattern, NameParts p, const std::vector<std::string>& exts); // the first version number no file uses yet

struct StreamSpec { SessionPtr session; int64_t from = 0, to = 0; double tail = 0; int channels = 2; std::vector<Id> solo; bool realTime = false; };
// Renders a stretch and hands it over in blocks. Sound from before `from` is let run in first, so reverbs and compressors are where they would be.
bool renderStream(const StreamSpec& s, const MediaPool& pool, const std::function<bool(const float* interleaved, int64_t frames)>& sink, const std::function<bool(double)>& progress = {}, std::string* err = nullptr);
int64_t dayPosition(const Session& s, int64_t at);             // samples since midnight for a place on the timeline
} // namespace daw
