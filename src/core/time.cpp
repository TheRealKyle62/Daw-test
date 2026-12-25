#include "core/time.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace daw {
TempoMap::TempoMap(std::vector<TempoPoint> t, std::vector<MeterPoint> m, double r) : t_(std::move(t)), m_(std::move(m)), rate_(r) { rebuild(); }
// Seconds taken by x beats from a point. Ramps are linear in tempo over beats.
static double segSec(double bpm0, double bpm1, double len, double x) {
  if (len <= 0 || std::fabs(bpm1 - bpm0) < 1e-9) return x * 60 / bpm0;
  double k = (bpm1 - bpm0) / len; return 60 / k * std::log1p(k * x / bpm0);
}
static double segBeats(double bpm0, double bpm1, double len, double s) {
  if (len <= 0 || std::fabs(bpm1 - bpm0) < 1e-9) return s * bpm0 / 60;
  double k = (bpm1 - bpm0) / len; return bpm0 / k * std::expm1(s * k / 60);
}
void TempoMap::rebuild() {
  for (auto& p : t_) p.bpm = std::clamp(p.bpm, 5.0, 999.0);
  std::stable_sort(t_.begin(), t_.end(), [](auto& a, auto& b) { return a.beat < b.beat; });
  if (t_.empty()) t_.push_back({});
  t_[0].beat = 0;
  std::stable_sort(m_.begin(), m_.end(), [](auto& a, auto& b) { return a.bar < b.bar; });
  for (auto& x : m_) { x.num = std::clamp(x.num, 1, 64); x.den = std::clamp(x.den, 1, 64); }
  if (m_.empty()) m_.push_back({});
  m_[0].bar = 0;
  sec_.assign(t_.size(), 0);
  for (size_t k = 1; k < t_.size(); ++k) {
    double len = t_[k].beat - t_[k - 1].beat;
    sec_[k] = sec_[k - 1] + segSec(t_[k - 1].bpm, t_[k - 1].ramp ? t_[k].bpm : t_[k - 1].bpm, len, len);
  }
  mbeat_.assign(m_.size(), 0);
  for (size_t k = 1; k < m_.size(); ++k) mbeat_[k] = mbeat_[k - 1] + (m_[k].bar - m_[k - 1].bar) * m_[k - 1].num * 4.0 / m_[k - 1].den;
}
double TempoMap::beatsToSec(double b) const {
  size_t k = size_t(std::upper_bound(t_.begin(), t_.end(), b, [](double v, auto& p) { return v < p.beat; }) - t_.begin()); k = k ? k - 1 : 0;
  bool r = t_[k].ramp && k + 1 < t_.size();
  return sec_[k] + segSec(t_[k].bpm, r ? t_[k + 1].bpm : t_[k].bpm, r ? t_[k + 1].beat - t_[k].beat : 0, b - t_[k].beat);
}
double TempoMap::secToBeats(double s) const {
  size_t k = size_t(std::upper_bound(sec_.begin(), sec_.end(), s) - sec_.begin()); k = k ? k - 1 : 0;
  bool r = t_[k].ramp && k + 1 < t_.size();
  return t_[k].beat + segBeats(t_[k].bpm, r ? t_[k + 1].bpm : t_[k].bpm, r ? t_[k + 1].beat - t_[k].beat : 0, s - sec_[k]);
}
int64_t TempoMap::beatsToSamples(double b) const { return std::llround(beatsToSec(b) * rate_); }
double TempoMap::bpmAt(double b) const {
  size_t k = size_t(std::upper_bound(t_.begin(), t_.end(), b, [](double v, auto& p) { return v < p.beat; }) - t_.begin()); k = k ? k - 1 : 0;
  if (!t_[k].ramp || k + 1 >= t_.size() || t_[k + 1].beat <= t_[k].beat) return t_[k].bpm;
  return t_[k].bpm + (t_[k + 1].bpm - t_[k].bpm) * std::max(0.0, b - t_[k].beat) / (t_[k + 1].beat - t_[k].beat);
}
MeterPoint TempoMap::meterAtBar(int bar) const { size_t k = 0; while (k + 1 < m_.size() && m_[k + 1].bar <= bar) ++k; return m_[k]; }
double TempoMap::barStart(int bar) const { size_t k = 0; while (k + 1 < m_.size() && m_[k + 1].bar <= bar) ++k; return mbeat_[k] + (bar - m_[k].bar) * m_[k].num * 4.0 / m_[k].den; }
int TempoMap::barAt(double b) const {
  size_t k = 0; while (k + 1 < m_.size() && mbeat_[k + 1] <= b + 1e-9) ++k;
  return m_[k].bar + int(std::floor((b - mbeat_[k]) / (m_[k].num * 4.0 / m_[k].den) + 1e-9));
}
BarBeat TempoMap::toBarBeat(double b) const {
  int64_t t = std::llround(b * kTicks); b = double(t) / kTicks;
  int bar = barAt(b); double unit = 4.0 / meterAtBar(bar).den, in = std::max(0.0, b - barStart(bar));
  int beat = int(std::floor(in / unit + 1e-9));
  return {bar + 1, beat + 1, int(std::lround((in / unit - beat) * kTicks))};
}
double TempoMap::fromBarBeat(BarBeat x) const { int bar = x.bar - 1; return barStart(bar) + (x.beat - 1 + double(x.tick) / kTicks) * 4.0 / meterAtBar(bar).den; }
const std::vector<FrameRate>& FrameRate::all() {
  static const std::vector<FrameRate> v{{24000, 1001}, {24, 1}, {25, 1}, {30000, 1001}, {30000, 1001, true}, {30, 1}, {50, 1}, {60000, 1001}, {60000, 1001, true}, {60, 1}};
  return v;
}
std::string FrameRate::name() const {
  char b[32]; if (den == 1) snprintf(b, sizeof b, "%d", num); else snprintf(b, sizeof b, nominal() == 24 ? "%.3f" : "%.2f", fps());
  return std::string(b) + (drop ? " drop" : "");
}
int64_t frameToSamples(int64_t fr, double rate, FrameRate f) {
  __int128 n = __int128(fr) * f.den * int64_t(std::llround(rate)); __int128 d = f.num;
  return int64_t(n >= 0 ? (n + d - 1) / d : -(-n / d));
}
int64_t samplesToFrame(int64_t s, double rate, FrameRate f) {
  __int128 n = __int128(s) * f.num, d = __int128(f.den) * int64_t(std::llround(rate));
  return int64_t(n >= 0 ? n / d : -((-n + d - 1) / d));
}
std::string frameToTimecode(int64_t fr, FrameRate f) {
  bool neg = fr < 0; if (neg) fr = -fr;
  int n = f.nominal();
  if (f.drop) {
    int d = n / 15; int64_t p10 = int64_t(n) * 600 - 9 * d, p1 = int64_t(n) * 60 - d;
    int64_t q = fr / p10, m = fr % p10; fr += 9 * d * q + (m > d ? d * ((m - d) / p1) : 0);
  }
  char b[48]; int64_t s = fr / n;
  snprintf(b, sizeof b, "%s%02d:%02d:%02d%c%02d", neg ? "-" : "", int(s / 3600), int(s / 60 % 60), int(s % 60), f.drop ? ';' : ':', int(fr % n));
  return b;
}
bool timecodeToFrame(const std::string& tc, FrameRate f, int64_t& out) {
  int h, m, s, fr; char e; const char* c = tc.c_str(); bool neg = *c == '-'; if (neg) ++c;
  if (sscanf(c, "%d%*[:;.]%d%*[:;.]%d%*[:;.]%d%c", &h, &m, &s, &fr, &e) != 4) return false;
  int n = f.nominal(); if (h < 0 || m < 0 || m > 59 || s < 0 || s > 59 || fr < 0 || fr >= n) return false;
  int64_t t = (int64_t(h) * 3600 + m * 60 + s) * n + fr;
  if (f.drop) {
    int d = n / 15; if (s == 0 && fr < d && m % 10) return false; // these numbers do not exist
    int64_t mins = int64_t(h) * 60 + m; t -= d * (mins - mins / 10);
  }
  out = neg ? -t : t; return true;
}
std::string formatMinSec(double sec) {
  bool neg = sec < 0; int64_t ms = std::llround(std::fabs(sec) * 1000); char b[40];
  snprintf(b, sizeof b, "%s%lld:%02d.%03d", neg ? "-" : "", (long long)(ms / 60000), int(ms / 1000 % 60), int(ms % 1000)); return b;
}
std::string formatFeetFrames(int64_t fr) { char b[32]; bool n = fr < 0; if (n) fr = -fr; snprintf(b, sizeof b, "%s%lld+%02d", n ? "-" : "", (long long)(fr / 16), int(fr % 16)); return b; }
} // namespace daw
