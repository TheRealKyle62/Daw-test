#pragma once
// Level detection and the moving windows limiters are built from.
#include "dsp/common/buffer.h"
#include "dsp/common/fastmath.h"
#include "dsp/common/smooth.h"
#include <cstdint>
#include <vector>
namespace daw::dsp {
// Classic follower: rises with the attack time, falls with the release time. Works on any scale, including decibels.
struct Follower { float y = 0; float tick(float x, float attack, float release) { float a = x > y ? attack : release; y = x + (y - x) * a; return y; } }; // attack and release from timeCoef()

// Splits a signal into two copies 90 degrees apart (all-pass, no delay to speak of). i^2 + q^2 is the squared envelope of a tone, with no ripple
// (within 0.03 dB) at any frequency from 20 Hz up at every rate, so a detector can be fast without distorting bass. Eight channels side by side.
struct QuadCoef { static constexpr int N = 6; float a[2][N]; }; // all-pass sections of the two chains
const QuadCoef& quadCoef(); // 90 degrees within 0.4 from 0.0001 to 0.4999 of the rate
class Analytic8 {
public:
  Analytic8() : c_(&quadCoef()) { reset(); }
  void reset() { for (auto& p : y_) for (auto& ch : p) for (auto& v : ch) v = _mm256_setzero_ps(); d_ = _mm256_setzero_ps(); at_ = 0; }
  // x: eight channels. Returns i^2 + q^2 for each. Every section looks two samples back, and its old input is the old output of the one before, so one value
  // per section and sample is all there is to keep.
  __m256 tick(__m256 x) {
    auto chain = [](const float* a, __m256* y, __m256 v) { __m256 old = y[0]; y[0] = v; for (int k = 0; k < QuadCoef::N; ++k) { const __m256 mine = y[k + 1]; v = _mm256_fmsub_ps(_mm256_broadcast_ss(a + k), _mm256_add_ps(v, mine), old); y[k + 1] = v; old = mine; } return v; };
    const __m256 i = chain(c_->a[0], y_[at_][0], x), q = chain(c_->a[1], y_[at_][1], d_); d_ = x; at_ ^= 1; return _mm256_fmadd_ps(i, i, _mm256_mul_ps(q, q)); // one sample between the chains
  }
private:
  __m256 y_[2][2][QuadCoef::N + 1], d_; int at_ = 0; const QuadCoef* c_;
};
// The largest of the last `window` values, worked out a block at a time by doubling, so the cost hardly grows with the window.
class SlidingPeak {
public:
  void prepare(int most) { most_ = most; b_.resize(size_t(most + 1100)); t_.resize(size_t(most + 1100)); w_ = most; }
  void reset() { b_.clear(); }
  void setWindow(int w) { w_ = std::clamp(w, 1, most_); }
  void copyFrom(const SlidingPeak& o) { std::memcpy(b_.data(), o.b_.data(), sizeof(float) * size_t(most_)); w_ = o.w_; } // same size; does not allocate
  void run(float* x, int n) { // in place, up to 1024
    std::memcpy(b_.data() + most_, x, sizeof(float) * size_t(n)); const int from = most_ - w_ + 1; const int len = w_ - 1 + n; float* t = t_.data(); std::memcpy(t, b_.data() + from, sizeof(float) * size_t(len)); int s = 1;
    for (; 2 * s <= w_; s *= 2) down(t, len, s); if (const int r = w_ - s) down(t, len, r); std::memcpy(x, t + w_ - 1, sizeof(float) * size_t(n)); std::memmove(b_.data(), b_.data() + n, sizeof(float) * size_t(most_));
  }
private:
  static void down(float* t, int len, int s) { int i = len; for (; i - 8 >= s; i -= 8) _mm256_storeu_ps(t + i - 8, _mm256_max_ps(_mm256_loadu_ps(t + i - 8), _mm256_loadu_ps(t + i - 8 - s))); for (--i; i >= s; --i) t[i] = std::max(t[i], t[i - s]); } // from the end backwards, so what is read has not been changed yet
  Buf b_, t_; int most_ = 1, w_ = 1;
};
class SlidingMax { // the largest of the last `window` values
public:
  void prepare(int most) { size_t n = 1; while (n < size_t(most) + 2) n *= 2; v_.assign(n, 0); t_.assign(n, 0); mask_ = n - 1; w_ = most; reset(); }
  void reset() { h_ = e_ = 0; now_ = 0; }
  void setWindow(int w) { w_ = std::max(1, w); }
  float next(float x) { while (e_ != h_ && v_[(e_ - 1) & mask_] <= x) --e_; v_[e_ & mask_] = x; t_[e_ & mask_] = now_; ++e_; while (now_ - t_[h_ & mask_] >= uint32_t(w_)) ++h_; ++now_; return v_[h_ & mask_]; }
private:
  std::vector<float> v_; std::vector<uint32_t> t_; size_t mask_ = 0, h_ = 0, e_ = 0; uint32_t now_ = 0; int w_ = 1;
};
class BoxAverage { // moving average of values in -2..2 kept in whole numbers, so it never drifts
public:
  void prepare(int most) { r_.assign(size_t(std::max(1, most)), 0); n_ = std::max(1, most); reset(0); }
  void reset(float v) { int32_t q = fix(v); std::fill(r_.begin(), r_.end(), q); s_ = int64_t(q) * n_; k_ = 1. / (1 << 30) / n_; at_ = 0; }
  void setLength(int n) { n = std::clamp(n, 1, int(r_.size())); if (n == n_) return; n_ = n; s_ = 0; k_ = 1. / (1 << 30) / n; for (int k = 1; k <= n; ++k) { int i = at_ - k; if (i < 0) i += int(r_.size()); s_ += r_[size_t(i)]; } }
  int length() const { return n_; }
  float next(float x) { int32_t q = fix(x); int o = at_ - n_; if (o < 0) o += int(r_.size()); s_ += q - r_[size_t(o)]; r_[size_t(at_)] = q; if (++at_ == int(r_.size())) at_ = 0; return float(double(s_) * k_); }
private:
  static int32_t fix(float v) { return int32_t(std::clamp(double(v), -1.9999, 1.9999) * (1 << 30)); }
  std::vector<int32_t> r_; int n_ = 1, at_ = 0; int64_t s_ = 0; double k_ = 0;
};
} // namespace daw::dsp
