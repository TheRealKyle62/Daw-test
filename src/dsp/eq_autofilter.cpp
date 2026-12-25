// Creative filter: resonant, driven, moved by a wave and by the level of the sound.
#include "dsp/common/oversample.h"
#include "dsp/common/shaper.h"
#include "dsp/common/swap.h"
#include "dsp/dyn_core.h"
namespace daw {
using namespace dsp;
namespace {
float hash01(uint32_t k) { k ^= k >> 16; k *= 0x7feb352dU; k ^= k >> 15; k *= 0x846ca68bU; k ^= k >> 16; return float(k) * 4.656613e-10f - 1; } // -1..1
class AutoFilter final : public Processor, public DynScreen {
public:
  enum { Mode, Freq, Reso, Drive, LfoAmt, LfoShape, Sync, Rate, Beats, Spread, EnvAmt, Sens, Attack, Release, Mix, Out };
  static constexpr double kBeats[12] = {.125, 1 / 6., .25, 1 / 3., .5, .75, 1, 1.5, 2, 4, 8, 16};
  static const ProcInfo& describe() {
    static const ProcInfo i{"autofilter", "Creative Filter", "EQ", Kind::Effect,
      {{"mode", "Shape", "", 0, 6, 0, Scale::Choice, {"Low-pass 12", "Low-pass 24", "Band-pass 12", "Band-pass 24", "High-pass 12", "High-pass 24", "Notch"}, "Filter"}, {"freq", "Frequency", "Hz", 20, 18000, 900, Scale::Log, {}, "Filter"}, {"reso", "Resonance", "%", 0, 100, 25, Scale::Linear, {}, "Filter"}, {"drive", "Drive", "dB", 0, 36, 0, Scale::Db, {}, "Filter"},
       {"lfo", "Amount", "oct", -5, 5, 0, Scale::Linear, {}, "Wave"}, {"shape", "Wave", "", 0, 6, 0, Scale::Choice, {"Sine", "Triangle", "Saw up", "Saw down", "Square", "Random steps", "Random glide"}, "Wave"}, {"sync", "Follow the tempo", "", 0, 1, 1, Scale::Toggle, {}, "Wave"}, {"rate", "Speed", "Hz", .02f, 20, 1, Scale::Log, {}, "Wave"}, {"beats", "Length", "", 0, 11, 9, Scale::Choice, {"1/32", "1/16 triplet", "1/16", "1/8 triplet", "1/8", "1/8 dotted", "1/4", "1/4 dotted", "1/2", "1 bar", "2 bars", "4 bars"}, "Wave"}, {"spread", "Left to right", "deg", 0, 180, 0, Scale::Linear, {}, "Wave"},
       {"env", "Amount", "oct", -6, 6, 0, Scale::Linear, {}, "Follow the level"}, {"sens", "Sensitivity", "dB", -20, 40, 6, Scale::Db, {}, "Follow the level"}, {"attack", "Attack", "ms", .1f, 200, 5, Scale::Log, {}, "Follow the level"}, {"release", "Release", "ms", 5, 2000, 150, Scale::Log, {}, "Follow the level"}, {"mix", "Mix", "%", 0, 100, 100, Scale::Linear, {}, "Output"}, {"out", "Output", "dB", -24, 24, 0, Scale::Db, {}, "Output"}},
      true, "A filter that moves: with a wave, with the tempo, or with the loudness of this or another track. Runs at four times the rate so drive stays clean."}; return i;
  }
  AutoFilter() : Processor(describe()) {}
  int latency() const override { return Oversampler::latencyFor(4); }
  void prepare(double rate, int ch) override { rate_ = rate; os_.prepare(ch, 4); os_.setFactor(4); dry_.resize(ch, kBlock); d_.prepare(ch, latency()); d_.setDelay(latency()); for (auto* k : {&fr_, &re_, &dr_, &la_, &ea_, &mx_, &ou_, &sp_, &sn_}) k->prepare(rate, 12); md_.setTime(.006, rate); lag_ = 1 - timeCoef(.0015, rate); reset(); }
  void reset() override { os_.reset(); d_.reset(); for (auto& s : s_) for (auto& g : s) g.reset(); for (auto& s : sat_) s.reset(); env_ = 0; phase_ = 0; fresh_ = true; for (auto& l : mod_) l = 0; md_.reset(); hop_ = 0; }
  float meter(int w) const override { return w == 1 ? now_.load(std::memory_order_relaxed) : 0; } // 1: the frequency right now, first channel
  static float wave(int s, double ph) {
    const double fl = std::floor(ph); const float p = float(ph - fl); const uint32_t k = uint32_t(int64_t(fl));
    switch (s) { case 0: return fastSin(p); case 1: return 1 - 4 * std::fabs(p - .5f) < -1 ? -1.f : (p < .25f ? 4 * p : p < .75f ? 2 - 4 * p : 4 * p - 4); case 2: return 2 * p - 1; case 3: return 1 - 2 * p; case 4: return p < .5f ? 1.f : -1.f; case 5: return hash01(k); default: { float t = p * p * (3 - 2 * p), a = hash01(k); return a + t * (hash01(k + 1) - a); } }
  }
  void process(Block& b) override { md_.run(b, choice(Mode), [&](Block& p, int mode, const float* level) { piece(p, mode, level); }); }
private:
  void piece(Block& b, int mode, const float* duck) {
    const int n = b.frames, N = b.channels; if (mode != mode_) { mode_ = mode; for (auto& s : s_) for (auto& g : s) g.reset(); } const float *fr = fr_.run(fastLog2(get(Freq)), n, fresh_), *re = re_.run(get(Reso) * .01f, n, fresh_), *dr = dr_.run(get(Drive), n, fresh_), *la = la_.run(get(LfoAmt), n, fresh_), *ea = ea_.run(get(EnvAmt), n, fresh_), *mx = mx_.run(get(Mix) * .01f, n, fresh_), *ou = ou_.run(fastDbToGain(get(Out)), n, fresh_), *sp = sp_.run(get(Spread) / 360, n, fresh_), *sn = sn_.run(fastDbToGain(get(Sens)), n, fresh_);
    const Transport none, &t = b.tr ? *b.tr : none; const bool sync = on(Sync), run = sync && t.playing; const double inc = sync ? t.bpm / 60 / rate_ / kBeats[choice(Beats)] : get(Rate) / rate_; if (run) phase_ = t.beat / kBeats[choice(Beats)]; const int shape = choice(LfoShape); const float at = timeCoef(get(Attack) / 1000., rate_), rl = timeCoef(get(Release) / 1000., rate_);
    float oct[2][kBlock]; const float top = fastLog2(float(std::min(rate_ * .45, 20000.)));
    for (int i = 0; i < n; ++i) {
      float k = 0; if (b.side && b.sideChannels > 0) for (int c = 0; c < b.sideChannels; ++c) k = std::max(k, std::fabs(b.side[c][i])); else for (int c = 0; c < N; ++c) k = std::max(k, std::fabs(b.ch[c][i])); k = std::min(k * sn[i], 1.f); env_ = k + (env_ - k) * (k > env_ ? at : rl); const double ph = phase_ + inc * i + 1e-7; // the nudge keeps exact beats from falling either side by rounding
      for (int s = 0; s < 2; ++s) { const float w = la[i] != 0 ? la[i] * wave(shape, ph + (s ? double(sp[i]) : 0.)) : 0.f; mod_[s] += lag_ * (w + ea[i] * env_ - mod_[s]); oct[s][i] = std::clamp(fr[i] + mod_[s], 4.3f, top); } // the lag takes the click out of square and stepped waves
    }
    phase_ += inc * n; if (!run && phase_ > 1e6) phase_ -= 1e6; for (int c = 0; c < N; ++c) std::memcpy(dry_[c], b.ch[c], sizeof(float) * size_t(n)); d_.process(dry_.ptrs(), N, n); float* const* h = os_.up(b.ch, N, n);
    for (int c = 0; c < N; ++c) { // drive first, on the whole block
      float a[4 * kBlock]; const float* x = h[c]; bool any = false; for (int i = 0; i < n; ++i) { const float g = fastDbToGain(dr[i]); any |= dr[i] > 0; for (int q = 0; q < 4; ++q) a[4 * i + q] = x[4 * i + q] * g; } if (!any) { sat_[c].reset(a[4 * n - 1]); continue; } sat_[c].run(a, a, 4 * n);
      for (int i = 0; i < n; ++i) { const float amt = std::min(1.f, dr[i] * .2f), back = 1 / (1 + .5f * (fastDbToGain(dr[i]) - 1)), lv = 1 + amt * (back - 1); for (int q = 0; q < 4; ++q) h[c][4 * i + q] += amt * (a[4 * i + q] * lv - h[c][4 * i + q]); }
    }
    const __m256 one = _mm256_set1_ps(1), sg = _mm256_set1_ps(-0.f); const int md = mode_, poles = md == 1 || md == 3 || md == 5 ? 2 : 1, kind = md == 6 ? 3 : md / 2;
    for (int g = 0; g * 8 < N; ++g) {
      const int nc = std::min(8, N - g * 8); Svf8 a = s_[0][g], z = s_[1][g]; Co was = was_[g];
      for (int i = 0; i < n; ++i) {
        alignas(32) float o[8]; for (int c = 0; c < 8; ++c) o[c] = oct[c & 1][i]; const __m256 gg = fastTanPi(_mm256_mul_ps(fastExp2(_mm256_load_ps(o)), _mm256_set1_ps(float(.25 / rate_)))); Co to; to.k = _mm256_set1_ps(fastExp2(1 - 7.2f * re[i]) * (poles == 2 ? .72f : 1.f)); // damping from 2 down to 0.014
        to.a1 = _mm256_div_ps(one, _mm256_fmadd_ps(gg, _mm256_add_ps(gg, to.k), one)); to.a2 = _mm256_mul_ps(gg, to.a1); to.a3 = _mm256_mul_ps(gg, to.a2); if (fresh_ && i == 0) was = to; const __m256 fr4 = _mm256_set1_ps(.25f); const Co st{_mm256_mul_ps(fr4, _mm256_sub_ps(to.a1, was.a1)), _mm256_mul_ps(fr4, _mm256_sub_ps(to.a2, was.a2)), _mm256_mul_ps(fr4, _mm256_sub_ps(to.a3, was.a3)), _mm256_mul_ps(fr4, _mm256_sub_ps(to.k, was.k))};
        for (int q = 0; q < 4; ++q) {
          was = {_mm256_add_ps(was.a1, st.a1), _mm256_add_ps(was.a2, st.a2), _mm256_add_ps(was.a3, st.a3), _mm256_add_ps(was.k, st.k)}; alignas(32) float t8[8]{}; for (int c = 0; c < nc; ++c) t8[c] = h[g * 8 + c][4 * i + q]; __m256 x = _mm256_load_ps(t8);
          auto tick = [&](Svf8& s, __m256 in) { // past 4 (+12 dB) the resonance meets a soft limit reaching 8, so it sings instead of exploding
            const __m256 v3 = _mm256_sub_ps(in, s.s2), v1 = _mm256_fmadd_ps(was.a2, v3, _mm256_mul_ps(was.a1, s.s1)), v2 = _mm256_fmadd_ps(was.a3, v3, _mm256_fmadd_ps(was.a2, s.s1, s.s2)), n1 = _mm256_sub_ps(_mm256_add_ps(v1, v1), s.s1), ab = _mm256_andnot_ps(sg, n1), four = _mm256_set1_ps(4), over = _mm256_cmp_ps(ab, four, _CMP_GT_OQ);
            if (_mm256_movemask_ps(over)) { const __m256 e = _mm256_mul_ps(_mm256_sub_ps(ab, four), _mm256_set1_ps(.25f)), lim = _mm256_add_ps(four, _mm256_mul_ps(four, _mm256_div_ps(e, _mm256_add_ps(one, e)))); s.s1 = _mm256_blendv_ps(n1, _mm256_or_ps(lim, _mm256_and_ps(n1, sg)), over); } else s.s1 = n1; s.s2 = _mm256_sub_ps(_mm256_add_ps(v2, v2), s.s2);
            switch (kind) { case 0: return v2; case 1: return _mm256_mul_ps(was.k, v1); case 2: return _mm256_sub_ps(_mm256_fnmadd_ps(was.k, v1, in), v2); default: return _mm256_fnmadd_ps(was.k, v1, in); } };
          x = tick(a, x); if (poles == 2) x = tick(z, x); _mm256_store_ps(t8, x); for (int c = 0; c < nc; ++c) h[g * 8 + c][4 * i + q] = t8[c];
        }
        was = to;
      }
      s_[0][g] = a; s_[1][g] = z; was_[g] = was;
    }
    os_.down(b.ch, N, n); fresh_ = false; for (int c = 0; c < N; ++c) { float* x = b.ch[c]; const float* d = dry_[c]; for (int i = 0; i < n; ++i) x[i] *= duck[i]; for (int i = 0; i < n; ++i) x[i] = (d[i] + mx[i] * (x[i] - d[i])) * ou[i]; }
    now_.store(fastExp2(oct[0][n - 1]), std::memory_order_relaxed); for (int i = 0; i < n; ++i) if (++hop_ == kHop) { hop_ = 0; history.push({fastExp2(oct[0][i]), fastExp2(oct[1][i]), env_}); } // here: left frequency, right frequency, level
  }
  double rate_ = 48000, phase_ = 0; bool fresh_ = true; int mode_ = 0, hop_ = 0; float env_ = 0, mod_[2]{}, lag_ = 1; Swap md_; Oversampler os_; Planes dry_; BlockDelay d_; Knob fr_, re_, dr_, la_, ea_, mx_, ou_, sp_, sn_; Svf8 s_[2][2]; struct Co { __m256 a1, a2, a3, k; } was_[2]{}; CleanTanh sat_[kMaxCh]; std::atomic<float> now_{0};
};
REGISTER_PROC(AutoFilter)
}
} // namespace daw
