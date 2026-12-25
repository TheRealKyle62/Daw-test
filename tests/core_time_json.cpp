#include "core/json.h"
#include "core/time.h"
#include "test.h"
using namespace daw;
TEST("json: round trip, escapes and bad input") {
  Json j = Json::object(); j.set("a", 1).set("b", 0.1).set("c", "q\"\n\xC3\xA9").set("d", Json::array().push(true).push(Json())).set("e", 5.0).set("big", int64_t(1) << 60);
  Json k; CHECK(Json::parse(j.dump(2), k)); CHECK(k.dump() == j.dump()); CHECK(k["big"].i() == int64_t(1) << 60); CHECK(k["e"].type() == Json::Type::Num); CHECK(k["nope"]["deeper"].i(7) == 7);
  for (const char* bad : {"", "{", "[1,]", "{\"a\" 1}", "tru", "1 2", "\"abc", "[1e]"}) { std::string e; CHECK(!Json::parse(bad, k, &e)); CHECK(!e.empty()); }
  CHECK(!Json::parse(std::string(5000, '['), k)); CHECK(Json::parse("\"\\ud83d\\ude00\"", k)); CHECK(k.s() == "\xF0\x9F\x98\x80");
}
TEST("time: tempo steps and ramps invert") {
  TempoMap m({{0, 120, false}, {8, 60, true}, {16, 180, false}, {20, 90, false}}, {{0, 4, 4}, {2, 7, 8}, {4, 3, 4}}, 48000);
  for (double b = 0; b < 40; b += 0.37) CHECK_NEAR(m.secToBeats(m.beatsToSec(b)), b, 1e-9);
  CHECK_NEAR(m.beatsToSec(8), 4, 1e-12); CHECK_NEAR(m.bpmAt(12), 120, 1e-9); CHECK_NEAR(m.barStart(3), 11.5, 1e-12);
  for (int t = 0; t < 30000; t += 77) { double b = t / 960.0; CHECK_NEAR(m.fromBarBeat(m.toBarBeat(b)), b, 1e-9); }
  auto x = m.toBarBeat(11.5); CHECK(x.bar == 4 && x.beat == 1 && x.tick == 0);
}
TEST("time: timecode at every rate, over a day") {
  for (auto f : FrameRate::all()) {
    for (int64_t n = 0; n < int64_t(f.nominal()) * 86000; n += 997) { int64_t r = -1; CHECK(timecodeToFrame(frameToTimecode(n, f), f, r)); if (r != n) { CHECK(r == n); break; } }
    for (double sr : {44100., 48000., 96000., 192000.}) for (int64_t n = -500; n < 200000; n += 331) { int64_t s = frameToSamples(n, sr, f); if (samplesToFrame(s, sr, f) != n || samplesToFrame(s - 1, sr, f) != n - 1) { CHECK(!"frame edge"); break; } }
  }
  FrameRate df{30000, 1001, true}; int64_t r; CHECK(frameToTimecode(1800, df) == "00:01:00;02"); CHECK(frameToTimecode(17982, df) == "00:10:00;00"); CHECK(!timecodeToFrame("00:01:00;00", df, r));
}
