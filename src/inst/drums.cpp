// Drum machine: sixteen pads on keys 36 to 51. Each pad is a calculated drum or a sample, with a choke group and its own output pair.
#include "dsp/fx_util.h"
#include "dsp/presets.h"
#include "inst/samples.h"
namespace daw::inst {
using namespace fxu;
namespace {
struct Model { const char* name; float hz, sweep, sweepMs, tone, ratio, tone2, toneMs, noise; int kind; float nHz, nQ, noiseMs, metal, mHz, metalMs, click; int bursts; }; // kind of noise filter: 0 high-pass, 1 band-pass, 2 low-pass
const Model kM[] = {
  {"Sample"}, {"Kick", 48, 2.1f, 38, 1, 2, .08f, 420, .05f, 2, 3000, .7f, 12, 0, 0, 1, .5f, 1}, {"Long kick", 43, 1.7f, 70, 1, 2, .03f, 1300, 0, 2, 2000, .7f, 10, 0, 0, 1, .25f, 1}, {"Snare", 185, .5f, 22, .55f, 1.78f, .32f, 150, .75f, 1, 4200, .45f, 230, 0, 0, 1, .25f, 1}, {"Rim", 480, .1f, 5, .6f, 3.42f, .5f, 45, .25f, 1, 3800, 1.5f, 18, 0, 0, 1, .5f, 1}, {"Clap", 0, 0, 1, 0, 1, 0, 1, 1.5f, 1, 1500, 1.2f, 220, 0, 0, 1, 0, 4},
  {"Closed hat", 0, 0, 1, 0, 1, 0, 1, .5f, 0, 8500, .8f, 60, .55f, 540, 55, 0, 1}, {"Open hat", 0, 0, 1, 0, 1, 0, 1, .45f, 0, 8000, .8f, 600, .6f, 540, 650, 0, 1}, {"Low tom", 88, .55f, 60, 1, 1.52f, .15f, 480, .08f, 2, 1800, .7f, 60, 0, 0, 1, .2f, 1}, {"High tom", 165, .5f, 45, 1, 1.52f, .15f, 340, .08f, 2, 2600, .7f, 45, 0, 0, 1, .2f, 1}, {"Ride", 0, 0, 1, 0, 1, 0, 1, .18f, 0, 6000, .7f, 1500, .6f, 690, 1900, .1f, 1}, {"Crash", 0, 0, 1, 0, 1, 0, 1, .7f, 0, 5000, .6f, 1700, .5f, 430, 2200, 0, 1},
  {"Cowbell", 562, 0, 1, 0, 1, 0, 1, 0, 1, 1000, 1, 1, .9f, 270, 380, 0, 1}, {"Shaker", 0, 0, 1, 0, 1, 0, 1, .8f, 1, 6500, 1.2f, 90, 0, 0, 1, 0, 1}, {"Block", 1050, .05f, 4, .9f, 2.41f, .35f, 60, 0, 1, 1000, 1, 1, 0, 0, 1, .15f, 1}, {"Zap", 160, 4.2f, 55, 1, 2, 0, 260, 0, 1, 1000, 1, 1, 0, 0, 1, 0, 1}, {"Noise hit", 0, 0, 1, 0, 1, 0, 1, 1, 2, 9000, .7f, 380, 0, 0, 1, 0, 1}};
constexpr int kModels = int(std::size(kM)), kPads = 16; enum { PModel, PLevel, PPan, PTune, PDecay, PTone, PSnap, PChoke, POut, kPer };
const float kStart[kPads][5] = {{1, 50, 0, 0, 0}, {4, 50, 0, -10, 0}, {3, 50, 0, 0, 0}, {5, 50, 0, 6, 0}, {3, 62, 2, 8, 0}, {8, 50, -5, -30, 0}, {6, 50, 0, 12, 1}, {8, 50, 0, -15, 0}, {6, 40, 2, 18, 1}, {9, 50, -3, 10, 0}, {7, 50, 0, 15, 1}, {9, 50, 2, 30, 0}, {11, 50, 0, -35, 0}, {10, 50, 0, 35, 0}, {12, 50, 0, 25, 0}, {13, 50, 0, -25, 0}}; // model, decay, tune, side, choke group
struct Kit { SoundPtr s[kPads]; int users = 0; Kit* retired = nullptr; };
}
class Drums final : public Processor {
public:
  enum { Volume, Velo, Punch, P0 };
  static const ProcInfo& describe() {
    static const ProcInfo i = [] { ProcInfo p{"drums", "Drum machine", "Instruments", Kind::Instrument, {{"volume", "Volume", "dB", -60, 12, -4, Scale::Db, {}, "Kit"}, {"velo", "Velocity", "%", 0, 100, 70, Scale::Linear, {}, "Kit"}, {"punch", "Drive", "dB", 0, 24, 3, Scale::Linear, {}, "Kit"}}, false, "Sixteen pads on keys C2 to D#3. Each one is a calculated drum or a sample of your own. Pads in the same choke group cut each other off, and on a track with more than two channels each pad can have its own pair."};
      std::vector<std::string> md, cg{"None"}, out; for (auto& m : kM) md.push_back(m.name); for (int k = 1; k <= 8; ++k) { cg.push_back(std::to_string(k)); out.push_back(std::to_string(2 * k - 1) + "-" + std::to_string(2 * k)); }
      for (int k = 0; k < kPads; ++k) { std::string a = "p" + std::to_string(k + 1), s = "Pad " + std::to_string(k + 1); auto* d = kStart[k]; for (auto& x : std::vector<ParamInfo>{{a + "model", "Sound", "", 0, kModels - 1, d[0], Scale::Choice, md, s}, {a + "level", "Level", "dB", -60, 12, 0, Scale::Db, {}, s}, {a + "pan", "Side", "%", -100, 100, d[3], Scale::Linear, {}, s}, {a + "tune", "Tune", "st", -24, 24, d[2], Scale::Linear, {}, s}, {a + "decay", "Decay", "%", 0, 100, d[1], Scale::Linear, {}, s}, {a + "tone", "Tone", "%", 0, 100, 50, Scale::Linear, {}, s}, {a + "snap", "Snap", "%", 0, 100, 50, Scale::Linear, {}, s}, {a + "choke", "Choke group", "", 0, 8, d[4], Scale::Choice, cg, s}, {a + "out", "Output", "", 0, 7, 0, Scale::Choice, out, s}}) p.params.push_back(x); }
      return p; }(); return i;
  }
  Drums() : Processor(describe()), box_(std::make_shared<Box>()) {}
  ~Drums() override { for (auto* k : live_) delete k; }
  void prepare(double rate, int) override { rate_ = rate; sinc16(1); vol_.prepare(rate, 20); drv_.prepare(rate, 20); reset(); }
  double tail() const override { return 5; }
  void reset() override { for (auto& v : v_) drop(v); rng_.s = 0x2545F491u; fresh_ = true; age_ = 0; }
  Json saveState() const override { return state_; }
  void loadState(const Json& j) override { // {"pads": [{"ref": "...", "name": "..."}, ...]}
    state_ = j; auto box = box_; box->waiting.fetch_add(1); background([box, j] { auto k = std::make_unique<Kit>(); std::string bad; int n = 0; for (auto& p : j["pads"].arr()) { if (n >= kPads) break; if (std::string r = p["ref"].s(); !r.empty()) { std::string e; k->s[n] = loadSound(r, 0, 0, 0, &e); if (!k->s[n]) bad += "Pad " + std::to_string(n + 1) + ": " + e + "\n"; } ++n; } { std::lock_guard l(box->m); box->problem = bad; } box->next.publish(std::move(k)); box->waiting.fetch_sub(1); });
  }
  std::string problem() const { std::lock_guard l(box_->m); return box_->problem; }
  float hit(int pad) const { return hit_[pad].exchange(0, std::memory_order_relaxed); } // loudness of the last hit since asked, for the screen
  void process(Block& b) override {
    auto& t = transport(b); if (t.offline) while (box_->waiting.load(std::memory_order_acquire) > 0) _mm_pause(); for (auto& k : live_) if (k && k != kit_ && !k->users) { box_->next.retire(k); k = nullptr; } for (auto& k : live_) if (!k) { if (Kit* n = box_->next.take()) k = kit_ = n; break; }
    vol_.set(fastDbToGain(get(Volume))); drv_.set(fastDbToGain(get(Punch))); if (fresh_) { vol_.jump(vol_.to); drv_.jump(drv_.to); fresh_ = false; for (int k = 0; k < kPads; ++k) mix(k, true); } else for (int k = 0; k < kPads; ++k) mix(k, false);
    int n = b.frames, at = 0, ev = 0, evs = b.midi ? b.midi->n : 0, ch = b.channels; alignas(32) float bus[kMaxCh][kBlock]; std::memset(bus, 0, sizeof bus);
    while (at < n) { while (ev < evs && b.midi->e[ev].frame <= at) { auto& e = b.midi->e[ev++]; if (e.kind == Event::On && e.v > 0) strike(int(e.num) - 36, std::min(1.f, e.v)); else if (e.kind == Event::AllOff || (e.kind == Event::CC && e.num == 120)) for (auto& v : v_) if (v.on) v.cut = std::max(v.cut, 1); } int m = ev < evs ? std::min(n, b.midi->e[ev].frame) - at : n - at; for (auto& v : v_) if (v.on) render(v, bus, at, m, ch); for (auto& p : mix_) for (auto& r : p) r.skip(m); at += m; }
    for (int i = 0; i < n; ++i) { float g = vol_.next(), d = drv_.next(); for (int c = 0; c < std::max(2, ch & ~1); ++c) { float x = bus[c][i] * d; x = d > 1.0001f ? x / std::sqrt(1 + x * x * (1 - 1 / d) * .8f) / std::sqrt(d) : x; bus[c][i] = x * g; } }
    if (ch == 1) for (int i = 0; i < n; ++i) b.ch[0][i] += .5f * (bus[0][i] + bus[1][i]); else for (int c = 0; c < (ch & ~1); ++c) for (int i = 0; i < n; ++i) b.ch[c][i] += bus[c][i];
  }
private:
  struct V { bool on = false; int pad = 0, model = 0, cut = 0; int64_t n = 0; uint32_t age = 0; float vel = 0, ph = 0, ph2 = 0, inc = 0, sw = 0, swk = 0, ratio = 1, et = 0, kt = 0, et2 = 0, kt2 = 0, a2 = 0, en = 0, kn = 0, em = 0, km = 0, mp[6]{}, mi[6]{}, tone = 0, noise = 0, metal = 0, click = 0; int kind = 0, burst = 0, every = 1; SvfK k, km1; Svf f, f2, hm; Rng r; Kit* kit = nullptr; const Sound* s = nullptr; double pos = 0, step = 1; float es = 1, ks = 1; };
  struct Box { Handoff<Kit> next; std::atomic<int> waiting{0}; std::mutex m; std::string problem; };
  int pi(int pad, int w) const { return P0 + pad * kPer + w; }
  void mix(int k, bool now) { float g = fastDbToGain(get(pi(k, PLevel))), p = get(pi(k, PPan)) * .01f; if (get(pi(k, PLevel)) <= -59.9f) g = 0; auto& m = mix_[k]; m[0].len = m[1].len = std::max(1, int(rate_ * .015)); float l = g * std::min(1.f, 1 - p), r = g * std::min(1.f, 1 + p); if (now) { m[0].jump(l); m[1].jump(r); } else { m[0].set(l); m[1].set(r); } }
  void drop(V& v) { if (v.kit) --v.kit->users; v = {}; }
  void strike(int pad, float vel) {
    if (pad < 0 || pad >= kPads) return; int grp = choice(pi(pad, PChoke)); for (auto& v : v_) if (v.on && !v.cut && (v.pad == pad || (grp && choice(pi(v.pad, PChoke)) == grp))) v.cut = 1;
    V* v = nullptr; for (auto& x : v_) if (!x.on) { v = &x; break; } if (!v) { v = &v_[0]; for (auto& x : v_) if (x.age < v->age) v = &x; drop(*v); } hit_[pad].store(vel, std::memory_order_relaxed);
    int model = choice(pi(pad, PModel)); auto& m = kM[model]; float fs = float(rate_), tune = fastExp2(get(pi(pad, PTune)) / 12), dec = fastExp2((get(pi(pad, PDecay)) - 50) * .04f), tone = (get(pi(pad, PTone)) - 50) * .02f, snap = (get(pi(pad, PSnap)) - 50) * .02f, vs = get(Velo) * .01f; auto fall = [&](float ms) { return std::exp(-6.9078f / (std::max(1.f, ms * dec) * .001f * fs)); };
    *v = {}; v->on = true; v->pad = pad; v->model = model; v->age = ++age_; v->vel = 1 - vs + vs * vel * std::sqrt(vel); v->r.s = rng_.next() | 1;
    if (!model) { v->kit = kit_; if (kit_) ++kit_->users; v->s = kit_ ? kit_->s[pad].get() : nullptr; if (!v->s) { drop(*v); return; } v->step = v->s->rate / rate_ * double(tune); v->ks = get(pi(pad, PDecay)) >= 99 ? 1.f : std::exp(-6.9078f / (.06f * std::exp2(get(pi(pad, PDecay)) * .07f) * fs)); v->k = SvfK::make(std::min(.46f, 20000 * std::exp2(-std::max(0.f, -tone) * 6) / fs), .707f); v->km1 = SvfK::make(std::max(10.f, 10 * std::exp2(std::max(0.f, tone) * 9)) / fs, .707f); return; }
    v->inc = m.hz * tune / fs; v->sw = m.sweep * (1 + snap * .5f); v->swk = std::exp(-2.3f / (std::max(1.f, m.sweepMs) * .001f * fs)); v->ratio = m.ratio; v->et = v->et2 = v->en = v->em = 1; v->kt = fall(m.toneMs); v->kt2 = fall(m.toneMs * .45f); v->kn = fall(m.noiseMs); v->km = fall(m.metalMs); v->a2 = m.tone2 * fastExp2(tone * 2); v->tone = m.tone; v->noise = m.noise * fastExp2(snap * 1.6f); v->metal = m.metal; v->click = m.click * fastExp2(snap * 2.5f) * .6f; v->burst = m.bursts - 1; v->every = int(fs * .0105f); v->kind = m.kind;
    v->k = SvfK::make(std::min(.45f, m.nHz * fastExp2(tone * 1.6f) * (.6f + .4f * tune) / fs), m.nQ); v->km1 = SvfK::make(std::min(.45f, (model == 12 ? 420.f : 6800.f) * fastExp2(tone * 1.4f) / fs), .8f); static const float ratio[6] = {1, 1.3420f, 1.2312f * 1.23f, 1.6532f * 1.1f, 1.9523f, 2.1523f}; for (int k = 0; k < 6; ++k) { v->mi[k] = std::min(.4f, m.mHz * (model == 12 ? (k & 1 ? 1.504f : 1.f) * (k > 3 ? 1.002f : 1.f) : ratio[k] * 1.6f) * tune * 2 / fs); v->mp[k] = .5f + .5f * v->r.bipolar(); }
  }
  static float square(float p, float d) { auto q = [&](float x) { return x < d ? (x = x / d - 1, -x * x) : x > 1 - d ? (x = (x - 1) / d + 1, x * x) : 0.f; }; float h = p + .5f; if (h >= 1) h -= 1; return (p < .5f ? 1.f : -1.f) + q(p) - q(h); }
  void render(V& v, float bus[][kBlock], int at, int n, int ch) {
    int o = 2 * choice(pi(v.pad, POut)); if (o + 1 >= ch) o = 0; float *L = bus[o] + at, *R = bus[o + 1] + at; int fade = std::max(1, int(rate_ * .004)); Ramp gl = mix_[v.pad][0], gr = mix_[v.pad][1]; bool bell = v.model == 12; const Sinc<16>* tab = nullptr; double div = 1, step = v.step; int mip = 0; if (v.s) { while (step > 1.3 && mip < Sound::kMips - 1) { step *= .5; ++mip; } div = 1. / double(1 << mip); tab = &sinc16(step); }
    for (int i = 0; i < n; ++i) {
      float x = 0, y = 0;
      if (v.s) { double p = v.pos * div; int64_t ix = int64_t(p); float f = float(p - double(ix)); x = tab->read(v.s->plane(mip, 0) + ix, f); y = v.s->channels > 1 ? tab->read(v.s->plane(mip, 1) + ix, f) : x; x = v.hm.high(v.f.low(x, v.k), v.km1) * v.es; Svf& a = v.f2; y = hr_[&v - v_].high(a.low(y, v.k), v.km1) * v.es; v.es *= v.ks; v.pos += v.step; if (v.pos >= double(v.s->frames) || v.es < 1e-5f) { drop(v); return; } }
      else {
        if (v.tone > 0) { float d = std::min(.45f, v.inc * fastExp2(v.sw)); v.sw *= v.swk; v.ph += d; if (v.ph >= 1) v.ph -= 1; v.ph2 += std::min(.45f, d * v.ratio); if (v.ph2 >= 1) v.ph2 -= 1; x += fastSin(v.ph) * v.et * v.tone + fastSin(v.ph2) * v.et2 * v.a2; v.et *= v.kt; v.et2 *= v.kt2; }
        if (v.click > 0 && v.n < int64_t(rate_ * .0025)) { float q = float(v.n) / float(rate_ * .0025); x += v.click * v.r.bipolar() * (1 - q) * (1 - q); }
        if (v.noise > 0) { if (v.burst && v.n && v.n % v.every == 0) { v.en = 1; --v.burst; } auto q = v.f.tick(v.r.bipolar(), v.k); x += (v.kind == 0 ? q.high : v.kind == 1 ? v.k.k * q.band : q.low) * v.en * v.noise; v.en *= v.burst ? std::exp(-1.f / float(rate_ * .0032)) : v.kn; }
        if (v.metal > 0) { float s = 0; for (int k = 0; k < (bell ? 2 : 6); ++k) { v.mp[k] += v.mi[k]; if (v.mp[k] >= 1) v.mp[k] -= 1; s += square(v.mp[k], v.mi[k]); } x += v.hm.high(s * (bell ? .35f : .3f), v.km1) * v.em * v.metal; v.em *= v.km; }
        y = x; if (v.n > 64 && std::max({v.et * v.tone, v.en * v.noise, v.em * v.metal}) < 1e-5f && !v.burst) { drop(v); return; }
      }
      float g = v.vel * .5f * (v.n < 12 && v.model != 1 ? float(v.n + 1) / 12 : 1.f); ++v.n; if (v.cut) { g *= 1 - float(v.cut) / float(fade); if (++v.cut > fade) { drop(v); return; } } L[i] += x * g * gl.next(); R[i] += y * g * gr.next();
    }
  }
  double rate_ = 48000; bool fresh_ = true; V v_[40]; Svf hr_[40]; uint32_t age_ = 0; Rng rng_; Ramp vol_, drv_, mix_[kPads][2]; Kit* kit_ = nullptr; std::array<Kit*, 24> live_{}; std::shared_ptr<Box> box_; Json state_; mutable std::atomic<float> hit_[kPads]{};
};
REGISTER_PROC(Drums)
static std::vector<Preset> drumPresets() {
  auto pad = [](std::map<std::string, float>& p, int k, float model, float tune = 0, float decay = 50, float tone = 50, float snap = 50, float level = 0) { std::string a = "p" + std::to_string(k); p[a + "model"] = model; p[a + "tune"] = tune; p[a + "decay"] = decay; p[a + "tone"] = tone; p[a + "snap"] = snap; p[a + "level"] = level; }; using P = std::map<std::string, float>; std::vector<Preset> v; v.push_back({"Studio kit", {"init", "natural"}, {}, {}});
  P a{{"punch", 6}}; pad(a, 1, 2, 0, 50, 50, 40); pad(a, 3, 3, -1, 42, 60, 65); pad(a, 4, 5, 0, 50); pad(a, 7, 6, 3, 35, 60); pad(a, 11, 7, 3, 45, 60); pad(a, 15, 12); v.push_back({"Deep machine", {"electronic", "hip-hop"}, a, {}});
  P b{{"punch", 12}}; pad(b, 1, 1, 3, 40, 60, 80); pad(b, 3, 5, 2, 45, 60, 60); pad(b, 5, 3, 4, 35, 70, 70); pad(b, 7, 6, 0, 30, 65); pad(b, 11, 7, 0, 60, 65); v.push_back({"Club floor", {"electronic", "dance"}, b, {}});
  P c{{"punch", 18}}; for (int k = 1; k <= 16; ++k) pad(c, k, float(1 + (k * 5) % 16), float((k * 7) % 11 - 5), 35, 40, 75, -3); v.push_back({"Industrial", {"harsh", "sound design"}, c, {}});
  P d{{"punch", 0}}; pad(d, 1, 1, 6, 30, 30, 20); pad(d, 3, 4, 0, 40, 40, 40); pad(d, 5, 13, 0, 60); pad(d, 7, 13, 4, 30); pad(d, 9, 14, 0); pad(d, 11, 13, -3, 80); v.push_back({"Small and soft", {"soft", "acoustic"}, d, {}});
  P e; for (int k = 1; k <= 16; ++k) pad(e, k, 15, float(3 * k - 24), 30 + 3 * float(k % 5), 50, 30 + 4 * float(k)); v.push_back({"Arcade zaps", {"game", "effect"}, e, {}});
  P f{{"punch", 9}}; for (int k = 1; k <= 16; ++k) pad(f, k, k <= 8 ? 8 : 9, float(k <= 8 ? 2 * k - 10 : 2 * k - 22), 60, 45, 55); v.push_back({"Tuned toms", {"cinematic", "percussion"}, f, {}}); return v;
}
REGISTER_PRESETS("drums", drumPresets)
} // namespace daw::inst
