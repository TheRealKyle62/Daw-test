#include "inst/sampler.h"
#include "inst/synth.h"
namespace daw::inst {
namespace {
struct Loaded { Zone z; SoundPtr snd; EnvK env; float ratio = 1, gl = 1, gr = 1; double end = 0; };
struct Bank { std::vector<Loaded> z; int users = 0; Bank* retired = nullptr; std::array<uint32_t, 128> count{}; };
const std::vector<std::string>& names() { static const std::vector<std::string> v{"", "", "", "", "", "", "", "Sample start", "", "", ""}; return v; }
}
class Sampler final : public Synth {
public:
  enum { Tune = kCommon, Fine, Start, OneShot };
  static const ProcInfo& describe() {
    static const ProcInfo i = [] { ProcInfo p{"sampler", "Sampler", "Instruments", Kind::Instrument, commonParams(names()), false, "Plays recordings across the keyboard. Zones by key and velocity, loops with crossfades, slicing, round robin, and SFZ instruments."};
      for (auto& x : std::vector<ParamInfo>{{"tune", "Tune", "st", -24, 24, 0, Scale::Int, {}, "Sample"}, {"fine", "Fine", "ct", -100, 100, 0, Scale::Linear, {}, "Sample"}, {"start", "Start later", "%", 0, 100, 0, Scale::Linear, {}, "Sample"}, {"oneshot", "Play to the end", "", 0, 1, 0, Scale::Toggle, {}, "Sample"}}) p.params.push_back(x);
      for (auto& x : p.params) { if (x.id == "filter") x.def = 6; if (x.id == "amps") x.def = 100; if (x.id == "drift") x.def = 0; if (x.id == "volume") x.def = -10; } return p; }(); return i;
  }
  Sampler() : Synth(describe(), false, &names()), box_(std::make_shared<Box>()) {}
  ~Sampler() override { for (auto* b : live_) delete b; }
  void prepare(double rate, int ch) override { sinc16(1); if (rate != box_->rate) { box_->rate = rate; if (!state_.isNull()) loadState(state_); } Synth::prepare(rate, ch); }
  Json saveState() const override { return state_; }
  void loadState(const Json& j) override { // read on the worker, then handed over whole
    state_ = j; auto box = box_; box->waiting.fetch_add(1); double rate = box->rate;
    background([box, j, rate] { auto b = std::make_unique<Bank>(); std::string bad; for (auto& z : zonesFromJson(j)) { SampleFacts f; std::string e; Loaded l; l.z = z; bool lp = z.loop && z.loopB > z.loopA; l.snd = lp ? loadSound(z.ref, z.loopA, z.loopB, z.fade, &e) : loadSound(z.ref, 0, 0, 0, &e); if (l.snd && z.loop && !lp) { f = l.snd->facts; if (f.loopB > f.loopA) l.snd = loadSound(z.ref, f.loopA, f.loopB, z.fade, &e); l.z.loopA = f.loopA; l.z.loopB = std::min(f.loopB, l.snd ? l.snd->frames : 0); if (f.loopB <= f.loopA) { l.z.loopA = 0; l.z.loopB = 0; l.z.loop = false; } } if (!l.snd) { bad += (bad.empty() ? "" : "\n") + (z.name.empty() ? z.ref : z.name) + ": " + e; continue; } if (l.z.loop) { l.z.loopB = std::min(l.z.loopB, l.snd->frames); if (l.z.loopB <= l.z.loopA + 8) l.z.loop = false; }
        l.end = double(z.end > 0 ? std::min(z.end, l.snd->frames) : l.snd->frames); l.ratio = float(l.snd->rate / rate); float g = dbToGain(z.gainDb), q = z.pan * .01f; l.gl = g * std::min(1.f, 1 - q); l.gr = g * std::min(1.f, 1 + q); l.env = EnvK::make(z.a * .001f, z.d * .001f, z.s * .01f, z.r * .001f, float((rate > 140000 ? 64 : rate > 70000 ? 32 : 16) / rate)); b->z.push_back(std::move(l)); }
      { std::lock_guard k(box->m); box->problem = bad; } box->next.publish(std::move(b)); box->waiting.fetch_sub(1); });
  }
  std::string problem() const { std::lock_guard k(box_->m); return box_->problem; } bool loading() const { return box_->waiting.load() > 0; }
  float playhead(int& zone) const { zone = shownZone_.load(std::memory_order_relaxed); return shownPos_.load(std::memory_order_relaxed); }
protected:
  struct V { Bank* b = nullptr; const Loaded* l = nullptr; double pos = 0, step = 1; int64_t age = 0; bool done = true; };
  void block(const Transport& t) override {
    if (t.offline) while (box_->waiting.load(std::memory_order_acquire) > 0) _mm_pause(); // rendering may wait, playing may not
    for (size_t k = 0; k < live_.size(); ++k) if (live_[k] && live_[k] != cur_ && !live_[k]->users) { box_->next.retire(live_[k]); live_[k] = nullptr; }
    size_t free = 0; while (free < live_.size() && live_[free]) ++free; if (free == live_.size()) { for (int k = 0; k < kSlots; ++k) if (slots_[k].on && v_[k].b != cur_) choke(k); return; } if (Bank* n = box_->next.take()) { live_[free] = n; cur_ = n; }
  }
  void ended(int s) override { if (v_[s].b) --v_[s].b->users; v_[s] = {}; }
  bool alive(int s) const override { return slots_[s].e[0].st && !v_[s].done; }
  bool holds(int s) const override { return v_[s].l && (v_[s].l->z.oneShot || on(OneShot)); }
  const EnvK* envelope(int s) const override { return v_[s].l && v_[s].l->z.ownEnv ? &v_[s].l->env : nullptr; }
  int match(int key, float vel, bool rel) { int n = 0; if (!cur_) return 0; int v = std::clamp(int(vel * 127 + .5f), 1, 127); float r = .5f + .4999f * rng_.bipolar(); uint32_t c = cur_->count[size_t(key)]; if (!rel) ++cur_->count[size_t(key)]; for (auto& l : cur_->z) { auto& z = l.z; if (z.onRelease == rel && key >= z.loKey && key <= z.hiKey && v >= z.loVel && v <= z.hiVel && r >= z.loRand && r < z.hiRand && int(c % uint32_t(z.seqLen)) == z.seqPos - 1 && n < 16) hit_[n++] = &l; } return n; }
  int layers(int, int key, float vel) override { int n = match(key, vel, false); for (int k = 0; k < n; ++k) if (int g = hit_[k]->z.group) for (int s = 0; s < kSlots; ++s) if (slots_[s].on && v_[s].l && v_[s].l->z.offBy == g) choke(s); return n; }
  void released(int s) override { if (inRelease_ || slots_[s].layer) return; inRelease_ = true; int n = match(slots_[s].key, slots_[s].vel, true); int ch = slots_[s].ch, key = slots_[s].key; float vel = slots_[s].vel; for (int k = 0; k < n; ++k) start(ch, key, vel, k); inRelease_ = false; }
  void begin(int s) override { auto& v = v_[s]; v = {}; int k = slots_[s].layer; if (!cur_ || cur_->z.empty()) return; v.b = cur_; ++cur_->users; v.l = hit_[k]; v.done = false; v.age = 0; v.pos = -1; }
  void control(int g, F8 mask, F8, bool, float) override {
    alignas(32) float m[8], pt[8], sh[8]; _mm256_store_ps(m, mask); _mm256_store_ps(pt, pitch_[g]); _mm256_store_ps(sh, mod_[g][DstS1]); uint32_t bits = uint32_t(_mm256_movemask_ps(mask));
    for (int k = 0; k < 8; ++k) if (bits >> k & 1) { int s = g * 8 + k; auto& v = v_[s]; if (!v.l) continue; auto& z = v.l->z; float key = slots_[s].key, st = pt[k] - key + (key - float(z.root)) * z.track * .01f + z.tune * .01f + p(Tune) + p(Fine) * .01f; v.step = double(v.l->ratio) * double(fastExp2(std::clamp(st, -72.f, 72.f) / 12));
      if (v.pos < 0) { double room = v.l->end - double(z.start), off = double(std::clamp(p(Start) * .01f + sh[k], 0.f, .99f)) * std::max(0., room); v.pos = z.reverse ? std::max(0., v.l->end - 1 - off) : double(z.start) + off; if (room < 1) v.done = true; } }
  }
  void osc(int g, int n, F8* l, F8* r) override {
    for (int i = 0; i < n; ++i) l[i] = r[i] = zero8(); float *L = reinterpret_cast<float*>(l), *R = reinterpret_cast<float*>(r);
    for (int k = 0; k < 8; ++k) {
      int s = g * 8 + k; auto& v = v_[s]; if (!slots_[s].on || !v.l || v.done || v.pos < 0) continue; auto& q = *v.l; auto& snd = *q.snd; int m = 0; double step = v.step; while (step > 1.3 && m < Sound::kMips - 1) { step *= .5; ++m; } double div = 1. / double(1 << m); auto& tab = sinc16(step); const float *a = snd.plane(m, 0), *b = snd.plane(m, 1); bool two = snd.channels > 1, loop = q.z.loop && !q.z.reverse; double pos = v.pos, end = loop ? double(q.z.loopB) : q.end, len = double(q.z.loopB - q.z.loopA); float gl = q.gl, gr = q.gr; bool soft = q.z.start > 0 || q.z.reverse || p(Start) > 0;
      for (int i = 0; i < n; ++i) {
        float w = 1; if (soft && v.age < 48) w = float(v.age + 1) / 48; ++v.age; if (!loop) { double left = (q.z.reverse ? pos : end - pos) / v.step; if (left <= 0) { v.done = true; break; } if (left < 48) w *= float(left) / 48; } // a cut edge gets a millisecond of fade
        double at = pos * div; int64_t ix = int64_t(at); float f = float(at - double(ix)), x, y; if (two) tab.read2(a + ix, b + ix, f, x, y); else x = y = tab.read(a + ix, f); L[i * 8 + k] = x * w * gl; R[i * 8 + k] = y * w * gr;
        if (q.z.reverse) pos -= v.step; else { pos += v.step; if (loop && pos >= end) pos -= len * std::floor((pos - double(q.z.loopA)) / len); }
      }
      v.pos = std::max(0., pos);
    }
  }
  void done() override { int best = -1; uint32_t a = 0; for (int k = 0; k < kSlots; ++k) if (slots_[k].on && v_[k].l && slots_[k].age >= a) { a = slots_[k].age; best = k; } if (best < 0 || v_[best].b != cur_) shownZone_.store(-1, std::memory_order_relaxed); else { shownZone_.store(int(v_[best].l - cur_->z.data()), std::memory_order_relaxed); shownPos_.store(float(v_[best].pos), std::memory_order_relaxed); } }
private:
  struct Box { Handoff<Bank> next; std::atomic<int> waiting{0}; std::mutex m; std::string problem; double rate = 48000; };
  std::shared_ptr<Box> box_; Json state_; Bank* cur_ = nullptr; std::array<Bank*, 24> live_{}; V v_[kSlots]; const Loaded* hit_[16]{}; bool inRelease_ = false; std::atomic<int> shownZone_{-1}; std::atomic<float> shownPos_{0};
};
REGISTER_PROC(Sampler)
static std::vector<Preset> samplerPresets() {
  auto one = [](const char* ref, bool loop = false, int64_t a = 0, int64_t b = 0) { std::vector<Zone> v; for (int k = 0; k < 5; ++k) { Zone z; int key = 36 + 12 * k; z.ref = "gen:" + std::string(ref) + "/" + std::to_string(key) + "/4"; z.name = keyName(key); z.root = key; z.loKey = k ? key - 5 : 0; z.hiKey = k < 4 ? key + 6 : 127; z.loop = loop; z.loopA = a; z.loopB = b; z.fade = loop ? 24000 : 0; v.push_back(z); } return zonesToJson(v); };
  auto kit = [] { std::vector<Zone> v; for (int k = 0; k < 16; ++k) { Zone z; z.ref = "gen:drums/Studio kit/" + std::to_string(36 + k) + "/1.5"; z.name = "Pad " + std::to_string(k + 1); z.loKey = z.hiKey = z.root = 36 + k; z.oneShot = true; v.push_back(z); } return zonesToJson(v); };
  std::map<std::string, float> pad{{"ampa", 400}, {"ampr", 1500}}; return {{"Warm pad, sampled", {"pad", "loop"}, pad, one("synth.sub/Warm pad", true, 60000, 120000)}, {"Glass, slowed", {"pad", "dark"}, {{"tune", -12}, {"filter", 1}, {"cutoff", 2500}, {"ampa", 200}, {"ampr", 2000}}, one("synth.sub/Glass pad", true, 60000, 120000)}, {"Bells", {"keys", "bright"}, {{"ampr", 1200}}, one("synth.sub/Bell tone")}, {"Drum hits", {"drums"}, {{"velo", 80}}, kit()}, {"Dusty plucks", {"lo-fi", "short"}, {{"filter", 1}, {"cutoff", 1800}, {"res", 20}, {"fdrive", 12}, {"ampr", 250}}, one("synth.sub/Pluck")}, {"Reversed swell", {"sound design"}, {{"ampr", 400}, {"oneshot", 1}}, [&] { auto j = one("synth.sub/Bell tone"); auto z = zonesFromJson(j); for (auto& x : z) x.reverse = true; return zonesToJson(z); }()}};
}
REGISTER_PRESETS("sampler", samplerPresets)
} // namespace daw::inst
