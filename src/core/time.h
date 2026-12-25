#pragma once
// Musical, clock and film time. Positions are samples (int64) everywhere; beats are quarter notes (double).
#include <cstdint>
#include <string>
#include <vector>
namespace daw {
struct TempoPoint { double beat = 0, bpm = 120; bool ramp = false; bool operator==(const TempoPoint&) const = default; }; // ramp: glides to the next point
struct MeterPoint { int bar = 0; int num = 4, den = 4; bool operator==(const MeterPoint&) const = default; };
struct BarBeat { int bar = 1, beat = 1, tick = 0; }; // 1-based as shown; 960 ticks a beat of the metre
class TempoMap {
public:
  static constexpr int kTicks = 960;
  TempoMap() { rebuild(); }
  TempoMap(std::vector<TempoPoint> t, std::vector<MeterPoint> m, double rate);
  double beatsToSec(double beat) const;
  double secToBeats(double sec) const;
  int64_t beatsToSamples(double b) const;
  double samplesToBeats(int64_t s) const { return secToBeats(double(s) / rate_); }
  double bpmAt(double beat) const;
  MeterPoint meterAtBar(int bar) const;          // bar counted from 0
  double barStart(int bar) const;                // in beats, bar from 0
  int barAt(double beat) const;
  BarBeat toBarBeat(double beat) const;
  double fromBarBeat(BarBeat b) const;
  double rate() const { return rate_; }
  const std::vector<TempoPoint>& tempos() const { return t_; }
  const std::vector<MeterPoint>& meters() const { return m_; }
private:
  void rebuild();
  std::vector<TempoPoint> t_; std::vector<MeterPoint> m_;
  std::vector<double> sec_, mbeat_;
  double rate_ = 48000;
};
struct FrameRate {
  int num = 25, den = 1; bool drop = false;
  double fps() const { return double(num) / den; }
  int nominal() const { return (num + den - 1) / den; }
  bool operator==(const FrameRate&) const = default;
  std::string name() const;
  static const std::vector<FrameRate>& all();
};
int64_t samplesToFrame(int64_t s, double rate, FrameRate f);  // the frame showing at s
int64_t frameToSamples(int64_t fr, double rate, FrameRate f); // first sample that shows it
std::string frameToTimecode(int64_t frame, FrameRate f);
bool timecodeToFrame(const std::string& tc, FrameRate f, int64_t& frame);
std::string formatMinSec(double sec);
std::string formatFeetFrames(int64_t frame);                  // 35 mm, 16 frames a foot
} // namespace daw
