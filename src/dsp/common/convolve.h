#pragma once
// Long FIR filters through the FFT: equal partitions, no allocation while running, filters can be swapped with a crossfade.
// The filter adds a fixed delay of one partition on top of its own.
#include "dsp/common/fft.h"
namespace daw::dsp {
class FirKernel { // a filter cut into partitions and transformed
public:
  void prepare(int maxTaps, int part) { part_ = part; max_ = (maxTaps + part - 1) / part; stride_ = size_t(part + 16) & ~size_t(7); re_.resize(stride_ * size_t(max_)); im_.resize(stride_ * size_t(max_)); used_ = 0; }
  void load(const float* h, int taps, RealFft& f, float* scratch); // f is 2 * part long, scratch too. Safe on the audio thread
  int parts() const { return used_; } int maxParts() const { return max_; }
  const float* re(int k) const { return re_.data() + stride_ * size_t(k); } const float* im(int k) const { return im_.data() + stride_ * size_t(k); }
private:
  int part_ = 0, max_ = 0, used_ = 0; size_t stride_ = 0; Buf re_, im_;
};
class InputSpectra { // the last blocks of one input, transformed once and shared by any number of filters
public:
  void prepare(int part, int parts) { part_ = part; n_ = parts; stride_ = size_t(part + 16) & ~size_t(7); re_.resize(stride_ * size_t(parts)); im_.resize(stride_ * size_t(parts)); win_.resize(size_t(2 * part)); at_ = 0; }
  void clear() { re_.clear(); im_.clear(); win_.clear(); at_ = 0; }
  void push(const float* block, RealFft& f); // part new samples
  void addTo(const FirKernel& k, float* re, float* im) const; // adds input times filter
private:
  int part_ = 0, n_ = 0, at_ = 0; size_t stride_ = 0; Buf re_, im_, win_;
};
class Convolver { // one channel in, one out
public:
  void prepare(int maxTaps, int part = 128, int fadeBlocks = 4); // part: power of two, 32 or more
  void reset();
  int latency() const { return part_; }
  bool setIr(const float* h, int taps); // audio thread or before starting. False while the last change is still fading: try again next block
  void process(float* x, int n);        // any n, in place
private:
  void block();
  int part_ = 0, at_ = 0, fade_ = 0, fadeLen_ = 1, cur_ = 0; std::unique_ptr<RealFft> f_; FirKernel k_[2]; InputSpectra in_; Buf ib_, ob_, sc_, ar_, ai_, br_; bool any_ = false;
};
} // namespace daw::dsp
