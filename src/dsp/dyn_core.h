#pragma once
// Parts every dynamics effect shares: the key signal (own sound or sidechain, filtered), level detection, the gain curve, attack and release, lookahead
// and the history the screen draws. Arrays named g or gr hold gain reduction in dB, positive meaning quieter.
#include "dsp/common/delay.h"
#include "dsp/common/env.h"
#include "dsp/common/filters.h"
#include "dsp/common/smooth.h"
#include "dsp/common/snapshot.h"
#include "dsp/processor.h"
namespace daw {
struct DynRec { float in = 0, out = 0, gr = 0; }; // peak in, peak out (linear) and most gain change in dB over one stretch; gr is negative when louder
struct DynScreen {
  virtual ~DynScreen() = default; dsp::Feed<DynRec, 4096> history; static constexpr int kHop = 256;
  virtual int bands() const { return 1; } virtual float bandGr(int) const { return 0; } // gain change now, dB, positive is quieter
  virtual bool curve(float inDb, float& outDb) const { return false; }              // the still curve from the controls, make-up included
};
// Soft-knee compression: how much quieter, for a level over the threshold.
inline float kneeGain(float over, float knee, float slope) { float h = knee * .5f; return over <= -h ? 0.f : over >= h ? slope * over : slope * (over + h) * (over + h) / (2.f * knee); }

class KeyFilter { // high-pass and low-pass, 12 dB per octave each, on the detector's signal. At the ends of their range they switch off
public:
  void prepare(double rate) { rate_ = rate; for (auto* s : {&h_, &l_}) s->setTime(.02, rate / 16); reset(); }
  void reset() { for (auto& a : s_) for (auto& b : a) b.reset(); fresh_ = true; grid_.reset(); }
  void set(float hp, float lp) { useH_ = hp > 10.5f; useL_ = lp < 19900; hp = std::min(hp, float(rate_ * .45)); lp = std::min(lp, float(rate_ * .45)); h_.target(dsp::fastLog2(hp)); l_.target(dsp::fastLog2(lp)); if (fresh_) { h_.snap(h_.goal()); l_.snap(l_.goal()); dirty_ = true; fresh_ = false; } }
  void run(float* const* x, int channels, int n);
private:
  double rate_ = 48000; dsp::Smooth h_, l_; dsp::Grid<16> grid_; dsp::Svf8 s_[2][2]; dsp::SvfCoef ch_, cl_; bool useH_ = false, useL_ = false, fresh_ = true, dirty_ = true;
};
class FadeDelay { // a delay whose length can change while running: the old and new places are crossfaded
public:
  void prepare(int channels, int most, double rate) { d_.prepare(channels, most); b_.resize(channels, dsp::kBlockMax); f_.setTime(.005, rate); reset(); }
  void reset() { d_.reset(); f_.snap(1); fresh_ = true; }
  void set(int d) { want_ = d; if (fresh_) { now_ = was_ = d; fresh_ = false; } }
  void run(float* const* x, int channels, int n);
private:
  dsp::BlockDelay d_; dsp::Planes b_; dsp::Ramp f_; int want_ = 0, now_ = 0, was_ = 0; bool fresh_ = true;
};
// Level of up to 16 channels in dB, without ripple even in the bass. RMS is scaled so that a steady sine reads the same as in peak mode.
class LevelDetector {
public:
  void prepare(double rate) { rate_ = rate; reset(); }
  void reset() { for (auto& a : a_) a.reset(); for (auto& m : m_) m = _mm256_setzero_ps(); }
  void run(const float* const* x, int channels, int n, float* const* db, bool rms, float rmsMs = 10); // rms: average over that time
  static void link(float* const* db, int channels, int n, const float* amount); // 0..1 towards the loudest channel
private:
  double rate_ = 48000; dsp::Analytic8 a_[2]; __m256 m_[2];
};
// Attack, hold and release on gain reduction in dB. Attack and release are the times to cover 63% of the way.
struct Ballistics {
  float y = 0, slow = 0; int held = 0; bool operator==(const Ballistics&) const = default; void reset() { y = slow = 0; held = 0; }
  struct Times { float attack = 0, release = 0, slowUp = 0, slowDown = 0; int hold = 0; bool automatic = false; };
  static Times times(double rate, float attackMs, float releaseMs, float holdMs = 0, bool automatic = false);
  void run(const float* want, float* out, int n, const Times& t);
};
class DynBase : public Processor, public DynScreen { // handles key, listen, lookahead delay and metering around run()
public:
  explicit DynBase(const ProcInfo& i) : Processor(i) {}
  float meter(int w) const override { return w == 0 ? gr_.load(std::memory_order_relaxed) : 0; }
protected:
  void baseReset() { hopAt_ = 0; rec_ = {}; }
  void record(const float* const* in, const float* const* out, int channels, int n, const float* gr); // gr: one array
  void takeKey(const Block& b, dsp::Planes& key) { const int n = b.frames; for (int c = 0; c < b.channels; ++c) std::memcpy(key[c], b.side && b.sideChannels > 0 ? b.side[std::min(c, b.sideChannels - 1)] : b.ch[c], sizeof(float) * size_t(n)); }
  std::atomic<float> gr_{0};
private:
  int hopAt_ = 0; DynRec rec_;
};
// One gain can serve every channel only while they are fully linked and their histories agree; otherwise switching over would jump.
template <class T> inline bool allSame(const T* s, int channels) { for (int c = 1; c < channels; ++c) if (!(s[c] == s[0])) return false; return true; }
struct Knob { // a smoothed control as an array, one value per sample
  dsp::Smooth s; float v[kBlock]; bool still = true; void prepare(double rate, double ms = 15) { s.setTime(ms / 1000, rate); }
  const float* run(float to, int n, bool fresh) { s.target(to); if (fresh) s.snap(to); still = !s.fill(v, n); return v; }
};
} // namespace daw
