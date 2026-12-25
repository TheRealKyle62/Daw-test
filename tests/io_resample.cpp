#include "io/resample.h"
#include "test.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <numbers>
#include <random>
using namespace daw;
namespace {
const double pi2 = 2 * std::numbers::pi;
double db(double x) { return 20 * std::log10(x + 1e-30); }
// Level of everything in y that is not the sine it should be, relative to full scale, ends left out.
double error(const std::vector<float>& y, double f, double rate, double amp, size_t skip) { double e = 0, n = 0; for (size_t k = skip; k + skip < y.size(); ++k) { double d = y[k] - amp * std::sin(pi2 * f * double(k) / rate + .4); e += d * d; ++n; } return db(std::sqrt(2 * e / n)); }
std::vector<float> sine(double f, double rate, int64_t n, double amp) { std::vector<float> x(static_cast<size_t>(n)); for (int64_t k = 0; k < n; ++k) x[size_t(k)] = float(amp * std::sin(pi2 * f * double(k) / rate + .4)); return x; }
}
TEST("io resample: tones come out exact in level, pitch and time") {
  double worst = -300; for (auto [in, out] : {std::pair{44100., 48000.}, {48000., 44100.}, {96000., 48000.}, {48000., 96000.}, {192000., 44100.}, {44100., 192000.}, {88200., 48000.}, {22050., 48000.}, {44056., 48000.}, {47952.048, 48000.}, {8000., 48000.}})
    for (double part : {.02, .3, .7, .9}) { double f = part * std::min(in, out) / 2; auto y = resample(sine(f, in, int64_t(in / 2), .9).data(), 1, int64_t(in / 2), in, out); double e = error(y, f, out, .9, 3000); worst = std::max(worst, e); if (e > -120) { printf("  %.0f to %.0f at %.0f Hz: %.1f dB\n", in, out, f, e); CHECK(e <= -120); } CHECK(int64_t(y.size()) == Resampler::framesOut(int64_t(in / 2), in, out)); }
  printf("  worst error on a tone: %.1f dB\n", worst);
}
TEST("io resample: what cannot fit is removed, 120 dB down or more") {
  double worst = -300; for (auto [in, out] : {std::pair{48000., 44100.}, {96000., 48000.}, {96000., 44100.}, {192000., 48000.}}) for (double f = out / 2 + 1; f < in / 2; f += (in - out) / 23) { auto y = resample(sine(f, in, int64_t(in / 4), 1).data(), 1, int64_t(in / 4), in, out); double pk = 0; for (size_t k = 3000; k + 3000 < y.size(); ++k) pk = std::max(pk, double(std::fabs(y[k]))); worst = std::max(worst, db(pk)); }
  printf("  loudest alias: %.1f dB\n", worst); CHECK(worst < -120);
}
TEST("io resample: flat to 20 kHz") {
  for (auto [in, out] : {std::pair{44100., 48000.}, {48000., 44100.}, {96000., 44100.}}) for (double f : {50., 5000., 15000., 20000.}) {
    auto y = resample(sine(f, in, int64_t(in), .5).data(), 1, int64_t(in), in, out); double re = 0, im = 0, s = 0, n = double(y.size() - 6000); for (size_t k = 0; k < y.size() - 6000; ++k) { double w = .5 - .5 * std::cos(pi2 * double(k) / n), a = pi2 * f * double(k) / out; re += w * y[k + 3000] * std::cos(a); im += w * y[k + 3000] * std::sin(a); s += w; }
    CHECK_NEAR(db(2 * std::hypot(re, im) / s / .5), 0, .001);
  }
}
TEST("io resample: the same whatever the block size") {
  std::mt19937 g(4); std::vector<float> x(2 * 50000); for (auto& v : x) v = float(g() >> 8) / 16777216.f - .5f;
  for (auto [in, out] : {std::pair{44100., 48000.}, {96000., 44100.}, {44057., 48000.}, {48000., 48000.}}) { auto ref = resample(x.data(), 2, 50000, in, out); for (int most : {1, 77, 5000}) { Resampler r(in, out, 2); std::vector<float> y; for (int64_t at = 0; at < 50000;) { int64_t n = std::min<int64_t>(50000 - at, 1 + int64_t(g() % unsigned(most))); r.push(x.data() + at * 2, n, y); at += n; } r.finish(y); CHECK(y.size() == ref.size() && !memcmp(y.data(), ref.data(), y.size() * 4)); } }
  CHECK(resample(x.data(), 2, 0, 44100, 48000).empty()); CHECK(resample(x.data(), 2, 1, 44100, 48000).size() == 4);
}
TEST("io resample: speed") { std::vector<float> x(2 * 44100 * 60, .1f); auto t = std::chrono::steady_clock::now(); resample(x.data(), 2, 44100 * 60, 44100, 48000); double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); printf("  stereo 44.1 to 48 kHz: %.0fx real time\n", 60 / s); CHECK(s < 10); }
