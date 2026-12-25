// True peak limiter. The gain is worked out from the waveform between the samples, held over the lookahead, and smoothed by two moving averages, so it has always
// come all the way down when a peak arrives. Changing gain bends the waveform a very little, so a second, short stage removes what that adds.
#include "dsp/dyn_core.h"
#include "dsp/common/oversample.h"
namespace daw {
using namespace dsp;
namespace {
class Stage { // audio leaves latency() samples late
public:
  void prepare(int ch, double rate, double mostMs) {
    rate_ = rate; most_ = std::max(8, int(rate * mostMs / 1000)); tp_.prepare(ch); pk_.resize(ch, kBlock); ed_.resize(ch, kBlock); wait_.prepare(ch, kEdge); wait_.setDelay(kEdge); d_.prepare(ch, latency()); d_.setDelay(latency()); one_ = std::vector<One>(size_t(ch)); for (auto& o : one_) { o.max.prepare(most_ + 4); o.edge.prepare(2 * kEdge + 2); o.edge.setWindow(2 * kEdge + 1); o.a.prepare(most_ / 2 + 2); o.b.prepare(most_ / 2 + 2); o.late.prepare(1, most_ + 4); } reset();
  }
  void reset() { tp_.reset(); d_.reset(); wait_.reset(); for (auto& o : one_) { o.max.reset(); o.edge.reset(); o.a.reset(0); o.b.reset(0); o.late.reset(); o.bal.reset(); o.last = 0; } apart_ = false; }
  int latency() const { return TruePeak::delay() + kEdge + most_; }
  void setLook(double ms) { look_ = std::clamp(int(rate_ * ms / 1000), 4, most_); int h = look_ / 2; for (auto& o : one_) { o.max.setWindow(look_ + 1); o.a.setLength(h + 1); o.b.setLength(look_ - h + 1); o.late.setDelay(most_ - look_); } }
  // ceilDb: one value per sample. gr: reduction applied, loudest channel, in dB. link 0..1
  void run(float* const* x, int N, int n, const float* ceilDb, bool true_, const Ballistics::Times& t, const float* link, bool linked, float* gr) {
    if (!linked && !apart_) { for (size_t c = 1; c < one_.size(); ++c) one_[c].follow(one_[0]); apart_ = true; } linked = !apart_; // channels part company once, from the same history, and then stay separate
    tp_.run(x, N, n, pk_.ptrs(), ed_.ptrs()); wait_.process(pk_.ptrs(), N, n); for (int c = 0; c < N; ++c) { float *e = ed_[c], *p = pk_[c]; for (int i = 0; i < n; ++i) e[i] = std::fabs(e[i]); one_[size_t(c)].edge.run(e, n); for (int i = 0; i < n; ++i) p[i] += e[i]; } if (!true_) { float* j[kMaxCh]; for (int c = 0; c < N; ++c) j[c] = pk_[c]; d_.write(x, N, n); d_.read(j, N, n, TruePeak::delay() + kEdge); for (int c = 0; c < N; ++c) for (int i = 0; i < n; ++i) pk_[c][i] = std::fabs(pk_[c][i]); }
    for (int c = 0; c < N; ++c) { gainToDb(pk_[c], pk_[c], n); for (int i = 0; i < n; ++i) pk_[c][i] = std::min(120.f, std::max(0.f, pk_[c][i] - ceilDb[i])); } LevelDetector::link(pk_.ptrs(), N, n, link); d_.process(x, N, n); for (int i = 0; i < n; ++i) gr[i] = 0;
    for (int c = 0; c < N; ++c) {
      auto& o = one_[size_t(c)]; float* p = pk_[linked ? 0 : c];
      if (c == 0 || !linked) {
        { const float last = p[n - 1]; for (int i = n - 1; i > 0; --i) p[i] = std::max(p[i], p[i - 1]); p[0] = std::max(p[0], o.last); o.last = last; } o.max.run(p, n); o.bal.run(p, p, n, t); // instant down, release up: never less than the held peak
        for (int i = 0; i < n; ++i) p[i] = 128 * o.b.next(o.a.next(p[i] * (1.f / 128))); float* q[1] = {p}; o.late.process(q, 1, n); for (int i = 0; i < n; ++i) { if (p[i] < 1e-5f) p[i] = 0; gr[i] = std::max(gr[i], p[i]); p[i] = -p[i]; } dbToGain(p, p, n);
      }
      for (int i = 0; i < n; ++i) x[c][i] *= p[i];
    }
  }
private:
  struct One { SlidingPeak max, edge; BoxAverage a, b; BlockDelay late; Ballistics bal; float last = 0; void follow(const One& o) { max.copyFrom(o.max); a = o.a; b = o.b; late.copyFrom(o.late); bal = o.bal; last = o.last; } }; bool apart_ = false; // same sizes, so the copies do not allocate
  double rate_ = 48000; int most_ = 8, look_ = 8; TruePeak tp_; Planes pk_, ed_; BlockDelay d_, wait_; static constexpr int kEdge = 16; std::vector<One> one_;
};
class Limiter final : public DynBase {
public:
  enum { Gain, Ceiling, Look, Release, AutoRel, Link, Tp, Match, Delta };
  static const ProcInfo& describe() {
    static const ProcInfo i{"limiter", "Limiter", "Dynamics", Kind::Effect,
      {{"gain", "Input gain", "dB", -12, 36, 0, Scale::Db, {}, "Level"}, {"ceiling", "Ceiling", "dB", -24, 0, -1, Scale::Db, {}, "Level"}, {"look", "Lookahead", "ms", .2f, 5, 2.5f, Scale::Log, {}, "Timing"}, {"release", "Release", "ms", 1, 1000, 80, Scale::Log, {}, "Timing"}, {"autoRel", "Auto release", "", 0, 1, 1, Scale::Toggle, {}, "Timing"},
       {"link", "Channel link", "%", 0, 100, 100, Scale::Linear, {}, "Options"}, {"tp", "True peak", "", 0, 1, 1, Scale::Toggle, {}, "Options"}, {"match", "Level match", "", 0, 1, 0, Scale::Toggle, {}, "Options"}, {"delta", "Hear what is cut", "", 0, 1, 0, Scale::Toggle, {}, "Options"}},
      false, "Nothing gets past the ceiling, not even between samples. Level match takes the input gain off again so you can judge the sound, not the loudness."}; return i;
  }
  Limiter() : DynBase(describe()) {}
  void prepare(double rate, int ch) override { rate_ = rate; a_.prepare(ch, rate, 5); b_.prepare(ch, rate, 1); b_.setLook(1); dry_.resize(ch, kBlock); in_.resize(ch, kBlock); dd_.prepare(ch, latency()); dd_.setDelay(latency()); for (auto* k : {&gn_, &ce_, &lk_, &mt_, &dl_}) k->prepare(rate); reset(); }
  void reset() override { a_.reset(); b_.reset(); dd_.reset(); fresh_ = true; look_ = -1; baseReset(); }
  int latency() const override { return a_.latency() + b_.latency(); }
  bool curve(float in, float& out) const override { out = std::min(in + get(Gain), get(Ceiling)) - (on(Match) ? get(Gain) : 0); return true; }
  void process(Block& b) override {
    const int n = b.frames, N = b.channels; const float *gn = gn_.run(fastDbToGain(get(Gain)), n, fresh_), *ce = ce_.run(get(Ceiling), n, fresh_), *lk = lk_.run(get(Link) / 100, n, fresh_), *mt = mt_.run(on(Match) ? fastDbToGain(-get(Gain)) : 1.f, n, fresh_), *dl = dl_.run(on(Delta) ? 1.f : 0.f, n, fresh_); fresh_ = false;
    if (float l = get(Look); l != look_) a_.setLook(look_ = l); for (int c = 0; c < N; ++c) { for (int i = 0; i < n; ++i) { float v = b.ch[c][i] * gn[i]; b.ch[c][i] = v < 1e6f && v > -1e6f ? v : 0.f; } std::memcpy(dry_[c], b.ch[c], sizeof(float) * size_t(n)); } dd_.process(dry_.ptrs(), N, n);
    alignas(32) float g1[kBlock], g2[kBlock], c1[kBlock], c2[kBlock]; for (int i = 0; i < n; ++i) { c1[i] = ce[i]; c2[i] = ce[i] - .02f; } const bool linked = lk_.still && lk[0] == 1;
    a_.run(b.ch, N, n, c1, on(Tp), Ballistics::times(rate_, 0, get(Release), 0, on(AutoRel)), lk, linked, g1); b_.run(b.ch, N, n, c2, on(Tp), Ballistics::times(rate_, 0, 20), lk, linked, g2); for (int i = 0; i < n; ++i) g1[i] += g2[i];
    for (int c = 0; c < N; ++c) { float* x = b.ch[c]; const float* d = dry_[c]; for (int i = 0; i < n; ++i) { float y = x[i] + dl[i] * (d[i] - x[i] - x[i]); x[i] = y * mt[i]; } } record(dry_.ptrs(), b.ch, N, n, g1);
  }
private:
  double rate_ = 48000; float look_ = -1; bool fresh_ = true; Stage a_, b_; Planes dry_, in_; BlockDelay dd_; Knob gn_, ce_, lk_, mt_, dl_;
};
REGISTER_PROC(Limiter)
}
} // namespace daw
