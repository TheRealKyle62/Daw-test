#include "core/midi_rec.h"
#include <algorithm>
#include <cmath>
#include <map>
namespace daw {
static uint8_t seven(float v) { return uint8_t(std::clamp(int(std::lround(v * 127)), 0, 127)); }
std::vector<RecordedRound> roundsFrom(const std::vector<RawMidi>& raw, const RecordSpan& s, const TempoMap& t) {
  std::vector<RecordedRound> r; bool loop = s.rounds > 0 && s.loopB > s.loopA;
  for (int k = 0; k <= (loop ? s.rounds : 0); ++k) { RecordedRound x; x.round = k; x.a = k ? s.loopA : s.from; x.z = loop && k < s.rounds ? s.loopB : std::max(s.end, x.a); x.full = loop && k < s.rounds; x.d = std::make_shared<MidiData>(); r.push_back(x); }
  auto beatIn = [&](const RecordedRound& x, int64_t p) { return t.samplesToBeats(p) - t.samplesToBeats(x.a); };
  struct Held { int round; int64_t pos; Event e; }; std::map<int, Held> held; std::map<int, RawMidi> before; int64_t earlyFrom = t.beatsToSamples(t.samplesToBeats(s.from) - s.early), earlyLoop = loop ? t.beatsToSamples(t.samplesToBeats(s.loopB) - s.early) : 0;
  auto finish = [&](Held h, int round, int64_t pos, float rel) {
    if (h.round == 0 && h.pos < s.from) { if (h.pos < earlyFrom || (round == 0 && pos <= s.from)) return; h.pos = s.from; }
    if (loop && h.round < s.rounds && round > h.round && h.pos >= earlyLoop) { ++h.round; h.pos = s.loopA; } // meant for the downbeat after the loop point
    if (h.round < 0 || h.round >= int(r.size())) return; auto& x = r[size_t(h.round)]; if (h.pos >= x.z && x.z > x.a) return; int64_t z = round > h.round ? x.z : std::min(pos, x.z); if (z <= h.pos) z = h.pos + 1;
    Note n; n.beat = beatIn(x, h.pos); n.len = std::max(beatIn(x, z) - n.beat, 1.0 / 960); n.pitch = h.e.num; n.vel = std::max<uint8_t>(1, seven(h.e.v)); n.relVel = seven(rel); n.ch = h.e.ch; x.d->notes.push_back(n);
  };
  for (auto& m : raw) {
    int key = m.port * 4096 + m.e.ch * 128 + m.e.num;
    if (m.e.kind == Event::On) { if (auto h = held.find(key); h != held.end()) { finish(h->second, m.round, m.pos, .5f); held.erase(h); } held[key] = {m.round, m.pos, m.e}; }
    else if (m.e.kind == Event::Off) { if (auto h = held.find(key); h != held.end()) { finish(h->second, m.round, m.pos, m.e.v); held.erase(h); } }
    else if (m.e.kind != Event::AllOff) {
      if (m.round == 0 && m.pos < s.from) { before[int(m.e.kind) * 65536 + m.e.ch * 256 + (m.e.kind == Event::CC || m.e.kind == Event::PolyPressure ? m.e.num : 0)] = m; continue; }
      if (m.round < 0 || m.round >= int(r.size())) continue; auto& x = r[size_t(m.round)]; if (m.pos >= x.z || m.pos < x.a) continue; uint8_t kind = m.e.kind == Event::CC ? 0 : m.e.kind == Event::Bend ? 1 : m.e.kind == Event::Pressure ? 2 : m.e.kind == Event::PolyPressure ? 3 : 4; x.d->ctl.push_back({beatIn(x, m.pos), kind, m.e.num, m.e.ch, m.e.v});
    }
  }
  int last = int(r.size()) - 1; for (auto& [k, h] : held) finish(h, last, r[size_t(last)].z, .5f);
  for (auto& [k, m] : before) if (m.e.v != 0 || m.e.kind == Event::Program) { uint8_t kind = m.e.kind == Event::CC ? 0 : m.e.kind == Event::Bend ? 1 : m.e.kind == Event::Pressure ? 2 : m.e.kind == Event::PolyPressure ? 3 : 4; r[0].d->ctl.push_back({0, kind, m.e.num, m.e.ch, m.e.v}); } // a pedal already down when recording starts
  for (auto& x : r) sortMidi(*x.d); return r;
}
void quantiseRounds(std::vector<RecordedRound>& r, const Quantise& q, const TempoMap& t) { for (auto& x : r) { Picks p; pickAll(*x.d, p); double b0 = t.samplesToBeats(x.a), len = t.samplesToBeats(x.z) - b0; quantiseNotes(*x.d, p, q, t, b0); for (auto& n : x.d->notes) { if (n.beat < 0) n.beat = 0; if (x.full && n.beat >= len - 1e-6) n.beat = std::max(0.0, len - n.len); } sortMidi(*x.d); } }
static Clip clipOf(Session& s, const RecordedRound& r, const std::string& name) { Clip c = makeMidiClip(s, r.a, std::max<int64_t>(1, r.z - r.a), name); c.midi = r.d; return c; }
void addTakes(Session& s, Id track, std::vector<Clip> takes, int show) {
  auto* t = s.edit(track); if (!t || takes.empty()) return; int n = 0; for (auto& l : t->lists) { int k; if (sscanf(l.name.c_str(), "Take %d", &k) == 1) n = std::max(n, k); }
  if (show < 0 || show >= int(takes.size())) show = int(takes.size()) - 1; Clip main = takes[size_t(show)]; main.id = s.newId(); if (t->lists[size_t(t->list)].name.empty()) t->lists[size_t(t->list)].name = "Main";
  for (auto& c : takes) { Playlist p; p.id = s.newId(); p.name = "Take " + std::to_string(++n); c.name = p.name; if (!c.id) c.id = s.newId(); p.clips.push_back(std::move(c)); t->lists.push_back(std::move(p)); }
  carveClips(s, t->clips(), main.start, main.end()); t->clips().push_back(std::move(main)); sortClips(t->clips());
}
std::vector<Id> placeRounds(Session& s, Id track, const std::vector<RecordedRound>& r, RecordInto into, const std::string& name) {
  std::vector<Id> out; auto* t = s.edit(track); if (!t) return out; auto any = [](const RecordedRound& x) { return !x.d->notes.empty() || !x.d->ctl.empty(); };
  if (into == RecordInto::Takes) { std::vector<Clip> v; int show = -1; for (auto& x : r) if (any(x)) { if (x.full || show < 0) show = int(v.size()); v.push_back(clipOf(s, x, name)); } if (v.empty()) return out; addTakes(s, track, v, show); for (auto& c : s.track(track)->clips()) if (c.start == v[size_t(show)].start && c.midi == v[size_t(show)].midi) out.push_back(c.id); return out; }
  for (auto& x : r) {
    if (!any(x)) continue;
    if (into == RecordInto::Replace) { Clip c = clipOf(s, x, name); carveClips(s, t->clips(), c.start, c.end()); out.push_back(c.id); t->clips().push_back(std::move(c)); sortClips(t->clips()); continue; }
    double b0 = s.tempo->samplesToBeats(x.a); std::map<Id, std::shared_ptr<MidiData>> open; std::map<int64_t, RecordedRound> gaps;
    auto put = [&](double beat, auto&& add) { // into the clip under it, or into a new one that fills the gap
      int64_t at = s.tempo->beatsToSamples(b0 + beat); Clip* hit = nullptr; int64_t a = x.a, z = x.z; for (auto& c : t->clips()) if (c.midi) { if (at >= c.start && at < c.end()) hit = &c; else if (c.end() <= at) a = std::max(a, c.end()); else z = std::min(z, c.start); }
      if (hit) { auto& d = open[hit->id]; if (!d) d = copyMidi(*hit); add(*d, b0 - midiPass(*hit, *s.tempo, midiPassAt(*hit, at)).beat0); }
      else { auto& g = gaps[a]; if (!g.d) { g.a = a; g.z = z; g.d = std::make_shared<MidiData>(); } add(*g.d, b0 - s.tempo->samplesToBeats(a)); }
    };
    for (auto n : x.d->notes) put(n.beat, [&](MidiData& d, double by) { n.beat += by; d.notes.push_back(n); }); for (auto k : x.d->ctl) put(k.beat, [&](MidiData& d, double by) { k.beat += by; d.ctl.push_back(k); });
    for (auto& [id, d] : open) { sortMidi(*d); for (auto& c : t->clips()) if (c.id == id) c.midi = d; if (std::find(out.begin(), out.end(), id) == out.end()) out.push_back(id); } for (auto& [a, g] : gaps) { sortMidi(*g.d); Clip c = clipOf(s, g, name); out.push_back(c.id); t->clips().push_back(std::move(c)); } sortClips(t->clips());
  }
  return out;
}
bool capturePhrase(const std::vector<RawMidi>& log, int64_t cursor, const TempoMap& t, double pause, std::vector<RawMidi>& raw, RecordSpan& span) {
  raw.clear(); span = {}; size_t z = log.size(); while (z > 0 && log[z - 1].e.kind != Event::On && log[z - 1].e.kind != Event::Off) --z; if (!z) return false;
  size_t a = z - 1; int run = log[a].run; bool playing = log[a].playing; while (a > 0 && log[a].host - log[a - 1].host < pause && log[a - 1].run == run) --a; while (a < z && log[a].e.kind == Event::Off) ++a; // the end of a note that began before the pause
  size_t first = a; while (first < z && log[first].e.kind != Event::On) ++first; if (first == z) return false;
  double rate = t.rate(), h0 = log[first].host; for (size_t k = a; k < z; ++k) { RawMidi m = log[k]; if (!playing) { m.round = 0; m.pos = std::max<int64_t>(cursor, cursor + std::llround((m.host - h0) * rate)); } raw.push_back(m); }
  int64_t lo = raw[first - a].pos, hi = raw.back().pos; int base = raw.front().round; for (auto& m : raw) { m.round -= base; if (!m.round) lo = std::min(lo, m.pos); }
  span.rounds = raw.back().round; if (span.rounds) { lo = INT64_MAX; hi = 0; for (auto& m : raw) { lo = std::min(lo, m.pos); hi = std::max(hi, m.pos); } } // the caller knows the real loop and sets it over this guess
  span.from = playing ? t.beatsToSamples(gridFloor(t, t.samplesToBeats(lo) + 1e-6, 4)) : cursor; span.end = t.beatsToSamples(gridNext(t, t.samplesToBeats(hi), 1)); span.loopA = span.from; span.loopB = span.end; return true;
}
} // namespace daw
