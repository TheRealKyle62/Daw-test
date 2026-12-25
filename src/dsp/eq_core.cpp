#include "dsp/eq_core.h"
namespace daw {
using namespace dsp;
int designEqBand(const EqBand& b, double rate, SvfCoef out[4]) {
  const double f = b.freq / rate;
  switch (b.type) {
  case EqType::Bell: out[0] = designFilter(FilterShape::Bell, f, b.q, b.gain); return 1;
  case EqType::LowShelf: out[0] = designFilter(FilterShape::LowShelf, f, b.q, b.gain); return 1;
  case EqType::HighShelf: out[0] = designFilter(FilterShape::HighShelf, f, b.q, b.gain); return 1;
  case EqType::Notch: out[0] = designFilter(FilterShape::Notch, f, b.q); return 1;
  case EqType::BandPass: out[0] = designFilter(FilterShape::BandPass, f, b.q); return 1;
  case EqType::Tilt: { out[0] = designFilter(FilterShape::HighShelf, f, b.q * 0.5, b.gain); float g = fastDbToGain(-0.5f * b.gain); out[0].m0 *= g; out[0].m1 *= g; out[0].m2 *= g; return 1; } // half up on one side, half down on the other
  case EqType::LowCut: case EqType::HighCut: {
    double q[8]; int n = butterworth(eqOrder[b.slope], q); bool low = b.type == EqType::LowCut; if (q[0] > 0 && n) { int top = 0; for (int i = 1; i < n; ++i) if (q[i] > q[top]) top = i; q[top] *= b.q / 0.70710678; } // resonance goes to the sharpest section
    for (int i = 0; i < n; ++i) out[i] = q[i] > 0 ? designFilter(low ? FilterShape::HighPass : FilterShape::LowPass, f, q[i]) : designFilter(low ? FilterShape::HighPass1 : FilterShape::LowPass1, f, 1); return n; }
  }
  return 0;
}
double eqBandDb(const EqBand& b, double f, double rate) { SvfCoef c[4]; int n = designEqBand(b, rate, c); double g = 1; for (int i = 0; i < n; ++i) g *= std::abs(svfResponse(c[i], f / rate)); return 20 * std::log10(std::max(g, 1e-9)); }
double eqBandAnalogDb(const EqBand& b, double f) {
  auto db = [](double g) { return 20 * std::log10(std::max(g, 1e-9)); };
  switch (b.type) {
  case EqType::Bell: return db(analogGain(FilterShape::Bell, f, b.freq, b.q, b.gain)); case EqType::LowShelf: return db(analogGain(FilterShape::LowShelf, f, b.freq, b.q, b.gain)); case EqType::HighShelf: return db(analogGain(FilterShape::HighShelf, f, b.freq, b.q, b.gain));
  case EqType::Notch: return db(analogGain(FilterShape::Notch, f, b.freq, b.q, 0)); case EqType::BandPass: return db(analogGain(FilterShape::BandPass, f, b.freq, b.q, 0)); case EqType::Tilt: return db(analogGain(FilterShape::HighShelf, f, b.freq, b.q * 0.5, b.gain)) - 0.5 * b.gain;
  default: { double q[8], g = 1; int n = butterworth(eqOrder[b.slope], q); bool low = b.type == EqType::LowCut; if (q[0] > 0) { int top = 0; for (int i = 1; i < n; ++i) if (q[i] > q[top]) top = i; q[top] *= b.q / 0.70710678; } for (int i = 0; i < n; ++i) g *= q[i] > 0 ? analogGain(low ? FilterShape::HighPass : FilterShape::LowPass, f, b.freq, q[i], 0) : analogGain(low ? FilterShape::HighPass1 : FilterShape::LowPass1, f, b.freq, 1, 0); return db(g); }
  }
}
void addEqParams(std::vector<ParamInfo>& p, int bands) {
  static const float f[8] = {30, 100, 250, 700, 2000, 5000, 10000, 18000}; static const int t[8] = {3, 1, 0, 0, 0, 0, 2, 4};
  for (int k = 0; k < bands; ++k) {
    std::string n = std::to_string(k + 1), s = "Band " + n; int j = bands == 8 ? k : k + 1;
    p.push_back({"on" + n, "On", "", 0, 1, 0, Scale::Toggle, {}, s}); p.push_back({"type" + n, "Shape", "", 0, 7, float(t[j]), Scale::Choice, {"Bell", "Low shelf", "High shelf", "Low cut", "High cut", "Notch", "Band pass", "Tilt"}, s});
    p.push_back({"freq" + n, "Frequency", "Hz", 10, 30000, f[j], Scale::Log, {}, s}); p.push_back({"gain" + n, "Gain", "dB", -30, 30, 0, Scale::Db, {}, s}); p.push_back({"q" + n, "Q", "", 0.1f, 40, 0.71f, Scale::Log, {}, s});
    p.push_back({"slope" + n, "Slope", "", 0, 5, 1, Scale::Choice, {"6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct"}, s}); p.push_back({"place" + n, "Channels", "", 0, 4, 0, Scale::Choice, {"Stereo", "Left", "Right", "Mid", "Side"}, s});
  }
}
EqBand readEqBand(const Processor& p, int first, int k) { int i = first + k * kEqFields; EqBand b; b.on = p.on(i + EqOn); b.type = EqType(p.choice(i + EqKind)); b.freq = p.get(i + EqFreq); b.gain = p.get(i + EqGain); b.q = p.get(i + EqQ); b.slope = p.choice(i + EqSlope); b.place = EqPlace(p.choice(i + EqWhere)); return b; }

void EqBank::prepare(double rate, int) { rate_ = rate; for (auto& b : b_) { b.f.setTime(.012, rate / kEqCell); b.g.setTime(.012, rate / kEqCell); b.q.setTime(.012, rate / kEqCell); b.wet.setTime(.006, rate / kEqCell); } reset(); }
void EqBank::reset() { for (auto& b : st_) for (auto& s : b) for (auto& g : s) g.reset(); fresh_ = true; at_ = 0; }
void EqBank::set(int k, const EqBand& b) { if (b == b_[k].want) return; b_[k].want = b; b_[k].dirty = true; }
bool EqBank::idle() const { for (auto& b : b_) if (b.live || b.want.on) return false; return true; }
void EqBank::design(Band& b, bool snap) {
  EqBand d = b.have; d.freq = fastExp2(b.f.value()); d.gain = std::clamp(b.g.value() + b.extra, -60.f, 60.f); d.q = fastExp2(b.q.value()); SvfCoef c[4]; b.n = designEqBand(d, rate_, c); b.extraDone = b.extra;
  for (int i = 0; i < b.n; ++i) { if (snap) b.s[i].now = c[i]; b.s[i].to = c[i]; b.s[i].moving = !snap; }
}
void EqBank::cell() { // decides what the next kEqCell samples do
  for (int k = 0; k < kEqBands; ++k) {
    Band& b = b_[k]; for (int i = 0; i < b.n; ++i) { b.s[i].now = b.s[i].to; b.s[i].moving = false; } b.wetFrom = b.wetTo;
    if (!b.live && !b.want.on && !fresh_) { b.dirty = false; continue; }
    auto start = [&] { b.have = b.want; b.f.snap(fastLog2(b.want.freq)); b.g.snap(b.want.gain); b.q.snap(fastLog2(b.want.q)); for (auto& s : st_[k]) for (auto& g : s) g.reset(); design(b, true); };
    if (fresh_) { start(); b.live = b.want.on; b.wet.snap(b.want.on ? 1.f : 0.f); b.wetFrom = b.wetTo = b.wet.value(); b.dirty = false; continue; }
    if (!b.live) { start(); b.live = true; b.wet.snap(0); b.wetFrom = 0; }
    auto differs = [&] { return b.want.type != b.have.type || b.want.place != b.have.place || (b.want.slope != b.have.slope && eqHasSlope(b.have.type)); }; // these fade out, change and fade in
    if (differs() && b.wet.value() == 0) start(); const bool wait = differs(); if (!eqHasSlope(b.have.type)) b.have.slope = b.want.slope;
    b.wet.target(b.want.on && !wait ? 1.f : 0.f); b.wetTo = b.wet.next(); if (b.wetFrom == 0 && b.wetTo == 0 && !b.want.on) { b.live = false; continue; }
    if (!wait) { b.f.target(fastLog2(b.want.freq)); b.g.target(b.want.gain); b.q.target(fastLog2(b.want.q)); }
    if (b.f.moving() || b.g.moving() || b.q.moving() || std::fabs(b.extra - b.extraDone) > 0.01f || (b.extra == 0 && b.extraDone != 0)) { b.f.next(); b.g.next(); b.q.next(); design(b, false); }
  }
  fresh_ = false;
}
namespace {
struct Lane { Svf8Coef c, d; Svf8* s; bool moving; };
inline __m256 gather4(__m256 a, __m256 b, __m256 c, __m256 d) { auto lo = [](__m256 v) { return _mm256_castps256_ps128(v); }; return _mm256_set_m128(_mm_movelh_ps(lo(c), lo(d)), _mm_movelh_ps(lo(a), lo(b))); }
// Four sections in a row for one or two channels, all in one register: section k works one sample behind section k - 1, so every step does useful work
// in all eight lanes. The first and last three steps hold back the lanes that have no sample yet, which makes the result exactly that of one by one.
void four(Lane* const* l, float (*fr)[8], int n) {
  static const Lane none = [] { Lane x; x.c = spread(SvfCoef{}); return x; }(); static thread_local Svf8 junk[4]; const Lane* q[4]; Svf8* st[4]; for (int k = 0; k < 4; ++k) { q[k] = l[k] ? l[k] : &none; st[k] = l[k] ? l[k]->s : &junk[k]; if (!l[k]) st[k]->reset(); }
  auto get = [&](__m256 Svf8Coef::* f) { return gather4(q[0]->c.*f, q[1]->c.*f, q[2]->c.*f, q[3]->c.*f); }; const Svf8Coef c{get(&Svf8Coef::a1), get(&Svf8Coef::a2), get(&Svf8Coef::a3), get(&Svf8Coef::m0), get(&Svf8Coef::m1), get(&Svf8Coef::m2)};
  Svf8 s; s.s1 = gather4(st[0]->s1, st[1]->s1, st[2]->s1, st[3]->s1); s.s2 = gather4(st[0]->s2, st[1]->s2, st[2]->s2, st[3]->s2); __m256 y = _mm256_setzero_ps(); const __m256i up = _mm256_setr_epi32(0, 0, 0, 1, 2, 3, 4, 5);
  auto shift = [&](__m256 in) { return _mm256_blend_ps(_mm256_permutevar8x32_ps(y, up), in, 3); }; auto put = [&](int i) { _mm_storel_pi(reinterpret_cast<__m64*>(fr[i]), _mm256_extractf128_ps(_mm256_permute_ps(y, 0xEE), 1)); };
  auto edge = [&](int i) { alignas(32) int32_t m[8]; for (int k = 0; k < 4; ++k) m[2 * k] = m[2 * k + 1] = i >= k && i < n + k ? -1 : 0; const __m256 mask = _mm256_castsi256_ps(_mm256_load_si256(reinterpret_cast<__m256i*>(m))); const Svf8 old = s; y = s.tick(c, shift(i < n ? _mm256_load_ps(fr[i]) : _mm256_setzero_ps())); s.s1 = _mm256_blendv_ps(old.s1, s.s1, mask); s.s2 = _mm256_blendv_ps(old.s2, s.s2, mask); if (i >= 3) put(i - 3); };
  int i = 0; for (; i < std::min(3, n + 3); ++i) edge(i); for (; i < n; ++i) { y = s.tick(c, shift(_mm256_load_ps(fr[i]))); put(i - 3); } for (; i < n + 3; ++i) edge(i);
  alignas(32) float a[8], b[8]; _mm256_store_ps(a, s.s1); _mm256_store_ps(b, s.s2); for (int k = 0; k < 4; ++k) { st[k]->s1 = _mm256_setr_ps(a[2 * k], a[2 * k + 1], 0, 0, 0, 0, 0, 0); st[k]->s2 = _mm256_setr_ps(b[2 * k], b[2 * k + 1], 0, 0, 0, 0, 0, 0); }
}
}
void EqBank::run(float* const* x, int channels, int from, int n, bool first) {
  if (first) { cell(); at_ = 0; }
  Lane ln[kEqBands * 4]; const int groups = (channels + 7) / 8; bool any = false; for (auto& b : b_) any |= b.live; if (!any) { at_ += n; return; }
  for (int gr = 0; gr < groups; ++gr) {
    const int c0 = gr * 8, nc = std::min(8, channels - c0); alignas(32) float fr[kEqCell][8]; if (nc < 8) std::memset(fr, 0, sizeof fr); for (int c = 0; c < nc; ++c) { const float* s = x[c0 + c] + from; for (int i = 0; i < n; ++i) fr[i][c] = s[i]; }
    auto build = [&](bool ms) { // the wet amount and the channel choice are folded into the mixing gains: out = in + wet * (filtered - in)
      int m = 0; for (int k = 0; k < kEqBands; ++k) {
        Band& b = b_[k]; bool isMs = b.have.place == EqPlace::Mid || b.have.place == EqPlace::Side; if (!b.live || isMs != ms || (gr && b.have.place != EqPlace::Stereo)) continue; if (ms && channels < 2) { if (b.have.place == EqPlace::Side) continue; }
        alignas(32) float w0[8], w1[8]; const int lane = b.have.place == EqPlace::Left || b.have.place == EqPlace::Mid ? 0 : 1; for (int c = 0; c < 8; ++c) { bool in = b.have.place == EqPlace::Stereo || c == lane; w0[c] = in ? b.wetFrom : 0; w1[c] = in ? b.wetTo : 0; } if (b.have.place == EqPlace::Right && channels < 2) continue;
        for (int i = 0; i < b.n; ++i) { // with several sections in a row a partial wet is spread over them, which still starts and ends at the right place
          auto make = [](const SvfCoef& c, const float* w) { Svf8Coef o = spread(c); __m256 v = _mm256_load_ps(w), one = _mm256_set1_ps(1); o.m0 = _mm256_fmadd_ps(v, _mm256_sub_ps(o.m0, one), one); o.m1 = _mm256_mul_ps(o.m1, v); o.m2 = _mm256_mul_ps(o.m2, v); return o; };
          Lane& l = ln[m++]; l.s = &st_[k][i][gr]; l.c = make(b.s[i].now, w0); l.moving = b.s[i].moving || b.wetFrom != b.wetTo; if (l.moving) { Svf8Coef t = make(b.s[i].to, w1); const __m256 q = _mm256_set1_ps(1.f / kEqCell); auto df = [&](__m256 a, __m256 z) { return _mm256_mul_ps(_mm256_sub_ps(z, a), q); }; l.d = {df(l.c.a1, t.a1), df(l.c.a2, t.a2), df(l.c.a3, t.a3), df(l.c.m0, t.m0), df(l.c.m1, t.m1), df(l.c.m2, t.m2)}; }
        }
      }
      for (int a = 0; a < m;) {
        if (ln[a].moving) { Lane& l = ln[a++]; Svf8 s = *l.s; for (int i = 0; i < n; ++i) { const __m256 t = _mm256_set1_ps(float(at_ + i + 1)); auto at = [&](__m256 c, __m256 d) { return _mm256_fmadd_ps(d, t, c); }; Svf8Coef c{at(l.c.a1, l.d.a1), at(l.c.a2, l.d.a2), at(l.c.a3, l.d.a3), at(l.c.m0, l.d.m0), at(l.c.m1, l.d.m1), at(l.c.m2, l.d.m2)}; _mm256_store_ps(fr[i], s.tick(c, _mm256_load_ps(fr[i]))); } *l.s = s; continue; }
        int z = a; while (z < m && !ln[z].moving) ++z; // still sections go sample by sample through the whole row: the processor overlaps them
        if (channels <= 2) for (; z - a >= 2; a = std::min(a + 4, z)) { Lane* l[4]; for (int j = 0; j < 4; ++j) l[j] = a + j < z ? &ln[a + j] : nullptr; four(l, fr, n); }
        if (a >= z) continue; Svf8 s[kEqBands * 4]; for (int j = a; j < z; ++j) s[j] = *ln[j].s; for (int i = 0; i < n; ++i) { __m256 v = _mm256_load_ps(fr[i]); for (int j = a; j < z; ++j) v = s[j].tick(ln[j].c, v); _mm256_store_ps(fr[i], v); } for (int j = a; j < z; ++j) *ln[j].s = s[j]; a = z;
      }
      return m > 0;
    };
    build(false); if (gr == 0 && channels >= 2) {
      bool ms = false; for (auto& b : b_) ms |= b.live && (b.have.place == EqPlace::Mid || b.have.place == EqPlace::Side);
      if (ms) { for (int i = 0; i < n; ++i) { float l = fr[i][0], r = fr[i][1]; fr[i][0] = .5f * (l + r); fr[i][1] = .5f * (l - r); } build(true); for (int i = 0; i < n; ++i) { float m = fr[i][0], s = fr[i][1]; fr[i][0] = m + s; fr[i][1] = m - s; } }
    } else if (gr == 0) build(true);
    for (int c = 0; c < nc; ++c) { float* d = x[c0 + c] + from; for (int i = 0; i < n; ++i) d[i] = fr[i][c]; }
  }
  at_ += n;
}
} // namespace daw
namespace daw {
void EqListen::run(float* const* x, int channels, int n) {
  if (!w_.moving() && w_.value() == 0) return;
  for (int i = 0; i < n; ++i) {
    float w = w_.next(), f = std::min(dsp::fastExp2(f_.next()) / float(rate_), .49f); auto k = dsp::spread(low_ ? dsp::svfLow(f, .71f) : high_ ? dsp::svfHigh(f, .71f) : dsp::svfBand(f, q_));
    for (int g = 0; g * 8 < channels; ++g) { alignas(32) float t[8]{}; int nc = std::min(8, channels - g * 8); for (int c = 0; c < nc; ++c) t[c] = x[g * 8 + c][i]; __m256 v = _mm256_load_ps(t); v = _mm256_add_ps(v, _mm256_mul_ps(_mm256_set1_ps(w), _mm256_sub_ps(s_[g].tick(k, v), v))); _mm256_store_ps(t, v); for (int c = 0; c < nc; ++c) x[g * 8 + c][i] = t[c]; }
  }
}
} // namespace daw
