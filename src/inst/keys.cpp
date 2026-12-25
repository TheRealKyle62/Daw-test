// Electric piano: a struck bar bends in front of a pickup, and the pickup's curve is what gives the bark.
// Organ: ninety-one wheels, nine drawbars, key contacts, percussion, scanner vibrato, a tube stage and a rotating speaker.
#include "inst/synth.h"
namespace daw::inst {
namespace { const std::vector<std::string>& names() { static const std::vector<std::string> v{"", "", "", "", "", "", "", "Pickup place", "Hardness", "", ""}; return v; } }
class EPiano final : public Synth {
public:
  enum { Model = kCommon, Hard, Bell, Pickup, Ring, Gap };
  static const ProcInfo& describe() {
    static const ProcInfo i = [] { ProcInfo p{"keys.ep", "Electric piano", "Instruments", Kind::Instrument, commonParams(names()), false, "A modelled electric piano. Tine is the round, bell-like kind, Reed is the hollow, barking kind. Play harder and it growls."}; for (auto& x : p.params) { if (x.id == "filter") x.def = 6; if (x.id == "amps") x.def = 100; if (x.id == "ampa") x.def = .4f; if (x.id == "ampr") x.def = 180; if (x.id == "velo") x.def = 35; if (x.id == "drift") x.def = 6; }
      for (auto& x : std::vector<ParamInfo>{{"model", "Kind", "", 0, 1, 0, Scale::Choice, {"Tine", "Reed"}, "Piano"}, {"hard", "Hammer hardness", "%", 0, 100, 45, Scale::Linear, {}, "Piano"}, {"bell", "Bell", "%", 0, 100, 40, Scale::Linear, {}, "Piano"}, {"pickup", "Pickup place", "%", 0, 100, 35, Scale::Linear, {}, "Piano"}, {"ring", "Ring", "%", 0, 100, 50, Scale::Linear, {}, "Piano"}, {"gap", "Bark", "%", 0, 100, 50, Scale::Linear, {}, "Piano"}}) p.params.push_back(x); return p; }(); return i;
  }
  EPiano() : Synth(describe(), true, &names()) {}
  void reset() override { for (auto& g : g_) g = G{}; Synth::reset(); }
protected:
  struct G { F8 ph[4]{}, last{}, amp[4]{}, age{}; Glider dt, a[4], off, gap, norm; }; bool hard(int k) const override { return k == FType || k == Model; }
  void begin(int s) override { auto& g = g_[s / 8]; int q = s % 8; auto put = [&](F8& v, float x) { reinterpret_cast<float*>(&v)[q] = x; }; for (auto& x : g.ph) put(x, 0); float v = slots_[s].vel, key = slots_[s].key, h = std::clamp(get(Hard) * .01f + v * .5f - .25f, 0.f, 1.f), high = std::clamp((key - 40) / 48, 0.f, 1.f); put(g.amp[0], .25f + .75f * v); put(g.amp[1], get(Bell) * .01f * h * (.10f + .32f * v) * (1 - .55f * high)); put(g.amp[2], get(Bell) * .01f * h * h * v * .22f * (1 - high)); put(g.amp[3], .35f * (.3f + .7f * v)); fresh_ |= 1u << s % 8; put(g.last, 0); }
  void control(int gi, F8 m, F8 inv, bool start, float part) override {
    auto& g = g_[gi]; auto& d = mod_[gi]; bool reed = pick(Model); F8 dt = min8(hz(pitch_[gi]), f8(.4f)); g.dt.to(dt, m, inv, start); alignas(32) float key[8], k[4][8]; for (int q = 0; q < 8; ++q) { key[q] = slots_[gi * 8 + q].key; float low = std::exp2((60 - key[q]) / 26), rg = std::exp2((p(Ring) - 50) * .035f), sec = (reed ? 2.6f : 5.5f) * low * rg, c = cell() * part * 6.9f; k[0][q] = std::exp(-c / sec); k[1][q] = std::exp(-c / (.55f * low * rg)); k[2][q] = std::exp(-c / (.12f * rg)); k[3][q] = std::exp(-c / (sec * .35f)); }
    for (int j = 0; j < 4; ++j) { if (start) g.a[j].to(g.amp[j], m, inv, true); g.amp[j] = sel(m, g.amp[j] * _mm256_load_ps(k[j]), g.amp[j]); F8 to = g.amp[j]; if (j == 1 || j == 2) to = to * max8(f8(1) + d[DstS2], zero8()); if (j && j < 3) to = sel(lt(dt * f8(j == 1 ? (reed ? 5.9f : 6.27f) : (reed ? 11.7f : 17.55f)), f8(.42f)), to, zero8()); g.a[j].to(to, m, inv, false); }
    F8 off = clamp8(f8(p(Pickup) * .01f) + d[DstS1], 0, 1); g.off.to(reed ? f8(.25f) + off * f8(.35f) : off * f8(.8f), m, inv, start); F8 gp = f8(.35f + p(Gap) * .017f); g.gap.to(gp, m, inv, start); g.norm.to(f8(.16f) / (dt * f8(kTau)) / sqrt8(gp), m, inv, start);
  }
  static F8 sqrt8(F8 x) { return _mm256_sqrt_ps(x); }
  void osc(int gi, int n, F8* l, F8* r) override {
    auto& g = g_[gi]; bool reed = pick(Model); F8 one = f8(1), r2 = f8(reed ? 5.9f : 6.27f), r3 = f8(reed ? 11.7f : 17.55f), r4 = f8(reed ? 2.f : 1.0013f); F8 last = g.last, ph[4] = {g.ph[0], g.ph[1], g.ph[2], g.ph[3]};
    auto turn = [&](F8& p, F8 d) { p = p + d; p = p - floor8(p); }; F8 warm = zero8(); if (fresh_) { alignas(32) uint32_t w[8]; for (int q = 0; q < 8; ++q) w[q] = fresh_ >> q & 1 ? ~0u : 0; warm = _mm256_castsi256_ps(_mm256_load_si256(reinterpret_cast<I8*>(w))); fresh_ = 0; }
    for (int i = 0; i < n; ++i) {
      F8 d = g.dt.next(); turn(ph[0], d); turn(ph[1], d * r2); turn(ph[2], d * r3); turn(ph[3], d * r4); F8 y = fastSin(ph[0]) * g.a[0].next() + fastSin(ph[1]) * g.a[1].next() + fastSin(ph[2]) * g.a[2].next() * f8(.6f), side = fastSin(ph[3]) * g.a[3].next() * f8(reed ? .3f : .45f); if (!reed) y = y + side * f8(.5f); else y = y + side * f8(.2f);
      F8 of = g.off.next(), gp = g.gap.next(); auto flux = [&](F8 a) { F8 u = a * gp - of; return reed ? one / (f8(1.75f) - clamp8(u, -3, 1.2f)) * f8(1.6f) : one / fma(u, u * f8(1.6f), one); }; if (_mm256_movemask_ps(warm)) { last = sel(warm, y, last); warm = zero8(); } F8 v = (flux(y) - flux(last)) * g.norm.next(); last = y; l[i] = r[i] = v * f8(1.5f); // a pickup hears how fast the field changes
    }
    for (int j = 0; j < 4; ++j) g.ph[j] = ph[j]; g.last = last;
  }
private:
  G g_[kGroups]; uint32_t fresh_ = 0;
};
REGISTER_PROC(EPiano)
static std::vector<Preset> epPresets() {
  auto x = [](const char* n, std::vector<std::string> t, std::map<std::string, float> p, std::vector<Mod> m = {}) { return Preset{n, std::move(t), patch(std::move(p), m, &names()), {}}; };
  return {x("Suitcase", {"init", "tine", "warm"}, {{"lfo1rate", 4.6f}, {"lfo1restart", 0}}, {{SrcLfo1, DstPan, 45}}), x("Dry tines", {"tine", "natural"}, {{"bell", 55}, {"hard", 50}}), x("Barking tines", {"tine", "loud"}, {{"gap", 95}, {"hard", 75}, {"pickup", 55}, {"velo", 55}}), x("Glass tops", {"tine", "bright"}, {{"bell", 100}, {"hard", 85}, {"pickup", 8}, {"ring", 65}, {"hp", 120}}), x("Reed stage", {"reed", "natural"}, {{"model", 1}, {"gap", 60}, {"hard", 45}}), x("Reed with wobble", {"reed", "vintage"}, {{"model", 1}, {"gap", 75}, {"lfo1rate", 5.5f}, {"lfo1restart", 0}}, {{SrcLfo1, DstLevel, 35}}), x("Dusty lounge", {"tine", "lo-fi", "dark"}, {{"filter", 1}, {"cutoff", 1500}, {"fdrive", 12}, {"lfo2rate", .7f}, {"drift", 60}, {"bell", 25}}, {{SrcLfo2, DstPitch, .6f}}), x("Endless tines", {"tine", "pad", "ambient"}, {{"ring", 100}, {"ampa", 180}, {"ampr", 3000}, {"bell", 60}, {"lfo1rate", 1.2f}}, {{SrcLfo1, DstPan, 80}})};
}
REGISTER_PRESETS("keys.ep", epPresets)

class Organ final : public Processor {
public:
  enum { Volume, D1, Perc = D1 + 9, PercLoud, PercFast, Vibrato, Click, Leak, DriveDb, Rotor, Spin, Spread, Cabinet };
  static const ProcInfo& describe() {
    static const ProcInfo i = [] { ProcInfo p{"keys.organ", "Organ", "Instruments", Kind::Instrument, {{"volume", "Volume", "dB", -60, 12, -10, Scale::Db, {}, "Organ"}}, false, "A tone wheel organ through a rotating speaker. The mod wheel switches the speaker between slow and fast, and it takes time to get there, like the real thing."};
      static const char* ft[9] = {"16'", "5 1/3'", "8'", "4'", "2 2/3'", "2'", "1 3/5'", "1 1/3'", "1'"}; static const float df[9] = {8, 8, 8, 0, 0, 0, 0, 0, 0}; for (int k = 0; k < 9; ++k) p.params.push_back({"d" + std::to_string(k + 1), ft[k], "", 0, 8, df[k], Scale::Linear, {}, "Drawbars"});
      for (auto& x : std::vector<ParamInfo>{{"perc", "Percussion", "", 0, 2, 0, Scale::Choice, {"Off", "Second", "Third"}, "Organ"}, {"percloud", "Percussion level", "%", 0, 100, 60, Scale::Linear, {}, "Organ"}, {"percfast", "Percussion decay", "ms", 80, 2000, 350, Scale::Log, {}, "Organ"}, {"vibrato", "Vibrato", "", 0, 6, 0, Scale::Choice, {"Off", "Vibrato 1", "Vibrato 2", "Vibrato 3", "Chorus 1", "Chorus 2", "Chorus 3"}, "Organ"}, {"click", "Key click", "%", 0, 100, 40, Scale::Linear, {}, "Organ"}, {"leak", "Wheel leakage", "%", 0, 100, 20, Scale::Linear, {}, "Organ"}, {"drive", "Drive", "dB", 0, 30, 4, Scale::Linear, {}, "Speaker"}, {"rotor", "Speaker speed", "", 0, 2, 1, Scale::Choice, {"Stopped", "Slow", "Fast"}, "Speaker"}, {"spin", "Spin-up time", "%", 10, 300, 100, Scale::Linear, {}, "Speaker"}, {"spread", "Microphone spread", "%", 0, 100, 80, Scale::Linear, {}, "Speaker"}, {"cabinet", "Rotating speaker", "%", 0, 100, 100, Scale::Linear, {}, "Speaker"}}) p.params.push_back(x); return p; }(); return i;
  }
  Organ() : Processor(describe()) {}
  void prepare(double rate, int) override { rate_ = rate; over_.prepare(rate < 70000 ? 4 : 2, false, 16); for (int k = 0; k < kWheels; ++k) inc_[k] = float(440 * std::exp2((k + 36 - 69 - 12) / 12.) / rate); vib_.prepare(int(rate * .01)); horn_.prepare(int(rate * .02)); drum_.prepare(int(rate * .02)); s_ = &sinc8(); xo_ = SvfK::make(float(800 / rate), .54f); xo2_ = SvfK::make(float(800 / rate), 1.31f); hf_ = SvfK::make(float(std::min(.45, 6500 / rate)), .7f); xf_.prepare(rate, 30); for (auto& r : bar_) r.prepare(rate, 12); sprd_.prepare(rate, 60); vol_.prepare(rate, 20); drv_.prepare(rate, 30); vmix_.prepare(rate, 30); vdep_.prepare(rate, 30); reset(); }
  int latency() const override { return over_.latency(); } double tail() const override { return .3; }
  void reset() override { std::memset(down_, 0, sizeof down_); std::memset(lvl_, 0, sizeof lvl_); std::memset(to_, 0, sizeof to_); std::memset(pc_, 0, sizeof pc_); for (int k = 0; k < kWheels; ++k) ph_[k] = .5f + .4999f * hashRandom(uint32_t(k + 5)); over_.reset(); vib_.clear(); horn_.clear(); drum_.clear(); for (auto& f : fx_) f = {}; hp_ = dp_ = 0; hs_ = ds_ = -1; vp_ = 0; percAt_ = 0; held_ = 0; fresh_ = true; pedal_ = false; wheel_ = -1; wheelAt_ = -1; cell_ = 0; click_ = 0; jump_.reset(); dirty_ = true; rng_.s = 77; cl_ = {}; }
  float hornPlace() const { return hShow_.load(std::memory_order_relaxed); }
  void process(Block& b) override {
    auto& t = transport(b); int n = b.frames; if (jump_.step(t, n) && !t.jumped && t.playing) lift(); vol_.set(fastDbToGain(get(Volume))); drv_.set(get(DriveDb)); for (int k = 0; k < 9; ++k) bar_[k].set(get(D1 + k)); xf_.set(get(Cabinet) * .01f); int v = choice(Vibrato); vmix_.set(v == 0 ? 0 : v > 3 ? .5f : 1); vdep_.set(v == 0 ? 0 : float((v - 1) % 3 + 1) / 3); if (fresh_) { vol_.jump(vol_.to); drv_.jump(drv_.to); for (auto& r : bar_) r.jump(r.to); xf_.jump(xf_.to); sprd_.jump(get(Spread) * .0025f); vmix_.jump(vmix_.to); vdep_.jump(vdep_.to); fresh_ = false; }
    float ck = clickLevel(); alignas(32) float x[kBlock]{}, y[kBlock]{}; int ev = 0, evs = b.midi ? b.midi->n : 0;
    for (int at = 0; at < n;) { if (cell_ == 0) { bool mv = false; for (auto& r : bar_) mv |= !r.still(); for (auto& r : bar_) r.skip(kCell); if (mv || dirty_) aim(); for (int k = 0; k < kWheels; ++k) { step_[k] = (to_[k] - lvl_[k]) * .22f / kCell; } if (percAt_ > 0) percAt_ *= std::exp(-6.9f * kCell / float(rate_ * .001 * get(PercFast))); if (percAt_ < 1e-4f) percAt_ = 0; }
      while (ev < evs && b.midi->e[ev].frame <= at) handle(b.midi->e[ev++]); int m = std::min(n - at, kCell - cell_); if (ev < evs) m = std::min(m, b.midi->e[ev].frame - at); wheels(x + at, y + at, m); for (int i = at; i < at + m && click_ > 1e-4f; ++i) { x[i] += cl_.high(rng_.bipolar(), ckK_) * click_ * ck; click_ *= clickFall_; } at += m; cell_ = (cell_ + m) % kCell; }
    for (int i = 0; i < n; ++i) { vib_.push(x[i] + y[i]); vp_ += 6.9 / rate_; if (vp_ >= 1) vp_ -= 1; float d = 5 + float(rate_ * .0011) * vdep_.next() * (1 + fastSin(float(vp_))) * .5f, w = vib_.sincAt(*s_, d), dry = vib_.at(5), m = vmix_.next(); x[i] = dry + (w - dry) * m; }
    alignas(32) float g[kBlock]; for (int i = 0; i < n; ++i) { g[i] = fastDbToGain(drv_.next()); x[i] *= g[i]; } float* o = over_.up(x, n); int f = over_.factor(); for (int i = 0; i < n * f; ++i) { float q = o[i] + .12f; o[i] = (q / std::sqrt(1 + q * q) - .11915f); } over_.down(o, x, n);
    float sp = 100 / get(Spin), ht = 0, dt = 0; auto turn = [&](float wh) { float want = wh < 0 ? float(choice(Rotor)) : wh >= .5f ? 2.f : 1.f; ht = want > 1.5f ? 6.7f : want > .5f ? .8f : 0; dt = want > 1.5f ? 5.7f : want > .5f ? .67f : 0; if (hs_ < 0) { hs_ = ht; ds_ = dt; } }; turn(wheelAt_ >= 0 ? wheelWas_ : wheel_);
    const float hu = 1 - std::exp(-sp / float(rate_ * .5)), hd = 1 - std::exp(-sp / float(rate_ * .9)), du = 1 - std::exp(-sp / float(rate_ * 2.6)), dd = 1 - std::exp(-sp / float(rate_ * 2)); sprd_.set(get(Spread) * .0025f); float ms = float(rate_ * .001);
    for (int i = 0; i < n; ++i) { // the horn swings its sound to and fro past two microphones; the drum below only swells
      if (i == wheelAt_) { turn(wheel_); wheelAt_ = -1; } hs_ += (ht - hs_) * (ht > hs_ ? hu : hd); ds_ += (dt - ds_) * (dt > ds_ ? du : dd); hp_ += double(hs_) / rate_; hp_ -= std::floor(hp_); dp_ -= double(ds_) / rate_; dp_ -= std::floor(dp_); float wd = sprd_.next(), in = x[i] / std::sqrt(g[i]) * 1.1f, lo = fx_[1].low(fx_[0].low(in, xo_), xo2_), hi = fx_[3].high(fx_[2].high(in, xo_), xo2_), c = xf_.next(); horn_.push(hi); drum_.push(lo); float o2[2]; for (int e = 0; e < 2; ++e) { float a = float(hp_) + (e ? wd : -wd), s = fastSin(a), q = fastSin(float(dp_) + (e ? wd : -wd)), h = horn_.sincAt(*s_, 6 + .42f * ms * (1 + s)) , far = fx_[4 + e].low(h, hf_), am = .5f + .5f * fastSin(a - .25f); h = far + (h - far) * (.25f + .75f * am); o2[e] = h * (.55f + .6f * am) + drum_.sincAt(*s_, 6 + .15f * ms * (1 + q)) * (.8f + .28f * q); }
      float v2 = vol_.next(), d = in; o2[0] = (d + (o2[0] - d) * c) * v2; o2[1] = (d + (o2[1] - d) * c) * v2; if (b.channels == 1) b.ch[0][i] += .5f * (o2[0] + o2[1]); else { b.ch[0][i] += o2[0]; b.ch[1][i] += o2[1]; } }
    hShow_.store(float(hp_), std::memory_order_relaxed);
  }
private:
  static constexpr int kWheels = 96, kCell = 16;
  static int wheel(int key, int bar) { static const int st[9] = {-12, 7, 0, 12, 19, 24, 28, 31, 36}; int w = key - 24 + st[bar] - 12 + 12; while (w >= 91) w -= 12; while (w < 0) w += 12; return w; } // past either end the wheels fold back an octave, as on the real one
  void lift() { for (auto& d : down_) d = 0; held_ = 0; pedal_ = false; dirty_ = true; }
  void handle(const Event& e) {
    if (e.kind == Event::On && e.v > 0) { if (!held_) percAt_ = 1; auto& d = down_[e.num & 127]; if (!(d & 1)) ++held_; d = 1; click_ = std::min(.5f, click_ + .13f); dirty_ = true; } else if (e.kind == Event::Off || (e.kind == Event::On && e.v <= 0)) { auto& d = down_[e.num & 127]; if (d & 1) { --held_; d = pedal_ ? 2 : 0; if (!d) click_ = std::min(.5f, click_ + .05f); dirty_ = true; } }
    else if (e.kind == Event::AllOff || (e.kind == Event::CC && (e.num == 120 || e.num == 123))) lift(); else if (e.kind == Event::CC && e.num == 1) { wheelWas_ = wheel_; wheelAt_ = e.frame; wheel_ = e.v; } else if (e.kind == Event::CC && e.num == 64) { bool p = e.v >= .5f; if (pedal_ && !p) for (auto& d : down_) if (d == 2) { d = 0; dirty_ = true; } pedal_ = p; }
  }
  void aim() { // the level every wheel should have for the keys that are down
    dirty_ = false; std::memset(to_, 0, sizeof to_); std::memset(pc_, 0, sizeof pc_); int cnt = 0, pb = choice(Perc); float g[9]; for (int k = 0; k < 9; ++k) g[k] = bar_[k].v < .05f ? 0 : std::exp2((bar_[k].v - 8) * .5f); for (int k = 0; k < 128; ++k) if (down_[k]) { ++cnt; for (int j = 0; j < 9; ++j) if (g[j] > 0) { int w = wheel(k, j); to_[w] += g[j]; } if (pb) pc_[wheel(k, pb == 1 ? 3 : 4)] += 1; }
    float s = .11f, lk = get(Leak) * .01f * .012f * (cnt ? 1.f : 0.f); alignas(32) float c[kWheels]; std::memcpy(c, to_, sizeof c); for (int k = 0; k < kWheels; ++k) { float near = 0; for (int d : {-24, -12, -1, 1, 12, 24}) if (k + d >= 0 && k + d < kWheels) near += c[k + d]; to_[k] = (c[k] + near * lk) * s; pc_[k] *= s * get(PercLoud) * .015f; } }
  float clickLevel() { ckK_ = SvfK::make(float(std::min(.4, 3000 / rate_)), .7f); clickFall_ = std::exp(-1.f / float(rate_ * .0012)); return get(Click) * .01f; }
  void wheels(float* x, float* pc, int n) {
    float pg = percAt_; for (int k = 0; k < kWheels; k += 8) { F8 ph = _mm256_load_ps(ph_ + k), d = _mm256_load_ps(inc_ + k), a = _mm256_load_ps(lvl_ + k), s = _mm256_load_ps(step_ + k), p = _mm256_load_ps(pc_ + k) * f8(pg), one = f8(1), any = _mm256_or_ps(_mm256_or_ps(a, s), p); if (_mm256_testz_si256(_mm256_castps_si256(any), _mm256_castps_si256(any))) { ph = ph + d * f8(float(n)); _mm256_store_ps(ph_ + k, ph - floor8(ph)); continue; }
      for (int i = 0; i < n; ++i) { ph = ph + d; ph = ph - _mm256_and_ps(ge(ph, one), one); a = a + s; F8 w = fastSin(ph); x[i] += sum8(w * a); if (pg > 0) pc[i] += sum8(w * p); } _mm256_store_ps(ph_ + k, ph); _mm256_store_ps(lvl_ + k, a); }
  }
  double rate_ = 48000; alignas(32) float ph_[kWheels]{}, inc_[kWheels]{}, lvl_[kWheels]{}, to_[kWheels]{}, step_[kWheels]{}, pc_[kWheels]{}; uint8_t down_[128]{}; int held_ = 0, cell_ = 0, wheelAt_ = -1; bool pedal_ = false, dirty_ = true, fresh_ = true; float wheel_ = -1, wheelWas_ = -1, percAt_ = 0, click_ = 0, clickFall_ = .9f; Over over_; Line vib_, horn_, drum_; const Sinc<8>* s_ = nullptr; Svf fx_[6], cl_; SvfK xo_, xo2_, hf_, ckK_; Ramp sprd_, bar_[9], vol_, drv_, xf_, vmix_, vdep_; double hp_ = 0, dp_ = 0, vp_ = 0; float hs_ = -1, ds_ = -1; JumpWatch jump_; Rng rng_; std::atomic<float> hShow_{0};
};
REGISTER_PROC(Organ)
static std::vector<Preset> organPresets() {
  auto x = [](const char* n, std::vector<std::string> t, const char* bars, std::map<std::string, float> p) { for (int k = 0; k < 9; ++k) p["d" + std::to_string(k + 1)] = float(bars[k] - '0'); return Preset{n, std::move(t), std::move(p), {}}; };
  return {x("Three bars", {"init", "jazz"}, "888000000", {}), x("Percussive jazz", {"jazz", "short"}, "888000000", {{"perc", 2}, {"percfast", 220}, {"vibrato", 6}}), x("All out", {"rock", "loud"}, "888888888", {{"drive", 18}, {"rotor", 2}}), x("Gospel shout", {"gospel", "bright"}, "888000008", {{"rotor", 2}, {"vibrato", 6}, {"drive", 9}}), x("Whistle top", {"soft"}, "800000568", {{"vibrato", 4}, {"rotor", 1}}), x("Dark chapel", {"soft", "church"}, "846300000", {{"rotor", 0}, {"cabinet", 30}, {"click", 5}}), x("Reggae bubble", {"short", "bright"}, "808000008", {{"perc", 1}, {"percfast", 150}, {"click", 80}}), x("Growling rock", {"rock", "harsh"}, "868400000", {{"drive", 26}, {"rotor", 2}, {"leak", 60}})};
}
REGISTER_PRESETS("keys.organ", organPresets)
} // namespace daw::inst
