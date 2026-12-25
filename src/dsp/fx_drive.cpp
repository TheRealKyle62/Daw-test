// Drive (eight curves at up to eight times the rate) and Bitcrusher.
// Each curve is averaged along the line between two neighbouring samples instead of being read at points, which removes most of the
// folding that oversampling alone leaves behind. The averages are written so that no small difference of large numbers appears.
#include "dsp/fx_util.h"
#include "dsp/presets.h"
namespace daw {
using namespace fxu;
namespace {
inline F8 soft(F8 a, F8 b) { F8 one = f8(1); return (a + b) / (_mm256_sqrt_ps(fma(a, a, one)) + _mm256_sqrt_ps(fma(b, b, one))); }                          // x / sqrt(1 + x^2)
inline F8 hard(F8 a, F8 b) { // clip at 1
  F8 lo = min8(a, b), hi = max8(a, b), one = f8(1), d = hi - lo, l = clamp8(lo, -1, 1), h = clamp8(hi, -1, 1), area = (h - l) * (h + l) * f8(.5f) + (max8(hi, one) - max8(lo, one)) - (min8(hi, zero8() - one) - min8(lo, zero8() - one));
  return sel(lt(d, f8(1e-5f)), clamp8((a + b) * f8(.5f), -1, 1), area / max8(d, f8(1e-5f)));
}
inline F8 fold(F8 a, F8 b) { F8 k = f8(1 / kTau), m = (a + b) * f8(.5f), h = (b - a) * f8(.5f), q = h * h, sc = sel(lt(abs8(h), f8(.05f)), f8(1) - q * f8(1.f / 6), fastSin(h * k) / sel(lt(abs8(h), f8(.05f)), f8(1), h)); return fastSin(m * k) * sc; } // sin x
inline F8 expArea(F8 x) { return x - (f8(1) - fastExp2(x * f8(-1.44269504f))); } // area under 1 - e^-x from 0, x >= 0
inline F8 fuzz(F8 a, F8 b) { // sign(x)(1 - e^-|x|): steep from the start
  F8 A = abs8(a), B = abs8(b), same = ge(a * b, zero8()), sg = _mm256_and_ps(sel(ge(A, B), a, b), f8(-0.f)), m = (A + B) * f8(.5f), h = abs8(B - A) * f8(.5f); F8 q = h * h; F8 e = fastExp2(m * f8(-1.44269504f)), sh = sel(lt(h, f8(.3f)), f8(1) + q * (f8(1.f / 6) + q * f8(1.f / 120)), (fastExp2(h * f8(1.44269504f)) - fastExp2(h * f8(-1.44269504f))) * f8(.5f) / max8(h, f8(.3f)));
  F8 s = _mm256_or_ps(f8(1) - e * sh, sg), big = max8(A, B), small = min8(A, B); F8 x = _mm256_or_ps((expArea(big) - expArea(small)) / max8(A + B, f8(1e-6f)), sg); return sel(same, s, sel(lt(A + B, f8(1e-3f)), (a + b) * f8(.5f), x));
}
inline F8 rectify(F8 a, F8 b) { F8 one = f8(1), A = abs8(a), B = abs8(b), ra = _mm256_sqrt_ps(fma(a, a, one)), rb = _mm256_sqrt_ps(fma(b, b, one)); return sel(ge(a * b, zero8()), (A + B) / (ra + rb), (A * A / (ra + one) + B * B / (rb + one)) / max8(A + B, f8(1e-9f))); } // the soft curve of |x|
}
class Drive final : public Fx {
public:
  enum { Curve, Amount, Bias, Focus, FocusHz, Tone, LowCut, Auto, Output, Mix, Quality };
  static const ProcInfo& describe() {
    static const ProcInfo i{"drive", "Drive", "Colour", Kind::Effect, {
      {"curve", "Curve", "", 0, 7, 0, Scale::Choice, {"Soft", "Warm", "Tape", "Crunch", "Hard", "Fuzz", "Fold", "Rectify"}, "Drive"}, {"drive", "Drive", "dB", 0, 48, 12, Scale::Linear, {}, "Drive"}, {"bias", "Uneven", "%", -100, 100, 0, Scale::Linear, {}, "Drive"}, {"focus", "Focus", "dB", -18, 18, 0, Scale::Linear, {}, "Drive"}, {"focushz", "Focus frequency", "Hz", 60, 10000, 800, Scale::Log, {}, "Drive"},
      {"tone", "Tone", "%", -100, 100, 0, Scale::Linear, {}, "Output"}, {"lowcut", "Low cut before", "Hz", 10, 1000, 10, Scale::Log, {}, "Drive"}, {"auto", "Hold the level", "", 0, 1, 1, Scale::Toggle, {}, "Output"}, {"output", "Output", "dB", -48, 24, 0, Scale::Db, {}, "Output"}, {"mix", "Mix", "%", 0, 100, 100, Scale::Linear, {}, "Output"}, {"quality", "Quality", "", 0, 2, 2, Scale::Choice, {"Light", "High", "Highest"}, "Output"}},
      false, "Saturation and distortion with eight curves. Focus boosts one area before the curve and takes it back out after, so you choose what distorts. Changing the quality changes the delay, which is made up for."};
    return i;
  }
  Drive() : Fx(describe(), 35) {}
  void prepare(double rate, int ch) override { base(rate); ch_ = std::min(ch, kMaxCh); for (int q = 0; q < 3; ++q) for (int c = 0; c < ch_; ++c) over_[q][c].prepare(factor(q), true); int m = 0; for (int q = 0; q < 3; ++q) m = std::max(m, over_[q][0].latency()); for (int c = 0; c < ch_; ++c) dry_[c].prepare(m + 8); xf_.prepare(rate, 25); gate_.prepare(rate, 12); clear(); }
  int latency() const override { return over_[choice(Quality)][0].latency(); }
  double tail() const override { return .1; }
  void clear() override { for (auto& q : over_) for (auto& o : q) o.reset(); for (int c = 0; c < kMaxCh; ++c) { dry_[c].clear(); dc_[c] = {}; pre_[c] = {}; f1_[c] = {}; f2_[c] = {}; t_[c] = {}; last_[c][0] = last_[c][1] = 0; } curve_ = old_ = choice(Curve); q_ = choice(Quality); xf_.jump(1); gate_.jump(1); fresh2_ = true; }
  void process(Block& b) override {
    pull(); int n = b.frames, ch = std::min(b.channels, ch_); if (choice(Curve) != curve_ && xf_.still()) { old_ = curve_; curve_ = choice(Curve); xf_.jump(0); xf_.set(1); }
    if (choice(Quality) != q_) { gate_.set(0); if (gate_.still()) { q_ = choice(Quality); for (auto& o : over_[q_]) o.reset(); } } else gate_.set(1); // the delay changes with the quality, so the sound dips while it switches
    int lat = over_[q_][0].latency(), f = over_[q_][0].factor();
    float hz = r(FocusHz).skip(n) / float(rate_), lc = Pole::gain(r(LowCut).skip(n) / float(rate_)), dcc = DcCut::coef(rate_), tl = Pole::gain(float(900 / rate_)); SvfK bk = SvfK::make(hz, .7f); // boost and its exact opposite
    alignas(32) float g[kBlock], bi[kBlock], og[kBlock], mx[kBlock], tn[kBlock], xf[kBlock], ag[kBlock], fg[kBlock], gt[kBlock]; for (int i = 0; i < n; ++i) { float d = r(Amount).next(); gt[i] = gate_.next(); g[i] = fastDbToGain(d); bi[i] = r(Bias).next() * .008f; og[i] = fastDbToGain(r(Output).next()); mx[i] = r(Mix).next() * .01f; tn[i] = fastExp2(r(Tone).next() * .01f); xf[i] = xf_.next(); fg[i] = fastDbToGain(r(Focus).next()); auto_ += ((on(Auto) ? 1.f : 0.f) - auto_) * .002f; if (fresh2_) { auto_ = on(Auto); fresh2_ = false; } ag[i] = 1 + auto_ * (fastExp2(-d * .13f) * (1 + .5f * std::min(1.f, d * .1f)) - 1); }
    for (int c = 0; c < ch; ++c) {
      alignas(32) float x[kBlock], d[kBlock]; float* io = b.ch[c]; for (int i = 0; i < n; ++i) io[i] = finite(io[i]); dry_[c].push(io, n); dry_[c].read(n + lat, d, n);
      for (int i = 0; i < n; ++i) { float v = pre_[c].high(io[i], lc); v += (fg[i] - 1) * f1_[c].band(v, bk); x[i] = v * g[i]; }
      float* y = over_[q_][c].up(x, n); int m = n * f; run(c, y, m, f, bi, xf); over_[q_][c].down(y, x, n);
      for (int i = 0; i < n; ++i) { float v = dc_[c].tick(x[i], dcc); v += (1 / fg[i] - 1) * f2_[c].band(v, bk); float l = t_[c].low(v, tl); v = l / tn[i] + (v - l) * tn[i]; io[i] = d[i] + (v * ag[i] * og[i] - d[i]) * mx[i]; io[i] *= gt[i]; }
    }
  }
private:
  int factor(int q) const { int want = q == 0 ? 2 : q == 1 ? 4 : 8, most = rate_ > 100000 ? 2 : rate_ > 50000 ? 4 : 8; return std::min(want, most); }
  static F8 at(int k, F8 a, F8 b) {
    switch (k) {
    case 1: { F8 u = soft(a * f8(.8f) + f8(.35f), b * f8(.8f) + f8(.35f)) - f8(.33035f); return u * f8(1.35f) - u * u * f8(.18f); } // leans to one side, so even harmonics come first
    case 2: { F8 u = soft(a * f8(.7f), b * f8(.7f)); return (u + u * u * u * f8(.18f)) * f8(1.3f); }
    case 3: { F8 u = hard(a * f8(.62f), b * f8(.62f)); return (u * f8(1.5f) - u * u * u * f8(.5f)) * f8(1.0752688f); } // cubic knee into a flat top
    case 4: return hard(a, b); case 5: return fuzz(a * f8(1.4f), b * f8(1.4f)); case 6: return fold(a, b); case 7: return rectify(a, b) * f8(1.4f);
    default: return soft(a, b); }
  }
  void run(int c, float* y, int m, int f, const float* bi, const float* xf) {
    alignas(32) float t[kBlock * 8 + 8]; t[7] = last_[c][0]; for (int i = 0; i < m; ++i) t[8 + i] = y[i] + bi[i / f]; last_[c][0] = t[7 + m]; bool two = xf[0] < 1 || xf_.v < 1; // t + 7 lags t + 8 by one
    for (int i = 0; i < m; i += 8) { F8 a = ld(t + 7 + i), b = _mm256_load_ps(t + 8 + i), v = at(curve_, a, b); if (two) { alignas(32) float w[8]; for (int k = 0; k < 8; ++k) w[k] = xf[std::min(kBlock - 1, (i + k) / f) < (m / f) ? (i + k) / f : m / f - 1]; F8 o = at(old_, a, b); v = o + (v - o) * _mm256_load_ps(w); } if (i + 8 <= m) st(y + i, v); else { alignas(32) float w[8]; _mm256_store_ps(w, v); for (int k = 0; i + k < m; ++k) y[i + k] = w[k]; } }
  }
  int ch_ = 2, curve_ = 0, old_ = 0, q_ = 2; bool fresh2_ = true; float auto_ = 1; Over over_[3][kMaxCh]; Line dry_[kMaxCh]; DcCut dc_[kMaxCh]; Pole pre_[kMaxCh], t_[kMaxCh]; Svf f1_[kMaxCh], f2_[kMaxCh]; float last_[kMaxCh][2]{}; Ramp xf_, gate_;
};
REGISTER_PROC(Drive)
static std::vector<Preset> drivePresets() {
  return {{"Gentle warmth", {"warm", "mix"}, {{"curve", 1}, {"drive", 6}, {"mix", 60}}, {}}, {"Tape push", {"warm", "bus"}, {{"curve", 2}, {"drive", 10}, {"focus", 4}, {"focushz", 5000}}, {}}, {"Bass grit", {"bass"}, {{"curve", 3}, {"drive", 20}, {"lowcut", 150}, {"mix", 45}}, {}}, {"Broken speaker", {"lo-fi", "post"}, {{"curve", 4}, {"drive", 34}, {"focus", 12}, {"focushz", 1400}, {"lowcut", 400}, {"tone", -40}}, {}},
    {"Fuzz lead", {"guitar", "synth"}, {{"curve", 5}, {"drive", 36}, {"bias", 25}, {"tone", -20}}, {}}, {"Metal fold", {"sound design"}, {{"curve", 6}, {"drive", 26}, {"tone", 10}}, {}}, {"Octave growl", {"sound design", "creature"}, {{"curve", 7}, {"drive", 18}, {"tone", -30}, {"mix", 70}}, {}}, {"Parallel smash", {"drums"}, {{"curve", 4}, {"drive", 30}, {"mix", 25}}, {}}};
}
REGISTER_PRESETS("drive", drivePresets)

class Crush final : public Fx {
public:
  enum { Bits, Rate, Jitter, Before, Smooth, DitherOn, Output, Mix };
  static const ProcInfo& describe() {
    static const ProcInfo i{"crush", "Bitcrusher", "Colour", Kind::Effect, {{"bits", "Bits", "", 1, 24, 8, Scale::Linear, {}, "Crush"}, {"rate", "Sample rate", "Hz", 100, 48000, 11025, Scale::Log, {}, "Crush"}, {"jitter", "Unsteady clock", "%", 0, 100, 0, Scale::Linear, {}, "Crush"}, {"before", "Filter before", "", 0, 1, 0, Scale::Toggle, {}, "Crush"}, {"smooth", "Filter after", "%", 0, 100, 0, Scale::Linear, {}, "Crush"}, {"dither", "Dither", "", 0, 1, 0, Scale::Toggle, {}, "Crush"}, {"output", "Output", "dB", -48, 24, 0, Scale::Db, {}, "Output"}, {"mix", "Mix", "%", 0, 100, 100, Scale::Linear, {}, "Output"}},
      false, "Fewer bits and a lower sample rate, for the sound of old samplers, toys and broken radios."}; return i;
  }
  Crush() : Fx(describe()) {}
  void prepare(double rate, int) override { base(rate); pre_.prepare(rate, 20); clear(); }
  int latency() const override { return 2; }
  void clear() override { phase_ = 1; k_ = 0; rng_.s = 0x9E3779B9u; jit_ = 1; for (int c = 0; c < kMaxCh; ++c) { hold_[c] = prev_[c] = 0; for (auto& d : z_[c]) d = 0; for (auto& d : dry_[c]) d = 0; for (auto& f : a_[c]) f = {}; for (auto& f : b_[c]) f = {}; drng_[c].s = 0x51u + uint32_t(c) * 977u; } }
  void process(Block& b) override {
    bool first = pull(); int ch = std::min(b.channels, kMaxCh); pre_.set(on(Before)); if (first) pre_.jump(on(Before)); bool di = on(DitherOn);
    for (int i = 0; i < b.frames; ++i) {
      float fs = std::min(1.f, r(Rate).next() / float(rate_)), ji = r(Jitter).next() * .009f, sm = r(Smooth).next() * .01f, q = fastExp2(r(Bits).next() - 1), g = fastDbToGain(r(Output).next()), m = r(Mix).next() * .01f, pr = pre_.next();
      if (!(k_ % 16)) { ka_ = SvfK::make(std::min(.46f, fs * .45f), .54f); kb_ = SvfK::make(std::min(.46f, fs * .45f), 1.31f); } k_ = (k_ + 1) % 16;
      bool full = fs >= .9999f; float inc = full ? 1 : fs * jit_; phase_ += inc; bool tick = phase_ >= 1; float back = 0; if (tick) { phase_ -= 1; if (phase_ >= 1) phase_ = 0; back = std::min(1.f, phase_ / std::max(inc, 1e-6f)); jit_ = std::max(.1f, 1 + ji * rng_.bipolar()); }
      for (int c = 0; c < ch; ++c) {
        float x = finite(b.ch[c][i]), d = dry_[c][0]; dry_[c][0] = dry_[c][1]; dry_[c][1] = x; float f = a_[c][1].low(a_[c][0].low(x, ka_), kb_), in = lerp(x, f, pr); float s = lerp(in, prev_[c], back); prev_[c] = in; // the value at the moment of the tick
        z_[c][0] = z_[c][1]; z_[c][1] = z_[c][2]; z_[c][2] = hold_[c];
        if (tick) { float v = s * q; if (di) v += .5f * (drng_[c].bipolar() + drng_[c].bipolar()); v = std::nearbyint(v) / q; float jump = v - hold_[c]; hold_[c] = v; if (full) z_[c][2] = v; else { float t = back, u = 1 - t; z_[c][2] += jump * (1 - .5f * u * u); z_[c][1] += jump * .5f * t * t; } } // the step lands between two samples: a two-sample rounded edge keeps it from adding tones of its own
        float y = z_[c][full ? 0 : 1]; if (full) y = z_[c][0]; float l = b_[c][1].low(b_[c][0].low(y, ka_), kb_); y = lerp(y, l, sm); b.ch[c][i] = d + (y * g - d) * m;
      }
    }
  }
private:
  float phase_ = 1, jit_ = 1; int k_ = 0; Rng rng_, drng_[kMaxCh]; float hold_[kMaxCh]{}, prev_[kMaxCh]{}, z_[kMaxCh][3]{}, dry_[kMaxCh][2]{}; Svf a_[kMaxCh][2], b_[kMaxCh][2]; SvfK ka_, kb_; Ramp pre_;
};
REGISTER_PROC(Crush)
static std::vector<Preset> crushPresets() {
  return {{"Twelve-bit sampler", {"drums", "vintage"}, {{"bits", 12}, {"rate", 26000}, {"smooth", 60}}, {}}, {"Eight-bit game", {"game", "lo-fi"}, {{"bits", 5}, {"rate", 11025}}, {}}, {"Talking toy", {"voice", "lo-fi"}, {{"bits", 6}, {"rate", 6500}, {"before", 1}, {"smooth", 30}}, {}}, {"Bad radio link", {"voice", "post"}, {{"bits", 7}, {"rate", 8000}, {"jitter", 45}, {"before", 1}, {"smooth", 80}}, {}}, {"Digital ruin", {"sound design", "harsh"}, {{"bits", 2.5f}, {"rate", 1800}, {"jitter", 20}, {"output", -8}}, {}}, {"Dust on top", {"subtle"}, {{"bits", 9}, {"rate", 16000}, {"mix", 30}}, {}}};
}
REGISTER_PRESETS("crush", crushPresets)
} // namespace daw
