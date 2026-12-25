// Multiband compressor and de-esser.
#include "dsp/dyn_core.h"
namespace daw {
using namespace dsp;
namespace {
// Splits into four bands at three points (24 dB per octave, Linkwitz-Riley). Added together again the bands have a perfectly flat level.
class Split4 {
public:
  void prepare(double rate) { rate_ = rate; for (auto& f : f_) f.setTime(.03, rate / 16); reset(); }
  void reset() { for (auto& g : s_) for (auto& s : g) s.reset(); fresh_ = true; grid_.reset(); }
  void set(const float (&hz)[3]) { float lo = 20; for (int k = 0; k < 3; ++k) { float f = std::clamp(hz[k], lo, float(rate_ * .45)); lo = f; f_[k].target(fastLog2(f)); if (fresh_) f_[k].snap(f_[k].goal()); } if (fresh_) coefs(); fresh_ = false; }
  void run(const float* const* x, int channels, int n, Planes (&o)[4]) {
    grid_.run(n, [&](int from, int m, bool first) {
      if (first && (f_[0].moving() || f_[1].moving() || f_[2].moving())) { for (auto& f : f_) f.next(); coefs(); }
      Svf8Coef l[3], h[3], a[3]; for (int k = 0; k < 3; ++k) { l[k] = spread(lo_[k]); h[k] = spread(hi_[k]); a[k] = spread(ap_[k]); }
      for (int g = 0; g * 8 < channels; ++g) { const int nc = std::min(8, channels - g * 8); Svf8 s[11]; for (int k = 0; k < 11; ++k) s[k] = s_[g][k];
        for (int i = from; i < from + m; ++i) {
          alignas(32) float t[4][8]{}; for (int c = 0; c < nc; ++c) t[0][c] = x[g * 8 + c][i]; __m256 v = _mm256_load_ps(t[0]); // middle point first; each half is then delayed in phase like the other half's split
          auto split = [&](int k, Svf8* q, __m256 in, __m256& low, __m256& high) { __m256 v3 = _mm256_sub_ps(in, q[0].s2), v1 = _mm256_fmadd_ps(l[k].a2, v3, _mm256_mul_ps(l[k].a1, q[0].s1)), v2 = _mm256_fmadd_ps(l[k].a3, v3, _mm256_fmadd_ps(l[k].a2, q[0].s1, q[0].s2)); q[0].s1 = _mm256_sub_ps(_mm256_add_ps(v1, v1), q[0].s1); q[0].s2 = _mm256_sub_ps(_mm256_add_ps(v2, v2), q[0].s2); low = q[1].tick(l[k], v2); high = q[2].tick(h[k], _mm256_add_ps(in, _mm256_add_ps(_mm256_mul_ps(h[k].m1, v1), _mm256_mul_ps(h[k].m2, v2)))); };
          __m256 L, H, b[4]; split(1, s, v, L, H); L = s[3].tick(a[2], L); H = s[4].tick(a[0], H); split(0, s + 5, L, b[0], b[1]); split(2, s + 8, H, b[2], b[3]); for (int k = 0; k < 4; ++k) { _mm256_store_ps(t[k], b[k]); for (int c = 0; c < nc; ++c) o[k][g * 8 + c][i] = t[k][c]; }
        }
        for (int k = 0; k < 11; ++k) s_[g][k] = s[k]; }
    });
  }
private:
  void coefs() { for (int k = 0; k < 3; ++k) { float g = fastTanPi(fastExp2(f_[k].value()) / float(rate_)), d = 1.41421356f; lo_[k] = svfWarped(g, d, 0, 0, 1); hi_[k] = svfWarped(g, d, 1, -d, -1); ap_[k] = svfWarped(g, d, 1, -2 * d, 0); } }
  double rate_ = 48000; Smooth f_[3]; Grid<16> grid_; SvfCoef lo_[3], hi_[3], ap_[3]; Svf8 s_[2][11]; bool fresh_ = true;
};
class Multiband final : public DynBase {
public:
  enum { F1, F2, F3, First, Knee = First + 28, Link, AutoRel, Mix, Out }; enum { BOn, BSolo, BThresh, BRatio, BAttack, BRelease, BGain, BCount };
  static const ProcInfo& describe() {
    static const ProcInfo i = [] {
      ProcInfo p{"multiband", "Multiband Compressor", "Dynamics", Kind::Effect, {{"x1", "Low split", "Hz", 30, 1000, 120, Scale::Log, {}, "Splits"}, {"x2", "Middle split", "Hz", 100, 8000, 1000, Scale::Log, {}, "Splits"}, {"x3", "High split", "Hz", 1000, 18000, 6000, Scale::Log, {}, "Splits"}}, false, "Four compressors, each on its own part of the range. With nothing to do the bands add up to a flat response."};
      static const char* names[] = {"Low", "Low mid", "High mid", "High"}; static const float at[] = {30, 20, 10, 5}, re[] = {200, 150, 100, 80};
      for (int k = 0; k < 4; ++k) { std::string n = std::to_string(k + 1), s = names[k]; for (ParamInfo q : std::initializer_list<ParamInfo>{{"on" + n, "Compress", "", 0, 1, 1, Scale::Toggle, {}, s}, {"solo" + n, "Solo", "", 0, 1, 0, Scale::Toggle, {}, s}, {"thresh" + n, "Threshold", "dB", -60, 0, -20, Scale::Db, {}, s}, {"ratio" + n, "Ratio", ":1", 1, 20, 2, Scale::Log, {}, s}, {"attack" + n, "Attack", "ms", .1f, 200, at[k], Scale::Log, {}, s}, {"release" + n, "Release", "ms", 5, 2000, re[k], Scale::Log, {}, s}, {"gain" + n, "Gain", "dB", -24, 24, 0, Scale::Db, {}, s}}) p.params.push_back(q); }
      for (ParamInfo q : std::initializer_list<ParamInfo>{{"knee", "Knee", "dB", 0, 24, 6, Scale::Db, {}, "All bands"}, {"link", "Channel link", "%", 0, 100, 100, Scale::Linear, {}, "All bands"}, {"autoRel", "Auto release", "", 0, 1, 0, Scale::Toggle, {}, "All bands"}, {"mix", "Mix", "%", 0, 100, 100, Scale::Linear, {}, "All bands"}, {"out", "Output", "dB", -24, 24, 0, Scale::Db, {}, "All bands"}}) p.params.push_back(q); return p; }(); return i;
  }
  Multiband() : DynBase(describe()) {}
  void prepare(double rate, int ch) override { rate_ = rate; sp_.prepare(rate); for (auto& p : b_) p.resize(ch, kBlock); for (auto& d : db_) d.resize(ch, kBlock); dry_.resize(ch, kBlock); for (auto& d : det_) d.prepare(rate); for (auto& k : k_) for (auto& q : k) q.prepare(rate); for (auto* k : {&kn_, &lk_, &mx_, &ou_}) k->prepare(rate); reset(); }
  void reset() override { sp_.reset(); for (auto& d : det_) d.reset(); for (auto& a : bal_) for (auto& b : a) b.reset(); fresh_ = true; baseReset(); }
  int bands() const override { return 4; } float bandGr(int k) const override { return now_[k].load(std::memory_order_relaxed); }
  int at(int k, int f) const { return First + k * BCount + f; }
  void process(Block& b) override {
    const int n = b.frames, N = b.channels; for (int c = 0; c < N; ++c) std::memcpy(dry_[c], b.ch[c], sizeof(float) * size_t(n)); sp_.set({get(F1), get(F2), get(F3)}); sp_.run(b.ch, N, n, b_); bool solo = false; for (int k = 0; k < 4; ++k) solo |= on(at(k, BSolo));
    const float *kn = kn_.run(get(Knee) + .01f, n, fresh_), *lk = lk_.run(get(Link) / 100, n, fresh_), *mx = mx_.run(get(Mix) / 100, n, fresh_), *ou = ou_.run(fastDbToGain(get(Out)), n, fresh_); alignas(32) float most[kBlock]{}; for (int c = 0; c < N; ++c) std::memset(b.ch[c], 0, sizeof(float) * size_t(n));
    // sixteen signals fit one detector, so the bands share
    const int per = 16 / N; for (int k = 0; k < 4; k += std::min(per, 4)) { const int m = std::min(std::min(per, 4), 4 - k); const float* in[kMaxCh]; float* o[kMaxCh]; for (int j = 0; j < m; ++j) for (int c = 0; c < N; ++c) { in[j * N + c] = b_[k + j][c]; o[j * N + c] = db_[k + j][c]; } det_[k].run(in, m * N, n, o, false); }
    for (int k = 0; k < 4; ++k) {
      Planes& db = db_[k]; const float *th = k_[k][0].run(get(at(k, BThresh)), n, fresh_), *sl = k_[k][1].run(on(at(k, BOn)) ? 1 - 1 / get(at(k, BRatio)) : 0.f, n, fresh_), *gn = k_[k][2].run(get(at(k, BGain)), n, fresh_), *vo = k_[k][3].run(solo && !on(at(k, BSolo)) ? 0.f : 1.f, n, fresh_); LevelDetector::link(db.ptrs(), N, n, lk);
      const auto t = Ballistics::times(rate_, get(at(k, BAttack)), get(at(k, BRelease)), 0, on(AutoRel)); const bool one = lk_.still && lk[0] == 1 && allSame(bal_[k], N); float top = 0;
      for (int c = 0; c < N; ++c) { float* g = db[one ? 0 : c]; if (c == 0 || !one) { for (int i = 0; i < n; ++i) { float o = g[i] - th[i], h = kn[i] * .5f, q = o + h; g[i] = q <= 0 ? 0.f : o >= h ? sl[i] * o : sl[i] * q * q / (2 * kn[i]); } bal_[k][c].run(g, g, n, t); for (int i = 0; i < n; ++i) { most[i] = std::max(most[i], g[i]); top = std::max(top, g[i]); g[i] = gn[i] - g[i]; } dbToGain(g, g, n); if (one) for (int q = 1; q < N; ++q) bal_[k][q] = bal_[k][0]; } const float* x = b_[k][c]; float* y = b.ch[c]; for (int i = 0; i < n; ++i) y[i] += x[i] * (1 + mx[i] * (g[i] - 1)) * vo[i] * ou[i]; }
      now_[k].store(top, std::memory_order_relaxed);
    }
    fresh_ = false; record(dry_.ptrs(), b.ch, N, n, most);
  }
private:
  double rate_ = 48000; bool fresh_ = true; Split4 sp_; Planes b_[4], db_[4], dry_; LevelDetector det_[4]; Knob k_[4][4], kn_, lk_, mx_, ou_; Ballistics bal_[4][kMaxCh]; std::atomic<float> now_[4]{};
};
REGISTER_PROC(Multiband)

class Deesser final : public DynBase {
public:
  enum { Freq, Shape_, Thresh, Range, Rel, Mode, Attack, Release, Ear };
  static const ProcInfo& describe() {
    static const ProcInfo i{"deess", "De-esser", "Dynamics", Kind::Effect,
      {{"freq", "Frequency", "Hz", 1000, 16000, 6000, Scale::Log, {}, "Sibilance"}, {"shape", "Listens to", "", 0, 1, 0, Scale::Choice, {"Everything above", "Band around"}, "Sibilance"}, {"thresh", "Threshold", "dB", -60, 0, -24, Scale::Db, {}, "Amount"}, {"range", "Most reduction", "dB", 0, 30, 10, Scale::Db, {}, "Amount"}, {"relative", "Follow the voice level", "", 0, 1, 1, Scale::Toggle, {}, "Amount"},
       {"mode", "Turns down", "", 0, 1, 1, Scale::Choice, {"Whole sound", "Only the esses"}, "Amount"}, {"attack", "Attack", "ms", .05f, 20, .5f, Scale::Log, {}, "Timing"}, {"release", "Release", "ms", 5, 500, 40, Scale::Log, {}, "Timing"}, {"listen", "Listen to esses", "", 0, 1, 0, Scale::Toggle, {}, "Sibilance"}},
      true, "Tames harsh s and t sounds. With Follow the voice level on, the threshold is measured from the level of the whole voice, so quiet and loud lines are treated alike."}; return i;
  }
  Deesser() : DynBase(describe()) {}
  void prepare(double rate, int ch) override { rate_ = rate; for (auto* p : {&key_, &all_, &db_, &full_, &dry_}) p->resize(ch, kBlock); for (auto& d : det_) d.prepare(rate); for (auto* k : {&th_, &rg_, &re_, &md_, &er_, &sh_}) k->prepare(rate); f_.setTime(.02, rate / 16); reset(); }
  void reset() override { for (auto* q : {&s_, &cut_}) for (auto& a : *q) for (auto& s : a) s.reset(); for (auto& d : det_) d.reset(); bal_.reset(); grid_.reset(); fresh_ = true; baseReset(); }
  void process(Block& b) override {
    const int n = b.frames, N = b.channels; const float *th = th_.run(get(Thresh), n, fresh_), *rg = rg_.run(get(Range), n, fresh_), *re = re_.run(on(Rel) ? 1.f : 0.f, n, fresh_), *md = md_.run(get(Mode), n, fresh_), *er = er_.run(on(Ear) ? 1.f : 0.f, n, fresh_), *sh = sh_.run(get(Shape_), n, fresh_); f_.target(fastLog2(std::min(get(Freq), float(rate_ * .45)))); if (fresh_) f_.snap(f_.goal());
    grid_.run(n, [&](int from, int m, bool first) { if (first && f_.moving()) f_.next(); const float f = fastExp2(f_.value()) / float(rate_); for (int i = from; i < from + m; ++i) co_[i] = f; });
    for (int c = 0; c < N; ++c) std::memcpy(dry_[c], b.ch[c], sizeof(float) * size_t(n)); const bool ext = b.side && b.sideChannels > 0; if (ext) takeKey(b, all_); else for (int c = 0; c < N; ++c) std::memcpy(all_[c], b.ch[c], sizeof(float) * size_t(n));
    // the esses of the sound itself, for splitting and listening; without a sidechain they also drive the detector
    filter(all_, key_, N, n, ext ? 0 : 1, sh); if (ext) filter(dry_, db_, N, n, 1, sh); Planes& ess = ext ? db_ : key_; for (int c = 0; c < N; ++c) std::memcpy(full_[c], ess[c], sizeof(float) * size_t(n));
    float *l[kMaxCh], ld[kMaxCh][kBlock], lw[kMaxCh][kBlock], *w[kMaxCh]; for (int c = 0; c < N; ++c) { l[c] = ld[c]; w[c] = lw[c]; } det_[0].run(key_.ptrs(), N, n, l, false); det_[1].run(all_.ptrs(), N, n, w, true, 60);
    alignas(32) float g[kBlock]; for (int i = 0; i < n; ++i) { float a = l[0][i], z = w[0][i]; for (int c = 1; c < N; ++c) { a = std::max(a, l[c][i]); z = std::max(z, w[c][i]); } float over = a - (th[i] + re[i] * std::max(z + 6, -60.f)); g[i] = std::min(rg[i], kneeGain(over, 4, .8f)); }
    bal_.run(g, g, n, Ballistics::times(rate_, get(Attack), get(Release))); float most[kBlock], w1[kBlock]; std::memcpy(most, g, sizeof(float) * size_t(n)); for (int i = 0; i < n; ++i) w1[i] = -g[i]; dbToGain(w1, w1, n);
    // Only the esses: a high shelf or a bell whose depth follows the gain, so nothing else moves and there is no phase trick to give it away.
    for (int gr = 0; gr * 8 < N; ++gr) {
      const int nc = std::min(8, N - gr * 8); Svf8 hs = cut_[0][gr], bl = cut_[1][gr];
      for (int i = 0; i < n; ++i) {
        alignas(32) float t[8]{}; for (int c = 0; c < nc; ++c) t[c] = b.ch[gr * 8 + c][i]; const __m256 x = _mm256_load_ps(t); const float ra = fastDbToGain(-.25f * g[i]), A = ra * ra, f = co_[i];
        const __m256 h = hs.tick(spread(svfWarped(fastTanPi(.68f * f) * ra, 1.41421356f, A * A, 1.41421356f * (1 - A) * A, 1 - A * A)), x), e = bl.tick(spread(svfWarped(fastTanPi(f), .8f / A, 1, .8f / A * (A * A - 1), 0)), x), s = _mm256_set1_ps(sh[i]), m = _mm256_set1_ps(md[i]);
        const __m256 only = _mm256_add_ps(h, _mm256_mul_ps(s, _mm256_sub_ps(e, h))), all = _mm256_mul_ps(x, _mm256_set1_ps(w1[i])); _mm256_store_ps(t, _mm256_add_ps(all, _mm256_mul_ps(m, _mm256_sub_ps(only, all)))); for (int c = 0; c < nc; ++c) b.ch[gr * 8 + c][i] = t[c];
      }
      cut_[0][gr] = hs; cut_[1][gr] = bl;
    }
    for (int c = 0; c < N; ++c) { float* x = b.ch[c]; const float* e = full_[c]; for (int i = 0; i < n; ++i) x[i] += er[i] * (e[i] - x[i]); } fresh_ = false; record(dry_.ptrs(), b.ch, N, n, most);
  }
private:
  void filter(Planes& in, Planes& out, int N, int n, int which, const float* sh) { // band-pass and high-pass from one filter, blended by shape
    Svf8Coef k{}; for (int g = 0; g * 8 < N; ++g) { Svf8 s = s_[which][g]; const int nc = std::min(8, N - g * 8); float was = -1, ws = -1; for (int i = 0; i < n; ++i) { if (co_[i] != was || sh[i] != ws) { was = co_[i]; ws = sh[i]; const float q = .71f + .6f * sh[i], d = 1 / q; k = spread(svfWarped(fastTanPi(was), d, 1 - sh[i], -d * (1 - sh[i]) + d * sh[i], -(1 - sh[i]))); } alignas(32) float t[8]{}; for (int c = 0; c < nc; ++c) t[c] = in[g * 8 + c][i]; _mm256_store_ps(t, s.tick(k, _mm256_load_ps(t))); for (int c = 0; c < nc; ++c) out[g * 8 + c][i] = t[c]; } s_[which][g] = s; }
  }
  double rate_ = 48000; float co_[kBlock]; bool fresh_ = true; Planes key_, all_, db_, full_, dry_; Knob th_, rg_, re_, md_, er_, sh_; Smooth f_; Grid<16> grid_; Svf8 s_[2][2], cut_[2][2]; LevelDetector det_[2]; Ballistics bal_;
};
REGISTER_PROC(Deesser)
}
} // namespace daw
