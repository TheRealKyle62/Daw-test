// FM synth: six sine operators at twice the rate, 24 ways to connect them, an envelope each.
// How far one operator may bend another is held back near the top of the range, so the side tones stop short of folding.
#include "inst/synth.h"
namespace daw::inst {
namespace {
const char* const kAlgo[] = {"6>5>4>3>2>1", "2>1 6>5>4>3", "3>2>1 6>5>4", "4>3>2>1 6>5", "2>1 4>3 6>5", "2>1 3>1 6>5>4", "2>1 4>3 5>3 6>5", "3>2>1 5>4 6>4", "2>1 3>1 4>1 6>5", "6>5>1 4>3>2", "6>1 6>2 6>3 5>4", "2>1 6>3 6>4 6>5", "3>2>1 6>4 6>5", "2>1 4>3 6>5>3", "4>3>1 6>5>1 2>1", "6>5>4>1 3>2", "6>1 6>2 6>3 6>4 6>5", "2>1 3 4 5 6", "4>3 6>5 1 2", "6>5>4 1 2 3", "3>1 4>1 5>2 6>2", "6>5 1 2 3 4", "5>4>3 6 1 2", "1 2 3 4 5 6"};
constexpr int kAlgos = int(std::size(kAlgo)); struct Wiring { uint8_t from[6]{}; uint8_t heard = 63; }; // from[k]: operators that bend k
const Wiring& wiring(int a) { static const auto w = [] { std::array<Wiring, kAlgos> o; for (int k = 0; k < kAlgos; ++k) for (const char* c = kAlgo[k]; *c; ++c) if (c[0] == '>') { int m = c[-1] - '1', t = c[1] - '1'; o[size_t(k)].from[t] |= uint8_t(1 << m); o[size_t(k)].heard &= uint8_t(~(1 << m)); } return o; }(); return w[size_t(std::clamp(a, 0, kAlgos - 1))]; }
const std::vector<std::string>& names() { static const std::vector<std::string> v{"", "", "", "Op 1 level", "Op 2 level", "Op 3 level", "Op 4 level", "Op 5 level", "Op 6 level", "All bending", "Feedback"}; return v; }
}
class FmSynth final : public Synth {
public:
  enum { Algo = kCommon, Feedback, Bend, O1, kPer = 9 }; enum { Level, Ratio, Fine, Fixed, VelTo, A, D, S, R };
  static const ProcInfo& describe() {
    static const ProcInfo i = [] { ProcInfo p{"synth.fm", "FM synth", "Instruments", Kind::Instrument, commonParams(names()), false, "Six sine waves that bend one another: bells, electric pianos, basses, metal. \"3>2>1\" means operator 3 bends 2, which bends 1. Operators at the end of a chain are the ones you hear."};
      for (auto& x : p.params) { if (x.id == "filter") x.def = 6; if (x.id == "amps") x.def = 100; if (x.id == "ampr") x.def = 1500; }
      p.params.push_back({"algo", "Connections", "", 0, kAlgos - 1, 4, Scale::Choice, std::vector<std::string>(kAlgo, kAlgo + kAlgos), "Operators"}); p.params.push_back({"feedback", "Feedback on 6", "%", 0, 100, 0, Scale::Linear, {}, "Operators"}); p.params.push_back({"bendall", "Bending", "%", 0, 200, 100, Scale::Linear, {}, "Operators"});
      for (int k = 1; k <= 6; ++k) { std::string o = "op" + std::to_string(k), s = "Operator " + std::to_string(k); for (auto& x : std::vector<ParamInfo>{{o + "level", "Level", "%", 0, 100, k == 1 ? 90.f : k == 2 ? 35.f : 0.f, Scale::Linear, {}, s}, {o + "ratio", "Ratio", "x", .125f, 32, 1, Scale::Log, {}, s}, {o + "fine", "Fine", "ct", -100, 100, 0, Scale::Linear, {}, s}, {o + "fixed", "Ignore keys (ratio x 100 Hz)", "", 0, 1, 0, Scale::Toggle, {}, s}, {o + "vel", "Velocity", "%", 0, 100, k == 1 ? 0.f : 40.f, Scale::Linear, {}, s}, {o + "a", "Attack", "ms", .4f, 10000, 1, Scale::Log, {}, s}, {o + "d", "Decay", "ms", 1, 20000, 1200, Scale::Log, {}, s}, {o + "s", "Sustain", "%", 0, 100, k == 1 ? 40.f : 20.f, Scale::Linear, {}, s}, {o + "r", "Release", "ms", 2, 20000, 400, Scale::Log, {}, s}}) p.params.push_back(x); }
      return p; }(); return i;
  }
  FmSynth() : Synth(describe(), true, &names()) {}
  void reset() override { for (auto& g : g_) g = G{}; for (auto& s : e_) for (auto& e : s) e = {}; Synth::reset(); }
protected:
  struct G { F8 ph[6]{}, fb[2]{}; Glider dt[6], lv[6], f; };
  bool hard(int k) const override { return k == FType || k == Algo; }
  void begin(int s) override { auto& g = g_[s / 8]; for (int o = 0; o < 6; ++o) { reinterpret_cast<float*>(&g.ph[o])[s % 8] = 0; e_[s][o].on(true); } for (auto& f : g.fb) reinterpret_cast<float*>(&f)[s % 8] = 0; }
  void control(int gi, F8 m, F8 inv, bool start, float part) override {
    auto& g = g_[gi]; auto& w = wiring(pick(Algo)); auto& d = mod_[gi]; uint32_t bits = uint32_t(_mm256_movemask_ps(m)); F8 dt[6]; const F8 top = f8(.46f);
    for (int o = 0; o < 6; ++o) { int b = O1 + kPer * o; float r = p(b + Ratio), fine = p(b + Fine) * .01f; dt[o] = on(b + Fixed) ? f8(r * 100 / inner_ * std::exp2(fine / 12)) : hz(pitch_[gi] + f8(fine)) * f8(r); dt[o] = min8(dt[o], f8(.4f)); g.dt[o].to(dt[o], m, inv, start); }
    F8 all = max8(f8(p(Bend) * .01f) * (f8(1) + d[DstFm]), zero8()); static const int to[6] = {DstL1, DstL2, DstL3, DstNoise, DstS1, DstS2};
    for (int o = 0; o < 6; ++o) {
      int b = O1 + kPer * o; EnvK k = EnvK::make(p(b + A) * .001f, p(b + D) * .001f, p(b + S) * .01f, p(b + R) * .001f, cell()); alignas(32) float e[8]{}; float vt = p(b + VelTo) * .01f;
      for (int q = 0; q < 8; ++q) if (bits >> q & 1) { auto& s = slots_[gi * 8 + q]; auto& x = e_[gi * 8 + q][o]; if (s.e[0].st == 3 && x.st < 3) x.off(); if (s.e[0].st == 1 && x.st == 3) x.on(false); e[q] = x.step(k, part) * (1 - vt + vt * s.vel); }
      F8 lv = clamp8(f8(p(b + Level) * .01f) + d[to[o]], 0, 1); bool heard = w.heard >> o & 1; F8 v;
      if (heard) v = lv * _mm256_load_ps(e) * f8(.3f); else { v = lv * lv * _mm256_load_ps(e) * f8(1.9f) * all; F8 room = f8(1e9f); for (int t = 0; t < 6; ++t) if (w.from[t] >> o & 1) room = min8(room, max8((top - dt[t]) / dt[o] - f8(1.5f), zero8()) * f8(1 / kTau)); v = min8(v, room); } // side tones reach about index + 1 times the bending frequency
      g.lv[o].to(v, m, inv, start);
    }
    g.f.to(clamp8(f8(p(Feedback) * .01f) + d[DstDetune], 0, 1) * f8(.16f) * min8(f8(1), max8(f8(.35f) - dt[5] * f8(6), zero8()) * f8(4)), m, inv, start);
  }
  void osc(int gi, int n, F8* l, F8* r) override {
    auto& g = g_[gi]; auto& w = wiring(pick(Algo)); F8 out[6], one = f8(1); int cnt = std::popcount(unsigned(w.heard)); F8 sc = f8(1 / std::sqrt(float(cnt)) * 1.2f);
    for (int i = 0; i < n; ++i) {
      F8 sum = zero8(); for (int o = 5; o >= 0; --o) { F8 ph = g.ph[o] + g.dt[o].next(); ph = ph - _mm256_and_ps(ge(ph, one), one); g.ph[o] = ph; F8 m = zero8(); for (unsigned b = w.from[o]; b; b &= b - 1) m = m + out[std::countr_zero(b)]; if (o == 5) m = m + (g.fb[0] + g.fb[1]) * g.f.next(); F8 y = fastSin(ph + m); if (o == 5) { g.fb[1] = g.fb[0]; g.fb[0] = y; } out[o] = y * g.lv[o].next(); if (w.heard >> o & 1) sum = sum + out[o]; }
      l[i] = r[i] = sum * sc;
    }
  }
private:
  G g_[kGroups]; Env e_[kSlots][6];
};
REGISTER_PROC(FmSynth)
static std::vector<Preset> fmPresets() {
  using P = std::map<std::string, float>; struct O { int n; float level, ratio, a, d, s, r, vel = 40, fine = 0; }; auto x = [](const char* n, std::vector<std::string> t, int algo, std::vector<O> ops, P q = {}, std::vector<Mod> m = {}) { for (int k = 1; k <= 6; ++k) q["op" + std::to_string(k) + "level"] = 0; q["algo"] = float(algo); for (auto& o : ops) { std::string i = "op" + std::to_string(o.n); q[i + "level"] = o.level; q[i + "ratio"] = o.ratio; q[i + "a"] = o.a; q[i + "d"] = o.d; q[i + "s"] = o.s; q[i + "r"] = o.r; q[i + "vel"] = o.vel; q[i + "fine"] = o.fine; } return Preset{n, std::move(t), patch(std::move(q), m, &names()), {}}; };
  return {x("Glass bell", {"keys", "bell"}, 4, {{1, 90, 1, 1, 3500, 0, 2500, 20}, {2, 55, 3.5f, 1, 2600, 0, 2000}, {3, 45, 2, 1, 2200, 0, 1500, 20}, {4, 40, 7.02f, 1, 700, 0, 500}}, {{"ampr", 2500}}), x("Tine piano", {"keys", "electric piano"}, 4, {{1, 95, 1, 1, 3800, 0, 250, 20}, {2, 38, 1, 1, 1800, 0, 250, 70}, {3, 45, 1, 1, 2600, 0, 250, 30, 4}, {4, 32, 14, 1, 260, 0, 100, 80}}, {{"ampr", 300}}), x("Solid bass", {"bass"}, 1, {{1, 100, .5f, 1, 1500, 60, 80, 20}, {2, 52, .5f, 1, 380, 25, 80, 60}, {3, 40, 1, 1, 300, 0, 60}, {4, 40, 2, 1, 120, 0, 60}}, {{"mode", 1}, {"ampr", 100}}),
    x("Soft brass", {"brass"}, 1, {{1, 95, 1, 60, 500, 85, 150, 20}, {2, 45, 1, 110, 700, 60, 150, 50}, {3, 60, 1, 70, 500, 80, 150, 20, 5}, {4, 40, 1, 140, 700, 55, 150}}, {{"feedback", 25}, {"ampr", 200}}), x("Wooden mallet", {"keys", "short", "percussion"}, 4, {{1, 95, 1, 1, 500, 0, 200, 20}, {2, 42, 4, 1, 90, 0, 60, 60}, {3, 35, 10, 1, 60, 0, 40}, {4, 30, 2.4f, 1, 40, 0, 40}}, {{"ampr", 250}}), x("Metal plate", {"sound design", "metal"}, 0, {{1, 90, 1, 1, 6000, 0, 3000}, {2, 60, 1.414f, 1, 5000, 10, 2500}, {3, 45, 2.76f, 1, 3500, 0, 2000}, {4, 35, 5.4f, 1, 1500, 0, 900}}, {{"ampr", 3000}}),
    x("Organ stack", {"organ"}, 23, {{1, 80, .5f, 3, 50, 100, 60, 0}, {2, 90, 1, 3, 50, 100, 60, 0}, {3, 60, 1.5f, 3, 50, 100, 60, 0}, {4, 60, 2, 3, 50, 100, 60, 0}, {5, 35, 3, 3, 50, 100, 60, 0}, {6, 30, 4, 3, 50, 100, 60, 0}}, {{"ampr", 80}, {"velo", 0}}), x("Moving air", {"pad", "ambient"}, 4, {{1, 80, 1, 900, 4000, 80, 2500, 0}, {2, 45, 2, 1800, 4000, 60, 2500, 0}, {3, 70, 1, 1200, 4000, 80, 2500, 0, 9}, {4, 40, 3, 2500, 4000, 50, 2500, 0}, {5, 40, 2, 1500, 4000, 60, 2500, 0, -7}, {6, 35, 5, 3000, 4000, 40, 2500, 0}}, {{"ampa", 600}, {"ampr", 3000}, {"lfo2rate", .15f}}, {{SrcLfo2, DstFm, 35}}), x("Radio tones", {"effect", "robot"}, 0, {{1, 90, 1, 2, 800, 80, 50}, {2, 55, 3.1f, 2, 800, 80, 50}, {3, 45, .25f, 2, 800, 80, 50}}, {{"lfo1wave", Steps}, {"lfo1rate", 9}}, {{SrcLfo1, DstFm, 80}, {SrcLfo1, DstPitch, 30}})};
}
REGISTER_PRESETS("synth.fm", fmPresets)
} // namespace daw::inst
