#pragma once
// Delay lines. Memory comes from prepare(); everything else is safe on the audio thread.
#include "dsp/common/buffer.h"
namespace daw::dsp {
constexpr int kBlockMax = 1024;
class BlockDelay { // whole samples, several channels, any block up to 1024. Delay 0 passes straight through
public:
  void prepare(int channels, int most) { size_t n = 1; while (n < size_t(most) + 1024) n *= 2; b_.resize(channels, n); mask_ = n - 1; most_ = most; d_ = std::min(d_, most); w_ = 0; }
  void reset() { b_.clear(); }
  void setDelay(int d) { d_ = std::clamp(d, 0, most_); } int delay() const { return d_; } int most() const { return most_; }
  void copyFrom(const BlockDelay& o) { for (int c = 0; c < b_.channels() && c < o.b_.channels(); ++c) std::memcpy(b_[c], o.b_[c], (mask_ + 1) * sizeof(float)); w_ = o.w_; d_ = o.d_; } // same sizes; does not allocate
  void process(float* const* x, int channels, int n) { write(x, channels, n); read(x, channels, n, d_); advance(n); }
  // For several reads of the same input: write, read as often as needed, advance.
  void write(const float* const* x, int channels, int n) { for (int c = 0; c < channels; ++c) { size_t a = w_ & mask_, m = std::min(size_t(n), mask_ + 1 - a); std::memcpy(b_[c] + a, x[c], m * sizeof(float)); std::memcpy(b_[c], x[c] + m, (size_t(n) - m) * sizeof(float)); } }
  void read(float* const* o, int channels, int n, int d) const { for (int c = 0; c < channels; ++c) { size_t a = (w_ - size_t(d)) & mask_, m = std::min(size_t(n), mask_ + 1 - a); std::memcpy(o[c], b_[c] + a, m * sizeof(float)); std::memcpy(o[c] + m, b_[c], (size_t(n) - m) * sizeof(float)); } }
  void advance(int n) { w_ += size_t(n); }
private:
  Planes b_; size_t mask_ = 0, w_ = 0; int most_ = 0, d_ = 0;
};
class DelayLine { // one channel, one sample at a time, any fractional delay
public:
  void prepare(int most) { size_t n = 8; while (n < size_t(most) + 8) n *= 2; b_.resize(n); mask_ = n - 1; w_ = 0; }
  void reset() { b_.clear(); }
  void push(float x) { b_[++w_ & mask_] = x; }
  float at(int d) const { return b_[(w_ - size_t(d)) & mask_]; } // 0 is the newest
  float at(float d) const { // four-point cubic; d of 1 or more
    int i = int(d); float f = d - float(i), a = at(i - 1), b = at(i), c = at(i + 1), e = at(i + 2), h = 0.5f * (c - a), g = a - 2.5f * b + 2.f * c - 0.5f * e, k = 0.5f * (e - a) + 1.5f * (b - c); return ((k * f + g) * f + h) * f + b;
  }
private:
  Buf b_; size_t mask_ = 0, w_ = 0;
};
} // namespace daw::dsp
