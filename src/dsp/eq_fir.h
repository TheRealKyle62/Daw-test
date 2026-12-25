#pragma once
// Equalising with long filters: a wanted level per frequency becomes a linear or minimum phase filter, run through the FFT. Changes are crossfaded. No allocation
// after prepare(), so the filter can be redrawn on the audio thread.
#include "dsp/common/convolve.h"
#include "dsp/eq_core.h"
namespace daw {
// Squared level of ideal bands at n + 1 even steps from 0 to half the rate. out is multiplied, so start it at 1.
void eqMagnitude(const EqBand& b, double rate, int n, float* out);
class MatrixFir { // one filter for every channel, or a 2 x 2 set for the first two (left, right, mid and side bands together)
public:
  enum Which { All, LL, LR, RL, RR, Count };
  void prepare(int channels, int mostTaps, int part = 128); void reset();
  int latency() const { return part_; }
  bool busy() const { return fade_ > 0; }
  // Audio thread, when not busy: fill kernels, then commit. matrix: use LL..RR for channels 0 and 1, All for the rest. cut: no crossfade.
  void load(Which w, const float* h, int taps); void commit(bool matrix, bool cut);
  void run(float* const* x, int channels, int from, int n);
  dsp::RealFft& fft() { return *f_; }
private:
  void block(); struct Set { dsp::FirKernel k[Count]; bool matrix = false; };
  int part_ = 128, ch_ = 0, at_ = 0, fade_ = 0, cur_ = 0; static constexpr int kFade = 6; std::unique_ptr<dsp::RealFft> f_; Set s_[2]; std::vector<dsp::InputSpectra> in_; dsp::Planes ib_, ob_; dsp::Buf ar_, ai_, sc_, sd_;
};
class FirDesigner { // turns a level curve into taps
public:
  void prepare(int mostSize);
  // mag: size/2 + 1 linear levels, may be negative for linear phase. taps gets `size` values, centred on size/2.
  void linear(const float* mag, int size, float* taps);
  void minimum(const float* mag, int size, float* taps, int keep); // keep: how many taps to use, faded at the end
private:
  dsp::RealFft& f(int size); std::vector<std::unique_ptr<dsp::RealFft>> f_; dsp::Buf re_, im_, x_; std::vector<dsp::Buf> w_;
};
} // namespace daw
