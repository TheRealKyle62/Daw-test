// The signals come from EBU Tech 3341 and 3342, which say what a correct meter must show for each.
#include "offline/loudness.h"
#include "test.h"
#include <chrono>
#include <numbers>
#include <random>
#include <utility>
using namespace daw;
namespace {
using Parts = std::vector<std::pair<double, double>>; // level in dBFS, seconds
std::vector<float> tone(double rate, int ch, const Parts& p, double f = 1000, double phase = 0) {
  std::vector<float> v; int64_t n = 0; for (auto [db, sec] : p) { double a = std::pow(10, db / 20); for (int64_t k = 0; k < std::llround(sec * rate); ++k, ++n) for (int c = 0; c < ch; ++c) v.push_back(float(a * std::sin(2 * std::numbers::pi * f * double(n) / rate + phase))); }
  return v;
}
LoudnessResult run(const std::vector<float>& v, int ch, double rate = 48000) { return measureLoudness(v.data(), ch, int64_t(v.size()) / ch, rate); }
}
TEST("io loudness: EBU 3341 integrated, at every sample rate") {
  for (double r : {44100., 48000., 88200., 96000., 176400., 192000.}) {
    CHECK_NEAR(run(tone(r, 2, {{-23, 20}}), 2, r).integrated, -23, .1);
    CHECK_NEAR(run(tone(r, 2, {{-33, 20}}), 2, r).integrated, -33, .1);
  }
  CHECK_NEAR(run(tone(48000, 2, {{-36, 10}, {-23, 60}, {-36, 10}}), 2).integrated, -23, .1);
  CHECK_NEAR(run(tone(48000, 2, {{-72, 10}, {-36, 10}, {-23, 60}, {-36, 10}, {-72, 10}}), 2).integrated, -23, .1);
  CHECK_NEAR(run(tone(48000, 2, {{-26, 20}, {-20, 20.1}, {-26, 20}}), 2).integrated, -23, .1);
  auto v = tone(48000, 5, {{0, 20}}); const double db[5] = {-28, -28, -24, -30, -30}; for (size_t k = 0; k < v.size(); ++k) v[k] *= float(std::pow(10, db[k % 5] / 20)); CHECK_NEAR(run(v, 5).integrated, -23, .1);
  auto w = tone(48000, 6, {{0, 20}}); const double d6[6] = {-28, -28, -24, -3, -30, -30}; for (size_t k = 0; k < w.size(); ++k) w[k] *= float(std::pow(10, d6[k % 6] / 20)); CHECK_NEAR(run(w, 6).integrated, -23, .1); // a loud LFE changes nothing
}
TEST("io loudness: EBU 3341 short-term and momentary hold steady") {
  Parts p; for (int k = 0; k < 5; ++k) { p.push_back({-20, 1.34}); p.push_back({-30, 1.66}); } auto r = run(tone(48000, 2, p), 2); for (size_t k = 30; k < r.shortTerm.size(); ++k) CHECK_NEAR(r.shortTerm[k], -23, .1);
  p.clear(); for (int k = 0; k < 25; ++k) { p.push_back({-20, .18}); p.push_back({-30, .22}); } r = run(tone(48000, 2, p), 2); for (size_t k = 10; k < r.momentary.size(); ++k) CHECK_NEAR(r.momentary[k], -23, .1);
}
TEST("io loudness: EBU 3342 range") {
  auto lra = [](const Parts& p) { return run(tone(48000, 2, p), 2).range; };
  CHECK_NEAR(lra({{-20, 20}, {-30, 20}}), 10, 1); CHECK_NEAR(lra({{-20, 20}, {-15, 20}}), 5, 1); CHECK_NEAR(lra({{-40, 20}, {-20, 20}}), 20, 1); CHECK_NEAR(lra({{-50, 20}, {-35, 20}, {-20, 20}, {-35, 20}, {-50, 20}}), 15, 1);
}
TEST("io loudness: true peak finds what lies between samples") {
  const double pi = std::numbers::pi; auto tp = [](double r, double f, double ph, double db) { auto v = tone(r, 1, {{db, 1}}, f, ph); for (int k = 0; k < 200; ++k) { v[size_t(k)] *= float(k) / 200; v[v.size() - 1 - size_t(k)] *= float(k) / 200; } return run(v, 1, r); };
  for (double r : {44100., 48000., 96000., 192000.}) { auto x = tp(r, r / 4, pi / 4, -6); CHECK(x.truePeak < -5.8 && x.truePeak > -6.4); if (r < 100000) CHECK_NEAR(x.samplePeak, -9.01, .02); }
  for (double f : {48000. / 6, 48000. / 8, 997., 15000., 19000.}) for (double ph : {0., .3, 1., pi / 6}) { auto x = tp(48000, f, ph, 3); CHECK(x.truePeak < 3.2 && x.truePeak > 2.6); }
}
TEST("io loudness: block sizes and bad samples change nothing") {
  std::mt19937 g(3); std::normal_distribution<float> d(0, .1f); std::vector<float> v(48000 * 2 * 9); for (auto& x : v) x = d(g); auto ref = run(v, 2); LoudnessMeter m; m.prepare(48000, 2); int64_t at = 0, n = int64_t(v.size()) / 2; while (at < n) { int64_t k = std::min<int64_t>(n - at, 1 + g() % 3000); m.addInterleaved(v.data() + at * 2, k); at += k; }
  CHECK_NEAR(m.integrated(), ref.integrated, 1e-9); CHECK_NEAR(m.range(), ref.range, 1e-9); CHECK_NEAR(m.truePeak(), ref.truePeak, 1e-3); CHECK_NEAR(m.shortMax(), ref.shortMax, 1e-9);
  v[1000] = NAN; v[5001] = INFINITY; v[7000] = -1e30f; auto bad = run(v, 2); CHECK_NEAR(bad.integrated, ref.integrated, .01); CHECK(std::isfinite(bad.truePeak) && bad.truePeak < 3);
  LoudnessMeter e; e.prepare(48000, 2); CHECK(e.integrated() == kNoLoudness && e.truePeak() == kNoLoudness && e.range() == 0); CHECK(run(std::vector<float>(96000 * 2), 2).integrated == kNoLoudness);
  auto big = run(std::vector<float>(48000 * 16, .01f), 16); CHECK(std::isfinite(big.integrated));
}
TEST("io loudness: gain to a target respects the ceiling") { LoudnessResult r; r.integrated = -20; r.truePeak = -6; CHECK_NEAR(loudnessGain(r, -23, -1), -3, 1e-9); CHECK_NEAR(loudnessGain(r, -14, -1), 5, 1e-9); r.integrated = kNoLoudness; CHECK(loudnessGain(r, -14, -1) == 0); }
TEST("io loudness: speed") {
  std::vector<float> v(48000 * 2 * 60); std::mt19937 g(3); for (auto& x : v) x = float(g() >> 8) / 33554432.f - .25f; auto t0 = std::chrono::steady_clock::now(); run(v, 2); double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); printf("  loudness and true peak, stereo 48 kHz: %.0fx real time\n", 60 / s); CHECK(s < 6);
}
