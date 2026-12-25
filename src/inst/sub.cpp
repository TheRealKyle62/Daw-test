// Subtractive synth. Three oscillators whose jumps and corners are rounded by a cubic B-spline (run at twice the rate), up to seven
// detuned copies, hard sync, frequency modulation and noise. Filters, envelopes and the modulation list come from Synth.
#include "inst/synth.h"
namespace daw::inst {
namespace {
enum { Osc = kCommon, Unison = Osc + 18, Detune, Spread, Sync, Fm, NoiseLevel, NoiseTone, FreePhase };
enum { OWave, OOct, OSemi, OFine, OLevel, OPw };
inline F8 frac8(F8 x) { return x - floor8(x); }
// How far the rounded step is from the hard one, a samples away on either side.
inline F8 near8(F8 a) { F8 b = max8(f8(2) - a, zero8()), b2 = b * b; return sel(lt(a, f8(1)), fma(a * a * a, fma(a, f8(-.125f), f8(1.f / 3)), fma(a, f8(-2.f / 3), f8(.5f))), b2 * b2 * f8(1.f / 24)); }
inline F8 corner8(F8 a) { F8 b = max8(f8(2) - a, zero8()), b2 = b * b, a2 = a * a; return sel(lt(a, f8(1)), f8(.2333333333f) + a * f8(-.5f) + a2 * f8(1.f / 3) + a2 * a2 * fma(a, f8(.025f), f8(-1.f / 12)), b2 * b2 * b * f8(1.f / 120)); } // the same for a change of slope
inline F8 saw(F8 p, F8 inv) { F8 q = f8(1) - p, first = lt(p, q), n = near8(min8(p, q) * inv); return fma(p, f8(2), f8(-1)) + f8(2) * sel(first, n, zero8() - n); }
template <int W> inline F8 wave(F8 p, F8 dt, F8 inv, F8 pw) {
  if constexpr (W == 0) return saw(p, inv); else if constexpr (W == 1) return (saw(p, inv) - saw(frac8(p + f8(1) - pw), inv)); else if constexpr (W == 2) { F8 h = abs8(p - f8(.5f)), t = fma(h, f8(4), f8(-1)), k = f8(8) * dt; return t + k * (corner8(h * inv) - corner8((f8(.5f) - h) * inv)); } else return fastSin(p);
}
template <int W> inline F8 plain(F8 p, F8 pw) { if constexpr (W == 0) return fma(p, f8(2), f8(-1)); else if constexpr (W == 1) return sel(lt(p, pw), f8(2) * pw - f8(2), f8(2) * pw); else if constexpr (W == 2) return fma(abs8(p - f8(.5f)), f8(4), f8(-1)); else return fastSin(p); }
}
class SubSynth final : public Synth {
public:
  static const ProcInfo& describe() {
    static const ProcInfo i = [] { ProcInfo p{"synth.sub", "Subtractive synth", "Instruments", Kind::Instrument, commonParams({"Osc 1 pitch", "Osc 2 pitch", "Osc 3 pitch", "Osc 1 level", "Osc 2 level", "Osc 3 level", "Noise level", "Osc 1 shape", "Osc 2 shape", "Osc 2 into 1", "Detune"}), false, "Three oscillators, a filter and envelopes: basses, leads, pads and effects. Works with expressive keyboards that bend each note on its own."};
      for (int k = 1; k <= 3; ++k) { std::string o = "o" + std::to_string(k), s = "Oscillator " + std::to_string(k); p.params.push_back({o + "wave", "Wave", "", 0, 3, k == 3 ? 3.f : 0.f, Scale::Choice, {"Saw", "Pulse", "Triangle", "Sine"}, s}); p.params.push_back({o + "oct", "Octave", "", -4, 4, k == 3 ? -1.f : 0.f, Scale::Int, {}, s}); p.params.push_back({o + "semi", "Semitones", "st", -12, 12, 0, Scale::Int, {}, s}); p.params.push_back({o + "fine", "Fine", "ct", -100, 100, k == 2 ? 7.f : 0.f, Scale::Linear, {}, s}); p.params.push_back({o + "level", "Level", "%", 0, 100, k == 1 ? 80.f : 0.f, Scale::Linear, {}, s}); p.params.push_back({o + "pw", "Shape", "%", 3, 97, 50, Scale::Linear, {}, s}); }
      for (auto& x : std::vector<ParamInfo>{{"unison", "Copies", "", 1, 7, 1, Scale::Int, {}, "Copies"}, {"detune", "Detune", "%", 0, 100, 20, Scale::Linear, {}, "Copies"}, {"spread", "Spread", "%", 0, 100, 60, Scale::Linear, {}, "Copies"}, {"sync", "Osc 1 restarts with osc 2", "", 0, 1, 0, Scale::Toggle, {}, "Oscillator 1"}, {"fm", "Osc 2 bends osc 1", "%", 0, 100, 0, Scale::Linear, {}, "Oscillator 1"}, {"noise", "Noise", "%", 0, 100, 0, Scale::Linear, {}, "Noise"}, {"noisetone", "Noise tone", "Hz", 100, 20000, 20000, Scale::Log, {}, "Noise"}, {"free", "Free-running phase", "", 0, 1, 1, Scale::Toggle, {}, "Voice"}}) p.params.push_back(x);
      return p; }(); return i;
  }
  SubSynth() : Synth(describe(), true) {}
  void reset() override { for (auto& g : g_) g = G{}; Synth::reset(); for (int g = 0; g < kGroups; ++g) g_[g].seed = _mm256_setr_epi32(1 + g, 77 + g, 991 + g, 3331 + g, 15 + 8 * g, 6001 + g, 70001 + g, 45 + g) * _mm256_set1_epi32(0x01000193); }
protected:
  struct G { F8 ph[3][7]{}, natural[7]{}, jumpH[7]{}, eq[2][2]{}, nlp{}, inv[3][7]{}; Glider dt[3], gl[3][7], gr[3][7], pw[3], fm, nz; I8 seed{}; F8 ratio[7]{}; };
  bool hard(int k) const override { return k == FType || k == Sync || (k >= Osc && k < Unison && (k - Osc) % 6 == OWave); }
  void begin(int s) override { auto& g = g_[s / 8]; int k = s % 8; auto put = [&](F8& v, float x) { reinterpret_cast<float*>(&v)[k] = x; }; bool fr = on(FreePhase); for (int o = 0; o < 3; ++o) for (int u = 0; u < 7; ++u) put(g.ph[o][u], fr || u ? .5f + .4999f * rng_.bipolar() : 0.f); for (int u = 0; u < 7; ++u) { reinterpret_cast<uint32_t*>(&g.natural[u])[k] = 0; put(g.jumpH[u], 0); } for (auto& a : g.eq) for (auto& x : a) put(x, 0); put(g.nlp, 0); }
  void control(int gi, F8 m, F8 inv, bool start, float) override {
    auto& g = g_[gi]; auto& d = mod_[gi]; int U = pick(Unison); F8 det = clamp8(f8(p(Detune) * .01f) + d[DstDetune], 0, 1); det = det * det * f8(.6f / 12); // up to 60 cents either way, finer near the bottom
    for (int u = 0; u < 7; ++u) { float x = U > 1 ? (float(u) - float(U - 1) * .5f) / (float(U - 1) * .5f) : 0; if (u >= U) x = 0; g.ratio[u] = sel(m, fastExp2(det * f8(x)), g.ratio[u]); }
    float sp = p(Spread) * .01f; for (int o = 0; o < 3; ++o) {
      int b = Osc + 6 * o; F8 dt = min8(hz(pitch_[gi] + d[DstP1 + o] * f8(24) + f8(float(choice(b + OOct) * 12 + choice(b + OSemi)) + p(b + OFine) * .01f)), f8(.23f)); g.dt[o].to(dt, m, inv, start); int n = o < 2 ? U : 1; F8 lv = clamp8(f8(p(b + OLevel) * .01f) + d[DstL1 + o], 0, 1) * f8(.36f / std::sqrt(float(n)));
      for (int u = 0; u < 7; ++u) { float x = n > 1 ? (float(u) - float(n - 1) * .5f) / (float(n - 1) * .5f) * sp : 0; F8 q = u < n ? lv : zero8(); g.gl[o][u].to(q * f8(std::min(1.f, 1 - x)), m, inv, start); g.gr[o][u].to(q * f8(std::min(1.f, 1 + x)), m, inv, start); g.inv[o][u] = sel(m, f8(1) / (o < 2 ? dt * g.ratio[u] : dt), g.inv[o][u]); }
      F8 w = f8(p(b + OPw) * .01f); if (o < 2) w = w + d[DstS1 + o] * f8(.5f); g.pw[o].to(clamp8(w, .03f, .97f), m, inv, start);
    }
    g.fm.to(clamp8(f8(p(Fm) * .01f) + d[DstFm], 0, 1) * f8(4), m, inv, start); g.nz.to(clamp8(f8(p(NoiseLevel) * .01f) + d[DstNoise], 0, 1) * f8(.3f), m, inv, start);
  }
  static bool silent(const Glider& a, const Glider& b) { F8 s = _mm256_or_ps(_mm256_or_ps(a.v, a.d), _mm256_or_ps(b.v, b.d)); return _mm256_testz_ps(_mm256_cmp_ps(s, zero8(), _CMP_NEQ_UQ), _mm256_cmp_ps(s, zero8(), _CMP_NEQ_UQ)); }
  template <int W> void voices(G& g, int o, int n, F8* l, F8* r, F8* keep) {
    for (int u = 0; u < 7; ++u) {
      Glider dt = g.dt[o], pw = g.pw[o], a = g.gl[o][u], b = g.gr[o][u]; if (silent(a, b) && !(keep && u == 0)) { F8 k = f8(float(n)); g.ph[o][u] = frac8(g.ph[o][u] + dt.v * k * g.ratio[u]); continue; }
      F8 ph = g.ph[o][u], inv = g.inv[o][u], rt = g.ratio[u], one = f8(1); if (o == 2) rt = one;
      for (int i = 0; i < n; ++i) { F8 d = dt.next() * rt; ph = ph + d; ph = ph - _mm256_and_ps(ge(ph, one), one); F8 y = wave<W>(ph, d, inv, pw.next()); if (keep && u == 0) { keep[i] = y; mp_[i] = ph; md_[i] = d; } l[i] = fma(y, a.next(), l[i]); r[i] = fma(y, b.next(), r[i]); }
      g.ph[o][u] = ph; g.gl[o][u] = a; g.gr[o][u] = b;
    }
  }
  // Oscillator 1 when oscillator 2 bends or restarts it. The restart is a jump of any height, rounded on both sides like the others.
  template <int W> void bent(G& g, int n, F8* l, F8* r, const F8* by, bool sync) {
    for (int u = 0; u < 7; ++u) {
      Glider dt = g.dt[0], pw = g.pw[0], a = g.gl[0][u], b = g.gr[0][u], fm = g.fm; if (silent(a, b)) continue; F8 ph = g.ph[0][u], nat = g.natural[u], H = g.jumpH[u], one = f8(1), two = f8(2);
      for (int i = 0; i < n; ++i) {
        F8 w = pw.next(), d = clamp8(dt.next() * g.ratio[u] * max8(fma(fm.next(), by[i], one), zero8()), 1e-6f, .23f), inv = one / d, y; ph = ph + d; F8 wrap = ge(ph, one); ph = ph - _mm256_and_ps(wrap, one);
        if (!sync) y = wave<W>(ph, d, inv, w);
        else {
          nat = _mm256_or_ps(nat, wrap); F8 mi = one / md_[i], since = mp_[i] * mi, until = (one - mp_[i]) * mi, hit = lt(since, one); // the other oscillator went round within this sample
          F8 was = frac8(ph - since * d); H = sel(hit, plain<W>(zero8(), w) - plain<W>(was, w), H); ph = sel(hit, since * d, ph); nat = _mm256_andnot_ps(hit, nat);
          y = plain<W>(ph, w); F8 t1 = ph * inv, t2 = (one - ph) * inv, own = _mm256_sub_ps(_mm256_and_ps(near8(t1), nat), _mm256_and_ps(near8(t2), lt(t2, until)));
          if constexpr (W == 0) y = y + two * own; if constexpr (W == 1) { F8 e = ph - w, e1 = e * inv, late = _mm256_and_ps(ge(e, zero8()), near8(e1)), early = _mm256_and_ps(_mm256_and_ps(lt(e, zero8()), lt(zero8() - e1, until)), near8(zero8() - e1)); y = y + two * own + two * (early - late); }
          F8 soon = plain<W>(zero8(), w) - plain<W>(frac8(ph + until * d), w); y = y + _mm256_and_ps(lt(until, two), soon * near8(until)) - _mm256_and_ps(lt(since, two), H * near8(since));
        }
        l[i] = fma(y, a.next(), l[i]); r[i] = fma(y, b.next(), r[i]);
      }
      g.ph[0][u] = ph; g.natural[u] = nat; g.jumpH[u] = H; g.gl[0][u] = a; g.gr[0][u] = b;
    }
  }
  void run(G& g, int o, int n, F8* l, F8* r, F8* keep) { switch (pick(Osc + 6 * o + OWave)) { case 0: voices<0>(g, o, n, l, r, keep); break; case 1: voices<1>(g, o, n, l, r, keep); break; case 2: voices<2>(g, o, n, l, r, keep); break; default: voices<3>(g, o, n, l, r, keep); } }
  void osc(int gi, int n, F8* l, F8* r) override {
    auto& g = g_[gi]; for (int i = 0; i < n; ++i) l[i] = r[i] = zero8(); bool sync = pick(Sync), fm = !silent(g.fm, g.fm); F8 by[kSpan];
    run(g, 1, n, l, r, sync || fm ? by : nullptr); if (sync || fm) switch (pick(int(Osc) + int(OWave))) { case 0: bent<0>(g, n, l, r, by, sync); break; case 1: bent<1>(g, n, l, r, by, sync); break; case 2: bent<2>(g, n, l, r, by, sync); break; default: bent<3>(g, n, l, r, by, sync); } else run(g, 0, n, l, r, nullptr);
    run(g, 2, n, l, r, nullptr); for (int o = 0; o < 3; ++o) { F8 k = f8(float(n)); g.dt[o].v = g.dt[o].v + g.dt[o].d * k; g.pw[o].v = g.pw[o].v + g.pw[o].d * k; } g.fm.v = g.fm.v + g.fm.d * f8(float(n));
    if (inner_ < 100000) { const F8 e = f8(-.226f), c = f8(1.452f); for (int s = 0; s < 2; ++s) { F8 *x = s ? r : l, a = g.eq[s][0], b = g.eq[s][1]; for (int i = 0; i < n; ++i) { F8 v = x[i]; x[i] = c * a + e * (v + b); b = a; a = v; } g.eq[s][0] = a; g.eq[s][1] = b; } } // gives back the top the rounding takes
    if (!silent(g.nz, g.nz)) { Glider a = g.nz; F8 z = g.nlp, k = f8(Pole::gain(std::min(.45f, p(NoiseTone) / inner_))); I8 s = g.seed; for (int i = 0; i < n; ++i) { s = _mm256_xor_si256(s, _mm256_slli_epi32(s, 13)); s = _mm256_xor_si256(s, _mm256_srli_epi32(s, 17)); s = _mm256_xor_si256(s, _mm256_slli_epi32(s, 5)); F8 x = _mm256_cvtepi32_ps(s) * f8(4.65661287e-10f), t = (x - z) * k, y = t + z; z = y + t; y = y * a.next(); l[i] = l[i] + y; r[i] = r[i] + y; } g.nz = a; g.nlp = z; g.seed = s; }
  }
private:
  G g_[kGroups]; F8 mp_[kSpan], md_[kSpan];
};
REGISTER_PROC(SubSynth)
static std::vector<Preset> subPresets() {
  using M = std::vector<Mod>; auto x = [](const char* n, std::vector<std::string> t, std::map<std::string, float> q, M m = {}) { return Preset{n, std::move(t), patch(std::move(q), m), {}}; };
  return {
    x("Start here", {"init"}, {}),
    x("Round sub bass", {"bass", "deep"}, {{"o1wave", 3}, {"o1oct", -1}, {"o2wave", 2}, {"o2oct", -1}, {"o2level", 25}, {"cutoff", 900}, {"mode", 2}, {"glide", 40}, {"ampr", 90}}),
    x("Analogue bass", {"bass", "warm"}, {{"o1oct", -1}, {"o2wave", 1}, {"o2oct", -1}, {"o2level", 60}, {"o3level", 50}, {"o3oct", -2}, {"cutoff", 240}, {"res", 25}, {"fenv", 3.2f}, {"fila", 1}, {"fild", 260}, {"fils", 10}, {"fdrive", 8}, {"mode", 1}, {"ampr", 80}}),
    x("Acid line", {"bass", "sequence", "bright"}, {{"o1oct", -1}, {"cutoff", 320}, {"res", 82}, {"fenv", 3.6f}, {"fila", .5f}, {"fild", 190}, {"fils", 0}, {"fdrive", 14}, {"mode", 2}, {"glide", 45}, {"amps", 90}, {"ampr", 40}, {"velo", 40}}, M{{SrcVelocity, DstCutoff, 20}}),
    x("Reese", {"bass", "dark", "wide"}, {{"o1oct", -1}, {"o2oct", -1}, {"o2level", 80}, {"unison", 3}, {"detune", 34}, {"spread", 30}, {"cutoff", 700}, {"res", 20}, {"fdrive", 12}, {"lfo2rate", .18f}, {"mode", 2}}, M{{SrcLfo2, DstCutoff, 9}}),
    x("Growl bass", {"bass", "sound design"}, {{"o1wave", 1}, {"o1oct", -1}, {"o2wave", 0}, {"o2oct", 0}, {"fm", 45}, {"o2level", 20}, {"filter", 2}, {"cutoff", 600}, {"res", 55}, {"fdrive", 18}, {"lfo1rate", 5}, {"lfo1sync", 1}, {"lfo1div", Div8t}, {"mode", 1}}, M{{SrcLfo1, DstCutoff, 22}, {SrcLfo1, DstFm, 30}}),
    x("Plucked bass", {"bass", "short"}, {{"o1wave", 1}, {"o1pw", 30}, {"o1oct", -1}, {"cutoff", 200}, {"fenv", 4}, {"fild", 130}, {"fils", 0}, {"ampd", 500}, {"amps", 0}, {"ampr", 100}}),
    x("Super saw", {"lead", "wide", "bright"}, {{"o2level", 70}, {"o2oct", 1}, {"unison", 7}, {"detune", 45}, {"spread", 90}, {"cutoff", 14000}, {"ampr", 350}, {"hp", 120}}),
    x("Solo lead", {"lead", "warm"}, {{"o2wave", 1}, {"o2level", 55}, {"o2fine", 6}, {"cutoff", 2200}, {"res", 30}, {"fenv", 1.5f}, {"mode", 2}, {"glide", 70}, {"lfo1rate", 5.4f}, {"lfo1fade", 500}}, M{{SrcLfo1, DstPitch, 1.2f}, {SrcWheel, DstCutoff, 25}}),
    x("Sync scream", {"lead", "harsh"}, {{"sync", 1}, {"o1semi", 7}, {"o1oct", 1}, {"o2level", 0}, {"envd", 700}, {"cutoff", 9000}, {"fdrive", 10}, {"mode", 1}, {"glide", 30}}, M{{SrcEnv3, DstP1, 60}, {SrcWheel, DstP1, 40}}),
    x("Square whistle", {"lead", "simple", "game"}, {{"o1wave", 1}, {"cutoff", 6000}, {"lfo1rate", 6}, {"lfo1fade", 250}, {"mode", 2}, {"glide", 25}}, M{{SrcLfo1, DstPitch, 1}}),
    x("Warm pad", {"pad", "warm"}, {{"o2level", 70}, {"unison", 4}, {"detune", 22}, {"spread", 80}, {"cutoff", 900}, {"fenv", 1.2f}, {"fila", 1500}, {"fild", 3000}, {"fils", 60}, {"ampa", 700}, {"ampr", 1800}, {"amps", 90}}),
    x("Glass pad", {"pad", "bright"}, {{"o1wave", 2}, {"o2wave", 3}, {"o2oct", 1}, {"o2level", 60}, {"unison", 5}, {"detune", 18}, {"spread", 100}, {"cutoff", 7000}, {"ampa", 450}, {"ampr", 2500}, {"noise", 4}, {"noisetone", 9000}, {"hp", 250}}),
    x("Slow sweep pad", {"pad", "moving"}, {{"o2wave", 1}, {"o2level", 60}, {"unison", 5}, {"spread", 90}, {"cutoff", 500}, {"res", 45}, {"lfo2rate", .07f}, {"lfo2restart", 0}, {"ampa", 1200}, {"ampr", 3000}}, M{{SrcLfo2, DstCutoff, 24}, {SrcLfo1, DstS2, 10}}),
    x("Dark drone", {"pad", "dark", "sound design"}, {{"o1oct", -2}, {"o2oct", -2}, {"o2semi", 7}, {"o2level", 60}, {"o3level", 60}, {"o3oct", -3}, {"unison", 6}, {"detune", 55}, {"cutoff", 260}, {"res", 35}, {"fdrive", 16}, {"lfo2wave", fxu::Drift}, {"lfo2rate", .25f}, {"ampa", 2500}, {"ampr", 5000}, {"noise", 6}, {"noisetone", 500}}, M{{SrcLfo2, DstCutoff, 14}, {SrcLfo2, DstDetune, 25}}),
    x("Choir-like", {"pad", "voice"}, {{"o1wave", 1}, {"o1pw", 22}, {"unison", 6}, {"detune", 26}, {"filter", 2}, {"cutoff", 900}, {"res", 18}, {"ftrack", 10}, {"ampa", 350}, {"ampr", 900}, {"lfo1rate", 5}, {"lfo1fade", 600}}, M{{SrcLfo1, DstPitch, .8f}, {SrcLfo2, DstS1, 20}}),
    x("Synth strings", {"strings"}, {{"o2level", 80}, {"o2oct", 1}, {"unison", 6}, {"detune", 30}, {"spread", 100}, {"cutoff", 4200}, {"ampa", 160}, {"ampr", 700}, {"hp", 180}, {"velo", 30}}),
    x("Brass section", {"brass"}, {{"o2level", 80}, {"unison", 3}, {"detune", 18}, {"cutoff", 500}, {"res", 12}, {"fenv", 3}, {"fila", 70}, {"fild", 500}, {"fils", 55}, {"ampa", 25}, {"ampr", 180}, {"fdrive", 6}}, M{{SrcVelocity, DstCutoff, 14}}),
    x("Hollow reed", {"wind", "soft"}, {{"o1wave", 1}, {"o2wave", 3}, {"o2level", 30}, {"cutoff", 1800}, {"ampa", 45}, {"ampr", 160}, {"noise", 3}, {"lfo1rate", 5.2f}, {"lfo1fade", 400}, {"mode", 2}, {"glide", 30}}, M{{SrcLfo1, DstLevel, 12}, {SrcPressure, DstCutoff, 20}}),
    x("Bell tone", {"keys", "bright"}, {{"o1wave", 3}, {"o2wave", 3}, {"o2oct", 1}, {"o2semi", 7}, {"o2fine", 2}, {"o2level", 25}, {"fm", 30}, {"ampd", 2600}, {"amps", 0}, {"ampr", 1500}, {"envd", 900}, {"cutoff", 16000}}, M{{SrcEnv3, DstFm, 25}, {SrcVelocity, DstFm, 15}}),
    x("Soft keys", {"keys", "warm"}, {{"o1wave", 2}, {"o2wave", 3}, {"o2level", 45}, {"cutoff", 1500}, {"fenv", 1.5f}, {"fild", 600}, {"fils", 0}, {"ampd", 1800}, {"amps", 20}, {"ampr", 300}}, M{{SrcVelocity, DstCutoff, 15}}),
    x("Stab", {"keys", "dance", "short"}, {{"o2level", 80}, {"o2semi", 7}, {"o3wave", 0}, {"o3oct", 1}, {"o3level", 40}, {"unison", 4}, {"detune", 24}, {"cutoff", 1100}, {"fenv", 3}, {"fild", 180}, {"fils", 0}, {"ampd", 350}, {"amps", 0}, {"ampr", 150}, {"res", 25}}),
    x("Pluck", {"keys", "short", "sequence"}, {{"o2wave", 1}, {"o2level", 50}, {"cutoff", 400}, {"fenv", 4.5f}, {"fild", 220}, {"fils", 0}, {"res", 30}, {"ampd", 600}, {"amps", 0}, {"ampr", 300}}),
    x("Tempo pulse", {"sequence", "tempo"}, {{"o2level", 60}, {"unison", 5}, {"spread", 80}, {"cutoff", 3500}, {"lfo1wave", SawDown}, {"lfo1sync", 1}, {"lfo1div", Div8}, {"lfo1restart", 0}, {"ampr", 200}}, M{{SrcLfo1, DstLevel, 95}, {SrcLfo1, DstCutoff, 15}}),
    x("Sample and hold", {"sequence", "tempo", "robot"}, {{"o1wave", 1}, {"cutoff", 900}, {"res", 70}, {"lfo1wave", Steps}, {"lfo1sync", 1}, {"lfo1div", Div16}, {"lfo1restart", 0}}, M{{SrcLfo1, DstCutoff, 30}}),
    x("Wind", {"noise", "ambience", "sound design"}, {{"o1level", 0}, {"noise", 90}, {"filter", 2}, {"cutoff", 700}, {"res", 60}, {"ftrack", 100}, {"lfo2wave", fxu::Drift}, {"lfo2rate", .6f}, {"ampa", 1500}, {"ampr", 2500}}, M{{SrcLfo2, DstCutoff, 15}, {SrcLfo2, DstLevel, 35}}),
    x("Riser", {"effect", "sound design"}, {{"unison", 7}, {"detune", 60}, {"spread", 100}, {"noise", 40}, {"cutoff", 300}, {"res", 40}, {"fenv", 6}, {"fila", 7000}, {"fils", 100}, {"enva", 7000}, {"envs", 100}, {"ampa", 4000}, {"amps", 100}, {"ampr", 400}}, M{{SrcEnv3, DstPitch, 100}}),
    x("Laser", {"effect", "game", "short"}, {{"o1wave", 0}, {"envd", 220}, {"enva", .4f}, {"cutoff", 12000}, {"ampd", 300}, {"amps", 0}, {"ampr", 60}, {"fm", 20}, {"o2oct", 1}}, M{{SrcEnv3, DstPitch, 100}, {SrcEnv3, DstCutoff, 20}}),
    x("Alarm", {"effect", "game"}, {{"o1wave", 1}, {"lfo1wave", Square}, {"lfo1rate", 2.2f}, {"cutoff", 5000}, {"amps", 100}, {"ampr", 30}}, M{{SrcLfo1, DstPitch, 10}}),
    x("Computer chatter", {"effect", "robot", "game"}, {{"o1wave", 3}, {"o2wave", 1}, {"fm", 25}, {"lfo1wave", Steps}, {"lfo1rate", 14}, {"lfo2wave", Steps}, {"lfo2rate", 9}, {"cutoff", 9000}}, M{{SrcLfo1, DstPitch, 90}, {SrcLfo2, DstFm, 50}, {SrcLfo2, DstLevel, 60}}),
    x("Expressive strings", {"expression", "strings", "lead"}, {{"mpe", 1}, {"o2level", 60}, {"unison", 2}, {"detune", 14}, {"cutoff", 700}, {"ampa", 40}, {"amps", 100}, {"ampr", 250}, {"velo", 20}}, M{{SrcPressure, DstCutoff, 45}, {SrcPressure, DstLevel, 40}, {SrcSlide, DstS1, 40}})};
}
REGISTER_PRESETS("synth.sub", subPresets)
} // namespace daw::inst
