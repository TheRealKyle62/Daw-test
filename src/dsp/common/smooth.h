#pragma once
// Moving values without clicks, and running code on a fixed grid so results never depend on how audio is cut into blocks.
#include "dsp/common/fastmath.h"
#include <algorithm>
#include <cmath>
namespace daw::dsp {
// Calls f(start, count, first) for pieces of a block that never cross a multiple of N samples since reset().
// first is true when the piece begins a new cell: work out coefficients there. The cell position carries over between blocks.
template <int N> struct Grid {
  int at = 0; void reset() { at = 0; }
  template <class F> void run(int frames, F&& f) { for (int i = 0; i < frames;) { int n = std::min(N - at, frames - i); f(i, n, at == 0); i += n; at += n; if (at == N) at = 0; } }
};
// Straight line of a fixed length to each new target. Lands exactly. Good for crossfades.
class Ramp {
public:
  void setTime(double seconds, double rate) { len_ = std::max(1, int(seconds * rate + 0.5)); }
  void snap(float v) { to_ = v; left_ = 0; }
  void target(float v) { if (v == to_) return; from_ = value(); to_ = v; left_ = len_; step_ = (from_ - to_) / float(len_); }
  float value() const { return left_ > 0 ? to_ + step_ * float(left_) : to_; }
  float goal() const { return to_; } bool moving() const { return left_ > 0; } int left() const { return left_; }
  float next() { if (left_ <= 0) return to_; --left_; return value(); }
  void skip(int n) { left_ = std::max(0, left_ - n); }
  bool fill(float* out, int n) { if (!moving()) { for (int i = 0; i < n; ++i) out[i] = to_; return false; } for (int i = 0; i < n; ++i) out[i] = next(); return true; } // false: every value is the same
private:
  int len_ = 1, left_ = 0; float to_ = 0, from_ = 0, step_ = 0;
};
// Two one-pole filters in a row: starts and stops without a corner, so even big jumps leave no zipper noise. Gets within 1% in the set time.
class Smooth {
public:
  void setTime(double seconds, double rate) { a_ = seconds <= 0 ? 1.f : float(1 - std::exp(-6.64 / std::max(1., seconds * rate))); }
  void snap(float v) { to_ = v; x_ = y_ = 0; still_ = true; }
  void target(float v) { if (v != to_) { x_ += to_ - v; y_ += to_ - v; to_ = v; still_ = false; } }
  float value() const { return to_ + y_; } float goal() const { return to_; } bool moving() const { return !still_; }
  float next() {
    if (still_) return to_; x_ -= a_ * x_; y_ += a_ * (x_ - y_);
    const float e = 2e-6f * (1.f + __builtin_fabsf(to_)); if (__builtin_fabsf(x_) < e && __builtin_fabsf(y_) < e) { x_ = y_ = 0; still_ = true; } return to_ + y_;
  }
  void skip(int n) { while (n-- > 0 && !still_) next(); }
  bool fill(float* out, int n) { if (still_) { for (int i = 0; i < n; ++i) out[i] = to_; return false; } for (int i = 0; i < n; ++i) out[i] = next(); return true; } // false: every value is the same
private:
  float a_ = 1, x_ = 0, y_ = 0, to_ = 0; bool still_ = true; // x_ and y_ are distances from the target, so rounding can never leave them stuck
};
// x *= value, taking the quick way when nothing moves.
template <class S> inline void applyGain(S& s, float* const* ch, int channels, int n) {
  if (!s.moving()) { float g = s.value(); if (g != 1.f) for (int c = 0; c < channels; ++c) for (int i = 0; i < n; ++i) ch[c][i] *= g; return; }
  for (int at = 0; at < n;) { float g[64]; int m = std::min(n - at, 64); s.fill(g, m); for (int c = 0; c < channels; ++c) { float* x = ch[c] + at; for (int i = 0; i < m; ++i) x[i] *= g[i]; } at += m; }
}
inline float timeCoef(double seconds, double rate) { return seconds <= 0 ? 0.f : float(std::exp(-1. / (seconds * rate))); } // one-pole memory: 63% of the way after `seconds`
} // namespace daw::dsp
