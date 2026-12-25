// Stockham radix-4 (with one radix-2 pass when needed). No bit reversal: each pass writes in order into the other buffer.
#pragma GCC diagnostic ignored "-Wignored-attributes" // vector types as template arguments keep their alignment here
#include "dsp/common/fft.h"
#include <immintrin.h>
#include <map>
#include <mutex>
namespace daw::dsp {
struct FftTables { struct Pass { int n, s; Buf w; }; std::vector<Pass> p; }; // w: re1 im1 re2 im2 re3 im3, n/4 each
static std::shared_ptr<const FftTables> tablesFor(int n) {
  static std::mutex m; static std::map<int, std::weak_ptr<const FftTables>> all; std::lock_guard l(m); if (auto s = all[n].lock()) return s;
  auto t = std::make_shared<FftTables>();
  for (int len = n, s = 1; len >= 4; len /= 4, s *= 4) {
    FftTables::Pass p{len, s, Buf(size_t(len / 4 * 6 + 48))}; int q = len / 4;
    for (int k = 0; k < 3; ++k) for (int i = 0; i < q; ++i) { double a = -6.283185307179586476925 * double(i) * (k + 1) / len; p.w[size_t(2 * k * q + i)] = float(std::cos(a)); p.w[size_t((2 * k + 1) * q + i)] = float(std::sin(a)); }
    t->p.push_back(std::move(p));
  }
  all[n] = t; return t;
}
namespace {
struct V8 { using T = __m256; static T load(const float* p) { return _mm256_loadu_ps(p); } static void store(float* p, T v) { _mm256_storeu_ps(p, v); } static T set(float f) { return _mm256_set1_ps(f); } };
struct V4 { using T = __m128; static T load(const float* p) { return _mm_loadu_ps(p); } static void store(float* p, T v) { _mm_storeu_ps(p, v); } static T set(float f) { return _mm_set1_ps(f); } };
struct V1 { using T = float; static T load(const float* p) { return *p; } static void store(float* p, T v) { *p = v; } static T set(float f) { return f; } };
inline __m256 fms(__m256 a, __m256 b, __m256 c) { return _mm256_fmsub_ps(a, b, c); } inline __m256 fma(__m256 a, __m256 b, __m256 c) { return _mm256_fmadd_ps(a, b, c); }
inline __m128 fms(__m128 a, __m128 b, __m128 c) { return _mm_fmsub_ps(a, b, c); } inline __m128 fma(__m128 a, __m128 b, __m128 c) { return _mm_fmadd_ps(a, b, c); }
inline float fms(float a, float b, float c) { return __builtin_fmaf(a, b, -c); } inline float fma(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
template <class T> struct Four { T r[4], i[4]; };
template <class T> inline void butterfly(T ar, T ai, T br, T bi, T cr, T ci, T dr, T di, const T* w, Four<T>& o) {
  T pr = ar + cr, pi = ai + ci, mr = ar - cr, mi = ai - ci, qr = br + dr, qi = bi + di, nr = br - dr, ni = bi - di;
  o.r[0] = pr + qr; o.i[0] = pi + qi;
  T r1 = mr + ni, i1 = mi - nr, r2 = pr - qr, i2 = pi - qi, r3 = mr - ni, i3 = mi + nr;
  o.r[1] = fms(r1, w[0], i1 * w[1]); o.i[1] = fma(r1, w[1], i1 * w[0]); o.r[2] = fms(r2, w[2], i2 * w[3]); o.i[2] = fma(r2, w[3], i2 * w[2]); o.r[3] = fms(r3, w[4], i3 * w[5]); o.i[3] = fma(r3, w[5], i3 * w[4]);
}
template <class V> inline void column(int s, int q4, int p, const float* w, const float* xr, const float* xi, float* yr, float* yi, int from, int to, int step) { // one twiddle, many columns
  using T = typename V::T; T tw[6]; for (int k = 0; k < 6; ++k) tw[k] = V::set(w[k * q4 + p]); const float* a = xr + s * p; const float* b = xi + s * p; float* c = yr + 4 * s * p; float* d = yi + 4 * s * p; const int g = s * q4;
  for (int q = from; q + step <= to; q += step) { Four<T> o; butterfly<T>(V::load(a + q), V::load(b + q), V::load(a + q + g), V::load(b + q + g), V::load(a + q + 2 * g), V::load(b + q + 2 * g), V::load(a + q + 3 * g), V::load(b + q + 3 * g), tw, o); for (int k = 0; k < 4; ++k) { V::store(c + q + k * s, o.r[k]); V::store(d + q + k * s, o.i[k]); } }
}
inline void weave(const __m256 (&v)[4], float* o) { // four rows of eight to eight columns of four
  __m256 a = _mm256_unpacklo_ps(v[0], v[1]), b = _mm256_unpackhi_ps(v[0], v[1]), c = _mm256_unpacklo_ps(v[2], v[3]), d = _mm256_unpackhi_ps(v[2], v[3]);
  __m256 e = _mm256_shuffle_ps(a, c, 0x44), f = _mm256_shuffle_ps(a, c, 0xEE), g = _mm256_shuffle_ps(b, d, 0x44), h = _mm256_shuffle_ps(b, d, 0xEE);
  _mm256_storeu_ps(o, _mm256_permute2f128_ps(e, f, 0x20)); _mm256_storeu_ps(o + 8, _mm256_permute2f128_ps(g, h, 0x20)); _mm256_storeu_ps(o + 16, _mm256_permute2f128_ps(e, f, 0x31)); _mm256_storeu_ps(o + 24, _mm256_permute2f128_ps(g, h, 0x31));
}
void pass4(const FftTables::Pass& ps, const float* xr, const float* xi, float* yr, float* yi) {
  const int q4 = ps.n / 4, s = ps.s; const float* w = ps.w.data(); int p = 0;
  if (s == 1) {
    for (; p + 8 <= q4; p += 8) {
      __m256 tw[6]; for (int k = 0; k < 6; ++k) tw[k] = _mm256_loadu_ps(w + k * q4 + p); Four<__m256> o; auto R = [&](int k) { return _mm256_loadu_ps(xr + p + k * q4); }; auto I = [&](int k) { return _mm256_loadu_ps(xi + p + k * q4); };
      butterfly<__m256>(R(0), I(0), R(1), I(1), R(2), I(2), R(3), I(3), tw, o); weave(o.r, yr + 4 * p); weave(o.i, yi + 4 * p);
    }
    for (; p < q4; ++p) column<V1>(1, q4, p, w, xr, xi, yr, yi, 0, 1, 1);
  } else if (s == 4) {
    for (; p + 2 <= q4; p += 2) { // two twiddles side by side
      __m256 tw[6]; for (int k = 0; k < 6; ++k) tw[k] = _mm256_set_m128(_mm_set1_ps(w[k * q4 + p + 1]), _mm_set1_ps(w[k * q4 + p])); const int g = 4 * q4; Four<__m256> o; auto R = [&](int k) { return _mm256_loadu_ps(xr + 4 * p + k * g); }; auto I = [&](int k) { return _mm256_loadu_ps(xi + 4 * p + k * g); };
      butterfly<__m256>(R(0), I(0), R(1), I(1), R(2), I(2), R(3), I(3), tw, o); float* c = yr + 16 * p; float* d = yi + 16 * p;
      for (int k = 0; k < 4; ++k) { _mm_storeu_ps(c + 4 * k, _mm256_castps256_ps128(o.r[k])); _mm_storeu_ps(c + 16 + 4 * k, _mm256_extractf128_ps(o.r[k], 1)); _mm_storeu_ps(d + 4 * k, _mm256_castps256_ps128(o.i[k])); _mm_storeu_ps(d + 16 + 4 * k, _mm256_extractf128_ps(o.i[k], 1)); }
    }
    for (; p < q4; ++p) column<V4>(4, q4, p, w, xr, xi, yr, yi, 0, 4, 4);
  } else for (; p < q4; ++p) column<V8>(s, q4, p, w, xr, xi, yr, yi, 0, s, 8); // s is 16 or more
}
void pass2(int s, const float* xr, const float* xi, float* yr, float* yi) {
  int q = 0; for (; q + 8 <= s; q += 8) for (auto [x, y] : {std::pair(xr, yr), std::pair(xi, yi)}) { __m256 a = _mm256_loadu_ps(x + q), b = _mm256_loadu_ps(x + q + s); _mm256_storeu_ps(y + q, a + b); _mm256_storeu_ps(y + q + s, a - b); }
  for (; q < s; ++q) for (auto [x, y] : {std::pair(xr, yr), std::pair(xi, yi)}) { float a = x[q], b = x[q + s]; y[q] = a + b; y[q + s] = a - b; }
}
}
static int passes(int n) { int k = 0; while ((1 << k) < n) ++k; return k / 2 + (k & 1); }
Fft::Fft(int n) : n_(n), t_(tablesFor(n)) { for (auto& b : w_) b.resize(size_t(n)); }
void Fft::run(int at) { // each pass flips between the two pairs; the caller picks the start so the last one lands in pair 0
  int s = 1; for (auto& p : t_->p) { pass4(p, w_[at].data(), w_[at + 1].data(), w_[at ^ 2].data(), w_[(at ^ 2) + 1].data()); at ^= 2; s *= 4; }
  if (s < n_) pass2(n_ / 2, w_[at].data(), w_[at + 1].data(), w_[at ^ 2].data(), w_[(at ^ 2) + 1].data());
}
void Fft::forward(const float* re, const float* im, float* oR, float* oI) {
  const size_t b = size_t(n_) * sizeof(float); int at = passes(n_) & 1 ? 2 : 0; std::memcpy(w_[at].data(), re, b); std::memcpy(w_[at + 1].data(), im, b); run(at); std::memcpy(oR, w_[0].data(), b); std::memcpy(oI, w_[1].data(), b);
}
RealFft::RealFft(int n) : n_(n), m_(n / 2), f_(n / 2), wr_(size_t(n / 2 + 1)), wi_(size_t(n / 2 + 1)) { for (int k = 0; k <= m_; ++k) { double a = -6.283185307179586476925 * k / n; wr_[size_t(k)] = float(std::cos(a)); wi_[size_t(k)] = float(std::sin(a)); } }
static inline __m256 flip(__m256 v) { return _mm256_permutevar8x32_ps(v, _mm256_setr_epi32(7, 6, 5, 4, 3, 2, 1, 0)); }
void RealFft::forward(const float* x, float* re, float* im) {
  int at = passes(m_) & 1 ? 2 : 0; float *a = f_.w_[at].data(), *b = f_.w_[at + 1].data(); int i = 0;
  for (; i + 8 <= m_; i += 8) { __m256 u = _mm256_loadu_ps(x + 2 * i), v = _mm256_loadu_ps(x + 2 * i + 8), l = _mm256_permute2f128_ps(u, v, 0x20), h = _mm256_permute2f128_ps(u, v, 0x31); _mm256_storeu_ps(a + i, _mm256_shuffle_ps(l, h, 0x88)); _mm256_storeu_ps(b + i, _mm256_shuffle_ps(l, h, 0xDD)); }
  for (; i < m_; ++i) { a[i] = x[2 * i]; b[i] = x[2 * i + 1]; }
  f_.run(at); const float *zr = f_.w_[0].data(), *zi = f_.w_[1].data(), *wr = wr_.data(), *wi = wi_.data(); const __m256 half = _mm256_set1_ps(0.5f);
  re[0] = zr[0] + zi[0]; im[0] = 0; re[m_] = zr[0] - zi[0]; im[m_] = 0; int k = 1;
  auto one = [&](int q) { int r = m_ - q; float er = 0.5f * (zr[q] + zr[r]), ei = 0.5f * (zi[q] - zi[r]), dr = 0.5f * (zi[q] + zi[r]), di = -0.5f * (zr[q] - zr[r]); re[q] = er + (dr * wr[q] - di * wi[q]); im[q] = ei + (dr * wi[q] + di * wr[q]); };
  for (; k + 8 <= m_; k += 8) {
    __m256 ar = _mm256_loadu_ps(zr + k), ai = _mm256_loadu_ps(zi + k), br = flip(_mm256_loadu_ps(zr + m_ - k - 7)), bi = flip(_mm256_loadu_ps(zi + m_ - k - 7)), cr = _mm256_loadu_ps(wr + k), ci = _mm256_loadu_ps(wi + k);
    __m256 er = half * (ar + br), ei = half * (ai - bi), dr = half * (ai + bi), di = half * (br - ar);
    _mm256_storeu_ps(re + k, er + _mm256_fmsub_ps(dr, cr, di * ci)); _mm256_storeu_ps(im + k, ei + _mm256_fmadd_ps(dr, ci, di * cr));
  }
  for (; k < m_; ++k) one(k);
}
void RealFft::inverse(const float* re, const float* im, float* x) { // the same split backwards, then an inverse complex transform with the parts swapped
  int at = passes(m_) & 1 ? 2 : 0; float *a = f_.w_[at + 1].data(), *b = f_.w_[at].data(); const float *wr = wr_.data(), *wi = wi_.data(); const float g = 1.f / float(n_); const __m256 vg = _mm256_set1_ps(g);
  a[0] = (re[0] + re[m_]) * g; b[0] = (re[0] - re[m_]) * g; int k = 1;
  for (; k + 8 <= m_; k += 8) {
    __m256 ar = _mm256_loadu_ps(re + k), ai = _mm256_loadu_ps(im + k), br = flip(_mm256_loadu_ps(re + m_ - k - 7)), bi = flip(_mm256_loadu_ps(im + m_ - k - 7)), cr = _mm256_loadu_ps(wr + k), ci = _mm256_loadu_ps(wi + k);
    __m256 er = ar + br, ei = ai - bi, dr = ar - br, di = ai + bi; // times conj(w), then times j
    __m256 pr = _mm256_fmadd_ps(dr, cr, di * ci), pi = _mm256_fmsub_ps(di, cr, dr * ci); _mm256_storeu_ps(a + k, vg * (er - pi)); _mm256_storeu_ps(b + k, vg * (ei + pr));
  }
  for (; k < m_; ++k) { int r = m_ - k; float br = re[r], bi = im[r], er = re[k] + br, ei = im[k] - bi, dr = re[k] - br, di = im[k] + bi, pr = dr * wr[k] + di * wi[k], pi = di * wr[k] - dr * wi[k]; a[k] = g * (er - pi); b[k] = g * (ei + pr); }
  f_.run(at); const float *zr = f_.w_[1].data(), *zi = f_.w_[0].data(); int i = 0;
  for (; i + 8 <= m_; i += 8) { __m256 u = _mm256_loadu_ps(zr + i), v = _mm256_loadu_ps(zi + i), l = _mm256_unpacklo_ps(u, v), h = _mm256_unpackhi_ps(u, v); _mm256_storeu_ps(x + 2 * i, _mm256_permute2f128_ps(l, h, 0x20)); _mm256_storeu_ps(x + 2 * i + 8, _mm256_permute2f128_ps(l, h, 0x31)); }
  for (; i < m_; ++i) { x[2 * i] = zr[i]; x[2 * i + 1] = zi[i]; }
}
} // namespace daw::dsp
