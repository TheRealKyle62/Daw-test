#include "io/resample.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <immintrin.h>
#include <map>
#include <mutex>
#include <numbers>
#include <numeric>
namespace daw {
struct Resampler::Table { int taps = 0; int64_t phases = 0; bool blend = false; std::vector<float> c; const float* row(int64_t p) const { return c.data() + size_t(p) * size_t(taps); } }; // blend: too many phases to store, so read between two rows
namespace {
constexpr double kBeta = 13.6; constexpr int kTaps = 256; constexpr int64_t kMost = 4096;
double bessel0(double x) { double s = 1, t = 1; for (int k = 1; k < 200; ++k) { t *= x * x / (4.0 * k * k); s += t; if (t < s * 1e-18) break; } return s; }
void ratio(double in, double out, int64_t& up, int64_t& down) {
  in = std::clamp(in, 100.0, 1e7); out = std::clamp(out, 100.0, 1e7); double k = in == std::floor(in) && out == std::floor(out) ? 1 : 1000; int64_t a = std::llround(out * k), b = std::llround(in * k), g = std::gcd(a, b); up = a / g; down = b / g;
}
inline float dot(const float* a, const float* b, int n) {
  __m256 s0 = _mm256_setzero_ps(), s1 = s0, s2 = s0, s3 = s0;
  for (int i = 0; i < n; i += 32) { s0 = _mm256_fmadd_ps(_mm256_loadu_ps(a + i), _mm256_loadu_ps(b + i), s0); s1 = _mm256_fmadd_ps(_mm256_loadu_ps(a + i + 8), _mm256_loadu_ps(b + i + 8), s1); s2 = _mm256_fmadd_ps(_mm256_loadu_ps(a + i + 16), _mm256_loadu_ps(b + i + 16), s2); s3 = _mm256_fmadd_ps(_mm256_loadu_ps(a + i + 24), _mm256_loadu_ps(b + i + 24), s3); }
  // The last sums go in double: large and small partial sums meet here
  auto wide = [](__m256 v) { return _mm256_add_pd(_mm256_cvtps_pd(_mm256_castps256_ps128(v)), _mm256_cvtps_pd(_mm256_extractf128_ps(v, 1))); };
  __m256d t = _mm256_add_pd(_mm256_add_pd(wide(s0), wide(s1)), _mm256_add_pd(wide(s2), wide(s3))); alignas(32) double d[4]; _mm256_store_pd(d, t); return float(d[0] + d[1] + d[2] + d[3]);
}
} // namespace
Resampler::Resampler(double in, double out, int channels) : ch_(std::max(1, channels)) {
  ratio(in, out, up_, down_); if (passThrough()) return;
  static std::mutex m; static std::map<std::pair<int64_t, int64_t>, std::weak_ptr<const Table>> cache; std::lock_guard l(m); auto& slot = cache[{up_, down_}]; t_ = slot.lock();
  if (!t_) {
    auto t = std::make_shared<Table>(); double narrow = std::min(1.0, double(up_) / double(down_)); // below 1 when the output rate is the lower one
    t->taps = int(std::min(8192.0, std::ceil(kTaps / narrow / 32) * 32)); t->blend = up_ > kMost; t->phases = t->blend ? kMost : up_; int64_t rows = t->phases + (t->blend ? 1 : 0); t->c.resize(size_t(rows) * size_t(t->taps));
    // The stop band starts exactly at the lower Nyquist frequency: half the transition is taken off the cutoff.
    double half = t->taps / 2.0, width = (kBeta / 0.1102 + 0.75) / (2.285 * (t->taps - 1)) / std::numbers::pi, cut = narrow - width / 2, i0 = bessel0(kBeta); std::vector<double> r(size_t(t->taps));
    for (int64_t p = 0; p < rows; ++p) {
      double sum = 0; for (int j = 0; j < t->taps; ++j) { double x = j - (half - 1) - double(p) / double(t->phases), w = x / half, a = std::numbers::pi * cut * x; double v = (std::fabs(a) < 1e-9 ? 1 : std::sin(a) / a) * (std::fabs(w) < 1 ? bessel0(kBeta * std::sqrt(1 - w * w)) / i0 : 0); r[size_t(j)] = v; sum += v; }
      for (int j = 0; j < t->taps; ++j) t->c[size_t(p) * size_t(t->taps) + size_t(j)] = float(r[size_t(j)] / sum);
    }
    t_ = t; slot = t_;
  }
  h_.assign(size_t(ch_), std::vector<float>(size_t(t_->taps / 2 - 1), 0.f)); have_ = size_t(t_->taps / 2 - 1); base_ = -int64_t(have_);
}
int64_t Resampler::framesOut(int64_t n, double in, double out) { int64_t u, d; ratio(in, out, u, d); return int64_t((__int128(std::max<int64_t>(0, n)) * u + d - 1) / d); }
void Resampler::run(std::vector<float>& out, int64_t limit) {
  const int T = t_->taps; int64_t end = base_ + int64_t(have_); // input frames up to here are known
  while (made_ < limit && at_ + T / 2 < end) {
    size_t from = size_t(at_ - (T / 2 - 1) - base_); size_t o = out.size(); out.resize(o + size_t(ch_));
    if (!t_->blend) { const float* c = t_->row(phase_); for (int k = 0; k < ch_; ++k) out[o + size_t(k)] = dot(c, h_[size_t(k)].data() + from, T); }
    else { double p = double(phase_) * double(t_->phases) / double(up_); int64_t r = std::min(int64_t(p), t_->phases - 1); float f = float(p - double(r)); for (int k = 0; k < ch_; ++k) { float a = dot(t_->row(r), h_[size_t(k)].data() + from, T), b = dot(t_->row(r + 1), h_[size_t(k)].data() + from, T); out[o + size_t(k)] = a + (b - a) * f; } }
    ++made_; phase_ += down_; at_ += phase_ / up_; phase_ %= up_;
  }
  if (size_t drop = size_t(std::max<int64_t>(0, std::min(at_ - (T / 2 - 1), end) - base_)); drop > 65536 || drop == have_) { for (auto& h : h_) { std::memmove(h.data(), h.data() + drop, (have_ - drop) * sizeof(float)); h.resize(have_ - drop); } have_ -= drop; base_ += int64_t(drop); }
}
void Resampler::push(const float* x, int64_t n, std::vector<float>& out) {
  if (n <= 0) return; if (passThrough()) { out.insert(out.end(), x, x + n * ch_); in_ += n; return; }
  for (int64_t at = 0; at < n;) { int64_t m = std::min<int64_t>(n - at, 16384); for (int k = 0; k < ch_; ++k) { auto& h = h_[size_t(k)]; h.resize(have_ + size_t(m)); float* d = h.data() + have_; const float* s = x + at * ch_ + k; for (int64_t i = 0; i < m; ++i) d[i] = s[i * ch_]; } have_ += size_t(m); in_ += m; at += m; run(out, INT64_MAX); }
}
void Resampler::finish(std::vector<float>& out) {
  if (passThrough() || !in_) return; int64_t want = int64_t((__int128(in_) * up_ + down_ - 1) / down_);
  for (auto& h : h_) h.resize(have_ + size_t(t_->taps / 2 + 1), 0.f); have_ += size_t(t_->taps / 2 + 1); run(out, want);
}
std::vector<float> resample(const float* x, int ch, int64_t n, double in, double out) { Resampler r(in, out, ch); std::vector<float> o; o.reserve(size_t(Resampler::framesOut(n, in, out) * ch)); r.push(x, n, o); r.finish(o); return o; }
} // namespace daw
