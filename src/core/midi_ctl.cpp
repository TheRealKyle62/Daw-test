#include "core/midi_ctl.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
namespace daw {
bool inLane(const MidiCtl& c, const CtlId& i) { return c.kind == i.kind && c.ch == i.ch && (i.kind == 1 || i.kind == 2 || i.kind == 4 || c.num == i.num); }
std::string ctlName(int kind, int num) {
  static const std::map<int, const char*> n{{0, "Bank"}, {1, "Modulation"}, {2, "Breath"}, {4, "Foot pedal"}, {5, "Glide time"}, {7, "Volume"}, {8, "Balance"}, {10, "Pan"}, {11, "Expression"}, {64, "Sustain pedal"}, {65, "Glide"}, {66, "Sostenuto"}, {67, "Soft pedal"}, {68, "Legato"}, {71, "Resonance"}, {72, "Release"}, {73, "Attack"}, {74, "Brightness"}, {75, "Decay"}, {91, "Reverb send"}, {93, "Chorus send"}};
  if (kind == 1) return "Pitch bend"; if (kind == 2) return "Aftertouch"; if (kind == 3) return "Key pressure"; if (kind == 4) return "Program"; auto i = n.find(num); return i == n.end() ? "CC " + std::to_string(num) : i->second;
}
float ctlLow(const CtlId& i) { return i.kind == 1 ? -1.f : 0.f; }
float ctlRest(const CtlId& i) { return i.kind ? 0.f : i.num == 7 ? 100.f / 127 : i.num == 8 || i.num == 10 || i.num == 74 ? 64.f / 127 : i.num == 11 ? 1.f : 0.f; }
float ctlRound(const CtlId& i, float v) { if (i.kind == 1) { v = std::clamp(v, -1.f, 1.f); return v < 0 ? std::round(v * 8192) / 8192 : std::round(v * 8191) / 8191; } return std::round(std::clamp(v, 0.f, 1.f) * 127) / 127; }
float ctlCurveAt(const CtlCurve& c, double b, float before) {
  auto it = std::upper_bound(c.begin(), c.end(), b, [](double x, auto& p) { return x < p.beat; }); if (it == c.begin()) return before; if (it == c.end()) return c.back().v; auto &p = it[-1], &q = *it; return p.v + (q.v - p.v) * shapeAt(p.shape, float((b - p.beat) / (q.beat - p.beat)));
}
void renderCurve(const CtlCurve& c, const CtlId& id, std::vector<MidiCtl>& out) {
  float last = 9; auto put = [&](double b, float v) { v = ctlRound(id, v); if (v != last) { out.push_back({b, id.kind, id.num, id.ch, v}); last = v; } };
  for (size_t k = 0; k < c.size(); ++k) { put(c[k].beat, c[k].v); if (k + 1 == c.size() || c[k].shape == Shape::Hold || c[k].v == c[k + 1].v) continue; for (double b = c[k].beat + 1.0 / 96; b < c[k + 1].beat - 1e-6; b += 1.0 / 96) put(b, ctlCurveAt(c, b, 0)); }
}
CtlCurve thinCurve(const CtlCurve& c, float tol) {
  if (c.size() < 3) return c; std::vector<uint8_t> keep(c.size(), 0); keep.front() = keep.back() = 1; for (size_t k = 0; k < c.size(); ++k) if (c[k].shape != Shape::Linear) { keep[k] = 1; if (k + 1 < c.size()) keep[k + 1] = 1; }
  std::vector<std::pair<size_t, size_t>> todo; size_t a = 0; for (size_t k = 1; k < c.size(); ++k) if (keep[k]) { todo.push_back({a, k}); a = k; }
  while (!todo.empty()) { auto [i, j] = todo.back(); todo.pop_back(); float worst = tol; size_t at = 0; for (size_t k = i + 1; k < j; ++k) { double x = c[j].beat > c[i].beat ? (c[k].beat - c[i].beat) / (c[j].beat - c[i].beat) : 0; float e = std::fabs(c[k].v - float(c[i].v + (c[j].v - c[i].v) * x)); if (e > worst) { worst = e; at = k; } } if (at) { keep[at] = 1; todo.push_back({i, at}); todo.push_back({at, j}); } }
  CtlCurve o; for (size_t k = 0; k < c.size(); ++k) if (keep[k]) o.push_back(c[k]); return o;
}
static std::string laneKey(const CtlId& i) { return std::to_string(i.kind) + ":" + std::to_string(i.num) + ":" + std::to_string(i.ch); }
CtlCurve laneCurve(const Clip& c, const CtlId& id) {
  CtlCurve v; if (!c.midi) return v; std::vector<MidiCtl> ev, made; for (auto& x : c.midi->ctl) if (inLane(x, id)) ev.push_back(x);
  for (auto& p : c.extra["lanes"][laneKey(id)].arr()) if (p.size() >= 3) v.push_back({p.arr()[0].d(), p.arr()[1].f(), Shape(std::clamp<int64_t>(p.arr()[2].i(), 0, int(Shape::Hold)))});
  if (!v.empty()) { renderCurve(v, id, made); bool same = made.size() == ev.size(); for (size_t k = 0; same && k < made.size(); ++k) same = made[k].beat == ev[k].beat && made[k].v == ev[k].v; if (same) return v; v.clear(); }
  bool few = ev.size() <= 64 || id.kind == 4 || (id.kind == 0 && id.num >= 64 && id.num <= 69); for (auto& x : ev) { if (!v.empty() && x.beat <= v.back().beat) v.back().v = x.v; else v.push_back({x.beat, x.v, few ? Shape::Hold : Shape::Linear}); } return few ? v : thinCurve(v, .75f / 127);
}
void setLaneCurve(Clip& c, const CtlId& id, CtlCurve p) {
  std::stable_sort(p.begin(), p.end(), [](auto& a, auto& b) { return a.beat < b.beat; }); for (size_t k = 1; k < p.size();) if (p[k].beat <= p[k - 1].beat) p.erase(p.begin() + long(k) - 1); else ++k;
  auto d = copyMidi(c); std::erase_if(d->ctl, [&](auto& x) { return inLane(x, id); }); renderCurve(p, id, d->ctl); sortMidi(*d); c.midi = d; Json a = Json::array(); for (auto& x : p) a.push(Json::array().push(x.beat).push(double(x.v)).push(int(x.shape))); Json l = c.extra["lanes"]; l.set(laneKey(id), a); c.extra.set("lanes", l);
}
CtlCurve replaceSpan(const CtlCurve& c, double a, double z, const CtlCurve& with, float before) {
  CtlCurve o; for (auto& p : c) if (p.beat < a) o.push_back(p); if (!o.empty() && !with.empty() && a < with.front().beat - 1e-9) o.push_back({a, ctlCurveAt(c, a, before), Shape::Hold}); for (auto& p : with) o.push_back(p);
  bool any = false; for (auto& p : c) any |= p.beat <= z; if (any && !with.empty()) { float v = ctlCurveAt(c, z, before); Shape s = Shape::Linear; for (auto& p : c) if (p.beat <= z) s = p.shape; if (o.back().beat < z) o.push_back({z, v, s}); else if (o.back().beat == z) o.back().shape = s; } for (auto& p : c) if (p.beat > z) o.push_back(p); return o;
}
std::vector<CtlId> lanesIn(const MidiData& d) { std::set<std::tuple<int, int, int>> s; for (auto& c : d.ctl) s.insert({c.kind, c.kind == 0 || c.kind == 3 ? c.num : 0, c.ch}); std::vector<CtlId> v; for (auto [k, n, c] : s) v.push_back({uint8_t(k), uint8_t(n), uint8_t(c)}); return v; }
bool isMpe(const MidiData& d) { int first = -1; for (auto& n : d.notes) { if (first < 0) first = n.ch; else if (n.ch != first) return true; } return false; }
void spreadMpe(MidiData& d) {
  double end[16]; std::fill(end, end + 16, -1e18); int turn = 0; auto old = d.notes; for (auto& n : d.notes) { int best = -1; for (int k = 0; k < 15; ++k) { int c = 1 + (turn + k) % 15; if (end[c] <= n.beat) { best = c; break; } } if (best < 0) best = 1 + int(std::min_element(end + 1, end + 16) - (end + 1)); n.ch = uint8_t(best); end[best] = n.beat + n.len; turn = best; }
  std::vector<MidiCtl> c; for (auto& x : d.ctl) { if (x.kind == 3) { for (size_t k = 0; k < old.size(); ++k) if (old[k].pitch == x.num && old[k].ch == x.ch && x.beat >= old[k].beat && x.beat < old[k].beat + old[k].len) c.push_back({x.beat, 2, 0, d.notes[k].ch, x.v}); } else { x.ch = 0; c.push_back(x); } } d.ctl = c; sortMidi(d); // key pressure turns into each note's own pressure
}
void gatherMpe(MidiData& d) { std::erase_if(d.ctl, [](auto& c) { return c.ch != 0; }); for (auto& n : d.notes) n.ch = 0; }
double exprEnd(const MidiData& d, size_t k) { for (size_t i = k + 1; i < d.notes.size(); ++i) if (d.notes[i].ch == d.notes[k].ch) return d.notes[i].beat; return 1e18; }
void bendRange(MidiData& d, int semi) { std::erase_if(d.ctl, [](auto& c) { return c.kind == 0 && (c.num == 100 || c.num == 101 || c.num == 6 || c.num == 38); }); std::set<int> ch; for (auto& n : d.notes) ch.insert(n.ch); std::vector<MidiCtl> v; double at = d.notes.empty() ? 0 : std::min(0.0, d.notes.front().beat); for (int c : ch) for (auto [n, x] : {std::pair<int, int>{101, 0}, {100, 0}, {6, semi}, {38, 0}}) v.push_back({at, 0, uint8_t(n), uint8_t(c), float(x) / 127}); d.ctl.insert(d.ctl.begin(), v.begin(), v.end()); sortMidi(d); }
} // namespace daw
