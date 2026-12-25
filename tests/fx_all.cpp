// Promises every creative effect, instrument and MIDI effect has to keep, whatever its settings.
#include "fx_rig.h"
#include <cstdlib>
#include <set>
using namespace rig;
namespace {
const std::vector<std::string> kFx{"reverb", "convolve", "delay", "tape", "shimmer", "drive", "crush", "chorus", "flanger", "phaser", "tremolo", "autopan", "ringmod", "freqshift", "pitch", "vocoder", "grains", "doppler"};
const std::vector<std::string> kInst{"synth.sub", "synth.fm", "synth.wave", "synth.grain", "keys.ep", "keys.organ", "drums", "sampler"};
const std::vector<std::string> kMidi{"midi.arp", "midi.chord", "midi.scale", "midi.human", "midi.repeat"};
std::vector<std::string> there(std::initializer_list<const std::vector<std::string>*> l) { std::vector<std::string> o; const char* only = getenv("DAW_TYPE"); for (auto* v : l) for (auto& t : *v) if (ProcRegistry::get().find(t) && (!only || t == only)) o.push_back(t); return o; }
const std::set<std::string> kRough{"crush bits", "crush rate", "synth.grain pitchvar"}; // the rough edge is the effect, or the next grains are random anyway
void randomise(Rig& r, std::mt19937& g) { auto* i = ProcRegistry::get().find(r.type); std::uniform_real_distribution<float> u(0, 1); for (auto& p : i->params) { float x = u(g); r.params[p.id] = x < .08f ? p.min : x > .92f ? p.max : p.scale == Scale::Log && p.min > 0 ? p.min * std::pow(p.max / p.min, u(g)) : p.scale == Scale::Toggle || p.scale == Scale::Choice || p.scale == Scale::Int ? std::round(p.min + (p.max - p.min) * u(g)) : p.min + (p.max - p.min) * u(g); } }
void someNotes(Rig& r, std::mt19937& g, double sec) { for (int k = 0; k < int(sec * 12) + 1; ++k) r.note(double(g() % 1000) / 1000 * sec, .02 + double(g() % 100) / 250, 24 + int(g() % 72), .2f + float(g() % 80) / 100, int(g() % 3)); r.event(sec * .3, {0, Event::Bend, 0, 0, .7f}); r.event(sec * .5, {0, Event::CC, 0, 1, .8f}); r.event(sec * .6, {0, Event::CC, 0, 64, 1}); r.event(sec * .8, {0, Event::CC, 0, 64, 0}); r.event(sec * .7, {0, Event::Pressure, 0, 0, .5f}); }
}
TEST("fx all: every type is there with help, sane parameters and presets") {
  for (auto* l : {&kFx, &kInst, &kMidi}) for (auto& t : *l) {
    auto* i = ProcRegistry::get().find(t); if (!i) { if (getenv("DAW_COMPLETE")) ++g_fails; printf("  not built yet: %s\n", t.c_str()); continue; }
    CHECK(!i->name.empty() && !i->help.empty() && !i->category.empty()); CHECK(i->kind == (l == &kFx ? Kind::Effect : l == &kInst ? Kind::Instrument : Kind::MidiEffect)); std::map<std::string, int> ids;
    for (auto& p : i->params) { bool ok = p.min < p.max && p.def >= p.min && p.def <= p.max && !p.name.empty() && !p.id.empty() && !ids[p.id]++ && (p.scale != Scale::Choice || int(p.choices.size()) == int(p.max) + 1) && (p.scale != Scale::Log || p.min > 0); if (!ok) { ++g_fails; printf("  FAIL %s: parameter %s\n", t.c_str(), p.id.c_str()); } }
    auto ps = presetsFor(t); size_t want = t == "synth.sub" ? 30 : 6; if (ps.size() < want) { ++g_fails; printf("  FAIL %s has %zu presets\n", t.c_str(), ps.size()); } std::map<std::string, int> names;
    for (auto& p : ps) { if (names[p.name]++ || p.tags.empty()) { ++g_fails; printf("  FAIL %s preset %s: name used twice or no tags\n", t.c_str(), p.name.c_str()); } for (auto& [k, v] : p.params) { const ParamInfo* q = nullptr; for (auto& x : i->params) if (x.id == k) q = &x; if (!q || v < q->min || v > q->max) { ++g_fails; printf("  FAIL %s preset %s: %s = %g\n", t.c_str(), p.name.c_str(), k.c_str(), double(v)); } } }
  }
}
TEST("fx all: the same sound however the audio is cut up") {
  for (auto& t : there({&kFx, &kInst})) { double worst = 0; std::string at;
    for (int k = 0; k < 6; ++k) { std::mt19937 g(unsigned(k) * 77 + 5); Rig a(t); if (k) randomise(a, g); a.side = stereo(noise(1.2, 9)); std::mt19937 h(3); someNotes(a, h, 1); auto in = stereo(noise(1.2, 4)); for (int i = 0; i < 30000; ++i) in[0][size_t(i + 9000)] += .3f * float(std::sin(i * .05)); Rig b(t, a.params); b.side = a.side; b.ev = a.ev; b.cuts = {1, 7, 128, 33, 64, 16, 3}; auto x = a.run(in), y = b.run(in); double e = diff(x, y) / std::max(.1, std::max(peak(x[0]), peak(x[1]))); if (e > worst) { worst = e; at = std::to_string(k); } }
    printf("  %-12s %.0f dB\n", t.c_str(), db(worst)); if (worst > 1e-4) { ++g_fails; printf("  FAIL %s run %s\n", t.c_str(), at.c_str()); } }
}
TEST("fx all: nothing breaks at any setting, rate or channel count") {
  for (auto& t : there({&kFx, &kInst, &kMidi})) { std::mt19937 g(11); bool bad = false; for (int k = 0; k < 24 && !bad; ++k) {
    static const double rates[] = {48000, 44100, 88200, 96000, 176400, 192000}; Rig r(t, {}, rates[k % 6], k < 6 ? 2 : 1 + int(g() % 16)); if (k) randomise(r, g); double sec = .25; someNotes(r, g, sec); r.bpm = 20 + double(g() % 300); auto x = noise(sec, unsigned(k), r.rate, k % 5 == 4 ? 30.f : .3f); if (k % 7 == 3) std::fill(x.begin(), x.end(), 1.f); if (k % 7 == 5) std::fill(x.begin(), x.end(), 0.f); Audio in(size_t(r.ch), x); r.side = {x}; r.cuts = {int(1 + g() % 128), int(1 + g() % 128), 128};
    r.each = [&](Processor& p, int64_t) { if (g() % 6 == 0 && !p.info().params.empty()) { size_t q = g() % p.info().params.size(); auto& i = p.info().params[q]; p.set(int(q), i.min + (i.max - i.min) * float(g() % 1001) / 1000); } };
    auto y = r.run(in); if (!sane(y, k % 5 == 4 ? 1e6 : 1e4)) { bad = true; ++g_fails; printf("  FAIL %s run %d, peak %g\n", t.c_str(), k, peak(y[0])); } } }
}
TEST("fx all: starting again forgets everything") {
  for (auto& t : there({&kFx, &kInst})) { Rig r(t); std::mt19937 h(3); someNotes(r, h, .5); auto in = stereo(noise(.6, 4)); auto ev = r.ev; auto a = r.run(in); r.ev.clear(); r.p->reset(); r.done = 0; r.pos = 0; r.started = false; r.ev = ev; auto b = r.run(in); double e = diff(a, b); if (e != 0) { ++g_fails; printf("  FAIL %s differs by %g\n", t.c_str(), e); } }
}
TEST("fx all: mix at zero gives the input back, exactly as late as promised") {
  for (auto& t : there({&kFx})) { auto* i = ProcRegistry::get().find(t); bool has = false; for (auto& p : i->params) has |= p.id == "mix"; if (!has) { printf("  %s has no mix\n", t.c_str()); continue; } Rig r(t, {{"mix", 0}}); auto in = stereo(noise(.8, 2)); in[1] = noise(.8, 3); auto y = r.run(in); double e = diff(y, in, 0, size_t(r.p->latency())); if (e > 1e-6) { ++g_fails; printf("  FAIL %s latency %d, error %.1f dB\n", t.c_str(), r.p->latency(), db(e)); } }
}
// Moves every knob from one end to the other while a low tone plays. A click shows up as a burst above 13 kHz that is not there before or after.
TEST("fx all: moving a knob does not click") {
  auto high = [](const std::vector<float>& x) { std::vector<float> y(x); for (int k = 0; k < 2; ++k) { fxu::Svf s; auto c = fxu::SvfK::make(13000.f / 48000, k ? .54f : 1.3f); for (auto& v : y) v = s.high(v, c); } return y; };
  for (auto& t : there({&kFx, &kInst})) { auto* i = ProcRegistry::get().find(t); std::string list; for (auto& p : i->params) for (int up = 0; up < 2; ++up) {
    if (kRough.count(t + " " + p.id)) continue;
    Rig r(t); r.params["mix"] = 100; if (r.type.empty()) continue; bool has = false; for (auto& q : i->params) has |= q.id == "mix"; if (!has) r.params.erase("mix"); r.params[p.id] = up ? p.min : p.max; for (int k : {50, 57}) r.note(0, 3, k, .7f); int64_t at = 48000 * 3 / 4 / 128 * 128; r.each = [&](Processor& q, int64_t n) { if (n == at) q.set(q.find(p.id), up ? p.max : p.min); };
    Audio in = i->kind == Kind::Effect ? stereo(sine(1.2, 220, 48000, .35f)) : Audio(2, std::vector<float>(57600, 0.f)); r.side = stereo(sine(1.2, 130, 48000, .3f)); auto y = r.run(in); for (auto& c : y) { auto h = high(c); double b = std::max(peak(h, 24000, size_t(at)), peak(h, 50000, 57000)), m = peak(h, size_t(at), 50000); if (m > 1.6 * b + 2e-3 * std::max(1., peak(c) / .5)) { char s[96]; snprintf(s, sizeof s, " %s %s %.0f dB (was %.0f)", p.id.c_str(), up ? "up" : "down", db(m), db(b)); list += s; break; } } }
    if (!list.empty()) { ++g_fails; printf("  FAIL %s:%s\n", t.c_str(), list.c_str()); } }
}
TEST("fx all: speed") {
  printf("  times faster than real time, stereo 48 kHz, one core; instruments hold 16 voices\n");
  for (auto& t : there({&kFx, &kInst})) { Rig r(t); bool inst = ProcRegistry::get().find(t)->kind == Kind::Instrument; if (inst) for (int k = 0; k < 16; ++k) r.note(.01 * k, 20, 36 + 3 * k); r.side = stereo(noise(10, 9)); auto in = inst ? stereo(std::vector<float>(480000, 0.f)) : stereo(noise(10, 4)); r.make(); _mm_setcsr(_mm_getcsr() | 0x8040); double s = speed([&] { r.run(in); }, 10); printf("  %-12s %6.0fx\n", t.c_str(), s); CHECK(s > 3); }
}
