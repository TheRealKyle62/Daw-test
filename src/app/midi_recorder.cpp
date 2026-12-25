#include "app/midi_recorder.h"
#include "app/midi_record.h"
#include <algorithm>
namespace daw {
namespace {
struct State { std::vector<Id> tracks; std::vector<TrackPtr> before; double since = 0; int run = -1, round0 = 0; bool fly = false; size_t seen = 0; MidiRecordOptions o; bool on = false; } g;
std::vector<RawMidi> rawFor(const Track& t) {
  std::vector<RawMidi> v; auto in = midiIn(t); for (auto& r : MidiIO::get().log(g.since - (g.fly ? .5 : 5))) if (hears(in, r) && r.playing && (g.run < 0 || r.run == g.run)) { v.push_back(r); v.back().round -= g.round0; } return v;
}
int currentRun() { auto s = MidiIO::get().now(); return s.playing ? s.run : -1; }
RecordSpan spanNow() { auto& p = recordControl().pass; RecordSpan s; s.from = p.from; auto n = MidiIO::get().now(); s.rounds = std::max(0, n.round - g.round0); s.end = std::max(p.from, n.pos); if (!s.rounds && p.to > 0) s.end = std::min(s.end, p.to); if (!MidiIO::get().loop(s.loopA, s.loopB)) s.rounds = 0; return s; }
void place(const RecordSpan& span, bool live) {
  auto& app = App::get(); bool any = false; app.doc.edit("Record", [&](Session& s) {
    for (size_t k = 0; k < g.tracks.size(); ++k) {
      auto* t = s.edit(g.tracks[k]); if (!t) continue; auto raw = rawFor(*t); if (live) { std::erase_if(raw, [&](auto& r) { if (r.e.kind != Event::On) return false; for (auto& x : raw) if (x.host >= r.host && x.e.kind == Event::Off && x.e.num == r.e.num && x.e.ch == r.e.ch && x.port == r.port) return false; return true; }); }
      auto rounds = roundsFrom(raw, span, *s.tempo); if (g.o.quantise) quantiseRounds(rounds, g.o.q, *s.tempo); if (g.o.merge && g.before[k]) { t->lists = g.before[k]->lists; t->list = g.before[k]->list; } // merging starts again from what was there, so nothing goes in twice
      any |= !placeRounds(s, t->id, rounds, g.o.merge ? RecordInto::Merge : span.rounds > 0 ? RecordInto::Takes : RecordInto::Replace, t->name).empty();
    }
    return any || g.o.merge; }, recordControl().pass.undoKey);
  if (!any && !live) app.toast("No MIDI came in, so nothing was recorded. Check the track's MIDI input.");
}
}
bool hears(const MidiInPort& p, const RawMidi& r) { return (p.device.empty() || MidiIO::get().portName(r.port) == p.device) && (p.ch < 0 || p.ch == r.e.ch); }
MidiRecordOptions midiRecordOptions() { auto& j = App::get().settings["midiRecord"]; return {j["merge"].b(), j["quantise"].b(), quantiseFromJson(j["q"], sessionGrooves(App::get().doc.s()))}; }
void setMidiRecordOptions(const MidiRecordOptions& o) { App::get().settings.set("midiRecord", Json::object().set("merge", o.merge).set("quantise", o.quantise).set("q", quantiseToJson(o.q))); App::get().saveSettings(); }
bool midiRecording(Id t) { return g.on && std::find(g.tracks.begin(), g.tracks.end(), t) != g.tracks.end(); }
std::vector<RecordedRound> midiRecordingSoFar(Id id) { auto& s = App::get().doc.s(); auto* t = s.track(id); if (!g.on || !t || !recordControl().keeping()) return {}; auto r = roundsFrom(rawFor(*t), spanNow(), *s.tempo); if (g.o.quantise) quantiseRounds(r, g.o.q, *s.tempo); return r; }
bool midiCapture() {
  auto& app = App::get(); auto& s = app.doc.s(); const Track* t = s.track(app.sel.focusTrack); if (!t || !playsMidi(*t)) for (auto& x : s.tracks) if (playsMidi(*x) && (x->arm || x->monitor)) t = x.get(); if (!t || !playsMidi(*t)) for (auto& x : s.tracks) if (playsMidi(*x)) { t = x.get(); break; }
  if (!t) { app.toast("Capturing needs a MIDI or instrument track to put the notes on. Create one first.", true); return false; }
  auto log = MidiIO::get().log(); std::erase_if(log, [&](auto& r) { return !hears(midiIn(*t), r); }); std::vector<RawMidi> raw; RecordSpan sp; if (!capturePhrase(log, app.cursor, *s.tempo, 5, raw, sp)) { app.toast("No MIDI has been played yet, so there is nothing to capture."); return false; }
  int64_t a, b; if (sp.rounds && MidiIO::get().loop(a, b)) { sp.loopA = a; sp.loopB = b; if (sp.from >= b) sp.from = a; } Id id = t->id; auto o = midiRecordOptions(); int cnt = 0;
  app.doc.edit("Capture MIDI", [&](Session& x) { auto r = roundsFrom(raw, sp, *x.tempo); if (o.quantise) quantiseRounds(r, o.q, *x.tempo); for (auto& k : r) cnt += int(k.d->notes.size()); return !placeRounds(x, id, r, o.merge ? RecordInto::Merge : sp.rounds ? RecordInto::Takes : RecordInto::Replace, "Captured").empty(); }); app.toast("Captured " + std::to_string(cnt) + (cnt == 1 ? " note" : " notes") + " on " + t->name + "."); return true;
}
REGISTER_FEATURE(midiRecorder) {
  recordControl().clients.push_back({"MIDI", [&app] { for (auto& t : app.doc.s().tracks) if (t->arm && playsMidi(*t)) return true; return false; }, {},
    [&app](const RecordPass& p) { g = {}; g.on = true; g.o = midiRecordOptions(); g.since = hostNow(); g.fly = p.onTheFly; if (g.fly) { auto n = MidiIO::get().now(); g.run = n.run; g.round0 = n.round; } for (auto& t : app.doc.s().tracks) if (t->arm && playsMidi(*t)) { g.tracks.push_back(t->id); g.before.push_back(t); } if (!g.o.merge) engineView().refresh(); },
    [&app](const RecordPass& p) { RecordSpan s = spanNow(); s.end = p.end; s.rounds = p.rounds; if (g.fly) s.rounds = std::max(0, p.rounds); place(s, false); g.on = false; engineView().refresh(); }});
  engineView().steps.push_back([](SessionPtr s) -> SessionPtr { // what is about to be recorded over falls silent
    if (!g.on || g.o.merge) return s; auto& p = recordControl().pass; auto n = std::make_shared<Session>(*s); for (Id id : g.tracks) if (auto* t = n->edit(id)) { std::vector<Clip> midi, rest; for (auto& c : t->clips()) (c.midi ? midi : rest).push_back(c); carveClips(*n, midi, p.from, p.to > 0 ? p.to : int64_t(1) << 50); for (auto& c : midi) rest.push_back(c); sortClips(rest); t->clips() = rest; } return n; });
  app.perFrame.push_back([&app] {
    if (!g.on) return; if (g.run < 0 && recordControl().keeping()) { int r = currentRun(); if (r >= 0) g.run = r; }
    if (g.o.merge && recordControl().keeping()) { size_t offs = 0; for (Id id : g.tracks) if (auto* t = app.doc.s().track(id)) for (auto& r : rawFor(*t)) offs += r.e.kind == Event::Off; if (offs != g.seen) { g.seen = offs; place(spanNow(), true); } } }); // so the next round of the loop plays it back
  app.add(Command{"record.capture", "Capture what was just played", "Event", "Shift+F12", [] { midiCapture(); }});
  app.add(Command{"midi.merge", "Merge recorded MIDI with what is there", "Options", "Keypad9", [] { auto o = midiRecordOptions(); o.merge = !o.merge; setMidiRecordOptions(o); }, {}, [] { return midiRecordOptions().merge; }});
  app.add(Command{"midi.inputQuantise", "Quantise MIDI while recording", "Options", "", [] { auto o = midiRecordOptions(); o.quantise = !o.quantise; setMidiRecordOptions(o); }, {}, [] { return midiRecordOptions().quantise; }});
}
} // namespace daw
