#pragma once
// Audio side of editing: waveform overviews, transients, silence, and rendering clips to new files. No screen, no session changes except where a function says so.
#include "core/edit.h"
#include "engine/pcm.h"
namespace daw {
// ---- Waveform overview: lowest and highest sample of every 64, then of every 256, 1024 and so on.
struct Peaks {
  static constexpr int kBase = 64, kStep = 4; struct Bin { int16_t lo = 0, hi = 0; };
  int channels = 0; int64_t frames = 0; std::vector<std::vector<Bin>> levels; // levels[k]: channels side by side per bin
  // Fills n columns starting at sample `from`, each `per` samples wide, for one channel (-1: all together). Reads the audio itself when that is finer than the overview.
  void columns(const Pcm* pcm, int channel, double from, double per, int n, float* lo, float* hi) const;
};
using PeaksPtr = std::shared_ptr<const Peaks>;
std::shared_ptr<Peaks> buildPeaks(const Pcm& p, const std::function<bool(double)>& progress = {}); // progress false: stop, null comes back
bool savePeaks(const Peaks& p, const std::string& path, uint64_t stamp);      // stamp: size and time of the audio file, so a changed file is noticed
std::shared_ptr<Peaks> loadPeaks(const std::string& path, uint64_t stamp);    // null when missing, damaged or out of date

// ---- Finding things
std::vector<int64_t> findTransients(const Pcm& p, int64_t from, int64_t to, float sensitivity = .5f); // 0..1. The sample where each attack starts
struct SilenceOpts { float thresholdDb = -48; int64_t minGap = 12000, padStart = 480, padEnd = 2400; };
std::vector<Span> soundSpans(const Pcm& p, int64_t from, int64_t to, const SilenceOpts& o);           // what to keep, in samples of the file
std::vector<Span> clipSound(const Session& s, const MediaPool& pool, const Clip& c, const SilenceOpts& o); // the same on the timeline, loops and reverse included
std::vector<int64_t> clipTransients(const MediaPool& pool, const Clip& c, float sensitivity);         // on the timeline
bool stripSilence(Edit& e, const MediaPool& pool, const SilenceOpts& o, bool keepSilence, bool onlyCut); // removes the silence, or the sound, or only cuts between them

// ---- New files. These run on a worker with a copy of the session and write a float WAV; then replaceRange or useFile puts the result in place.
class WavOut { // float WAV written piece by piece, readable with mapPcm
public:
  ~WavOut(); bool open(const std::string& path, int channels, double rate); bool write(const float* interleaved, int64_t frames); bool close(); int64_t frames() const { return n_; }
private:
  FILE* f_ = nullptr; int ch_ = 0; double rate_ = 0; int64_t n_ = 0; bool ok_ = true;
};
using Progress = std::function<bool(double)>;
bool renderRange(const Session& s, const MediaPool& pool, Id track, int64_t a, int64_t b, const std::string& path, const Progress& p, std::string* err); // the track's clips with fades and gain, before its mixer channel
struct ClipFx { // saved on the clip, rendered from the untouched original whenever it changes
  float gainDb = 0; float lowCut = 0, highCut = 0; // Hz, 0 is off
  struct Band { float hz = 1000, db = 0, q = .9f; bool operator==(const Band&) const = default; } low{120, 0, .7f}, mid1{500, 0, .9f}, mid2{2500, 0, .9f}, high{8000, 0, .7f};
  bool comp = false; float threshold = -20, ratio = 3, attack = 10, release = 120, makeup = 0; bool gate = false; float gateDb = -50;
  bool idle() const; bool operator==(const ClipFx&) const = default;
};
Json clipFxToJson(const ClipFx& f); ClipFx clipFxFromJson(const Json& j);
enum class Process : uint8_t { Invert, Normalise, RemoveDc, Effects, Repair };
struct ProcessSpec { Process kind = Process::Invert; float targetDb = -1; ClipFx fx; int64_t at = 0; int channel = 0; std::vector<float> drawn; }; // Repair: `drawn` replaces the file from sample `at` on one channel
// Reads from..to of the clip's file plus handles and writes the processed copy. base: which sample of the old file the new one starts at.
bool processFile(const Pcm& in, int64_t from, int64_t to, int64_t handles, const ProcessSpec& spec, const std::string& path, int64_t& base, const Progress& p, std::string* err);
Id addFile(Session& s, const std::string& name, const std::string& path, const Pcm& p); // a new Media entry
bool useFile(Edit& e, Id clip, Id media, int64_t base, const Json& fx = {});     // points a clip at its processed copy. Fades, gain and place stay
bool placeRender(Edit& e, Id track, int64_t a, int64_t b, Id media, const std::string& name); // a consolidated range becomes one clip
// Clip effects remember where they came from: the original file and offset.
bool clipOriginal(const Clip& c, Id& media, int64_t& offset);
bool clearClipFx(Edit& e);
} // namespace daw
