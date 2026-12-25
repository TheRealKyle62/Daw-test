#pragma once
// The reverb tank used by Reverb and Shimmer: a diffuser that turns each sound into thousands of echoes, then 32 delay lines
// feeding each other through a lossless mix. The mix itself turns slowly, which moves the resonances about so none can ring,
// and because every delay is a whole number of samples nothing is lost to interpolation: with decay off it holds for ever.
#include "dsp/fx_util.h"
namespace daw::fxu {
// A whole-sample delay that crossfades to its new length.
struct FadeTap {
  int cur = 0, next = 0, want = 0, at = 0, len = 0;
  void jump(int d) { cur = next = want = d; at = 0; }
  void set(int d) { want = d; if (!at && want != cur) next = want; }
  bool fading() const { return next != cur; }
  void read(const Line& l, int ahead, float* o, int n, int fade) { // o[i] = the sample cur back from "ahead" samples before the newest
    if (!fading()) { l.read(ahead + cur, o, n); return; }
    alignas(32) float b[kBlock]; l.read(ahead + cur, o, n); l.read(ahead + next, b, n);
    for (int i = 0; i < n; ++i) { float x = std::min(1.f, float(++at) / float(fade)) * .25f; o[i] = o[i] * fastCos(x) + b[i] * fastSin(x); }
    if (at >= fade) { cur = next; at = 0; if (want != cur) next = want; }
  }
};
struct SpaceShape { float lineLo = 38, lineHi = 118, step[4] = {5, 13, 27, 43}; }; // milliseconds
class Space {
public:
  static constexpr int kLines = 32, kDiff = 16, kSteps = 4, kCell = 32;
  void prepare(double rate, float maxLineMs, float maxStepMs);
  void clear();
  void shape(const SpaceShape& s, float size, bool jump);
  void decay(float low, float mid, float high, float lowHz, float highHz, bool hold); // seconds to fall 60 dB in each band
  void motion(float depth, float hz) { depth_ = depth; hz_ = hz; }
  void diffusion(float d) { diffTo_ = d; }
  float level() const { return level_; }                 // brings the tail to the loudness of what went in
  void process(const float* const* in, int inCh, float* const* out, int outCh, int n, const float* feed); // feed: gain per sample for new sound, or null. out is overwritten
private:
  void chunk(const float* const* in, int inCh, float* const* out, int outCh, int n, const float* feed);
  double rate_ = 48000; Line line_[kLines], diff_[kSteps][kDiff]; FadeTap tap_[kLines], dtap_[kSteps][kDiff]; int fade_ = 2400;
  alignas(32) float gm_[3 * kLines]{}, gt_[3 * kLines]{}, gd_[3 * kLines]{}; bool move_ = false; /* mid, low - mid, high - mid: now, wanted, step a sample */ alignas(32) float s1_[kLines], s2_[kLines]; float k1_ = 0, k2_ = 0; // k: filter gains
  alignas(32) float ph_[kDiff], c_[kDiff], s_[kDiff], c1_[kDiff], s1r_[kDiff]; float depth_ = 1, hz_ = .5f, diffTo_ = 1, dc_ = .7071068f, ds_ = .7071068f, level_ = 1; int cell_ = 0; bool fresh_ = true;
};
int primeNear(int n);
} // namespace daw::fxu
