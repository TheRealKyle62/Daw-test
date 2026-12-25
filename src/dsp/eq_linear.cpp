// Linear phase EQ, and EQ match.
#include "dsp/eq_fir.h"
#include "dsp/eq_match.h"
namespace daw {
using namespace dsp;
namespace {
int fold(double rate) { return rate > 120000 ? 4 : rate > 60000 ? 2 : 1; } // longer filters at high rates keep the same detail in Hz
class LinearEq final : public Processor, public EqScreen {
public:
  static constexpr int Length = kEqBands * kEqFields, Out = Length + 1; static constexpr int kSize[4] = {1024, 2048, 4096, 8192};
  static const ProcInfo& describe() {
    static const ProcInfo i = [] { ProcInfo p{"lineq", "Linear Phase Equaliser", "EQ", Kind::Effect, {}, false, "Changes level without moving anything in time. That needs delay, which the mixer makes up for; longer filters reach lower."}; addEqParams(p.params, kEqBands); p.params.push_back({"length", "Precision", "", 0, 3, 2, Scale::Choice, {"Low delay", "Medium", "High", "Highest"}, "Output"}); p.params.push_back({"out", "Output", "dB", -30, 30, 0, Scale::Db, {}, "Output"}); return p; }(); return i;
  }
  LinearEq() : Processor(describe()) {}
  bool eqAnalog() const override { return true; }
  int size() const { return kSize[choice(Length)] * fold(rate_); } int latency() const override { return size() / 2 + 128; }
  void prepare(double rate, int ch) override { rate_ = rate; const int most = kSize[3] * fold(rate); fir_.prepare(ch, most); des_.prepare(most); for (auto& m : m_) m.resize(size_t(most / 2 + 16)); for (auto* b : {&h_, &t_}) b->resize(size_t(most + 16)); out_.setTime(.01, rate); before.prepare(2, 65536); after.prepare(2, 65536); reset(); }
  void reset() override { fir_.reset(); grid_.reset(); fresh_ = true; }
  void process(Block& b) override {
    before.push(b.ch, b.channels, b.frames);
    grid_.run(b.frames, [&](int from, int n, bool first) { if (first && !fir_.busy()) { bool diff = fresh_ || size() != made_; EqBand e[kEqBands]; for (int k = 0; k < kEqBands; ++k) { e[k] = readEqBand(*this, 0, k); diff |= e[k] != have_[k]; } if (diff) { std::copy(e, e + kEqBands, have_); redraw(); } } fir_.run(b.ch, b.channels, from, n); });
    out_.target(fastDbToGain(get(Out))); if (fresh_) out_.snap(out_.goal()); fresh_ = false; applyGain(out_, b.ch, b.channels, b.frames); after.push(b.ch, b.channels, b.frames);
  }
private:
  void redraw() {
    const int n = made_ = size(), h = n / 2; enum { St, L, R, M, S }; bool used[5]{}; for (auto& m : m_) for (int i = 0; i <= h; ++i) m[size_t(i)] = 1; for (auto& b : have_) if (b.on) { int w = int(b.place); eqMagnitude(b, rate_, h, m_[w].data()); used[w] = true; } for (auto& m : m_) for (int i = 0; i <= h; ++i) m[size_t(i)] = std::sqrt(m[size_t(i)]);
    des_.linear(m_[St].data(), n, t_.data()); fir_.load(MatrixFir::All, t_.data(), n); const bool mx = used[L] || used[R] || used[M] || used[S];
    if (mx) for (int k = 0; k < 4; ++k) { const Buf &a = m_[k & 1 ? R : L]; const float s = k == 0 || k == 3 ? .5f : -.5f; for (int i = 0; i <= h; ++i) h_[size_t(i)] = m_[St][size_t(i)] * a[size_t(i)] * (.5f * m_[M][size_t(i)] + s * m_[S][size_t(i)]); des_.linear(h_.data(), n, t_.data()); fir_.load(MatrixFir::Which(MatrixFir::LL + k), t_.data(), n); }
    fir_.commit(mx, fresh_);
  }
  double rate_ = 48000; int made_ = 0; bool fresh_ = true; EqBand have_[kEqBands]; MatrixFir fir_; FirDesigner des_; Buf m_[5], h_, t_; Grid<128> grid_; Smooth out_;
};
REGISTER_PROC(LinearEq)
const ProcInfo& matchInfo() {
  static const ProcInfo i{"eqmatch", "EQ Match", "EQ", Kind::Effect,
    {{"learnSrc", "Learn this sound", "", 0, 1, 0, Scale::Toggle, {}, "Learn"}, {"learnRef", "Learn the reference", "", 0, 1, 0, Scale::Toggle, {}, "Learn"}, {"refFrom", "Reference comes from", "", 0, 1, 0, Scale::Choice, {"Sidechain", "This track"}, "Learn"}, {"amount", "Amount", "%", -100, 200, 100, Scale::Linear, {}, "Match"}, {"smooth", "Smoothing", "oct", .1f, 3, .5f, Scale::Log, {}, "Match"}, {"most", "Most change", "dB", 1, 30, 12, Scale::Db, {}, "Match"}, {"lo", "From", "Hz", 20, 2000, 20, Scale::Log, {}, "Match"}, {"hi", "To", "Hz", 1000, 20000, 20000, Scale::Log, {}, "Match"},
     {"phase", "Phase", "", 0, 1, 0, Scale::Choice, {"Low delay", "Linear"}, "Output"}, {"out", "Output", "dB", -24, 24, 0, Scale::Db, {}, "Output"}}, true, "Makes one sound's tone follow another's. Play the sound with Learn this sound on, play the reference with Learn the reference on, then set the amount."}; return i;
}
}
const ProcInfo& EqMatch::describe() { return matchInfo(); }
EqMatch::EqMatch() : Processor(describe()) { for (auto* a : {&src_, &ref_}) for (auto& v : a->db) v = 0; }
void EqMatch::prepare(double rate, int ch) {
  rate_ = rate; size_ = 4096 * fold(rate); fir_.prepare(ch, size_); des_.prepare(size_ * 2); mag_.resize(size_t(size_ + 16)); tap_.resize(size_t(size_ * 2 + 16)); f_ = std::make_unique<RealFft>(size_); win_.resize(size_t(size_)); makeWindow(Window::Hann, win_.data(), size_); for (auto* a : {&src_, &ref_}) { a->ring.resize(size_t(size_)); a->pow.resize(size_t(size_ / 2 + 9)); a->at = 0; a->count = 0; a->was = false; } x_.resize(size_t(size_)); re_.resize(size_t(size_ / 2 + 9)); im_.resize(size_t(size_ / 2 + 9)); out_.setTime(.01, rate); before.prepare(2, 65536); after.prepare(2, 65536); reset();
}
void EqMatch::reset() { fir_.reset(); grid_.reset(); fresh_ = true; }
int EqMatch::latency() const { return 128 + (choice(Phase) == 1 ? size_ / 2 : 0); }
void EqMatch::learn(Side& s, const float* const* x, int ch, int from, int n, bool want) {
  if (want && !s.was) { s.pow.clear(); s.count = 0; s.at = 0; } s.was = want; if (!want) return; const float g = 1.f / float(ch); for (int i = 0; i < n; ++i) { float v = 0; for (int c = 0; c < ch; ++c) v += x[c][from + i]; s.ring[size_t(s.at)] = v * g; if (++s.at < size_) continue;
    for (int k = 0; k < size_; ++k) x_[size_t(k)] = s.ring[size_t(k)] * win_[size_t(k)]; f_->forward(x_.data(), re_.data(), im_.data()); double e = 0; for (int k = 0; k <= size_ / 2; ++k) e += re_[size_t(k)] * re_[size_t(k)] + im_[size_t(k)] * im_[size_t(k)]; std::memmove(s.ring.data(), s.ring.data() + size_ / 2, sizeof(float) * size_t(size_ / 2)); s.at = size_ / 2; if (e < 1e-4) continue; // silence teaches nothing
    ++s.count; for (int k = 0; k <= size_ / 2; ++k) s.pow[size_t(k)] += re_[size_t(k)] * re_[size_t(k)] + im_[size_t(k)] * im_[size_t(k)];
    const double hz = rate_ / size_; for (int p = 0; p < kPoints; ++p) { const double f = freqAt(p), a = f * .97 / hz, z = f * 1.03 / hz; const int i0 = std::min(int(a), size_ / 2), i1 = std::min(std::max(int(z + 1), i0 + 1), size_ / 2); double q = 0; for (int k = i0; k <= i1; ++k) q += s.pow[size_t(k)]; s.db[size_t(p)].store(float(10 * std::log10(q / (i1 - i0 + 1) / s.count + 1e-12)), std::memory_order_relaxed); } s.known.store(true); version_.fetch_add(1); }
}
void EqMatch::curve(float* db) const { // what the filter does at each point, in dB
  if (!src_.known || !ref_.known) { std::fill(db, db + kPoints, 0.f); return; } float d[kPoints], m = 0, w = 0; const float lo = get(Lo), hi = get(Hi); for (int p = 0; p < kPoints; ++p) { d[p] = ref_.db[size_t(p)] - src_.db[size_t(p)]; const float f = float(freqAt(p)); if (f >= std::max(lo, 80.f) && f <= std::min(hi, 10000.f)) { m += d[p]; ++w; } } if (w > 0) m /= w; // only the shape counts, not the level
  const float octPer = 9.9658f / (kPoints - 1), sg = get(Width) * .5f / octPer; for (int p = 0; p < kPoints; ++p) { float a = 0, b = 0; for (int q = std::max(0, p - int(3 * sg) - 1); q <= std::min(kPoints - 1, p + int(3 * sg) + 1); ++q) { const float u = float(q - p) / sg, g = fastExp2(-.72f * u * u); a += g * d[q]; b += g; } const float f = float(freqAt(p)), in = std::clamp(2 * fastLog2(f / lo) + 1, 0.f, 1.f) * std::clamp(2 * fastLog2(hi / f) + 1, 0.f, 1.f), t = get(Most); db[p] = t * fastTanh((a / b - m) / t) * get(Amount) * .01f * in; }
}
void EqMatch::process(Block& b) {
  before.push(b.ch, b.channels, b.frames); const bool own = choice(From) == 1;
  grid_.run(b.frames, [&](int from, int n, bool first) {
    if (first && !fir_.busy()) { const float p[6] = {get(Amount), get(Width), get(Most), get(Lo), get(Hi), get(Phase)}; const uint32_t v = version_.load(); if (fresh_ || v != seen_ || !std::equal(p, p + 6, was_)) { std::copy(p, p + 6, was_); seen_ = v; redraw(); } }
    learn(src_, b.ch, b.channels, from, n, on(LearnSrc)); const bool side = b.side && b.sideChannels > 0; learn(ref_, own || !side ? b.ch : b.side, own || !side ? b.channels : b.sideChannels, from, n, on(LearnRef) && (own || side));
    fir_.run(b.ch, b.channels, from, n);
  });
  out_.target(fastDbToGain(get(Out))); if (fresh_) out_.snap(out_.goal()); fresh_ = false; applyGain(out_, b.ch, b.channels, b.frames); after.push(b.ch, b.channels, b.frames);
}
void EqMatch::redraw() {
  float db[kPoints]; curve(db); const bool lin = choice(Phase) == 1; const int n = lin ? size_ : size_ * 2, h = n / 2; const float hz = float(rate_ / n); for (int i = 0; i <= h; ++i) { const float p = std::clamp((fastLog2(std::max(float(i) * hz, 1.f)) - 4.321928f) * ((kPoints - 1) / 9.9658f), 0.f, kPoints - 1.001f); const int k = int(p); mag_[size_t(i)] = fastDbToGain(db[k] + (p - float(k)) * (db[k + 1] - db[k])); }
  if (lin) des_.linear(mag_.data(), n, tap_.data()); else des_.minimum(mag_.data(), n, tap_.data(), size_); fir_.load(MatrixFir::All, tap_.data(), size_); fir_.commit(false, fresh_);
}
Json EqMatch::saveState() const { Json j = Json::object(); auto put = [&](const char* n, const Side& s) { if (!s.known) return; Json a = Json::array(); for (auto& v : s.db) a.push(double(std::round(v.load() * 100) / 100)); j.set(n, a); }; put("source", src_); put("reference", ref_); return j; }
void EqMatch::loadState(const Json& j) { auto take = [&](const char* n, Side& s) { auto& a = j[n]; const bool ok = a.isArr() && a.size() == size_t(kPoints); for (size_t k = 0; ok && k < size_t(kPoints); ++k) { float v = a.arr()[k].f(); s.db[k] = std::isfinite(v) ? std::clamp(v, -200.f, 200.f) : 0.f; } s.known = ok; }; take("source", src_); take("reference", ref_); version_.fetch_add(1); }
REGISTER_PROC(EqMatch)
} // namespace daw
