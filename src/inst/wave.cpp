#include "inst/wave.h"
#include "dsp/common/fft.h"
#include "inst/synth.h"
namespace daw::inst {
TablePtr WaveTable::make(std::vector<std::vector<float>> cy, std::string ref) {
  auto t = std::make_shared<WaveTable>(); if (cy.empty()) return nullptr; if (cy.size() > 256) cy.resize(256); t->ref = std::move(ref); t->frames = int(cy.size()); constexpr int N = 2048; dsp::RealFft f(N); std::vector<float> re(N / 2 + 1), im(N / 2 + 1);
  for (int m = 0; m < kMips; ++m) { t->log2len[m] = m < 2 ? 12 : m == 2 ? 11 : m == 3 ? 10 : 9; t->data_[m].resize(size_t(t->frames) * size_t((1 << t->log2len[m]) + 1)); }
  float pk = 1e-6f; for (auto& c : cy) for (float v : c) pk = std::max(pk, std::fabs(v));
  for (int k = 0; k < t->frames; ++k) { auto& c = cy[size_t(k)]; for (float& v : c) v = fxu::finite(v) / pk; f.forward(c.data(), re.data(), im.data());
    for (int m = 0; m < kMips; ++m) { int L = 1 << t->log2len[m], H = std::min(1023, 1024 >> m); dsp::RealFft g(L); std::vector<float> a(size_t(L / 2 + 1)), b(size_t(L / 2 + 1)); float s = float(L) / N; for (int h = 1; h <= H && h < L / 2; ++h) { a[size_t(h)] = re[size_t(h)] * s; b[size_t(h)] = im[size_t(h)] * s; } float* o = t->data_[m].data() + size_t(k) * size_t(L + 1); std::vector<float> w(static_cast<size_t>(L)); g.inverse(a.data(), b.data(), w.data()); std::copy(w.begin(), w.end(), o); o[L] = o[0]; } }
  t->cycles = std::move(cy); return t;
}
const std::vector<std::string>& builtInTables() { static const std::vector<std::string> v{"Sine to saw", "Pulse width", "Vowels", "Partials one by one", "Stretched metal", "Organ stops", "Folding", "Glass noise", "Two voices"}; return v; }
static TablePtr built(const std::string& n) {
  auto& all = builtInTables(); int id = int(std::find(all.begin(), all.end(), n) - all.begin()); if (id >= int(all.size())) return nullptr; constexpr int F = 32, N = 2048; std::vector<std::vector<float>> c(F, std::vector<float>(N)); dsp::RealFft f(N);
  for (int k = 0; k < F; ++k) { float x = float(k) / (F - 1); std::vector<float> re(N / 2 + 1), im(N / 2 + 1); auto sine = [&](int h, float a, float ph = 0) { if (h < 1 || h >= N / 2) return; im[size_t(h)] -= a * std::cos(ph) * N / 2; re[size_t(h)] += a * std::sin(ph) * N / 2; };
    switch (id) {
    case 0: for (int h = 1; h < 1000; ++h) sine(h, (h == 1 ? 1.f : std::pow(x, 1.f + 14.f * (1 - x) * std::log2(float(h)) / 10)) * (h == 1 ? 1 : x > 0 ? 1.f : 0.f) / float(h)); break;
    case 1: for (int h = 1; h < 1000; ++h) sine(h, 1.2f * std::sin(kPi * float(h) * (.5f - .47f * x)) / float(h)); break;
    case 2: { static const float fm[5][3] = {{730, 1090, 2440}, {530, 1840, 2480}, {270, 2290, 3010}, {570, 840, 2410}, {300, 870, 2240}}; float p = x * 4; int i = std::min(3, int(p)); float q = p - float(i); for (int h = 1; h < 300; ++h) { float hz = float(h) * 130, a = 0; for (int j = 0; j < 3; ++j) { float c0 = fm[i][j] + (fm[i + 1][j] - fm[i][j]) * q, bw = 90 + 50 * float(j), d = (hz - c0) / bw; a += (j ? .45f : 1.f) / (1 + d * d); } sine(h, a * .6f + .02f / float(h), float(h * h) * .7f); } break; }
    case 3: { int h0 = 1 + int(x * 31); for (int h = 1; h <= 64; ++h) { float d = float(h) - float(h0); sine(h, (h == 1 ? .5f : 0) + std::exp(-d * d / (2 + x * 6))); } break; }
    case 4: for (int j = 1; j <= 24; ++j) sine(int(std::lround(float(j) * std::sqrt(1 + x * .9f * float(j * j) * .1f))), 1 / std::pow(float(j), .8f), float(j) * 1.3f); break;
    case 5: { static const int st[9] = {1, 3, 2, 4, 6, 8, 10, 12, 16}; for (int j = 0; j < 9; ++j) sine(st[j], std::clamp(x * 9 - float(j) + 1, 0.f, 1.f) * (j == 0 ? 1.f : .7f)); break; }
    case 6: { auto& v = c[size_t(k)]; for (int i = 0; i < N; ++i) v[size_t(i)] = std::sin(std::sin(kTau * float(i) / N) * (1.2f + 9 * x)); continue; }
    case 7: for (int h = 1; h < 500; ++h) sine(h, (.3f + .7f * std::fabs(hashRandom(uint32_t(h * 7 + 1)) * (1 - x) + hashRandom(uint32_t(h * 7 + 2)) * x)) / std::pow(float(h), .75f), kPi * hashRandom(uint32_t(h))); break;
    default: for (int h = 1; h < 600; ++h) { sine(h, .7f / float(h)); sine(h * 2, .7f / float(h) * x, kPi * x * float(h)); sine(h * 3, .5f / float(h) * std::max(0.f, x * 2 - 1)); } }
    f.inverse(re.data(), im.data(), c[size_t(k)].data()); float p = 1e-6f; for (float v : c[size_t(k)]) p = std::max(p, std::fabs(v)); for (float& v : c[size_t(k)]) v /= p; }
  return WaveTable::make(std::move(c), "wt:" + n);
}
TablePtr loadTable(const std::string& ref, int cycle, std::string* err) {
  static std::mutex m; static std::map<std::string, std::weak_ptr<const WaveTable>> seen; std::string key = ref + "|" + std::to_string(cycle); { std::lock_guard l(m); if (auto t = seen[key].lock()) return t; } TablePtr t;
  if (ref.rfind("wt:", 0) == 0) { t = built(ref.substr(3)); if (!t && err) *err = "This built-in table is not part of this version."; }
  else if (auto p = readSample(ref, nullptr, err)) { int64_t n = p->frames; int64_t size = cycle >= 16 ? cycle : n >= 2048 && n % 2048 == 0 ? 2048 : n <= 8192 ? n : 2048; std::vector<std::vector<float>> c; for (int64_t a = 0; a + size <= n && c.size() < 256; a += size) { std::vector<float> v(2048); for (int i = 0; i < 2048; ++i) { double q = double(i) * double(size) / 2048; int64_t j = int64_t(q); float fr = float(q - double(j)); auto s = [&](int64_t k) { return p->data[(a + ((k % size) + size) % size) * p->channels]; }; float x[4] = {s(j - 1), s(j), s(j + 1), s(j + 2)}; v[size_t(i)] = size == 2048 ? x[1] : cubic(x + 1, fr); } c.push_back(std::move(v)); } t = WaveTable::make(std::move(c), ref); if (!t && err) *err = "The file is too short to hold one cycle."; }
  if (t) { std::lock_guard l(m); seen[key] = t; } return t;
}
namespace { const std::vector<std::string>& names() { static const std::vector<std::string> v{"Osc 1 pitch", "Osc 2 pitch", "", "Osc 1 level", "Osc 2 level", "Sub level", "Noise level", "Osc 1 place", "Osc 2 place", "", "Detune"}; return v; } }
class WaveSynth final : public Synth {
public:
  enum { Osc = kCommon, Unison = Osc + 10, Detune, Spread, SubLevel, NoiseLevel }; enum { OLevel, OPlace, OOct, OSemi, OFine };
  static const ProcInfo& describe() {
    static const ProcInfo i = [] { ProcInfo p{"synth.wave", "Wavetable synth", "Instruments", Kind::Instrument, commonParams(names()), false, "Two oscillators that move through a table of waves. Use the built-in tables or load any audio file as one."};
      for (int k = 1; k <= 2; ++k) { std::string o = "o" + std::to_string(k), s = "Oscillator " + std::to_string(k); for (auto& x : std::vector<ParamInfo>{{o + "level", "Level", "%", 0, 100, k == 1 ? 80.f : 0.f, Scale::Linear, {}, s}, {o + "place", "Place in table", "%", 0, 100, 30, Scale::Linear, {}, s}, {o + "oct", "Octave", "", -4, 4, 0, Scale::Int, {}, s}, {o + "semi", "Semitones", "st", -12, 12, 0, Scale::Int, {}, s}, {o + "fine", "Fine", "ct", -100, 100, 0, Scale::Linear, {}, s}}) p.params.push_back(x); }
      for (auto& x : std::vector<ParamInfo>{{"unison", "Copies", "", 1, 7, 1, Scale::Int, {}, "Copies"}, {"detune", "Detune", "%", 0, 100, 20, Scale::Linear, {}, "Copies"}, {"spread", "Spread", "%", 0, 100, 60, Scale::Linear, {}, "Copies"}, {"sub", "Sine an octave down", "%", 0, 100, 0, Scale::Linear, {}, "Extra"}, {"noise", "Noise", "%", 0, 100, 0, Scale::Linear, {}, "Extra"}}) p.params.push_back(x); return p; }(); return i;
  }
  WaveSynth() : Synth(describe(), true, &names()), box_(std::make_shared<Box>()) { loadState({}); }
  ~WaveSynth() override { delete cur_; delete next_; }
  void reset() override { for (auto& g : g_) g = G{}; Synth::reset(); for (int g = 0; g < kGroups; ++g) g_[g].seed = _mm256_add_epi32(_mm256_setr_epi32(3, 77, 991, 3331, 15, 6001, 70001, 45), _mm256_set1_epi32(g * 7919)); }
  Json saveState() const override { return state_; }
  void loadState(const Json& j) override { // {"t1": {"ref": "wt:Vowels", "cycle": 0}, "t2": {...}}
    state_ = j; auto box = box_; box->waiting.fetch_add(1); background([box, j] { auto b = std::make_unique<Pair>(); std::string bad; const char* k[2] = {"t1", "t2"}; for (int i = 0; i < 2; ++i) { std::string e, r = j[k[i]]["ref"].s("wt:" + builtInTables()[size_t(i)]); b->t[i] = loadTable(r, int(j[k[i]]["cycle"].i()), &e); if (!b->t[i]) { bad += "Oscillator " + std::to_string(i + 1) + ": " + e + "\n"; b->t[i] = loadTable("wt:" + builtInTables()[0]); } } { std::lock_guard l(box->m); box->problem = bad; } box->next.publish(std::move(b)); box->waiting.fetch_sub(1); });
  }
  std::string problem() const { std::lock_guard l(box_->m); return box_->problem; }
  float place(int o) const { return shown_[o].load(std::memory_order_relaxed); }
protected:
  struct Pair { TablePtr t[2]; Pair* retired = nullptr; }; struct Box { Handoff<Pair> next; std::atomic<int> waiting{0}; std::mutex m; std::string problem; };
  struct G { F8 ph[2][7]{}, sph{}, ratio[7]{}; I8 seed{}, mip[2][7]{}; Glider dt[2], gl[2][7], gr[2][7], pos[2], sub, nz; };
  void block(const Transport& t) override { if (t.offline || !cur_) { if (t.offline) while (box_->waiting.load(std::memory_order_acquire) > 0) _mm_pause(); } if (auto* n = box_->next.take()) { box_->next.retire(next_); next_ = n; if (!cur_) { cur_ = next_; next_ = nullptr; } } }
  bool wantsDip() const override { return next_; } void dipped() override { if (next_) { box_->next.retire(cur_); cur_ = next_; next_ = nullptr; } }
  void begin(int s) override { auto& g = g_[s / 8]; int k = s % 8; auto put = [&](F8& v, float x) { reinterpret_cast<float*>(&v)[k] = x; }; for (auto& o : g.ph) for (int u = 0; u < 7; ++u) put(o[u], u ? .5f + .4999f * rng_.bipolar() : 0.f); put(g.sph, 0); }
  void control(int gi, F8 m, F8 inv, bool start, float) override {
    auto& g = g_[gi]; auto& d = mod_[gi]; int U = choice(Unison); F8 det = clamp8(f8(p(Detune) * .01f) + d[DstDetune], 0, 1); det = det * det * f8(.6f / 12); float sp = p(Spread) * .01f, un = 1 / std::sqrt(float(U)); for (int u = 0; u < 7; ++u) { float x = U > 1 && u < U ? (float(u) - float(U - 1) * .5f) / (float(U - 1) * .5f) : 0; g.ratio[u] = sel(m, fastExp2(det * f8(x)), g.ratio[u]); }
    for (int o = 0; o < 2; ++o) { int b = Osc + 5 * o; F8 dt = min8(hz(pitch_[gi] + d[DstP1 + o] * f8(24) + f8(float(choice(b + OOct) * 12 + choice(b + OSemi)) + p(b + OFine) * .01f)), f8(.23f)); g.dt[o].to(dt, m, inv, start); g.pos[o].to(clamp8(f8(p(b + OPlace) * .01f) + d[DstS1 + o], 0, 1), m, inv, start); F8 lv = clamp8(f8(p(b + OLevel) * .01f) + d[DstL1 + o], 0, 1) * f8(.36f * un);
      for (int u = 0; u < 7; ++u) { float x = U > 1 && u < U ? (float(u) - float(U - 1) * .5f) / (float(U - 1) * .5f) * sp : 0; F8 q = u < U ? lv : zero8(); g.gl[o][u].to(q * f8(std::min(1.f, 1 - x)), m, inv, start); g.gr[o][u].to(q * f8(std::min(1.f, 1 + x)), m, inv, start); // the smallest version whose top partial cannot come back under 20 kHz
        F8 h = f8((inner_ - 20000) / inner_) / (dt * g.ratio[u]); I8 e = _mm256_sub_epi32(_mm256_srli_epi32(_mm256_castps_si256(h), 23), _mm256_set1_epi32(127)), mi = _mm256_min_epi32(_mm256_max_epi32(_mm256_sub_epi32(_mm256_set1_epi32(10), e), _mm256_setzero_si256()), _mm256_set1_epi32(WaveTable::kMips - 1)); g.mip[o][u] = _mm256_blendv_epi8(g.mip[o][u], mi, _mm256_castps_si256(m)); } }
    g.sub.to(clamp8(f8(p(SubLevel) * .01f) + d[DstL3], 0, 1) * f8(.4f), m, inv, start); g.nz.to(clamp8(f8(p(NoiseLevel) * .01f) + d[DstNoise], 0, 1) * f8(.3f), m, inv, start);
  }
  static bool silent(const Glider& a) { F8 s = _mm256_or_ps(a.v, a.d); F8 q = _mm256_cmp_ps(s, zero8(), _CMP_NEQ_UQ); return _mm256_testz_ps(q, q); }
  void osc(int gi, int n, F8* l, F8* r) override {
    auto& g = g_[gi]; F8 one = f8(1); for (int i = 0; i < n; ++i) l[i] = r[i] = zero8(); if (cur_) for (int o = 0; o < 2; ++o) {
      auto& t = *cur_->t[o]; const float* base = t.at(0); for (int u = 0; u < 7; ++u) {
        Glider a = g.gl[o][u], b = g.gr[o][u], dt = g.dt[o], ps = g.pos[o]; if (silent(a) && silent(b)) continue; F8 ph = g.ph[o][u], rt = g.ratio[u]; alignas(32) int32_t mi[8], off[8], len[8]; _mm256_store_si256(reinterpret_cast<I8*>(mi), g.mip[o][u]); for (int k = 0; k < 8; ++k) { off[k] = int32_t(t.at(mi[k]) - base); len[k] = 1 << t.log2len[mi[k]]; }
        const I8 of = _mm256_load_si256(reinterpret_cast<I8*>(off)), ln = _mm256_load_si256(reinterpret_cast<I8*>(len)), st1 = _mm256_add_epi32(ln, _mm256_set1_epi32(1)), top = _mm256_set1_epi32(t.frames - 1); const F8 lf = _mm256_cvtepi32_ps(ln), fr = f8(float(t.frames - 1));
        for (int i = 0; i < n; ++i) { ph = ph + dt.next() * rt; ph = ph - _mm256_and_ps(ge(ph, one), one); F8 x = ph * lf; I8 xi = _mm256_cvttps_epi32(x); xi = _mm256_min_epi32(xi, _mm256_sub_epi32(ln, _mm256_set1_epi32(1))); x = x - _mm256_cvtepi32_ps(xi); F8 q = ps.next() * fr; I8 fi = _mm256_cvttps_epi32(q); q = q - _mm256_cvtepi32_ps(fi); I8 f2 = _mm256_min_epi32(_mm256_add_epi32(fi, _mm256_set1_epi32(1)), top); xi = _mm256_add_epi32(xi, of); I8 i1 = _mm256_add_epi32(xi, _mm256_mullo_epi32(fi, st1)), i2 = _mm256_add_epi32(xi, _mm256_mullo_epi32(f2, st1));
          F8 y0 = _mm256_i32gather_ps(base, i1, 4), y1 = _mm256_i32gather_ps(base + 1, i1, 4), z0 = _mm256_i32gather_ps(base, i2, 4), z1 = _mm256_i32gather_ps(base + 1, i2, 4); y0 = fma(y1 - y0, x, y0); z0 = fma(z1 - z0, x, z0); F8 y = fma(z0 - y0, q, y0); l[i] = fma(y, a.next(), l[i]); r[i] = fma(y, b.next(), r[i]); }
        g.ph[o][u] = ph; g.gl[o][u] = a; g.gr[o][u] = b; }
    }
    if (!silent(g.sub)) { Glider dt = g.dt[0]; F8 ph = g.sph; for (int i = 0; i < n; ++i) { ph = ph + dt.next() * f8(.5f); ph = ph - _mm256_and_ps(ge(ph, one), one); F8 y = fastSin(ph) * g.sub.next(); l[i] = l[i] + y; r[i] = r[i] + y; } g.sph = ph; }
    if (!silent(g.nz)) { I8 s = g.seed; for (int i = 0; i < n; ++i) { s = _mm256_xor_si256(s, _mm256_slli_epi32(s, 13)); s = _mm256_xor_si256(s, _mm256_srli_epi32(s, 17)); s = _mm256_xor_si256(s, _mm256_slli_epi32(s, 5)); F8 y = _mm256_cvtepi32_ps(s) * f8(4.65661287e-10f) * g.nz.next(); l[i] = l[i] + y; r[i] = r[i] + y; } g.seed = s; }
    F8 k = f8(float(n)); for (int o = 0; o < 2; ++o) { g.dt[o].v = g.dt[o].v + g.dt[o].d * k; g.pos[o].v = g.pos[o].v + g.pos[o].d * k; }
    for (int s = 0; s < 8; ++s) if (slots_[gi * 8 + s].on && slots_[gi * 8 + s].age >= newestAge_) { newestAge_ = slots_[gi * 8 + s].age; for (int o = 0; o < 2; ++o) shown_[o].store(reinterpret_cast<float*>(&g.pos[o].v)[s], std::memory_order_relaxed); }
  }
private:
  G g_[kGroups]; std::shared_ptr<Box> box_; Json state_; Pair *cur_ = nullptr, *next_ = nullptr; uint32_t newestAge_ = 0; std::atomic<float> shown_[2]{};
};
REGISTER_PROC(WaveSynth)
static std::vector<Preset> wavePresets() {
  auto st = [](const char* a, const char* b = nullptr) { Json j = Json::object(); j.set("t1", Json::object().set("ref", std::string("wt:") + a)); if (b) j.set("t2", Json::object().set("ref", std::string("wt:") + b)); return j; }; auto x = [](const char* n, std::vector<std::string> t, std::map<std::string, float> p, Json s, std::vector<Mod> m = {}) { return Preset{n, std::move(t), patch(std::move(p), m, &names()), std::move(s)}; };
  return {x("Opening up", {"init", "lead"}, {{"o1place", 10}, {"envd", 900}}, {}, {{SrcEnv3, DstS1, 70}}), x("Talking pad", {"pad", "voice"}, {{"unison", 4}, {"spread", 90}, {"ampa", 500}, {"ampr", 1500}, {"lfo2rate", .12f}, {"o1place", 50}, {"cutoff", 6000}}, st("Vowels"), {{SrcLfo2, DstS1, 48}}), x("Growling vowels", {"bass", "sound design"}, {{"o1oct", -1}, {"o2oct", -1}, {"o2level", 50}, {"fdrive", 14}, {"cutoff", 3000}, {"lfo1sync", 1}, {"lfo1div", Div8}, {"mode", 1}, {"sub", 50}}, st("Vowels", "Folding"), {{SrcLfo1, DstS1, 50}, {SrcLfo1, DstS2, 40}}), x("Harmonic climb", {"sequence", "bright"}, {{"o1place", 0}, {"envd", 1500}, {"amps", 40}, {"ampr", 500}}, st("Partials one by one"), {{SrcEnv3, DstS1, 100}}),
    x("Metal sheet", {"sound design", "metal"}, {{"unison", 5}, {"detune", 40}, {"spread", 100}, {"ampd", 4000}, {"amps", 0}, {"ampr", 2500}, {"o1place", 80}, {"envd", 3000}}, st("Stretched metal"), {{SrcEnv3, DstS1, -60}}), x("Glass choir", {"pad", "bright"}, {{"unison", 7}, {"detune", 24}, {"spread", 100}, {"ampa", 900}, {"ampr", 2800}, {"hp", 200}, {"o2level", 30}, {"o2oct", 1}, {"lfo2rate", .1f}}, st("Glass noise", "Vowels"), {{SrcLfo2, DstS1, 45}, {SrcLfo2, DstS2, 40}}), x("Fold bass", {"bass", "harsh"}, {{"o1oct", -2}, {"sub", 60}, {"envd", 320}, {"envs", 10}, {"cutoff", 5000}, {"fdrive", 10}, {"mode", 2}, {"glide", 30}}, st("Folding"), {{SrcEnv3, DstS1, 60}, {SrcVelocity, DstS1, 15}}), x("Stops", {"organ", "keys"}, {{"o1place", 45}, {"ampa", 4}, {"ampr", 80}, {"velo", 0}, {"cutoff", 12000}}, st("Organ stops"), {{SrcWheel, DstS1, 55}})};
}
REGISTER_PRESETS("synth.wave", wavePresets)
} // namespace daw::inst
