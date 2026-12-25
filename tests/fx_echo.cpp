#include "fx_rig.h"
using namespace rig;
TEST("fx delay: repeats land on the sample at the right level") {
  Rig r("delay", {{"sync", 0}, {"timel", 250}, {"feedback", 50}, {"mix", 100}, {"lowcut", 10}, {"highcut", 20000}}); auto y = r.run(stereo(click(2, 1000, 48000, .5f))); for (int k = 1; k <= 3; ++k) { size_t at = 1000 + size_t(k) * 12000, best = at - 50; for (size_t i = at - 50; i < at + 50; ++i) if (std::fabs(y[0][i]) > std::fabs(y[0][best])) best = i; printf("  echo %d at %+d samples\n", k, int(best) - int(at)); CHECK(std::abs(int(best) - int(at)) <= k); CHECK(peak(y[0], 0, 12900) < 1e-6); }
  Rig s("delay", {{"divl", fxu::Div8d}, {"mix", 100}, {"feedback", 0}}); s.bpm = 90; auto z = s.run(stereo(click(1))); CHECK(peak(z[0], 0, 23990) < 1e-6 && peak(z[0], 24000, 24010) > .3);
  auto tail = Rig("delay", {{"feedback", 110}, {"sync", 0}, {"timel", 40}, {"mix", 100}}).run(stereo(noise(20, 2))); CHECK(sane(tail, 2)); // more than 100% feedback stays bounded
  Audio in(2, std::vector<float>(48000, 0.f)); in[0][0] = 1; auto p = Rig("delay", {{"pingpong", 1}, {"sync", 0}, {"timel", 100}, {"feedback", 80}, {"mix", 100}}).run(in); CHECK(peak(p[0], 4700, 4900) > 10 * peak(p[1], 4700, 4900)); CHECK(peak(p[1], 9500, 9700) > 10 * peak(p[0], 9500, 9700));
}
TEST("fx tape: heads sit where they are put, and the loop is bounded") {
  Rig r("tape", {{"time", 400}, {"level1", 0}, {"place1", 25}, {"level2", -96}, {"level4", 0}, {"feedback", 0}, {"wow", 0}, {"flutter", 0}, {"mix", 100}, {"drive", 0}}); auto y = r.run(stereo(click(1, 0, 48000, .5f))); auto big = [&](size_t a, size_t z) { size_t b = a; for (size_t i = a; i < z; ++i) if (std::fabs(y[0][i]) > std::fabs(y[0][b])) b = i; return b; }; CHECK(std::abs(int(big(3000, 9000)) - 4800) < 16); CHECK(std::abs(int(big(12000, 30000)) - 19200) < 16);
  CHECK(sane(Rig("tape", {{"feedback", 110}, {"drive", 24}, {"level1", 6}, {"level2", 6}, {"level3", 6}, {"level4", 6}, {"mix", 100}}).run(stereo(noise(15, 2))), 40));
}
TEST("fx drive: folding, level and latency") {
  static const char* nm[] = {"soft", "warm", "tape", "crunch", "hard", "fuzz", "fold", "rectify"};
  for (int k = 0; k < 8; ++k) { double worst = -999; for (double hz : {1234.5, 5010.7}) { Rig r("drive", {{"curve", float(k)}, {"drive", 24}}); auto y = r.run(stereo(sine(1.6, hz))); double base = k == 7 ? hz : hz; worst = std::max(worst, junkDb(y[0], base, 48000, 6000)); } printf("  %-8s at +24 dB: folded tones at worst %.0f dB below the loudest partial\n", nm[k], -worst); CHECK(worst < -60); }
  Rig r("drive", {{"drive", 0}, {"curve", 0}, {"auto", 0}}); auto in = sine(.5, 9000, 48000, .001f); auto y = r.run(stereo(in)); CHECK(diff(y[0], in, 6000, size_t(r.p->latency())) < 5e-6); printf("  a quiet tone nulls to %.0f dB, %d samples late\n", db(diff(y[0], in, 6000, size_t(r.p->latency())) / .001), r.p->latency());
}
TEST("fx crush: levels and rate") {
  auto y = Rig("crush", {{"bits", 3}, {"rate", 48000}}).run(stereo(sine(.2, 100, 48000, .9f))); std::map<float, int> v; for (float x : y[0]) v[std::round(x * 1000)]++; printf("  3 bits give %zu levels\n", v.size()); CHECK(v.size() >= 7 && v.size() <= 9);
  auto z = Rig("crush", {{"bits", 24}, {"rate", 8000}}).run(stereo(sine(1.6, 1000))); double img = db(tone(z[0], 7000, 48000, 5000) / tone(z[0], 1000, 48000, 5000)), want = db(1. / 7); printf("  8 kHz: image at 7 kHz %.1f dB, theory %.1f, other tones %.0f dB\n", img, want, junkDb(z[0], 1000, 48000, 5000)); CHECK_NEAR(img, want, 1.5); CHECK(junkDb(z[0], 1000, 48000, 5000) < -60);
}
