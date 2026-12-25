#include "core/midi_play.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>
namespace daw {
namespace {
struct Part { std::shared_ptr<const MidiData> d; int64_t start, len, offset, loop, phase, delay; int ch; bool operator==(const Part&) const = default; };
struct Kept { std::vector<Part> parts; std::shared_ptr<const TempoMap> tempo; MidiEvents ev; };
std::mutex g_m; std::deque<Kept> g_kept;
bool lucky(const Note& n, int pass) { // the same note always gets the same roll, whatever is edited around it
  if (n.prob >= 1) return true; uint64_t h; memcpy(&h, &n.beat, 8); h ^= uint64_t(n.pitch) << 56 ^ uint64_t(pass + 1) * 0x9E3779B97F4A7C15ull; h ^= h >> 33; h *= 0xff51afd7ed558ccdull; h ^= h >> 33; h *= 0xc4ceb9fe1a85ec53ull; h ^= h >> 33; return double(h >> 40) / double(1 << 24) < n.prob;
}
int rank(const Event& e) { return e.kind == Event::Off ? 0 : e.kind == Event::On ? 2 : 1; }
void flatten(const Part& pt, const TempoMap& t, std::vector<MidiEvent>& out) {
  Clip c; c.start = pt.start; c.len = pt.len; c.offset = pt.offset; c.loopLen = pt.loop; if (pt.phase) c.extra.set("phase", pt.phase); auto chan = [&](uint8_t ch) { return pt.ch >= 0 ? uint8_t(pt.ch) : ch; };
  static const Event::Kind kinds[] = {Event::CC, Event::Bend, Event::Pressure, Event::PolyPressure, Event::Program};
  for (int k = 0, n = midiPasses(c); k < n; ++k) {
    auto p = midiPass(c, t, k);
    for (auto& x : pt.d->notes) { if (x.mute) continue; auto sp = noteSpan(x, p, t); if (!sp.plays || !lucky(x, k)) continue; out.push_back({sp.on + pt.delay, {0, Event::On, chan(x.ch), x.pitch, float(x.vel) / 127}}); out.push_back({sp.off + pt.delay, {0, Event::Off, chan(x.ch), x.pitch, float(x.relVel) / 127}}); }
    for (auto& x : pt.d->ctl) if (x.kind < 5) { int64_t at = t.beatsToSamples(p.beat0 + x.beat); if (at >= p.a && at < p.z) out.push_back({at + pt.delay, {0, kinds[x.kind], chan(x.ch), x.num, x.v}}); }
  }
}
void addParts(const Track& t, int64_t delay, int ch, std::vector<Part>& v) { for (auto& c : t.clips()) if (c.midi && !c.mute && c.len > 0 && !(c.midi->notes.empty() && c.midi->ctl.empty())) v.push_back({c.midi, c.start, c.len, c.offset, c.loopLen, loopPhase(c), delay, ch}); }
bool soloed(const Session& s, const Track& t) { if (t.solo) return true; for (Id f : {t.folder, t.vca}) for (int k = 0; f && k < 16; ++k) { auto* x = s.track(f); if (!x) break; if (x->solo) return true; f = x->folder ? x->folder : x->vca; } return false; }
bool mutedAbove(const Session& s, const Track& t) { if (t.mute) return true; for (Id f : {t.folder, t.vca}) for (int k = 0; f && k < 16; ++k) { auto* x = s.track(f); if (!x) break; if (x->mute) return true; f = x->folder ? x->folder : x->vca; } return false; }
}
MidiEvents trackMidi(const Session& s, const Track& t) {
  std::vector<Part> parts; addParts(t, 0, -1, parts);
  if (t.kind == TrackKind::Instrument) {
    std::vector<const Track*> in; bool only = false; for (auto& m : s.tracks) if (m->kind == TrackKind::Midi && m->out == t.id && m->active && !mutedAbove(s, *m)) { in.push_back(m.get()); only |= soloed(s, *m); }
    only &= !soloed(s, t); if (only) parts.clear(); for (auto* m : in) if (!only || soloed(s, *m)) addParts(*m, m->delay, midiOut(*m).ch, parts);
  }
  static const MidiEvents none = std::make_shared<std::vector<MidiEvent>>(); if (parts.empty()) return none;
  { std::lock_guard l(g_m); for (size_t k = 0; k < g_kept.size(); ++k) if (g_kept[k].tempo == s.tempo && g_kept[k].parts == parts) return g_kept[k].ev; }
  auto v = std::make_shared<std::vector<MidiEvent>>(); size_t n = 0; for (auto& p : parts) if (!p.loop) n += p.d->notes.size() * 2 + p.d->ctl.size(); v->reserve(n); for (auto& p : parts) flatten(p, *s.tempo, *v);
  std::stable_sort(v->begin(), v->end(), [](auto& a, auto& b) { return a.t != b.t ? a.t < b.t : rank(a.e) < rank(b.e); });
  std::lock_guard l(g_m); g_kept.push_front({std::move(parts), s.tempo, v}); if (g_kept.size() > 256) g_kept.pop_back(); return v;
}
size_t eventsFrom(const std::vector<MidiEvent>& v, int64_t t) { return size_t(std::lower_bound(v.begin(), v.end(), t, [](auto& a, int64_t x) { return a.t < x; }) - v.begin()); }
void chaseMidi(const std::vector<MidiEvent>& v, int64_t t, EventList& out) { // audio-safe: walks back over a bounded stretch and only touches the stack
  uint64_t cc[16][2] = {}; uint16_t bend = 0, press = 0, prog = 0; size_t k = eventsFrom(v, t); int look = 20000; EventList* o = &out; Event found[256]; int n = 0;
  while (k > 0 && look-- > 0 && n < 256) {
    auto& e = v[--k].e; bool fresh = false; uint16_t c = uint16_t(1 << (e.ch & 15));
    switch (e.kind) { case Event::CC: { auto& w = cc[e.ch & 15][e.num >> 6 & 1]; uint64_t b = 1ull << (e.num & 63); fresh = !(w & b); w |= b; break; } case Event::Bend: fresh = !(bend & c); bend |= c; break; case Event::Pressure: fresh = !(press & c); press |= c; break; case Event::Program: fresh = !(prog & c); prog |= c; break; default: break; }
    if (fresh) { found[n] = e; found[n++].frame = 0; }
  }
  for (int pass = 0; pass < 2; ++pass) for (int i = n; i-- > 0;) if ((found[i].kind == Event::Program) == (pass == 0)) o->add(found[i]);
}
MidiOutPort midiOut(const Track& t) { auto& j = t.extra["midiOut"]; return {j["device"].s(), int(std::clamp<int64_t>(j["ch"].i(-1), -1, 15))}; }
void setMidiOut(Track& t, const MidiOutPort& p) { t.extra.set("midiOut", Json::object().set("device", p.device).set("ch", p.ch)); }
MidiInPort midiIn(const Track& t) { auto& j = t.extra["midiIn"]; return {j["device"].s(), int(std::clamp<int64_t>(j["ch"].i(-1), -1, 15))}; }
void setMidiIn(Track& t, const MidiInPort& p) { t.extra.set("midiIn", Json::object().set("device", p.device).set("ch", p.ch)); }
Id liveTarget(const Session& s, const Track& t) { if (t.kind == TrackKind::Instrument) return t.id; if (t.kind != TrackKind::Midi || !t.out) return 0; auto* o = s.track(t.out); return o && o->kind == TrackKind::Instrument ? o->id : 0; }
bool midiSilent(const Session& s, const Track& t) { if (!t.active || mutedAbove(s, t)) return true; if (t.soloSafe || soloed(s, t)) return false; for (auto& x : s.tracks) if (x->solo) return true; return false; }
static uint8_t d7(float v) { return uint8_t(std::clamp(int(std::lround(v * 127)), 0, 127)); }
int midiBytes(const Event& e, uint8_t o[3]) {
  uint8_t c = e.ch & 15; o[1] = e.num & 127; o[2] = d7(e.v);
  switch (e.kind) {
  case Event::On: o[0] = 0x90 | c; if (!o[2]) o[2] = 1; return 3; case Event::Off: o[0] = 0x80 | c; return 3; case Event::CC: o[0] = 0xB0 | c; return 3; case Event::PolyPressure: o[0] = 0xA0 | c; return 3;
  case Event::Bend: { int v = std::clamp(int(std::lround(e.v < 0 ? e.v * 8192 : e.v * 8191)) + 8192, 0, 16383); o[0] = 0xE0 | c; o[1] = uint8_t(v & 127); o[2] = uint8_t(v >> 7); return 3; }
  case Event::Pressure: o[0] = 0xD0 | c; o[1] = o[2]; return 2; case Event::Program: o[0] = 0xC0 | c; return 2; case Event::AllOff: o[0] = 0xB0 | c; o[1] = 123; o[2] = 0; return 3; }
  return 0;
}
bool midiParse(const uint8_t* b, int n, Event& e) {
  if (n < 2 || b[0] < 0x80 || b[0] >= 0xF0) return false; int kind = b[0] & 0xF0; if (kind != 0xC0 && kind != 0xD0 && n < 3) return false; e = {}; e.ch = b[0] & 15; e.num = b[1] & 127; float v = n > 2 ? float(b[2] & 127) / 127 : 0; e.v = v;
  switch (kind) { case 0x80: e.kind = Event::Off; break; case 0x90: e.kind = v > 0 ? Event::On : Event::Off; if (v <= 0) e.v = 64.f / 127; break; case 0xA0: e.kind = Event::PolyPressure; break; case 0xB0: e.kind = Event::CC; break; case 0xC0: e.kind = Event::Program; e.v = 0; break; case 0xD0: e.kind = Event::Pressure; e.v = float(e.num) / 127; e.num = 0; break;
    default: { int x = (b[2] & 127) * 128 + (b[1] & 127) - 8192; e.kind = Event::Bend; e.num = 0; e.v = x < 0 ? float(x) / 8192 : float(x) / 8191; } }
  return true;
}
} // namespace daw
