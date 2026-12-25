#include "io/midifile.h"
#include "core/midi.h"
#include "io/bytes.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
namespace daw {
namespace {
struct RawTrack { std::string name, instrument; std::map<int, MidiFileTrack> ch; double end = 0; };
uint32_t varlen(Bytes& b) { uint32_t v = 0; for (int k = 0; k < 4; ++k) { uint8_t c = b.u8(); v = v << 7 | (c & 127); if (!(c & 128)) return v; } b.bad = true; return v; }
std::string trimmedText(Bytes& m) { return m.text(m.left()); }
void putVar(std::string& o, uint32_t v) { char t[5]; int n = 0; v = std::min(v, 0x0FFFFFFFu); do { t[n++] = char(v & 127); v >>= 7; } while (v); while (n--) o += char(t[n] | (n ? 0x80 : 0)); }
}
bool readMidi(const std::string& bytes, MidiFile& f, std::string* err) {
  auto bad = [&](const char* m) { if (err) *err = m; return false; }; f = {}; Bytes b{std::string_view(bytes)}; if (b.is("RIFF")) { size_t k = bytes.find("MThd"); if (k == bytes.npos) return bad("This is not a MIDI file."); b.seek(k); } // RMID wrapper
  if (!b.is("MThd")) return bad("This is not a MIDI file."); b.skip(4); uint32_t hl = b.be32(); Bytes h = b.sub(hl); int format = h.be16(); h.be16(); int div = h.be16(); if (h.bad) return bad("The MIDI file is cut short."); double perBeat = div; bool smpte = div & 0x8000; if (smpte) { int fps = 256 - (div >> 8); perBeat = (fps == 29 ? 30000.0 / 1001 : fps) * (div & 255) / 2; } if (!(perBeat > 0)) return bad("The MIDI file's timing is damaged."); f.division = smpte ? 0 : div; // timecode-based files count seconds, which are two beats at 120
  std::map<double, TempoPoint> tempo; std::vector<std::pair<double, std::pair<int, int>>> meter; double shift = 0; size_t notes = 0;
  for (int n = 0; b.left() >= 8 && n < 65536; ++n) {
    bool mine = b.is("MTrk"); b.skip(4); uint32_t len = b.be32(); if (b.bad) break; if (len > b.left()) f.notes.push_back("The file is cut short, so the end is missing."); Bytes t = b.sub(len); if (!mine) { --n; continue; }
    RawTrack r; int64_t tick = 0; int run = 0; std::map<int, std::vector<std::pair<double, int>>> on; double base = format == 2 ? shift : 0; auto close = [&](int c, int key, double at, int rel) { auto& q = on[c << 7 | key]; if (q.empty()) return; auto [s, v] = q.front(); q.erase(q.begin()); Note x; x.beat = s; x.len = std::max(1.0 / 960, at - s); x.pitch = uint8_t(key); x.vel = uint8_t(v); x.relVel = uint8_t(rel); x.ch = uint8_t(c); r.ch[c].data.notes.push_back(x); };
    while (!t.end()) {
      uint32_t d = varlen(t); if (t.bad) break; tick += d; double at = base + double(tick) / perBeat; if (t.end()) break; int st = t.p[t.at]; if (st & 0x80) t.u8(); else { if (!run) break; st = run; } if (st < 0xF0) run = st; int c = st & 15; r.end = std::max(r.end, at);
      if (st == 0xFF) {
        int ty = t.u8(); uint32_t n2 = varlen(t); Bytes m = t.sub(n2); auto text = [&] { return latin1ToUtf8(trimmedText(m)); }; if (ty == 3 && r.name.empty()) r.name = text(); else if (ty == 4 && r.instrument.empty()) r.instrument = text(); else if (ty == 6 || ty == 7) { if (f.markers.size() < 100000) f.markers.emplace_back(at, text()); } else if (ty == 0x51 && m.n >= 3) { uint32_t us = uint32_t(m.be(3)); if (us && !smpte) tempo[at] = {at, 6e7 / us, false}; } else if (ty == 0x58 && m.n >= 2) { int num = m.u8(), p = m.u8(); if (num && num <= 64 && p <= 6) meter.push_back({at, {num, 1 << p}}); } else if (ty == 0x2F) break;
      } else if (st == 0xF0 || st == 0xF7) t.skip(varlen(t)); else if (st > 0xF0) { run = 0; t.skip(st == 0xF2 ? 2 : st == 0xF3 || st == 0xF1 ? 1 : 0); }
      else {
        int a = t.u8() & 127, v = (st >> 4) == 0xC || (st >> 4) == 0xD ? 0 : t.u8() & 127; if (t.bad) break; if (++notes > 5000000) return bad("This MIDI file has too many events to open."); auto& cd = r.ch[c].data.ctl;
        switch (st >> 4) { case 9: if (v) { on[c << 7 | a].push_back({at, v}); break; } [[fallthrough]]; case 8: close(c, a, at, (st >> 4) == 8 ? v : 64); break; case 0xB: if (a < 120) cd.push_back({at, 0, uint8_t(a), uint8_t(c), float(v) / 127}); break; case 0xE: { int w = v << 7 | a; cd.push_back({at, 1, 0, uint8_t(c), w >= 8192 ? float(w - 8192) / 8191.f : float(w - 8192) / 8192.f}); break; } case 0xD: cd.push_back({at, 2, 0, uint8_t(c), float(a) / 127}); break; case 0xA: cd.push_back({at, 3, uint8_t(a), uint8_t(c), float(v) / 127}); break; case 0xC: cd.push_back({at, 4, uint8_t(a), uint8_t(c), float(a)}); break; default: break; }
      }
    }
    int hung = 0; for (auto& [k, q] : on) while (!q.empty()) { ++hung; close(k >> 7, k & 127, r.end, 64); } if (hung) f.notes.push_back(std::to_string(hung) + (hung == 1 ? " note was" : " notes were") + " never ended, so " + (hung == 1 ? "it stops" : "they stop") + " at the end of the track."); if (format == 2) shift = r.end;
    int parts = 0; for (auto& [c, x] : r.ch) parts += !x.data.notes.empty() || !x.data.ctl.empty(); bool split = format == 0 && parts > 1; MidiFileTrack all; all.name = r.name; all.instrument = r.instrument; all.length = r.end;
    for (auto& [c, x] : r.ch) if (split) { if (x.data.notes.empty() && x.data.ctl.empty()) continue; x.name = c == 9 ? "Drums" : "Channel " + std::to_string(c + 1); x.length = r.end; sortMidi(x.data); f.tracks.push_back(std::move(x)); } else { auto& d = all.data; d.notes.insert(d.notes.end(), x.data.notes.begin(), x.data.notes.end()); d.ctl.insert(d.ctl.end(), x.data.ctl.begin(), x.data.ctl.end()); }
    if (!split && (!all.data.notes.empty() || !all.data.ctl.empty())) { sortMidi(all.data); if (all.name.empty()) all.name = all.instrument.empty() ? "MIDI " + std::to_string(f.tracks.size() + 1) : all.instrument; f.tracks.push_back(std::move(all)); }
  }
  f.hasTempo = !tempo.empty() || !meter.empty(); if (tempo.empty() || tempo.begin()->first > 0) tempo[0] = {0, 120, false}; for (auto& [k, v] : tempo) f.tempo.push_back(v); std::stable_sort(meter.begin(), meter.end(), [](auto& a, auto& b) { return a.first < b.first; });
  f.meter = {{0, 4, 4}}; for (auto& [at, m] : meter) { TempoMap tm({}, f.meter, 48000); int bar = tm.barAt(at); if (at - tm.barStart(bar) > 1e-6) ++bar; if (f.meter.back().bar == bar) f.meter.back() = {bar, m.first, m.second}; else if (f.meter.back().num != m.first || f.meter.back().den != m.second) f.meter.push_back({bar, m.first, m.second}); }
  std::stable_sort(f.markers.begin(), f.markers.end(), [](auto& a, auto& b) { return a.first < b.first; }); if (f.tracks.empty() && !f.hasTempo && f.markers.empty()) return bad("There are no notes in this MIDI file."); return true;
}
std::string writeMidi(const MidiFile& f) {
  struct Ev { int64_t t; int order; std::string d; }; auto tick = [](double b) { return int64_t(std::llround(std::clamp(b, 0.0, 200000.0) * 960)); }; auto meta = [](int ty, const std::string& d) { std::string o{char(0xFF), char(ty)}; putVar(o, uint32_t(d.size())); return o + d; };
  auto chunk = [&](std::vector<Ev>& e, int64_t end) { std::stable_sort(e.begin(), e.end(), [](auto& a, auto& b) { return a.t != b.t ? a.t < b.t : a.order < b.order; }); std::string o; int64_t at = 0; for (auto& x : e) { putVar(o, uint32_t(x.t - at)); at = x.t; o += x.d; } putVar(o, uint32_t(std::max<int64_t>(0, end - at))); o += meta(0x2F, ""); return ByteOut().str("MTrk").be(o.size(), 4).s + o; };
  std::vector<Ev> e; for (auto& t : f.tempo) { uint32_t us = uint32_t(std::clamp(std::llround(6e7 / t.bpm), 1ll, 0xFFFFFFll)); e.push_back({tick(t.beat), 0, meta(0x51, ByteOut().be(us, 3).s)}); } TempoMap tm({}, f.meter, 48000); for (auto& m : tm.meters()) { int p = 0; while ((1 << (p + 1)) <= m.den) ++p; e.push_back({tick(tm.barStart(m.bar)), 1, meta(0x58, ByteOut().u8(m.num).u8(p).u8(24).u8(8).s)}); } for (auto& [b, n] : f.markers) e.push_back({tick(b), 2, meta(6, n)});
  std::string o = ByteOut().str("MThd").be(6, 4).be(1, 2).be(f.tracks.size() + 1, 2).be(960, 2).s; o += chunk(e, 0);
  for (auto& t : f.tracks) {
    e.clear(); e.push_back({0, -2, meta(3, t.name)}); if (!t.instrument.empty()) e.push_back({0, -1, meta(4, t.instrument)}); auto msg = [](int a, int b, int c = -1) { std::string s{char(a), char(b & 127)}; if (c >= 0) s += char(c & 127); return s; }; auto u7 = [](float v) { return int(std::lround(std::clamp(v, 0.f, 1.f) * 127)); };
    for (auto& c : t.data.ctl) { int64_t at = tick(c.beat); int ch = c.ch & 15; switch (c.kind) { case 0: e.push_back({at, 1, msg(0xB0 | ch, c.num, u7(c.v))}); break; case 1: { float v = std::clamp(c.v, -1.f, 1.f); int w = 8192 + int(std::lround(v * (v > 0 ? 8191 : 8192))); e.push_back({at, 1, msg(0xE0 | ch, w & 127, w >> 7)}); break; } case 2: e.push_back({at, 1, msg(0xD0 | ch, u7(c.v))}); break; case 3: e.push_back({at, 1, msg(0xA0 | ch, c.num, u7(c.v))}); break; case 4: e.push_back({at, 0, msg(0xC0 | ch, c.num)}); break; default: break; } }
    for (auto& n : t.data.notes) if (!n.mute) { int64_t a = tick(n.beat), z = std::max(a + 1, tick(n.beat + n.len)); e.push_back({a, 3, msg(0x90 | (n.ch & 15), n.pitch, std::max<int>(1, n.vel))}); e.push_back({z, 2, msg(0x80 | (n.ch & 15), n.pitch, n.relVel)}); } o += chunk(e, tick(t.length));
  }
  return o;
}
std::vector<Id> placeMidi(Session& s, const MidiFile& f, const MidiPlace& p) {
  static const uint32_t colours[] = {0xffd38bb0, 0xff9b8bd3, 0xff6a9fb5, 0xff79ad74, 0xffd3a05b, 0xff5fae9b}; if (p.tempo && f.hasTempo && p.at == 0) s.tempo = std::make_shared<TempoMap>(f.tempo, f.meter, s.rate); const TempoMap& tm = *s.tempo; double b0 = tm.samplesToBeats(p.at); std::vector<Id> made; auto end = [&](double len) { double z = b0 + std::max(len, .25); int bar = tm.barAt(z - 1e-6); return tm.beatsToSamples(tm.barStart(bar + 1)); };
  if (p.markers) for (auto& [b, n] : f.markers) { Marker m; m.id = s.newId(); m.t = tm.beatsToSamples(b0 + b); m.name = n.empty() ? "Marker" : n; for (auto& x : s.markers) m.number = std::max(m.number, x.number); ++m.number; s.markers.push_back(m); }
  auto* to = s.track(p.track); if (p.mode != MidiPlace::NewTracks && to && (to->kind == TrackKind::Instrument || to->kind == TrackKind::Midi)) {
    MidiData all; double len = 0; for (auto& t : f.tracks) { all.notes.insert(all.notes.end(), t.data.notes.begin(), t.data.notes.end()); all.ctl.insert(all.ctl.end(), t.data.ctl.begin(), t.data.ctl.end()); len = std::max(len, t.length); } Track* t = s.edit(p.track); auto& cl = t->clips(); int64_t z = end(len);
    Clip* c = nullptr; for (auto& x : cl) if (x.midi && !x.loopLen && x.start <= p.at && x.end() > p.at) c = &x; if (!c) { Clip n; n.id = s.newId(); n.name = f.tracks.empty() ? "MIDI" : f.tracks[0].name; n.start = p.at; n.len = z - p.at; n.midi = std::make_shared<MidiData>(); cl.push_back(n); c = &cl.back(); }
    auto d = std::make_shared<MidiData>(*c->midi); double in = b0 - midiPass(*c, tm, 0).beat0; if (p.mode == MidiPlace::Replace) { double out = in + len; std::erase_if(d->notes, [&](auto& n) { return n.beat >= in - 1e-9 && n.beat < out; }); std::erase_if(d->ctl, [&](auto& n) { return n.beat >= in - 1e-9 && n.beat < out; }); } for (auto n : all.notes) { n.beat += in; d->notes.push_back(n); } for (auto n : all.ctl) { n.beat += in; d->ctl.push_back(n); } sortMidi(*d); int64_t most = INT64_MAX; for (auto& x : cl) if (x.start > c->start) most = std::min(most, x.start); c->len = std::max(c->len, std::min(z, most) - c->start); c->midi = d; made.push_back(c->id); sortClips(cl); return made;
  }
  for (auto& t : f.tracks) { Track n; n.kind = TrackKind::Instrument; n.name = t.name; n.color = colours[s.tracks.size() % 6]; bool drums = !t.data.notes.empty() && std::all_of(t.data.notes.begin(), t.data.notes.end(), [](auto& x) { return x.ch == 9; }); Insert i; i.id = s.newId(); i.type = drums ? "drums" : "synth.sub"; i.name = drums ? "Drums" : "Synth"; n.inserts.push_back(i); Clip c; c.id = s.newId(); c.name = t.name; c.start = p.at; c.len = end(t.length) - p.at; c.midi = std::make_shared<MidiData>(t.data); made.push_back(c.id); n.clips().push_back(c); int at = -1; for (size_t k = 0; k < s.tracks.size(); ++k) if (s.tracks[k]->kind == TrackKind::Master) at = int(k); s.add(std::move(n), at); }
  return made;
}
MidiFile midiFromSession(const Session& s, const std::vector<Id>& want, int64_t from, int64_t to) {
  MidiFile f; const TempoMap& tm = *s.tempo; double b0 = tm.samplesToBeats(from), bz = to == INT64_MAX ? 1e9 : tm.samplesToBeats(to); auto& tp = tm.tempos(); f.hasTempo = true;
  for (size_t k = 0; k < tp.size(); ++k) { double z = k + 1 < tp.size() ? tp[k + 1].beat : 1e9; if (!tp[k].ramp || k + 1 == tp.size()) { if (z > b0) f.tempo.push_back({std::max(0.0, tp[k].beat - b0), tp[k].bpm, false}); continue; } for (double b = tp[k].beat; b < z - 1e-9; b += .125) { double e = std::min(b + .125, z), sec = tm.beatsToSec(e) - tm.beatsToSec(b); if (e > b0 && b < bz) f.tempo.push_back({std::max(0.0, b - b0), 60 * (e - b) / sec, false}); } } // each step takes exactly as long as the ramp does there
  int bar0 = tm.barAt(b0); for (auto& m : tm.meters()) { MeterPoint x = m; x.bar = std::max(0, m.bar - bar0); if (!f.meter.empty() && f.meter.back().bar == x.bar) f.meter.back() = x; else f.meter.push_back(x); }
  for (auto& m : s.markers) { double b = tm.samplesToBeats(m.t) - b0; if (b >= 0 && b < bz - b0) f.markers.emplace_back(b, m.name); }
  for (auto& t : s.tracks) { if (!want.empty() && std::find(want.begin(), want.end(), t->id) == want.end()) continue; MidiFileTrack o; o.name = t->name; for (auto& c : t->clips()) if (c.midi && !c.mute) for (int k = 0; k < std::min(midiPasses(c), 20000); ++k) { auto ps = midiPass(c, tm, k); for (auto& n : c.midi->notes) { auto sp = noteSpan(n, ps, tm); if (!sp.plays || n.mute || sp.on < from || sp.on >= to) continue; Note x = n; x.beat = n.beat + ps.beat0 - b0; x.len = std::min(n.beat + n.len + ps.beat0, ps.to) - b0 - x.beat; o.length = std::max(o.length, x.beat + x.len); o.data.notes.push_back(x); } for (auto& n : c.midi->ctl) { double b = n.beat + ps.beat0; if (b < ps.from - 1e-9 || b >= ps.to || b < b0 || b >= bz) continue; auto x = n; x.beat = b - b0; o.length = std::max(o.length, x.beat); o.data.ctl.push_back(x); } } if (o.data.notes.empty() && o.data.ctl.empty()) continue; sortMidi(o.data); f.tracks.push_back(std::move(o)); }
  return f;
}
} // namespace daw
