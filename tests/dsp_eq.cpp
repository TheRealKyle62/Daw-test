#include "dsp/eq_core.h"
#include "dsp_rig.h"
using namespace daw; using namespace rig;
TEST("dsp eq: measured response is the analogue curve at every rate") {
  double worst = 0; for (double rate : {44100., 48000., 96000., 192000.}) for (int kind = 0; kind < 8; ++kind) for (float f0 : {60.f, 900.f, 9000.f}) {
    EqBand b{true, EqType(kind), f0, kind == 7 ? 8.f : -6.f, 1.f, 3, EqPlace::Stereo}; auto p = make("eq", {{"on1", 1}, {"type1", float(kind)}, {"freq1", f0}, {"gain1", b.gain}, {"q1", 1}, {"slope1", 3}}, rate); auto r = impulse(*p, 131072, rate); for (double f = 25; f < 20000; f *= 1.1) { double want = eqBandAnalogDb(b, f); if (want > -30) { double e = std::fabs(r(f) - want); if (kind < 3 || kind == 7) worst = std::max(worst, e); if (e > 1.2) { printf("  type %d at %g, %g Hz: %.2f dB, wanted %.2f\n", kind, double(f0), f, r(f), want); CHECK(!"response"); break; } CHECK_NEAR(r(f), eqBandDb(b, f, rate), want > -20 ? .05 : .4); } }
  } printf("  bells and shelves, worst distance from analogue: %.3f dB\n", worst); CHECK(worst < .15);
}
TEST("dsp eq: slopes from 6 to 48 dB per octave") { for (int s = 0; s < 6; ++s) for (int hp = 0; hp < 2; ++hp) { auto p = make("filter", {{"hpOn", float(hp)}, {"lpOn", float(!hp)}, {"hp", 1000}, {"lp", 1000}, {"hpSlope", float(s)}, {"lpSlope", float(s)}}); auto r = impulse(*p); double want = 6.02 * eqOrder[s]; CHECK_NEAR(r(1000), -3.01, .15); double d = hp ? r(400) - r(200) : r(2500) - r(5000); CHECK_NEAR(d, want, want * .05 + .8); } }
TEST("dsp eq: mid, side, left and right bands touch only their part") {
  Audio x = noise(20000); auto test = [&](float place) { auto p = make("eq", {{"on3", 1}, {"gain3", 12}, {"place3", place}}); Audio y = x; run(*p, y); return y; }; auto ch = [&](const Audio& y, double a, double b) { double m = 0; for (size_t i = 0; i < 20000; ++i) m = std::max(m, std::fabs(a * (y[0][i] - x[0][i]) + b * (y[1][i] - x[1][i]))); return m; };
  auto l = test(1), r = test(2), m = test(3), s = test(4); CHECK(ch(l, 0, 1) == 0 && ch(l, 1, 0) > .01); CHECK(ch(r, 1, 0) == 0 && ch(r, 0, 1) > .01); CHECK(ch(m, 1, -1) < 1e-6 && ch(m, 1, 1) > .01); CHECK(ch(s, 1, 1) < 1e-6 && ch(s, 1, -1) > .01);
}
