// Trim: gain, polarity, channel swap and mono. Also the model for how to write an effect.
#include "dsp/processor.h"
#include "core/model.h"
#include <algorithm>
namespace daw {
class Trim final : public Processor {
public:
  enum { Gain, FlipL, FlipR, Swap, Mono };
  static const ProcInfo& describe() {
    static const ProcInfo i{"trim", "Trim", "Utility", Kind::Effect,
      {{"gain", "Gain", "dB", -96, 24, 0, Scale::Db}, {"flipL", "Flip left", "", 0, 1, 0, Scale::Toggle}, {"flipR", "Flip right", "", 0, 1, 0, Scale::Toggle}, {"swap", "Swap channels", "", 0, 1, 0, Scale::Toggle}, {"mono", "Mono", "", 0, 1, 0, Scale::Toggle}},
      false, "Changes level and polarity, swaps left and right, or folds to mono."};
    return i;
  }
  Trim() : Processor(describe()) {}
  void prepare(double, int) override { reset(); }
  void reset() override { fresh_ = true; }
  void process(Block& b) override {
    float g = get(Gain) <= -96 ? 0.f : dbToGain(get(Gain)); if (fresh_) { last_ = g; fresh_ = false; }
    if (b.channels >= 2) {
      if (on(Swap)) std::swap_ranges(b.ch[0], b.ch[0] + b.frames, b.ch[1]);
      if (on(Mono)) for (int n = 0; n < b.frames; ++n) b.ch[0][n] = b.ch[1][n] = 0.5f * (b.ch[0][n] + b.ch[1][n]);
    }
    float d = (g - last_) / float(b.frames);
    for (int c = 0; c < b.channels; ++c) { float s = (c == 0 && on(FlipL)) || (c == 1 && on(FlipR)) ? -1.f : 1.f; float* x = b.ch[c]; for (int n = 0; n < b.frames; ++n) x[n] *= s * (last_ + d * float(n + 1)); }
    last_ = g;
  }
private:
  float last_ = 1; bool fresh_ = true;
};
REGISTER_PROC(Trim)
} // namespace daw
