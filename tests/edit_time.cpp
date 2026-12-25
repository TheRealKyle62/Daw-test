#include "core/edit_time.h"
#include "test.h"
#include <algorithm>
#include <random>
using namespace daw;
namespace {
Session session(FrameRate fps = {25, 1}, int64_t startFrame = 0) { Session s; s.fps = fps; s.startFrame = startFrame; s.tempo = std::make_shared<TempoMap>(std::vector<TempoPoint>{{0, 97.3, false}, {16, 97.3, true}, {32, 140, false}}, std::vector<MeterPoint>{{0, 4, 4}, {3, 7, 8}, {6, 3, 4}}, 48000); return s; }
int64_t P(const Session& s, const char* t, TimeFormat f, int64_t from = 0) { int64_t v = -1; return parseTime(s, t, f, v, from) ? v : -1; }
}
TEST("edit time: every format reads back what it writes") {
  std::mt19937 g(1); for (auto fps : FrameRate::all()) { Session s = session(fps); int64_t hour; CHECK(timecodeToFrame("01:00:00:00", fps, hour)); s.startFrame = hour;
    for (int k = 0; k < 400; ++k) { int64_t t = int64_t(g() % 200000000);
      int64_t fr = frameToSamples(samplesToFrame(t, 48000, fps), 48000, fps); CHECK(P(s, formatTime(s, t, TimeFormat::Timecode).c_str(), TimeFormat::Bars) == fr);
      int64_t ff = frameToSamples(samplesToFrame(t, 48000, filmRate(fps)), 48000, filmRate(fps)); CHECK(P(s, formatTime(s, t, TimeFormat::Feet).c_str(), TimeFormat::Bars) == ff);
      CHECK(P(s, formatTime(s, t, TimeFormat::Samples).c_str(), TimeFormat::Samples) == t); CHECK_NEAR(double(P(s, formatTime(s, t, TimeFormat::MinSec).c_str(), TimeFormat::MinSec)), double(t), 24.5);
      int64_t tick = s.tempo->beatsToSamples(std::round(s.tempo->samplesToBeats(t) * 960) / 960); CHECK(std::llabs(P(s, formatTime(s, tick, TimeFormat::Bars).c_str(), TimeFormat::Samples) - tick) <= 15); // a tick is at most this long here
    } }
  CHECK(filmRate({30000, 1001, true}) == (FrameRate{24000, 1001})); CHECK(filmRate({50, 1}) == (FrameRate{25, 1})); CHECK(filmRate({60, 1}) == (FrameRate{24, 1}));
}
TEST("edit time: typing a position any sensible way") {
  Session s = session({25, 1}, 90000); auto at = [&](int bar, int beat, int tick) { return s.tempo->beatsToSamples(s.tempo->fromBarBeat({bar, beat, tick})); };
  CHECK(P(s, "5", TimeFormat::Bars) == at(5, 1, 0)); CHECK(P(s, " 5|3|240 ", TimeFormat::Samples) == at(5, 3, 240)); CHECK(P(s, "5.3", TimeFormat::Bars) == at(5, 3, 0)); CHECK(P(s, "5 3 10", TimeFormat::Bars) == at(5, 3, 10)); CHECK(P(s, "7 bars", TimeFormat::Samples) == at(7, 1, 0));
  CHECK(P(s, "1:02.5", TimeFormat::Bars) == 62.5 * 48000); CHECK(P(s, "90", TimeFormat::MinSec) == 90 * 48000); CHECK(P(s, "250ms", TimeFormat::Bars) == 12000); CHECK(P(s, "1.5 s", TimeFormat::Bars) == 72000); CHECK(P(s, "1:00:00", TimeFormat::MinSec) == 3600LL * 48000);
  CHECK(P(s, "01:00:10:12", TimeFormat::Bars) == 10 * 48000 + 12 * 1920); CHECK(P(s, "10:12", TimeFormat::Timecode) == 10 * 48000 + 12 * 1920); CHECK(P(s, "1001012", TimeFormat::Timecode) == 10 * 48000 + 12 * 1920); CHECK(P(s, "12", TimeFormat::Timecode) == 12 * 1920);
  CHECK(P(s, "48000 samples", TimeFormat::Bars) == 48000); CHECK(P(s, "2+08", TimeFormat::Bars) == 40 * 1920); CHECK(P(s, "+1|0|0", TimeFormat::Bars, at(2, 1, 0)) == at(3, 1, 0)); CHECK(P(s, "-0.5s", TimeFormat::Bars, 48000) == 24000); CHECK(P(s, "-5s", TimeFormat::Bars, 48000) == 0);
  for (const char* bad : {"", "abc", "5|x", "0|1|0", "1:2:3:4:5", "00:00:00:30", "00:59:59:24", "1++2", "nan", "1e9"}) CHECK(P(s, bad, TimeFormat::Timecode) == -1);
  int64_t v; CHECK(parseLength(s, "1|2|0", TimeFormat::Bars, v, 0) && v == s.tempo->beatsToSamples(6)); CHECK(formatLength(s, v, TimeFormat::Bars, 0) == "1|2|000"); CHECK(formatLength(s, 12 * 1920, TimeFormat::Timecode) == "00:00:00:12"); CHECK(parseLength(s, "12", TimeFormat::Timecode, v) && v == 12 * 1920);
}
TEST("edit time: snapping lands on a line and never skips one") {
  Session s = session({30000, 1001, true}, 107892); std::mt19937 g(2); std::vector<Step> all; for (int f = 0; f < kTimeFormats; ++f) for (auto x : stepChoices(TimeFormat(f))) all.push_back(x);
  for (auto st : all) { CHECK(!stepName(st).empty()); CHECK(stepFromJson(stepToJson(st), {}) == st);
    for (int k = 0; k < 60; ++k) { int64_t t = int64_t(g() % 3000000), a = snapTo(s, st, t, -1), b = snapTo(s, st, t, 1), n = snapTo(s, st, t); CHECK(a <= t && t <= b); CHECK(n == (t - a < b - t ? a : b)); CHECK(snapTo(s, st, a) == a && snapTo(s, st, b) == b); if (a < b) CHECK(snapTo(s, st, a + 1, 1) == b); }
    std::vector<int64_t> v; gridLines(s, st, 100000, 400000, 1, [&](int64_t t, int) { v.push_back(t); }); CHECK(std::is_sorted(v.begin(), v.end())); if (st.n >= .01 || st.unit != Step::Frames) for (size_t k = 0; k < v.size() && k < 300; ++k) CHECK(snapTo(s, st, v[k]) == v[k]); }
  CHECK(stepName({Step::Beats, .25}) == "1/16"); CHECK(stepName({Step::Beats, .75}) == "1/8 dotted"); CHECK(stepName({Step::Beats, 1. / 3}) == "1/8 triplet"); CHECK(stepName({Step::Seconds, .01}) == "10 ms"); CHECK(stepName({Step::Feet, 1. / 16}) == "1 film frame");
}
TEST("edit time: a hundred nudges stay on the grid and come back exactly") {
  Session s = session(); for (Step st : {Step{Step::Beats, 1. / 3}, Step{Step::Beats, .25}, Step{Step::Bars, 1}, Step{Step::Frames, 1}, Step{Step::Seconds, .01}, Step{Step::Samples, 1}, Step{Step::Feet, 1. / 16}}) {
    int64_t t = snapTo(s, st, 50000), t0 = t; for (int k = 0; k < 100; ++k) t = stepBy(s, t, st, 1); CHECK(std::llabs(t - stepBy(s, t0, st, 100)) <= (st.unit <= Step::Beats ? 0 : 1)); if (st.unit != Step::Beats || st.n == .25) CHECK(snapTo(s, st, t) == t); for (int k = 0; k < 100; ++k) t = stepBy(s, t, st, -1); CHECK(t == t0); }
  int64_t odd = 123457; for (Step st : {Step{Step::Beats, .25}, Step{Step::Frames, 1}}) CHECK(stepBy(s, stepBy(s, odd, st, 1), st, -1) == odd); // off the grid it keeps its own place
}
TEST("edit time: ruler marks sit on round numbers and never crowd") {
  for (auto fps : {FrameRate{25, 1}, FrameRate{30000, 1001, true}, FrameRate{60000, 1001, true}, FrameRate{24000, 1001}}) { int64_t hour; timecodeToFrame("01:00:00:00", fps, hour); Session s = session(fps, hour);
    for (int f = 0; f < kTimeFormats; ++f) for (double spp : {.02, .5, 7., 100., 900., 20000., 400000.}) {
      int64_t a = int64_t(300000), b = a + int64_t(spp * 1600); double gap = 90 * spp; std::vector<int64_t> lab, all; rulerMarks(s, TimeFormat(f), a, b, gap, [&](int64_t t, bool l) { all.push_back(t); if (l) lab.push_back(t); });
      CHECK(std::is_sorted(all.begin(), all.end())); CHECK(all.size() < 400); if (spp >= 7) CHECK(!lab.empty()); bool ok = true; for (size_t k = 1; k < lab.size(); ++k) ok &= double(lab[k] - lab[k - 1]) >= gap * .5; CHECK(ok); for (int64_t t : all) CHECK(t >= a && t <= b);
      if (f == int(TimeFormat::Timecode) && spp >= 900) for (int64_t t : lab) { auto x = formatTime(s, t, TimeFormat::Timecode); bool whole = x.substr(9) == "00" || (fps.drop && x.substr(6, 2) == "00" && x.substr(9) == (fps.nominal() == 60 ? "04" : "02")); if (!whole) { CHECK(whole); printf("  %s\n", x.c_str()); break; } }
      if (f == int(TimeFormat::Bars) && spp >= 900) for (int64_t t : lab) { auto x = formatTime(s, t, TimeFormat::Bars); CHECK(x.substr(x.size() - 3) == "000"); }
    } }
}
