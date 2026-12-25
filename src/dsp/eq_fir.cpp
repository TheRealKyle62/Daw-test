#include "dsp/eq_fir.h"
#include <bit>
namespace daw {
using namespace dsp;
void eqMagnitude(const EqBand& b, double rate, int n, float* out) {
  if (!b.on) return; struct R { double n[3], d[3], g; }; R r[8]; int m = 0; const double q = b.q; // each section as (n0 + n1 W + n2 W^2) / (d0 + d1 W + d2 W^2), W = (f / centre)^2
  auto pass = [&](bool low, double qq) { if (qq <= 0) r[m++] = low ? R{{1, 0, 0}, {1, 1, 0}, 1} : R{{0, 1, 0}, {1, 1, 0}, 1}; else { const double k = 1 / (qq * qq) - 2; r[m++] = low ? R{{1, 0, 0}, {1, k, 1}, 1} : R{{0, 0, 1}, {1, k, 1}, 1}; } };
  auto two = [&](double wp, double kp, double wz, double kz, double dc) { const double p2 = wp * wp, z2 = wz * wz; r[m++] = R{{z2 * z2, (kz * kz - 2) * z2, 1}, {p2 * p2, (kp * kp - 2) * p2, 1}, dc * dc * (p2 / z2) * (p2 / z2)}; };
  const double A = std::pow(10, b.gain / 40), ra = std::sqrt(A);
  switch (b.type) {
  case EqType::Bell: two(1, 1 / (A * q), 1, A / q, 1); break; case EqType::LowShelf: two(1 / ra, 1 / q, ra, 1 / q, A * A); break; case EqType::HighShelf: two(ra, 1 / q, 1 / ra, 1 / q, 1); break;
  case EqType::Tilt: two(ra, 2 / q, 1 / ra, 2 / q, 1); r[m - 1].g /= A * A; break; case EqType::Notch: r[m++] = R{{1, -2, 1}, {1, 1 / (q * q) - 2, 1}, 1}; break; case EqType::BandPass: r[m++] = R{{0, 1 / (q * q), 0}, {1, 1 / (q * q) - 2, 1}, 1}; break;
  default: { double qs[8]; int k = butterworth(eqOrder[b.slope], qs); if (qs[0] > 0) { int top = 0; for (int i = 1; i < k; ++i) if (qs[i] > qs[top]) top = i; qs[top] *= q / 0.70710678; } for (int i = 0; i < k; ++i) pass(b.type == EqType::HighCut, qs[i]); }
  }
  const float step = float(rate / 2 / n / b.freq);
  for (int j = 0; j < m; ++j) {
    const __m256 n0 = _mm256_set1_ps(float(r[j].n[0] * r[j].g)), n1 = _mm256_set1_ps(float(r[j].n[1] * r[j].g)), n2 = _mm256_set1_ps(float(r[j].n[2] * r[j].g)), d0 = _mm256_set1_ps(float(r[j].d[0])), d1 = _mm256_set1_ps(float(r[j].d[1])), d2 = _mm256_set1_ps(float(r[j].d[2])), eight = _mm256_set1_ps(8), st = _mm256_set1_ps(step); __m256 i8 = _mm256_setr_ps(0, 1, 2, 3, 4, 5, 6, 7);
    for (int i = 0; i <= n; i += 8) { __m256 w = _mm256_mul_ps(i8, st), W = _mm256_mul_ps(w, w); __m256 v = _mm256_div_ps(_mm256_fmadd_ps(_mm256_fmadd_ps(n2, W, n1), W, n0), _mm256_fmadd_ps(_mm256_fmadd_ps(d2, W, d1), W, d0)); v = _mm256_mul_ps(_mm256_max_ps(v, _mm256_setzero_ps()), _mm256_loadu_ps(out + i)); _mm256_storeu_ps(out + i, v); i8 = _mm256_add_ps(i8, eight); } // out has spare room at the end
  }
}
void MatrixFir::prepare(int ch, int taps, int part) { part_ = part; ch_ = ch; f_ = std::make_unique<RealFft>(2 * part); for (auto& s : s_) { for (auto& k : s.k) k.prepare(taps, part); s.matrix = false; } in_ = std::vector<InputSpectra>(size_t(ch)); for (auto& i : in_) i.prepare(part, s_[0].k[0].maxParts()); ib_.resize(ch, size_t(part)); ob_.resize(ch, size_t(part)); for (auto* b : {&ar_, &ai_, &sc_, &sd_}) b->resize(size_t(2 * part + 16)); reset(); }
void MatrixFir::reset() { for (auto& i : in_) i.clear(); ib_.clear(); ob_.clear(); at_ = 0; if (fade_) { cur_ ^= 1; fade_ = 0; } }
void MatrixFir::load(Which w, const float* h, int taps) { s_[cur_ ^ 1].k[w].load(h, taps, *f_, sc_.data()); }
void MatrixFir::commit(bool matrix, bool cut) { s_[cur_ ^ 1].matrix = matrix && ch_ >= 2; if (cut) cur_ ^= 1; else fade_ = kFade; }
void MatrixFir::block() {
  for (int c = 0; c < ch_; ++c) in_[size_t(c)].push(ib_[c], *f_);
  for (int c = 0; c < ch_; ++c) {
    auto make = [&](const Set& s, Buf& o) { const size_t b = sizeof(float) * size_t(part_ + 9); std::memset(ar_.data(), 0, b); std::memset(ai_.data(), 0, b); if (s.matrix && c < 2) { in_[0].addTo(s.k[c ? RL : LL], ar_.data(), ai_.data()); in_[1].addTo(s.k[c ? RR : LR], ar_.data(), ai_.data()); } else in_[size_t(c)].addTo(s.k[All], ar_.data(), ai_.data()); f_->inverse(ar_.data(), ai_.data(), o.data()); };
    make(s_[cur_], sc_); float* o = ob_[c]; const float* a = sc_.data() + part_; if (fade_ > 0) { make(s_[cur_ ^ 1], sd_); const float* z = sd_.data() + part_; const float g0 = float(kFade - fade_) / kFade, d = 1.f / float(kFade * part_); for (int i = 0; i < part_; ++i) o[i] = a[i] + (g0 + d * float(i)) * (z[i] - a[i]); } else std::memcpy(o, a, sizeof(float) * size_t(part_));
  }
  if (fade_ > 0 && --fade_ == 0) cur_ ^= 1;
}
void MatrixFir::run(float* const* x, int channels, int from, int n) { while (n > 0) { const int m = std::min(n, part_ - at_); for (int c = 0; c < channels; ++c) { float *p = x[c] + from, *i = ib_[c] + at_, *o = ob_[c] + at_; for (int k = 0; k < m; ++k) { float v = p[k]; p[k] = o[k]; i[k] = v; } } at_ += m; from += m; n -= m; if (at_ == part_) { block(); at_ = 0; } } }
void FirDesigner::prepare(int most) { f_.clear(); w_.clear(); for (int n = 256; n <= most; n *= 2) { f_.push_back(std::make_unique<RealFft>(n)); w_.emplace_back(size_t(n)); makeWindow(Window::Hann, w_.back().data(), n); for (float& v : w_.back()) v = std::pow(v, .75f); } re_.resize(size_t(most / 2 + 9)); im_.resize(size_t(most / 2 + 9)); x_.resize(size_t(most)); }
RealFft& FirDesigner::f(int n) { return *f_[size_t(std::bit_width(unsigned(n)) - 9)]; }
void FirDesigner::linear(const float* mag, int n, float* t) { im_.clear(); f(n).inverse(mag, im_.data(), x_.data()); const Buf& w = w_[size_t(std::bit_width(unsigned(n)) - 9)]; const int h = n / 2; for (int i = 0; i < h; ++i) { t[i + h] = x_[size_t(i)] * w[size_t(i + h)]; t[i] = x_[size_t(i + h)] * w[size_t(i)]; } }
void FirDesigner::minimum(const float* mag, int n, float* t, int keep) { // the log level folded onto positive time gives the matching phase
  const int h = n / 2; for (int i = 0; i <= h; ++i) re_[size_t(i)] = fastLog2(std::max(mag[i], 1e-5f)) * .69314718f; im_.clear(); auto& F = f(n); F.inverse(re_.data(), im_.data(), x_.data()); for (int i = 1; i < h; ++i) { x_[size_t(i)] *= 2; x_[size_t(i + h)] = 0; } x_[size_t(h)] *= 1; F.forward(x_.data(), re_.data(), im_.data());
  for (int i = 0; i <= h; ++i) { const float g = fastExp2(re_[size_t(i)] * 1.44269504f), a = im_[size_t(i)] * .159154943f; re_[size_t(i)] = g * fastCos(a); im_[size_t(i)] = g * fastSin(a); } F.inverse(re_.data(), im_.data(), x_.data()); for (int i = 0; i < keep; ++i) { const float e = float(i - keep / 2) / float(keep - keep / 2); t[i] = x_[size_t(i)] * (e <= 0 ? 1.f : .5f + .5f * fastCos(.5f * e)); }
}
} // namespace daw
