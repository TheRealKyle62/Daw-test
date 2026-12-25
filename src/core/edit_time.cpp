#include "core/edit_time.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace daw {
// The beat at a sample. A sample that a tick lands on gives that exact tick, so repeated edits never drift off the grid by rounding.
double beatAt(const TempoMap& m, int64_t t) { double b = m.samplesToBeats(t), tick = std::round(b * TempoMap::kTicks) / TempoMap::kTicks; return m.beatsToSamples(tick) == t ? tick : b; }
const char* timeFormatName(TimeFormat f) { static const char* n[] = {"Bars and beats", "Minutes and seconds", "Timecode", "Samples", "Feet and frames"}; return n[int(f)]; }
FrameRate filmRate(FrameRate v) { if (v.nominal() == 25 || v.nominal() == 50) return {25, 1}; return v.den == 1001 ? FrameRate{24000, 1001} : FrameRate{24, 1}; }

std::string formatTime(const Session& s, int64_t t, TimeFormat f) {
  char b[48];
  switch (f) {
  case TimeFormat::Bars: { auto x = s.tempo->toBarBeat(s.tempo->samplesToBeats(t)); snprintf(b, sizeof b, "%d|%d|%03d", x.bar, x.beat, x.tick); return b; }
  case TimeFormat::MinSec: return formatMinSec(double(t) / s.rate);
  case TimeFormat::Timecode: return frameToTimecode(samplesToFrame(t, s.rate, s.fps) + s.startFrame, s.fps);
  case TimeFormat::Samples: return std::to_string(t);
  case TimeFormat::Feet: return formatFeetFrames(samplesToFrame(t, s.rate, filmRate(s.fps)));
  }
  return {};
}
std::string formatLength(const Session& s, int64_t len, TimeFormat f, int64_t at) {
  bool neg = len < 0; if (neg) return "-" + formatLength(s, -len, f, at + len);
  if (f == TimeFormat::Timecode) return frameToTimecode(samplesToFrame(len, s.rate, s.fps), s.fps);
  if (f != TimeFormat::Bars) return formatTime(s, len, f);
  auto& m = *s.tempo; double b0 = beatAt(m, at), beats = beatAt(m, at + len) - b0; auto sig = m.meterAtBar(m.barAt(b0)); double unit = 4.0 / sig.den, bar = sig.num * unit;
  int64_t ticks = std::llround(beats / unit * TempoMap::kTicks), perBar = std::llround(bar / unit * TempoMap::kTicks); char o[48];
  snprintf(o, sizeof o, "%lld|%lld|%03lld", (long long)(ticks / perBar), (long long)(ticks % perBar / TempoMap::kTicks), (long long)(ticks % TempoMap::kTicks)); return o;
}
namespace {
std::string trim(const std::string& t) { size_t a = t.find_first_not_of(" \t\r\n"), b = t.find_last_not_of(" \t\r\n"); return a == t.npos ? "" : t.substr(a, b - a + 1); }
bool number(const std::string& t, double& v) { std::string x = trim(t); if (x.empty()) return false; char* e; v = strtod(x.c_str(), &e); return !*e && std::isfinite(v) && strspn(x.c_str(), "0123456789.+-") == x.size(); }
bool fields(const std::string& t, const char* seps, std::vector<double>& out) { // "5|3|240" to numbers
  size_t a = 0; for (;;) { size_t b = t.find_first_of(seps, a); double v; if (!number(t.substr(a, b == t.npos ? b : b - a), v) || v < 0) return false; out.push_back(v); if (b == t.npos) return true; a = b + 1; }
}
bool frames(const Session& s, const std::string& t, bool length, int64_t& frame) { // full or partial timecode, or its digits typed in a row
  std::vector<double> v; int n = s.fps.nominal();
  if (t.find_first_of(":;") != t.npos) { if (!fields(t, ":;.", v) || v.size() > 4) return false; }
  else { std::string d; for (char c : t) { if (c < '0' || c > '9') return false; d += c; } if (d.empty() || d.size() > 8) return false; while (d.size() % 2) d.insert(d.begin(), '0'); for (size_t k = 0; k < d.size(); k += 2) v.push_back(atoi(d.substr(k, 2).c_str())); }
  int64_t sec = s.startFrame / n; int fill[4] = {int(sec / 3600), int(sec / 60 % 60), int(sec % 60), 0}; int x[4] = {0, 0, 0, 0}; size_t miss = 4 - v.size();
  for (size_t k = 0; k < 4; ++k) x[k] = k < miss ? (length ? 0 : fill[k]) : int(v[k - miss]);
  char b[64]; snprintf(b, sizeof b, "%02d:%02d:%02d:%02d", x[0], x[1], x[2], x[3]); return timecodeToFrame(b, s.fps, frame);
}
bool ends(std::string& t, std::initializer_list<const char*> what) { for (auto* w : what) { size_t n = strlen(w); if (t.size() > n && !t.compare(t.size() - n, n, w)) { t = trim(t.substr(0, t.size() - n)); return true; } } return false; }
bool read(const Session& s, std::string t, TimeFormat f, bool length, int64_t at, int64_t& out) {
  t = trim(t); if (t.empty()) return false; for (auto& c : t) c = char(tolower((unsigned char)c));
  auto& m = *s.tempo; double v; std::vector<double> p; auto film = filmRate(s.fps);
  if (ends(t, {"samples", "sample", "smp"})) { if (!number(t, v)) return false; out = std::llround(v); return true; }
  if (ends(t, {"ms"})) { if (!number(t, v)) return false; out = std::llround(v * s.rate / 1000); return true; }
  bool bars = ends(t, {"bars", "bar"});
  if (ends(t, {"seconds", "sec", "s"})) { if (!number(t, v)) return false; out = std::llround(v * s.rate); return true; }
  if (ends(t, {"frames", "frame", "fr"})) { if (!number(t, v)) return false; out = frameToSamples(std::llround(v), s.rate, s.fps); return true; }
  if (t.find('+') != t.npos) { if (!fields(t, "+", p) || p.size() != 2 || p[1] >= 16) return false; out = frameToSamples(int64_t(p[0]) * 16 + int64_t(p[1]), s.rate, film); return true; }
  if (bars || t.find('|') != t.npos || f == TimeFormat::Bars) if (t.find(':') == t.npos) {
    if (!fields(t, t.find('|') != t.npos ? "|" : " .", p) || p.size() > 3) return false; while (p.size() < 3) p.push_back(length || p.size() == 2 ? 0 : 1);
    if (!length) { if (p[0] < 1 || p[1] < 1) return false; out = m.beatsToSamples(m.fromBarBeat({int(p[0]), int(p[1]), int(p[2])})); return true; }
    double b0 = beatAt(m, at); auto sig = m.meterAtBar(m.barAt(b0)); out = m.beatsToSamples(b0 + (p[0] * sig.num + p[1] + p[2] / TempoMap::kTicks) * 4.0 / sig.den) - at; return true;
  }
  size_t colons = size_t(std::count_if(t.begin(), t.end(), [](char c) { return c == ':' || c == ';'; }));
  if (colons == 3 || t.find(';') != t.npos || (f == TimeFormat::Timecode && t.find('.') == t.npos)) { int64_t fr; if (!frames(s, t, length, fr)) return false; out = frameToSamples(length ? fr : fr - s.startFrame, s.rate, s.fps); return true; }
  if (colons) { if (!fields(t, ":", p) || p.size() > 3) return false; v = 0; for (double x : p) v = v * 60 + x; out = std::llround(v * s.rate); return true; }
  if (!number(t, v)) return false;
  switch (f) {
  case TimeFormat::Samples: out = std::llround(v); return true;
  case TimeFormat::Feet: out = frameToSamples(int64_t(v) * 16, s.rate, film); return true;
  default: out = std::llround(v * s.rate); return true;
  }
}
} // namespace
bool parseLength(const Session& s, const std::string& text, TimeFormat f, int64_t& len, int64_t at) {
  std::string t = trim(text); bool neg = !t.empty() && t[0] == '-'; if (!t.empty() && (t[0] == '-' || t[0] == '+')) t = t.substr(1);
  int64_t v; if (!read(s, t, f, true, at, v)) return false; len = neg ? -v : v; return true;
}
bool parseTime(const Session& s, const std::string& text, TimeFormat f, int64_t& out, int64_t from) {
  std::string t = trim(text); int64_t v; if (t.empty()) return false;
  if (t[0] == '+' || t[0] == '-') { if (!parseLength(s, t, f, v, from)) return false; out = std::max<int64_t>(0, from + v); return true; }
  if (!read(s, t, f, false, 0, v) || v < 0) return false; out = v; return true;
}

