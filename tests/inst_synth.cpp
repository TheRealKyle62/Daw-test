#include "fx_rig.h"
using namespace rig;
namespace {
std::map<std::string, float> bare(std::map<std::string, float> m = {}) { std::map<std::string, float> p{{"filter", 6}, {"drift", 0}, {"amps", 100}, {"ampa", 1}, {"velo", 0}, {"free", 0}, {"o1level", 100}}; for (auto& [k, v] : m) p[k] = v; return p; }
double keyHz(double k) { return 440 * std::exp2((k - 69) / 12); }
}
TEST("inst sub: every wave is in tune and does not fold") {
  static const char* nm[] = {"saw", "pulse", "triangle", "sine"};
  for (int w = 0; w < 4; ++w) for (int key : {36, 69, 96, 108}) { Rig r("synth.sub", bare({{"o1wave", float(w)}, {"o1pw", 37}})); r.note(0, 3, key); auto y = r.run(2.); double f = loudestHz(y[0], 48000, 12000, keyHz(key) * .5, keyHz(key) * 1.5), cents = 1200 * std::log2(f / keyHz(key)), j = junkDb(y[0], keyHz(key), 48000, 12000), j2 = junkDb(y[0], keyHz(key), 48000, 12000, 10000); if (key >= 96) printf("  %-8s key %d: %+.2f cents, folded tones %.0f dB below 20 kHz, %.0f dB below 10 kHz\n", nm[w], key, cents, j, j2); CHECK(std::fabs(cents) < .3); CHECK(j < -65); CHECK(j2 < -80); }
  Rig r("synth.sub", bare({{"sync", 1}, {"o1semi", 7}, {"o2oct", 0}, {"o2fine", 0}})); r.note(0, 3, 93); auto y = r.run(2.); double j = junkDb(y[0], keyHz(93), 48000, 12000, 15000); printf("  hard sync at 1760 Hz: folded tones %.0f dB\n", j); CHECK(j < -60);
  Rig s("synth.sub", bare()); s.note(0, 3, 45); auto z = s.run(2.); double a = tone(z[0], keyHz(45), 48000, 24000), h100 = tone(z[0], keyHz(45) * 100, 48000, 24000), h170 = tone(z[0], keyHz(45) * 170, 48000, 24000); printf("  saw partials: number 100 is %.2f dB from exact, number 170 %.2f dB\n", db(h100 / a) + 40, db(h170 / a) + db(170)); CHECK_NEAR(db(h100 / a), -40, .3); CHECK_NEAR(db(h170 / a), -db(170), .7);
}
TEST("inst sub: envelope, start time, voices and silence") {
  Rig r("synth.sub", bare({{"o1wave", 3}, {"ampa", 100}, {"ampd", 1}, {"amps", 100}, {"ampr", 300}})); r.note(.1, .5, 81); auto y = r.run(2.); size_t lat = size_t(r.p->latency()), first = 0; while (std::fabs(y[0][first]) < 1e-6f) ++first; printf("  note asked for at 4800 is heard from %zu, %zu of it delay it reports\n", first, lat); CHECK(int(first) - int(lat) >= 4795 && int(first) - int(lat) < 4805);
  double full = peak(y[0], 20000, 28000), at = 0; for (size_t i = 4800; i < 20000; ++i) if (std::fabs(y[0][i]) > full * .97) { at = double(i - lat) / 48000 - .1; break; } printf("  100 ms attack arrives after %.0f ms\n", at * 1000); CHECK_NEAR(at, .1, .012); CHECK(rmsDb(y[0], 28800 + 14400 + 500, 28800 + 15400) - rmsDb(y[0], 20000, 28000) < -45); CHECK(peak(y[0], 60000) < 1e-9);
  Rig v("synth.sub", bare({{"voices", 4}, {"o1wave", 3}})); for (int k = 0; k < 6; ++k) v.note(.05 * k, 2, 60 + 4 * k); auto z = v.run(1.); int n = 0; for (int k = 0; k < 6; ++k) n += tone(z[0], keyHz(60 + 4 * k), 48000, 24000) > .003; printf("  six notes on four voices: %d sound\n", n); CHECK(n == 4);
  Rig p("synth.sub", bare()); p.event(0, {0, Event::CC, 0, 64, 1}).note(.01, .1, 60).event(.5, {0, Event::CC, 0, 64, 0}); auto q = p.run(1.5); CHECK(rmsDb(q[0], 15000, 20000) > -40); CHECK(peak(q[0], 60000) < 1e-9);
}
TEST("inst sub: starting, stealing and stopping notes does not click") {
  Rig r("synth.sub", bare({{"o1wave", 3}, {"voices", 3}, {"free", 1}, {"ampr", 60}, {"ampa", 5}})); std::mt19937 g(4); for (int k = 0; k < 40; ++k) r.note(k * .05, .04 + double(g() % 100) / 300, 40 + int(g() % 12)); auto y = r.run(3.); std::vector<float> h = y[0]; fxu::Svf s[2]; auto c = fxu::SvfK::make(8000.f / 48000, .7f); for (auto& x : h) x = s[1].high(s[0].high(x, c), c); printf("  forty sine notes on three voices, above 8 kHz: %.0f dB under the notes\n", db(peak(h) / peak(y[0]))); CHECK(db(peak(h) / peak(y[0])) < -55);
}
TEST("inst sub: filter, glide, bends and expression") {
  for (int t : {0, 1}) { Rig r("synth.sub", bare({{"filter", float(t)}, {"cutoff", 1000}, {"res", 0}, {"ftrack", 0}, {"o1wave", 0}})); Rig o("synth.sub", bare()); r.note(0, 3, 45); o.note(0, 3, 45); auto a = r.run(2.), b = o.run(2.); auto g = [&](double h) { return db(tone(a[0], 110 * h, 48000, 24000) / tone(b[0], 110 * h, 48000, 24000)) - db(tone(a[0], 110, 48000, 24000) / tone(b[0], 110, 48000, 24000)); }; double s = g(72) - g(36); printf("  filter %d: %.1f dB at the cutoff, %.1f dB an octave higher up\n", t, g(9.0909), s); CHECK_NEAR(s, t ? -12 : -24, 2); }
  Rig w("synth.sub", bare({{"o1level", 0}, {"noise", 1}, {"filter", 0}, {"cutoff", 1000}, {"res", 100}, {"ftrack", 0}})); w.note(0, 3, 60); auto z = w.run(2.); double f = loudestHz(z[0], 48000, 24000); printf("  full resonance sings at %.0f Hz for a cutoff of 1000\n", f); CHECK_NEAR(f, 1000, 25);
  Rig b("synth.sub", bare({{"o1wave", 3}})); b.note(0, 3, 69).event(.2, {0, Event::Bend, 0, 0, 1}); auto y = b.run(2.); CHECK_NEAR(1200 * std::log2(loudestHz(y[0], 48000, 24000) / 440), 200, .5);
  Rig m("synth.sub", bare({{"o1wave", 3}, {"mpe", 1}})); m.note(0, 3, 60, .8f, 1).note(0, 3, 72, .8f, 2).event(.1, {0, Event::Bend, 1, 0, .25f}); auto e = m.run(2.); CHECK(tone(e[0], keyHz(72), 48000, 24000) > .01); CHECK(tone(e[0], keyHz(60), 48000, 24000) < .001); // key 60 bent up twelve, on its own, to meet 72
  Rig l("synth.sub", bare({{"o1wave", 3}})); l.loopB = 48000; l.ev.push_back({100, {0, Event::On, 0, 60, .8f}}); auto lp = l.run(3.); CHECK(peak(lp[0], 80000) < 1e-9); // its end lies past the loop, so the loop lets it go
}
TEST("inst: presets make sensible sound") {
  for (auto* t : {"synth.sub", "synth.fm", "synth.wave", "synth.grain", "keys.ep", "keys.organ", "drums", "sampler"}) { if (!ProcRegistry::get().find(t)) continue; for (auto& p : presetsFor(t)) { Rig r(t, p.params); r.state = p.state; for (int k = 0; k < 4; ++k) r.note(.02, 2.5, std::string(t) == "drums" ? 36 + k : 48 + 4 * k + (k > 1) * 1, .8f); auto y = r.run(4.); keep(std::string(t) + "_" + p.name, y); double pk = db(std::max(peak(y[0]), peak(y[1]))); if (pk > 0 || pk < -30) { ++g_fails; printf("  FAIL %s, %s: peak %.1f dB\n", t, p.name.c_str(), pk); } } }
}
