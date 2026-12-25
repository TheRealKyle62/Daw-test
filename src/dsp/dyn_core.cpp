#include "dsp/dyn_core.h"
namespace daw {
using namespace dsp;
void KeyFilter::run(float* const* x, int channels, int n) {
  if (!useH_ && !useL_) { h_.skip(0); return; }
  grid_.run(n, [&](int from, int m, bool first) {
    if (first && (h_.moving() || l_.moving() || dirty_)) { h_.next(); l_.next(); ch_ = svfHigh(fastExp2(h_.value()) / float(rate_), .71f); cl_ = svfLow(fastExp2(l_.value()) / float(rate_), .71f); dirty_ = false; }
    const auto a = spread(ch_), b = spread(cl_);
    for (int g = 0; g * 8 < channels; ++g) { const int nc = std::min(8, channels - g * 8); Svf8 p = s_[0][g], q = s_[1][g]; for (int i = from; i < from + m; ++i) { alignas(32) float t[8]{}; for (int c = 0; c < nc; ++c) t[c] = x[g * 8 + c][i]; __m256 v = _mm256_load_ps(t); if (useH_) v = p.tick(a, v); if (useL_) v = q.tick(b, v); _mm256_store_ps(t, v); for (int c = 0; c < nc; ++c) x[g * 8 + c][i] = t[c]; } s_[0][g] = p; s_[1][g] = q; }
  });
}
void FadeDelay::run(float* const* x, int channels, int n) {
  d_.write(x, channels, n);
  for (int at = 0; at < n;) {
    if (!f_.moving() && want_ != now_) { was_ = now_; now_ = want_; f_.snap(0); f_.target(1); }
    int m = f_.moving() ? std::min(f_.left(), n - at) : n - at; float* p[kMaxCh]; for (int c = 0; c < channels; ++c) p[c] = x[c] + at; d_.read(p, channels, m, now_ - at); // reads end m samples on, so shift back by what is already done
    if (f_.moving()) { float w[kBlockMax]; d_.read(b_.ptrs(), channels, m, was_ - at); f_.fill(w, m); for (int c = 0; c < channels; ++c) for (int i = 0; i < m; ++i) p[c][i] = b_[c][i] + w[i] * (p[c][i] - b_[c][i]); } at += m;
  }
  d_.advance(n);
}
void LevelDetector::run(const float* const* x, int channels, int n, float* const* db, bool rms, float ms) {
  const __m256 k = _mm256_set1_ps(1 - timeCoef(ms / 1000, rate_)), tiny = _mm256_set1_ps(1e-30f);
  for (int g = 0; g * 8 < channels; ++g) {
    const int nc = std::min(8, channels - g * 8); __m256 m = m_[g]; Analytic8 a = a_[g]; const float* const* s = x + g * 8; alignas(32) float t[kBlock][8];
    for (int i = 0; i < n; ++i) { __m256 v; if (nc <= 2) v = _mm256_castps128_ps256(_mm_setr_ps(s[0][i], s[nc - 1][i], 0, 0)), v = _mm256_insertf128_ps(v, _mm_setzero_ps(), 1); else { alignas(32) float u[8]{}; for (int c = 0; c < nc; ++c) u[c] = s[c][i]; v = _mm256_load_ps(u); }
      const __m256 p = _mm256_max_ps(a.tick(v), _mm256_mul_ps(v, v)); m = _mm256_add_ps(m, _mm256_mul_ps(k, _mm256_sub_ps(p, m))); _mm256_store_ps(t[i], _mm256_max_ps(tiny, rms ? m : p)); } // the splitter alone can read a sharp hit low, so the sample itself counts too
    m_[g] = m; a_[g] = a; for (int c = 0; c < nc; ++c) { float* o = db[g * 8 + c]; for (int i = 0; i < n; ++i) o[i] = t[i][c]; mapBuf(o, o, n, [](__m256 v) { return _mm256_mul_ps(fastLog2(v), _mm256_set1_ps(.5f * kDbPerOct)); }, [](float v) { return fastLog2(v) * (.5f * kDbPerOct); }); }
  }
}
void LevelDetector::link(float* const* db, int channels, int n, const float* amount) { if (channels < 2) return; for (int i = 0; i < n; ++i) { float m = db[0][i]; for (int c = 1; c < channels; ++c) m = std::max(m, db[c][i]); for (int c = 0; c < channels; ++c) db[c][i] = amount[i] >= 1 ? m : db[c][i] + amount[i] * (m - db[c][i]); } }
Ballistics::Times Ballistics::times(double rate, float a, float r, float h, bool automatic) { Times t; t.attack = timeCoef(a / 1000., rate); t.automatic = automatic; t.release = timeCoef((automatic ? std::min(r, 80.f) : r) / 1000., rate); t.slowUp = timeCoef(.35, rate); t.slowDown = timeCoef(std::max(1.2, r / 1000. * 4), rate); t.hold = int(h * rate / 1000); return t; }
void Ballistics::run(const float* want, float* out, int n, const Times& t) {
  float v = y, s = slow; int h = held;
  for (int i = 0; i < n; ++i) {
    float x = want[i]; if (t.automatic) { s = x + (s - x) * (x > s ? t.slowUp : t.slowDown); x = std::max(x, .85f * s); } // short peaks let go quickly, long loud stretches slowly
    if (x >= v) { v = x + (v - x) * t.attack; h = t.hold; } else if (h > 0) --h; else v = x + (v - x) * t.release; if (v < 1e-6f && v > -1e-6f) v = 0; out[i] = v;
  }
  y = v; slow = s; held = h;
}
void DynBase::record(const float* const* in, const float* const* out, int channels, int n, const float* gr) {
  for (int at = 0; at < n;) {
    int m = std::min(n - at, kHop - hopAt_); for (int c = 0; c < channels; ++c) { rec_.in = peakOf(in[c] + at, m, rec_.in); rec_.out = peakOf(out[c] + at, m, rec_.out); } for (int i = 0; i < m; ++i) if (std::fabs(gr[at + i]) > std::fabs(rec_.gr)) rec_.gr = gr[at + i];
    hopAt_ += m; at += m; if (hopAt_ == kHop) { gr_.store(rec_.gr, std::memory_order_relaxed); history.push(rec_); rec_ = {}; hopAt_ = 0; }
  }
}
} // namespace daw
