// One clip and one playlist.
#include "core/edit.h"
#include <algorithm>
#include <cmath>
namespace daw {
EditHooks& editHooks() { static EditHooks h; return h; }
Json withoutKey(const Json& j, std::string_view key) { Json o; for (auto& [k, v] : j.obj()) if (k != key) o.set(k, v); return o; }
static int64_t wrap(int64_t v, int64_t n) { v %= n; return v < 0 ? v + n : v; }
static void setPhase(Clip& c, int64_t p) { if (p) c.extra.set("phase", p); else c.extra = withoutKey(c.extra, "phase"); }
static const char* fadeKey(bool in) { return in ? "fadeIn" : "fadeOut"; }
static void dropFade(Clip& c, bool in) { (in ? c.in : c.out).len = 0; c.extra = withoutKey(c.extra, fadeKey(in)); }
static void wholeFade(Clip& c, bool in) { // forgets that a fade was once cut
  Json j = c.extra[fadeKey(in)]; if (!j.isObj()) return; j = withoutKey(withoutKey(j, "a"), "b"); if (j.isNull()) c.extra = withoutKey(c.extra, fadeKey(in)); else c.extra.set(fadeKey(in), j);
}
static void cutFade(Clip& c, bool in, int64_t gone, int64_t len) { // gone: samples cut from its silent end. len: what is left of the clip
  Fade& f = in ? c.in : c.out; if (f.len <= 0 || gone >= f.len) { dropFade(c, in); return; }
  int64_t left = std::min(f.len - gone, len); if (!gone && left == f.len) return;
  Json j = c.extra[fadeKey(in)]; double a = j["a"].d(0), b = j["b"].d(1), n = double(f.len); j.set("a", a + (b - a) * double(gone) / n).set("b", a + (b - a) * double(gone + left) / n); c.extra.set(fadeKey(in), j); f.len = left;
}
Clip unrollMidi(const Session& s, const Clip& c) {
  if (!c.midi || c.loopLen <= 0) return c; auto& m = *s.tempo; auto o = std::make_shared<MidiData>(); double b0 = beatAt(m, c.start);
  for (int64_t r = 0; r * c.loopLen < c.len && r < 20000; ++r) {
    int64_t a = c.start + r * c.loopLen, z = std::min(a + c.loopLen, c.end()); double base = beatAt(m, a - c.offset), za = beatAt(m, z);
    for (Note n : c.midi->notes) { double at = base + n.beat; int64_t t = m.beatsToSamples(at); if (t < a || t >= z) continue; n.len = std::min(n.len, za - at); n.beat = at - b0; o->notes.push_back(n); }
    for (MidiCtl k : c.midi->ctl) { double at = base + k.beat; int64_t t = m.beatsToSamples(at); if (t < a || t >= z) continue; k.beat = at - b0; o->ctl.push_back(k); }
  }
  auto by = [](auto& a, auto& b) { return a.beat < b.beat; }; std::stable_sort(o->notes.begin(), o->notes.end(), by); std::stable_sort(o->ctl.begin(), o->ctl.end(), by);
  Clip x = c; x.midi = std::move(o); x.offset = 0; x.loopLen = 0; return x;
}
// Both edges move: d samples off the front, e off the back. Under 0 shows more.
static void shiftEdges(Clip& c, int64_t d, int64_t e) {
  if (c.loopLen > 0) { if (!c.midi) setPhase(c, wrap(loopPhase(c) + d, c.loopLen)); } else c.offset += c.reverse ? e : d;
  for (auto& p : c.gain) p.t -= d; c.start += d; c.len -= d + e; if (c.sync >= 0) { c.sync -= d; if (c.sync < 0 || c.sync > c.len) c.sync = -1; }
}
Clip sliceClip(const Session& s, const Clip& src, int64_t a, int64_t b) {
  a = std::max(a, src.start); b = std::min(b, src.end()); int64_t d = a - src.start, e = src.end() - b; if (d <= 0 && e <= 0) return src;
  Clip c = src.midi && src.loopLen > 0 && d > 0 ? unrollMidi(s, src) : src; if (b <= a) { c.len = 0; return c; }
  c.in.len = std::min(c.in.len, c.len); c.out.len = std::min(c.out.len, c.len); cutFade(c, true, d, b - a); cutFade(c, false, e, b - a); shiftEdges(c, d, e); if (d) c.extra = withoutKey(c.extra, "xfade"); return c;
}
void clipReach(const Session& s, const Clip& c, int64_t& lo, int64_t& hi) {
  lo = 0; hi = int64_t(1) << 50; if (c.midi || c.loopLen > 0) return; auto* m = s.findMedia(c.media); if (!m) { if (c.media) { lo = c.start; hi = c.end(); } return; }
  int64_t left = c.reverse ? m->frames - c.offset - c.len : c.offset, right = c.reverse ? c.offset : m->frames - c.offset - c.len;
  lo = std::max<int64_t>(0, c.start - std::max<int64_t>(0, left)); hi = c.end() + std::max<int64_t>(0, right);
}
void trimClip(const Session& s, Clip& c, int64_t a, int64_t b) {
  if (c.midi && c.loopLen > 0 && a != c.start) c = unrollMidi(s, c);
  int64_t lo, hi; clipReach(s, c, lo, hi); a = std::clamp(a, std::min(lo, c.start), std::max(c.start, hi - 1)); b = std::clamp(b, a + 1, std::max(hi, a + 1)); int64_t d = a - c.start, e = c.end() - b; if (!d && !e) return;
  if (d) { wholeFade(c, true); c.extra = withoutKey(c.extra, "xfade"); } if (e) wholeFade(c, false); shiftEdges(c, d, e);
  c.in.len = std::min(c.in.len, c.len); c.out.len = std::min(c.out.len, c.len); if (c.in.len + c.out.len > c.len) (d ? c.in.len : c.out.len) = c.len - (d ? c.out.len : c.in.len);
}
void moveClip(const Session& s, Clip& c, int64_t start) {
  if (start == c.start) return; if (!c.midi) { c.start = start; return; }
  auto& m = *s.tempo; double d = beatAt(m, start) - beatAt(m, c.start); auto to = [&](int64_t t) { int64_t was = t - c.start, now = m.beatsToSamples(beatAt(m, t) + d) - start; return std::llabs(now - was) <= 1 ? was : now; };
  int64_t len = std::max<int64_t>(1, to(c.end())), off = -to(c.start - c.offset), loop = c.loopLen > 0 ? std::max<int64_t>(1, to(c.start + c.loopLen)) : 0; c.start = start; c.len = len; c.offset = off; c.loopLen = loop;
}
const Clip* findClip(const Session& s, Id id, const Track** t, int* list) {
  if (id) for (auto& x : s.tracks) for (size_t l = 0; l < x->lists.size(); ++l) for (auto& c : x->lists[l].clips) if (c.id == id) { if (t) *t = x.get(); if (list) *list = int(l); return &c; }
  return nullptr;
}
bool canHold(const Track& t, const Clip& c) { if (c.midi) return t.kind == TrackKind::Midi || t.kind == TrackKind::Instrument; return t.kind == TrackKind::Audio || t.kind == TrackKind::Video; }

bool crossed(const Clip& a, const Clip& b) { int64_t n = a.end() - b.start; return n > 0 && a.start <= b.start && a.end() <= b.end() && a.len + b.len > 2 * n && a.out.len >= n && b.in.len >= n; }
int64_t crossCut(const Clip& a, const Clip& b) { int64_t n = a.end() - b.start; return b.start + std::clamp<int64_t>(b.extra["xfade"].i(n / 2), 0, n); }
void openCross(const Session& s, Clip& a, Clip& b, int64_t at) { at = std::clamp(at, std::max(b.start, a.start + 1), std::min(a.end(), b.end() - 1)); dropFade(a, false); dropFade(b, true); trimClip(s, a, a.start, at); trimClip(s, b, at, b.end()); }
void openCrossesAt(const Session& s, std::vector<Clip>& v, int64_t a, int64_t b) {
  for (size_t k = 0; k + 1 < v.size(); ++k) { if (crossed(v[k], v[k + 1]) && a > v[k + 1].start && a <= v[k].end()) openCross(s, v[k], v[k + 1], a); if (crossed(v[k], v[k + 1]) && b >= v[k + 1].start && b < v[k].end()) openCross(s, v[k], v[k + 1], b); }
}
void clearRange(Session& s, std::vector<Clip>& v, int64_t a, int64_t b) {
  if (b <= a) return; openCrossesAt(s, v, a, b);
  std::vector<Clip> o; o.reserve(v.size() + 1); bool split = false;
  for (auto& c : v) {
    if (c.end() <= a || c.start >= b) { o.push_back(std::move(c)); continue; }
    if (c.start < a) o.push_back(sliceClip(s, c, c.start, a)); if (c.end() > b) { Clip r = sliceClip(s, c, b, c.end()); if (c.start < a) { r.id = s.newId(); split = true; } o.push_back(std::move(r)); }
  }
  v = std::move(o); if (split) sortClips(v);
}
void placeClips(Session& s, std::vector<Clip>& v, std::vector<Clip> add) { for (auto& c : add) clearRange(s, v, c.start, c.end()); for (auto& c : add) v.push_back(std::move(c)); sortClips(v); }
bool healPair(Clip& a, const Clip& b) {
  if (a.gainDb != b.gainDb || a.mute != b.mute || a.lock || b.lock) return false;
  if (a.midi || b.midi) { if (a.midi != b.midi || a.end() != b.start || a.loopLen || b.loopLen || a.start - a.offset != b.start - b.offset) return false; } else if (!joins(a, b)) return false;
  auto same = [&](const Clip& x, const Clip& y, bool in) { return fadeCurve(x, in).shape == fadeCurve(y, in).shape && fadeCurve(x, in).own == fadeCurve(y, in).own; };
  Fade in = a.in, out = b.out; Json fi = a.extra["fadeIn"], fo = b.extra["fadeOut"];
  if (b.in.len) { if (a.in.len < a.len || !same(a, b, true) || std::fabs(fadeCurve(a, true).b - fadeCurve(b, true).a) > 1e-6f) return false; in.len = a.len + b.in.len; fi = a.extra["fadeIn"]; fi.set("a", fi["a"].d(0)).set("b", b.extra["fadeIn"]["b"].d(1)); } // one fade that was cut in two
  if (a.out.len) { if (b.out.len < b.len || !same(a, b, false) || std::fabs(fadeCurve(b, false).b - fadeCurve(a, false).a) > 1e-6f) return false; out.len = b.len + a.out.len; fo.set("a", fo["a"].d(0)).set("b", a.extra["fadeOut"]["b"].d(1)); }
  Curve g = a.gain, h = b.gain; for (auto& p : h) p.t += a.len;
  if (g != h) { float l = curveAt(g, a.len - 1, 0), r = curveAt(h, a.len, 0); if (!g.empty()) { anchorCurve(g, a.len); while (!g.empty() && g.back().t > a.len) g.pop_back(); } if (!h.empty()) { anchorCurve(h, a.len); while (!h.empty() && h.front().t < a.len) h.erase(h.begin()); } if (g.empty()) g.push_back({a.len, l, Shape::Linear}); if (h.empty()) h.push_back({a.len, r, Shape::Linear}); g.insert(g.end(), h.begin(), h.end()); tidyCurve(g); }
  auto key = [&](const char* k, Json j) { double x = j["a"].d(0), y = j["b"].d(1); if (j.isObj() && std::fabs(x) < 1e-9 && std::fabs(y - 1) < 1e-9) j = withoutKey(withoutKey(j, "a"), "b"); if (j.isNull()) a.extra = withoutKey(a.extra, k); else a.extra.set(k, j); }; key("fadeIn", fi); key("fadeOut", fo);
  if (a.sync < 0 && b.sync >= 0) a.sync = b.sync + a.len; if (a.reverse && a.loopLen <= 0) a.offset = b.offset; a.gain = std::move(g); a.in = in; a.out = out; a.len += b.len; return true;
}
} // namespace daw
