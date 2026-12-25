#include "core/midi_clock.h"
#include <algorithm>
#include <cmath>
namespace daw {
void PlayClock::push(const ClockTick& t) {
  if (t.rate != rate_) { rate_ = t.rate; n_ = 0; }
  if (t.into == 0) { // the start of a request is the only moment that says something about the device's clock
    double e = t.host - hostOf(double(total_)); int64_t step = total_ - ref_;
    if (n_ == 0 || std::fabs(e) > 0.08 || step <= 0) { n_ = 1; per_ = 1 / rate_; h_ = t.host; since_ = 0; }
    else { since_ += step; double sec = double(step) / rate_, w = std::min(0.5, 6.2831853 * std::max(0.25, 1.0 / (double(since_) / rate_ + 0.5)) * sec); h_ = hostOf(double(total_)) + std::min(1.0, 1.4142136 * w) * e; per_ = std::clamp(per_ + w * w * e / double(step), 0.998 / rate_, 1.002 / rate_); ++n_; }
    ref_ = total_;
  }
  bool first = seg_.empty(), turn = !first && t.playing != seg_.back().playing;
  if (first || turn || t.jumped) { int run = first ? 0 : seg_.back().run + 1; seg_.push_back({total_, t.pos, t.playing, 0, run}); if (t.playing) loopA_ = loopB_ = 0; }
  else if (t.playing && t.pos != expect_) { loopA_ = t.pos; loopB_ = expect_; seg_.push_back({total_, t.pos, true, seg_.back().round + 1, seg_.back().run}); }
  else if (!t.playing && t.pos != expect_) seg_.push_back({total_, t.pos, false, 0, seg_.back().run + 1});
  if (seg_.size() > 4096) seg_.pop_front();
  total_ += t.frames; expect_ = t.playing ? t.pos + t.frames : t.pos;
}
PlayClock::Spot PlayClock::spotOf(int64_t f) const {
  if (seg_.empty()) return {}; auto it = std::upper_bound(seg_.begin(), seg_.end(), f, [](int64_t v, auto& s) { return v < s.frame; }); if (it != seg_.begin()) --it; return {it->playing ? it->pos + std::max<int64_t>(0, f - it->frame) : it->pos, it->playing, it->round, it->run, f};
}
PlayClock::Spot PlayClock::at(double host, int64_t late) const { return spotOf(std::llround(frameAt(host)) - late); }
double StampClock::host(double ms, double seen) {
  double b = seen - ms / 1000; if (b < base_ || std::fabs(b - base_) > 0.25) base_ = b; else base_ += (b - base_) * 2e-5; // the quickest delivery so far is the truest; the slow creep follows clock drift
  ++n_; return std::clamp(seen, base_ + ms / 1000, base_ + ms / 1000 + 0.001);
}
} // namespace daw
