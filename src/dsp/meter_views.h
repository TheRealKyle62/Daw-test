#pragma once
// Meters and what their displays read. All of them pass the sound through untouched.
#include "dsp/common/filters.h"
#include "dsp/common/fft.h"
#include "dsp/common/snapshot.h"
#include "dsp/processor.h"
#include "engine/pcm.h"
#include <functional>
namespace daw {
struct PhaseScreen { // stereo picture: raw samples for the scope, correlation overall and in three bands (below 200 Hz, 200 Hz to 3 kHz, above)
  dsp::Tap scope; std::atomic<float> corr[4]{}, balance{0}; // corr -1..1, balance -1 left .. 1 right
  virtual ~PhaseScreen() = default;
  void phasePrepare(double rate); void phaseReset(); void phasePush(const Block& b);
private:
  double lr_[4]{}, ll_[4]{}, rr_[4]{}; double k_ = .9999; dsp::Svf s_[2][4]; dsp::SvfCoef lo_, mid_, hi_, top_; int at_ = 0;
};
struct LoudnessView { // written ten times a second
  double momentary = -200, shortTerm = -200, integrated = -200, range = 0, truePeak = -200, momentaryMax = -200, shortMax = -200; double seconds = 0; };
struct LoudnessScreen { virtual ~LoudnessScreen() = default; dsp::Snapshot<LoudnessView> now; struct Step { float momentary, shortTerm, peak; }; dsp::Feed<Step, 32768> history; std::atomic<bool> clear{false}; }; // history: every 100 ms, the last 54 minutes. Set clear to start again
struct SpectrumScreen { virtual ~SpectrumScreen() = default; dsp::Tap tap; }; // two channels; the screen does the transforms
struct TunerView { float hz = 0, clarity = 0, level = -120; }; // hz 0: no note
// Finds the pitch of the newest `n` samples. work: 4 * n floats. Same function for the screen and for tests.
class PitchFinder { public: explicit PitchFinder(int n = 8192); TunerView find(const float* x, double rate, float lowHz = 25, float highHz = 4500); int size() const { return n_; } private: int n_; dsp::RealFft f_; dsp::Buf w_, re_, im_, ac_, nsdf_; };
struct NoteName { std::string name; int octave = 0; float cents = 0; int midi = 0; }; NoteName noteOf(float hz, float a4 = 440);
struct TunerScreen { virtual ~TunerScreen() = default; dsp::Tap tap; };
// The reference player finds its audio through this hook, set once by the program: takes Insert::state, returns the file or null. Any thread but the audio thread.
using ReferenceLoader = std::function<PcmPtr(const Json&)>; ReferenceLoader& referenceLoader();
struct ReferenceScreen { virtual ~ReferenceScreen() = default; std::atomic<float> mixLufs{-200}, refLufs{-200}, gainDb{0}; std::atomic<double> place{0}, length{0}; std::atomic<double> jump{-1}; }; // place and length in seconds; set jump to move
} // namespace daw
