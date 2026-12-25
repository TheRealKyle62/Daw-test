#include "core/midi_clock.h"
#include "core/midi_rec.h"
#include "test.h"
#include <algorithm>
using namespace daw;
namespace {
struct Desk { // a sound card with a late, jittery callback, a loop, and a player who presses keys at exact moments of what is heard
  PlayClock clk; double rate = 48000, drift = 1.00004, t0 = 100; int bs = 480; int64_t total = 0, pos = 0, a = 0, b = 0; bool playing = false, jump = false; uint32_t r = 9; double jitter = .002;
  double real(double frame) const { return t0 + frame / (rate * drift); }
  void request() { double h = real(double(total)); double j = (midiUniform(r) + 1) / 2; h += jitter * j * j * j; for (int at = 0; at < bs;) { int n = std::min(128, bs - at); if (playing) { n = int(std::min<int64_t>(n, 128 - pos % 128)); if (b > a && pos < b) n = int(std::min<int64_t>(n, b - pos)); } clk.push({h, at, n, pos, playing, jump, rate}); jump = false; at += n; total += n; if (playing) { pos += n; if (b > a && pos == b) pos = a; } } }
};
RawMidi raw(int64_t pos, int round, bool on, int pitch, float v = .8f) { RawMidi m; m.pos = pos; m.round = round; m.playing = true; m.e = {0, on ? Event::On : Event::Off, 0, uint8_t(pitch), v}; return m; }
}
TEST("midi: input stamps land on the right sample through jitter, drift and loops") {
  for (int64_t late : {0, 1500}) {
    Desk d; for (int k = 0; k < 800; ++k) d.request(); d.playing = d.jump = true; d.pos = 24000; d.a = 24000; d.b = 24000 + 33333; int64_t start = d.total; double worst = 0, sum = 0; int n = 0;
    for (int k = 0; k < 2000; ++k) { d.request(); double f = double(d.total) - 480 + 480 * (midiUniform(d.r) + 1) / 2; int64_t fr = std::llround(f); if (fr - late < start) continue; auto s = d.clk.at(d.real(f), late); int64_t in = fr - late - start; double e = double(s.round - in / 33333) * 33333 + double(s.pos - (24000 + in % 33333)); if (!s.playing) { CHECK(s.playing); return; } worst = std::max(worst, std::fabs(e)); sum += e; ++n; }
    printf("  callback jitter up to 2 ms: worst %.3f ms, average %.3f ms\n", worst / 48, sum / n / 48); CHECK(worst / 48 < .8);
  }
  Desk d; d.jitter = 0; d.drift = 1; for (int k = 0; k < 400; ++k) d.request(); d.playing = d.jump = true; d.pos = 5000; int64_t s0 = d.total; for (int k = 0; k < 50; ++k) d.request(); for (int k = 0; k < 20000; k += 37) { auto s = d.clk.at(d.real(double(s0 + k)), 0); if (s.pos != 5000 + k) { CHECK(s.pos == 5000 + k); return; } } // with a steady clock it is exact
  StampClock st; uint32_t r = 4; double w = 0; for (int k = 0; k < 5000; ++k) { double t = 50 + k * .0103, j = (midiUniform(r) + 1) / 2, seen = t + .0001 + .006 * std::pow(j, 12); double h = st.host(std::floor((t - 50) * 1000), seen); if (k > 100) w = std::max(w, std::fabs(h - t)); } printf("  driver stamps: worst %.3f ms\n", w * 1000); CHECK(w < .0013);
}
TEST("midi: recording makes the notes that were played, exactly") {
  auto tempo = std::make_shared<TempoMap>(std::vector<TempoPoint>{{0, 90, true}, {8, 150, false}}, std::vector<MeterPoint>{}, 48000); RecordSpan sp; sp.from = 30000; sp.end = 200000; std::vector<RawMidi> v{raw(29000, 0, true, 60), raw(10000, 0, true, 40), raw(11000, 0, false, 40), raw(35000, 0, false, 60), raw(40001, 0, true, 62, .5f), raw(61234, 0, false, 62), raw(150000, 0, true, 64)};
  v.insert(v.begin(), raw(100, 0, true, 0)); v[0].e = {0, Event::CC, 0, 64, 1}; auto r = roundsFrom(v, sp, *tempo); CHECK(r.size() == 1); auto& n = r[0].d->notes; CHECK(n.size() == 3); if (n.size() != 3) return; CHECK(r[0].d->ctl.size() == 1 && r[0].d->ctl[0].beat == 0);
  Session s; s.tempo = tempo; Track t; t.kind = TrackKind::Instrument; Id id = s.add(t).id; auto ids = placeRounds(s, id, r, RecordInto::Replace, "x"); CHECK(ids.size() == 1); auto& c = s.track(id)->clips()[0]; auto p = midiPass(c, *tempo, 0); int64_t want[][2] = {{30000, 35000}, {40001, 61234}, {150000, 200000}}; for (int k = 0; k < 3; ++k) { auto q = noteSpan(c.midi->notes[size_t(k)], p, *tempo); CHECK(q.on == want[k][0] && q.off == want[k][1]); } CHECK(n[1].vel == 64);
}
TEST("midi: loop rounds become takes, or build up when merging") {
  auto tempo = std::make_shared<TempoMap>(); RecordSpan sp{0, 40000, 0, 96000, 2, .125}; // three rounds, the last one unfinished
  std::vector<RawMidi> v{raw(0, 0, true, 60), raw(24000, 0, false, 60), raw(94000, 0, true, 61), raw(12000, 1, false, 61), raw(48000, 1, true, 62), raw(6000, 2, false, 62), raw(20000, 2, true, 63), raw(30000, 2, false, 63)}; auto r = roundsFrom(v, sp, *tempo);
  CHECK(r.size() == 3 && r[0].d->notes.size() == 1 && r[1].d->notes.size() == 2 && r[2].d->notes.size() == 1); CHECK(r[1].d->notes[0].pitch == 61 && r[1].d->notes[0].beat == 0 && r[1].d->notes[0].len == .5); CHECK(r[1].d->notes[1].pitch == 62 && r[1].d->notes[1].len == 2); // the early 61 is the next downbeat; the held 62 stops at the loop end
  Session s; Track t; t.kind = TrackKind::Instrument; Clip old = makeMidiClip(s, 0, 48000, "old"); auto od = std::make_shared<MidiData>(); od->notes.push_back({1, .5, 70}); old.midi = od; t.clips().push_back(old); Id id = s.add(t).id; Session m = s;
  placeRounds(s, id, r, RecordInto::Takes, "x"); auto* k = s.track(id); CHECK(k->lists.size() == 4 && k->lists[1].name == "Take 1" && k->lists[3].name == "Take 3"); CHECK(k->clips().size() == 1 && k->clips()[0].midi == r[1].d); // round 2 was the last full one
  placeRounds(m, id, r, RecordInto::Merge, "x"); k = m.track(id); CHECK(k->lists.size() == 1 && k->clips().size() == 2); std::string on; for (auto& c : k->clips()) for (auto& n : c.midi->notes) on += std::to_string(n.pitch) + "@" + std::to_string(noteSpan(n, midiPass(c, *tempo, 0), *tempo).on) + " "; CHECK(on == "60@0 61@0 63@20000 70@24000 62@48000 ");
  Quantise q; q.grid = 1; roundsFrom(v, sp, *tempo); quantiseRounds(r, q, *tempo); CHECK(r[2].d->notes[0].beat == 1);
}
TEST("midi: capturing what was played before recording") {
  std::vector<RawMidi> log; auto add = [&](double host, int64_t pos, bool playing, int run, bool on, int pitch) { RawMidi m = raw(pos, 0, on, pitch); m.host = host; m.playing = playing; m.run = run; log.push_back(m); }; add(1, 0, false, 0, true, 50); add(1.5, 0, false, 0, false, 50); add(20, 0, false, 0, true, 60); add(20.5, 0, false, 0, false, 60); add(21, 0, false, 0, true, 62); add(21.25, 0, false, 0, false, 62);
  TempoMap t; std::vector<RawMidi> r; RecordSpan sp; CHECK(capturePhrase(log, 96000, t, 5, r, sp)); auto x = roundsFrom(r, sp, t); CHECK(x[0].a == 96000 && x[0].d->notes.size() == 2); CHECK_NEAR(x[0].d->notes[1].beat, 2, 1e-9); CHECK_NEAR(x[0].d->notes[1].len, .5, 1e-9);
  add(22, 100100, true, 1, true, 70); add(22.1, 104900, true, 1, false, 70); CHECK(capturePhrase(log, 0, t, 5, r, sp)); x = roundsFrom(r, sp, t); CHECK(x[0].d->notes.size() == 1 && x[0].a == 96000); CHECK_NEAR(x[0].d->notes[0].beat * 24000, 4100, 1e-6); log.clear(); CHECK(!capturePhrase(log, 0, t, 5, r, sp));
}