std::string stepName(Step g) {
  char b[48]; auto num = [&](double v, const char* unit) { if (v == std::floor(v)) snprintf(b, sizeof b, "%lld %s", (long long)v, unit); else snprintf(b, sizeof b, "%g %s", v, unit); return std::string(b); };
  switch (g.unit) {
  case Step::Bars: return num(g.n, g.n == 1 ? "bar" : "bars");
  case Step::Beats: for (int d = 1; d <= 128; d *= 2) for (int k = 0; k < 3; ++k) if (double v = 4.0 / d * (k == 1 ? 1.5 : k == 2 ? 2.0 / 3 : 1); std::fabs(v - g.n) < 1e-6) { snprintf(b, sizeof b, k == 1 ? "1/%d dotted" : k == 2 ? "1/%d triplet" : "1/%d", d); return b; } return num(g.n, "quarter notes");
  case Step::Seconds: return g.n < 1 ? num(std::round(g.n * 1e6) / 1000, "ms") : num(g.n, g.n == 1 ? "second" : "seconds");
  case Step::Frames: return g.n < 1 ? num(std::round(g.n * 100), "subframes") : num(g.n, g.n == 1 ? "frame" : "frames");
  case Step::Samples: return num(g.n, g.n == 1 ? "sample" : "samples");
  case Step::Feet: return g.n < 1 ? num(std::round(g.n * 16), g.n * 16 == 1 ? "film frame" : "film frames") : num(g.n, g.n == 1 ? "foot" : "feet");
  }
  return {};
}
std::vector<Step> stepChoices(TimeFormat f) {
  std::vector<Step> v;
  switch (f) {
  case TimeFormat::Bars: v = {{Step::Bars, 4}, {Step::Bars, 1}}; for (int k = 0; k < 3; ++k) for (int d = 2; d <= 64; d *= 2) v.push_back({Step::Beats, 4.0 / d * (k == 1 ? 1.5 : k == 2 ? 2.0 / 3 : 1)}); break;
  case TimeFormat::MinSec: for (double x : {10., 1., .5, .25, .1, .05, .02, .01, .005, .001}) v.push_back({Step::Seconds, x}); break;
  case TimeFormat::Timecode: for (double x : {250., 25., 12., 6., 2., 1., .5, .25, .01}) v.push_back({Step::Frames, x}); break;
  case TimeFormat::Samples: for (double x : {48000., 10000., 1000., 500., 100., 50., 10., 5., 1.}) v.push_back({Step::Samples, x}); break;
  case TimeFormat::Feet: for (double x : {16., 1., .5, .25, 1. / 16}) v.push_back({Step::Feet, x}); break;
  }
  return v;
}
Json stepToJson(Step g) { return Json::array().push(int(g.unit)).push(g.n); }
Step stepFromJson(const Json& j, Step def) { if (j.size() < 2) return def; Step g{Step::Unit(std::clamp<int64_t>(j.arr()[0].i(), 0, int(Step::Feet))), j.arr()[1].d(1)}; return g.n > 0 ? g : def; }

