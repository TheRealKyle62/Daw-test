// Bus compressor with stepped controls, and the transient shaper.
#include "dsp/dyn_core.h"
namespace daw {
using namespace dsp;
namespace {
// The detector listens after the gain change (feedback) and to the combined power of all channels, so centre-heavy bass and wide pads pull it evenly and
// the knee softens by itself at low ratios. Loop time constants are stretched by the loop gain, so the marked times are what you get.
class BusComp final : public DynBase {
public:
  enum { Thresh, Ratio, Attack, Release, Hp, Makeup, Mix };
  static constexpr float kRatio[6] = {1.5f, 2, 3, 4, 6, 10}, kAttack[6] = {.1f, .3f, 1, 3, 10, 30}, kRelease[6] = {50, 100, 200, 400, 800, 0}, kHp[6] = {0, 40, 60, 90, 130, 200};
  static const ProcInfo& describe() {
    static const ProcInfo i{"buscomp", "Bus Compressor", "Dynamics", Kind::Effect,
      {{"thresh", "Threshold", "dB", -40, 0, -12, Scale::Db, {}, ""}, {"ratio", "Ratio", "", 0, 5, 1, Scale::Choice, {"1.5:1", "2:1", "3:1", "4:1", "6:1", "10:1"}, ""}, {"attack", "Attack", "", 0, 5, 4, Scale::Choice, {"0.1 ms", "0.3 ms", "1 ms", "3 ms", "10 ms", "30 ms"}, ""}, {"release", "Release", "", 0, 5, 5, Scale::Choice, {"50 ms", "100 ms", "200 ms", "400 ms", "800 ms", "Auto"}, ""},
       {"scHp", "Ignore bass below", "", 0, 5, 0, Scale::Choice, {"Off", "40 Hz", "60 Hz", "90 Hz", "130 Hz", "200 Hz"}, ""}, {"makeup", "Make-up", "dB", -6, 24, 0, Scale::Db, {}, ""}, {"mix", "Mix", "%", 0, 100, 100, Scale::Linear, {}, ""}},
      true, "Gentle glue for a mix or a group. All channels move together."}; return i;
  }
  BusComp() : DynBase(describe()) {}
  void prepare(double rate, int ch) override { rate_ = rate; for (auto* p : {&key_, &db_, &dry_}) p->resize(ch, kBlock); for (auto* k : {&th_, &kr_, &mk_, &mx_}) k->prepare(rate); kf_.prepare(rate); det_.prepare(rate); reset(); }
  void reset() override { kf_.reset(); det_.reset(); y_ = slow_ = 0; fresh_ = true; baseReset(); }
  static float still(float over, float r) { const float k = r - 1, kn = 9 / r; float g = 0; for (int i = 0; i < 30; ++i) g += (kneeGain(over - g, kn, k) - g) / (1 + k); return g; }
  bool curve(float in, float& out) const override { float g = fastDbToGain(-still(in - get(Thresh), kRatio[choice(Ratio)]) + get(Makeup)), w = get(Mix) / 100; out = in + fastGainToDb(1 - w + w * g); return true; }
  void process(Block& b) override {
    const int n = b.frames, N = b.channels; for (int c = 0; c < N; ++c) std::memcpy(dry_[c], b.ch[c], sizeof(float) * size_t(n)); takeKey(b, key_); kf_.set(kHp[choice(Hp)] > 0 ? kHp[choice(Hp)] : 10.f, 20000); kf_.run(key_.ptrs(), N, n); det_.run(key_.ptrs(), N, n, db_.ptrs(), false);
    const float *th = th_.run(get(Thresh), n, fresh_), *kr = kr_.run(kRatio[choice(Ratio)], n, fresh_), *mk = mk_.run(get(Makeup), n, fresh_), *mx = mx_.run(get(Mix) / 100, n, fresh_); fresh_ = false; float* l = db_[0];
    if (N > 1) { float s[kBlock]{}; const float w = 1.f / float(N); for (int c = 0; c < N; ++c) { float q[kBlock]; dbToGain(db_[c], q, n); for (int i = 0; i < n; ++i) s[i] += w * q[i] * q[i]; } mapBuf(s, l, n, [](__m256 v) { return _mm256_mul_ps(fastLog2(_mm256_max_ps(v, _mm256_set1_ps(1e-20f))), _mm256_set1_ps(.5f * kDbPerOct)); }, [](float v) { return fastLog2(std::max(v, 1e-20f)) * (.5f * kDbPerOct); }); }
    const bool aut = kRelease[choice(Release)] == 0; const double a = kAttack[choice(Attack)] * 1e-3 * rate_, r = (aut ? 90 : kRelease[choice(Release)]) * 1e-3 * rate_; const float up = float(1 / a), dn = float(1 / r), su = 1 - timeCoef(.5, rate_), sd = 1 - timeCoef(1.6, rate_); float y = y_, s = slow_; alignas(32) float g[kBlock], most[kBlock];
    for (int i = 0; i < n; ++i) { const float k = kr[i] - 1, x = l[i] - th[i], t = kneeGain(x - y, 9 / kr[i], k), d = t - y; float c = d > 0 ? up : dn; if (d <= 0 && aut && y < .8f * s) c = dn * .12f; c = std::min(c / (1 + k), .9f / (1 + k)); y += c * d; if (y < 1e-6f) y = 0; s += (y - s) * (y > s ? su : sd); most[i] = y; g[i] = mk[i] - y; }
    y_ = y; slow_ = s; dbToGain(g, g, n); for (int c = 0; c < N; ++c) { float* x = b.ch[c]; for (int i = 0; i < n; ++i) x[i] *= 1 + mx[i] * (g[i] - 1); } record(dry_.ptrs(), b.ch, N, n, most);
  }
private:
  double rate_ = 48000; bool fresh_ = true; float y_ = 0, slow_ = 0; Planes key_, db_, dry_; Knob th_, kr_, mk_, mx_; KeyFilter kf_; LevelDetector det_;
};
REGISTER_PROC(BusComp)

// Compares a quick and a slow follower of the level in dB. Where the quick one is ahead there is an attack; where a slow-falling one hangs above there is
// sustain. Only differences count, so loud and quiet hits are treated the same.
class Transient final : public DynBase {
public:
  enum { Attack, Sustain, ALen, SLen, Floor, Hp, Lp, Link, Out, Mix };
  static const ProcInfo& describe() {
    static const ProcInfo i{"transient", "Transient Shaper", "Dynamics", Kind::Effect,
      {{"attack", "Attack", "%", -100, 100, 0, Scale::Linear, {}, "Shape"}, {"sustain", "Sustain", "%", -100, 100, 0, Scale::Linear, {}, "Shape"}, {"aLen", "Attack length", "ms", 2, 100, 20, Scale::Log, {}, "Shape"}, {"sLen", "Sustain length", "ms", 50, 2000, 300, Scale::Log, {}, "Shape"}, {"floor", "Leave alone below", "dB", -90, -20, -70, Scale::Db, {}, "Shape"},
       {"scHp", "Key low cut", "Hz", 10, 5000, 10, Scale::Log, {}, "Key filter"}, {"scLp", "Key high cut", "Hz", 200, 20000, 20000, Scale::Log, {}, "Key filter"}, {"link", "Channel link", "%", 0, 100, 100, Scale::Linear, {}, "Output"}, {"out", "Output", "dB", -24, 24, 0, Scale::Db, {}, "Output"}, {"mix", "Mix", "%", 0, 100, 100, Scale::Linear, {}, "Output"}},
      true, "Makes hits sharper or softer and tails longer or shorter, whatever their level."}; return i;
  }
  Transient() : DynBase(describe()) {}
  void prepare(double rate, int ch) override { rate_ = rate; for (auto* p : {&key_, &db_, &dry_}) p->resize(ch, kBlock); for (auto* k : {&at_, &su_, &fl_, &lk_, &ou_, &mx_}) k->prepare(rate); kf_.prepare(rate); det_.prepare(rate); reset(); }
  void reset() override { kf_.reset(); det_.reset(); for (auto& e : e_) e = {}; fresh_ = true; baseReset(); }
  void process(Block& b) override {
    const int n = b.frames, N = b.channels; for (int c = 0; c < N; ++c) std::memcpy(dry_[c], b.ch[c], sizeof(float) * size_t(n)); takeKey(b, key_); kf_.set(get(Hp), get(Lp)); kf_.run(key_.ptrs(), N, n); det_.run(key_.ptrs(), N, n, db_.ptrs(), false);
    const float *at = at_.run(get(Attack) * .01f, n, fresh_), *su = su_.run(get(Sustain) * .01f, n, fresh_), *fl = fl_.run(get(Floor), n, fresh_), *lk = lk_.run(get(Link) / 100, n, fresh_), *ou = ou_.run(get(Out), n, fresh_), *mx = mx_.run(get(Mix) / 100, n, fresh_); fresh_ = false; LevelDetector::link(db_.ptrs(), N, n, lk); const bool one = lk_.still && lk[0] == 1 && allSame(e_, N);
    const float qu = timeCoef(.0004, rate_), qd = timeCoef(.035, rate_), sa = timeCoef(get(ALen) / 1000., rate_), sr = timeCoef(get(SLen) / 1000., rate_), sm = 1 - timeCoef(.0005, rate_); alignas(32) float most[kBlock]{};
    for (int c = 0; c < N; ++c) {
      float* g = db_[one ? 0 : c]; if (c == 0 || !one) {
        E e = e_[c]; for (int i = 0; i < n; ++i) { const float x = std::max(g[i], -90.f); e.f = x + (e.f - x) * (x > e.f ? qu : qd); e.a = e.f + (e.a - e.f) * (e.f > e.a ? sa : qd); e.s = e.f + (e.s - e.f) * (e.f > e.s ? 0 : sr); const float w = std::clamp((e.s - fl[i]) * .1f + 1, 0.f, 1.f), hit = std::min(e.f - e.a, 30.f), tail = std::min(e.s - e.f, 30.f), t = w * std::clamp(at[i] * .6f * hit + su[i] * .6f * tail, -36.f, 18.f); e.g += sm * (t - e.g); if (std::fabs(e.g) < 1e-6f) e.g = 0; if (std::fabs(e.g) > std::fabs(most[i])) most[i] = -e.g; g[i] = e.g + ou[i]; }
        e_[c] = e; if (one) for (int k = 1; k < N; ++k) e_[k] = e; dbToGain(g, g, n);
      }
      float* x = b.ch[c]; for (int i = 0; i < n; ++i) x[i] *= 1 + mx[i] * (g[i] - 1);
    }
    record(dry_.ptrs(), b.ch, N, n, most);
  }
private:
  struct E { float f = -90, a = -90, s = -90, g = 0; bool operator==(const E&) const = default; } e_[kMaxCh]; double rate_ = 48000; bool fresh_ = true; Planes key_, db_, dry_; Knob at_, su_, fl_, lk_, ou_, mx_; KeyFilter kf_; LevelDetector det_;
};
REGISTER_PROC(Transient)
}
} // namespace daw
