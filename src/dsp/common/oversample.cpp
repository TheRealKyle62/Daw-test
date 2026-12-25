#include "dsp/common/oversample.h"
#include <immintrin.h>
namespace daw::dsp {
static const __m256 kSign = _mm256_set1_ps(-0.f);
// out[i] = sum over j of c[j] * (b[2K-1+i-j] + b[i+j]): a symmetric filter over a line that starts 2K-1 samples back.
// The last few samples run one by one with the same operations, so the block size cannot change a bit.
static void symFir(const float* b, const float* c, int K, float* out, int n) {
  const float* hi = b + 2 * K - 1; int i = 0;
  for (; i + 48 <= n; i += 48) { __m256 s[6]; for (auto& v : s) v = _mm256_setzero_ps(); for (int j = 0; j < K; ++j) { const __m256 g = _mm256_broadcast_ss(c + j); for (int z = 0; z < 6; ++z) s[z] = _mm256_fmadd_ps(g, _mm256_add_ps(_mm256_loadu_ps(hi + i + 8 * z - j), _mm256_loadu_ps(b + i + 8 * z + j)), s[z]); } for (int z = 0; z < 6; ++z) _mm256_storeu_ps(out + i + 8 * z, s[z]); }
  for (; i + 16 <= n; i += 16) { __m256 s = _mm256_setzero_ps(), t = s; for (int j = 0; j < K; ++j) { __m256 g = _mm256_broadcast_ss(c + j); s = _mm256_fmadd_ps(g, _mm256_add_ps(_mm256_loadu_ps(hi + i - j), _mm256_loadu_ps(b + i + j)), s); t = _mm256_fmadd_ps(g, _mm256_add_ps(_mm256_loadu_ps(hi + i + 8 - j), _mm256_loadu_ps(b + i + 8 + j)), t); } _mm256_storeu_ps(out + i, s); _mm256_storeu_ps(out + i + 8, t); }
  for (; i + 8 <= n; i += 8) { __m256 s = _mm256_setzero_ps(); for (int j = 0; j < K; ++j) s = _mm256_fmadd_ps(_mm256_broadcast_ss(c + j), _mm256_add_ps(_mm256_loadu_ps(hi + i - j), _mm256_loadu_ps(b + i + j)), s); _mm256_storeu_ps(out + i, s); }
  for (; i < n; ++i) { float s = 0; for (int j = 0; j < K; ++j) s = __builtin_fmaf(c[j], hi[i - j] + b[i + j], s); out[i] = s; }
}
void HalfBand::prepare(int channels, int pairs, int mostIn, double stopDb) {
  k_ = pairs; c_.resize(size_t(pairs)); const double beta = kaiserBeta(stopDb), half = 2 * pairs; double sum = 0; std::vector<double> c(size_t(pairs), 0.); // tap j sits 2(K-j)-1 high-rate samples from the centre
  for (int j = 0; j < pairs; ++j) { double d = 2 * (pairs - j) - 1; c[size_t(j)] = sinc(d / 2) * kaiserAt(d / half, beta); sum += 2 * c[size_t(j)]; } for (int j = 0; j < pairs; ++j) c_[size_t(j)] = float(c[size_t(j)] / sum);
  up_.resize(channels, size_t(2 * pairs + mostIn)); ev_.resize(channels, size_t(2 * pairs + mostIn)); od_.resize(channels, size_t(pairs + mostIn));
}
void HalfBand::up(const float* const* x, float* const* y, int channels, int n) {
  const int H = 2 * k_ - 1; alignas(32) float t[4 * kOsBlock];
  for (int c = 0; c < channels; ++c) {
    float* b = up_[c]; std::memcpy(b + H, x[c], sizeof(float) * size_t(n)); symFir(b, c_.data(), k_, t, n); const float* mid = b + k_; float* o = y[c]; int i = 0;
    for (; i + 8 <= n; i += 8) { __m256 a = _mm256_loadu_ps(t + i), d = _mm256_loadu_ps(mid + i), l = _mm256_unpacklo_ps(a, d), h = _mm256_unpackhi_ps(a, d); _mm256_storeu_ps(o + 2 * i, _mm256_permute2f128_ps(l, h, 0x20)); _mm256_storeu_ps(o + 2 * i + 8, _mm256_permute2f128_ps(l, h, 0x31)); }
    for (; i < n; ++i) { o[2 * i] = t[i]; o[2 * i + 1] = mid[i]; } std::memmove(b, b + n, sizeof(float) * size_t(H));
  }
}
void HalfBand::down(const float* const* y, float* const* x, int channels, int n) {
  const int H = 2 * k_ - 1; alignas(32) float t[4 * kOsBlock];
  for (int c = 0; c < channels; ++c) {
    float *e = ev_[c], *o = od_[c]; const float* s = y[c]; int i = 0;
    for (; i + 8 <= n; i += 8) { __m256 u = _mm256_loadu_ps(s + 2 * i), v = _mm256_loadu_ps(s + 2 * i + 8), l = _mm256_permute2f128_ps(u, v, 0x20), h = _mm256_permute2f128_ps(u, v, 0x31); _mm256_storeu_ps(e + H + i, _mm256_shuffle_ps(l, h, 0x88)); _mm256_storeu_ps(o + k_ + i, _mm256_shuffle_ps(l, h, 0xDD)); }
    for (; i < n; ++i) { e[H + i] = s[2 * i]; o[k_ + i] = s[2 * i + 1]; }
    symFir(e, c_.data(), k_, t, n); float* d = x[c]; for (i = 0; i < n; ++i) d[i] = 0.5f * (t[i] + o[i]); std::memmove(e, e + n, sizeof(float) * size_t(H)); std::memmove(o, o + n, sizeof(float) * size_t(k_));
  }
}
void Oversampler::prepare(int channels, int most) {
  most_ = most; b_[0].resize(channels, size_t(kOsBlock)); for (int k = 0, f = 2; f <= most; ++k, f *= 2) { static const int pairs[3] = {32, 7, 5}; h_[k].prepare(channels, pairs[k], kOsBlock * f / 2); b_[k + 1].resize(channels, size_t(kOsBlock * f)); } pad_.resize(channels, 1); setFactor(std::min(f_, most));
}
int Oversampler::latencyFor(int f) { return f <= 1 ? 0 : f == 2 ? 63 : f == 4 ? 70 : 72; } // 2x: 63. 4x adds 13 + 1 samples at 2x. 8x adds 9 + 1 at 4x, so 13 + 5 at 2x
void Oversampler::setFactor(int f) { f_ = f >= 8 && most_ >= 8 ? 8 : f >= 4 && most_ >= 4 ? 4 : f >= 2 && most_ >= 2 ? 2 : 1; reset(); }
void Oversampler::reset() { for (int k = 0, f = 2; f <= most_; ++k, f *= 2) h_[k].reset(); pad_.clear(); }
float* const* Oversampler::up(const float* const* x, int channels, int n) {
  if (f_ == 1) { for (int c = 0; c < channels; ++c) std::memcpy(b_[0][c], x[c], sizeof(float) * size_t(n)); return top_ = b_[0].ptrs(); }
  h_[0].up(x, b_[1].ptrs(), channels, n); if (f_ >= 4) h_[1].up(b_[1].ptrs(), b_[2].ptrs(), channels, 2 * n); if (f_ >= 8) h_[2].up(b_[2].ptrs(), b_[3].ptrs(), channels, 4 * n); return top_ = b_[f_ == 2 ? 1 : f_ == 4 ? 2 : 3].ptrs();
}
void Oversampler::down(float* const* x, int channels, int n) {
  if (f_ == 1) { for (int c = 0; c < channels; ++c) std::memcpy(x[c], b_[0][c], sizeof(float) * size_t(n)); return; }
  auto late = [&](Planes& p, int m) { for (int c = 0; c < channels; ++c) { float* d = p[c]; float last = d[m - 1]; std::memmove(d + 1, d, sizeof(float) * size_t(m - 1)); d[0] = pad_[c][0]; pad_[c][0] = last; } }; // one extra sample, to make the total whole
  if (f_ == 8) { h_[2].down(b_[3].ptrs(), b_[2].ptrs(), channels, 4 * n); late(b_[2], 4 * n); }
  if (f_ >= 4) { h_[1].down(b_[2].ptrs(), b_[1].ptrs(), channels, 2 * n); if (f_ == 4) late(b_[1], 2 * n); }
  h_[0].down(b_[1].ptrs(), x, channels, n);
}

namespace { struct PeakTaps { // phases p and 8-p mirror each other, so both come from one sum and one difference
  static constexpr int T = TruePeak::kTaps; float s[4][T / 2], d[4][T / 2], mid[T / 2]; // mid: the same filter on the samples themselves, from the centre outwards
  explicit PeakTaps(double cut) { const double beta = kaiserBeta(62); for (int p = 1; p <= 4; ++p) { double h[T], sum = 0; for (int k = 0; k < T; ++k) { double x = k - T / 2 + p / 8.; h[k] = sinc(cut * x) * kaiserAt((k - (T - 1) / 2. + (p / 8. - .5)) / (T / 2.), beta); sum += h[k]; } for (int k = 0; k < T / 2; ++k) { s[p - 1][k] = float((h[k] + h[T - 1 - k]) / sum / 2); d[p - 1][k] = float((h[k] - h[T - 1 - k]) / sum / 2); } } double sum = 0; for (int k = 0; k < T / 2; ++k) { double v = sinc(cut * k) * kaiserAt(k / (T / 2.), beta); mid[k] = float(v); sum += k ? 2 * v : v; } for (float& v : mid) v = float(v / sum); }
}; }
void TruePeak::run(const float* const* x, int channels, int n, float* const* out, float* const* edge) {
  static const PeakTaps plain(1), under(0.94); const PeakTaps& tp = edge ? under : plain; constexpr int T = kTaps; alignas(32) float y[9][kOsBlock + 8], before[kOsBlock + 8];
  if (n < 1 || n > kOsBlock) return;
  // A local peak is lifted to the top of the parabola through its neighbours.
  auto lift = [](__m256 a, __m256 m, __m256 z) {
    __m256 am = _mm256_andnot_ps(kSign, m), top = _mm256_and_ps(_mm256_cmp_ps(am, _mm256_andnot_ps(kSign, a), _CMP_GE_OQ), _mm256_cmp_ps(am, _mm256_andnot_ps(kSign, z), _CMP_GE_OQ)), e = _mm256_sub_ps(a, z), q = _mm256_andnot_ps(kSign, _mm256_sub_ps(_mm256_add_ps(m, m), _mm256_add_ps(a, z)));
    __m256 r = _mm256_div_ps(_mm256_mul_ps(e, e), _mm256_max_ps(_mm256_mul_ps(q, _mm256_set1_ps(8.f)), _mm256_set1_ps(1e-20f))); return _mm256_add_ps(am, _mm256_and_ps(_mm256_min_ps(r, _mm256_mul_ps(am, _mm256_set1_ps(0.05f))), top));
  };
  for (int c = 0; c < channels; ++c) {
    float* b = h_[c]; std::memcpy(b + T, x[c], sizeof(float) * size_t(n)); const float *nw = b + T, *od = b + 1; // nw[i] is input i, od[i] the one T - 1 earlier
    std::memcpy(y[0], nw - T / 2, sizeof(float) * size_t(n)); std::memcpy(y[8], nw - T / 2 + 1, sizeof(float) * size_t(n));
    if (edge) { // the points on the samples come from the filter too; what it leaves out is the edge. One further sample ends the last stretch
      const float* mdl = nw - T / 2; float* v = y[0]; int j = 0; for (; j + 32 <= n; j += 32) { __m256 q[4]; for (int z = 0; z < 4; ++z) q[z] = _mm256_mul_ps(_mm256_set1_ps(tp.mid[0]), _mm256_loadu_ps(mdl + j + 8 * z)); for (int k = 1; k < T / 2; ++k) { const __m256 g = _mm256_broadcast_ss(tp.mid + k); for (int z = 0; z < 4; ++z) q[z] = _mm256_fmadd_ps(g, _mm256_add_ps(_mm256_loadu_ps(mdl + j + 8 * z - k), _mm256_loadu_ps(mdl + j + 8 * z + k)), q[z]); } for (int z = 0; z < 4; ++z) _mm256_storeu_ps(v + j + 8 * z, q[z]); }
      for (; j < n; ++j) { float q = tp.mid[0] * mdl[j]; for (int k = 1; k < T / 2; ++k) q = __builtin_fmaf(tp.mid[k], mdl[j - k] + mdl[j + k], q); v[j] = q; } for (int i = 0; i < n; ++i) edge[c][i] = mdl[i] - v[i]; std::memcpy(y[8], y[0], sizeof(float) * size_t(n)); // the next stretch starts with that point
    }
    const float *s1 = tp.s[0], *s2 = tp.s[1], *s3 = tp.s[2], *s4 = tp.s[3], *d1 = tp.d[0], *d2 = tp.d[1], *d3 = tp.d[2]; int i = 0;
    for (; i + 8 <= n; i += 8) { // seven sums side by side keep the processor busy while each waits for its last step
      __m256 a = _mm256_setzero_ps(), e = a, f = a, g = a, p = a, q = a, r = a; for (int k = 0; k < T / 2; ++k) { const __m256 u = _mm256_loadu_ps(nw + i - k), v = _mm256_loadu_ps(od + i + k), m = _mm256_add_ps(u, v), w = _mm256_sub_ps(u, v); auto c1 = [&](const float* t) { return _mm256_broadcast_ss(t + k); }; a = _mm256_fmadd_ps(c1(s1), m, a); e = _mm256_fmadd_ps(c1(s2), m, e); f = _mm256_fmadd_ps(c1(s3), m, f); g = _mm256_fmadd_ps(c1(s4), m, g); p = _mm256_fmadd_ps(c1(d1), w, p); q = _mm256_fmadd_ps(c1(d2), w, q); r = _mm256_fmadd_ps(c1(d3), w, r); }
      _mm256_storeu_ps(y[1] + i, _mm256_add_ps(a, p)); _mm256_storeu_ps(y[7] + i, _mm256_sub_ps(a, p)); _mm256_storeu_ps(y[2] + i, _mm256_add_ps(e, q)); _mm256_storeu_ps(y[6] + i, _mm256_sub_ps(e, q)); _mm256_storeu_ps(y[3] + i, _mm256_add_ps(f, r)); _mm256_storeu_ps(y[5] + i, _mm256_sub_ps(f, r)); _mm256_storeu_ps(y[4] + i, g);
    }
    for (; i < n; ++i) for (int p = 1; p <= 4; ++p) { float s = 0, d = 0; for (int k = 0; k < T / 2; ++k) { float u = nw[i - k], v = od[i + k]; s = __builtin_fmaf(tp.s[p - 1][k], u + v, s); d = __builtin_fmaf(tp.d[p - 1][k], u - v, d); } if (p < 4) { y[p][i] = s + d; y[8 - p][i] = s - d; } else y[p][i] = s; }
    before[0] = b[0]; std::memcpy(before + 1, y[7], sizeof(float) * size_t(n - 1)); // the point just before each sample, so a peak around the sample itself is refined too
    for (int i = 0; i < n; i += 8) { // rows have spare room; what lies beyond n is worked out and thrown away
      __m256 v[9]; for (int p = 0; p < 9; ++p) v[p] = _mm256_load_ps(y[p] + i); __m256 m = _mm256_max_ps(lift(_mm256_load_ps(before + i), v[0], v[1]), _mm256_andnot_ps(kSign, v[8])); for (int p = 1; p < 8; ++p) m = _mm256_max_ps(lift(v[p - 1], v[p], v[p + 1]), m);
      alignas(32) float t[8]; _mm256_store_ps(t, m); for (int j = 0; j < 8 && i + j < n; ++j) out[c][i + j] = t[j];
    }
    const float last = y[7][n - 1]; std::memmove(b + 1, b + 1 + n, sizeof(float) * size_t(T - 1)); b[0] = last; // b[0] is free, so it carries that point to the next block
  }
}
} // namespace daw::dsp
