#include "dsp/fx_util.h"
#include <memory>
namespace daw::fxu {
const Sinc<8>& sinc8() { static const Sinc<8> t(1, 6.5); return t; }
const Sinc<16>& sinc16(double ratio) {
  static constexpr double at[] = {1, 1.12, 1.25, 1.4, 1.6, 1.8, 2, 2.4, 2.8, 3.4, 4, 5, 6.5, 8};
  struct Set { std::vector<std::unique_ptr<Sinc<16>>> t; Set() { for (double r : at) t.push_back(std::make_unique<Sinc<16>>(1 / r, r > 1 ? 7 : 9)); } }; static const Set s;
  size_t k = 0; while (k + 1 < std::size(at) && ratio > at[k] * 1.04) ++k; return *s.t[k];
}
// y[i] = sum over k of h[k] * (x[i + k] + x[i + 2 * half - 1 - k]): an even, symmetric filter that only stores half its numbers.
static void firEven(const float* h, int half, const float* x, float* y, int n) {
  int m = 2 * half - 1, i = 0;
  for (; i + 8 <= n; i += 8) { F8 s = zero8(); for (int k = 0; k < half; ++k) s = fma(f8(h[k]), ld(x + i + k) + ld(x + i + m - k), s); st(y + i, s); }
  for (; i < n; ++i) { float s = 0; for (int k = 0; k < half; ++k) s = fma1(h[k], x[i + k] + x[i + m - k], s); y[i] = s; }
}
// Odd taps of a half-band filter with 4k - 1 taps, from the outside in. The middle tap is a half and every other tap is zero.
static void halfBand(float* h, int k) {
  double sum = 0; std::vector<double> t(static_cast<size_t>(k)); for (int i = 0; i < k; ++i) { double j = 2 * (k - i) - 1; t[size_t(i)] = 0.5 * dsp::sinc(j / 2) * dsp::kaiserAt(j / (2 * k), 9.6); sum += 2 * t[size_t(i)]; }
  for (int i = 0; i < k; ++i) h[i] = float(t[size_t(i)] * 0.5 / sum);
}
static void shift(Buf& b, int keep, int n) { std::memmove(b.data(), b.data() + n, size_t(keep) * 4); }

void Over::half(Stage& s, int k) { s.k = k; s.h.resize(size_t(k)); halfBand(s.h.data(), k); }
void Over::prepare(int factor, bool halfStep, int quality) {
  f_ = factor >= 8 ? 8 : factor >= 4 ? 4 : factor >= 2 ? 2 : 1; stages_ = f_ == 8 ? 3 : f_ == 4 ? 2 : f_ == 2 ? 1 : 0; even_ = halfStep && stages_ > 0; double lat = 0;
  static const int taps[3] = {0, 8, 5}; // later stages have far more room between what is kept and what must go
  for (int q = 0; q < stages_; ++q) {
    Stage& s = s_[q]; half(s, q ? taps[q] : quality); int n = kBlock << q, d; s.m = 0; // d: delay of this stage, counted at its low rate
    if (q == stages_ - 1 && even_) { // an even number of taps puts the middle between two samples
      s.m = q == 0 ? 4 * quality : 20; s.g.resize(size_t(s.m / 2)); double sum = 0; std::vector<double> t(static_cast<size_t>(s.m / 2));
      for (int i = 0; i < s.m / 2; ++i) { double j = double(s.m - 1) / 2 - i; t[size_t(i)] = 0.5 * dsp::sinc(j / 2) * dsp::kaiserAt(j / (double(s.m) / 2), 9.6); sum += 2 * t[size_t(i)]; }
      for (int i = 0; i < s.m / 2; ++i) s.g[size_t(i)] = float(t[size_t(i)] / sum);
      d = s.k - 1 + s.m / 4;
    } else d = 2 * s.k - 1;
    int unit = 1 << q; s.extra = (unit - d % unit) % unit; lat += double(d + s.extra) / unit;
    s.ux.resize(size_t(2 * s.k + n)); s.de.resize(size_t(std::max(2 * s.k, s.m) + 2 * s.extra + 2 * n + 8)); s.dn.resize(size_t(2 * s.k + s.extra + n + 8)); buf_[q].resize(size_t(2 * n));
  }
  tmp_.resize(size_t(kBlock * 8)); lat_ = int(lat + 0.5);
}
void Over::reset() { for (auto& s : s_) { s.ux.clear(); s.de.clear(); s.dn.clear(); } }
float* Over::up(const float* x, int n) {
  if (!stages_) { std::memcpy(tmp_.data(), x, size_t(n) * 4); return tmp_.data(); }
  for (int q = 0; q < stages_; ++q) {
    Stage& s = s_[q]; int keep = 2 * s.k - 1; float *u = s.ux.data(), *o = buf_[q].data(); alignas(32) float a[kBlock * 4]; std::memcpy(u + keep, x, size_t(n) * 4); firEven(s.h.data(), s.k, u, a, n);
    const float* c = u + s.k; for (int i = 0; i < n; ++i) { o[2 * i] = 2 * a[i]; o[2 * i + 1] = c[i]; }
    shift(s.ux, keep, n); x = o; n *= 2;
  }
  return buf_[stages_ - 1].data();
}
void Over::down(const float* y, float* out, int n) {
  if (!stages_) { if (out != y) std::memcpy(out, y, size_t(n) * 4); return; }
  for (int q = stages_ - 1; q >= 0; --q) {
    Stage& s = s_[q]; int m = n << q; float* o = q ? tmp_.data() : out; // m samples out of 2m
    if (s.m) { // plain even filter on the whole stream, every second result. The newest sample used is y[2i + 1 - 2 * extra]
      int keep = s.m + 2 * s.extra, half = s.m / 2; float* h = s.de.data(); std::memcpy(h + keep, y, size_t(2 * m) * 4); const float *x = h + 2, *g = s.g.data(); const I8 rev = _mm256_setr_epi32(7, 6, 5, 4, 3, 2, 1, 0);
      for (int i = 0; i < m; ++i) {
        const float* p = x + 2 * i; F8 t = zero8(); int k = 0; for (; k + 8 <= half; k += 8) t = fma(ld(g + k), ld(p + k) + _mm256_permutevar8x32_ps(ld(p + s.m - 8 - k), rev), t);
        float v = sum8(t); for (; k < half; ++k) v = fma1(g[k], p[k] + p[s.m - 1 - k], v); o[i] = v;
      }
      shift(s.de, keep, 2 * m);
    } else {
      int ke = 2 * s.k - 1 + s.extra, ko = s.k + s.extra; float *e = s.de.data(), *d = s.dn.data(); for (int i = 0; i < m; ++i) { e[ke + i] = y[2 * i]; d[ko + i] = y[2 * i + 1]; }
      alignas(32) float a[kBlock * 4]; firEven(s.h.data(), s.k, e, a, m); for (int i = 0; i < m; ++i) o[i] = a[i] + 0.5f * d[i];
      shift(s.de, ke, m); shift(s.dn, ko, m);
    }
    y = o;
  }
}
void Halve::prepare(int k) { k_ = k; h_.resize(size_t(k)); halfBand(h_.data(), k); e_.resize(size_t(k + kBlock + 8)); o_.resize(size_t(2 * k + kBlock + 8)); }
void Halve::reset() { e_.clear(); o_.clear(); }
void Halve::run(const float* y, float* out, int n) { // the middle tap falls on an even sample, so the delay is a whole number of samples
  int ke = k_ - 1, ko = 2 * k_ - 1; float *e = e_.data(), *o = o_.data(); for (int i = 0; i < n; ++i) { e[ke + i] = y[2 * i]; o[ko + i] = y[2 * i + 1]; }
  alignas(32) float a[kBlock]; firEven(h_.data(), k_, o, a, n); for (int i = 0; i < n; ++i) out[i] = a[i] + 0.5f * e[i];
  shift(e_, ke, n); shift(o_, ko, n);
}
} // namespace daw::fxu
