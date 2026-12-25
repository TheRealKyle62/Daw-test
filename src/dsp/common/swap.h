#pragma once
// Changing a setting that cannot glide (a filter's shape, a type from a list): dip to silence, change, come back. The change always lands on the same sample,
// however the audio is cut, because a block is split where the dip ends.
//   swap_.run(b, choice(Mode), [&](Block& part, int mode, const float* level) { ... multiply the wet sound by level ... });
#include "dsp/common/smooth.h"
#include "dsp/processor.h"
namespace daw::dsp {
class Swap {
public:
  void setTime(double seconds, double rate) { r_.setTime(seconds, rate); } void reset() { fresh_ = true; }
  int now() const { return now_; }
  template <class F> void run(Block& b, int want, F&& f) { // f may see fewer frames than b, never more
    if (fresh_) { now_ = want; r_.snap(1); fresh_ = false; }
    for (int at = 0; at < b.frames;) {
      if (!r_.moving() && (want != now_ || r_.value() == 0)) { if (r_.value() == 1) r_.target(0); else { now_ = want; r_.target(1); } }
      const int m = r_.moving() ? std::min(r_.left(), b.frames - at) : b.frames - at; float lv[kBlock]; r_.fill(lv, m); if (m == b.frames) { f(b, now_, lv); return; }
      float* ch[kMaxCh]; const float* sd[kMaxCh]; for (int c = 0; c < b.channels; ++c) ch[c] = b.ch[c] + at; Block p = b; p.ch = ch; p.frames = m; if (b.side) { for (int c = 0; c < b.sideChannels; ++c) sd[c] = b.side[c] + at; p.side = sd; } Transport t; if (b.tr) { t = *b.tr; if (t.playing) { t.pos += at; t.beat += double(at) * t.bpm / 60 / t.rate; } p.tr = &t; } f(p, now_, lv); at += m;
    }
  }
private:
  Ramp r_; int now_ = 0; bool fresh_ = true;
};
} // namespace daw::dsp
