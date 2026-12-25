// Trim: gain, polarity, channel swap and mono. Also the model for how to write an effect.
#include "dsp/processor.h"
#include "dsp/common/smooth.h"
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
  void prepare(double rate, int) override { for (auto& m : m_) m.setTime(.01, rate); reset(); }
  void reset() override { fresh_ = true; }
  void process(Block& b) override { // every switch is a gain in a small mixing matrix, and gains glide, so nothing clicks
    float g = get(Gain) <= -96 ? 0.f : dbToGain(get(Gain)), l = on(FlipL) ? -g : g, r = on(FlipR) ? -g : g, a = 1, x = 0; if (on(Mono)) a = x = .5f; else if (on(Swap)) { a = 0; x = 1; } if (b.channels < 2) { a = 1; x = 0; }
    const float to[5] = {l * a, l * x, r * x, r * a, g}; bool move = false; for (int k = 0; k < 5; ++k) { m_[k].target(to[k]); if (fresh_) m_[k].snap(to[k]); move |= m_[k].moving(); } fresh_ = false;
    for (int at = 0; at < b.frames;) {
      const int n = std::min(b.frames - at, 64); float q[5][64]; if (move) for (int k = 0; k < 5; ++k) m_[k].fill(q[k], n); float* L = b.ch[0] + at;
      if (b.channels < 2) { if (move) for (int i = 0; i < n; ++i) L[i] *= q[0][i]; else for (int i = 0; i < n; ++i) L[i] *= to[0]; }
      else { float* R = b.ch[1] + at; if (move) for (int i = 0; i < n; ++i) { float u = L[i], v = R[i]; L[i] = u * q[0][i] + v * q[1][i]; R[i] = u * q[2][i] + v * q[3][i]; } else for (int i = 0; i < n; ++i) { float u = L[i], v = R[i]; L[i] = u * to[0] + v * to[1]; R[i] = u * to[2] + v * to[3]; } }
      for (int c = 2; c < b.channels; ++c) { float* y = b.ch[c] + at; if (move) for (int i = 0; i < n; ++i) y[i] *= q[4][i]; else for (int i = 0; i < n; ++i) y[i] *= g; } at += n;
    }
  }
private:
  dsp::Smooth m_[5]; bool fresh_ = true;
};
REGISTER_PROC(Trim)
} // namespace daw
