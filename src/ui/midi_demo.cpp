// Hidden scenes for looking at the MIDI screens, and for timing them.
#include "app/midi_io.h"
#include "ui/midi_ui.h"
#include <chrono>
#include <cmath>
namespace daw::midi_ui {
static void scene(App& app, bool big) {
  Id a = 0, b = 0, ta = 0; auto s = std::make_shared<Session>(); s->name = "MIDI scene"; s->tempo = std::make_shared<TempoMap>(std::vector<TempoPoint>{{0, 104, false}}, std::vector<MeterPoint>{}, 48000); Track m; m.name = "Master"; m.kind = TrackKind::Master; s->add(m);
  auto track = [&](const char* n, uint32_t col, TrackKind k = TrackKind::Instrument) { Track t; t.name = n; t.kind = k; t.color = col; if (k == TrackKind::Instrument) for (auto* i : ProcRegistry::get().all()) if (i->type == "synth.sub") t.inserts.push_back({s->newId(), i->type, i->name}); return s->add(t).id; };
  auto at = [&](double beat) { return s->tempo->beatsToSamples(beat); }; ta = track("Keys", 0xff5fa8d3); Id tb = track("Bass", 0xffd38a5f), td = track("Drums", 0xff8fbf6a); uint32_t r = 5;
  auto put = [&](Id t, const char* n, double from, double len, std::shared_ptr<MidiData> d, double loop = 0) { sortMidi(*d); Clip c = makeMidiClip(*s, at(from), at(from + len) - at(from), n); c.midi = d; if (loop) c.loopLen = at(from + loop) - at(from); Id id = c.id; s->edit(t)->clips().push_back(c); return id; };
  auto keys = std::make_shared<MidiData>(), bass = std::make_shared<MidiData>(), drums = std::make_shared<MidiData>();
  if (big) { for (int k = 0; k < 50000; ++k) keys->notes.push_back({k * .03, .02 + (midiUniform(r) + 1) * .2, uint8_t(36 + midiRandom(r) % 60), uint8_t(40 + midiRandom(r) % 80)}); a = put(ta, "50,000 notes", 0, 1504, keys); }
  else {
    static const int ch[4][4] = {{60, 63, 67, 70}, {56, 60, 63, 67}, {63, 67, 70, 74}, {58, 62, 65, 69}}; static const int mel[] = {75, 74, 72, 70, 72, 67, 70, 72, 75, 79, 77, 75, 74, 70, 72, 74}; for (int bar = 0; bar < 4; ++bar) { for (int i = 0; i < 4; ++i) { keys->notes.push_back({bar * 4 + i * .015, 1.4, uint8_t(ch[bar][i]), uint8_t(70 + i * 6)}); keys->notes.push_back({bar * 4 + 1.5, .5, uint8_t(ch[bar][i]), uint8_t(56 + i * 5)}); keys->notes.push_back({bar * 4 + 2.5, 1.3, uint8_t(ch[bar][i]), uint8_t(78 + i * 5)}); } for (int i = 0; i < 4; ++i) keys->notes.push_back({bar * 4 + i + (i % 2 ? .5 : 0), i % 2 ? .5 : .9, uint8_t(mel[bar * 4 + i]), uint8_t(84 + (i * 13 + bar * 7) % 40)}); }
    a = put(ta, "Verse chords", 0, 16, keys); { auto& c = s->edit(ta)->clips()[0]; setLaneCurve(c, {0, 1, 0}, {{0, .1f, Shape::SCurve}, {4, .75f, Shape::Linear}, {8, .3f, Shape::Exp}, {14, .95f, Shape::Hold}, {15, .2f, Shape::Linear}}); setLaneCurve(c, {0, 64, 0}, {{0, 1, Shape::Hold}, {3.9, 0, Shape::Hold}, {4, 1, Shape::Hold}, {7.9, 0, Shape::Hold}}); }
    for (int bar = 0; bar < 4; ++bar) for (double b0 : {0., .75, 1.5, 2.5, 3.25}) bass->notes.push_back({bar * 4 + b0, .45, uint8_t(ch[bar][0] - 24 + (b0 == 3.25 ? 7 : 0)), uint8_t(b0 == 0 ? 112 : 88)}); b = put(tb, "Bass line", 0, 16, bass);
    for (int k = 0; k < 16; ++k) { drums->notes.push_back({k * .25, .1, 42, uint8_t(k % 4 == 0 ? 96 : k % 2 ? 48 : 72)}); if (k == 0 || k == 7 || k == 10) drums->notes.push_back({k * .25, .1, 36, 112}); if (k == 4 || k == 12) drums->notes.push_back({k * .25, .1, 38, 105}); if (k == 14) drums->notes.push_back({k * .25, .1, 46, 80, 64, 0, .5f}); } put(td, "Beat", 0, 16, drums, 4);
    setKeyTrack(*s, {{0, 0, 1}}); std::vector<Chord> c; int n = 0; for (const char* t : {"Cm7", "Abmaj7", "Ebmaj7", "Bbmaj7"}) { Chord x; parseChord(t, x); x.beat = 4 * n++; c.push_back(x); } setChordTrack(*s, c);
  }
  app.doc.reset(s); app.sel = {}; app.sel.focusTrack = ta; app.sel.clips = {a}; if (b) app.sel.clips.insert(b); openClip(app, a);
}
static int g_time = 0; static double g_sum = 0, g_worst = 0;
REGISTER_FEATURE(midiDemo) {
  app.add(Command{"midi.demo", "MIDI scene", "", "", [&app] { scene(app, false); app.show("midi.roll"); }});
  app.add(Command{"midi.demoBig", "MIDI scene with 50,000 notes", "", "", [&app] { scene(app, true); app.show("midi.roll"); if (auto* p = app.panel("midi.roll")) { auto draw = p->draw; p->draw = [draw](bool* o) { auto t = std::chrono::steady_clock::now(); draw(o); double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); if (++g_time > 3) { g_sum += ms; g_worst = std::max(g_worst, ms); if (g_time % 20 == 0) { printf("piano roll: %.2f ms a frame, worst %.2f\n", g_sum / (g_time - 3), g_worst); fflush(stdout); } } }; } }});
  app.add(Command{"midi.pick", "Select all notes of the scene", "", "", [&app] { app.run("midi.selectAll"); }});
}
} // namespace daw::midi_ui
