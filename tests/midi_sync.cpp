#include "core/midi_sync.h"
#include "test.h"
using namespace daw;
TEST("midi: clock pulses sit on the beat through a tempo ramp, however the time is cut up") {
  TempoMap t({{0, 80, true}, {16, 170, false}}, {}, 44100); std::vector<SyncMsg> v; int64_t a = 0; uint32_t r = 5; while (a < 44100 * 20) { r = r * 1664525 + 1013904223; int64_t b = a + 1 + (r >> 8) % 700; clockBetween(t, a, b, v); a = b; }
  for (size_t k = 0; k < v.size(); ++k) if (v[k].t != t.beatsToSamples(double(k) / 24)) { CHECK(!"pulse"); return; } CHECK(v.size() > 800); v.clear(); clockStart(t, 0, v); CHECK(v.size() == 1 && v[0].b[0] == 0xFA); v.clear(); int64_t p = t.beatsToSamples(5.1); clockStart(t, p, v); CHECK(v.size() == 2 && v[0].b[1] == 21 && v[1].b[0] == 0xFB && v[1].t == t.beatsToSamples(5.25));
  ClockReader c; for (int k = 0; k < 200; ++k) c.pulse(3 + k * 60.0 / 24 / 133); CHECK_NEAR(c.bpm(), 133, 1e-6); CHECK(c.running(3 + 200 * 60.0 / 24 / 133));
}
TEST("midi: timecode sent is timecode read, at every rate") {
  for (auto f : FrameRate::all()) for (double sr : {44100., 48000.}) {
    Session s; s.fps = f; s.rate = sr; s.startFrame = 0; int64_t one; CHECK(timecodeToFrame("01:00:00:00", f, one)); s.startFrame = one; std::vector<SyncMsg> v; int64_t a = int64_t(sr * 55); for (int64_t x = a; x < a + int64_t(sr * 12); x += 777) mtcBetween(s, x, std::min(x + 777, a + int64_t(sr * 12)), v);
    MtcReader m; int got = 0, bad = 0; for (auto& q : v) if (m.quarter(q.b[1], double(q.t) / sr)) { ++got; int64_t at = std::llround(m.host() * sr); int64_t want = (s.startFrame + samplesToFrame(at, sr, f)) / mtcRate(f).half; if (m.frame() != want || frameToTimecode(m.frame(), m.rate()).substr(0, 8) != frameToTimecode(want, mtcRate(f).rate).substr(0, 8)) ++bad; } CHECK(got > 100); CHECK(bad == 0); if (bad) printf("  %s at %.0f: %d of %d wrong\n", f.name().c_str(), sr, bad, got);
    double per = double(v.back().t - v.front().t) / double(v.size() - 1); CHECK_NEAR(per, sr / f.fps() * mtcRate(f).half / 4, .02); MtcReader g; auto full = mtcFull(s, a); CHECK(full.n == 10 && g.full(full.b.data(), 10) && g.frame() == (s.startFrame + samplesToFrame(a, sr, f)) / mtcRate(f).half);
  }
}
