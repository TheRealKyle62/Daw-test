#pragma once
// Quick maths for audio loops. Each function comes one at a time and eight at a time (AVX2), and both run the same
// operations in the same order, so a loop may finish its last few samples one by one without changing a bit.
// Errors are the worst found over the whole range, rounding included (tests/dsp_common.cpp measures them).
#include <cstdint>
#include <cstring>
#include <immintrin.h>
namespace daw::dsp {
constexpr float kPi = 3.14159265358979f, kTwoPi = 6.28318530717959f;
constexpr float kDbPerOct = 6.02059991327962f, kOctPerDb = 0.166096404744368f;
inline float fma1(float a, float b, float c) { return __builtin_fmaf(a, b, c); }

// log2 for x >= 0. Absolute error under 2e-7 near 1 and one unit in the last place elsewhere. 0 gives -127, never infinity or NaN.
inline float fastLog2(float x) {
  int32_t i; std::memcpy(&i, &x, 4);
  int32_t e = (i - 0x3f3504f3) >> 23; i -= int32_t(uint32_t(e) << 23); // mantissa in 0.707..1.414
  float m; std::memcpy(&m, &i, 4); m -= 1.f;
  float p = -1.457429602e-01f;
  p = fma1(p, m, 2.368897859e-01f); p = fma1(p, m, -2.500693045e-01f); p = fma1(p, m, 2.867075459e-01f); p = fma1(p, m, -3.600872001e-01f);
  p = fma1(p, m, 4.809394412e-01f); p = fma1(p, m, -7.213571493e-01f); p = fma1(p, m, 1.442694772e+00f);
  return fma1(p, m, float(e));
}
inline __m256 fastLog2(__m256 x) {
  __m256i i = _mm256_castps_si256(x), e = _mm256_srai_epi32(_mm256_sub_epi32(i, _mm256_set1_epi32(0x3f3504f3)), 23);
  __m256 m = _mm256_sub_ps(_mm256_castsi256_ps(_mm256_sub_epi32(i, _mm256_slli_epi32(e, 23))), _mm256_set1_ps(1.f)), p = _mm256_set1_ps(-1.457429602e-01f);
  auto step = [&](float c) { p = _mm256_fmadd_ps(p, m, _mm256_set1_ps(c)); };
  step(2.368897859e-01f); step(-2.500693045e-01f); step(2.867075459e-01f); step(-3.600872001e-01f); step(4.809394412e-01f); step(-7.213571493e-01f); step(1.442694772e+00f);
  return _mm256_fmadd_ps(p, m, _mm256_cvtepi32_ps(e));
}
// 2^x. Relative error under 2.5e-7 (0.000002 dB). x is held to -126..126, NaN counts as -126.
inline float fastExp2(float x) {
  x = x > -126.f ? x : -126.f; x = x < 126.f ? x : 126.f;
  float t = x + 12582912.f; int32_t k; std::memcpy(&k, &t, 4); float f = x - (t - 12582912.f), p = 1.326472389e-03f;
  p = fma1(p, f, 9.671512870e-03f); p = fma1(p, f, 5.550733754e-02f); p = fma1(p, f, 2.402224208e-01f); p = fma1(p, f, 6.931469776e-01f); p = fma1(p, f, 1.f);
  int32_t b; std::memcpy(&b, &p, 4); b += int32_t(uint32_t(k - 0x4B400000) << 23); std::memcpy(&p, &b, 4); return p;
}
inline __m256 fastExp2(__m256 x) {
  x = _mm256_min_ps(_mm256_max_ps(x, _mm256_set1_ps(-126.f)), _mm256_set1_ps(126.f)); const __m256 big = _mm256_set1_ps(12582912.f);
  __m256 t = _mm256_add_ps(x, big), f = _mm256_sub_ps(x, _mm256_sub_ps(t, big)), p = _mm256_set1_ps(1.326472389e-03f);
  auto step = [&](float c) { p = _mm256_fmadd_ps(p, f, _mm256_set1_ps(c)); };
  step(9.671512870e-03f); step(5.550733754e-02f); step(2.402224208e-01f); step(6.931469776e-01f); step(1.f);
  return _mm256_castsi256_ps(_mm256_add_epi32(_mm256_castps_si256(p), _mm256_slli_epi32(_mm256_sub_epi32(_mm256_castps_si256(t), _mm256_set1_epi32(0x4B400000)), 23)));
}
// Decibels. Silence reads about -764 dB, so nothing downstream ever meets an infinity.
inline float fastGainToDb(float g) { return fastLog2(g) * kDbPerOct; }
inline __m256 fastGainToDb(__m256 g) { return _mm256_mul_ps(fastLog2(g), _mm256_set1_ps(kDbPerOct)); }
inline float fastDbToGain(float db) { return fastExp2(db * kOctPerDb); }
inline __m256 fastDbToGain(__m256 db) { return fastExp2(_mm256_mul_ps(db, _mm256_set1_ps(kOctPerDb))); }

// Sine and cosine of an angle in turns (1 is a full circle), any size of turn. Absolute error under 2e-7 for |x| < 1.
inline float sinQuarter(float a) { // a in 0..0.25
  float q = a * a, p = 3.971113123e+01f; p = fma1(p, q, -7.657502282e+01f); p = fma1(p, q, 8.160223272e+01f); p = fma1(p, q, -4.134167751e+01f); p = fma1(p, q, 6.283185274e+00f); return p * a;
}
inline __m256 sinQuarter(__m256 a) {
  __m256 q = _mm256_mul_ps(a, a), p = _mm256_set1_ps(3.971113123e+01f); auto step = [&](float c) { p = _mm256_fmadd_ps(p, q, _mm256_set1_ps(c)); };
  step(-7.657502282e+01f); step(8.160223272e+01f); step(-4.134167751e+01f); step(6.283185274e+00f); return _mm256_mul_ps(p, a);
}
inline float fastSin(float x) {
  float r = x - __builtin_rintf(x), a = 0.25f - __builtin_fabsf(__builtin_fabsf(r) - 0.25f); return __builtin_copysignf(sinQuarter(a), r);
}
inline __m256 fastSin(__m256 x) {
  const __m256 sg = _mm256_set1_ps(-0.f), qr = _mm256_set1_ps(0.25f); __m256 r = _mm256_sub_ps(x, _mm256_round_ps(x, _MM_FROUND_CUR_DIRECTION));
  __m256 a = _mm256_sub_ps(qr, _mm256_andnot_ps(sg, _mm256_sub_ps(_mm256_andnot_ps(sg, r), qr))); return _mm256_or_ps(sinQuarter(a), _mm256_and_ps(r, sg));
}
inline float fastCos(float x) { return fastSin(x + 0.25f); }
inline __m256 fastCos(__m256 x) { return fastSin(_mm256_add_ps(x, _mm256_set1_ps(0.25f))); }
// tan(pi x) for 0 <= x <= 0.499, the warp every filter needs (x = frequency / rate). Relative error under 6e-7.
inline float fastTanPi(float x) { x *= 0.5f; return sinQuarter(x) / sinQuarter(0.25f - x); }
inline __m256 fastTanPi(__m256 x) { x = _mm256_mul_ps(x, _mm256_set1_ps(0.5f)); return _mm256_div_ps(sinQuarter(x), sinQuarter(_mm256_sub_ps(_mm256_set1_ps(0.25f), x))); }
// Soft clip shaped like tanh: exact slope 1 at zero, reaches 1 at |x| = 4.97 and stays there. Within 1e-4 of tanh.
inline float fastTanh(float x) {
  x = x > -4.97178686f ? x : -4.97178686f; x = x < 4.97178686f ? x : 4.97178686f; float q = x * x;
  float n = x * fma1(fma1(q + 378.f, q, 17325.f), q, 135135.f), d = fma1(fma1(fma1(28.f, q, 3150.f), q, 62370.f), q, 135135.f); return n / d;
}
inline __m256 fastTanh(__m256 x) {
  x = _mm256_min_ps(_mm256_max_ps(x, _mm256_set1_ps(-4.97178686f)), _mm256_set1_ps(4.97178686f)); __m256 q = _mm256_mul_ps(x, x); const __m256 k = _mm256_set1_ps(135135.f);
  __m256 n = _mm256_mul_ps(x, _mm256_fmadd_ps(_mm256_fmadd_ps(_mm256_add_ps(q, _mm256_set1_ps(378.f)), q, _mm256_set1_ps(17325.f)), q, k));
  __m256 d = _mm256_fmadd_ps(_mm256_fmadd_ps(_mm256_fmadd_ps(_mm256_set1_ps(28.f), q, _mm256_set1_ps(3150.f)), q, _mm256_set1_ps(62370.f)), q, k); return _mm256_div_ps(n, d);
}

// Whole-buffer helpers. Any length, any alignment; dst may equal src.
template <class V, class S> inline void mapBuf(const float* s, float* d, int n, V v, S f) { int i = 0; for (; i + 8 <= n; i += 8) _mm256_storeu_ps(d + i, v(_mm256_loadu_ps(s + i))); for (; i < n; ++i) d[i] = f(s[i]); }
inline void gainToDb(const float* g, float* db, int n) { mapBuf(g, db, n, [](__m256 x) { return fastGainToDb(x); }, [](float x) { return fastGainToDb(x); }); } // g >= 0
inline void dbToGain(const float* db, float* g, int n) { mapBuf(db, g, n, [](__m256 x) { return fastDbToGain(x); }, [](float x) { return fastDbToGain(x); }); }
inline float peakOf(const float* x, int n, float start = 0) {
  const __m256 sg = _mm256_set1_ps(-0.f); __m256 m = _mm256_set1_ps(start); int i = 0; for (; i + 8 <= n; i += 8) m = _mm256_max_ps(_mm256_andnot_ps(sg, _mm256_loadu_ps(x + i)), m);
  alignas(32) float t[8]; _mm256_store_ps(t, m); float p = start; for (float v : t) p = v > p ? v : p; for (; i < n; ++i) { float a = __builtin_fabsf(x[i]); p = a > p ? a : p; } return p; // NaN samples are skipped
}
// Small fast random numbers: xorshift, one state per voice. Uniform in -1..1.
struct Rng { uint32_t s = 0x9E3779B9u; uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; } float bipolar() { return float(int32_t(next())) * 4.656612873e-10f; } };
} // namespace daw::dsp
