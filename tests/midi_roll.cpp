#include "core/midi_roll.h"
#include "test.h"
using namespace daw;
TEST("midi: pointer to note and back, in every repeat of a trimmed loop") {
  Session s; s.tempo = std::make_shared<TempoMap>(std::vector<TempoPoint>{{0, 100, true}, {12, 140, false}}, std::vector<MeterPoint>{}, 48000); Track t; t.kind = TrackKind::Instrument; Clip c; c.id = 7; c.start = 31111; c.offset = 9000; c.loopLen = 70000; c.len = 200000; c.extra.set("phase", 20000); auto d = std::make_shared<MidiData>(); for (int k = 0; k < 12; ++k) d->notes.push_back({k * .3, .2, uint8_t(60 + k)}); c.midi = d; t.clips().push_back(c); s.add(t); s.nextId = 50;
  RollView v; v.left = 1; v.ppb = 200; int seen = 0, passes = midiPasses(c); CHECK(passes == 4);
  for (int k = 0; k < passes; ++k) { auto p = midiPass(c, *s.tempo, k); for (int i = 0; i < 12; ++i) { auto& n = d->notes[size_t(i)]; if (!noteSpan(n, p, *s.tempo).plays) continue; double end = std::min(p.beat0 + n.beat + n.len, p.to), a = rollX(v, p.beat0 + n.beat), z = rollX(v, end); if (z - a < 20) continue; double y = rollY(v, n.pitch) + 5; auto m = hitRoll(s, {7}, v, (a + z) / 2, y); CHECK(m.note == i && m.pass == k && m.zone == RollHit::Body); CHECK(hitRoll(s, {7}, v, a + 1, y).zone == RollHit::Start && hitRoll(s, {7}, v, z - 1, y).zone == RollHit::End && hitRoll(s, {7}, v, z + 9, y).note != i); ++seen; } } CHECK(seen > 20);
  CHECK(hitRoll(s, {7}, v, rollX(v, 0), 10).clip == 0); Picks b; pickBox(c, *s.tempo, 0, 100, 62, 63, b); CHECK(pickCount(b) == 2 && b[2] && b[3]);
  zoomRoll(v, 2, 300); CHECK_NEAR(rollBeat(v, 300), 2.5, 1e-9); CHECK(v.ppb == 400);
}
TEST("midi: drags snap, copy, stay in the scale, and selections survive undo") {
  TempoMap t; GridSet g; CHECK_NEAR(snapMove(t, 1.1, .3, g), .4, 1e-9); CHECK(snapMove(t, 1.1, .1, g) == 0); g.on = false; CHECK(snapMove(t, 1.1, .3, g) == .3); MidiData d; d.notes = {{0, 1, 60}, {1, 1, 64}}; auto o = d; Picks p{1, 0}; NoteDrag m; m.beats = 2; m.semis = 1; m.copy = true; ScaleRef c{0, 0xAB5}; applyDrag(d, p, m, &c); CHECK(d.notes.size() == 3 && d.notes[0].pitch == 60 && d.notes[2].pitch == 62 && d.notes[2].beat == 2 && p[2] && !p[0]);
  auto q = matchPicks(d, p, o); CHECK(q.size() == 2 && pickCount(q) == 0); CHECK(matchPicks(o, {0, 1}, d) == (Picks{0, 1, 0})); d = o; p = {1, 1}; applyDrag(d, p, {NoteDrag::End, -5}, nullptr); CHECK(d.notes[0].len > 0 && d.notes[0].len < .01); applyDrag(d, p, {NoteDrag::Velocity, 0, 0, -20}, nullptr); CHECK(d.notes[1].vel == 80);
}
