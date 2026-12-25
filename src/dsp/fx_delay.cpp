// Delay (sync, ping-pong, filters in the loop) and Tape echo (four playback heads, wow, flutter and saturation).
#include "dsp/fx_fdn.h"
#include "dsp/presets.h"
namespace daw {
using namespace fxu;
// Straight up to three quarters, then bends and never passes 1.2: keeps a loop with more than 100% feedback from running away.
static inline float tame(float x) { float a = std::fabs(x); if (a <= .75f) return x; float y = .75f + .45f * fastTanh((a - .75f) * (1 / .45f)); return x < 0 ? -y : y; }
class Delay final : public Fx {
public:
  enum { Sync, TimeL, TimeR, DivL, DivR, Link, Glide, Feedback, PingPong, LowCut, HighCut, ModDepth, ModRate, Width, Duck, Mix };
  static const ProcInfo& describe() {
    static const ProcInfo i{"delay", "Delay", "Space and time", Kind::Effect, {
      {"sync", "Follow tempo", "", 0, 1, 1, Scale::Toggle, {}, "Time"}, {"timel", "Time", "ms", 1, 4000, 375, Scale::Log, {}, "Time"}, {"timer", "Right time", "ms", 1, 4000, 500, Scale::Log, {}, "Time"}, {"divl", "Note", "", 0, kDivs - 1, Div8d, Scale::Choice, divNames(), "Time"}, {"divr", "Right note", "", 0, kDivs - 1, Div4, Scale::Choice, divNames(), "Time"}, {"link", "Same time both sides", "", 0, 1, 1, Scale::Toggle, {}, "Time"}, {"glide", "Bend pitch when time changes", "", 0, 1, 0, Scale::Toggle, {}, "Time"},
      {"feedback", "Feedback", "%", 0, 110, 35, Scale::Linear, {}, "Loop"}, {"pingpong", "Ping-pong", "", 0, 1, 0, Scale::Toggle, {}, "Loop"}, {"lowcut", "Low cut", "Hz", 10, 2000, 80, Scale::Log, {}, "Loop"}, {"highcut", "High cut", "Hz", 300, 20000, 9000, Scale::Log, {}, "Loop"}, {"moddepth", "Wobble", "ms", 0, 10, 0, Scale::Linear, {}, "Loop"}, {"modrate", "Wobble speed", "Hz", .05f, 10, .6f, Scale::Log, {}, "Loop"},
      {"width", "Width", "%", 0, 150, 100, Scale::Linear, {}, "Output"}, {"duck", "Duck under the dry sound", "dB", 0, 24, 0, Scale::Linear, {}, "Output"}, {"mix", "Mix", "%", 0, 100, 25, Scale::Linear, {}, "Output"}},
      false, "Repeats the sound in time with the song or at a set time. Filters inside the loop make each repeat darker or thinner than the last."};
    return i;
  }
  Delay() : Fx(describe()) {}
  void prepare(double rate, int ch) override { base(rate); most_ = int(rate * 16.2); for (int c = 0; c < std::min(ch, kMaxCh); ++c) l_[c].prepare(most_); s_ = &sinc8(); fade_ = std::max(1, int(rate * .05)); pp_.prepare(rate, 30); clear(); }
  double tail() const override { float f = get(Feedback) * .01f, t = 4; return f >= .98f ? 60 : std::min(60.0, double(t * (1 + (f > 0 ? -6.9f / std::log(f) : 0)))); }
  void clear() override { for (auto& l : l_) l.clear(); for (int c = 0; c < kMaxCh; ++c) { lo_[c] = {}; hi_[c] = {}; h_[c] = {}; } lfo_.reset(); env_ = 0; }
  void process(Block& b) override {
    bool first = pull(); int ch = std::min(b.channels, kMaxCh); auto& t = transport(b); bool sync = on(Sync), glide = on(Glide);
    for (int s = 0; s < 2; ++s) { int k = s && !on(Link); double sec = sync ? divSeconds(choice(k ? DivR : DivL), t) : double(get(k ? TimeR : TimeL)) * .001; float d = float(std::clamp(sec * rate_, 8.0, double(most_))); if (first) { h_[s].jump(d); } else h_[s].want = d; }
    pp_.set(on(PingPong)); if (first) pp_.jump(on(PingPong)); float gk = 1 - std::exp(-1.f / float(rate_ * .12)), up = 1 - std::exp(-1.f / float(rate_ * .005)), dn = 1 - std::exp(-1.f / float(rate_ * .2));
    float hg = Pole::gain(r(LowCut).skip(b.frames) / float(rate_)); SvfK lk = SvfK::make(std::min(.46f, r(HighCut).skip(b.frames) / float(rate_)), .6f);
    for (int i = 0; i < b.frames; ++i) {
      float fb = r(Feedback).next() * .01f, m = r(Mix).next() * .01f, md = r(ModDepth).next() * float(rate_ * .001), mr = r(ModRate).next(), w = r(Width).next() * .01f, pp = pp_.next(), dk = r(Duck).next(); lfo_.step(mr / rate_);
      float x[kMaxCh], y[kMaxCh], p = 0; for (int s = 0; s < 2; ++s) h_[s].step(glide, gk, fade_);
      for (int c = 0; c < ch; ++c) { x[c] = finite(b.ch[c][i]); p = std::max(p, std::fabs(x[c])); y[c] = hi_[c].low(lo_[c].high(h_[c & 1].read(l_[c], *s_, md > 0 ? md * (1 + lfo_.at(Sine, .25 * (c & 1))) * .5f : 0.f), hg), lk); }
      env_ += (p - env_) * (p > env_ ? up : dn); float dg = dk > 0 ? fastDbToGain(-dk * std::min(1.f, env_ * 4)) : 1;
      for (int c = 0; c < ch; ++c) { int o = (c ^ 1) < ch ? c ^ 1 : c; float in = x[c], back = y[c]; if (pp > 0 && o != c) { float mono = .5f * (x[c] + x[o]); in = lerp(in, c & 1 ? 0.f : mono * 1.4142f, pp); back = lerp(back, y[o], pp); } l_[c].push(tame(in + back * fb)); }
      for (int c = 0; c < ch; ++c) { int o = (c ^ 1) < ch ? c ^ 1 : c; float mid = .5f * (y[c] + y[o]), v = mid + (y[c] - mid) * w; b.ch[c][i] = x[c] * (1 - m) + v * m * dg; }
    }
  }
private:
  struct Head { // where the echo is read. A new time either crossfades in or glides there like a tape changing speed
    float cur = 100, next = 100, want = 100; int at = 0; float x = 0; void jump(float d) { cur = next = want = std::round(d); at = 0; }
    void step(bool glide, float k, int fade) { if (glide && !at) { cur += (want - cur) * k * .4f; if (std::fabs(want - cur) < .01f) cur = std::round(want); next = cur; return; } if (!at && std::fabs(want - cur) >= .75f) { next = std::round(want); at = 1; } if (at) { x = float(at) / float(fade); x = x * x * (3 - 2 * x); if (++at > fade) { cur = next; at = 0; } } }
    static float tap(const Line& l, const Sinc<8>& s, float d) { int n = int(d); return float(n) == d ? l.at(n) : l.sincAt(s, d); }
    float read(const Line& l, const Sinc<8>& s, float off) const { float a = tap(l, s, cur + off); return at ? lerp(a, tap(l, s, next + off), x) : a; }
  };
  int most_ = 0, fade_ = 1; Line l_[kMaxCh]; Head h_[kMaxCh]; Pole lo_[kMaxCh]; Svf hi_[kMaxCh]; const Sinc<8>* s_ = nullptr; Lfo lfo_; Ramp pp_; float env_ = 0;
};
REGISTER_PROC(Delay)
static std::vector<Preset> delayPresets() {
  return {{"Dotted eighth", {"tempo", "guitar"}, {{"divl", Div8d}, {"feedback", 38}, {"mix", 28}}, {}}, {"Slap", {"short", "voice"}, {{"sync", 0}, {"timel", 95}, {"feedback", 5}, {"highcut", 6000}, {"mix", 25}}, {}}, {"Ping-pong quarters", {"tempo", "wide"}, {{"divl", Div4}, {"pingpong", 1}, {"feedback", 50}, {"mix", 30}}, {}}, {"Uneven pair", {"tempo", "wide"}, {{"link", 0}, {"divl", Div8d}, {"divr", Div8}, {"feedback", 40}, {"mix", 30}}, {}},
    {"Telephone repeats", {"lo-fi", "voice"}, {{"divl", Div4}, {"feedback", 55}, {"lowcut", 600}, {"highcut", 2600}, {"mix", 35}}, {}}, {"Dub loop", {"dark", "long"}, {{"divl", Div4d}, {"feedback", 88}, {"lowcut", 160}, {"highcut", 2400}, {"moddepth", 1.5f}, {"glide", 1}, {"mix", 40}}, {}}, {"Doubler", {"short", "wide", "voice"}, {{"sync", 0}, {"link", 0}, {"timel", 17}, {"timer", 27}, {"feedback", 0}, {"moddepth", 1.2f}, {"modrate", .4f}, {"mix", 45}}, {}}, {"Out of the way", {"ducking", "voice"}, {{"divl", Div4}, {"feedback", 45}, {"duck", 15}, {"mix", 40}}, {}}};
}
REGISTER_PRESETS("delay", delayPresets)

class Tape final : public Fx {
public:
  enum { Sync, Time, Division, Feedback, Drive, Age, Wow, Flutter, Hiss, LowCut, H1, P1 = H1 + 4, W1 = P1 + 4, Mix = W1 + 4 };
  static const ProcInfo& describe() {
    static const ProcInfo i = [] { ProcInfo p{"tape", "Tape echo", "Space and time", Kind::Effect, {
        {"sync", "Follow tempo", "", 0, 1, 0, Scale::Toggle, {}, "Tape"}, {"time", "Time of the last head", "ms", 40, 4000, 560, Scale::Log, {}, "Tape"}, {"div", "Note", "", 0, kDivs - 1, Div2, Scale::Choice, divNames(), "Tape"}, {"feedback", "Feedback", "%", 0, 110, 40, Scale::Linear, {}, "Tape"}, {"drive", "Drive", "dB", 0, 24, 6, Scale::Linear, {}, "Tape"}, {"age", "Worn tape", "%", 0, 100, 40, Scale::Linear, {}, "Tape"}, {"wow", "Wow", "%", 0, 100, 25, Scale::Linear, {}, "Tape"}, {"flutter", "Flutter", "%", 0, 100, 20, Scale::Linear, {}, "Tape"}, {"hiss", "Hiss", "dB", -96, -30, -96, Scale::Db, {}, "Tape"}, {"lowcut", "Low cut", "Hz", 10, 1000, 60, Scale::Log, {}, "Tape"}},
        false, "An echo on a loop of tape with four playback heads. Every head has its own place, level and side. Changing the time bends the pitch, as moving tape does."};
      static const float lv[4] = {-96, -6, -96, 0}, pn[4] = {-40, 40, -20, 0}, ps[4] = {25, 50, 75, 100}; auto add = [&](const char* id, const char* nm, const char* u, float a, float z, const float* d, Scale s) { for (int k = 0; k < 4; ++k) p.params.push_back({id + std::to_string(k + 1), "Head " + std::to_string(k + 1) + " " + nm, u, a, z, d[k], s, {}, "Heads"}); };
      add("level", "level", "dB", -96, 6, lv, Scale::Db); add("pan", "side", "%", -100, 100, pn, Scale::Linear); add("place", "place", "%", 5, 100, ps, Scale::Linear); p.params.push_back({"mix", "Mix", "%", 0, 100, 30, Scale::Linear, {}, "Output"}); return p; }(); return i;
  }
  Tape() : Fx(describe(), 30) {}
  void prepare(double rate, int ch) override { base(rate); most_ = int(rate * 16.4); for (int c = 0; c < std::min(ch, kMaxCh); ++c) l_[c].prepare(most_); s_ = &sinc8(); k_ = float(1 - std::exp(-1 / (rate * .11))); hump_ = SvfK::make(float(75 / rate), .9f); clear(); }
  double tail() const override { float f = get(Feedback) * .01f; return f >= .95f ? 60 : 4 + (f > 0 ? std::min(56.0, 4 * -6.9 / std::log(f)) : 0); }
  void clear() override { for (auto& l : l_) l.clear(); for (int c = 0; c < kMaxCh; ++c) { a_[c] = {}; b_[c] = {}; d_[c] = {}; lo_[c] = {}; pre_[c] = {}; hum_[c] = {}; rng_[c].s = 0x12345u + uint32_t(c) * 7717u; } wow_.reset(); fl_.reset(); fl2_.reset(.3); }
  void process(Block& b) override {
    bool first = pull(); int ch = std::min(b.channels, kMaxCh); auto& t = transport(b); float want = float(std::clamp((on(Sync) ? divSeconds(choice(Division), t) : double(get(Time)) * .001) * rate_, 100.0, double(most_ - 4000))); if (first) for (int h = 0; h < 4; ++h) head_[h] = want * get(W1 + h) * .01f;
    float age = r(Age).skip(b.frames) * .01f, hc = Pole::gain(std::min(.45f, float((17000 - 13500 * age) / rate_))), lc = Pole::gain(r(LowCut).skip(b.frames) / float(rate_)), em = Pole::gain(float(3200 / rate_)), dc = DcCut::coef(rate_);
    for (int i = 0; i < b.frames; ++i) {
      float fb = r(Feedback).next() * .01f, dr = fastDbToGain(r(Drive).next()), wo = r(Wow).next() * .01f, fu = r(Flutter).next() * .01f, m = r(Mix).next() * .01f, hs = r(Hiss).next(); hs = hs <= -95.9f ? 0 : fastDbToGain(hs); wow_.step(.55 / rate_); fl_.step(6.3 / rate_); fl2_.step(10.7 / rate_);
      float bend = float(rate_) * (.0022f * wo * wo * (1 + wow_.at(Sine) * .7f + wow_.at(Drift, .5) * .3f) + .00016f * fu * (2 + fl_.at(Sine) + .6f * fl2_.at(Sine))); // seconds of tape between heads, as it slips
      float lv[4], pn[4], ps[4]; bool use[4]; for (int h = 0; h < 4; ++h) { float d = r(H1 + h).next(); use[h] = d > -95.9f; lv[h] = use[h] ? fastDbToGain(d) : 0; pn[h] = r(P1 + h).next() * .01f; ps[h] = r(W1 + h).next() * .01f; head_[h] += std::clamp((want * ps[h] - head_[h]) * k_, -1.5f, .8f); } // a head never moves faster than tape could
      float x[kMaxCh], out[kMaxCh]{}, back[kMaxCh]{};
      for (int c = 0; c < ch; ++c) { x[c] = finite(b.ch[c][i]); for (int h = 0; h < 4; ++h) if (use[h]) { float v = l_[c].sincAt(*s_, head_[h] + bend * (.4f + .6f * ps[h]) + 6) * lv[h], side = c & 1 ? pn[h] : -pn[h]; back[c] += v; out[c] += v * (ch < 2 ? 1.f : std::min(1.f, 1 + side)); } }
      for (int c = 0; c < ch; ++c) { // record head: highs are pushed into the tape and pulled back after, so loud highs soften first
        float v = d_[c].tick(lo_[c].high(x[c] + back[c] * fb, lc), dc) + rng_[c].bipolar() * hs, lowp = pre_[c].low(v, em), hot = (v + .7f * (v - lowp)) * dr; hot = hot / std::sqrt(1 + hot * hot) / dr; float l2 = b_[c].low(hot, em / (1 + .7f * (1 - em))); v = l2 + (hot - l2) * (1 / 1.7f);
        v = a_[c].low(v, hc); v += .18f * age * hum_[c].band(v, hump_); l_[c].push(tame(finite(v))); b.ch[c][i] = x[c] * (1 - m) + out[c] * m; }
    }
  }
private:
  int most_ = 0; Line l_[kMaxCh]; const Sinc<8>* s_ = nullptr; float head_[4]{}, k_ = .001f; Pole a_[kMaxCh], b_[kMaxCh], lo_[kMaxCh], pre_[kMaxCh]; DcCut d_[kMaxCh]; Svf hum_[kMaxCh]; SvfK hump_; Rng rng_[kMaxCh]; Lfo wow_, fl_, fl2_;
};
REGISTER_PROC(Tape)
static std::vector<Preset> tapePresets() {
  auto heads = [](float a, float b, float c, float d) { return std::map<std::string, float>{{"level1", a}, {"level2", b}, {"level3", c}, {"level4", d}}; }; auto with = [](std::map<std::string, float> a, std::map<std::string, float> b) { a.insert(b.begin(), b.end()); return a; };
  return {{"Three heads", {"tempo", "music"}, with(heads(-3, -6, -96, 0), {{"feedback", 35}}), {}}, {"Single clean head", {"voice"}, with(heads(-96, -96, -96, 0), {{"time", 320}, {"age", 15}, {"drive", 2}, {"wow", 10}, {"feedback", 20}}), {}}, {"Worn out loop", {"lo-fi", "dark"}, with(heads(-96, -3, -96, 0), {{"age", 95}, {"wow", 80}, {"flutter", 70}, {"hiss", -58}, {"drive", 12}, {"feedback", 60}, {"mix", 45}}), {}}, {"Rockabilly slap", {"short", "guitar"}, with(heads(-96, -96, -96, 0), {{"time", 115}, {"feedback", 8}, {"drive", 8}, {"mix", 30}}), {}},
    {"Synced swing", {"tempo"}, with(heads(-96, -96, 0, -3), {{"sync", 1}, {"div", Div4}, {"place3", 66.7f}, {"feedback", 42}}), {}}, {"Self-oscillating", {"long", "sound design"}, with(heads(-6, -96, -4, 0), {{"feedback", 104}, {"drive", 14}, {"age", 60}, {"mix", 50}}), {}}, {"Head cluster", {"texture", "wide"}, with(heads(0, 0, 0, 0), {{"place1", 71}, {"place2", 80}, {"place3", 89}, {"pan1", -90}, {"pan2", 90}, {"pan3", -45}, {"time", 380}, {"feedback", 30}, {"wow", 45}}), {}}};
}
REGISTER_PRESETS("tape", tapePresets)
} // namespace daw
