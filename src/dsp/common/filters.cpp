// Matching an analogue curve with one digital section.
// Along the frequency axis put T = tan^2(w/2). Any second-order digital section has |H|^2 = m^2 ((T-Z)^2 + L Z T) / ((T-P)^2 + K P T), where P, K are the
// squared cutoff and damping of its poles and Z, L those of its zeros: exactly the shape an analogue section has in w^2. Starting from the poles and zeros
// carried over by exp(sT), a few damped least-squares steps on the error in decibels pull P, K, Z, L to the best fit. A fixed number of steps from a smooth
// start means the result moves smoothly with the controls.
#include "dsp/common/filters.h"
#include <algorithm>
#include <cmath>
namespace daw::dsp {
namespace {
constexpr double PI = 3.14159265358979323846;
struct Proto { double wp, kp, wz, kz, dc; }; // dc^2 (wp/wz)^4 F(wz,kz)/F(wp,kp), F = (w0^2-w^2)^2 + (k w0 w)^2
inline double quad(double w, double w0, double k) { double a = w0 * w0 - w * w, b = k * w0 * w; return a * a + b * b; }
Proto proto(FilterShape s, double w0, double q, double A) { // A = 10^(dB/40)
  double r = std::sqrt(A);
  switch (s) {
  case FilterShape::LowShelf: return {w0 / r, 1 / q, w0 * r, 1 / q, A * A};
  case FilterShape::HighShelf: return {w0 * r, 1 / q, w0 / r, 1 / q, 1};
  default: return {w0, 1 / (A * q), w0, A / q, 1};
  }
}
void carry(double w, double k, double& P, double& K) { // poles through exp(sT), as squared cutoff and damping
  double q = k / 2, a1, e = std::exp(-q * w); if (q <= 1) a1 = -2 * e * std::cos(std::min(std::sqrt(1 - q * q) * w, 3.0)); else { double r = std::sqrt(q * q - 1) * w; a1 = -(std::exp(r - q * w) + std::exp(-r - q * w)); }
  double a2 = e * e, n = 1 - a1 + a2; P = std::max((1 + a1 + a2) / n, 1e-14); double gk = 2 * (1 - a2) / n; K = std::max(gk * gk / P, 1e-9);
}
template <int N> bool solve(double (&h)[N][N], double (&g)[N]) { // symmetric positive: Cholesky
  for (int j = 0; j < N; ++j) { for (int k = 0; k < j; ++k) h[j][j] -= h[j][k] * h[j][k]; if (!(h[j][j] > 0)) return false; h[j][j] = std::sqrt(h[j][j]); for (int i = j + 1; i < N; ++i) { for (int k = 0; k < j; ++k) h[i][j] -= h[i][k] * h[j][k]; h[i][j] /= h[j][j]; } }
  for (int i = 0; i < N; ++i) { for (int k = 0; k < i; ++k) g[i] -= h[i][k] * g[k]; g[i] /= h[i][i]; } for (int i = N - 1; i >= 0; --i) { for (int k = i + 1; k < N; ++k) g[i] -= h[k][i] * g[k]; g[i] /= h[i][i]; } return true;
}
constexpr int kPts = 16; struct Grid16 { double w[kPts], T[kPts]; };
void grid(double c, double bw, Grid16& g) { // nine fixed points and seven around the centre
  static const struct Fixed { double w[9], T[9]; Fixed() { const double f[9] = {.05, .12, .22, .34, .46, .58, .70, .80, .90}; for (int k = 0; k < 9; ++k) { w[k] = f[k] * PI; double t = std::tan(w[k] / 2); T[k] = t * t; } } } fx;
  for (int k = 0; k < 9; ++k) { g.w[k] = fx.w[k]; g.T[k] = fx.T[k]; } const double off[7] = {-2.5, -1.2, -.5, 0, .5, 1.2, 2.5};
  for (int k = 0; k < 7; ++k) { double o = off[k] * bw / 2, w = std::min(c * (std::sqrt(1 + o * o) + o), .93 * PI), t = std::tan(w / 2); g.w[9 + k] = w; g.T[9 + k] = t * t; }
}
// Free: log P, log K, log Z, log L, with the gain at 0 Hz held.
void fit4(const Proto& s, double (&p)[4], int steps) {
  Grid16 g; grid(std::min(std::sqrt(s.wp * s.wz), 2.9), std::sqrt(s.kp * s.kz), g); double want[kPts]; const double lead = std::log(s.dc * s.dc) + 4 * std::log(s.wp / s.wz);
  for (int i = 0; i < kPts; ++i) want[i] = lead + std::log(quad(g.w[i], s.wz, s.kz) / quad(g.w[i], s.wp, s.kp));
  for (int it = 0; it < steps; ++it) {
    double P = std::exp(p[0]), K = std::exp(p[1]), Z = std::exp(p[2]), L = std::exp(p[3]), h[4][4]{}, r[4]{}; const double base = std::log(s.dc * s.dc) + 2 * (p[0] - p[2]);
    for (int i = 0; i < kPts; ++i) {
      double T = g.T[i], dp = T - P, dz = T - Z, D = dp * dp + K * P * T, N = dz * dz + L * Z * T, e = want[i] - base - std::log(N / D);
      double j[4] = {2 - (K * P * T - 2 * P * dp) / D, -(K * P * T) / D, -2 + (L * Z * T - 2 * Z * dz) / N, (L * Z * T) / N}; for (int a = 0; a < 4; ++a) { r[a] += j[a] * e; for (int b = 0; b <= a; ++b) h[a][b] += j[a] * j[b]; }
    }
    for (int a = 0; a < 4; ++a) h[a][a] += 3e-4; if (!solve(h, r)) return; for (int a = 0; a < 4; ++a) p[a] += std::clamp(r[a], -1.5, 1.5);
  }
}
// Pass filters: poles, zeros that are free or pinned, and the gain m^2. kind 0 low, 1 high, 2 band. Order 2 or 1.
SvfCoef make(double P, double K, double b, double c, double m) { // numerator m (s^2 + b s + c) over s^2 + k s + 1
  double g = std::sqrt(P), k = std::sqrt(K), a1 = 1 / (1 + g * (g + k)); return {float(a1), float(g * a1), float(g * g * a1), float(m), float(m * (b - k)), float(m * (c - 1))};
}
}
double analogGain(FilterShape s, double f, double f0, double q, double db) {
  double w = f / f0, w2 = w * w, F = std::sqrt(quad(w, 1, 1 / q));
  switch (s) {
  case FilterShape::LowPass: return 1 / F; case FilterShape::HighPass: return w2 / F; case FilterShape::BandPass: return w / q / F; case FilterShape::Notch: return std::fabs(1 - w2) / F;
  case FilterShape::LowPass1: return 1 / std::sqrt(1 + w2); case FilterShape::HighPass1: return w / std::sqrt(1 + w2); case FilterShape::AllPass: return 1;
  default: { auto p = proto(s, 1, q, std::pow(10, db / 40)); double r = p.wp / p.wz; return p.dc * r * r * std::sqrt(quad(w, p.wz, p.kz) / quad(w, p.wp, p.kp)); }
  }
}
SvfCoef designFilter(FilterShape s, double f, double q, double db) {
  f = std::clamp(f, 1e-6, 0.95); q = std::clamp(q, 0.02, 200.); const double w0 = 2 * PI * f;
  if (s == FilterShape::Bell || s == FilterShape::LowShelf || s == FilterShape::HighShelf) {
    if (db == 0) return {}; const Proto r = proto(s, w0, q, std::pow(10, std::clamp(db, -60., 60.) / 40)); double P, K, Z, L; carry(r.wp, r.kp, P, K); carry(r.wz, r.kz, Z, L);
    double p[4] = {std::log(P), std::log(K), std::log(Z), std::log(L)}; fit4(r, p, 3); P = std::exp(p[0]); K = std::exp(p[1]); Z = std::exp(p[2]); L = std::exp(p[3]); double z = std::sqrt(Z / P); return make(P, K, std::sqrt(L) * z, z * z, r.dc * P / Z);
  }
  if (s == FilterShape::AllPass) { double g = std::tan(std::min(w0, 3.0) / 2); return make(g * g, 1 / (q * q), -1 / q, 1, 1); }
  // Pass shapes: |H|^2 = m^2 N(T) / ((T-P)^2 + K P T). Low: N = T^2 + u T + v (free zeros, gain 1 at 0 Hz). High: T^2. Band: T (T + u). Notch: (T-Z)^2 at the exact centre.
  const bool first = s == FilterShape::LowPass1 || s == FilterShape::HighPass1; const double wf = std::min(w0, 2.95); Grid16 g; grid(std::min(w0, 2.9), 1 / (first ? 0.7 : q), g);
  if (first) { // one pole: |H|^2 = m^2 (T + u) / (T + P), solved the same way with two unknowns
    const bool low = s == FilterShape::LowPass1; double p[2] = {2 * std::log(std::tan(std::min(w0, 2.6) / 2)), low ? 1.0 : -0.1};
    for (int it = 0; it < 5; ++it) {
      double P = std::exp(p[0]), u = std::exp(p[1]), h[2][2]{}, r[2]{};
      for (int i = 0; i < kPts; ++i) {
        double T = g.T[i], w2 = g.w[i] * g.w[i] / (w0 * w0), want = low ? -std::log1p(w2) : std::log(w2 / (1 + w2)), have, j[2];
        if (low) { have = std::log(P / u * (T + u) / (T + P)); j[0] = 1 - P / (T + P); j[1] = -1 + u / (T + u); } else { have = p[1] + std::log(T / (T + P)); j[0] = -P / (T + P); j[1] = 1; }
        double e = want - have; for (int a = 0; a < 2; ++a) { r[a] += j[a] * e; for (int b = 0; b <= a; ++b) h[a][b] += j[a] * j[b]; }
      }
      h[0][0] += 1e-4; h[1][1] += 1e-4; if (!solve(h, r)) break; p[0] += std::clamp(r[0], -1.5, 1.5); p[1] += std::clamp(r[1], -1.5, 1.5);
    }
    // One pole inside the two-pole structure: the spare pole at the same place is cancelled by a zero.
    double P = std::exp(p[0]), u = std::exp(p[1]); if (low) { double z = std::sqrt(u / P); return make(P, 4, 1 + z, z, 1 / z); } return make(P, 4, 1, 0, std::sqrt(u));
  }
  double P, K; carry(w0, 1 / q, P, K); double T0 = std::tan(wf / 2); T0 *= T0;
  const int kind = s == FilterShape::LowPass ? 0 : s == FilterShape::HighPass ? 1 : s == FilterShape::BandPass ? 2 : 3; double p[4] = {std::log(P), std::log(K), 0, 0}; const int nf = kind == 0 ? 4 : kind == 1 ? 3 : kind == 2 ? 4 : 2;
  if (kind == 0) { p[2] = std::log(1.6); p[3] = std::log(4.2); } else if (kind == 1) p[2] = -0.1; else if (kind == 2) { p[2] = std::log(3.); p[3] = std::log(P * K); }
  for (int it = 0; it < (kind == 3 ? 4 : 6); ++it) {
    double h[4][4]{}, r[4]{}; P = std::exp(p[0]); K = std::exp(p[1]);
    for (int i = 0; i < kPts; ++i) {
      double T = g.T[i], w = g.w[i] / w0, w2 = w * w, F = quad(w, 1, 1 / q), dp = T - P, D = dp * dp + K * P * T, dD0 = (K * P * T - 2 * P * dp) / D, dD1 = K * P * T / D, want, have, j[4]{};
      if (kind == 0) { double Z = std::exp(p[2]), L = std::exp(p[3]), dz = T - Z, N = dz * dz + L * Z * T; want = -std::log(F); have = 2 * (p[0] - p[2]) + std::log(N / D); j[0] = 2 - dD0; j[1] = -dD1; j[2] = -2 + (L * Z * T - 2 * Z * dz) / N; j[3] = L * Z * T / N; }
      else if (kind == 1) { want = std::log(w2 * w2 / F); have = p[2] + std::log(T * T / D); j[0] = -dD0; j[1] = -dD1; j[2] = 1; }
      else if (kind == 2) { double u = std::exp(p[2]); want = std::log(w2 / (q * q) / F); have = p[3] + std::log(T * (T / u + 1) / D); j[0] = -dD0; j[1] = -dD1; j[2] = -(T / u) / (T / u + 1); j[3] = 1; }
      else { if (std::fabs(T - T0) < 0.02 * T0) continue; double d2 = 1 - w2; want = std::log(d2 * d2 / F); double c = 1 - T / T0; have = std::log(c * c * P * P / D); j[0] = 2 - dD0; j[1] = -dD1; }
      double e = want - have; for (int a = 0; a < nf; ++a) { r[a] += j[a] * e; for (int b = 0; b <= a; ++b) h[a][b] += j[a] * j[b]; }
    }
    for (int a = 0; a < 4; ++a) h[a][a] += a < nf ? 3e-4 : 1.; if (!solve(h, r)) break; for (int a = 0; a < nf; ++a) p[a] += std::clamp(r[a], -1.5, 1.5);
  }
  P = std::exp(p[0]); K = std::exp(p[1]);
  if (kind == 0) { double Z = std::exp(p[2]), L = std::exp(p[3]), z = std::sqrt(Z / P); return make(P, K, std::sqrt(L) * z, z * z, P / Z); }
  if (kind == 1) return make(P, K, 0, 0, std::exp(p[2] / 2));
  if (kind == 2) { double u = std::exp(p[2]), m2 = std::exp(p[3]) / u; return make(P, K, std::sqrt(u / P), 0, std::sqrt(m2)); }
  return make(P, K, 0, T0 / P, P / T0);
}
std::complex<double> svfResponse(const SvfCoef& c, double f) {
  // back from the running form: g = a2 / a1, 1 / a1 = 1 + g (g + k)
  if (c.a2 == 0) return c.m0; const double g = double(c.a2) / c.a1, k = (1. / c.a1 - 1) / g - g; const std::complex<double> s(0, std::tan(PI * std::min(f, 0.49999999)) / g), d = s * s + k * s + 1.; return double(c.m0) + (double(c.m1) * s + double(c.m2)) / d;
}
int butterworth(int n, double* q) { int k = 0; for (int i = 0; i < n / 2; ++i) q[k++] = 1 / (2 * std::cos(PI * (2 * i + 1 + (n & 1)) / (2 * n))); if (n & 1) q[k++] = 0; return k; }
} // namespace daw::dsp
