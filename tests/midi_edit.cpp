#include "core/midi_quantise.h"
#include "core/midi_theory.h"
#include "engine/engine.h"
#include "test.h"
#include <algorithm>
#include <map>
using namespace daw;
namespace {
struct Heard { int64_t t; Event e; };
std::vector<Heard> g_heard; // what an instrument really receives, in session samples
struct Probe final : Processor {
  static const ProcInfo& describe() { static const ProcInfo i{"test.midi.probe", "Probe", "Test", Kind::Instrument, {}, false, ""}; return i; }
  Probe() : Processor(describe()) {} void prepare(double, int) override {} void process(Block& b) override { for (int k = 0; k < b.midi->n; ++k) g_heard.push_back({b.tr->pos + b.midi->e[k].frame, b.midi->e[k]}); }
};
REGISTER_PROC(Probe)
std::vector<Heard> play(const Session& s, int64_t to) { g_heard.clear(); MediaPool pool; Engine e(pool, 0, true); e.setSession(std::make_shared<Session>(s)); e.play(); std::vector<float> L(777), R(777); float* p[] = {L.data(), R.data()}; for (int64_t at = 0; at < to; at += 777) e.process(nullptr, 0, p, 2, 777); std::erase_if(g_heard, [&](auto& h) { return h.t >= to; }); return g_heard; }
Session withClip(const Clip& c, std::shared_ptr<const TempoMap> t) { Session s; s.tempo = t; Track m; m.kind = TrackKind::Master; s.add(m); Track i; i.kind = TrackKind::Instrument; i.inserts.push_back({s.newId(), "test.midi.probe"}); i.clips().push_back(c); s.add(i); return s; }
MidiData notes(std::initializer_list<Note> n) { MidiData d; d.notes = n; return d; }
Picks all(const MidiData& d) { return Picks(d.notes.size(), 1); }
std::string pitches(const MidiData& d) { std::string s; for (auto& n : d.notes) s += (s.empty() ? "" : " ") + std::to_string(n.pitch); return s; }
}
TEST("midi: what the editor draws is what the engine plays, looped, trimmed and through tempo ramps") {
  auto tempo = std::make_shared<TempoMap>(std::vector<TempoPoint>{{0, 120, false}, {3, 90, true}, {11, 171, true}, {17, 60, false}}, std::vector<MeterPoint>{{0, 4, 4}, {2, 7, 8}}, 48000);
  uint32_t r = 7; int compared = 0;
  for (int round = 0; round < 60; ++round) {
    Clip c; c.id = 5; c.start = midiRandom(r) % 90000; c.offset = int64_t(midiRandom(r) % 60000) - 20000; c.loopLen = round % 3 ? 5000 + midiRandom(r) % 60000 : 0; c.len = 3000 + midiRandom(r) % 250000; if (c.loopLen && round % 2) c.extra.set("phase", int64_t(midiRandom(r) % c.loopLen)); auto d = std::make_shared<MidiData>();
    for (int k = 0; k < 40; ++k) d->notes.push_back({(midiUniform(r) + .6) * 8, .01 + (midiUniform(r) + 1) * .7, uint8_t(30 + k), 100}); for (int k = 0; k < 10; ++k) d->ctl.push_back({(midiUniform(r) + .6) * 8, 0, uint8_t(k), 0, .5f}); sortMidi(*d); c.midi = d;
    std::vector<std::pair<int64_t, int>> want, got; for (int k = 0; k < midiPasses(c); ++k) { auto p = midiPass(c, *tempo, k); for (auto& n : d->notes) if (auto sp = noteSpan(n, p, *tempo); sp.plays) { want.push_back({sp.on, n.pitch}); want.push_back({sp.off, -n.pitch}); } }
    for (auto& h : play(withClip(c, tempo), c.end() + 10)) if (h.e.kind == Event::On) got.push_back({h.t, h.e.num}); else if (h.e.kind == Event::Off) got.push_back({h.t, -h.e.num});
    std::sort(want.begin(), want.end()); std::sort(got.begin(), got.end()); CHECK(want == got); compared += int(want.size());
    // Writing the loop out must not move a single event
    if (c.loopLen) { Clip u = c; CHECK(unrollLoop(u, *tempo)); std::vector<std::pair<int64_t, int>> g2; for (auto& h : play(withClip(u, tempo), c.end() + 10)) if (h.e.kind == Event::On) g2.push_back({h.t, h.e.num}); else if (h.e.kind == Event::Off) g2.push_back({h.t, -h.e.num}); std::sort(g2.begin(), g2.end()); CHECK(g2 == want); }
  }
  printf("  %d events compared\n", compared); CHECK(compared > 1000);
}
TEST("midi: carving a hole leaves every other note exactly where it was") {
  auto tempo = std::make_shared<TempoMap>(std::vector<TempoPoint>{{0, 100, true}, {20, 160, false}}, std::vector<MeterPoint>{}, 48000); uint32_t r = 3;
  for (int round = 0; round < 60; ++round) {
    Clip c; c.id = 5; c.start = midiRandom(r) % 9000; c.offset = midiRandom(r) % 30000; c.loopLen = round % 2 ? 9000 + midiRandom(r) % 30000 : 0; c.len = 60000 + midiRandom(r) % 100000; auto d = std::make_shared<MidiData>(); for (int k = 0; k < 60; ++k) d->notes.push_back({(midiUniform(r) + 1) * 4, .02, uint8_t(30 + k), 100}); sortMidi(*d); c.midi = d;
    Session s = withClip(c, tempo); int64_t a = c.start - 5000 + midiRandom(r) % 80000, b = a + 1 + midiRandom(r) % 60000; auto before = play(s, 200000); auto& t = *s.edit(s.tracks[1]->id); s.nextId = 100; carveClips(s, t.clips(), a, b); auto after = play(s, 200000);
    std::vector<std::pair<int64_t, int>> x, y; for (auto& h : before) if (h.e.kind == Event::On && (h.t < a || h.t >= b)) x.push_back({h.t, h.e.num}); for (auto& h : after) if (h.e.kind == Event::On) y.push_back({h.t, h.e.num}); std::sort(x.begin(), x.end()); std::sort(y.begin(), y.end()); CHECK(x == y);
    std::map<Id, int> ids; for (auto& k : s.tracks[1]->clips()) CHECK(++ids[k.id] == 1);
  }
  // Audio too: forward and reversed, against the untouched render
  for (int rev = 0; rev < 2; ++rev) for (int loop = 0; loop < 2; ++loop) {
    MediaPool pool; std::vector<float> v(40000); for (auto& x : v) x = float(midiUniform(r)) * .2f; pool.put(9, makePcm(v, 1, 48000)); Session s; Track m; m.kind = TrackKind::Master; s.add(m); Track t; Clip c; c.id = 5; c.media = 9; c.start = 700; c.offset = 1000; c.len = 30000; c.reverse = rev; c.loopLen = loop ? 7000 : 0; t.clips().push_back(c); Id id = s.add(t).id; s.nextId = 100;
    std::vector<float> a, b; renderSession(std::make_shared<Session>(s), pool, {0, 31000, 0, 2, {}}, a); carveClips(s, s.edit(id)->clips(), 9999, 17777); renderSession(std::make_shared<Session>(s), pool, {0, 31000, 0, 2, {}}, b);
    double worst = 0; for (int i = 0; i < 31000; ++i) { bool hole = i >= 9999 && i < 17777, edge = (i >= 9999 - 32 && i < 9999) || (i >= 17777 && i < 17777 + 32) || loop; if (hole) worst = std::max(worst, double(std::fabs(b[size_t(i * 2)]))); else if (!edge) worst = std::max(worst, double(std::fabs(a[size_t(i * 2)] - b[size_t(i * 2)]))); }
    CHECK(worst == 0);
  }
}
TEST("midi: moving, copying and pitch edits") {
  auto d = notes({{0, 1, 60}, {1, 1, 64}, {2, 1, 67}}); Picks p{1, 0, 1}; moveNotes(d, p, 1.5, 3); CHECK(d.notes[0].pitch == 64 && d.notes[1].pitch == 63 && d.notes[1].beat == 1.5 && d.notes[2].beat == 3.5); CHECK((p == Picks{0, 1, 1}));
  p = all(d); moveNotes(d, p, 0, 100); CHECK(pitches(d) == "121 120 127"); moveNotes(d, p, -99, 0, 0); CHECK(d.notes[0].beat == 0 && d.notes[2].beat == 2.5); // shape kept at both limits
  MidiData clip; copyNotes(d, Picks{0, 1, 1}, clip, .5); CHECK(clip.notes.size() == 2 && clip.notes[0].beat == 0); pasteNotes(d, p, clip, 10); CHECK(d.notes.size() == 5 && pickCount(p) == 2 && d.notes[3].beat == 10 && p[3] && p[4]); deleteNotes(d, p); CHECK(d.notes.size() == 3 && pickCount(p) == 0);
  ScaleRef cMaj{0, scales()[0].mask}; CHECK(snapPitch(61, cMaj) == 60 && snapPitch(61, cMaj, 1) == 62 && snapPitch(64, cMaj) == 64); CHECK(stepPitch(60, 2, cMaj) == 64 && stepPitch(60, -1, cMaj) == 59 && stepPitch(61, 1, cMaj) == 62 && stepPitch(127, 3, cMaj) == 127);
  d = notes({{0, 1, 60}, {0, 1, 64}, {0, 1, 67}}); p = all(d); transposeSteps(d, p, 1, cMaj); CHECK(pitches(d) == "62 65 69"); transposeNotes(d, p, 1, &cMaj); CHECK(pitches(d) == "64 67 71"); // locked: 63 66 70 are outside C major and are carried on upwards
  d = notes({{0, 1, 60}, {0, 1, 64}, {0, 1, 67}}); p = all(d); invertNotes(d, p); CHECK(pitches(d) == "67 63 60");
}
TEST("midi: velocity and length edits") {
  auto d = notes({{0, 1, 60, 40}, {1, 1, 60, 80}, {2, 1, 60, 120}}); auto p = all(d); auto run = [&](VelocityEdit v) { auto x = d; editVelocity(x, p, v); return std::vector<int>{x.notes[0].vel, x.notes[1].vel, x.notes[2].vel}; };
  CHECK((run({VelocityEdit::Set, 99}) == std::vector<int>{99, 99, 99})); CHECK((run({VelocityEdit::Add, 20}) == std::vector<int>{60, 100, 127})); CHECK((run({VelocityEdit::Scale, 50}) == std::vector<int>{20, 40, 60})); CHECK((run({VelocityEdit::Even, 50}) == std::vector<int>{60, 80, 100})); CHECK((run({VelocityEdit::Ramp, 10, 110}) == std::vector<int>{10, 60, 110}));
  auto v = run({VelocityEdit::Random, 5}); CHECK(std::abs(v[0] - 40) <= 5 && std::abs(v[1] - 80) <= 5 && v == run({VelocityEdit::Random, 5})); CHECK((run({VelocityEdit::Scale, 1000, 0, 1, 100}) == std::vector<int>{100, 100, 100}));
  d = notes({{0, .3, 60}, {1, .3, 62}, {1.01, .3, 65}, {3, .5, 67}}); p = all(d); legatoNotes(d, p, .1); CHECK_NEAR(d.notes[0].len, .9, 1e-12); CHECK_NEAR(d.notes[1].len, 1.9, 1e-12); CHECK_NEAR(d.notes[2].len, 1.89, 1e-12); CHECK(d.notes[3].len == .5);
  editLength(d, p, {LengthEdit::Set, .25}); CHECK(d.notes[2].len == .25); editLength(d, p, {LengthEdit::Scale, 200}); CHECK(d.notes[2].len == .5); editLength(d, p, {LengthEdit::Add, -9}); CHECK(d.notes[2].len > 0);
}
TEST("midi: strum, humanise, split, join, chop, overlap, reverse, stretch") {
  auto d = notes({{0, 1, 60, 100}, {0, 1, 64, 100}, {0, 1, 67, 100}, {2, 1, 50, 100}, {2, 1, 57, 100}}); auto p = all(d); auto x = d; strumNotes(x, p, {.05, Strum::Up, -20});
  CHECK(pitches(x) == "60 64 67 50 57"); CHECK_NEAR(x.notes[2].beat, .1, 1e-12); CHECK_NEAR(x.notes[2].beat + x.notes[2].len, 1, 1e-12); CHECK(x.notes[0].vel == 100 && x.notes[1].vel == 90 && x.notes[2].vel == 80); x = d; p = all(d); strumNotes(x, p, {.05, Strum::Alternate}); CHECK(pitches(x) == "60 64 67 57 50");
  x = {}; for (int k = 0; k < 4000; ++k) x.notes.push_back({double(k) + 1, .5, 60, 64}); p = all(x); auto y = x; humaniseNotes(y, p, {.02, 8, 10, 99}); double st = 0, sv = 0, mt = 0; for (size_t k = 0; k < 4000; ++k) { double e = y.notes[k].beat - x.notes[k].beat; mt += e / 4000; st += e * e / 4000; sv += (y.notes[k].vel - 64.) * (y.notes[k].vel - 64.) / 4000; }
  CHECK_NEAR(std::sqrt(st), .02, .001); CHECK_NEAR(mt, 0, .001); CHECK_NEAR(std::sqrt(sv), 8, .4); auto z = x; p = all(z); humaniseNotes(z, p, {.02, 8, 10, 99}); CHECK(z.notes == y.notes); // the same seed gives the same feel
  d = notes({{0, 2, 60}}); p = all(d); splitNotes(d, p, .5); CHECK(d.notes.size() == 2 && d.notes[0].len == .5 && d.notes[1].beat == .5 && d.notes[1].len == 1.5); joinNotes(d, p); CHECK(d.notes.size() == 1 && d.notes[0].len == 2); chopNotes(d, p, 4); CHECK(d.notes.size() == 4 && d.notes[3].beat == 1.5 && d.notes[3].len == .5 && pickCount(p) == 4);
  d = notes({{0, 2, 60}, {1, 1, 60}, {1, .5, 60}, {1.5, 1, 61}}); p = all(d); removeOverlaps(d, p); CHECK(d.notes.size() == 3 && d.notes[0].len == 1 && d.notes[1].len == 1); d = notes({{0, 1, 60}, {.001, 2, 60}, {.5, 1, 60}}); p = all(d); CHECK(removeDuplicates(d, p) == 1 && d.notes.size() == 2 && d.notes[0].len == 2);
  d = notes({{0, 1, 60}, {3, .5, 62}}); p = all(d); reverseNotes(d, p); CHECK(pitches(d) == "62 60" && d.notes[0].beat == 0 && d.notes[1].beat == 2.5); stretchNotes(d, p, .5, 0); CHECK(d.notes[1].beat == 1.25 && d.notes[1].len == .5); repeatNotes(d, p, 4, 2); CHECK(d.notes.size() == 6 && d.notes[5].beat == 9.25);
  d = notes({{0, 1, 60}, {0, 1, 64}, {0, 1, 67}, {1, 1, 61}}); p.clear(); NoteRule top; top.which = NoteRule::Highest; pickNotes(d, p, top); CHECK((p == Picks{0, 0, 1, 1})); ScaleRef c{0, scales()[0].mask}; NoteRule wrong; wrong.outside = &c; pickNotes(d, p, wrong); CHECK((p == Picks{0, 0, 0, 1}));
}
TEST("midi: grid follows odd metres, tuplets and metre changes") {
  TempoMap t({}, {{0, 4, 4}, {1, 7, 8}, {3, 3, 4}}, 48000); // bars at 0, 4, 7.5, 11, 14...
  CHECK(gridFloor(t, 5.9, 1) == 5 && gridNext(t, 7.2, 1) == 7.5 && gridNear(t, 7.4, 1) == 7.5 && gridFloor(t, 13.99, 4) == 11 && gridNext(t, 3, 4) == 4); CHECK_NEAR(gridNear(t, 1.3, gridStep(.5, 3, 2)), 4.0 / 3, 1e-12);
  std::vector<GridLine> g; gridLines(t, 0, 14, 1, g); std::vector<double> want{0, 1, 2, 3, 4, 5, 6, 7, 7.5, 8.5, 9.5, 10.5, 11, 12, 13, 14}; CHECK(g.size() == want.size()); for (size_t k = 0; k < std::min(g.size(), want.size()); ++k) CHECK_NEAR(g[k].beat, want[k], 1e-9); CHECK(g[4].level == 0 && g[4].bar == 1 && g[5].level == 1 && g[12].level == 0);
  gridLines(t, 0, 1, .25, g); CHECK(g.size() == 5 && g[1].level == 2 && g[4].level == 1); for (double b = -3; b < 30; b += .0371) for (double s : {.125, 1. / 3, .5, 1., 1.5, 4., 8.}) { double a = gridFloor(t, b, s), z = gridNext(t, b, s); if (!(a <= b + 1e-6 && z > b - 1e-9 && z - a <= 12 + 1e-9)) { printf("  b %g s %g a %g z %g\n", b, s, a, z); CHECK(!"grid order"); return; } }
}
TEST("midi: quantise strength, swing, window, ends and grooves") {
  TempoMap t({}, {}, 48000); auto at = [&](double b, Quantise q, double beat0 = 0) { auto d = notes({{b - beat0, .3, 60, 100}}); auto p = all(d); quantiseNotes(d, p, q, t, beat0); return d.notes[0].beat + beat0; };
  Quantise q; CHECK_NEAR(at(1.07, q), 1, 1e-12); CHECK_NEAR(at(1.07, q, 7.3), 1, 1e-12); q.strength = 50; CHECK_NEAR(at(1.1, q), 1.05, 1e-12); q = {}; q.swing = 66.66666667; CHECK_NEAR(at(1.3, q), 1 + 1. / 3, 1e-6); CHECK_NEAR(at(1.05, q), 1, 1e-12); CHECK_NEAR(at(1.45, q), 1.5, 1e-12); q.swing = 58; CHECK_NEAR(at(1.27, q), 1.29, 1e-12);
  q = {}; q.reach = 50; CHECK(at(1.07, q) == 1.07); CHECK_NEAR(at(1.06, q), 1, 1e-12); q.reach = 100; q.leave = 20; CHECK(at(1.02, q) == 1.02); q = {}; q.offset = .02; CHECK_NEAR(at(1.07, q), 1.02, 1e-12); q = {}; q.grid = .5; q.num = 3; q.den = 2; CHECK_NEAR(at(1.6, q), 5. / 3, 1e-12);
  auto d = notes({{1.07, .3, 60}}); auto p = all(d); q = {}; q.ends = true; quantiseNotes(d, p, q, t, 0); CHECK_NEAR(d.notes[0].beat, 1, 1e-12); CHECK_NEAR(d.notes[0].len, .25, 1e-12); d = notes({{1.07, .3, 60}}); q.starts = false; quantiseNotes(d, p, q, t, 0); CHECK_NEAR(d.notes[0].beat, 1.07, 1e-12); CHECK_NEAR(d.notes[0].len, .18, 1e-9);
  // A groove learned from swung notes reproduces them
  Groove sw = swingGroove("x", .25, 62); q = {}; q.groove = std::make_shared<Groove>(sw); CHECK_NEAR(at(3.27, q), 3.31, 1e-9); CHECK_NEAR(at(3.98, q), 4, 1e-9); q.grooveTiming = 50; CHECK_NEAR(at(3.27, q), 3.28, 1e-9);
  MidiData played; for (int k = 0; k < 64; ++k) played.notes.push_back({k * .25 + (k % 4 == 2 ? .03 : k % 2 ? .06 : 0), .2, 60, uint8_t(k % 4 ? 80 : 110)}); auto g = grooveFromNotes(played, all(played), t, 0, .25, 4, "mine"); CHECK(g.steps.size() == 16); CHECK_NEAR(g.steps[2].shift, .03, 1e-9); CHECK_NEAR(g.steps[5].shift, .06, 1e-9); CHECK(g.steps[4].vel > 1.2f && g.steps[5].vel < 1);
  MidiData straight; for (int k = 0; k < 16; ++k) straight.notes.push_back({k * .25, .2, 60, 90}); p = all(straight); q = {}; q.groove = std::make_shared<Groove>(g); q.grooveVelocity = 100; quantiseNotes(straight, p, q, t, 0); for (size_t k = 0; k < 16; ++k) CHECK_NEAR(straight.notes[k].beat, played.notes[k].beat, 1e-9); CHECK(straight.notes[0].vel > straight.notes[1].vel);
  Groove back; CHECK(grooveFromJson(grooveToJson(g), back) && back.steps == g.steps); for (auto& f : factoryGrooves()) CHECK(grooveFromJson(grooveToJson(f), back) && back.steps.size() * back.step == 4); Session s; addGroove(s, g); addGroove(s, g); CHECK(sessionGrooves(s).size() == 1); auto q2 = quantiseFromJson(quantiseToJson(q), sessionGrooves(s)); CHECK(q2.groove && q2.groove->name == "mine" && q2.grooveVelocity == 100);
  // Every grid position stays put, in any metre
  TempoMap odd({}, {{0, 7, 8}, {3, 5, 4}}, 48000); for (double st : {.25, .5, 1.}) { Quantise z; z.grid = st; for (double b = 0; b < 40; b = gridNext(odd, b, st)) CHECK_NEAR(quantiseBeat(b, z, odd), b, 1e-9); }
}
TEST("midi: scales, chord names, key and chord tracks") {
  for (int k = 0; k < 128; ++k) for (bool f : {false, true}) { int back = -1; CHECK(parsePitch(pitchName(k, f), back) && back == k); } CHECK(pitchName(60) == "C3"); int v; CHECK(parsePitch("Cb3", v) && v == 59); CHECK(parsePitch("61", v) && v == 61); CHECK(!parsePitch("H2", v) && !parsePitch("C", v) && !parsePitch("C99", v) && !parsePitch("128", v));
  CHECK(keyFifths({0, 0, 0}) == 0 && keyFifths({0, 3, 0}) == -3 && keyFifths({0, 9, 1}) == 0 && keyFifths({0, 2, findScale("Dorian")}) == 0 && keyFifths({0, 4, 0}) == 4 && keyFifths({0, 7, 1}) == -2); CHECK(keyName({0, 10, 0}) == "Bb Major");
  int found = 0, total = 0; for (int r = 0; r < 12; ++r) for (size_t k = 0; k < chordTypes().size(); ++k) { Chord c{0, r, int(k), -1}, b, det; CHECK(parseChord(chordName(c), b) && b == c); CHECK(parseChord(chordName(c, true), b) && b == c); auto n = chordNotes(c); ++total; if (detectChord(n, det) && chordMask(det) == chordMask(c)) ++found; } CHECK(found == total);
  Chord c; CHECK(detectChord({48, 60, 64, 67, 70}, c) && chordName(c) == "C7"); CHECK(detectChord({52, 60, 67}, c) && chordName(c) == "C/E"); CHECK(detectChord({57, 60, 64, 67}, c) && chordName(c) == "Am7"); CHECK(detectChord({48, 57, 64, 67}, c) && chordName(c) == "C6"); CHECK(!detectChord({60, 61, 62}, c)); CHECK(parseChord("F#min7/C#", c) && chordName(c) == "F#m7/C#"); CHECK(!parseChord("Hm", c) && !parseChord("Cxyz", c)); CHECK(parseChord("N.C.", c) && c.none());
  Session s; setKeyTrack(s, {{8, 7, 0}, {0, 0, 1}}); auto keys = keyTrack(s); CHECK(keys.size() == 2 && keys[0].root == 0 && keyAt(keys, 7.99)->scale == 1 && keyAt(keys, 8)->root == 7); Chord a; parseChord("Dm", a); a.beat = 4; Chord n; n.beat = 6; setChordTrack(s, {n, a}); auto ch = chordTrack(s); CHECK(ch.size() == 2 && !chordAt(ch, 1) && chordAt(ch, 5) && chordAt(ch, 5)->root == 2 && !chordAt(ch, 6));
  auto d = notes({{0, 1, 64}, {9, 1, 65}}); auto p = all(d); perKey(d, p, keys, 0, [](MidiData& m, Picks& q, const ScaleRef& r) { snapNotes(m, q, r); }); CHECK(pitches(d) == "63 64"); // E goes to Eb in C minor, F to E in G major
  d = notes({{4.5, 1, 61}, {6.5, 1, 61}}); p = all(d); fitToChords(d, p, ch, 0); CHECK(pitches(d) == "62 61");
  std::vector<Note> tune; for (int k : {62, 64, 65, 67, 69, 70, 72, 74, 69, 65, 62}) tune.push_back({double(tune.size()), 1, uint8_t(k)}); tune.back().len = 3; auto key = guessKey(tune); CHECK(key.root == 2 && key.scale == 1);
  std::vector<Note> prog; for (int k = 0; k < 4; ++k) { static const int roots[] = {60, 57, 65, 67}; for (int i : {0, k == 1 ? 3 : 4, 7}) prog.push_back({k * 4., 3.9, uint8_t(roots[k] + i)}); } auto cs = chordsFromNotes(prog, TempoMap(), 4); std::string names; for (auto& x : cs) names += chordName(x) + " "; CHECK(names == "C Am F G ");
}
