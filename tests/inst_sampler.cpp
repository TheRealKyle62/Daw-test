#include "fx_rig.h"
#include "inst/sampler.h"
#include "io/audio_file.h"
#include <filesystem>
#include <fstream>
#include <thread>
using namespace rig; using namespace daw::inst;
namespace {
std::map<std::string, PcmPtr> g_pcm;
void hook() { static bool once = [] { setSampleHook([](const std::string& r, SampleFacts&, std::string*) -> PcmPtr { auto it = g_pcm.find(r); return it == g_pcm.end() ? nullptr : it->second; }); return true; }(); (void)once; }
Zone zone(const std::string& ref, int root = 60) { Zone z; z.ref = ref; z.root = root; return z; }
std::map<std::string, float> flat() { return {{"velo", 0}, {"volume", 0}, {"ampa", .4f}}; }
}
TEST("inst sampler: pitch, clean transposing, and stereo") {
  hook(); g_pcm["media:1"] = makePcm(sine(4, 1000, 44100), 1, 44100);
  for (int key : {48, 60, 67, 84, 96}) { Rig r("sampler", flat()); r.state = zonesToJson({zone("media:1")}); r.note(0, 3, key); auto y = r.run(.6); double want = 1000 * std::exp2((key - 60) / 12.), f = loudestHz(y[0], 48000, 2000, 100, 23000, 16384); double j = junkDb(y[0], want, 48000, 2000, 20000, 16384); printf("  key %d: %.2f Hz, wanted %.2f, everything else %.0f dB, level %.2f\n", key, f, want, j, db(tone(y[0], want, 48000, 2000) / .5)); CHECK_NEAR(1200 * std::log2(f / want), 0, .5); CHECK(j < -80); CHECK_NEAR(db(tone(y[0], want, 48000, 2000) / .5), 0, .6); }
  g_pcm["media:2"] = makePcm(sine(2, 9000, 48000), 1, 48000); Rig u("sampler", flat()); u.state = zonesToJson({zone("media:2")}); u.note(0, 3, 79); auto z = u.run(.5); printf("  9 kHz played 19 up would be 27 kHz: %.0f dB is left\n", db(peak(z[0], 2000) / .5)); CHECK(db(peak(z[0], 2000) / .5) < -50); // must not fold
}
TEST("inst sampler: loops have no seam") {
  hook(); g_pcm["media:3"] = makePcm(sine(1, 441, 48000), 1, 48000); auto z = zone("media:3"); z.loop = true; z.loopA = 10000; z.loopB = 40007; z.fade = 4000; Rig r("sampler", flat()); r.state = zonesToJson({z}); r.note(0, 5, 60); auto y = r.run(4.); auto h = y[0]; fxu::Svf s[2]; auto c = fxu::SvfK::make(6000.f / 48000, .7f); for (auto& x : h) x = s[1].high(s[0].high(x, c), c); printf("  above 6 kHz across five passes: %.0f dB, quietest moment %.1f dB\n", db(peak(h, 3000) / .5), rmsDb(y[0], 100000, 100500) + 9); CHECK(db(peak(h, 3000) / .5) < -70); CHECK(rms(y[0], 180000, 190000) > .1);
}
TEST("inst sampler: layers, round robin, chance, release and choke") {
  hook(); for (int k = 0; k < 4; ++k) g_pcm["t" + std::to_string(k)] = makePcm(sine(3, 500 * (k + 1), 48000), 1, 48000); auto t = [&](const Audio& y, int k, double a, double z) { return tone(y[0], 500 * (k + 1), 48000, size_t(a * 48000), size_t(z * 48000)) > .05; };
  auto a = zone("t0"), b = zone("t1"); a.hiVel = 64; b.loVel = 65; Rig r("sampler", flat()); r.state = zonesToJson({a, b}); r.note(0, .3, 60, .3f).note(.6, .3, 60, .9f); auto y = r.run(1.2); CHECK(t(y, 0, .1, .25) && !t(y, 1, .1, .25) && t(y, 1, .7, .85) && !t(y, 0, .7, .85));
  a = zone("t0"); b = zone("t1"); a.seqLen = b.seqLen = 2; b.seqPos = 2; Rig q("sampler", flat()); q.state = zonesToJson({a, b}); for (int k = 0; k < 4; ++k) q.note(.4 * k, .2, 60); y = q.run(1.8); for (int k = 0; k < 4; ++k) CHECK(t(y, k % 2, .4 * k + .05, .4 * k + .18) && !t(y, 1 - k % 2, .4 * k + .05, .4 * k + .18));
  a = zone("t0"); b = zone("t2"); b.onRelease = b.oneShot = true; Rig e("sampler", flat()); e.state = zonesToJson({a, b}); e.note(0, .5, 60); y = e.run(1.5); CHECK(!t(y, 2, .1, .4) && t(y, 2, .8, 1.2) && !t(y, 0, .8, 1.2));
  a = zone("t0"); b = zone("t3"); a.loKey = a.hiKey = 60; b.loKey = b.hiKey = b.root = 62; a.oneShot = b.oneShot = true; a.offBy = 5; b.group = 5; Rig c("sampler", flat()); c.state = zonesToJson({a, b}); c.note(0, .1, 60).note(.5, .1, 62); y = c.run(1.2); CHECK(t(y, 0, .2, .45) && !t(y, 0, .6, 1.) && t(y, 3, .6, 1.));
}
TEST("inst sampler: new samples swap in while it plays") {
  hook(); g_pcm["media:9"] = makePcm(sine(1, 700, 48000), 1, 48000); Rig r("sampler", flat()); r.state = zonesToJson({zone("media:9")}); r.make(); std::atomic<bool> stop{false}; std::atomic<int> bad{0}, loud{0}; auto* p = r.p.get();
  std::thread au([&] { float l[128], q[128]; float* c[2] = {l, q}; EventList ev; Transport t; t.playing = true; int n = 0; while (!stop) { std::memset(l, 0, sizeof l); std::memset(q, 0, sizeof q); ev.clear(); if (n % 7 == 0) ev.add({3, Event::On, 0, uint8_t(48 + n % 30), .8f}); if (n % 11 == 0) ev.add({9, Event::Off, 0, uint8_t(48 + (n + 40) % 30), .8f}); t.pos = 128 * int64_t(n++); Block b{c, 2, 128, nullptr, 0, &ev, &t}; p->process(b); for (float x : l) { if (!(std::fabs(x) < 40)) ++bad; if (x) ++loud; } } });
  for (int k = 0; k < 400; ++k) { auto z = zone("media:9"); z.tune = float(k); z.loop = k % 2; z.loopA = 100; z.loopB = 20000 + k; p->loadState(zonesToJson(std::vector<Zone>(size_t(1 + k % 5), z))); if (k % 20 == 0) std::this_thread::sleep_for(std::chrono::milliseconds(3)); } std::this_thread::sleep_for(std::chrono::milliseconds(50)); stop = true; au.join(); CHECK(bad == 0); CHECK(loud > 0);
}
TEST("inst sampler: SFZ import and its report") {
  hook(); std::string dir = "/tmp/daw_sfz"; std::filesystem::create_directories(dir + "/samples"); auto v = sine(.2, 440); writeFloatWav(dir + "/samples/piano c4.wav", v.data(), 1, int64_t(v.size()), 48000); writeFloatWav(dir + "/samples/hit.wav", v.data(), 1, int64_t(v.size()), 48000); { std::ofstream f(dir + "/part.sfz"); f << "<region> sample=samples\\hit.wav key=c#2 loop_mode=one_shot group=1 off_by=2\n"; }
  std::string text = "// comment\n<control> default_path=samples/ \n#define $R 60\n<global> ampeg_release=0.5 cutoff=2000 fil_type=lpf_2p\n<group> lovel=1 hivel=64 egg_timer=3\n<region> sample=piano c4.wav lokey=48 hikey=b4 pitch_keycenter=$R tune=-7 volume=-3 /* block\n comment */\n<region> sample=missing.wav key=70\n<group>\n<region>sample=piano c4.wav lokey=72 transpose=12 loop_start=10 loop_end=999 egg_timer=1 effect1=20\n<control> default_path=\n#include \"part.sfz\"\n"; { std::ofstream f(dir + "/a.sfz"); f << text; }
  std::vector<Zone> z; std::map<std::string, float> p; SfzReport rep; std::string e; CHECK(importSfz(dir + "/a.sfz", z, p, rep, &e)); CHECK(z.size() == 3); if (z.size() == 3) { CHECK(z[0].loKey == 48 && z[0].hiKey == 71 && z[0].root == 60 && z[0].tune == -7 && z[0].gainDb == -3 && z[0].hiVel == 64 && z[0].ownEnv && z[0].r == 500); CHECK(z[1].loKey == 72 && z[1].tune == 1200 && z[1].loop && z[1].loopA == 10 && z[1].loopB == 1000 && z[1].hiVel == 127); CHECK(z[2].loKey == 37 && z[2].hiKey == 37 && z[2].oneShot && z[2].offBy == 2); }
  CHECK(p["cutoff"] == 2000 && p["filter"] == 1); CHECK(rep.ignored["egg_timer"] == 3 && rep.ignored["effect1"] == 1); CHECK(rep.missing.size() == 1 && rep.missing[0] == "samples/missing.wav"); CHECK(rep.text().find("egg_timer (3 times)") != std::string::npos);
  std::mt19937 g(7); for (int k = 0; k < 3000; ++k) { std::string t = text.substr(0, g() % text.size()); for (int j = 0; j < int(g() % 6) && !t.empty(); ++j) t[g() % t.size()] = char(g()); std::vector<Zone> a; std::map<std::string, float> b; SfzReport c; parseSfz(t, "", a, b, c); } CHECK(keyFromText("c4") == 60 && keyFromText("Bb3") == 58 && keyFromText("61") == 61 && keyFromText("h2") == -1 && keyFromText("") == -1 && keyFromText("c-1") == 0); auto r = zonesFromJson(zonesToJson(z)); CHECK(r == z);
}
TEST("inst sampler: slices fall on the hits") {
  Rig d("drums", {{"velo", 0}}); double at[] = {0, .25, .5, .625, .75, 1, 1.2, 1.5}; int key[] = {36, 42, 38, 42, 36, 38, 45, 39}; for (int k = 0; k < 8; ++k) d.note(at[k], .05, key[k]); auto y = d.run(2.); std::vector<float> v; for (size_t i = 0; i < y[0].size(); ++i) { v.push_back(y[0][i]); v.push_back(y[1][i]); } auto p = makePcm(v, 2, 48000); auto s = findSlices(*p, .7f); printf("  found:"); for (auto x : s) printf(" %.4f", double(x) / 48000); printf("\n"); CHECK(s.size() == 8); double worst = 0; for (size_t k = 0; k < std::min<size_t>(8, s.size()); ++k) worst = std::max(worst, std::fabs(double(s[k]) / 48000 - at[k])); printf("  furthest from the hit: %.2f ms\n", worst * 1000); CHECK(worst < .004); auto z = zonesFromSlices("x", s, p->frames); CHECK(z.size() == 8 && z[3].loKey == 39 && z[3].end == z[4].start); CHECK(evenSlices(1000, 4)[3] == 750);
}
TEST("inst drums: pads, choke groups and outputs") {
  Rig r("drums", {{"p3out", 1}}, 48000, 4); r.note(0, .1, 36).note(.5, .1, 38); auto y = r.run(1.); CHECK(peak(y[0], 0, 9600) > .05 && peak(y[2], 0, 9600) == 0); CHECK(peak(y[2], 24000, 34000) > .05); Rig s("drums", {{"p3out", 3}}); s.note(0, .1, 38); auto z = s.run(.3); CHECK(peak(z[0]) > .05); // a pair the track does not have falls back to the first
  Rig c("drums"); c.note(0, .1, 46).note(.2, .1, 42); auto o = c.run(1.); Rig q("drums"); q.note(0, .1, 46); auto p = q.run(1.); CHECK(rmsDb(o[0], 16000, 20000) < rmsDb(p[0], 16000, 20000) - 12); // closed hat stops the open one
  Rig k("drums", {{"p1model", 1}, {"p1snap", 0}, {"velo", 0}, {"punch", 0}}); k.note(.1, .1, 36); auto w = k.run(1.); size_t first = 0; while (std::fabs(w[0][first]) < 1e-5f) ++first; CHECK(first >= 4800 && first < 4805); printf("  the kick settles at %.1f Hz\n", loudestHz(w[0], 48000, 12000, 20, 200, 16384)); CHECK_NEAR(loudestHz(w[0], 48000, 12000, 20, 200, 16384), 48, 3);
}
TEST("inst sampler: speed with sixteen stereo voices") { Rig r("sampler"); for (auto& p : presetsFor("sampler")) if (p.name == "Bells") r.state = p.state; for (int k = 0; k < 16; ++k) r.note(.01 * k, 9, 40 + 3 * k); r.make(); r.run(.01); double s = speed([&] { r.run(4.); }, 4); printf("  %.0fx real time\n", s); CHECK(s > 20); }
