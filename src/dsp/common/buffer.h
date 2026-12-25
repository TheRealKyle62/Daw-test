#pragma once
// Aligned float memory and window shapes. Allocate in prepare(), never on the audio thread.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <new>
#include <utility>
#include <vector>
namespace daw::dsp {
class Buf { // 64-byte aligned floats, zeroed when sized
public:
  Buf() = default; explicit Buf(size_t n) { resize(n); }
  Buf(Buf&& o) noexcept : p_(std::exchange(o.p_, nullptr)), n_(std::exchange(o.n_, 0)) {}
  Buf& operator=(Buf&& o) noexcept { std::swap(p_, o.p_); std::swap(n_, o.n_); return *this; }
  Buf(const Buf& o) { resize(o.n_); if (n_) std::memcpy(p_, o.p_, n_ * sizeof(float)); }
  Buf& operator=(const Buf& o) { if (this != &o) { Buf t(o); *this = std::move(t); } return *this; }
  ~Buf() { release(); }
  void resize(size_t n) { if (n != n_) { release(); if (n) p_ = static_cast<float*>(::operator new((n + 16) * sizeof(float), std::align_val_t(64))); n_ = n; } clear(); } // 16 spare floats, so wide reads past the end stay inside
  void clear() { if (p_) std::memset(p_, 0, (n_ + 16) * sizeof(float)); }
  float* data() { return p_; } const float* data() const { return p_; } size_t size() const { return n_; }
  float& operator[](size_t i) { return p_[i]; } const float& operator[](size_t i) const { return p_[i]; }
  float* begin() { return p_; } float* end() { return p_ + n_; }
private:
  void release() { if (p_) ::operator delete(p_, std::align_val_t(64)); p_ = nullptr; n_ = 0; }
  float* p_ = nullptr; size_t n_ = 0;
};
class Planes { // several channels of the same length in one piece of memory
public:
  void resize(int channels, size_t frames) { stride_ = (frames + 31) & ~size_t(15); b_.resize(stride_ * size_t(channels)); p_.resize(size_t(channels)); for (size_t c = 0; c < p_.size(); ++c) p_[c] = b_.data() + c * stride_; frames_ = frames; }
  void clear() { b_.clear(); }
  float* operator[](int c) { return p_[size_t(c)]; } const float* operator[](int c) const { return p_[size_t(c)]; }
  float* const* ptrs() { return p_.data(); } int channels() const { return int(p_.size()); } size_t frames() const { return frames_; }
  Planes() = default; Planes(const Planes&) = delete; Planes& operator=(const Planes&) = delete;
private:
  Buf b_; std::vector<float*> p_; size_t stride_ = 0, frames_ = 0;
};

// Windows. periodic = true for spectrum analysis and overlap-add, false for filter design (symmetric).
enum class Window { Rect, Hann, Hamming, BlackmanHarris, FlatTop };
inline double windowAt(Window w, double x) { // x runs 0..1 across the window
  const double t = 6.283185307179586 * x;
  switch (w) {
  case Window::Rect: return 1;
  case Window::Hann: return 0.5 - 0.5 * std::cos(t);
  case Window::Hamming: return 0.54 - 0.46 * std::cos(t);
  case Window::BlackmanHarris: return 0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2 * t) - 0.01168 * std::cos(3 * t); // sidelobes under -92 dB
  case Window::FlatTop: return 0.21557895 - 0.41663158 * std::cos(t) + 0.277263158 * std::cos(2 * t) - 0.083578947 * std::cos(3 * t) + 0.006947368 * std::cos(4 * t); // reads levels to 0.01 dB
  }
  return 1;
}
inline void makeWindow(Window w, float* out, int n, bool periodic = true) { for (int i = 0; i < n; ++i) out[i] = float(windowAt(w, double(i) / double(periodic ? n : std::max(1, n - 1)))); }
inline double besselI0(double x) { double s = 1, t = 1; for (int k = 1; k < 60; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; if (t < s * 1e-17) break; } return s; }
inline double kaiserAt(double r, double beta) { return std::fabs(r) >= 1 ? (std::fabs(r) > 1 ? 0. : 1 / besselI0(beta)) : besselI0(beta * std::sqrt(1 - r * r)) / besselI0(beta); } // r runs -1..1
inline double kaiserBeta(double stopDb) { return stopDb > 50 ? 0.1102 * (stopDb - 8.7) : stopDb > 21 ? 0.5842 * std::pow(stopDb - 21, 0.4) + 0.07886 * (stopDb - 21) : 0; }
inline double sinc(double x) { return std::fabs(x) < 1e-9 ? 1. : std::sin(3.141592653589793 * x) / (3.141592653589793 * x); }
} // namespace daw::dsp