static int64_t partFrame(double fr, double rate, FrameRate f) { double w = std::floor(fr); int64_t a = frameToSamples(int64_t(w), rate, f); return w == fr ? a : a + std::llround((fr - w) * double(frameToSamples(int64_t(w) + 1, rate, f) - a)); }
int64_t stepBy(const Session& s, int64_t t, Step g, double k) {
  auto& m = *s.tempo; auto film = filmRate(s.fps);
  auto fr = [&](FrameRate f, double n) { int64_t whole = samplesToFrame(t, s.rate, f), base = frameToSamples(whole, s.rate, f), next = frameToSamples(whole + 1, s.rate, f); return partFrame(double(whole) + double(t - base) / double(std::max<int64_t>(1, next - base)) + n, s.rate, f); }; // keeps the place inside the frame
  switch (g.unit) {
  case Step::Bars: { double b = beatAt(m, t); int bar = m.barAt(b); double in = b - m.barStart(bar), n = g.n * k, w = std::floor(n); int to = bar + int(w); double at = m.barStart(to); if (n != w) at += (n - w) * (m.barStart(to + 1) - at); return m.beatsToSamples(std::max(0.0, at + in)); }
  case Step::Beats: return m.beatsToSamples(beatAt(m, t) + g.n * k);
  case Step::Seconds: return t + std::llround(g.n * k * s.rate);
  case Step::Frames: return fr(s.fps, g.n * k);
  case Step::Samples: return t + std::llround(g.n * k);
  case Step::Feet: return fr(film, g.n * 16 * k);
  }
  return t;
}
namespace {
// Line k of a grid that is counted from zero, and the last k whose line is at or before t.
struct Even { const Session& s; Step g; FrameRate film; double off = 0;
  Even(const Session& ss, Step gg) : s(ss), g(gg), film(filmRate(ss.fps)) { if (g.unit == Step::Frames && g.n >= 1) off = double(((s.startFrame % int64_t(g.n)) + int64_t(g.n)) % int64_t(g.n)); }
  int64_t at(int64_t k) const { switch (g.unit) { case Step::Seconds: return std::llround(double(k) * g.n * s.rate); case Step::Frames: return partFrame(double(k) * g.n - off, s.rate, s.fps); case Step::Feet: return partFrame(double(k) * g.n * 16, s.rate, film); default: return std::llround(double(k) * g.n); } }
  int64_t before(int64_t t) const {
    double per = g.unit == Step::Seconds ? g.n * s.rate : g.unit == Step::Frames ? g.n * s.rate / s.fps.fps() : g.unit == Step::Feet ? g.n * 16 * s.rate / film.fps() : g.n;
    int64_t k = int64_t(std::floor((double(t) + (g.unit == Step::Frames ? off * s.rate / s.fps.fps() : 0)) / per)); while (at(k + 1) <= t) ++k; while (at(k) > t) --k; return k;
  }
};
// Musical grids start again at every bar line.
int64_t musicalBefore(const Session& s, Step g, int64_t t, int64_t* next) {
  auto& m = *s.tempo; double b = beatAt(m, t); int bar = std::max(0, m.barAt(b)); while (m.beatsToSamples(m.barStart(bar + 1)) <= t) ++bar; while (bar > 0 && m.beatsToSamples(m.barStart(bar)) > t) --bar;
  if (g.unit == Step::Bars) { int n = std::max(1, int(g.n)), a = bar / n * n; *next = m.beatsToSamples(m.barStart(a + n)); return m.beatsToSamples(m.barStart(a)); }
  double s0 = m.barStart(bar), s1 = m.barStart(bar + 1); int64_t k = std::max<int64_t>(0, int64_t(std::floor((b - s0) / g.n)) - 1); auto at = [&](int64_t j) { double x = s0 + double(j) * g.n; return m.beatsToSamples(x > s1 - 1e-6 ? s1 : x); };
  if (at(k) > t) k = 0; while (at(k + 1) <= t && s0 + double(k) * g.n < s1) ++k; *next = at(k + 1); return at(k);
}
} // namespace
int64_t snapTo(const Session& s, Step g, int64_t t, int dir) {
  t = std::max<int64_t>(0, t); int64_t a, b;
  if (g.unit <= Step::Beats) a = musicalBefore(s, g, t, &b); else { Even e(s, g); int64_t k = e.before(t); a = e.at(k); b = e.at(k + 1); a = std::max<int64_t>(0, a); } // the session start always counts as a line
  if (a == t) return t; return dir < 0 ? a : dir > 0 ? b : t - a < b - t ? a : b;
}
void gridLines(const Session& s, Step g, int64_t a, int64_t b, double minGap, const std::function<void(int64_t, int)>& line) {
  a = std::max<int64_t>(0, a); if (b < a) return; auto& m = *s.tempo;
  if (g.unit <= Step::Beats) {
    int bar = std::max(0, m.barAt(m.samplesToBeats(a))); int every = g.unit == Step::Bars ? std::max(1, int(g.n)) : 1;
    double barLen = double(m.beatsToSamples(m.barStart(bar + 1)) - m.beatsToSamples(m.barStart(bar))); while (barLen * every < minGap) every *= 2;
    for (bar = bar / every * every;; bar += every) {
      double s0 = m.barStart(bar), s1 = m.barStart(bar + 1); int64_t t = m.beatsToSamples(s0); if (t > b) break; if (t >= a) line(t, 0); if (g.unit == Step::Bars || every > 1) continue;
      double unit = 4.0 / m.meterAtBar(bar).den, len = double(m.beatsToSamples(s1) - t), st = g.n; if (len * st / (s1 - s0) < minGap) { st = unit; if (len * st / (s1 - s0) < minGap) continue; }
      for (int k = 1; s0 + k * st < s1 - 1e-6; ++k) { double x = k * st / unit; t = m.beatsToSamples(s0 + k * st); if (t > b) return; if (t >= a) line(t, std::fabs(x - std::round(x)) < 1e-6 ? 1 : 2); }
    }
    return;
  }
  Step big = g; static const double mult[] = {2, 5, 10}; auto gap = [&](double n) { Step x = g; x.n = n; Even e(s, x); return double(e.at(1) - e.at(0)); }; double base = g.n; for (int k = 0; gap(big.n) < minGap && k < 60; ++k) big.n = base * mult[k % 3] * std::pow(10, k / 3);
  Even e(s, big); for (int64_t k = std::max<int64_t>(0, e.before(a)); ; ++k) { int64_t t = e.at(k); if (t > b) return; if (t >= a) line(t, k % 10 == 0 ? 0 : 1); }
}
void rulerMarks(const Session& s, TimeFormat f, int64_t a, int64_t b, double labelGap, const std::function<void(int64_t, bool)>& mark) {
  a = std::max<int64_t>(0, a); auto& m = *s.tempo; const double smallGap = labelGap / 10;
  if (f == TimeFormat::Bars) {
    int bar = std::max(0, m.barAt(m.samplesToBeats(a))), every = 1; double len = double(m.beatsToSamples(m.barStart(bar + 1)) - m.beatsToSamples(m.barStart(bar))); while (len * every < labelGap) every *= 2;
    int small = std::max(1, every / 4);
    for (bar = bar / every * every;; bar += small) {
      double s0 = m.barStart(bar), s1 = m.barStart(bar + 1), unit = 4.0 / m.meterAtBar(bar).den; int64_t t = m.beatsToSamples(s0); if (t > b) return; if (t >= a) mark(t, bar % every == 0);
      double beat = double(m.beatsToSamples(s1) - t) * unit / (s1 - s0); if (every > 1 || beat < smallGap) continue;
      int labels = beat >= labelGap ? 1 : 0; while (labels && labels < 960 && beat / (labels * 2) >= labelGap) labels *= 2; // labelled parts of a beat
      int parts = std::max(1, labels); while (parts < std::max(1, labels) * 4 && beat / (parts * 2) >= smallGap) parts *= 2;
      for (int k = 1; s0 + k * unit / parts < s1 - 1e-6; ++k) { t = m.beatsToSamples(s0 + k * unit / parts); if (t > b) return; if (t >= a) mark(t, labels && k % (parts / labels) == 0); }
    }
  }
  auto film = filmRate(s.fps); std::vector<double> sizes; double unit; const int n = s.fps.nominal(); // sizes counted in units, unit in samples
  switch (f) {
  case TimeFormat::MinSec: sizes = {.001, .002, .005, .01, .02, .05, .1, .2, .5, 1, 2, 5, 10, 30, 60, 120, 300, 600, 1800, 3600, 7200, 18000, 36000}; unit = s.rate; break;
  case TimeFormat::Timecode: for (int x : {1, 2, 5, 10}) if (x < n) sizes.push_back(x); for (int x : {1, 2, 5, 10, 30, 60, 120, 300, 600, 1800, 3600, 7200, 18000, 36000}) sizes.push_back(double(x) * n); unit = s.rate / s.fps.fps(); break;
  case TimeFormat::Feet: sizes = {1, 2, 4, 8, 16, 32, 80, 160, 320, 800, 1600, 3200, 8000, 16000, 32000, 160000}; unit = s.rate / film.fps(); break;
  default: for (double p = 1; p < 1e13; p *= 10) for (double x : {1., 2., 5.}) sizes.push_back(p * x); unit = 1;
  }
  size_t big = 0; while (big + 1 < sizes.size() && sizes[big] * unit < labelGap) ++big;
  size_t sm = big; for (size_t k = big; k-- > 0;) if (double r = sizes[big] / sizes[k]; sizes[k] * unit >= smallGap && std::fabs(r - std::round(r)) < 1e-6) sm = k;
  if (f == TimeFormat::Timecode) { // walks the numbers as shown, because drop-frame leaves some out
    int drop = s.fps.drop ? n / 15 : 0; int64_t one = int64_t(sizes[sm]), label = int64_t(sizes[big]), secs = std::max<int64_t>(1, one / n), step = std::min<int64_t>(one, n);
    int h = 0, mi = 0, se = 0; sscanf(frameToTimecode(samplesToFrame(a, s.rate, s.fps) + s.startFrame, s.fps).c_str(), "%d:%d:%d", &h, &mi, &se);
    for (int64_t sec = (int64_t(h) * 3600 + mi * 60 + se) / secs * secs;; sec += secs) for (int64_t q = 0; q < n; q += step) {
      int64_t min = sec / 60, shown = sec * n + q, skip = drop && sec % 60 == 0 && min % 10 ? drop : 0; if (q && q <= skip) continue;
      int64_t t = frameToSamples(shown + (q ? 0 : skip) - drop * (min - min / 10) - s.startFrame, s.rate, s.fps); if (t > b) return; if (t >= a) mark(t, shown % label == 0);
    }
  }
  double st = sizes[sm]; int64_t ratio = std::max<int64_t>(1, std::llround(sizes[big] / st));
  for (int64_t k = int64_t(std::floor(double(a) / (st * unit)));; ++k) { int64_t t = f == TimeFormat::Feet ? frameToSamples(k * int64_t(st), s.rate, film) : std::llround(double(k) * st * unit); if (t > b) return; if (t >= a) mark(t, k % ratio == 0); }
}
} // namespace daw
