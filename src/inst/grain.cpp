// Granular synth: each note is a cloud of short pieces of one recording.
#include "inst/samples.h"
#include "inst/synth.h"
namespace daw::inst {
namespace {
const std::vector<std::string>& names() { static const std::vector<std::string> v{"", "", "", "", "", "", "", "Place", "Grain length", "Grains a second", "Scatter"}; return v; }
struct Clip { SoundPtr s; Clip* retired = nullptr; };
}
class GrainSynth final : public Synth {
public:
  enum { Place = kCommon, Scan, Scatter, Length, Density, PitchVar, Reverse, Around, Shape, Root };
  static const ProcInfo& describe() {
    static const ProcInfo i = [] { ProcInfo p{"synth.grain", "Granular synth", "Instruments", Kind::Instrument, commonParams(names()), false, "Plays a recording as clouds of tiny pieces. Freeze a moment, crawl through it, or scatter it, at any pitch."}; for (auto& x : p.params) { if (x.id == "filter") x.def = 6; if (x.id == "ampa") x.def = 60; if (x.id == "ampr") x.def = 600; if (x.id == "amps") x.def = 100; }
      for (auto& x : std::vector<ParamInfo>{{"place", "Place", "%", 0, 100, 25, Scale::Linear, {}, "Cloud"}, {"scan", "Travel", "%", -200, 200, 20, Scale::Linear, {}, "Cloud"}, {"scatter", "Scatter", "%", 0, 100, 10, Scale::Linear, {}, "Cloud"}, {"length", "Grain length", "ms", 5, 1000, 120, Scale::Log, {}, "Cloud"}, {"density", "Grains a second", "", 1, 200, 30, Scale::Log, {}, "Cloud"}, {"pitchvar", "Pitch scatter", "st", 0, 24, 0, Scale::Linear, {}, "Cloud"}, {"reverse", "Backwards", "%", 0, 100, 0, Scale::Linear, {}, "Cloud"}, {"around", "Sides", "%", 0, 100, 60, Scale::Linear, {}, "Cloud"}, {"shape", "Edge", "%", 0, 100, 100, Scale::Linear, {}, "Cloud"}, {"root", "Key of the recording", "", 0, 127, 60, Scale::Int, {}, "Cloud"}}) p.params.push_back(x); return p; }(); return i;
  }
  GrainSynth() : Synth(describe(), false, &names()), box_(std::make_shared<Box>()) { loadState({}); }
  ~GrainSynth() override { delete cur_; delete next_; }
  void prepare(double r, int c) override { sinc16(1); Synth::prepare(r, c); }
  void reset() override { for (auto& v : v_) v = V{}; Synth::reset(); }
  Json saveState() const override { return state_; }
  void loadState(const Json& j) override { state_ = j; auto box = box_; box->waiting.fetch_add(1); std::string r = j["ref"].s("gen:synth.sub/Choir-like/60/6"); background([box, r] { auto c = std::make_unique<Clip>(); std::string e; c->s = loadSound(r, 0, 0, 0, &e); { std::lock_guard l(box->m); box->problem = c->s ? "" : e; } box->next.publish(std::move(c)); box->waiting.fetch_sub(1); }); }
  std::string problem() const { std::lock_guard l(box_->m); return box_->problem; }
  int grains(float* place, int most) const { int n = shownN_.load(std::memory_order_relaxed); n = std::min(n, most); for (int k = 0; k < n; ++k) place[k] = shown_[k].load(std::memory_order_relaxed); return n; } // where they are now, 0..1, for the screen
protected:
  static constexpr int kGrains = 24; struct Grain { bool on = false; double pos = 0; float step = 1, ph = 0, dph = 0, l = 1, r = 1, edge = .5f; };
  struct V { Grain g[kGrains]; double head = -1, wait = 0; float step = 1, place = 0, len = .1f, dens = 20, scat = 0; }; struct Box { Handoff<Clip> next; std::atomic<int> waiting{0}; std::mutex m; std::string problem; };
  void block(const Transport& t) override { if (t.offline) while (box_->waiting.load(std::memory_order_acquire) > 0) _mm_pause(); if (auto* n = box_->next.take()) { box_->next.retire(next_); next_ = n; if (!cur_) { cur_ = next_; next_ = nullptr; } } }
  bool wantsDip() const override { return next_; } void dipped() override { if (!next_) return; box_->next.retire(cur_); cur_ = next_; next_ = nullptr; for (auto& v : v_) for (auto& g : v.g) g.on = false; }
  void begin(int s) override { v_[s] = V{}; }
  void control(int gi, F8 m, F8, bool, float part) override {
    alignas(32) float pt[8], a[8], b[8], c[8], d[8]; _mm256_store_ps(pt, pitch_[gi]); _mm256_store_ps(a, mod_[gi][DstS1]); _mm256_store_ps(b, mod_[gi][DstS2]); _mm256_store_ps(c, mod_[gi][DstFm]); _mm256_store_ps(d, mod_[gi][DstDetune]); uint32_t bits = uint32_t(_mm256_movemask_ps(m));
    for (int k = 0; k < 8; ++k) if (bits >> k & 1) { auto& v = v_[gi * 8 + k]; v.step = fastExp2(std::clamp(pt[k] - p(Root), -72.f, 72.f) / 12); v.place = std::clamp(p(Place) * .01f + a[k], 0.f, 1.f); v.len = std::clamp(p(Length) * .001f * fastExp2(b[k] * 3), .004f, 2.f); v.dens = std::clamp(p(Density) * fastExp2(c[k] * 3), .5f, 400.f); v.scat = std::clamp(p(Scatter) * .01f + d[k], 0.f, 1.f); if (v.head < 0) v.head = 0; v.head += p(Scan) * .01 * cell() * part; }
  }
  void osc(int gi, int n, F8* l, F8* r) override {
    for (int i = 0; i < n; ++i) l[i] = r[i] = zero8(); if (!cur_ || !cur_->s) return; auto& s = *cur_->s; float *L = reinterpret_cast<float*>(l), *R = reinterpret_cast<float*>(r); double len = double(s.frames); float ratio = float(s.rate / rate_);
    for (int k = 0; k < 8; ++k) {
      int sl = gi * 8 + k; auto& v = v_[sl]; if (!slots_[sl].on) continue; float each = std::min(v.dens, float(kGrains - 2) / v.len), gain = .9f / std::sqrt(std::max(1.f, each * v.len * .375f)); // never asks for more grains than there are
      for (int at = 0; at < n;) {
        int m = n - at; if (v.wait < m) m = int(v.wait); // up to the next grain
        for (auto& g : v.g) if (g.on) play(s, g, L + at * 8 + k, R + at * 8 + k, m, gain); at += m; v.wait -= m; if (at >= n) break;
        for (auto& g : v.g) if (!g.on) { float q = v.step * ratio * (p(PitchVar) > 0 ? fastExp2(p(PitchVar) * rng_.bipolar() / 12) : 1.f); bool back = .5f + .5f * rng_.bipolar() < p(Reverse) * .01f; double w = double(v.place) * len + v.head * s.rate + double(v.scat * rng_.bipolar()) * len * .5, span = double(q) * v.len * rate_; w -= span * .5; w = std::fmod(w, len); if (w < 0) w += len; if (span < len && w + span > len) w = len - span; g.on = true; g.pos = back ? std::min(len - 1, w + span) : w; g.step = back ? -q : q; g.ph = 0; g.dph = float(1 / (double(v.len) * rate_)); float pn = p(Around) * .01f * rng_.bipolar(); g.l = std::min(1.f, 1 - pn); g.r = std::min(1.f, 1 + pn); g.edge = .02f + p(Shape) * .0048f; break; }
        v.wait += rate_ / double(each) * (1 + .5 * double(v.scat) * rng_.bipolar()); v.wait = std::max(1., v.wait);
      }
    }
  }
  void play(const Sound& s, Grain& g, float* L, float* R, int n, float gain) {
    double st = std::fabs(g.step); int m = 0; while (st > 1.3 && m < Sound::kMips - 1) { st *= .5; ++m; } double div = 1. / double(1 << m), end = double(s.frames); auto& t = sinc16(st); const float *a = s.plane(m, 0), *b = s.plane(m, 1); bool two = s.channels > 1; float ie = 1 / g.edge; double sp = double(g.step);
    for (int i = 0; i < n; ++i) { float e = std::min(1.f, std::min(g.ph, 1 - g.ph) * ie); e = e * e * (3 - 2 * e); if (g.pos >= 0 && g.pos < end) { double p = g.pos * div; int64_t ix = int64_t(p); float f = float(p - double(ix)), x, y; if (two) t.read2(a + ix, b + ix, f, x, y); else x = y = t.read(a + ix, f); L[i * 8] += x * e * gain * g.l; R[i * 8] += y * e * gain * g.r; } g.pos += sp; g.ph += g.dph; if (g.ph >= 1) { g.on = false; return; } }
  }
  void done() override { int n = 0; if (cur_ && cur_->s) for (int k = 0; k < kSlots && n < 64; ++k) if (slots_[k].on) for (auto& g : v_[k].g) if (g.on && n < 64) shown_[n++].store(float(g.pos / double(cur_->s->frames)), std::memory_order_relaxed); shownN_.store(n, std::memory_order_relaxed); }
private:
  std::shared_ptr<Box> box_; Json state_; Clip *cur_ = nullptr, *next_ = nullptr; V v_[kSlots]; std::atomic<int> shownN_{0}; std::atomic<float> shown_[64]{};
};
REGISTER_PROC(GrainSynth)
static std::vector<Preset> grainPresets() {
  auto x = [](const char* n, std::vector<std::string> t, const char* ref, std::map<std::string, float> p, std::vector<Mod> m = {}) { return Preset{n, std::move(t), patch(std::move(p), m, &names()), Json::object().set("ref", std::string("gen:") + ref)}; };
  return {x("Frozen choir", {"pad", "voice"}, "synth.sub/Choir-like/60/6", {{"scan", 0}, {"scatter", 6}, {"length", 220}, {"density", 40}, {"ampa", 500}, {"ampr", 1800}}), x("Bell dust", {"texture", "bright"}, "synth.sub/Bell tone/60/4", {{"length", 60}, {"density", 22}, {"scatter", 45}, {"around", 100}, {"ampr", 1500}}), x("Slow crawl", {"pad", "dark"}, "synth.fm/Metal plate/60/6", {{"place", 5}, {"scan", 8}, {"length", 350}, {"density", 25}, {"filter", 1}, {"cutoff", 1800}, {"ampa", 900}, {"ampr", 3000}}), x("Swarm", {"sound design", "creature"}, "synth.sub/Growl bass/36/4", {{"root", 36}, {"length", 35}, {"density", 90}, {"scatter", 60}, {"pitchvar", 7}, {"around", 100}, {"lfo2wave", fxu::Drift}, {"lfo2rate", 2}}, {{SrcLfo2, DstPitch, 25}, {SrcLfo2, DstFm, 40}}), x("Backwards rain", {"texture", "ambience"}, "synth.sub/Pluck/72/2", {{"root", 72}, {"reverse", 100}, {"scatter", 80}, {"pitchvar", 12}, {"length", 180}, {"density", 14}, {"around", 100}, {"ampa", 300}, {"ampr", 2000}}), x("Stutter engine", {"rhythm", "robot"}, "synth.fm/Radio tones/60/4", {{"length", 90}, {"density", 9}, {"scatter", 0}, {"shape", 8}, {"scan", 100}, {"around", 0}}), x("Drum cloud", {"percussion", "sound design"}, "drums/Studio kit/38/1", {{"root", 60}, {"place", 5}, {"length", 45}, {"density", 35}, {"scatter", 20}, {"pitchvar", 5}, {"scan", 0}})};
}
REGISTER_PRESETS("synth.grain", grainPresets)
} // namespace daw::inst
