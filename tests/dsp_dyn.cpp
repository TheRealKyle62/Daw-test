#include "dsp/dyn_core.h"
#include "dsp_rig.h"
using namespace daw; using namespace rig;
static double steady(const std::string& t, const Params& p, double hz, double level) { auto x = make(t, p); Audio a = tone(hz, level, 96000); run(*x, a); return sineDb(a[0], 72000); }
static double when(const std::vector<float>& x, size_t from, double level, bool up, double hz = 1000) { // ms after `from` when the level of a tone crosses a value in dB, read from short windows
  (void)hz; for (size_t i = from; i + 48 < x.size(); i += 4) { double l = sineDb(x, i, i + 48); if (up ? l >= level : l <= level) return double(i + 24 - from) / 48; } return -1; }
TEST("dsp dyn: compressor curve is right to 0.1 dB at any pitch, peak and RMS") {
  double worst = 0; for (float knee : {0.f, 12.f}) for (float ratio : {2.f, 4.f, 30.f}) for (float det : {0.f, 1.f}) for (double hz : {40., 1000., 9000.}) for (double in = -50; in <= 0; in += 5) { double over = in + 20, sl = 1 - 1 / ratio, gr = over <= -knee / 2 ? 0 : over >= knee / 2 ? sl * over : sl * (over + knee / 2) * (over + knee / 2) / (2 * knee); double e = std::fabs(steady("comp", {{"thresh", -20}, {"ratio", ratio}, {"knee", knee}, {"detect", det}, {"attack", 5}, {"release", 100}}, hz, in) - (in - gr)); worst = std::max(worst, e); } printf("  worst error %.3f dB\n", worst); CHECK(worst < .1);
}
TEST("dsp dyn: attack and release take the time they say") {
  for (float ms : {5.f, 30.f, 100.f}) { auto p = make("comp", {{"thresh", -30}, {"ratio", 30}, {"knee", 0}, {"attack", ms}, {"release", ms * 2}}); Audio a = tone(4000, 0, 192000); for (auto& c : a) for (size_t i = 0; i < c.size(); ++i) if (i < 24000 || i >= 96000) c[i] *= .01f; auto in = a; run(*p, a); double gr = 29; // 30 dB over at 30:1
    double at = when(a[0], 24000, -.632 * gr, false), re = when(a[0], 96000, -40 - .368 * gr, true); printf("  set %g / %g ms, measured %.1f / %.1f ms\n", double(ms), double(ms * 2), at, re); CHECK_NEAR(at, ms, ms * .06 + .4); CHECK_NEAR(re, ms * 2, ms * .1 + .6); }
}
TEST("dsp dyn: sidechain, lookahead, listen and mix") {
  Audio key = silence(2, 48000); for (auto& c : key) for (size_t i = 24000; i < 48000; ++i) c[i] = float(std::sin(double(i) * .3)); auto p = make("comp", {{"thresh", -40}, {"ratio", 30}, {"knee", 0}, {"attack", .02f}}); Audio a = tone(1000, -20, 48000); run(*p, a, {.side = &key}); CHECK_NEAR(sineDb(a[0], 10000, 20000), -20, .01); CHECK_NEAR(sineDb(a[0], 40000), -20 - 38.67, .2);
  p = make("comp", {{"thresh", -40}, {"ratio", 30}, {"knee", 0}, {"attack", 1}, {"look", 1}, {"lookMs", 10}}); a = tone(1000, -20, 48000); run(*p, a, {.side = &key}); CHECK(p->latency() == 480); CHECK(sineDb(a[0], 24480, 24528) < -57); // already down when the sound arrives
  p = make("comp", {{"listen", 1}}); a = tone(1000, -20, 48000); run(*p, a, {.side = &key}); CHECK(diff(a, key, 100) < 1e-6);
}
TEST("dsp dyn: a fast compressor stays clean in the bass") { auto p = make("comp", {{"thresh", -30}, {"ratio", 4}, {"attack", 1}, {"release", 20}}); Audio a = tone(50, -6, 96000); run(*p, a); double f = std::abs(bin(a[0], 50, 48000, 48000)), h = 0; for (int k = 2; k < 12; ++k) h += std::norm(bin(a[0], 50 * k, 48000, 48000)); printf("  50 Hz, 1 ms / 20 ms: distortion %.4f%%\n", 100 * std::sqrt(h) / f); CHECK(std::sqrt(h) / f < .002); }
TEST("dsp dyn: gate opens, holds, closes, and hysteresis stops chatter") {
  auto level = [](double in, Params p) { p["thresh"] = -40; return steady("gate", p, 1000, in); }; CHECK_NEAR(level(-30, {}), -30, .05); CHECK_NEAR(level(-50, {{"range", 40}}), -90, .1); CHECK_NEAR(level(-50, {{"mode", 1}, {"ratio", 3}}), -70, .1); CHECK_NEAR(level(-30, {{"mode", 2}, {"range", 12}}), -42, .05);
  auto p = make("gate", {{"thresh", -40}, {"range", 60}, {"hold", 100}, {"release", 50}, {"attack", 1}}); Audio a = tone(2000, -20, 96000); for (auto& c : a) for (size_t i = 0; i < c.size(); ++i) c[i] *= i < 48000 ? 1 : .01f; run(*p, a); double t = when(a[0], 48000, -60 - .632 * 60, false); printf("  hold 100 ms + release 50 ms: 63%% closed after %.1f ms\n", t); CHECK_NEAR(t, 152, 4);
  int flips = 0; p = make("gate", {{"thresh", -40}, {"range", 60}, {"hold", 0}, {"hyst", 6}, {"release", 2}, {"attack", .05f}}); a = tone(500, -39, 96000); for (auto& c : a) for (size_t i = 0; i < c.size(); ++i) c[i] *= float(std::pow(10, -.1 * (1 + std::sin(double(i) * .002)))); run(*p, a); bool was = true; for (size_t i = 9600; i + 200 < 96000; i += 200) { bool o = sineDb(a[0], i, i + 192) > -60; flips += o != was; was = o; } CHECK(flips == 0);
}
