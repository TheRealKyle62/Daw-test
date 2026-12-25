// Sound through small and broken things: telephones, radios, speakers, walls. For placing dry recordings in a scene.
#include "dsp/common/oversample.h"
#include "dsp/common/shaper.h"
#include "dsp/common/swap.h"
#include "dsp/dyn_core.h"
#include "dsp/eq_core.h"
namespace daw {
using namespace dsp;
namespace {
struct Peak { float hz, db, q; };
struct Device { const char* name; float lo; int loSlope; float hi; int hiSlope; Peak p[4]; float drive, bend, noise, hum, codecHz, codecBits, room, roomMs; }; // bend: lopsided distortion. codec 0: none. room: reflections of its body
constexpr Device kDevices[] = {
  {"Telephone", 300, 3, 3400, 5, {{900, 4, 1.2f}, {2200, 5, 2}, {450, -3, 2}, {0, 0, 1}}, 8, .15f, -64, 0, 8000, 8, .05f, 1.5f},
  {"Mobile phone", 220, 3, 3500, 5, {{1200, 3, 1.5f}, {2600, 6, 2}, {600, -4, 1.5f}, {0, 0, 1}}, 6, .05f, -78, 0, 8000, 6, .03f, 1},
  {"Voice call", 80, 1, 7000, 4, {{300, 2, 1}, {2800, 3, 1.5f}, {5000, -3, 2}, {0, 0, 1}}, 3, 0, -90, 0, 16000, 9, 0, 1},
  {"Walkie-talkie", 450, 4, 2900, 5, {{1500, 9, 2.5f}, {2300, 5, 3}, {800, -4, 2}, {0, 0, 1}}, 22, .3f, -46, 0, 8000, 6, .04f, 1},
  {"AM radio", 120, 2, 4500, 5, {{250, 3, 1.2f}, {1800, 4, 1}, {3500, 3, 2}, {0, 0, 1}}, 8, .2f, -52, -58, 0, 0, .12f, 4},
  {"Transistor radio", 260, 3, 5200, 3, {{520, 7, 3}, {1400, 5, 2}, {2900, 6, 3}, {900, -5, 3}}, 12, .25f, -58, 0, 0, 0, .18f, 3},
  {"Car radio", 70, 2, 9000, 2, {{110, 6, 1.5f}, {420, -5, 1.2f}, {2600, 4, 1}, {190, 4, 3}}, 5, .1f, -74, 0, 0, 0, .28f, 7},
  {"Television", 160, 2, 9500, 2, {{330, 4, 2}, {1100, 3, 1.5f}, {3200, 4, 1.5f}, {700, -3, 2}}, 5, .08f, -76, 0, 0, 0, .2f, 5},
  {"Laptop", 350, 3, 12000, 2, {{700, 5, 3}, {1900, 4, 2}, {4300, 5, 2}, {1200, -4, 3}}, 6, .08f, -90, 0, 0, 0, .1f, 2},
  {"Megaphone", 500, 3, 4200, 3, {{1100, 9, 2}, {2100, 7, 3}, {3100, 6, 4}, {1600, -4, 4}}, 24, .4f, -60, 0, 0, 0, .22f, 6},
  {"Station speakers", 280, 2, 5500, 2, {{600, 5, 2}, {1500, 6, 2}, {2700, 4, 3}, {950, -4, 3}}, 12, .2f, -62, 0, 0, 0, .55f, 28},
  {"Intercom", 380, 3, 3600, 4, {{850, 6, 3}, {1700, 7, 3}, {2800, 5, 4}, {1200, -5, 4}}, 14, .3f, -54, -52, 0, 0, .25f, 3},
  {"Gramophone", 220, 3, 3800, 3, {{480, 8, 3}, {1150, 7, 3}, {2100, 6, 3}, {780, -5, 4}}, 10, .35f, -48, 0, 0, 0, .3f, 5},
  {"Headphones across the room", 900, 2, 9000, 2, {{3200, 8, 1.5f}, {5200, 4, 3}, {1800, -3, 2}, {0, 0, 1}}, 0, 0, -120, 0, 0, 0, .35f, 14},
  {"Next room", 20, 1, 700, 1, {{120, 4, 1}, {260, 3, 2}, {520, -4, 1}, {1800, -9, .7f}}, 0, 0, -120, 0, 0, 0, .45f, 18},
  {"Behind a door", 40, 1, 1500, 1, {{180, 3, 1.5f}, {420, 4, 2}, {900, -3, 2}, {3000, -7, .7f}}, 0, 0, -120, 0, 0, 0, .35f, 12}};
constexpr int kCount = int(std::size(kDevices));
std::vector<std::string> names() { std::vector<std::string> v; for (auto& d : kDevices) v.push_back(d.name); return v; }
class Speaker final : public Processor, public EqScreen {
public:
  enum { Type, Drive, Low, High, Reson, Noise, NoiseGate, Codec, Room, Size, Mix, Out };
  static const ProcInfo& describe() {
    static const ProcInfo i{"speaker", "Speakers and Radios", "EQ", Kind::Effect,
      {{"type", "Through", "", 0, float(kCount - 1), 0, Scale::Choice, names(), "Device"}, {"drive", "Overload", "%", 0, 200, 100, Scale::Linear, {}, "Device"}, {"low", "Low end", "oct", -2, 2, 0, Scale::Linear, {}, "Device"}, {"high", "High end", "oct", -2, 2, 0, Scale::Linear, {}, "Device"}, {"reson", "Boxiness", "%", 0, 200, 100, Scale::Linear, {}, "Device"},
       {"noise", "Noise", "dB", -60, 24, 0, Scale::Db, {}, "Dirt"}, {"gate", "Noise only with sound", "", 0, 1, 1, Scale::Toggle, {}, "Dirt"}, {"codec", "Digital damage", "%", 0, 200, 100, Scale::Linear, {}, "Dirt"}, {"room", "Room", "%", 0, 200, 100, Scale::Linear, {}, "Space"}, {"size", "Room size", "%", 25, 400, 100, Scale::Log, {}, "Space"}, {"mix", "Mix", "%", 0, 100, 100, Scale::Linear, {}, "Output"}, {"out", "Output", "dB", -24, 24, 0, Scale::Db, {}, "Output"}},
      false, "Plays the sound through a telephone, a radio, a megaphone or the wall of the next room."}; return i;
  }
  Speaker() : Processor(describe()) {}
  int latency() const override { return Oversampler::latencyFor(4); } double tail() const override { return .3; } int eqBands() const override { return 0; }
  void prepare(double rate, int ch) override {
    rate_ = rate; os_.prepare(ch, 4); os_.setFactor(4); bank_.prepare(rate, ch); post_.prepare(rate, ch); dry_.resize(ch, kBlock); d_.prepare(ch, latency()); d_.setDelay(latency()); for (auto* k : {&dr_, &nz_, &cd_, &rm_, &mx_, &ou_, &gt_}) k->prepare(rate); room_ = std::vector<Booth>(size_t(ch)); for (auto& r : room_) for (auto& l : r.l) l.prepare(int(rate * .15)); before.prepare(2, 65536); after.prepare(2, 65536); sw_.setTime(.008, rate); size_.setTime(.15, rate); reset();
  }
  void reset() override { os_.reset(); bank_.reset(); post_.reset(); d_.reset(); grid_.reset(); for (auto& r : room_) { for (auto& l : r.l) l.reset(); r.lp = {}; r.hold = r.prev = 0; r.clock = 1; r.nlp = 0; r.dc = {}; r.sat.reset(); } rng_ = {}; env_ = 0; hum_ = 0; crack_ = 0; sw_.reset(); fresh_ = true; }
  void process(Block& b) override { before.push(b.ch, b.channels, b.frames); sw_.run(b, choice(Type), [&](Block& p, int type, const float* level) { piece(p, type, level); }); after.push(b.ch, b.channels, b.frames); }
private:
  void piece(Block& b, int type, const float* sw) {
    const int n = b.frames, N = b.channels; type_ = type; const Device& D = kDevices[type_];
    const float *dr = dr_.run(D.drive * get(Drive) * .01f, n, fresh_), *nz = nz_.run(fastDbToGain(D.noise + get(Noise)) * (get(Noise) <= -60 ? 0.f : 1.f), n, fresh_), *cd = cd_.run(std::min(get(Codec) * .01f, 2.f), n, fresh_), *rm = rm_.run(D.room * get(Room) * .01f, n, fresh_), *mx = mx_.run(get(Mix) * .01f, n, fresh_), *ou = ou_.run(fastDbToGain(get(Out)), n, fresh_), *gt = gt_.run(on(NoiseGate) ? 1.f : 0.f, n, fresh_); size_.target(D.roomMs * get(Size) * .01f); if (fresh_) size_.snap(size_.goal());
    for (int c = 0; c < N; ++c) { std::memcpy(dry_[c], b.ch[c], sizeof(float) * size_t(n)); } d_.process(dry_.ptrs(), N, n);
    const float lo = std::clamp(D.lo * fastExp2(-get(Low)), 12.f, 4000.f), hi = std::clamp(D.hi * fastExp2(get(High)), 200.f, 20000.f), bx = get(Reson) * .01f; bank_.set(0, {true, EqType::LowCut, lo, 0, .71f, D.loSlope, EqPlace::Stereo}); bank_.set(1, {true, EqType::HighCut, hi, 0, .71f, D.hiSlope, EqPlace::Stereo}); for (int k = 0; k < 4; ++k) post_.set(k, {D.p[k].hz > 0, EqType::Bell, std::max(D.p[k].hz, 20.f), std::clamp(D.p[k].db * bx, -30.f, 30.f), D.p[k].q, 1, EqPlace::Stereo}); post_.set(5, {true, EqType::HighCut, std::min(hi * 1.15f, 20000.f), 0, .71f, 1, EqPlace::Stereo});
    grid_.run(n, [&](int from, int m, bool first) { bank_.run(b.ch, N, from, m, first); }); float key[kBlock]; for (int i = 0; i < n; ++i) { float p = 0; for (int c = 0; c < N; ++c) p = std::max(p, std::fabs(b.ch[c][i])); env_ += (p - env_) * (p > env_ ? up_() : down_()); key[i] = std::min(1.f, env_ * 60); }
    float* const* h = os_.up(b.ch, N, n); const float off = fastTanh(D.bend); float gn[kBlock], wt[kBlock]; bool any = false; for (int i = 0; i < n; ++i) { gn[i] = fastDbToGain(dr[i]); wt[i] = std::clamp(dr[i] * .5f, 0.f, 1.f); any |= wt[i] > 0; }
    for (int c = 0; c < N; ++c) { float a[4 * kBlock], *x = h[c]; for (int i = 0; i < n; ++i) for (int q = 0; q < 4; ++q) a[4 * i + q] = x[4 * i + q] * gn[i] + D.bend; if (!any) { room_[size_t(c)].sat.reset(a[4 * n - 1]); continue; } room_[size_t(c)].sat.run(a, a, 4 * n); for (int i = 0; i < n; ++i) { const float sc = 1 / (1 + (gn[i] - 1) * .3f); for (int q = 0; q < 4; ++q) x[4 * i + q] += wt[i] * ((a[4 * i + q] - off) * sc - x[4 * i + q]); } }
    os_.down(b.ch, N, n);
    const float nlp = 1 - timeCoef(1 / (6.2832 * std::min(hi * 1.2f, 16000.f)), rate_), dcr = DcBlock::coef(rate_, 15); float nse[kBlock], humv[kBlock]; for (int i = 0; i < n; ++i) { nse[i] = rng_.bipolar(); if (type_ == 12) { if ((rng_.next() & 0xffff) < uint32_t(65536 * 9 / rate_ + 1)) crack_ = rng_.bipolar() * 14; crack_ *= .55f; nse[i] = nse[i] * .5f + crack_; } hum_ += float(50 / rate_); if (hum_ >= 1) hum_ -= 1; humv[i] = D.hum < 0 ? fastDbToGain(D.hum) * (fastSin(hum_) + .5f * fastSin(2 * hum_) + .35f * fastSin(3 * hum_) + .2f * fastSin(5 * hum_)) : 0; }
    const float crate = D.codecHz > 0 ? float(D.codecHz / rate_) : 0, steps = D.codecBits > 0 ? fastExp2(D.codecBits - 1) : 0; float sz[kBlock]; size_.fill(sz, n); static constexpr float tap[6] = {1.f, 1.63f, 2.21f, 3.37f, 4.71f, 6.13f}, tg[6] = {.8f, -.65f, .55f, -.45f, .38f, .3f};
    for (int c = 0; c < N; ++c) {
      Booth& r = room_[size_t(c)]; float* x = b.ch[c]; const float skew = 1 + .07f * float(c & 1);
      if (crate > 0) for (int i = 0; i < n; ++i) { // a slow sample clock and a coarse, level-dependent step, like a cheap line
        r.clock += crate; if (r.clock >= 1) { r.clock -= 1; const float a = std::fabs(x[i]), m = std::copysign(fastLog2(1 + 255 * std::min(a, 1.f)) * .125f, x[i]), qd = std::round(m * steps) / steps; r.prev = r.hold; r.hold = std::copysign((fastExp2(std::fabs(qd) * 8) - 1) * (1.f / 255), qd); } const float y = r.prev + (r.hold - r.prev) * std::min(r.clock, 1.f), w = std::min(cd[i], 1.f); r.lp[0] += .5f * (y - r.lp[0]); x[i] += w * (r.lp[0] - x[i]); }
      for (int i = 0; i < n; ++i) { r.nlp += nlp * (nse[i] - r.nlp); x[i] = r.dc.tick(dcr, x[i]) + (r.nlp * 1.6f * nz[i] + humv[i] * (nz[i] > 0 ? 1.f : 0.f)) * (1 - gt[i] + gt[i] * key[i]); }
      for (int i = 0; i < n; ++i) { // reflections: six taps into two short loops
        const float at = float(rate_ * .001) * sz[i] * skew, fb = r.l[1].at(std::max(1.f, at * 1.9f)) * .42f - r.l[2].at(std::max(1.f, at * 2.7f)) * .36f; r.lp[1] += .45f * (fb - r.lp[1]); r.l[0].push(x[i]); float e = 0; for (int k = 0; k < 6; ++k) e += tg[k] * r.l[0].at(std::clamp(at * tap[k], 1.f, float(rate_ * .14))); r.l[1].push(e * .5f + r.lp[1]); r.l[2].push(e * .4f + r.lp[1]); x[i] = x[i] * (1 - .35f * std::min(rm[i], 1.f)) + rm[i] * (e * .6f + r.lp[1]); }
    }
    gridP_.run(n, [&](int from, int m, bool first) { post_.run(b.ch, N, from, m, first); }); fresh_ = false;
    for (int c = 0; c < N; ++c) { float* x = b.ch[c]; const float* d = dry_[c]; for (int i = 0; i < n; ++i) x[i] = (d[i] + mx[i] * (x[i] * sw[i] - d[i])) * ou[i]; }
  }
  float up_() const { return .02f; } float down_() const { return float(4 / rate_); } struct Booth { DelayLine l[3]; std::array<float, 2> lp{}; float hold = 0, prev = 0, clock = 1, nlp = 0; DcBlock dc; CleanTanh sat; };
  double rate_ = 48000; bool fresh_ = true; int type_ = 0; Oversampler os_; EqBank bank_, post_; Grid<kEqCell> grid_, gridP_; Planes dry_; BlockDelay d_; Knob dr_, nz_, cd_, rm_, mx_, ou_, gt_; Swap sw_; Smooth size_; std::vector<Booth> room_; Rng rng_; float env_ = 0, hum_ = 0, crack_ = 0;
};
REGISTER_PROC(Speaker)
}
} // namespace daw
