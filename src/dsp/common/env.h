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
// (within 0.03 dB) at any frequency from 20 Hz up at every rate, so a detector can be fast without distorting bass. Four channels side by side.
struct QuadCoef { static constexpr int N = 6; float a[2][N]; }; // all-pass sections of the two chains
const QuadCoef& quadCoef(); // 90 degrees within 0.4 from 0.0001 to 0.4999 of the rate
class Analytic4 {
public:
  Analytic4() : c_(&quadCoef()) { reset(); }
  void reset() { d_ = _mm_setzero_ps(); for (auto& ch : s_) for (auto& k : ch) for (auto& v : k) v = _mm_setzero_ps(); }
  // x: up to four channels in the low lanes. Returns i^2 + q^2 for each.
  __m128 tick(__m128 x) {
    __m128 i = x, q = d_; d_ = x; // one sample between the chains
    for (int k = 0; k < QuadCoef::N; ++k) { i = section(c_->a[0][k], s_[0][k], i); q = section(c_->a[1][k], s_[1][k], q); }
    return _mm_fmadd_ps(i, i, _mm_mul_ps(q, q));
  }
private:
  static __m128 section(float a, __m128 (&s)[4], __m128 x) { __m128 y = _mm_fmsub_ps(_mm_set1_ps(a), _mm_add_ps(x, s[3]), s[1]); s[1] = s[0]; s[0] = x; s[3] = s[2]; s[2] = y; return y; } // s: x1 x2 y1 y2
  __m128 s_[2][QuadCoef::N][4], d_; const QuadCoef* c_;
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
  void reset(float v) { int32_t q = fix(v); std::fill(r_.begin(), r_.end(), q); s_ = int64_t(q) * n_; at_ = 0; }
  void setLength(int n) { n = std::clamp(n, 1, int(r_.size())); if (n == n_) return; n_ = n; s_ = 0; for (int k = 1; k <= n; ++k) { int i = at_ - k; if (i < 0) i += int(r_.size()); s_ += r_[size_t(i)]; } }
  int length() const { return n_; }
  float next(float x) { int32_t q = fix(x); int o = at_ - n_; if (o < 0) o += int(r_.size()); s_ += q - r_[size_t(o)]; r_[size_t(at_)] = q; if (++at_ == int(r_.size())) at_ = 0; return float(double(s_) * (1. / (1 << 30)) / n_); }
private:
  static int32_t fix(float v) { return int32_t(std::clamp(double(v), -1.9999, 1.9999) * (1 << 30)); }
  std::vector<int32_t> r_; int n_ = 1, at_ = 0; int64_t s_ = 0;
};
} // namespace daw::dsp
