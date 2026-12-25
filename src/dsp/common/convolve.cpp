#include "dsp/common/convolve.h"
#include <immintrin.h>
namespace daw::dsp {
void FirKernel::load(const float* h, int taps, RealFft& f, float* sc) {
  used_ = std::min(max_, (taps + part_ - 1) / part_);
  for (int k = 0; k < used_; ++k) { int n = std::min(part_, taps - k * part_); std::memset(sc, 0, sizeof(float) * size_t(2 * part_)); std::memcpy(sc, h + k * part_, sizeof(float) * size_t(n)); f.forward(sc, re_.data() + stride_ * size_t(k), im_.data() + stride_ * size_t(k)); }
}
void InputSpectra::push(const float* b, RealFft& f) {
  std::memmove(win_.data(), win_.data() + part_, sizeof(float) * size_t(part_)); std::memcpy(win_.data() + part_, b, sizeof(float) * size_t(part_)); at_ = at_ ? at_ - 1 : n_ - 1; f.forward(win_.data(), re_.data() + stride_ * size_t(at_), im_.data() + stride_ * size_t(at_));
}
void InputSpectra::addTo(const FirKernel& k, float* re, float* im) const { // two partitions per pass: fewer trips through memory
  const int parts = std::min(k.parts(), n_), bins = part_ + 1; auto X = [&](int p) { int q = at_ + p; if (q >= n_) q -= n_; return stride_ * size_t(q); };
  int p = 0;
  for (; p + 2 <= parts; p += 2) {
    const float *a = re_.data() + X(p), *b = im_.data() + X(p), *c = k.re(p), *d = k.im(p), *e = re_.data() + X(p + 1), *f = im_.data() + X(p + 1), *g = k.re(p + 1), *h = k.im(p + 1);
    for (int i = 0; i < bins; i += 8) { // rows are padded, so the last group may run past the end
      __m256 ar = _mm256_loadu_ps(a + i), ai = _mm256_loadu_ps(b + i), hr = _mm256_loadu_ps(c + i), hi = _mm256_loadu_ps(d + i), br = _mm256_loadu_ps(e + i), bi = _mm256_loadu_ps(f + i), gr = _mm256_loadu_ps(g + i), gi = _mm256_loadu_ps(h + i);
      __m256 r = _mm256_fnmadd_ps(ai, hi, _mm256_fmadd_ps(ar, hr, _mm256_loadu_ps(re + i))), m = _mm256_fmadd_ps(ai, hr, _mm256_fmadd_ps(ar, hi, _mm256_loadu_ps(im + i)));
      _mm256_storeu_ps(re + i, _mm256_fnmadd_ps(bi, gi, _mm256_fmadd_ps(br, gr, r))); _mm256_storeu_ps(im + i, _mm256_fmadd_ps(bi, gr, _mm256_fmadd_ps(br, gi, m)));
    }
  }
  for (; p < parts; ++p) { const float *a = re_.data() + X(p), *b = im_.data() + X(p), *c = k.re(p), *d = k.im(p); for (int i = 0; i < bins; ++i) { re[i] += a[i] * c[i] - b[i] * d[i]; im[i] += a[i] * d[i] + b[i] * c[i]; } }
}
void Convolver::prepare(int taps, int part, int fadeBlocks) {
  part_ = part; fadeLen_ = std::max(1, fadeBlocks); f_ = std::make_unique<RealFft>(2 * part); for (auto& k : k_) k.prepare(taps, part); in_.prepare(part, k_[0].maxParts());
  for (auto* b : {&ib_, &ob_}) b->resize(size_t(part)); for (auto* b : {&sc_, &ar_, &ai_, &br_}) b->resize(size_t(2 * part + 16)); any_ = false; cur_ = 0; reset();
}
void Convolver::reset() { in_.clear(); ib_.clear(); ob_.clear(); at_ = 0; fade_ = 0; }
bool Convolver::setIr(const float* h, int taps) { if (fade_ > 0) return false; if (!any_) { k_[cur_].load(h, taps, *f_, sc_.data()); any_ = true; return true; } k_[cur_ ^ 1].load(h, taps, *f_, sc_.data()); fade_ = fadeLen_; return true; }
void Convolver::block() {
  in_.push(ib_.data(), *f_); const size_t n = size_t(part_ + 1); auto run = [&](const FirKernel& k, Buf& o) { std::memset(ar_.data(), 0, sizeof(float) * (n + 8)); std::memset(ai_.data(), 0, sizeof(float) * (n + 8)); in_.addTo(k, ar_.data(), ai_.data()); f_->inverse(ar_.data(), ai_.data(), o.data()); };
  run(k_[cur_], sc_); if (fade_ > 0) { run(k_[cur_ ^ 1], br_); float a = float(fadeLen_ - fade_) / float(fadeLen_), d = 1.f / float(fadeLen_ * part_); for (int i = 0; i < part_; ++i) { float g = a + d * float(i); sc_[size_t(part_ + i)] += g * (br_[size_t(part_ + i)] - sc_[size_t(part_ + i)]); } if (--fade_ == 0) cur_ ^= 1; }
  std::memcpy(ob_.data(), sc_.data() + part_, sizeof(float) * size_t(part_));
}
void Convolver::process(float* x, int n) {
  while (n > 0) { int m = std::min(n, part_ - at_); for (int i = 0; i < m; ++i) { float v = x[i]; x[i] = ob_[size_t(at_ + i)]; ib_[size_t(at_ + i)] = v; } at_ += m; x += m; n -= m; if (at_ == part_) { block(); at_ = 0; } }
}
} // namespace daw::dsp
