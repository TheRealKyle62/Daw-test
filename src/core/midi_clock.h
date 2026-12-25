#pragma once
// Joins two clocks: the computer's, which stamps MIDI as it arrives, and the audio device's, which moves the transport.
// Everything recorded, and everything sent out in time with playback, goes through PlayClock. One thread at a time.
#include <cstdint>
#include <deque>
namespace daw {
struct ClockTick { double host = 0; int into = 0, frames = 0; int64_t pos = 0; bool playing = false, jumped = false; double rate = 48000; }; // one engine block, from Transport
class PlayClock {
public:
  struct Spot { int64_t pos = 0; bool playing = false; int round = 0, run = 0; int64_t frame = 0; }; // round: times playback has gone round its loop in this run; run: goes up whenever playback starts, stops or jumps
  void push(const ClockTick& t);
  bool ready() const { return n_ > 2; }
  Spot at(double host, int64_t late) const;      // what was being heard, when sound reaches the listener `late` samples after it is mixed
  Spot spotOf(int64_t frame) const;              // frame: counts every sample the device has asked for
  double frameAt(double host) const { return double(ref_) + (host - h_) / per_; }
  double hostOf(double frame) const { return h_ + (frame - double(ref_)) * per_; } // smoothed: the jitter of the audio callback is taken out
  int64_t frames() const { return total_; }      // mixed so far
  bool wrapped() const { return loopB_ > loopA_; } int64_t loopA() const { return loopA_; } int64_t loopB() const { return loopB_; } // the loop last gone round in this run
  void reset() { *this = {}; }
private:
  struct Seg { int64_t frame, pos; bool playing; int round, run; };
  std::deque<Seg> seg_; int64_t total_ = 0, expect_ = 0, ref_ = 0, loopA_ = 0, loopB_ = 0, since_ = 0; double h_ = 0, per_ = 1.0 / 48000, rate_ = 48000; int n_ = 0;
};
// A MIDI driver stamps messages in whole milliseconds since the port opened; our own clock is finer but sees them late when the
// computer is busy. Together they give the time to a fraction of a millisecond.
class StampClock {
public:
  double host(double stampMs, double seen);
private:
  double base_ = 1e300; int64_t n_ = 0;
};
} // namespace daw
