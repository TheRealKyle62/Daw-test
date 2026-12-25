#include "core/midi_quantise.h"
#include <algorithm>
#include <cmath>
namespace daw {
double gridStep(double note, int num, int den) { return note * std::max(1, den) / std::max(1, num); }
namespace {
struct Bar { int bar; double a, len; };
Bar barOf(const TempoMap& t, double beat) { int b = t.barAt(beat); double a = t.barStart(b); return {b, a, t.barStart(b + 1) - a}; }
int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
}
double gridFloor(const TempoMap& t, double beat, double step) {
  if (!(step > 1e-6)) return beat; auto b = barOf(t, beat);
  if (step >= b.len - 1e-9) { int n = std::max(1, int(std::lround(step / b.len))); return t.barStart(floorDiv(b.bar, n) * n); }
  return b.a + std::max(0.0, std::floor((beat - b.a) / step + 1e-7)) * step;
}
double gridNext(const TempoMap& t, double beat, double step) {
  if (!(step > 1e-6)) return beat; auto b = barOf(t, beat);
  if (step >= b.len - 1e-9) { int n = std::max(1, int(std::lround(step / b.len))); return t.barStart(floorDiv(b.bar, n) * n + n); }
  double x = (std::floor((beat - b.a) / step + 1e-7) + 1) * step; return x >= b.len - 1e-7 ? b.a + b.len : b.a + x;
}
double gridNear(const TempoMap& t, double beat, double step) { double a = gridFloor(t, beat, step), z = gridNext(t, beat, step); return beat - a <= z - beat ? a : z; }
void gridLines(const TempoMap& t, double from, double to, double step, std::vector<GridLine>& out, size_t most) {
  out.clear(); if (!(step > 1e-6)) return;
  for (double x = gridFloor(t, from, step); x <= to && out.size() < most;) {
    auto b = barOf(t, x + 1e-7); double unit = 4.0 / t.meterAtBar(b.bar).den, in = (x - b.a) / unit; int level = std::fabs(x - b.a) < 1e-6 ? 0 : std::fabs(in - std::round(in)) < 1e-6 ? 1 : 2;
    if (x >= from - 1e-9) out.push_back({x, level, b.bar}); double n = gridNext(t, x + 1e-7, step); if (n <= x) break; x = n;
  }
}

Json grooveToJson(const Groove& g) { Json a = Json::array(); for (auto& s : g.steps) a.push(Json::array().push(s.shift).push(s.vel).push(s.len)); return Json::object().set("name", g.name).set("step", g.step).set("steps", a); }
bool grooveFromJson(const Json& j, Groove& g) {
  g = {}; g.name = j["name"].s(); g.step = j["step"].d(); if (!(g.step >= 1.0 / 64 && g.step <= 4)) return false;
  for (auto& s : j["steps"].arr()) { if (s.size() < 3 || g.steps.size() >= 1024) return false; g.steps.push_back({std::clamp(s.arr()[0].d(), -g.step, g.step), std::clamp(s.arr()[1].f(1), 0.f, 4.f), std::clamp(s.arr()[2].f(1), 0.05f, 8.f)}); }
  return !g.steps.empty();
}
Groove swingGroove(const std::string& name, double step, double percent) { Groove g{name, step, {}}; int n = int(std::lround(4 / step)); for (int k = 0; k < n; ++k) g.steps.push_back({k % 2 ? 2 * step * percent / 100 - step : 0, 1, 1}); return g; }
const std::vector<Groove>& factoryGrooves() {
  static const std::vector<Groove> v = [] {
    std::vector<Groove> g; auto sw = [&](const char* n, double st, double pc, float weak) { auto x = swingGroove(n, st, pc); for (size_t k = 1; k < x.steps.size(); k += 2) x.steps[k].vel = weak; g.push_back(x); };
    sw("Sixteenths, light swing", .25, 54, .92f); sw("Sixteenths, medium swing", .25, 58, .88f); sw("Sixteenths, heavy swing", .25, 62, .85f); sw("Sixteenths, full shuffle", .25, 66.6667, .82f);
    sw("Eighths, light swing", .5, 55, .92f); sw("Eighths, jazz swing", .5, 62, .88f); sw("Eighths, full shuffle", .5, 66.6667, .85f);
    // Feels written as thousandths of a beat late for each sixteenth of a bar, with accents in percent
    auto feel = [&](const char* n, std::initializer_list<int> late, std::initializer_list<int> acc) { Groove x{n, .25, {}}; auto a = acc.begin(); for (int l : late) { x.steps.push_back({l / 1000.0, float(*a) / 100.f, 1}); ++a; } g.push_back(x); };
    feel("Laid-back backbeat", {0, 6, 4, 8, 26, 10, 6, 10, 2, 8, 4, 10, 28, 12, 6, 12}, {100, 78, 88, 76, 112, 78, 86, 76, 98, 78, 88, 76, 112, 80, 86, 78});
    feel("Dragging hip-hop", {0, 44, 12, 52, 34, 48, 14, 56, 4, 44, 12, 52, 38, 50, 16, 58}, {104, 74, 88, 72, 110, 74, 84, 72, 98, 76, 88, 72, 112, 74, 86, 76});
    feel("Pushing ahead", {0, -12, -8, -14, -10, -14, -9, -16, -4, -12, -8, -14, -12, -14, -10, -18}, {104, 86, 94, 88, 106, 86, 94, 90, 102, 86, 94, 88, 108, 88, 96, 92});
    feel("Funk ghost notes", {0, 18, 2, 20, 6, 18, 0, 22, 2, 18, 2, 20, 8, 18, 0, 22}, {110, 62, 88, 70, 116, 60, 90, 72, 96, 66, 94, 68, 118, 62, 88, 78});
    feel("Samba lean", {0, 30, -8, 14, 0, 30, -8, 14, 0, 30, -8, 14, 0, 30, -8, 14}, {108, 76, 82, 102, 104, 76, 82, 102, 108, 76, 82, 102, 104, 76, 82, 104});
    return g;
  }();
  return v;
}
Groove grooveFromNotes(const MidiData& d, const Picks& p, const TempoMap& t, double beat0, double step, double pattern, const std::string& name) {
  Groove g{name, step, {}}; int n = std::clamp(int(std::lround(pattern / step)), 1, 1024); struct Sum { double w = 0, shift = 0, vel = 0, len = 0; }; std::vector<Sum> s(size_t(n), Sum{}); double vel = 0, len = 0; int cnt = 0;
  for (size_t k = 0; k < d.notes.size(); ++k) if (k >= p.size() || p[k]) {
    double b = beat0 + d.notes[k].beat, line = gridNear(t, b, step); auto br = barOf(t, line + 1e-7); int bars = std::max(1, int(std::floor(pattern / br.len + 1e-6))); double in = line - t.barStart(floorDiv(br.bar, bars) * bars); int at = int(std::lround(in / step)) % n;
    auto& x = s[size_t(at)]; double w = d.notes[k].vel; x.w += w; x.shift += w * (b - line); x.vel += w * d.notes[k].vel; x.len += w * d.notes[k].len; vel += d.notes[k].vel; len += d.notes[k].len; ++cnt; // louder notes carry the feel
  }
  if (cnt) { vel /= cnt; len /= cnt; } for (auto& x : s) g.steps.push_back(x.w > 0 ? GrooveStep{x.shift / x.w, float(x.vel / x.w / vel), float(std::clamp(x.len / x.w / std::max(len, 1e-6), .05, 8.0))} : GrooveStep{}); return g;
}
std::vector<Groove> sessionGrooves(const Session& s) { std::vector<Groove> v; for (auto& j : s.extra["grooves"].arr()) if (Groove g; grooveFromJson(j, g)) v.push_back(g); return v; }
void addGroove(Session& s, const Groove& g) { auto v = sessionGrooves(s); std::erase_if(v, [&](auto& x) { return x.name == g.name; }); v.push_back(g); Json a = Json::array(); for (auto& x : v) a.push(grooveToJson(x)); s.extra.set("grooves", a); }

double quantiseBeat(double beat, const Quantise& q, const TempoMap& t, const GrooveStep** out) {
  if (out) *out = nullptr; double best = beat, dist = 1e18, x = beat - q.offset; auto offer = [&](double at, const GrooveStep* s) { if (double e = std::fabs(at - x); e < dist) { dist = e; best = at; if (out) *out = s; } };
  if (q.groove && !q.groove->steps.empty()) {
    auto& g = *q.groove; auto b = barOf(t, x);
    for (int nb = -1; nb <= 1; ++nb) { // the bar before and after too: an early or late step can belong to either
      int bar = b.bar + nb; double a = t.barStart(bar), len = t.barStart(bar + 1) - a; int bars = std::max(1, int(std::floor(g.length() / len + 1e-6))); double in = a - t.barStart(floorDiv(bar, bars) * bars);
      int cnt = int(std::ceil(len / g.step - 1e-6)), mid = int(std::floor((x - a) / g.step)); for (int k = std::max(0, mid - 1); k <= std::min(cnt - 1, mid + 2); ++k) { auto& s = g.steps[size_t(std::lround(in / g.step) + k) % g.steps.size()]; offer(a + k * g.step + s.shift * q.grooveTiming / 100, &s); }
    }
    return best + q.offset;
  }
  double step = gridStep(q.grid, q.num, q.den); if (!(step > 1e-6)) return beat; double late = 2 * step * std::clamp(q.swing, 25.0, 85.0) / 100 - step; double line = gridFloor(t, x, step); line = gridFloor(t, line - step * .5, step);
  for (int k = 0; k < 4; ++k) { auto b = barOf(t, line + 1e-7); offer(line + (step < b.len - 1e-9 && std::lround((line - b.a) / step) % 2 ? late : 0), nullptr); line = gridNext(t, line + 1e-7, step); }
  return best + q.offset;
}
void quantiseNotes(MidiData& d, Picks& p, const Quantise& q, const TempoMap& t, double beat0) {
  p.resize(d.notes.size()); uint32_t r = q.seed; double half = (q.groove && !q.groove->steps.empty() ? q.groove->step : gridStep(q.grid, q.num, q.den)) / 2;
  auto pull = [&](double b, const GrooveStep** s) { double g = quantiseBeat(b, q, t, s), e = std::fabs(g - b); if (e > half * q.reach / 100 + 1e-9 || e < half * q.leave / 100) return b; return b + (g - b) * q.strength / 100; };
  for (size_t k = 0; k < d.notes.size(); ++k) if (p[k]) {
    auto& n = d.notes[k]; double a = beat0 + n.beat, z = a + n.len, len = n.len; const GrooveStep* s = nullptr;
    if (q.starts) { a = pull(a, &s); if (q.random > 0) a += midiUniform(r) * q.random; } if (q.ends) z = pull(z, nullptr); else if (q.starts && q.keepLength) z = a + len;
    if (z - a < 1.0 / 960) z = q.ends ? gridNext(t, a + 1e-6, half * 2) : a + 1.0 / 960;
    n.beat = a - beat0; n.len = z - a; if (s) { n.vel = uint8_t(std::clamp(std::lround(n.vel * (1 + (s->vel - 1) * q.grooveVelocity / 100)), 1l, 127l)); if (!q.ends) n.len = std::max(n.len * (1 + (s->len - 1) * q.grooveLength / 100), 1.0 / 960); }
  }
  sortMidi(d, &p);
}
Json quantiseToJson(const Quantise& q) {
  return Json::object().set("grid", q.grid).set("num", q.num).set("den", q.den).set("swing", q.swing).set("strength", q.strength).set("offset", q.offset).set("reach", q.reach).set("leave", q.leave).set("random", q.random).set("starts", q.starts).set("ends", q.ends).set("keepLength", q.keepLength)
    .set("groove", q.groove ? q.groove->name : std::string()).set("grooveTiming", q.grooveTiming).set("grooveVelocity", q.grooveVelocity).set("grooveLength", q.grooveLength);
}
Quantise quantiseFromJson(const Json& j, const std::vector<Groove>& own) {
  Quantise q; auto pc = [&](const char* k, double def) { return std::clamp(j[k].d(def), 0.0, 200.0); }; q.grid = std::clamp(j["grid"].d(.25), 1.0 / 64, 64.0); q.num = int(std::clamp<int64_t>(j["num"].i(1), 1, 64)); q.den = int(std::clamp<int64_t>(j["den"].i(1), 1, 64)); q.swing = pc("swing", 50); q.strength = pc("strength", 100);
  q.offset = std::clamp(j["offset"].d(), -4.0, 4.0); q.reach = pc("reach", 100); q.leave = pc("leave", 0); q.random = std::clamp(j["random"].d(), 0.0, 1.0); q.starts = j["starts"].b(true); q.ends = j["ends"].b(); q.keepLength = j["keepLength"].b(true); q.grooveTiming = pc("grooveTiming", 100); q.grooveVelocity = pc("grooveVelocity", 0); q.grooveLength = pc("grooveLength", 0);
  if (auto n = j["groove"].s(); !n.empty()) { for (auto* v : {&own, &factoryGrooves()}) for (auto& g : *v) if (g.name == n && !q.groove) q.groove = std::make_shared<Groove>(g); } return q;
}
} // namespace daw
