// Dynamic EQ: every band can move by itself when its own part of the sound (or of the sidechain) passes a threshold.
#include "dsp/dyn_core.h"
#include "dsp/eq_core.h"
namespace daw {
using namespace dsp;
namespace {
class DynamicEq final : public DynBase, public EqScreen {
public:
  static constexpr int Dyn = kEqBands * kEqFields, Out = Dyn + 4 * kEqBands, Listen = Out + 1; enum { Thresh, Range, Attack, Release };
  static const ProcInfo& describe() {
    static const ProcInfo i = [] {
      ProcInfo p{"dyneq", "Dynamic Equaliser", "EQ", Kind::Effect, {}, true, "Eight bands that can also move with the sound. Set a range: below zero turns a band down when it gets loud, above zero turns it up."}; addEqParams(p.params, kEqBands);
      for (int k = 1; k <= kEqBands; ++k) { std::string n = std::to_string(k), s = "Band " + n; p.params.push_back({"thresh" + n, "Threshold", "dB", -80, 0, -30, Scale::Db, {}, s}); p.params.push_back({"range" + n, "Range", "dB", -24, 24, 0, Scale::Db, {}, s}); p.params.push_back({"attack" + n, "Attack", "ms", .5f, 200, 10, Scale::Log, {}, s}); p.params.push_back({"release" + n, "Release", "ms", 5, 2000, 120, Scale::Log, {}, s}); }
      p.params.push_back({"out", "Output", "dB", -30, 30, 0, Scale::Db, {}, "Output"}); p.params.push_back({"listen", "Listen to band", "", 0, 8, 0, Scale::Choice, {"Off", "1", "2", "3", "4", "5", "6", "7", "8"}, "Output"}); return p; }(); return i;
  }
  DynamicEq() : DynBase(describe()) {}
  void prepare(double rate, int ch) override { rate_ = rate; bank_.prepare(rate, ch); ear_.prepare(rate); out_.setTime(.01, rate); key_.resize(ch, kBlock); dry_.resize(ch, kBlock); before.prepare(2, 65536); after.prepare(2, 65536); reset(); }
  void reset() override { bank_.reset(); grid_.reset(); ear_.reset(); for (auto& s : det_) s.reset(); y_ = _mm256_setzero_ps(); fresh_ = true; baseReset(); }
  float eqMoved(int k) const override { return now_[k].load(std::memory_order_relaxed); } int bands() const override { return kEqBands; } float bandGr(int k) const override { return -eqMoved(k); }
  void process(Block& b) override {
    const int n = b.frames, N = b.channels; before.push(b.ch, N, n); takeKey(b, key_); for (int c = 0; c < N; ++c) std::memcpy(dry_[c], b.ch[c], sizeof(float) * size_t(n)); alignas(32) float th[8], rg[8], sg[8], at[8], re[8]; bool any = false;
    for (int k = 0; k < kEqBands; ++k) { EqBand e = readEqBand(*this, 0, k); bank_.set(k, e); const int d = Dyn + 4 * k; const float r = e.on && eqHasGain(e.type) ? get(d + Range) : 0; th[k] = get(d + Thresh); rg[k] = std::fabs(r); sg[k] = r < 0 ? -1.f : 1.f; at[k] = timeCoef(get(d + Attack) / 1000., rate_); re[k] = timeCoef(get(d + Release) / 1000., rate_); any |= r != 0;
      float f = e.freq, q = std::max(e.q, .5f); if (e.type == EqType::LowShelf) { f *= .6f; q = .5f; } else if (e.type == EqType::HighShelf || e.type == EqType::Tilt) { f *= 1.7f; q = .5f; } if (f != df_[k] || q != dq_[k]) { df_[k] = f; dq_[k] = q; const float g = fastTanPi(std::min(f / float(rate_), .47f)), kk = 1 / q; a1_[k] = 1 / (1 + g * (g + kk)); a2_[k] = g * a1_[k]; a3_[k] = g * a2_[k]; kk_[k] = kk; } }
    const __m256 vth = _mm256_load_ps(th), vrg = _mm256_load_ps(rg), vat = _mm256_load_ps(at), vre = _mm256_load_ps(re), a1 = _mm256_load_ps(a1_), a2 = _mm256_load_ps(a2_), a3 = _mm256_load_ps(a3_), vk = _mm256_load_ps(kk_), zero = _mm256_setzero_ps(); alignas(32) float most[kBlock]{};
    grid_.run(n, [&](int from, int m, bool first) {
      if (first) { alignas(32) float t[8]; _mm256_store_ps(t, y_); for (int k = 0; k < 8; ++k) { const float g = t[k] < 1e-4f ? 0.f : t[k] * sgn_[k]; bank_.push(k, g); now_[k].store(g, std::memory_order_relaxed); } }
      bank_.run(b.ch, N, from, m, first); for (int k = 0; k < 8; ++k) sgn_[k] = sg[k];
      if (any || moving_) { __m256 y = y_; const __m256 h = _mm256_set1_ps(3), sl = _mm256_set1_ps(.8f), kn = _mm256_set1_ps(.8f / 12);
        for (int i = from; i < from + m; ++i) { // all eight detectors at once. For a band-pass, band^2 - low x high is the squared envelope without ripple
          __m256 e = _mm256_set1_ps(1e-20f); for (int c = 0; c < N; ++c) { Svf8& s = det_[c]; const __m256 x = _mm256_set1_ps(key_[c][i]), v3 = _mm256_sub_ps(x, s.s2), v1 = _mm256_fmadd_ps(a2, v3, _mm256_mul_ps(a1, s.s1)), v2 = _mm256_fmadd_ps(a3, v3, _mm256_fmadd_ps(a2, s.s1, s.s2)); s.s1 = _mm256_sub_ps(_mm256_add_ps(v1, v1), s.s1); s.s2 = _mm256_sub_ps(_mm256_add_ps(v2, v2), s.s2); const __m256 hp = _mm256_sub_ps(_mm256_fnmadd_ps(vk, v1, x), v2), b2 = _mm256_mul_ps(v1, v1); e = _mm256_max_ps(e, _mm256_mul_ps(_mm256_mul_ps(vk, vk), _mm256_max_ps(b2, _mm256_fnmadd_ps(v2, hp, b2)))); }
          const __m256 o = _mm256_sub_ps(_mm256_mul_ps(fastLog2(e), _mm256_set1_ps(.5f * kDbPerOct)), vth), q = _mm256_max_ps(_mm256_add_ps(o, h), zero), g = _mm256_min_ps(vrg, _mm256_blendv_ps(_mm256_mul_ps(kn, _mm256_mul_ps(q, q)), _mm256_mul_ps(sl, o), _mm256_cmp_ps(o, h, _CMP_GE_OQ))), a = _mm256_blendv_ps(vre, vat, _mm256_cmp_ps(g, y, _CMP_GT_OQ)); y = _mm256_fmadd_ps(a, _mm256_sub_ps(y, g), g);
        }
        y_ = y; alignas(32) float t[8]; _mm256_store_ps(t, y); float top = 0; for (int k = 0; k < 8; ++k) if (t[k] > std::fabs(top)) top = -t[k] * sg[k]; for (int i = from; i < from + m; ++i) most[i] = top; moving_ = _mm256_movemask_ps(_mm256_cmp_ps(y, _mm256_set1_ps(1e-4f), _CMP_GT_OQ)) != 0; if (!any && !moving_) y_ = zero; }
    });
    out_.target(fastDbToGain(get(Out))); if (fresh_) out_.snap(out_.goal()); fresh_ = false; applyGain(out_, b.ch, N, n);
    int l = choice(Listen); if (l) { EqBand e = readEqBand(*this, 0, l - 1); ear_.set(true, e.freq, std::max(e.q, 1.f), e.type == EqType::LowShelf || e.type == EqType::LowCut, e.type == EqType::HighShelf || e.type == EqType::HighCut); } else ear_.set(false, 0, 0); ear_.run(b.ch, N, n); after.push(b.ch, N, n); record(dry_.ptrs(), b.ch, N, n, most);
  }
private:
  double rate_ = 48000; bool fresh_ = true, moving_ = false; EqBank bank_; Grid<kEqCell> grid_; EqListen ear_; Smooth out_; Planes key_, dry_; Svf8 det_[kMaxCh]; __m256 y_ = _mm256_setzero_ps(); alignas(32) float a1_[8]{}, a2_[8]{}, a3_[8]{}, kk_[8]{}; float df_[8]{}, dq_[8]{}, sgn_[8]{1, 1, 1, 1, 1, 1, 1, 1}; std::atomic<float> now_[8]{};
};
REGISTER_PROC(DynamicEq)
}
} // namespace daw
