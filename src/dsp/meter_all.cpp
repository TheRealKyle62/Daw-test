// Loudness, spectrum, phase, tuner and the reference player.
#include "dsp/meter_views.h"
#include "dsp/common/smooth.h"
#include "offline/loudness.h"
#include <cmath>
#include <mutex>
namespace daw {
using namespace dsp;
void PhaseScreen::phasePrepare(double rate) { scope.prepare(2, 16384); k_ = std::exp(-1 / (.3 * rate)); lo_ = svfLow(float(200 / rate), .7071f); hi_ = svfHigh(float(200 / rate), .7071f); mid_ = svfLow(float(3000 / rate), .7071f); top_ = svfHigh(float(3000 / rate), .7071f); phaseReset(); }
void PhaseScreen::phaseReset() { for (int k = 0; k < 4; ++k) lr_[k] = ll_[k] = rr_[k] = 0; for (auto& a : s_) for (auto& s : a) s.reset(); at_ = 0; }
void PhaseScreen::phasePush(const Block& b) {
  scope.push(b.ch, b.channels, b.frames); if (!scope.wanted()) return; const float *L = b.ch[0], *R = b.ch[std::min(1, b.channels - 1)];
  for (int i = 0; i < b.frames; ++i) { float x[4][2]; for (int c = 0; c < 2; ++c) { const float v = c ? R[i] : L[i]; x[0][c] = v; x[1][c] = s_[c][0].tick(lo_, v); x[2][c] = s_[c][1].tick(mid_, s_[c][2].tick(hi_, v)); x[3][c] = s_[c][3].tick(top_, v); } for (int k = 0; k < 4; ++k) { const double l = x[k][0], r = x[k][1]; lr_[k] = l * r + (lr_[k] - l * r) * k_; ll_[k] = l * l + (ll_[k] - l * l) * k_; rr_[k] = r * r + (rr_[k] - r * r) * k_; } }
  for (int k = 0; k < 4; ++k) { const double e = std::sqrt(ll_[k] * rr_[k]); corr[k].store(e > 1e-10 ? float(std::clamp(lr_[k] / e, -1., 1.)) : 0.f, std::memory_order_relaxed); } const double e = ll_[0] + rr_[0]; balance.store(e > 1e-10 ? float((rr_[0] - ll_[0]) / e) : 0.f, std::memory_order_relaxed);
}
PitchFinder::PitchFinder(int n) : n_(n), f_(2 * n) { w_.resize(size_t(2 * n)); re_.resize(size_t(n + 9)); im_.resize(size_t(n + 9)); ac_.resize(size_t(2 * n)); nsdf_.resize(size_t(n)); }
TunerView PitchFinder::find(const float* x, double rate, float lowHz, float highHz) { // normalised square difference (McLeod): peaks at whole periods, near 1 for a clean tone
  TunerView v; double e = 0, dc = 0; for (int i = 0; i < n_; ++i) dc += x[i]; dc /= n_; for (int i = 0; i < n_; ++i) { w_[size_t(i)] = float(x[i] - dc); e += double(w_[size_t(i)]) * w_[size_t(i)]; } std::fill(w_.data() + n_, w_.data() + 2 * n_, 0.f); v.level = float(10 * std::log10(2 * e / n_ + 1e-12)); if (v.level < -70) return v;
  f_.forward(w_.data(), re_.data(), im_.data()); for (int k = 0; k <= n_; ++k) { re_[size_t(k)] = re_[size_t(k)] * re_[size_t(k)] + im_[size_t(k)] * im_[size_t(k)]; im_[size_t(k)] = 0; } f_.inverse(re_.data(), im_.data(), ac_.data()); const int lo = std::max(2, int(rate / highHz)), hi = std::min(n_ / 2, int(rate / lowHz) + 2); const int reach = n_ * 5 / 8; double m = 2 * e; for (int t = 0; t <= reach + 1; ++t) { nsdf_[size_t(t)] = float(m > 1e-12 ? 2 * ac_[size_t(t)] / m : 0); m -= double(w_[size_t(t)]) * w_[size_t(t)] + double(w_[size_t(n_ - 1 - t)]) * w_[size_t(n_ - 1 - t)]; }
  float top = 0; std::vector<int> peaks; int t = 1; while (t < hi && nsdf_[size_t(t)] > 0) ++t; int best = 0; for (; t <= hi; ++t) { if (nsdf_[size_t(t)] > 0) { if (!best || nsdf_[size_t(t)] > nsdf_[size_t(best)]) best = t; } else if (best) { peaks.push_back(best); best = 0; } } if (best && best < hi) peaks.push_back(best); if (peaks.empty()) return v; auto height = [&](int q) { const double a = nsdf_[size_t(q - 1)], b = nsdf_[size_t(q)], c = nsdf_[size_t(q + 1)], d = 2 * b - a - c; return float(b + (d > 1e-9 ? std::min((a - c) * (a - c) / (8 * d), .1 * std::fabs(b)) : 0)); }; for (int p : peaks) if (p >= lo) top = std::max(top, height(p)); if (top < .5f) return v;
  for (int p : peaks) if (p >= lo && height(p) >= .93f * top) { // the first tall peak is the period; then refine on a far multiple of it for precision
    auto refine = [&](int q) { const double a = nsdf_[size_t(q - 1)], b = nsdf_[size_t(q)], c = nsdf_[size_t(q + 1)], d = a - 2 * b + c; return q + (d < 0 ? std::clamp(.5 * (a - c) / d, -1., 1.) : 0.); }; double per = refine(p); for (int k = 2; per * k * 1.02 < reach - 2; k *= 2) { int c = int(per * k + .5), z = c; for (int q = std::max(2, c - 2); q <= std::min(reach, c + 2); ++q) if (nsdf_[size_t(q)] > nsdf_[size_t(z)]) z = q; if (nsdf_[size_t(z)] < .7f * nsdf_[size_t(p)]) break; per = refine(z) / k; } v.hz = float(rate / per); v.clarity = nsdf_[size_t(p)]; return v; }
  return v;
}
NoteName noteOf(float hz, float a4) { NoteName n; if (hz <= 0) return n; const double m = 69 + 12 * std::log2(double(hz) / a4); n.midi = int(std::lround(m)); n.cents = float((m - n.midi) * 100); static const char* names[] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"}; n.name = names[((n.midi % 12) + 12) % 12]; n.octave = int(std::floor(n.midi / 12.)) - 1; return n; }
ReferenceLoader& referenceLoader() { static ReferenceLoader f; return f; }
namespace {
class Loudness final : public Processor, public LoudnessScreen {
public:
  enum { Target, Ceiling, OnlyPlaying };
  static const ProcInfo& describe() { static const ProcInfo i{"loudness", "Loudness Meter", "Meter", Kind::Analyser, {{"target", "Target", "LUFS", -36, -6, -23, Scale::Linear, {}, ""}, {"ceiling", "Highest true peak", "dB", -12, 0, -1, Scale::Db, {}, ""}, {"playing", "Only while playing", "", 0, 1, 1, Scale::Toggle, {}, ""}}, false, "Loudness to ITU-R BS.1770-4 and EBU R 128: momentary, short-term, integrated, range and true peak."}; return i; }
  Loudness() : Processor(describe()) {}
  void prepare(double rate, int ch) override { rate_ = rate; m_.onStep = [this](double a, double b, double p) { history.push({float(a), float(b), float(p)}); LoudnessView& v = now.back(); v.momentary = a; v.shortTerm = b; v.integrated = m_.integrated(); v.range = m_.range(); v.truePeak = m_.truePeak(); v.momentaryMax = m_.momentaryMax(); v.shortMax = m_.shortMax(); v.seconds = double(m_.frames()) / rate_; now.publish(); }; m_.prepare(rate, ch); }
  void process(Block& b) override { if (clear.exchange(false, std::memory_order_relaxed)) { m_.reset(); now.back() = {}; now.publish(); } if (on(OnlyPlaying) && b.tr && !b.tr->playing) return; m_.add(b.ch, b.frames); }
private:
  double rate_ = 48000; LoudnessMeter m_;
};
REGISTER_PROC(Loudness)
class Spectrum final : public Processor, public SpectrumScreen {
public:
  static const ProcInfo& describe() { static const ProcInfo i{"spectrum", "Spectrum", "Meter", Kind::Analyser, {{"view", "Show", "", 0, 2, 0, Scale::Choice, {"Spectrum", "Spectrogram", "Both"}, ""}, {"source", "Of", "", 0, 3, 0, Scale::Choice, {"Loudest channel", "Middle", "Sides", "Left and right"}, ""}, {"size", "Detail", "", 0, 5, 3, Scale::Choice, {"1024", "2048", "4096", "8192", "16384", "32768"}, ""}, {"window", "Window", "", 0, 2, 1, Scale::Choice, {"Sharp (Hann)", "Clean (Blackman-Harris)", "Exact level (flat top)"}, ""}, {"speed", "Falls back", "dB/s", 5, 200, 40, Scale::Log, {}, ""}, {"slope", "Tilt", "dB/oct", 0, 6, 4.5f, Scale::Linear, {}, ""}, {"range", "Range", "dB", 40, 140, 90, Scale::Linear, {}, ""}, {"hold", "Hold the peaks", "", 0, 1, 1, Scale::Toggle, {}, ""}}, false, "Shows how much there is at every frequency. Click the picture to read a value."}; return i; }
  Spectrum() : Processor(describe()) {}
  void prepare(double, int) override { tap.prepare(2, 131072); } void process(Block& b) override { tap.push(b.ch, b.channels, b.frames); }
};
REGISTER_PROC(Spectrum)
class Phase final : public Processor, public PhaseScreen {
public:
  static const ProcInfo& describe() { static const ProcInfo i{"phase", "Phase and Correlation", "Meter", Kind::Analyser, {{"zoom", "Zoom", "dB", 0, 36, 6, Scale::Db, {}, ""}, {"lines", "Joined up", "", 0, 1, 0, Scale::Toggle, {}, ""}}, false, "The stereo picture as a shape, and how well it folds to mono. Below zero, parts will vanish in mono."}; return i; }
  Phase() : Processor(describe()) {}
  void prepare(double rate, int) override { phasePrepare(rate); } void reset() override { phaseReset(); } void process(Block& b) override { phasePush(b); }
};
REGISTER_PROC(Phase)
class Tuner final : public Processor, public TunerScreen {
public:
  enum { A4, Tuning, Mute };
  static const ProcInfo& describe() { static const ProcInfo i{"tuner", "Tuner", "Meter", Kind::Analyser, {{"a4", "A is", "Hz", 415, 466, 440, Scale::Linear, {}, ""}, {"tuning", "Strings", "", 0, 6, 0, Scale::Choice, {"Any note", "Guitar", "Guitar, drop D", "Guitar, half step down", "Bass", "Ukulele", "Violin"}, ""}, {"mute", "Mute while tuning", "", 0, 1, 0, Scale::Toggle, {}, ""}}, false, "Shows the note being played or sung and how far off it is."}; return i; }
  Tuner() : Processor(describe()) {}
  void prepare(double rate, int) override { tap.prepare(1, 32768); g_.setTime(.01, rate); } void reset() override { fresh_ = true; }
  void process(Block& b) override { tap.push(b.ch, b.channels, b.frames); g_.target(on(Mute) ? 0.f : 1.f); if (fresh_) g_.snap(g_.goal()); fresh_ = false; applyGain(g_, b.ch, b.channels, b.frames); }
private:
  Smooth g_; bool fresh_ = true;
};
REGISTER_PROC(Tuner)

// Plays a finished track in place of the mix at the same loudness. Never heard in an export.
class Reference final : public Processor, public ReferenceScreen {
public:
  enum { Listen, Match, Offset, Follow };
  static const ProcInfo& describe() { static const ProcInfo i{"reference", "Reference Player", "Meter", Kind::Analyser, {{"listen", "Hear the reference", "", 0, 1, 0, Scale::Toggle, {}, ""}, {"match", "Match loudness", "", 0, 1, 1, Scale::Toggle, {}, ""}, {"offset", "Reference louder by", "dB", -12, 12, 0, Scale::Db, {}, ""}, {"follow", "Follow the session position", "", 0, 1, 0, Scale::Toggle, {}, ""}}, false, "Switches between your mix and a finished track at the same loudness. Put it last on the master. Exports never contain the reference."}; return i; }
  Reference() : Processor(describe()) {}
  ~Reference() override { delete cur_; delete next_.load(); while (Item* i = old_.exchange(nullptr)) delete i; }
  void prepare(double rate, int ch) override { rate_ = rate; mix_.prepare(rate, std::min(ch, 2)); w_.setTime(.03, rate); g_.setTime(.05, rate); if (last_ && last_->rate != rate) install(last_); reset(); }
  void reset() override { fresh_ = true; }
  Json saveState() const override { return state_; }
  void loadState(const Json& j) override { state_ = j; PcmPtr p = referenceLoader() && !j.isNull() ? referenceLoader()(j) : nullptr; install(p); }
  void process(Block& b) override {
    if (Item* n = next_.load(std::memory_order_acquire)) if (!old_.load(std::memory_order_acquire) && (n = next_.exchange(nullptr, std::memory_order_acq_rel))) { old_.store(cur_, std::memory_order_release); cur_ = n; pos_ = 0; refLufs.store(cur_->lufs); length.store(cur_->pcm ? double(cur_->pcm->frames) / cur_->pcm->rate : 0); }
    if (b.tr && b.tr->offline) return; const bool have = cur_ && cur_->pcm && cur_->pcm->frames > 4; const int n = b.frames; { const float* m[2] = {b.ch[0], b.ch[std::min(1, b.channels - 1)]}; if (!b.tr || b.tr->playing) mix_.add(m, n); at_ += n; if (at_ >= int(rate_ / 5)) { at_ = 0; mixLufs.store(float(mix_.shortTerm())); } }
    float db = get(Offset); const float ml = mixLufs.load(std::memory_order_relaxed); if (have && on(Match) && ml > -70 && cur_->lufs > -70) db += std::clamp(ml - cur_->lufs, -40.f, 24.f); gainDb.store(db, std::memory_order_relaxed); g_.target(fastDbToGain(db)); w_.target(on(Listen) && have ? 1.f : 0.f); if (fresh_) { w_.snap(w_.goal()); g_.snap(g_.goal()); fresh_ = false; }
    if (!have) return; const Pcm& p = *cur_->pcm; const double step = p.rate / rate_; if (const double j = jump.exchange(-1); j >= 0) pos_ = std::min(j * p.rate, double(p.frames - 1)); if (on(Follow) && b.tr && b.tr->playing) pos_ = std::fmod(double(b.tr->pos) * step, double(p.frames)); place.store(pos_ / p.rate, std::memory_order_relaxed);
    if (!w_.moving() && w_.value() == 0) { if (!on(Follow)) return; pos_ += step * n; if (pos_ >= double(p.frames)) pos_ -= double(p.frames); return; }
    for (int i = 0; i < n; ++i) { const float w = w_.next(), g = g_.next(); const int64_t k = int64_t(pos_); const float f = float(pos_ - double(k)); for (int c = 0; c < b.channels; ++c) { float v = 0; if (c < 2) { const int s = std::min(c, p.channels - 1); auto at = [&](int64_t q) { return p.data[std::clamp<int64_t>(q, 0, p.frames - 1) * p.channels + s]; }; const float y0 = at(k - 1), y1 = at(k), y2 = at(k + 1), y3 = at(k + 2); v = f == 0 ? y1 : ((.5f * (y3 - y0) + 1.5f * (y1 - y2)) * f + (y0 - 2.5f * y1 + 2 * y2 - .5f * y3)) * f * f + .5f * (y2 - y0) * f + y1; } b.ch[c][i] += w * (v * g - b.ch[c][i]); } pos_ += step; if (pos_ >= double(p.frames)) pos_ -= double(p.frames); }
  }
private:
  struct Item { PcmPtr pcm; float lufs = -200; };
  static float loudnessOf(const PcmPtr& p) { // measuring a long file takes a moment, so the answer is kept for copies of this effect
    static std::mutex m; static std::vector<std::pair<std::weak_ptr<const Pcm>, float>> seen; { std::lock_guard l(m); std::erase_if(seen, [](auto& s) { return s.first.expired(); }); for (auto& s : seen) if (s.first.lock() == p) return s.second; } const float v = float(measureLoudness(p->data, std::min(p->channels, 16), p->frames, p->rate).integrated); std::lock_guard l(m); seen.push_back({p, v}); return v;
  }
  void install(PcmPtr p) { last_ = p; delete old_.exchange(nullptr); auto* i = new Item; i->pcm = p; if (p) i->lufs = loudnessOf(p); delete next_.exchange(i); }
  double rate_ = 48000, pos_ = 0; bool fresh_ = true; int at_ = 0; LoudnessMeter mix_; Smooth w_, g_; Json state_; PcmPtr last_; Item* cur_ = nullptr; std::atomic<Item*> next_{nullptr}, old_{nullptr};
};
REGISTER_PROC(Reference)
}
} // namespace daw
