#pragma once
// tanh without the aliases a plain table makes: each output is the average of the curve between two input samples (first-order antiderivative method).
// Half a sample late at the rate it runs, so use it inside oversampling where that is next to nothing.
#include "dsp/common/fastmath.h"
#include <cmath>
namespace daw::dsp {
class CleanTanh {
public:
  void reset(float at = 0) { a_ = at; f_ = area(at); }
  void run(const float* arg, float* out, int n) { // up to 1024 samples; out may equal arg
    alignas(32) float a[1040], f[1040]; a[0] = a_; f[0] = f_; for (int i = 0; i < n; ++i) a[i + 1] = arg[i]; mapBuf(a + 1, f + 1, n, [](__m256 x) { return area(x); }, [](float x) { return area(x); });
    for (int i = 0; i < n; i += 8) { const __m256 x0 = _mm256_loadu_ps(a + i), x1 = _mm256_loadu_ps(a + i + 1), d = _mm256_sub_ps(x1, x0), tight = _mm256_cmp_ps(_mm256_andnot_ps(_mm256_set1_ps(-0.f), d), _mm256_set1_ps(.02f), _CMP_LT_OQ); // too close to divide: the middle of the two is as good
      const __m256 y = _mm256_blendv_ps(_mm256_div_ps(_mm256_sub_ps(_mm256_loadu_ps(f + i + 1), _mm256_loadu_ps(f + i)), _mm256_or_ps(d, _mm256_and_ps(tight, _mm256_set1_ps(1)))), fastTanh(_mm256_mul_ps(_mm256_set1_ps(.5f), _mm256_add_ps(x0, x1))), tight); alignas(32) float t[8]; _mm256_store_ps(t, y); for (int j = 0; j < 8 && i + j < n; ++j) out[i + j] = t[j]; }
    a_ = a[n]; f_ = f[n];
  }
private:
  static float area(float x) { const float q = __builtin_fabsf(x); return q + fastLog2(1 + fastExp2(-2.88539008f * q)) * .69314718f; } // ln(2 cosh x)
  static __m256 area(__m256 x) { const __m256 q = _mm256_andnot_ps(_mm256_set1_ps(-0.f), x); return _mm256_add_ps(q, _mm256_mul_ps(fastLog2(_mm256_add_ps(_mm256_set1_ps(1), fastExp2(_mm256_mul_ps(_mm256_set1_ps(-2.88539008f), q)))), _mm256_set1_ps(.69314718f))); }
  float a_ = 0, f_ = .69314718f;
};
} // namespace daw::dsp
