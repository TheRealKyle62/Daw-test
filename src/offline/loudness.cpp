#include "offline/loudness.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <immintrin.h>
#include <numbers>
namespace daw {
namespace {
double toLufs(double e) { return e > 1e-20 ? std::max(kNoLoudness, -0.691 + 10 * std::log10(e)) : kNoLoudness; }
double toDb(double g) { return g > 1e-10 ? 20 * std::log10(g) : kNoLoudness; }
double bessel0(double x) { double s = 1, t = 1; for (int k = 1; k < 60; ++k) { t *= x * x / (4.0 * k * k); s += t; if (t < s * 1e-17) break; } return s; }
constexpr int kChunk = 512; // frames filtered at a time
} // namespace

std::vector<float> LoudnessMeter::defaultWeights(int n) {
  constexpr float s = 1.41253754f; // +1.5 dB
  switch (n) {
  case 4: return {1, 1, s, s};
  case 5: return {1, 1, 1, s, s};
  case 6: return {1, 1, 1, 0, s, s};
  case 7: return {1, 1, 1, 0, s, s, 1};
  default: break;
  }
  std::vector<float> w(size_t(std::max(0, n)), 1.f);
  if (n == 8 || n == 10 || n == 12 || n == 14 || n == 16) { w[3] = 0; w[4] = w[5] = s; } // rears and heights count as the front does
  return w;
}
void LoudnessMeter::prepare(double rate, int channels, const std::vector<float>& weights) {
  rate_ = std::clamp(rate, 8000.0, 768000.0); ch_ = std::clamp(channels, 1, kMaxChannels); hop_ = std::max(1, int(std::lround(rate_ / 10)));
  auto w = weights.empty() ? defaultWeights(ch_) : weights; for (int c = 0; c < kMaxChannels; ++c) w_[c] = c < int(w.size()) && std::isfinite(w[size_t(c)]) ? w[size_t(c)] : 0;
  // The standard gives coefficients at 48 kHz only. These are the analogue curves behind them, mapped to any rate.
  { double k = std::tan(std::numbers::pi * 1681.974450955533 / rate_), q = 0.7071752369554196, vh = std::pow(10, 3.999843853973347 / 20), vb = std::pow(vh, 0.4996667741545416), a = 1 + k / q + k * k; hs_ = {(vh + vb * k / q + k * k) / a, 2 * (k * k - vh) / a, (vh - vb * k / q + k * k) / a, 2 * (k * k - 1) / a, (1 - k / q + k * k) / a}; }
  { double k = std::tan(std::numbers::pi * 38.13547087602444 / rate_), q = 0.5003270373238773, a = 1 + k / q + k * k; hp_ = {1, -2, 1, 2 * (k * k - 1) / a, (1 - k / q + k * k) / a}; }
  over_ = rate_ < 70000 ? 4 : 2; // looks between the samples on a grid of 176.4 kHz or finer
  const double beta = 8.0, i0 = bessel0(beta); std::memset(fir_, 0, sizeof fir_);
  for (int p = 1; p < over_; ++p) { // point p sits p/over of the way from sample kTaps/2-1 to the next
    double sum = 0, t[kTaps]; for (int k = 0; k < kTaps; ++k) { double x = k - (kTaps / 2 - 1) - double(p) / over_, r = x / (kTaps / 2.0); t[k] = (std::fabs(x) < 1e-12 ? 1 : std::sin(std::numbers::pi * x) / (std::numbers::pi * x)) * (std::fabs(r) < 1 ? bessel0(beta * std::sqrt(1 - r * r)) / i0 : 0); sum += t[k]; }
    for (int k = 0; k < kTaps; ++k) fir_[p][k] = float(t[k] / sum);
  }
  hist_.assign(size_t(ch_) * (kTaps + kChunk + 8), 0.f); gate_.assign(kBins, {}); lra_.assign(kBins, {}); reset();
}
void LoudnessMeter::reset() {
  std::memset(z_, 0, sizeof z_); std::memset(sum_, 0, sizeof sum_); sub_.fill(0); at_ = 0; frames_ = steps_ = 0; m_ = s_ = mMax_ = sMax_ = kNoLoudness;
  std::fill(gate_.begin(), gate_.end(), Bin{}); std::fill(lra_.begin(), lra_.end(), Bin{}); std::fill(hist_.begin(), hist_.end(), 0.f); std::memset(tp_, 0, sizeof tp_); std::memset(sp_, 0, sizeof sp_); tpStep_ = 0;
}
// Both filter stages for up to four channels at once, in double precision, adding up squares.
void LoudnessMeter::filterBlock(const float* const* ch, int n) {
  for (int g = 0; g < ch_; g += 4) {
    const float* in[4]; alignas(32) static constexpr float zero[kChunk] = {}; for (int c = 0; c < 4; ++c) in[c] = g + c < ch_ ? ch[g + c] : zero;
    alignas(32) double zz[4][4]; for (int k = 0; k < 4; ++k) for (int c = 0; c < 4; ++c) zz[k][c] = g + c < ch_ ? z_[g + c][k] : 0;
    __m256d z0 = _mm256_load_pd(zz[0]), z1 = _mm256_load_pd(zz[1]), z2 = _mm256_load_pd(zz[2]), z3 = _mm256_load_pd(zz[3]), acc = _mm256_setzero_pd();
    const __m256d b0 = _mm256_set1_pd(hs_[0]), b1 = _mm256_set1_pd(hs_[1]), b2 = _mm256_set1_pd(hs_[2]), a1 = _mm256_set1_pd(hs_[3]), a2 = _mm256_set1_pd(hs_[4]), c1 = _mm256_set1_pd(hp_[3]), c2 = _mm256_set1_pd(hp_[4]), tiny = _mm256_set1_pd(1e-30);
    for (int i = 0; i < n; ++i) {
      __m256d x = _mm256_cvtps_pd(_mm_setr_ps(in[0][i], in[1][i], in[2][i], in[3][i]));
      x = _mm256_and_pd(x, _mm256_cmp_pd(_mm256_andnot_pd(_mm256_set1_pd(-0.0), x), _mm256_set1_pd(1e12), _CMP_LT_OQ)); x = _mm256_add_pd(x, tiny); // a bad sample counts as silence and cannot poison the filter
      __m256d y = _mm256_fmadd_pd(b0, x, z0); z0 = _mm256_add_pd(_mm256_fnmadd_pd(a1, y, _mm256_mul_pd(b1, x)), z1); z1 = _mm256_fnmadd_pd(a2, y, _mm256_mul_pd(b2, x));
      __m256d o = _mm256_add_pd(y, z2); z2 = _mm256_add_pd(_mm256_fnmadd_pd(c1, o, _mm256_mul_pd(_mm256_set1_pd(-2), y)), z3); z3 = _mm256_fnmadd_pd(c2, o, y);
      acc = _mm256_fmadd_pd(o, o, acc);
    }
    alignas(32) double s[4]; _mm256_store_pd(s, acc); _mm256_store_pd(zz[0], z0); _mm256_store_pd(zz[1], z1); _mm256_store_pd(zz[2], z2); _mm256_store_pd(zz[3], z3);
    for (int c = 0; c < 4 && g + c < ch_; ++c) { sum_[g + c] += s[c]; for (int k = 0; k < 4; ++k) z_[g + c][k] = zz[k][c]; }
  }
}
void LoudnessMeter::peaks(const float* const* ch, int n) {
  const __m256 sign = _mm256_set1_ps(-0.f), top = _mm256_set1_ps(1e12f); // anything over 1e12, and NaN, is a broken sample and is ignored
  auto most = [](__m256 v) { alignas(32) float t[8]; _mm256_store_ps(t, v); return *std::max_element(t, t + 8); };
  auto clean = [&](__m256 v) { v = _mm256_andnot_ps(sign, v); return _mm256_and_ps(v, _mm256_cmp_ps(v, top, _CMP_LT_OQ)); };
  for (int c = 0; c < ch_; ++c) {
    float* h = hist_.data() + size_t(c) * (kTaps + kChunk + 8); std::memcpy(h + kTaps, ch[c], sizeof(float) * size_t(n)); std::memset(h + kTaps + n, 0, 8 * sizeof(float));
    __m256 mx = _mm256_setzero_ps(); for (int i = 0; i < n; i += 8) mx = _mm256_max_ps(mx, clean(_mm256_loadu_ps(h + kTaps + i)));
    float pk = most(mx); sp_[c] = std::max(sp_[c], pk);
    if (over_ > 1) { // points between the samples, eight neighbouring places at once
      __m256 best = _mm256_setzero_ps(); static const __m256i lane = _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7);
      for (int k = 0; k < n; k += 8) {
        __m256 y[3] = {_mm256_setzero_ps(), _mm256_setzero_ps(), _mm256_setzero_ps()};
        for (int q = 0; q < kTaps; ++q) { __m256 x = _mm256_loadu_ps(h + k + 1 + q); for (int p = 1; p < over_; ++p) y[p - 1] = _mm256_fmadd_ps(_mm256_set1_ps(fir_[p][q]), x, y[p - 1]); }
        __m256 use = _mm256_castsi256_ps(_mm256_cmpgt_epi32(_mm256_set1_epi32(n - k), lane)); for (int p = 1; p < over_; ++p) best = _mm256_max_ps(best, _mm256_and_ps(use, clean(y[p - 1])));
      }
      pk = std::max(pk, most(best));
    }
    tp_[c] = std::max(tp_[c], pk); tpStep_ = std::max(tpStep_, pk); std::memmove(h, h + n, sizeof(float) * kTaps);
  }
}
void LoudnessMeter::step() {
  double e = 0; for (int c = 0; c < ch_; ++c) { e += w_[c] * sum_[c]; sum_[c] = 0; } e /= hop_; if (!std::isfinite(e) || e < 0) e = 0;
  sub_[size_t(steps_ % 30)] = e; ++steps_; at_ = 0; double m = 0, s = 0; for (int k = 1; k <= 4; ++k) m += sub_[size_t((steps_ + 30 - k) % 30)]; for (double v : sub_) s += v; m /= 4; s /= 30;
  m_ = toLufs(m); s_ = toLufs(s);
  auto put = [](std::vector<Bin>& h, double l, double en) { if (l < -70) return; int b = std::min(kBins - 1, int((l + 70) * 100)); h[size_t(b)].n++; h[size_t(b)].e += en; };
  if (steps_ >= 4) { mMax_ = std::max(mMax_, m_); put(gate_, m_, m); } // windows that reach before the start are shown live but never counted
  if (steps_ >= 30) { sMax_ = std::max(sMax_, s_); put(lra_, s_, s); }
  if (onStep) onStep(m_, s_, toDb(tpStep_)); tpStep_ = 0;
}
void LoudnessMeter::add(const float* const* ch, int64_t n) {
  if (!ch_) return; const float* p[kMaxChannels];
  for (int64_t at = 0; at < n;) { int m = int(std::min<int64_t>({kChunk, n - at, hop_ - at_})); for (int c = 0; c < ch_; ++c) p[c] = ch[c] + at; filterBlock(p, m); peaks(p, m); at += m; at_ += m; frames_ += m; if (at_ == hop_) step(); }
}
void LoudnessMeter::addInterleaved(const float* x, int64_t n) {
  if (!ch_) return; alignas(32) float b[kMaxChannels][kChunk]; const float* p[kMaxChannels]; for (int c = 0; c < ch_; ++c) p[c] = b[c];
  for (int64_t at = 0; at < n;) { int m = int(std::min<int64_t>(kChunk, n - at)); for (int c = 0; c < ch_; ++c) for (int i = 0; i < m; ++i) b[c][i] = x[(at + i) * ch_ + c]; add(p, m); at += m; }
}
double LoudnessMeter::integrated() const {
  double e = 0; uint64_t n = 0; for (auto& b : gate_) { e += b.e; n += b.n; } if (!n) return kNoLoudness;
  double cut = toLufs(e / double(n)) - 10; int from = std::clamp(int(std::ceil((cut + 70) * 100)), 0, kBins); e = 0; n = 0; for (int b = from; b < kBins; ++b) { e += gate_[size_t(b)].e; n += gate_[size_t(b)].n; }
  return n ? toLufs(e / double(n)) : kNoLoudness;
}
double LoudnessMeter::range() const {
  double e = 0; uint64_t n = 0; for (auto& b : lra_) { e += b.e; n += b.n; } if (n < 2) return 0;
  double cut = toLufs(e / double(n)) - 20; int from = std::clamp(int(std::ceil((cut + 70) * 100)), 0, kBins); n = 0; for (int b = from; b < kBins; ++b) n += lra_[size_t(b)].n; if (n < 2) return 0;
  auto at = [&](double f) { uint64_t want = uint64_t(std::llround(f * double(n - 1))) + 1, c = 0; for (int b = from; b < kBins; ++b) if ((c += lra_[size_t(b)].n) >= want) return b / 100.0; return 0.0; };
  return at(.95) - at(.10);
}
double LoudnessMeter::truePeak() const { float p = 0; for (int c = 0; c < ch_; ++c) p = std::max(p, tp_[c]); return toDb(p); }
double LoudnessMeter::truePeak(int c) const { return c >= 0 && c < ch_ ? toDb(tp_[c]) : kNoLoudness; }
double LoudnessMeter::samplePeak() const { float p = 0; for (int c = 0; c < ch_; ++c) p = std::max(p, sp_[c]); return toDb(p); }
LoudnessResult LoudnessMeter::result() const { LoudnessResult r; r.integrated = integrated(); r.range = range(); r.momentaryMax = mMax_; r.shortMax = sMax_; r.truePeak = truePeak(); r.samplePeak = samplePeak(); r.frames = frames_; r.rate = rate_; return r; }

