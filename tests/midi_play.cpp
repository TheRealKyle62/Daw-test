#include "core/midi_play.h"
#include "engine/engine.h"
#include "test.h"
#include <chrono>
using namespace daw;
namespace {
struct Got { int64_t t; Event e; }; std::vector<Got> g_got; int64_t g_at = 0; // g_at counts frames since the test began, transport or not
struct Probe2 final : Processor {
  static const ProcInfo& describe() { static const ProcInfo i{"test.midi.count", "Count", "Test", Kind::Instrument, {}, false, ""}; return i; }
  Probe2() : Processor(describe()) {} void prepare(double, int) override {} void process(Block& b) override { for (int k = 0; k < b.midi->n; ++k) g_got.push_back({g_at + b.midi->e[k].frame, b.midi->e[k]}); g_at += b.frames; }
};
REGISTER_PROC(Probe2)
struct Band { Session s; Id synth, a, b; Band() { Track m; m.kind = TrackKind::Master; s.add(m); Track i; i.kind = TrackKind::Instrument; i.inserts.push_back({s.newId(), "test.midi.count"}); synth = s.add(i).id; a = midi(60); b = midi(72); }
  Id midi(int pitch) { Track t; t.kind = TrackKind::Midi; t.out = synth; Clip c; c.id = s.newId(); c.len = 48000; auto d = std::make_shared<MidiData>(); d->notes.push_back({.5, .5, uint8_t(pitch)}); d->ctl.push_back({.25, 0, 7, 0, .5f}); d->ctl.push_back({.5, 0, 7, 0, .25f}); c.midi = d; t.clips().push_back(c); return s.add(t).id; }
  std::string ons() { std::string r; for (auto& e : *trackMidi(s, *s.track(synth))) if (e.e.kind == Event::On) r += std::to_string(e.e.num) + "@" + std::to_string(e.t) + "/" + std::to_string(e.e.ch) + " "; return r; } };
void run(Engine& e, int frames, int bs = 480) { std::vector<float> L(size_t(bs), 0.f), R(size_t(bs), 0.f); float* p[] = {L.data(), R.data()}; for (int k = 0; k < frames; k += bs) e.process(nullptr, 0, p, 2, bs); }
}
TEST("midi: MIDI tracks reach their instrument, with mute, solo, delay and channel") {
  Band x; CHECK(x.ons() == "60@12000/0 72@12000/0 "); x.s.edit(x.a)->mute = true; CHECK(x.ons() == "72@12000/0 "); x.s.edit(x.a)->mute = false; x.s.edit(x.a)->solo = true; CHECK(x.ons() == "60@12000/0 "); x.s.edit(x.synth)->solo = true; CHECK(x.ons() == "60@12000/0 72@12000/0 ");
  x.s.edit(x.a)->delay = -77; setMidiOut(*x.s.edit(x.b), {"", 5}); CHECK(x.ons() == "60@11923/0 72@12000/5 "); CHECK(liveTarget(x.s, *x.s.track(x.a)) == x.synth); CHECK(midiSilent(x.s, *x.s.track(x.b)) && !midiSilent(x.s, *x.s.track(x.a)));
  auto e1 = trackMidi(x.s, *x.s.track(x.synth)); x.s.edit(x.synth)->volDb = -3; CHECK(trackMidi(x.s, *x.s.track(x.synth)) == e1); // a fader move does not work the notes out again
  int cc = -1, on = -1; for (size_t k = 0; k < e1->size(); ++k) { if ((*e1)[k].t == 12000 && (*e1)[k].e.kind == Event::CC) cc = int(k); if ((*e1)[k].t == 12000 && (*e1)[k].e.kind == Event::On) on = int(k); } CHECK(cc >= 0 && cc < on); // controllers before the note they shape
}
TEST("midi: live notes keep their place inside the device's request, and starting midway restores controllers") {
  Band x; MediaPool pool; Engine e(pool, 0); e.setSession(std::make_shared<Session>(x.s)); g_got.clear(); g_at = 0; run(e, 480);
  for (int f : {0, 127, 128, 300, 479}) e.midi(x.synth, {f, Event::On, 0, uint8_t(f % 100), 1}); run(e, 960); std::string s; for (auto& g : g_got) s += std::to_string(g.t - 480) + " "; CHECK(s == "0 127 128 300 479 ");
  g_got.clear(); e.locate(13000); e.play(); run(e, 960); CHECK(!g_got.empty() && g_got[0].e.kind == Event::CC && g_got[0].e.num == 7 && g_got[0].e.v == .25f); CHECK(g_got.size() == 1);
}
TEST("midi: events turn into messages and back") {
  for (int st = 0x80; st < 0xF0; ++st) for (int a = 0; a < 128; a += 9) for (int b = 1; b < 128; b += 7) { uint8_t in[3] = {uint8_t(st), uint8_t(a), uint8_t(b)}, out[3]; Event e; CHECK(midiParse(in, 3, e)); int n = midiBytes(e, out); bool same = n == ((st & 0xE0) == 0xC0 ? 2 : 3) && out[0] == in[0] && out[1] == in[1] && (n < 3 || out[2] == in[2]); if (!same) { CHECK(same); return; } }
}
TEST("midi: working out 50,000 notes") {
  Session s; Track t; t.kind = TrackKind::Instrument; Clip c; c.id = 1; c.len = int64_t(1) << 40; auto d = std::make_shared<MidiData>(); for (int k = 0; k < 50000; ++k) d->notes.push_back({k * .125, .2, uint8_t(30 + k % 70)}); c.midi = d; t.clips().push_back(c); Id id = s.add(t).id;
  auto t0 = std::chrono::steady_clock::now(); auto v = trackMidi(s, *s.track(id)); double a = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); t0 = std::chrono::steady_clock::now(); trackMidi(s, *s.track(id)); double b = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); printf("  first time %.1f ms, afterwards %.4f ms\n", a, b); CHECK(v->size() == 100000 && a < 100 && b < .5);
}
