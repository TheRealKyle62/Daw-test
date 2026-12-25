#include "fx_rig.h"
using namespace rig;
namespace {
// Seconds to fall 60 dB in an octave round hz, from the backward-summed energy between -5 and -35 dB.
double rt60(const std::vector<float>& x, double hz, double rate) {
  std::vector<double> e(x.size()); fxu::Svf a, b; auto k = fxu::SvfK::make(float(hz / rate), 1.4f); double s = 0; std::vector<float> y(x.size()); for (size_t i = 0; i < x.size(); ++i) y[i] = b.band(a.band(x[i], k), k); for (size_t i = x.size(); i-- > 0;) { s += double(y[i]) * y[i]; e[i] = s; }
  size_t p = 0, q = 0; while (p < e.size() && e[p] > e[0] * .3162) ++p; while (q < e.size() && e[q] > e[0] * .000316) ++q; return double(q - p) / rate * 2;
}
// Share of samples further out than one standard deviation, over what plain noise has. 1 means the echoes have run together.
double density(const std::vector<float>& x, size_t at, size_t w = 960) { double r = rms(x, at, at + w); int c = 0; for (size_t i = at; i < at + w; ++i) c += std::fabs(x[i]) > r; return double(c) / double(w) / .3173; }
// How far the strongest resonances of a tail stand above its average, once the fall is taken out. Noise gives about 11 dB.
double ring(const std::vector<float>& x, size_t a, double rt, double rate) {
  std::vector<float> y(x.begin() + long(a), x.end()); for (size_t i = 0; i < y.size(); ++i) y[i] *= float(std::pow(10., 3. * double(i) / rate / rt)); auto s = spectrum(y, rate, 0, 65536); double worst = 0; int w = 200; for (size_t k = 700; k + 700 < s.mag.size() && double(k) * s.binHz < 4000; ++k) { double m = 0; for (int j = -w; j <= w; ++j) m += s.mag[k + size_t(j + w) - size_t(w)] * s.mag[k + size_t(j + w) - size_t(w)]; worst = std::max(worst, s.mag[k] * s.mag[k] / (m / (2 * w + 1))); } return 10 * std::log10(worst);
}
}
TEST("fx reverb: decay is what it says, dense, and nothing rings") {
  static const char* nm[] = {"room", "hall", "plate", "chamber"};
  for (int t = 0; t < 4; ++t) for (double rt : {.8, 3.}) {
    Rig r("reverb", {{"type", float(t)}, {"decay", float(rt)}, {"lowmul", 1}, {"highmul", 1}, {"early", -48}, {"mix", 100}, {"lowcut", 10}, {"highcut", 20000}, {"pre", 0}}); auto y = r.run(stereo(click(rt * 1.6 + 1.7, 100))); keep(std::string("reverb_") + nm[t] + (rt > 1 ? "_long" : "_short"), y);
    double a = rt60(y[0], 500, 48000), b = rt60(y[0], 2000, 48000), d1 = density(y[0], 100 + 2400), d2 = density(y[0], 100 + 4800); double corr = 0, ea = rms(y[0]), eb = rms(y[1]); for (size_t i = 0; i < y[0].size(); ++i) corr += double(y[0][i]) * y[1][i]; corr /= double(y[0].size()) * ea * eb;
    double q = ring(y[0], 9600, rt, 48000), nz; { auto z = noise(double(y[0].size() - 9600) / 48000, 5); nz = ring(z, 0, 1e9, 48000); }
    printf("  %-8s %.1f s: 500 Hz %.2f s, 2 kHz %.2f s, density %.2f at 50 ms, %.2f at 100 ms, strongest resonance %.1f dB (noise %.1f), left/right alike %.2f\n", nm[t], rt, a, b, d1, d2, q, nz, corr); CHECK_NEAR(a / rt, 1, .12); CHECK_NEAR(b / rt, 1, .12); CHECK(d2 > .85); CHECK(q < nz + 4); CHECK(std::fabs(corr) < .25);
  }
}
TEST("fx reverb: bands fall at their own speed and the level holds") {
  Rig r("reverb", {{"decay", 2}, {"lowmul", 2}, {"highmul", .4f}, {"lowhz", 300}, {"highhz", 3000}, {"early", -48}, {"mix", 100}, {"lowcut", 10}, {"highcut", 20000}}); auto y = r.run(stereo(click(8))); double lo = rt60(y[0], 60, 48000), hi = rt60(y[0], 12000, 48000); printf("  2 s with low x2 and high x0.4: %.2f s at 60 Hz, %.2f s at 12 kHz\n", lo, hi); CHECK_NEAR(lo, 4, .7); CHECK_NEAR(hi, .8, .2);
  for (float d : {.5f, 2.f, 10.f}) for (float s : {50.f, 100.f}) { Rig q("reverb", {{"decay", d}, {"size", s}, {"lowmul", 1}, {"highmul", 1}, {"early", -48}, {"mix", 100}, {"lowcut", 10}, {"highcut", 20000}}); auto in = noise(14, 3); auto in2 = noise(14, 4); auto z = q.run(Audio{in, in2}); double l = rmsDb(z[0], 480000) - rmsDb(in); printf("  decay %.1f size %.0f: wet is %.1f dB against dry\n", double(d), double(s), l); CHECK(std::fabs(l) < 2.5); }
}