LoudnessResult measureLoudness(const float* x, int channels, int64_t frames, double rate, const std::vector<float>& weights, const std::function<bool(double)>& progress) {
  LoudnessMeter m; m.prepare(rate, channels, weights); std::vector<float> a, b, c; size_t n = size_t(std::max<int64_t>(0, frames) / std::max(1, int(std::lround(rate / 10))) + 1); a.reserve(n); b.reserve(n); c.reserve(n);
  m.onStep = [&](double mo, double sh, double pk) { a.push_back(float(mo)); b.push_back(float(sh)); c.push_back(float(pk)); };
  for (int64_t at = 0; at < frames; at += 65536) { m.addInterleaved(x + at * channels, std::min<int64_t>(65536, frames - at)); if (progress && !progress(double(std::min(frames, at + 65536)) / double(frames))) break; }
  // The interpolator looks 16 samples ahead, so push the last ones through before reading the peak.
  std::vector<float> tail(size_t(64 * channels), 0.f); LoudnessResult r = m.result(); m.onStep = {}; m.addInterleaved(tail.data(), 64); r.truePeak = m.truePeak(); r.momentary = std::move(a); r.shortTerm = std::move(b); r.peak = std::move(c); return r;
}
double loudnessGain(const LoudnessResult& r, double target, double ceiling) {
  if (r.integrated <= kNoLoudness) return 0; double g = target - r.integrated; return r.truePeak > kNoLoudness ? std::min(g, ceiling - r.truePeak) : g;
}
} // namespace daw
