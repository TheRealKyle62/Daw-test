#include "io/pcm_codec.h"
#include "io/audio_file.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
namespace daw {
static float law(uint8_t v, int kind) {
  int t; if (kind == 1) { v ^= 0x55; t = (v & 15) << 4; int s = (v & 0x70) >> 4; t = s == 0 ? t + 8 : (t + 0x108) << (s - 1); return float(v & 0x80 ? t : -t) / 32768.f; }
  v = uint8_t(~v); t = (((v & 15) << 3) + 0x84) << ((v & 0x70) >> 4); return float(v & 0x80 ? 0x84 - t : t - 0x84) / 32768.f;
}
void pcmToFloat(const uint8_t* p, float* x, int64_t n, const PcmLayout& l) {
  if (l.law) { for (int64_t i = 0; i < n; ++i) x[i] = law(p[i], l.law); return; }
  if (l.isFloat) { for (int64_t i = 0; i < n; ++i, p += l.bytes) { uint8_t b[8]; for (int k = 0; k < l.bytes; ++k) b[k] = p[l.big ? l.bytes - 1 - k : k]; float v; if (l.bytes == 4) std::memcpy(&v, b, 4); else { double d; std::memcpy(&d, b, 8); v = float(d); } x[i] = std::fabs(v) < 1e10f ? v : 0.f; } return; } // the comparison is false for NaN
  if (l.bytes == 2 && !l.big) { for (int64_t i = 0; i < n; ++i) { int16_t v; std::memcpy(&v, p + 2 * i, 2); x[i] = float(v) * (1.f / 32768); } return; }
  if (l.bytes == 1) { for (int64_t i = 0; i < n; ++i) x[i] = l.unsigned8 ? float(int(p[i]) - 128) / 128.f : float(int8_t(p[i])) / 128.f; return; }
  for (int64_t i = 0; i < n; ++i, p += l.bytes) { uint32_t v = 0; for (int k = 0; k < l.bytes; ++k) v = v << 8 | p[l.big ? k : l.bytes - 1 - k]; v <<= 32 - 8 * l.bytes; x[i] = float(double(int32_t(v)) * (1.0 / 2147483648.0)); }
}
void intsToBytes(const int32_t* v, uint8_t* p, size_t n, int by, bool big) { for (size_t i = 0; i < n; ++i, p += by) for (int k = 0; k < by; ++k) p[big ? by - 1 - k : k] = uint8_t(uint32_t(v[i]) >> (8 * k)); }

// Noise shaping: the filter follows the ear's threshold at this sample rate, so what the shorter word costs lands where it is hardest to hear.
static std::vector<double> earShape(double rate) {
  constexpr int kN = 512, kOrder = 9; std::vector<double> p(kN + 1); for (int k = 0; k <= kN; ++k) { double f = std::max(20.0, double(k) / kN * rate / 2) / 1000; double t = 3.64 * std::pow(f, -.8) - 6.5 * std::exp(-.6 * (f - 3.3) * (f - 3.3)) + 1e-3 * f * f * f * f; p[size_t(k)] = std::pow(10, -std::clamp(t, -8.0, 26.0) * .75 / 10); }
  double r[kOrder + 1]; for (int j = 0; j <= kOrder; ++j) { double s = 0; for (int k = 0; k <= kN; ++k) s += (k == 0 || k == kN ? .5 : 1) * p[size_t(k)] * std::cos(std::numbers::pi * j * k / kN); r[j] = s; }
  std::vector<double> a(kOrder + 1); a[0] = 1; double e = r[0]; for (int i = 1; i <= kOrder; ++i) { double k = r[i]; for (int j = 1; j < i; ++j) k += a[size_t(j)] * r[i - j]; k = -k / e; auto b = a; for (int j = 1; j < i; ++j) a[size_t(j)] = b[size_t(j)] + k * b[size_t(i - j)]; a[size_t(i)] = k; e *= 1 - k * k; }
  a.erase(a.begin()); return a;
}
Quantiser::Quantiser(int bits, int ch, double rate, Dither d, uint32_t seed) : bits_(std::clamp(bits, 8, 32)), ch_(std::max(1, ch)), d_(d), r_(0x9E3779B97F4A7C15ull ^ (uint64_t(seed) << 17 | seed)) { if (d == Dither::Shaped) { fir_ = earShape(rate); err_.assign(fir_.size() * size_t(ch_), 0); } }
void Quantiser::run(const float* x, int64_t n, int32_t* out) {
  const double full = std::ldexp(1.0, bits_ - 1), hi = full - 1, lo = -full; auto rnd = [&] { r_ ^= r_ << 13; r_ ^= r_ >> 7; r_ ^= r_ << 17; return double(r_ >> 12) * 0x1p-52; }; const int O = int(fir_.size());
  for (int64_t i = 0; i < n; ++i) {
    for (int c = 0; c < ch_; ++c) {
      double v = double(x[i * ch_ + c]) * full; if (!(std::fabs(v) < 1e15)) v = 0; double w = v; double* e = O ? err_.data() + c * O : nullptr; for (int k = 0; k < O; ++k) w += fir_[size_t(k)] * e[(at_ + O - 1 - k) % O];
      double y = std::floor(w + (d_ == Dither::None ? 0 : rnd() - rnd()) + .5); if (y > hi || y < lo) { if (v > hi + 1 || v < lo - 1) ++clipped_; y = std::clamp(y, lo, hi); } if (O) e[at_ % O] = std::clamp(y - w, -2.0, 2.0); out[i * ch_ + c] = int32_t(y);
    }
    if (O) at_ = (at_ + 1) % O;
  }
}
} // namespace daw
