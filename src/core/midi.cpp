#include "core/midi.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
namespace daw {
constexpr double kShortest = 1.0 / 960;
uint32_t midiRandom(uint32_t& s) { if (!s) s = 0x9E3779B9u; s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
double midiUniform(uint32_t& s) { return double(midiRandom(s)) / 2147483647.5 - 1; }
static double bell(uint32_t& s) { return midiUniform(s) + midiUniform(s) + midiUniform(s); } // close to a normal curve: spread 1, never past 3

int midiPasses(const Clip& c) { return c.loopLen > 0 && c.len > 0 ? int(std::min<int64_t>((c.len + loopPhase(c) + c.loopLen - 1) / c.loopLen, 20000)) : 1; }
MidiPass midiPass(const Clip& c, const TempoMap& t, int k) {
  MidiPass p; p.index = k; p.a = c.start; p.z = c.end(); int64_t zero = c.start;
  if (c.loopLen > 0) { zero += k * c.loopLen - loopPhase(c); p.a = std::max(p.a, zero); p.z = std::min(p.z, zero + c.loopLen); }
  p.beat0 = t.samplesToBeats(zero - c.offset); p.from = t.samplesToBeats(p.a); p.to = t.samplesToBeats(p.z); return p;
}
int midiPassAt(const Clip& c, int64_t s) { return c.loopLen > 0 ? int(std::clamp<int64_t>((s - c.start + loopPhase(c)) / c.loopLen, 0, midiPasses(c) - 1)) : 0; }
NoteSpan noteSpan(const Note& n, const MidiPass& p, const TempoMap& t) {
  NoteSpan r; r.on = t.beatsToSamples(p.beat0 + n.beat); r.plays = r.on >= p.a && r.on < p.z; r.off = std::min(std::max(t.beatsToSamples(p.beat0 + (n.beat + n.len)), r.on + 1), p.z); return r;
}

int pickCount(const Picks& p) { int n = 0; for (auto x : p) n += x != 0; return n; }
void sortMidi(MidiData& d, Picks* p) {
  auto by = [](auto& a, auto& b) { return a.beat < b.beat; };
  if (p) p->resize(d.notes.size());
  if (!std::is_sorted(d.notes.begin(), d.notes.end(), by)) {
    if (!p) std::stable_sort(d.notes.begin(), d.notes.end(), by);
    else {
      std::vector<uint32_t> at(d.notes.size()); std::iota(at.begin(), at.end(), 0u); std::stable_sort(at.begin(), at.end(), [&](uint32_t a, uint32_t b) { return d.notes[a].beat < d.notes[b].beat; });
      std::vector<Note> n(at.size()); Picks q(at.size()); for (size_t k = 0; k < at.size(); ++k) { n[k] = d.notes[at[k]]; q[k] = (*p)[at[k]]; } d.notes.swap(n); p->swap(q);
    }
  }
  if (!std::is_sorted(d.ctl.begin(), d.ctl.end(), by)) std::stable_sort(d.ctl.begin(), d.ctl.end(), by);
}
void pickAll(const MidiData& d, Picks& p, bool on) { p.assign(d.notes.size(), on); }
int addNote(MidiData& d, Picks& p, const Note& n) {
  p.resize(d.notes.size()); auto it = std::upper_bound(d.notes.begin(), d.notes.end(), n.beat, [](double b, const Note& x) { return b < x.beat; }); auto k = it - d.notes.begin();
  d.notes.insert(it, n); p.insert(p.begin() + k, 1); return int(k);
}
void deleteNotes(MidiData& d, Picks& p) {
  p.resize(d.notes.size()); size_t w = 0; for (size_t k = 0; k < d.notes.size(); ++k) if (!p[k]) d.notes[w++] = d.notes[k]; d.notes.resize(w); p.assign(w, 0);
}
template <class F> static void each(MidiData& d, Picks& p, F f) { p.resize(d.notes.size()); for (size_t k = 0; k < p.size(); ++k) if (p[k]) f(d.notes[k]); }
static uint8_t vel7(double v) { return uint8_t(std::clamp(std::lround(v), 1l, 127l)); }
static uint8_t key7(int v) { return uint8_t(std::clamp(v, 0, 127)); }

void moveNotes(MidiData& d, Picks& p, double beats, int semis, double earliest) {
  int lo = 127, hi = 0; double first = 1e18; each(d, p, [&](Note& n) { lo = std::min<int>(lo, n.pitch); hi = std::max<int>(hi, n.pitch); first = std::min(first, n.beat); }); if (first > 1e17) return;
  semis = std::clamp(semis, -lo, 127 - hi); beats = std::max(beats, earliest - first);
  each(d, p, [&](Note& n) { n.pitch = uint8_t(n.pitch + semis); n.beat += beats; }); sortMidi(d, &p);
}
void resizeNotes(MidiData& d, Picks& p, double startBy, double endBy, double shortest) {
  each(d, p, [&](Note& n) { double a = n.beat, z = n.beat + n.len; if (startBy) a = std::min(a + startBy, z - std::min(shortest, n.len)); if (endBy) z = std::max(z + endBy, a + std::min(shortest, n.len)); n.beat = a; n.len = std::max(z - a, kShortest); }); sortMidi(d, &p);
}
void copyNotes(const MidiData& d, const Picks& p, MidiData& out, double from) { out = {}; for (size_t k = 0; k < d.notes.size() && k < p.size(); ++k) if (p[k]) { out.notes.push_back(d.notes[k]); out.notes.back().beat -= from; } }
void pasteNotes(MidiData& d, Picks& p, const MidiData& c, double at) {
  p.assign(d.notes.size(), 0); for (auto n : c.notes) { n.beat += at; d.notes.push_back(n); p.push_back(1); } for (auto k : c.ctl) { k.beat += at; d.ctl.push_back(k); } sortMidi(d, &p);
}

int snapPitch(int v, const ScaleRef& s, int prefer) {
  v = std::clamp(v, 0, 127); if (!(s.mask & 0xfff) || s.has(v)) return v;
  for (int k = 1; k < 12; ++k) { int a = prefer > 0 ? v + k : v - k, b = prefer > 0 ? v - k : v + k; if (a >= 0 && a <= 127 && s.has(a)) return a; if (b >= 0 && b <= 127 && s.has(b)) return b; }
  return v;
}
int stepPitch(int v, int steps, const ScaleRef& s) {
  if (!(s.mask & 0xfff)) return v; int at = v, dir = steps < 0 ? -1 : 1, left = std::abs(steps); if (left && !s.has(at)) { int x = at; while (x >= 0 && x <= 127 && !s.has(x)) x += dir; if (x < 0 || x > 127) return snapPitch(at, s); at = x; --left; } // a note outside the scale reaches it with the first step
  while (left) { int x = at + dir; while (x >= 0 && x <= 127 && !s.has(x)) x += dir; if (x < 0 || x > 127) break; at = x; --left; }
  return at;
}
void transposeNotes(MidiData& d, Picks& p, int semis, const ScaleRef* lock) {
  int lo = 127, hi = 0; each(d, p, [&](Note& n) { lo = std::min<int>(lo, n.pitch); hi = std::max<int>(hi, n.pitch); }); if (lo > hi) return; semis = std::clamp(semis, -lo, 127 - hi);
  each(d, p, [&](Note& n) { n.pitch = key7(lock ? snapPitch(n.pitch + semis, *lock, semis) : n.pitch + semis); });
}
void transposeSteps(MidiData& d, Picks& p, int steps, const ScaleRef& s) { each(d, p, [&](Note& n) { n.pitch = key7(stepPitch(n.pitch, steps, s)); }); }
void snapNotes(MidiData& d, Picks& p, const ScaleRef& s) { each(d, p, [&](Note& n) { n.pitch = key7(snapPitch(n.pitch, s)); }); }
void invertNotes(MidiData& d, Picks& p, const ScaleRef* s) {
  int lo = 127, hi = 0; each(d, p, [&](Note& n) { lo = std::min<int>(lo, n.pitch); hi = std::max<int>(hi, n.pitch); }); each(d, p, [&](Note& n) { int v = lo + hi - n.pitch; n.pitch = key7(s ? snapPitch(v, *s) : v); });
}

void editVelocity(MidiData& d, Picks& p, const VelocityEdit& v) {
  double sum = 0, lo = 1e18, hi = -1e18; int cnt = 0; each(d, p, [&](Note& n) { sum += n.vel; ++cnt; lo = std::min(lo, n.beat); hi = std::max(hi, n.beat); }); if (!cnt) return; double avg = sum / cnt; uint32_t r = v.seed;
  each(d, p, [&](Note& n) {
    double x = n.vel;
    switch (v.mode) { case VelocityEdit::Set: x = v.a; break; case VelocityEdit::Add: x += v.a; break; case VelocityEdit::Scale: x *= v.a / 100; break; case VelocityEdit::Even: x += (avg - x) * v.a / 100; break;
      case VelocityEdit::Ramp: x = v.a + (v.b - v.a) * (hi > lo ? (n.beat - lo) / (hi - lo) : 0); break; case VelocityEdit::Random: x += v.a * midiUniform(r); break; }
    n.vel = vel7(std::clamp(x, double(v.lo), double(std::max(v.lo, v.hi))));
  });
}
void editLength(MidiData& d, Picks& p, const LengthEdit& e) {
  each(d, p, [&](Note& n) { double x = e.mode == LengthEdit::Set ? e.a : e.mode == LengthEdit::Add ? n.len + e.a : n.len * e.a / 100; n.len = std::max(std::clamp(x, e.lo, std::max(e.lo, e.hi)), kShortest); });
}
std::vector<std::vector<int>> chordsOf(const MidiData& d, const Picks& p, double window) {
  std::vector<std::vector<int>> v; double at = -1e18;
  for (size_t k = 0; k < d.notes.size() && k < p.size(); ++k) if (p[k]) { if (v.empty() || d.notes[k].beat - at > window) { v.emplace_back(); at = d.notes[k].beat; } v.back().push_back(int(k)); }
  for (auto& c : v) std::stable_sort(c.begin(), c.end(), [&](int a, int b) { return d.notes[size_t(a)].pitch < d.notes[size_t(b)].pitch; });
  return v;
}
void legatoNotes(MidiData& d, Picks& p, double gap, double window) {
  p.resize(d.notes.size()); auto ch = chordsOf(d, p, window);
  for (size_t k = 0; k + 1 < ch.size(); ++k) { double next = 1e18; for (int i : ch[k + 1]) next = std::min(next, d.notes[size_t(i)].beat); for (int i : ch[k]) { auto& n = d.notes[size_t(i)]; n.len = std::max(next - gap - n.beat, kShortest); } }
}
void strumNotes(MidiData& d, Picks& p, const Strum& s) {
  p.resize(d.notes.size()); auto ch = chordsOf(d, p, s.chordWindow); int turn = 0;
  for (auto& c : ch) {
    if (c.size() < 2) continue; bool down = s.way == Strum::Down || (s.way == Strum::Alternate && turn % 2); ++turn; if (down) std::reverse(c.begin(), c.end());
    double at = 1e18; for (int i : c) at = std::min(at, d.notes[size_t(i)].beat);
    for (size_t k = 0; k < c.size(); ++k) { auto& n = d.notes[size_t(c[k])]; double end = n.beat + n.len, b = at + s.perNote * double(k); if (s.keepEnds) n.len = std::max(end - b, kShortest); n.beat = b; n.vel = vel7(n.vel + s.velocityTilt * double(k) / double(c.size() - 1)); }
  }
  sortMidi(d, &p);
}
void humaniseNotes(MidiData& d, Picks& p, const Humanise& h) {
  uint32_t r = h.seed; each(d, p, [&](Note& n) { double a = bell(r), b = bell(r), c = bell(r); n.beat = std::max(n.beat + a * h.time, std::min(h.earliest, n.beat)); n.vel = vel7(n.vel + b * h.velocity); n.len = std::max(n.len * (1 + c * h.length / 100), kShortest); }); sortMidi(d, &p);
}
void splitNotes(MidiData& d, Picks& p, double at) {
  p.resize(d.notes.size()); size_t cnt = d.notes.size(); for (size_t k = 0; k < cnt; ++k) if (p[k]) { Note n = d.notes[k]; if (at - n.beat < kShortest / 2 || n.beat + n.len - at < kShortest / 2) continue; d.notes[k].len = at - n.beat; n.len -= at - n.beat; n.beat = at; d.notes.push_back(n); p.push_back(1); } sortMidi(d, &p);
}
void chopNotes(MidiData& d, Picks& p, int pieces) {
  p.resize(d.notes.size()); if (pieces < 2) return; size_t cnt = d.notes.size(); for (size_t k = 0; k < cnt; ++k) if (p[k]) { Note n = d.notes[k]; double l = n.len / pieces; d.notes[k].len = l; for (int i = 1; i < pieces; ++i) { Note m = n; m.beat += l * i; m.len = l; d.notes.push_back(m); p.push_back(1); } } sortMidi(d, &p);
}
void joinNotes(MidiData& d, Picks& p) {
  p.resize(d.notes.size()); std::map<int, size_t> first; Picks gone(d.notes.size(), 0);
  for (size_t k = 0; k < d.notes.size(); ++k) if (p[k]) { int key = d.notes[k].ch * 128 + d.notes[k].pitch; auto [it, fresh] = first.emplace(key, k); if (fresh) continue; auto& a = d.notes[it->second]; a.len = std::max(a.len, d.notes[k].beat + d.notes[k].len - a.beat); gone[k] = 1; }
  size_t w = 0; for (size_t k = 0; k < d.notes.size(); ++k) if (!gone[k]) { d.notes[w] = d.notes[k]; p[w++] = p[k]; } d.notes.resize(w); p.resize(w);
}
void removeOverlaps(MidiData& d, Picks& p) {
  p.resize(d.notes.size()); std::map<int, size_t> last; Picks gone(d.notes.size(), 0);
  for (size_t k = 0; k < d.notes.size(); ++k) if (p[k]) {
    int key = d.notes[k].ch * 128 + d.notes[k].pitch; auto it = last.find(key);
    if (it != last.end()) { auto& a = d.notes[it->second]; double room = d.notes[k].beat - a.beat; if (room < kShortest) { a.len = std::max(a.len, d.notes[k].len); gone[k] = 1; continue; } a.len = std::min(a.len, room); }
    last[key] = k;
  }
  size_t w = 0; for (size_t k = 0; k < d.notes.size(); ++k) if (!gone[k]) { d.notes[w] = d.notes[k]; p[w++] = p[k]; } d.notes.resize(w); p.resize(w);
}
int removeDuplicates(MidiData& d, Picks& p, double window) {
  p.resize(d.notes.size()); std::map<int, size_t> last; Picks gone(d.notes.size(), 0); int cnt = 0;
  for (size_t k = 0; k < d.notes.size(); ++k) if (p[k]) { int key = d.notes[k].ch * 128 + d.notes[k].pitch; auto it = last.find(key); if (it != last.end() && d.notes[k].beat - d.notes[it->second].beat <= window) { auto& a = d.notes[it->second]; a.len = std::max(a.len, d.notes[k].len); a.vel = std::max(a.vel, d.notes[k].vel); gone[k] = 1; ++cnt; } else last[key] = k; }
  size_t w = 0; for (size_t k = 0; k < d.notes.size(); ++k) if (!gone[k]) { d.notes[w] = d.notes[k]; p[w++] = p[k]; } d.notes.resize(w); p.resize(w); return cnt;
}
void reverseNotes(MidiData& d, Picks& p) {
  double lo = 1e18, hi = -1e18; each(d, p, [&](Note& n) { lo = std::min(lo, n.beat); hi = std::max(hi, n.beat + n.len); }); each(d, p, [&](Note& n) { n.beat = lo + hi - (n.beat + n.len); }); sortMidi(d, &p);
}
void stretchNotes(MidiData& d, Picks& p, double f, double about) {
  if (!(f > 0)) return; p.resize(d.notes.size()); bool all = pickCount(p) == int(p.size()); each(d, p, [&](Note& n) { n.beat = about + (n.beat - about) * f; n.len = std::max(n.len * f, kShortest); }); if (all) for (auto& c : d.ctl) c.beat = about + (c.beat - about) * f; sortMidi(d, &p);
}
void repeatNotes(MidiData& d, Picks& p, double length, int times) {
  p.resize(d.notes.size()); size_t cnt = d.notes.size(); for (int t = 1; t <= times; ++t) for (size_t k = 0; k < cnt; ++k) if (p[k]) { Note n = d.notes[k]; n.beat += length * t; d.notes.push_back(n); p.push_back(1); } sortMidi(d, &p);
}

void pickNotes(const MidiData& d, Picks& p, const NoteRule& r, bool addTo) {
  p.resize(d.notes.size()); Picks q(d.notes.size(), 0);
  for (size_t k = 0; k < q.size(); ++k) { auto& n = d.notes[k]; q[k] = n.pitch >= r.loPitch && n.pitch <= r.hiPitch && n.vel >= r.loVel && n.vel <= r.hiVel && n.len >= r.loLen - 1e-9 && n.len <= r.hiLen + 1e-9 && (r.ch < 0 || n.ch == r.ch) && n.beat >= r.from && n.beat < r.to && (!r.outside || !r.outside->has(n.pitch)); }
  if (r.which != NoteRule::Any) { auto ch = chordsOf(d, q, 1.0 / 32); std::fill(q.begin(), q.end(), 0); for (auto& c : ch) q[size_t(r.which == NoteRule::Highest ? c.back() : c.front())] = 1; }
  if (addTo) for (size_t k = 0; k < q.size(); ++k) q[k] |= p[k]; p.swap(q);
}
double longestNote(const MidiData& d) { double m = 0; for (auto& n : d.notes) m = std::max(m, n.len); return m; }
size_t firstNote(const MidiData& d, double from, double longest) { return size_t(std::lower_bound(d.notes.begin(), d.notes.end(), from - longest, [](const Note& n, double b) { return n.beat < b; }) - d.notes.begin()); }
int notesAt(const MidiData& d, double b, std::vector<int>& out) { out.clear(); for (size_t k = 0; k < d.notes.size() && d.notes[k].beat <= b; ++k) if (b < d.notes[k].beat + d.notes[k].len) out.push_back(int(k)); return int(out.size()); }

const Clip* findClip(const Session& s, Id id, const Track** owner) { for (auto& t : s.tracks) for (auto& c : t->clips()) if (c.id == id) { if (owner) *owner = t.get(); return &c; } return nullptr; }
Clip* findClip(Session& s, Id id, Track** owner) { const Track* o = nullptr; if (!findClip(static_cast<const Session&>(s), id, &o)) return nullptr; Track* t = s.edit(o->id); if (owner) *owner = t; for (auto& c : t->clips()) if (c.id == id) return &c; return nullptr; }
std::shared_ptr<MidiData> copyMidi(const Clip& c) { return c.midi ? std::make_shared<MidiData>(*c.midi) : std::make_shared<MidiData>(); }
Clip makeMidiClip(Session& s, int64_t start, int64_t len, const std::string& name) { Clip c; c.id = s.newId(); c.name = name; c.start = start; c.len = len; c.midi = std::make_shared<MidiData>(); return c; }
bool playsMidi(const Track& t) { return t.kind == TrackKind::Midi || t.kind == TrackKind::Instrument; }

// One stretch [a, b) of a clip as a clip of its own. A loop remembers how far into its round the cut fell.
static Clip pieceOf(Session& s, const Clip& c, int64_t a, int64_t b, bool keepId) {
  Clip n = c; if (!keepId) n.id = s.newId(); int64_t d = a - c.start; n.start = a; n.len = b - a;
  if (c.loopLen > 0) n.extra.set("phase", (loopPhase(c) + d) % c.loopLen); else n.offset = c.reverse ? c.offset + (c.end() - b) : c.offset + d;
  if (d > 0) n.in = {}; if (b < c.end()) n.out = {}; n.in.len = std::min(n.in.len, n.len); n.out.len = std::min(n.out.len, n.len); if (n.sync >= 0) { n.sync -= d; if (n.sync < 0 || n.sync >= n.len) n.sync = -1; }
  if (!c.gain.empty()) { n.gain.clear(); n.gain.push_back({0, curveAt(c.gain, d, 0), Shape::Linear}); for (auto& p : c.gain) { if (p.t <= d) n.gain[0].shape = p.t == d ? p.shape : Shape::Linear; else if (p.t < d + n.len) n.gain.push_back({p.t - d, p.v, p.shape}); } n.gain.push_back({n.len, curveAt(c.gain, d + n.len, 0), Shape::Linear}); }
  return n;
}
void carveClips(Session& s, std::vector<Clip>& v, int64_t a, int64_t b) {
  if (b <= a) return; std::vector<Clip> o;
  for (auto& c : v) { if (c.end() <= a || c.start >= b) { o.push_back(c); continue; } bool left = c.start < a; if (left) o.push_back(pieceOf(s, c, c.start, a, true)); if (c.end() > b) o.push_back(pieceOf(s, c, b, c.end(), !left)); }
  sortClips(o); v.swap(o);
}
bool unrollLoop(Clip& c, const TempoMap& t) {
  if (!c.midi || c.loopLen <= 0) return false; auto d = std::make_shared<MidiData>(); double zero = midiPass(c, t, 0).beat0;
  for (int k = 0; k < midiPasses(c); ++k) {
    auto p = midiPass(c, t, k); double by = p.beat0 - zero;
    for (auto n : c.midi->notes) { auto sp = noteSpan(n, p, t); if (!sp.plays) continue; double end = std::min(n.beat + n.len + by, p.to - zero); n.beat += by; n.len = std::max(end - n.beat, 1e-6); d->notes.push_back(n); }
    for (auto x : c.midi->ctl) { int64_t at = t.beatsToSamples(p.beat0 + x.beat); if (at >= p.a && at < p.z) { x.beat += by; d->ctl.push_back(x); } }
  }
  sortMidi(*d); c.offset += loopPhase(c); c.midi = d; c.loopLen = 0; c.extra.set("phase", 0); return true;
}
} // namespace daw
