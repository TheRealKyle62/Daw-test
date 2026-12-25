#pragma once
// How instruments and effects find and hold audio. Never on the audio thread.
// A reference is a path (relative ones are looked up in the sample folder), "media:12" for audio in the session, or
// "gen:synth.sub/Warm pad/60/4" for four seconds of a factory preset played at key 60, which is how the built-in sounds are made.
#include "engine/pcm.h"
#include <functional>
namespace daw::inst {
struct SampleFacts { int rootKey = -1; int64_t loopA = 0, loopB = 0; }; // loopB 0: no loop in the file
// Path hook. Called first for every reference that is not "gen:". Return null without a reason to let the built-in reader try.
using SampleHook = std::function<PcmPtr(const std::string& ref, SampleFacts& facts, std::string* err)>;
void setSampleHook(SampleHook h); void setSampleFolder(const std::string& folder); // folder of the open session
PcmPtr readSample(const std::string& ref, SampleFacts* facts = nullptr, std::string* err = nullptr);

// A sample made ready to play: one plane a channel, with quieter-on-top copies at half, quarter and eighth rate so that playing it
// high never folds, and spare samples round the ends so that interpolation needs no checks.
class Sound {
public:
  static constexpr int kSpare = 64, kMips = 5;
  int channels = 1; double rate = 48000; int64_t frames = 0; SampleFacts facts;
  const float* plane(int mip, int c) const { return p_[mip][c >= channels ? 0 : c].data() + kSpare; } // frame 0
private:
  std::vector<float> p_[kMips][2]; friend std::shared_ptr<const Sound> makeSound(const Pcm&, int64_t, int64_t, int64_t);
};
using SoundPtr = std::shared_ptr<const Sound>;
// With loopB > loopA the sound ends at loopB, crossfaded into what comes before loopA over fade frames, and carries on past the end with the loop itself.
SoundPtr makeSound(const Pcm& p, int64_t loopA = 0, int64_t loopB = 0, int64_t fade = 0);
SoundPtr loadSound(const std::string& ref, int64_t loopA = 0, int64_t loopB = 0, int64_t fade = 0, std::string* err = nullptr); // shared while anyone holds it
void background(std::function<void()> work); // one worker, in order
// Cutting a recording up. Results start with 0 and are in order.
std::vector<int64_t> findSlices(const Pcm& p, float sensitivity, double shortestSec = .03); // sensitivity 0..1
std::vector<int64_t> evenSlices(int64_t frames, int count);
} // namespace daw::inst
