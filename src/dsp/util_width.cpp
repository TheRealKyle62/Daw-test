// Stereo width with mono bass, and the signal generator.
#include "dsp/common/swap.h"
#include "dsp/dyn_core.h"
#include "dsp/meter_views.h"
namespace daw {
using namespace dsp;
namespace {
class Width final : public PhaseScreen, public Processor {
public:
  enum { Wide, Mid, Side, Rotate, BassOn, Bass, In, OutMode, Out };
  static const ProcInfo& describe() {
    static const ProcInfo i{"width", "Stereo Width", "Utility", Kind::Effect,
      {{"width", "Width", "%", 0, 200, 100, Scale::Linear, {}, "Image"}, {"mid", "Middle", "dB", -96, 12, 0, Scale::Db, {}, "Image"}, {"side", "Sides", "dB", -96, 12, 0, Scale::Db, {}, "Image"}, {"rotate", "Turn", "deg", -45, 45, 0, Scale::Linear, {}, "Image"}, {"bassOn", "Mono bass", "", 0, 1, 0, Scale::Toggle, {}, "Bass"}, {"bass", "Mono below", "Hz", 20, 500, 120, Scale::Log, {}, "Bass"},
       {"in", "Input is", "", 0, 1, 0, Scale::Choice, {"Left and right", "Mid and side"}, "Format"}, {"outMode", "Output as", "", 0, 1, 0, Scale::Choice, {"Left and right", "Mid and side"}, "Format"}, {"out", "Output", "dB", -24, 24, 0, Scale::Db, {}, "Format"}}, false, "Widens or narrows the stereo picture. Mono bass takes the low end out of the sides only, so the middle is never touched."}; return i;
  }
  Width() : Processor(describe()) {}
  void prepare(double rate, int) override { rate_ = rate; for (auto* k : {&w_, &m_, &s_, &r_, &b_, &i_, &o_, &g_}) k->prepare(rate); f_.setTime(.02, rate / 16); phasePrepare(rate); reset(); }
  void reset() override { for (auto& h : h_) h.reset(); grid_.reset(); fresh_ = true; phaseReset(); }
  void process(Block& b) override {
    const int n = b.frames; const float* g = g_.run(fastDbToGain(get(Out)), n, fresh_); if (b.channels < 2) { for (int i = 0; i < n; ++i) b.ch[0][i] *= g[i]; fresh_ = false; return; }
    auto lin = [&](int k) { return get(k) <= -96 ? 0.f : fastDbToGain(get(k)); }; const float *w = w_.run(get(Wide) * .01f, n, fresh_), *m = m_.run(lin(Mid), n, fresh_), *s = s_.run(lin(Side), n, fresh_), *r = r_.run(get(Rotate) / 360, n, fresh_), *bs = b_.run(on(BassOn) ? 1.f : 0.f, n, fresh_), *in = i_.run(get(In), n, fresh_), *om = o_.run(get(OutMode), n, fresh_); f_.target(fastLog2(get(Bass))); if (fresh_) { f_.snap(f_.goal()); hp_ = svfHigh(get(Bass) / float(rate_), .7071f); } fresh_ = false; float *L = b.ch[0], *R = b.ch[1];
    grid_.run(n, [&](int from, int k, bool first) {
      if (first && f_.moving()) { f_.next(); hp_ = svfHigh(fastExp2(f_.value()) / float(rate_), .7071f); }
      for (int i = from; i < from + k; ++i) { float l = L[i], q = R[i]; const float a = l + q, d = l - q; if (in[i] != 0) { l += in[i] * (a - l); q += in[i] * (d - q); }
        if (r[i] != 0) { const float co = fastCos(r[i]), si = fastSin(r[i]), t = l * co - q * si; q = l * si + q * co; l = t; } float mi = .5f * (l + q), sd = .5f * (l - q); const float cut = h_[1].tick(hp_, h_[0].tick(hp_, sd)); sd += bs[i] * (cut - sd);
        // written as changes to the input, so with nothing set the sound passes bit for bit
        const float dm = mi * (m[i] - 1), ds = sd * (w[i] * s[i]) - .5f * (l - q); l += dm + ds; q += dm - ds; if (om[i] != 0) { const float M = .5f * (l + q), S = .5f * (l - q); l += om[i] * (M - l); q += om[i] * (S - q); } L[i] = l * g[i]; R[i] = q * g[i]; }
    });
    for (int c = 2; c < b.channels; ++c) for (int i = 0; i < n; ++i) b.ch[c][i] *= g[i]; phasePush(b);
  }
private:
  double rate_ = 48000; bool fresh_ = true; Knob w_, m_, s_, r_, b_, i_, o_, g_; Smooth f_; SvfCoef hp_; Svf h_[2]; Grid<16> grid_;
};
REGISTER_PROC(Width)

class SigGen final : public Processor {
public:
  enum { On_, Kind_, Freq, Level, From, To, Time, Mode, Where, Gap };
  static const ProcInfo& describe() {
    static const ProcInfo i{"siggen", "Signal Generator", "Utility", Kind::Effect,
      {{"on", "On", "", 0, 1, 1, Scale::Toggle, {}, "Signal"}, {"kind", "Signal", "", 0, 10, 0, Scale::Choice, {"Sine", "Sweep (even per octave)", "Sweep (even in Hz)", "White noise", "Pink noise", "Brown noise", "Pips", "Square", "Triangle", "Saw", "Click"}, "Signal"}, {"freq", "Frequency", "Hz", 1, 24000, 1000, Scale::Log, {}, "Signal"}, {"level", "Level", "dB", -96, 0, -20, Scale::Db, {}, "Signal"},
       {"from", "Sweep from", "Hz", 5, 24000, 20, Scale::Log, {}, "Sweep"}, {"to", "Sweep to", "Hz", 5, 24000, 20000, Scale::Log, {}, "Sweep"}, {"time", "Sweep length", "s", .1f, 60, 10, Scale::Log, {}, "Sweep"}, {"mode", "Heard", "", 0, 1, 0, Scale::Choice, {"Instead of the track", "On top of the track"}, "Output"}, {"where", "Channels", "", 0, 3, 0, Scale::Choice, {"All", "First only", "Second only", "One after another"}, "Output"}, {"gap", "Pip every", "s", .1f, 10, 1, Scale::Log, {}, "Signal"}},
      false, "Test tones, sweeps, noise and sync pips. Level is the peak of a sine; noise is set to the same loudness on a meter (equal RMS)."}; return i;
  }
  SigGen() : Processor(describe()) {}
  void prepare(double rate, int) override { rate_ = rate; for (auto* k : {&g_, &w_, &d_}) k->prepare(rate, 10); f_.setTime(.01, rate); sw_.setTime(.004, rate); reset(); }
  void reset() override { sw_.reset(); ph_ = 0; t_ = 0; rng_ = {}; std::fill(std::begin(pk_), std::end(pk_), 0.f); br_ = 0; fresh_ = true; turn_ = 0; tri_ = 0; for (auto& c : chan_) c = 0; }
  // What a jump from -1 to 1 at phase 0 lacks or has too much of once everything above half the rate is taken out: a windowed-sinc step, 16 samples each side.
  struct Step { static constexpr int Z = 16, R = 64; float v[2 * Z * R + 2]; Step() { double s = 0; std::vector<double> c(2 * Z * R + 1); const double beta = kaiserBeta(90); for (int i = 0; i <= 2 * Z * R; ++i) { const double x = double(i) / R - Z; s += .94 * sinc(.94 * x) * kaiserAt(x / Z, beta) / R; c[size_t(i)] = s; } for (int i = 0; i <= 2 * Z * R; ++i) v[i] = float(2 * c[size_t(i)] / s - (i >= Z * R ? 2 : 0)); v[2 * Z * R + 1] = 0; } };
  static float jump(float p, float d) { static const Step st; float s = 0; const float reach = Step::Z * d; for (float k = std::ceil(p - reach); k < p + reach; k += 1) { const float t = (p - k) / d + Step::Z; if (t < 0 || t >= 2 * Step::Z) continue; const float q = t * Step::R; const int i = int(q); const float f = q - float(i), a = st.v[i], b = i + 1 == Step::Z * Step::R ? st.v[i + 1] + 2 : st.v[i + 1]; s += a + f * (b - a); } return s; } // p 0..1, d phase per sample
  void process(Block& b) override { sw_.run(b, choice(Kind_), [&](Block& p, int kind, const float* level) { piece(p, kind, level); }); }
private:
  void piece(Block& b, int kind, const float* lv) {
    const int n = b.frames; if (kind != kind_) { kind_ = kind; t_ = 0; ph_ = 0; } const float *g = g_.run(on(On_) && get(Level) > -96 ? fastDbToGain(get(Level)) : 0.f, n, fresh_), *dry = d_.run(choice(Mode) == 1 || !on(On_) ? 1.f : 0.f, n, fresh_); f_.target(get(Freq)); if (fresh_) f_.snap(get(Freq));
    const double len = std::max(.1f, get(Time)) * rate_, from = std::min<double>(get(From), rate_ * .49), to = std::min<double>(get(To), rate_ * .49), gap = std::max(1., double(get(Gap)) * rate_), per = std::log(to / from) / len; if (fresh_) sweep_ = from; const int where = choice(Where); float s[kBlock]; const float wc = 1 - timeCoef(.003, rate_);
    for (int i = 0; i < n; ++i) {
      const double f = std::min<double>(f_.next(), rate_ * .49); double fnow = f; float v = 0; const float p = float(ph_), d = float(f / rate_);
      switch (kind_) {
      case 0: v = fastSin(p); break;
      case 1: case 2: { if (t_ >= len) { t_ = 0; } if (t_ == 0) sweep_ = from; fnow = std::min(kind_ == 1 ? sweep_ : from + (to - from) * t_ / len, rate_ * .49); if (kind_ == 1) sweep_ *= t_ == 0 || per != per_ ? (per_ = per, step_ = std::exp(per)) : step_; const double e = std::min(t_, len - t_) / (rate_ * .005); v = fastSin(p) * float(e < 1 ? e : 1); break; }
      case 3: v = rng_.bipolar() * 1.2247449f; break; // RMS of a full sine
      case 4: { const float w = rng_.bipolar(); pk_[0] = .99886f * pk_[0] + w * .0555179f; pk_[1] = .99332f * pk_[1] + w * .0750759f; pk_[2] = .969f * pk_[2] + w * .153852f; pk_[3] = .8665f * pk_[3] + w * .3104856f; pk_[4] = .55f * pk_[4] + w * .5329522f; pk_[5] = -.7616f * pk_[5] - w * .016898f; v = (pk_[0] + pk_[1] + pk_[2] + pk_[3] + pk_[4] + pk_[5] + pk_[6] + w * .5362f) * .2155f * 1.8857f; pk_[6] = w * .115926f; break; }
      case 5: br_ = br_ * .9985f + rng_.bipolar() * .0547f * 1.2247f; v = br_ * 1.f; break;
      case 6: { const double on = rate_ * .04, e = std::min(t_, on - t_) / (rate_ * .001); v = t_ < on ? fastSin(p) * float(std::clamp(e, 0., 1.)) : 0; if (t_ >= on && t_ < on + 1) ph_ = 0; if (++t_ >= gap) { t_ = 0; ph_ = 0; } --t_; break; }
      case 7: { float h = p + .5f; h -= h >= 1 ? 1 : 0; v = (p < .5f ? 1.f : -1.f) + jump(p, d) - jump(h, d); break; }
      case 8: { float h = p + .5f; h -= h >= 1 ? 1 : 0; const float q = (p < .5f ? 1.f : -1.f) + jump(p, d) - jump(h, d); tri_ = tri_ * (1 - 1e-4f) + 4 * d * q; v = tri_; break; }
      case 9: v = 2 * p - 1 - jump(p, d); break;
      default: v = t_ < 1 ? 1.f : 0.f; if (t_ + 1 >= gap) t_ = -1; break;
      }
      ph_ += fnow / rate_; if (ph_ >= 1) ph_ -= 1; ++t_; s[i] = v * g[i] * lv[i];
      if (where == 3 && ++turn_ >= int64_t(rate_ * 2) * b.channels) turn_ = 0; const int who = where == 3 ? int(turn_ / int64_t(rate_ * 2)) : 0;
      for (int c = 0; c < b.channels; ++c) { const float t = where == 0 || (where == 1 && c == 0) || (where == 2 && c == std::min(1, b.channels - 1)) || (where == 3 && c == who) ? 1.f : 0.f; if (fresh_ && i == 0) chan_[c] = t; chan_[c] += wc * (t - chan_[c]); b.ch[c][i] = b.ch[c][i] * dry[i] + s[i] * chan_[c]; }
    }
    fresh_ = false;
  }
  double rate_ = 48000, ph_ = 0, t_ = 0, sweep_ = 20, step_ = 1, per_ = 0; int kind_ = 0; int64_t turn_ = 0; bool fresh_ = true; Knob g_, w_, d_; Smooth f_; Swap sw_; Rng rng_; float pk_[7]{}, br_ = 0, tri_ = 0, chan_[kMaxCh]{};
};
REGISTER_PROC(SigGen)
}
} // namespace daw
