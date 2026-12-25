#pragma once
// Running part of an effect at 2, 4 or 8 times the rate, with linear phase and a delay that is always a whole number of samples.
//   Oversampler os; os.prepare(channels, 8); os.setFactor(4);       // prepare allocates, setFactor does not
//   float* const* hi = os.up(x, channels, n);                        // n * factor() samples per channel, change them in place
//   os.down(x, channels, n);                                         // back to n samples, os.latency() samples late in total
// Flat within 0.01 dB to 0.45 of the base rate, images and aliases 100 dB down from 0.55.
#include "dsp/common/buffer.h"
namespace daw::dsp {
constexpr int kOsBlock = 128; // most base-rate frames in one call
class HalfBand { // one doubling or halving for several channels
public:
  void prepare(int channels, int pairs, int mostIn, double stopDb = 104); // pairs: 2 * pairs filter taps that are not zero
  void reset() { up_.clear(); ev_.clear(); od_.clear(); }
  void up(const float* const* x, float* const* y, int channels, int n);   // n in, 2n out
  void down(const float* const* y, float* const* x, int channels, int n); // 2n in, n out
  int delay() const { return 2 * k_ - 1; } // up and down together, in samples of the lower rate
private:
  int k_ = 0; Buf c_; Planes up_, ev_, od_;
};
class Oversampler {
public:
  void prepare(int channels, int mostFactor = 8);
  void setFactor(int f); // 1, 2, 4 or 8. Clears the sound held inside
  int factor() const { return f_; }
  int latency() const { return latencyFor(f_); }
  static int latencyFor(int factor); // 0, 63, 69, 71 samples at the base rate
  void reset();
  float* const* up(const float* const* x, int channels, int n);
  void down(float* const* x, int channels, int n);
  float* const* data() { return top_; }
private:
  int f_ = 1, most_ = 1; HalfBand h_[3]; Planes b_[4], pad_; float* const* top_ = nullptr;
};
// Highest point the waveform reaches between samples (true peak), found at 8 times the rate and refined with a parabola: reads within 0.03 dB up to 0.46 of the rate.
// Above that it rolls off, as converters and loudness meters do.
class TruePeak {
public:
  static constexpr int kTaps = 64, kPhases = 8;
  void prepare(int channels) { h_.resize(channels, size_t(kTaps + kOsBlock + 8)); }
  void reset() { h_.clear(); }
  static constexpr int delay() { return kTaps / 2; } // out[i] covers the stretch from input sample i - delay() to the next one. A peak within 1/16 of a sample before the start may count in either stretch, so look at two neighbours
  // With edge given, sound above 0.44 of the rate is kept out of the peaks and its samples go to edge (same delay). Filters disagree about that sliver, and
  // peak plus the edge's own size is a limit no filter can pass. For one tone the two add up to exactly its level. Limiters use this.
  void run(const float* const* x, int channels, int n, float* const* out, float* const* edge = nullptr); // peaks per channel, never below the samples themselves
private:
  Planes h_;
};
} // namespace daw::dsp
