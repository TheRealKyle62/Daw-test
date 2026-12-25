// The phase splitter is an elliptic half-band filter turned by a quarter of the rate (Valenzuela and Constantinides, 1983).
#include "dsp/common/env.h"
namespace daw::dsp {
const QuadCoef& quadCoef() {
  static const QuadCoef q = [] {
    constexpr int n = 2 * QuadCoef::N, order = 2 * n + 1; const double pi = 3.14159265358979323846, edge = 1e-4; double k = std::tan((1 - 2 * edge) * pi / 4); k *= k; const double r = std::pow(1 - k * k, 0.25), e = 0.5 * (1 - r) / (1 + r), e4 = e * e * e * e, p = e * (1 + e4 * (2 + e4 * (15 + 150 * e4)));
    QuadCoef c; for (int i = 0; i < n; ++i) {
      double num = 0, den = 0.5; for (int j = 0; j < 12; ++j) { num += (j & 1 ? -1 : 1) * std::pow(p, j * (j + 1)) * std::sin((2 * j + 1) * (i + 1) * pi / order); if (j) den += (j & 1 ? -1 : 1) * std::pow(p, j * j) * std::cos(2 * j * (i + 1) * pi / order); }
      const double w = num * std::pow(p, 0.25) / den, w2 = w * w, x = std::sqrt((1 - w2 * k) * (1 - w2 / k)) / (1 + w2); c.a[i & 1][i / 2] = float((1 - x) / (1 + x));
    }
    return c;
  }();
  return q;
}
} // namespace daw::dsp
