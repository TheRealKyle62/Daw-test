#pragma once
// Filters that stay stable however fast they are modulated: the trapezoidal state-variable form. One structure makes every shape.
//   SvfCoef c = designFilter(Shape::Bell, 1000 / rate, 0.71, 6);   Svf f; f.run(c, x, n);
// designFilter follows the analogue curve all the way up (no squashing near half the sample rate): at 44.1 kHz bells and shelves
// to 12 dB stay within 0.2 dB up to 20 kHz, pass and notch shapes within 0.65 dB (measured in tests/dsp_common.cpp). A cut is the exact inverse of the same boost. Costs about a microsecond.
// svfWarped is the cheap version for modulation every sample (the usual squashed top).
#include "dsp/common/fastmath.h"
#include <array>
#include <complex>
namespace daw::dsp {
struct SvfCoef { float a1 = 1, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0; bool operator==(const SvfCoef&) const = default; }; // default passes audio unchanged
enum class FilterShape : uint8_t { Bell, LowShelf, HighShelf, LowPass, HighPass, BandPass, Notch, LowPass1, HighPass1, AllPass }; // LowPass1 and HighPass1 are 6 dB per octave
SvfCoef designFilter(FilterShape s, double freqOverRate, double q, double gainDb = 0);
std::complex<double> svfResponse(const SvfCoef& c, double freqOverRate); // exact response of what designFilter returned
double analogGain(FilterShape s, double freq, double centre, double q, double gainDb); // magnitude of the ideal analogue filter
// Butterworth sections for a pass filter of any order 1..16: fills q[] and returns how many sections; q 0 means a first-order section.
int butterworth(int order, double* q);

inline SvfCoef svfWarped(float g, float k, float m0, float m1, float m2) { SvfCoef c; c.a1 = 1.f / (1.f + g * (g + k)); c.a2 = g * c.a1; c.a3 = g * c.a2; c.m0 = m0; c.m1 = m1; c.m2 = m2; return c; }
inline SvfCoef svfLow(float freqOverRate, float q) { return svfWarped(fastTanPi(freqOverRate), 1.f / q, 0, 0, 1); }
inline SvfCoef svfHigh(float freqOverRate, float q) { return svfWarped(fastTanPi(freqOverRate), 1.f / q, 1, -1.f / q, -1); }
inline SvfCoef svfBand(float freqOverRate, float q) { return svfWarped(fastTanPi(freqOverRate), 1.f / q, 0, 1.f / q, 0); }
inline SvfCoef mix(const SvfCoef& a, const SvfCoef& b, float t) { auto l = [&](float x, float y) { return x + (y - x) * t; }; return {l(a.a1, b.a1), l(a.a2, b.a2), l(a.a3, b.a3), l(a.m0, b.m0), l(a.m1, b.m1), l(a.m2, b.m2)}; }

struct Svf { // one channel
  float s1 = 0, s2 = 0;
  void reset() { s1 = s2 = 0; }
  float tick(const SvfCoef& c, float x) { float v3 = x - s2, v1 = c.a1 * s1 + c.a2 * v3, v2 = s2 + c.a2 * s1 + c.a3 * v3; s1 = 2.f * v1 - s1; s2 = 2.f * v2 - s2; return c.m0 * x + c.m1 * v1 + c.m2 * v2; }
  void run(const SvfCoef& c, float* x, int n) { float a = s1, b = s2; for (int i = 0; i < n; ++i) { float v0 = x[i], v3 = v0 - b, v1 = c.a1 * a + c.a2 * v3, v2 = b + c.a2 * a + c.a3 * v3; a = 2.f * v1 - a; b = 2.f * v2 - b; x[i] = c.m0 * v0 + c.m1 * v1 + c.m2 * v2; } s1 = a; s2 = b; }
};
// Eight channels (or eight different filters) side by side.
struct Svf8Coef { __m256 a1, a2, a3, m0, m1, m2; };
inline Svf8Coef spread(const SvfCoef& c) { return {_mm256_set1_ps(c.a1), _mm256_set1_ps(c.a2), _mm256_set1_ps(c.a3), _mm256_set1_ps(c.m0), _mm256_set1_ps(c.m1), _mm256_set1_ps(c.m2)}; }
struct Svf8 {
  __m256 s1 = _mm256_setzero_ps(), s2 = _mm256_setzero_ps();
  void reset() { s1 = s2 = _mm256_setzero_ps(); }
  __m256 tick(const Svf8Coef& c, __m256 x) {
    __m256 v3 = _mm256_sub_ps(x, s2), v1 = _mm256_fmadd_ps(c.a2, v3, _mm256_mul_ps(c.a1, s1)), v2 = _mm256_fmadd_ps(c.a3, v3, _mm256_fmadd_ps(c.a2, s1, s2));
    s1 = _mm256_sub_ps(_mm256_add_ps(v1, v1), s1); s2 = _mm256_sub_ps(_mm256_add_ps(v2, v2), s2); return _mm256_fmadd_ps(c.m2, v2, _mm256_fmadd_ps(c.m1, v1, _mm256_mul_ps(c.m0, x)));
  }
};
struct OnePole { // smooth 6 dB per octave low-pass; high-pass is input minus output
  float s = 0; static float coef(float freqOverRate) { float g = fastTanPi(freqOverRate < 0.49f ? freqOverRate : 0.49f); return g / (1.f + g); }
  float low(float c, float x) { float v = c * (x - s), y = v + s; s = y + v; return y; }
  float high(float c, float x) { return x - low(c, x); }
};
struct DcBlock { float x1 = 0, y1 = 0; static float coef(double rate, double hz = 5) { return float(std::exp(-6.283185307179586 * hz / rate)); } float tick(float r, float x) { float y = x - x1 + r * y1; x1 = x; y1 = y; return y; } };
} // namespace daw::dsp
