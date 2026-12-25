// Compressor, and the gate and expander.
#include "dsp/dyn_core.h"
namespace daw {
using namespace dsp;
namespace {
constexpr double kLookMs = 10; // the delay when lookahead is on; how much of it is used can then change freely
class Compressor final : public DynBase {
public:
  enum { Thresh, Ratio, Knee, Range, Attack, Release, AutoRel, Hold, Detect, Look, LookMs, Link, Hp, Lp, Ear, Makeup, AutoGain, Mix };
  static const ProcInfo& describe() {
    static const ProcInfo i{"comp", "Compressor", "Dynamics", Kind::Effect,
      {{"thresh", "Threshold", "dB", -60, 0, -18, Scale::Db, {}, "Level"}, {"ratio", "Ratio", ":1", 1, 30, 4, Scale::Log, {}, "Level"}, {"knee", "Knee", "dB", 0, 30, 6, Scale::Db, {}, "Level"}, {"range", "Most reduction", "dB", 0, 60, 60, Scale::Db, {}, "Level"},
       {"attack", "Attack", "ms", .02f, 250, 10, Scale::Log, {}, "Timing"}, {"release", "Release", "ms", 5, 3000, 120, Scale::Log, {}, "Timing"}, {"autoRel", "Auto release", "", 0, 1, 0, Scale::Toggle, {}, "Timing"}, {"hold", "Hold", "ms", 0, 500, 0, Scale::Linear, {}, "Timing"},
       {"detect", "Detector", "", 0, 1, 0, Scale::Choice, {"Peak", "RMS"}, "Detector"}, {"look", "Lookahead", "", 0, 1, 0, Scale::Toggle, {}, "Detector"}, {"lookMs", "Look ahead by", "ms", 0, 10, 2, Scale::Linear, {}, "Detector"}, {"link", "Channel link", "%", 0, 100, 100, Scale::Linear, {}, "Detector"},
       {"scHp", "Key low cut", "Hz", 10, 2000, 10, Scale::Log, {}, "Key filter"}, {"scLp", "Key high cut", "Hz", 200, 20000, 20000, Scale::Log, {}, "Key filter"}, {"listen", "Listen to key", "", 0, 1, 0, Scale::Toggle, {}, "Key filter"},
       {"makeup", "Make-up", "dB", -20, 36, 0, Scale::Db, {}, "Output"}, {"autoGain", "Auto make-up", "", 0, 1, 0, Scale::Toggle, {}, "Output"}, {"mix", "Mix", "%", 0, 100, 100, Scale::Linear, {}, "Output"}},
      true, "Turns down what is louder than the threshold. Lookahead adds 10 ms of delay, which the mixer makes up for."}; return i;
  }
  Compressor() : DynBase(describe()) {}
  void prepare(double rate, int ch) override {
    rate_ = rate; ch_ = ch; for (auto* p : {&key_, &db_, &dry_}) p->resize(ch, kBlock); for (auto* k : {&th_, &sl_, &kn_, &rg_, &mk_, &mx_, &lk_, &er_}) k->prepare(rate); kf_.prepare(rate); det_.prepare(rate); const int l = int(rate * kLookMs / 1000 + .5); d_.prepare(ch, l, rate); kd_.prepare(ch, l, rate); reset();
  }
  void reset() override { fresh_ = true; kf_.reset(); det_.reset(); d_.reset(); kd_.reset(); for (auto& b : bal_) b.reset(); baseReset(); }
  int latency() const override { return on(Look) ? int(rate_ * kLookMs / 1000 + .5) : 0; }
  static float slope(float ratio) { return 1 - 1 / ratio; }
  float still(float in) const { return std::min(kneeGain(in - get(Thresh), get(Knee) + .01f, slope(get(Ratio))), get(Range)); }
  float makeup() const { return get(Makeup) + (on(AutoGain) ? still(0) * .5f : 0); }
  bool curve(float in, float& out) const override { float w = get(Mix) / 100, g = fastDbToGain(-still(in) + makeup()); out = in + fastGainToDb(1 - w + w * g); return true; }
  void process(Block& b) override {
    const int n = b.frames, N = b.channels, lat = latency(); const float *th = th_.run(get(Thresh), n, fresh_), *sl = sl_.run(slope(get(Ratio)), n, fresh_), *kn = kn_.run(get(Knee) + .01f, n, fresh_), *rg = rg_.run(get(Range), n, fresh_), *mk = mk_.run(makeup(), n, fresh_), *mx = mx_.run(get(Mix) / 100, n, fresh_), *lk = lk_.run(get(Link) / 100, n, fresh_), *er = er_.run(on(Ear) ? 1.f : 0.f, n, fresh_); fresh_ = false;
    takeKey(b, key_); kf_.set(get(Hp), get(Lp)); kf_.run(key_.ptrs(), N, n); d_.set(lat); kd_.set(lat ? lat - std::min(lat, int(get(LookMs) * rate_ / 1000)) : 0); d_.run(b.ch, N, n); kd_.run(key_.ptrs(), N, n); for (int c = 0; c < N; ++c) std::memcpy(dry_[c], b.ch[c], sizeof(float) * size_t(n));
    det_.run(key_.ptrs(), N, n, db_.ptrs(), choice(Detect) == 1); const bool one = lk_.still && lk[0] == 1 && allSame(bal_, N); if (one) { float* m = db_[0]; for (int c = 1; c < N; ++c) for (int i = 0; i < n; ++i) m[i] = std::max(m[i], db_[c][i]); } else LevelDetector::link(db_.ptrs(), N, n, lk);
    const auto t = Ballistics::times(rate_, get(Attack), get(Release), get(Hold), on(AutoRel)); alignas(32) float most[kBlock]{};
    for (int c = 0; c < N; ++c) {
      float* g = db_[one ? 0 : c]; if (c == 0 || !one) { for (int i = 0; i < n; ++i) { float o = g[i] - th[i], h = kn[i] * .5f, q = o + h, a = q <= 0 ? 0.f : o >= h ? sl[i] * o : sl[i] * q * q / (2 * kn[i]); g[i] = std::min(a, rg[i]); } bal_[c].run(g, g, n, t); for (int i = 0; i < n; ++i) { most[i] = std::max(most[i], g[i]); g[i] = mk[i] - g[i]; } gain_(g, n); if (one) for (int k = 1; k < N; ++k) bal_[k] = bal_[0]; }
      float* x = b.ch[c]; const float* k = key_[c]; if (er_.still && er[0] == 0) for (int i = 0; i < n; ++i) x[i] *= 1 + mx[i] * (g[i] - 1); else for (int i = 0; i < n; ++i) { float y = x[i] * (1 + mx[i] * (g[i] - 1)); x[i] = y + er[i] * (k[i] - y); }
    }
    record(dry_.ptrs(), b.ch, N, n, most);
  }
private:
  static void gain_(float* g, int n) { dbToGain(g, g, n); }
  double rate_ = 48000; int ch_ = 2; bool fresh_ = true; Planes key_, db_, dry_; Knob th_, sl_, kn_, rg_, mk_, mx_, lk_, er_; KeyFilter kf_; LevelDetector det_; FadeDelay d_, kd_; Ballistics bal_[kMaxCh];
};
REGISTER_PROC(Compressor)

// Gate and expander. Opens above the threshold; once open it stays open until the level falls by the hysteresis as well.
class Gate final : public DynBase {
public:
  enum { Mode, Thresh, Hyst, Ratio, Range, Attack, Hold, Release, Look, LookMs, Link, Hp, Lp, Ear };
  static const ProcInfo& describe() {
    static const ProcInfo i{"gate", "Gate and Expander", "Dynamics", Kind::Effect,
      {{"mode", "Mode", "", 0, 2, 0, Scale::Choice, {"Gate", "Expander", "Ducker"}, "Level"}, {"thresh", "Threshold", "dB", -80, 0, -40, Scale::Db, {}, "Level"}, {"hyst", "Hysteresis", "dB", 0, 24, 4, Scale::Db, {}, "Level"}, {"ratio", "Ratio (expander)", ":1", 1, 20, 2, Scale::Log, {}, "Level"}, {"range", "Range", "dB", 0, 90, 60, Scale::Db, {}, "Level"},
       {"attack", "Attack", "ms", .02f, 200, 1, Scale::Log, {}, "Timing"}, {"hold", "Hold", "ms", 0, 2000, 40, Scale::Log, {}, "Timing"}, {"release", "Release", "ms", 2, 4000, 150, Scale::Log, {}, "Timing"},
       {"look", "Lookahead", "", 0, 1, 0, Scale::Toggle, {}, "Detector"}, {"lookMs", "Look ahead by", "ms", 0, 10, 2, Scale::Linear, {}, "Detector"}, {"link", "Channel link", "%", 0, 100, 100, Scale::Linear, {}, "Detector"},
       {"scHp", "Key low cut", "Hz", 10, 5000, 10, Scale::Log, {}, "Key filter"}, {"scLp", "Key high cut", "Hz", 200, 20000, 20000, Scale::Log, {}, "Key filter"}, {"listen", "Listen to key", "", 0, 1, 0, Scale::Toggle, {}, "Key filter"}},
      true, "Turns down what is quieter than the threshold. Ducker does the opposite: it turns down while the key is loud. Lookahead adds 10 ms of delay."}; return i;
  }
  Gate() : DynBase(describe()) {}
  void prepare(double rate, int ch) override { rate_ = rate; for (auto* p : {&key_, &db_, &dry_}) p->resize(ch, kBlock); for (auto* k : {&th_, &rg_, &lk_, &er_}) k->prepare(rate); kf_.prepare(rate); det_.prepare(rate); const int l = int(rate * kLookMs / 1000 + .5); d_.prepare(ch, l, rate); kd_.prepare(ch, l, rate); reset(); }
  void reset() override { fresh_ = true; kf_.reset(); det_.reset(); d_.reset(); kd_.reset(); for (auto& s : st_) s = {}; baseReset(); }
  int latency() const override { return on(Look) ? int(rate_ * kLookMs / 1000 + .5) : 0; }
  bool curve(float in, float& out) const override { float o = in - get(Thresh), r = get(Range); int m = choice(Mode); out = in - (m == 0 ? (o >= 0 ? 0 : r) : m == 2 ? (o >= 0 ? r : 0) : std::min(r, std::max(0.f, -o * (get(Ratio) - 1)))); return true; }
  void process(Block& b) override {
    const int n = b.frames, N = b.channels, lat = latency(), mode = choice(Mode); const float *th = th_.run(get(Thresh), n, fresh_), *rg = rg_.run(get(Range), n, fresh_), *lk = lk_.run(get(Link) / 100, n, fresh_), *er = er_.run(on(Ear) ? 1.f : 0.f, n, fresh_);
    takeKey(b, key_); kf_.set(get(Hp), get(Lp)); kf_.run(key_.ptrs(), N, n); d_.set(lat); kd_.set(lat ? lat - std::min(lat, int(get(LookMs) * rate_ / 1000)) : 0); d_.run(b.ch, N, n); kd_.run(key_.ptrs(), N, n); for (int c = 0; c < N; ++c) std::memcpy(dry_[c], b.ch[c], sizeof(float) * size_t(n));
    det_.run(key_.ptrs(), N, n, db_.ptrs(), false); const bool one = lk_.still && lk[0] == 1 && allSame(st_, N); if (one) { float* m = db_[0]; for (int c = 1; c < N; ++c) for (int i = 0; i < n; ++i) m[i] = std::max(m[i], db_[c][i]); } else LevelDetector::link(db_.ptrs(), N, n, lk);
    const float at = timeCoef(get(Attack) / 1000., rate_), re = timeCoef(get(Release) / 1000., rate_), hy = get(Hyst), ex = get(Ratio) - 1; const int hold = int(get(Hold) * rate_ / 1000) + int(rate_ * .002); alignas(32) float most[kBlock]{}; // 2 ms more, so slow bass does not chatter
    for (int c = 0; c < N; ++c) {
      float* g = db_[one ? 0 : c];
      if (c == 0 || !one) {
        St s = st_[c]; if (fresh_) { s.open = false; s.y = mode == 2 ? 0 : rg[0]; }
        for (int i = 0; i < n; ++i) {
          const float o = g[i] - th[i]; if (o >= 0) { s.open = true; s.held = hold; } else if (o < -hy && s.open && --s.held <= 0) s.open = false; else if (o >= -hy && s.open) s.held = std::max(s.held, 1);
          float want = mode == 0 ? (s.open ? 0.f : rg[i]) : mode == 2 ? (s.open ? rg[i] : 0.f) : std::min(rg[i], std::max(0.f, -o * ex)); if (mode == 1 && s.held > 0 && s.open) want = 0;
          const bool opening = mode == 2 ? want > s.y : want < s.y; s.y = want + (s.y - want) * (opening ? at : re); g[i] = s.y; most[i] = std::max(most[i], s.y);
        }
        st_[c] = s; if (one) for (int k = 1; k < N; ++k) st_[k] = s; for (int i = 0; i < n; ++i) g[i] = -g[i]; dbToGain(g, g, n);
      }
      float* x = b.ch[c]; const float* k = key_[c]; for (int i = 0; i < n; ++i) { float y = x[i] * g[i]; x[i] = y + er[i] * (k[i] - y); }
    }
    fresh_ = false; record(dry_.ptrs(), b.ch, N, n, most);
  }
private:
  struct St { float y = 0; bool open = false; int held = 0; bool operator==(const St&) const = default; }; double rate_ = 48000; bool fresh_ = true; Planes key_, db_, dry_; Knob th_, rg_, lk_, er_; KeyFilter kf_; LevelDetector det_; FadeDelay d_, kd_; St st_[kMaxCh];
};
REGISTER_PROC(Gate)
}
} // namespace daw
