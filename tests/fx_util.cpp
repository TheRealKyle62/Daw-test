#include "fx_rig.h"
using namespace rig;
TEST("fx util: oversampling comes back in time, flat and clean") {
  for (int f : {1, 2, 4, 8}) for (int half = 0; half < 2; ++half) {
    fxu::Over o; o.prepare(f, half); auto in = noise(1, 3); { fxu::Pole p; float g = fxu::Pole::gain(.2f); for (int k = 0; k < 6; ++k) { p.s = 0; for (auto& x : in) x = p.low(x, g); } }
    std::vector<float> out(in.size()); int cuts[] = {128, 1, 77, 64, 13}; size_t at = 0; int q = 0; float last = 0;
    while (at < in.size()) { int n = int(std::min<size_t>(size_t(cuts[q++ % 5]), in.size() - at)); float* y = o.up(in.data() + at, n); if (half && f > 1) for (int i = 0; i < n * f; ++i) { float x = y[i]; y[i] = .5f * (x + last); last = x; } o.down(y, out.data() + at, n); at += size_t(n); }
    double e = diff(out, in, 200, size_t(o.latency())); if (half && f > 1) continue; printf("  x%d: %d samples, null %.1f dB\n", f, o.latency(), db(e / .25)); CHECK(e < 2e-5 * 4);
    if (f > 1) { fxu::Over u; u.prepare(f, half); auto s = sine(.5, 18000); std::vector<float> r(s.size()); double top = 0; for (size_t i = 0; i + 128 <= s.size(); i += 128) { float* y = u.up(s.data() + i, 128); std::vector<float> hi(y, y + 128 * f); u.down(y, r.data() + i, 128); if (i == 12800) for (float v : hi) top = std::max(top, double(std::fabs(v))); } CHECK_NEAR(top, .5, .01); CHECK_NEAR(db(tone(r, 18000, 48000, 4000, 20000) / .5), 0, half ? .2 : .02); }
  }
  for (int f : {2, 4, 8}) { // averaging two high-rate samples delays by half of one, and the filters take that back: a tone nulls once its small known loss is allowed for
    fxu::Over o; o.prepare(f, true); double hz = 4000; auto s = sine(.512, hz); std::vector<float> r(s.size()); float last = 0; for (size_t i = 0; i + 128 <= s.size(); i += 128) { float* y = o.up(s.data() + i, 128); for (int k = 0; k < 128 * f; ++k) { float x = y[k]; y[k] = .5f * (x + last); last = x; } o.down(y, r.data() + i, 128); }
    float g = float(1 / std::cos(3.14159265 * hz / (48000. * f))); for (auto& x : r) x *= g; double e = diff(r, s, 500, size_t(o.latency())); printf("  x%d half step: %d samples, 4 kHz nulls to %.1f dB\n", f, o.latency(), db(e / .5)); CHECK(e < 3e-5);
  }
  // What is made above the low rate's limit must not fold back down.
  for (int f : {2, 4, 8}) for (double hz : {28500., 30000., 44000.}) { if (f == 8) continue; fxu::Over o; o.prepare(f); auto s = sine(.25, hz, 48000. * f); std::vector<float> r(s.size() / size_t(f)); for (size_t i = 0; i + 128 <= r.size(); i += 128) o.down(s.data() + i * size_t(f), r.data() + i, 128); CHECK(db(peak(r, 1000)) < -95); }
}
TEST("fx util: halving is exact in time and keeps folding out") {
  for (int k : {16, 24}) { fxu::Halve h; h.prepare(k); auto s = sine(.5, 3000, 96000); std::vector<float> r(s.size() / 2), want(s.size() / 2); for (size_t i = 0; i < want.size(); ++i) want[i] = s[2 * i]; size_t at = 0; int c[] = {5, 128, 31}; int q = 0; while (at < r.size()) { int n = int(std::min<size_t>(size_t(c[q++ % 3]), r.size() - at)); h.run(s.data() + 2 * at, r.data() + at, n); at += size_t(n); } CHECK(diff(r, want, 200, size_t(h.latency())) < 1e-4);
    h.reset(); auto a = sine(.5, 30000, 96000); for (size_t i = 0; i + 128 <= r.size(); i += 128) h.run(a.data() + 2 * i, r.data() + i, 128); printf("  k %d: %d samples, 30 kHz leaks %.0f dB\n", k, h.latency(), db(peak(r, 500, 20000) / .5)); CHECK(db(peak(r, 500, 20000) / .5) < -90); }
}
TEST("fx util: delay memory and interpolation") {
  fxu::Line l; l.prepare(3000); std::vector<float> v = sine(.2, 1000); int at = 0, q = 0; int c[] = {128, 3, 50}; double e1 = 0, e2 = 0, e3 = 0; auto& s = fxu::sinc8();
  while (at + 128 < int(v.size())) { int n = c[q++ % 3]; if (q % 2) l.push(v.data() + at, n); else for (int i = 0; i < n; ++i) l.push(v[size_t(at + i)]); at += n; if (at < 3200) continue; e1 = std::max(e1, double(std::fabs(l.at(2999) - v[size_t(at - 2999)]))); float o[100]; l.read(1500, o, 100); for (int i = 0; i < 100; ++i) e1 = std::max(e1, double(std::fabs(o[i] - v[size_t(at - 1500 + i)])));
    for (float d : {6.f, 77.25f, 1000.5f, 2500.9f}) { double t = double(at) - double(d); double w = .5 * std::sin(6.283185307179586 * 1000 * t / 48000); e2 = std::max(e2, std::fabs(w - double(l.sincAt(s, d)))); e3 = std::max(e3, std::fabs(w - double(l.cubicAt(d)))); } }
  CHECK(e1 == 0); printf("  at 1 kHz: sinc error %.0f dB, cubic %.0f dB\n", db(e2 / .5), db(e3 / .5)); CHECK(e2 < 2e-4); CHECK(e3 < 2e-4);
}
TEST("fx util: glides, note lengths and jumps") {
  fxu::Ramp r; r.prepare(48000, 10); r.jump(1); r.set(3); float last = 1, big = 0; for (int i = 0; i < 480; ++i) { float v = r.next(); big = std::max(big, std::fabs(v - last)); last = v; } CHECK(last == 3); CHECK(big < 2.f / 470); CHECK(r.still());
  Transport t; t.bpm = 90; CHECK_NEAR(fxu::divSeconds(fxu::Div8d, t), .5, 1e-9); t.num = 6; t.den = 8; CHECK_NEAR(fxu::divBeats(fxu::DivBar, t), 3, 1e-9); CHECK(fxu::divNames().size() == size_t(fxu::kDivs)); CHECK(fxu::waveNames().size() == size_t(fxu::kWaves));
  fxu::JumpWatch j; Transport p; p.playing = true; p.pos = 0; p.jumped = true; CHECK(j.step(p, 100)); p.jumped = false; p.pos = 100; CHECK(!j.step(p, 28)); p.pos = 128; CHECK(!j.step(p, 128)); p.pos = 0; CHECK(j.step(p, 128)); p.playing = false; CHECK(j.step(p, 128)); CHECK(!j.step(p, 128));
}
