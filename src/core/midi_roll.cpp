#include "core/midi_roll.h"
#include <cmath>
namespace daw {
void limitRoll(RollView& v, double h) { v.ppb = std::clamp(v.ppb, .05, 8000.0); v.row = std::clamp(v.row, 3.0, 40.0); double rows = h / v.row; v.top = std::clamp(v.top, std::min(128.0, rows), 128.0); }
void zoomRoll(RollView& v, double f, double x) { double b = rollBeat(v, x); v.ppb = std::clamp(v.ppb * f, .05, 8000.0); v.left = b - x / v.ppb; }
void zoomRows(RollView& v, double f, double y) { double p = v.top - y / v.row; v.row = std::clamp(v.row * f, 3.0, 40.0); v.top = p + y / v.row; }
void fitRoll(RollView& v, double a, double z, int lo, int hi, double w, double h) { double len = std::max(z - a, .25); v.ppb = w / (len * 1.04); v.left = a - len * .02; v.row = std::clamp(h / (hi - lo + 3.0), 4.5, 16.0); v.top = (lo + hi + 1) / 2.0 + h / v.row / 2; limitRoll(v, h); }
RollHit hitRoll(const Session& s, const std::vector<Id>& clips, const RollView& v, double x, double y, double edge) {
  RollHit r; r.beat = rollBeat(v, x); r.pitch = rollPitch(v, y);
  for (Id id : clips) {
    auto* c = findClip(s, id); if (!c || !c->midi) continue; int64_t at = s.tempo->beatsToSamples(r.beat); int mid = midiPassAt(*c, at);
    for (int k = std::max(0, mid - 1); k <= std::min(midiPasses(*c) - 1, mid + 1); ++k) {
      auto p = midiPass(*c, *s.tempo, k); if (r.beat >= p.from && r.beat < p.to && !r.clip) { r.clip = id; r.pass = k; } auto& d = *c->midi; double longest = longestNote(d), slack = edge / v.ppb; int best = -1; double bestStart = -1e18;
      for (size_t i = firstNote(d, r.beat - p.beat0 - slack, longest); i < d.notes.size(); ++i) { auto& n = d.notes[i]; double a = p.beat0 + n.beat; if (a > r.beat + slack) break; if (n.pitch != r.pitch) continue; double z = std::min(a + std::max(n.len, 2 / v.ppb), p.to); if (z < r.beat - slack || !noteSpan(n, p, *s.tempo).plays) continue; bool inside = r.beat >= a && r.beat <= z; double key = inside ? a : a - 1e9; if (key > bestStart) { bestStart = key; best = int(i); } }
      if (best >= 0) { auto& n = d.notes[size_t(best)]; double a = rollX(v, p.beat0 + n.beat), z = rollX(v, std::min(p.beat0 + n.beat + n.len, p.to)), e = std::min(edge, (z - a) / 4); r.clip = id; r.pass = k; r.note = best; r.zone = x > z - e ? RollHit::End : x < a + e ? RollHit::Start : RollHit::Body; return r; }
    }
  }
  return r;
}
double snapBeat(const TempoMap& t, double b, const GridSet& g) { return g.on ? gridNear(t, b, g.step()) : b; }
double snapMove(const TempoMap& t, double at, double by, const GridSet& g) { if (!g.on || by == 0) return by; double from = std::fabs(by) < g.step() / 2 ? at : gridNear(t, at + by, g.step()); return from - at; }
void applyDrag(MidiData& d, Picks& p, const NoteDrag& g, const ScaleRef* lock) {
  p.resize(d.notes.size()); if (g.copy && g.kind == NoteDrag::Move) { MidiData c; copyNotes(d, p, c, 0); pasteNotes(d, p, c, 0); }
  switch (g.kind) { case NoteDrag::Move: if (g.semis) transposeNotes(d, p, g.semis, lock); if (g.beats) moveNotes(d, p, g.beats, 0); break; case NoteDrag::Start: resizeNotes(d, p, g.beats, 0); break; case NoteDrag::End: resizeNotes(d, p, 0, g.beats); break; case NoteDrag::Velocity: editVelocity(d, p, {VelocityEdit::Add, double(g.vel)}); break; }
}
void pickBox(const Clip& c, const TempoMap& t, double b0, double b1, int lo, int hi, Picks& p) {
  if (!c.midi) return; auto& d = *c.midi; p.resize(d.notes.size()); if (b0 > b1) std::swap(b0, b1); if (lo > hi) std::swap(lo, hi); double longest = longestNote(d); int a = midiPassAt(c, t.beatsToSamples(b0)), z = midiPassAt(c, t.beatsToSamples(b1));
  for (int k = a; k <= z; ++k) { auto q = midiPass(c, t, k); for (size_t i = firstNote(d, b0 - q.beat0, longest); i < d.notes.size() && q.beat0 + d.notes[i].beat <= b1; ++i) { auto& n = d.notes[i]; if (n.pitch >= lo && n.pitch <= hi && q.beat0 + n.beat + n.len > b0 && noteSpan(n, q, t).plays) p[i] = 1; } }
}
Picks matchPicks(const MidiData& a, const Picks& p, const MidiData& b) {
  Picks o(b.notes.size(), 0); if (a.notes == b.notes) { o = p; o.resize(b.notes.size()); return o; }
  size_t from = 0; for (size_t k = 0; k < a.notes.size() && k < p.size(); ++k) if (p[k]) { while (from < b.notes.size() && b.notes[from].beat < a.notes[k].beat) ++from; for (size_t i = from; i < b.notes.size() && b.notes[i].beat == a.notes[k].beat; ++i) if (!o[i] && b.notes[i] == a.notes[k]) { o[i] = 1; break; } } return o;
}
} // namespace daw
