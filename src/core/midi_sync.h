#pragma once
// MIDI clock and MIDI timecode as plain functions of the timeline: which messages belong to a stretch of samples, and reading them back.
#include "core/model.h"
#include <array>
namespace daw {
struct SyncMsg { int64_t t = 0; std::array<uint8_t, 10> b{}; int n = 0; };      // t: timeline sample it belongs to
void clockBetween(const TempoMap& t, int64_t a, int64_t b, std::vector<SyncMsg>& out); // 24 pulses a beat in [a, b)
void clockStart(const TempoMap& t, int64_t at, std::vector<SyncMsg>& out);      // Start at zero, otherwise a song position and Continue on the next sixteenth
struct MtcRate { int code; FrameRate rate; int half; };                         // 50 and 60 are sent as 25 and 30, which is all the standard has
MtcRate mtcRate(FrameRate f);
void mtcBetween(const Session& s, int64_t a, int64_t b, std::vector<SyncMsg>& out); // quarter frames in [a, b)
SyncMsg mtcFull(const Session& s, int64_t at);                                  // where a stopped device should go
class MtcReader { // quarter frames in, position out. Frame numbers are of the incoming rate
public:
  bool quarter(uint8_t data, double host);                                      // true when a whole position has been read
  bool full(const uint8_t* b, int n);
  int64_t frame() const { return frame_; } FrameRate rate() const; double host() const { return host_; } bool running(double now) const { return got_ && now - last_ < .2; }
private:
  uint8_t q_[8]{}; int next_ = 0; int64_t frame_ = 0; int code_ = 1; double host_ = 0, last_ = -9, first_ = 0; bool got_ = false; void decode(int hh, int mm, int ss, int ff);
};
class ClockReader { // tempo from the last beat of pulses
public:
  void pulse(double host); void reset() { n_ = 0; } double bpm() const; bool running(double now) const { return n_ > 24 && now - at_[size_t((n_ - 1) % 97)] < .3; } int64_t pulses() const { return n_; }
private:
  std::array<double, 97> at_{}; int64_t n_ = 0;
};
} // namespace daw
