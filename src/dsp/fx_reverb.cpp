// Reverb: room, hall, plate and chamber. Early reflections come from a box-shaped room worked out from the size; the tail from the tank in fx_fdn.
#include "dsp/fx_fdn.h"
#include "dsp/presets.h"
namespace daw {
using namespace fxu;
namespace {
struct Early { // reflections from up to 24 walls heard at each output
  struct Tap { int src = 0, d = 0; float g = 0; }; static constexpr int kTaps = 24; Tap t[kMaxCh][kTaps];
  void make(int type, float size, double rate) {
    static const float box[4][3] = {{5.2f, 4.1f, 2.7f}, {29, 19, 13}, {2.1f, 1.7f, 1.3f}, {9.1f, 6.7f, 5.3f}}; static const float wall[4] = {.72f, .8f, .9f, .82f};
    const float *b = box[type]; float w = wall[type], ms = float(rate / 343) * size;
    for (int c = 0; c < kMaxCh; ++c) {
      struct Img { float d, g; int s; } im[2 * 124]; int n = 0; float ear[3] = {b[0] * (.5f + (c & 1 ? .05f : -.05f)), b[1] * (.62f + .03f * float(c / 2)), b[2] * .45f};
      for (int s = 0; s < 2; ++s) { float src[3] = {b[0] * (s ? .67f : .31f), b[1] * .21f, b[2] * .52f}; float direct = 0; for (int a = 0; a < 3; ++a) direct += (src[a] - ear[a]) * (src[a] - ear[a]); direct = std::sqrt(direct);
        for (int x = -2; x <= 2; ++x) for (int y = -2; y <= 2; ++y) for (int z = -2; z <= 2; ++z) { if (!x && !y && !z) continue; int k[3] = {x, y, z}; float q = 0; for (int a = 0; a < 3; ++a) { float p = k[a] & 1 ? float(k[a] + 1) * b[a] - src[a] : float(k[a]) * b[a] + src[a]; q += (p - ear[a]) * (p - ear[a]); } q = std::sqrt(q); int bounce = std::abs(x) + std::abs(y) + std::abs(z); im[n++] = {q - direct, std::pow(w, float(bounce)) / q * (bounce & 1 ? -1.f : 1.f) * (s == (c & 1) ? 1.f : .7f), s}; } }
      std::partial_sort(im, im + kTaps, im + n, [](auto& a, auto& e) { return a.d < e.d; }); float e = 0; for (int k = 0; k < kTaps; ++k) e += im[k].g * im[k].g; e = 1 / std::sqrt(e); for (int k = 0; k < kTaps; ++k) t[c][k] = {im[k].s, std::max(1, int(im[k].d * ms)), im[k].g * e};
    }
  }
};
}
class Reverb final : public Fx {
public:
  enum { Type, Decay, Size, Pre, Diffuse, EarlyDb, TailDb, LowMul, LowHz, HighMul, HighHz, ModDepth, ModRate, LowCut, HighCut, Width, Duck, Mix };
  static const ProcInfo& describe() {
    static const ProcInfo i{"reverb", "Reverb", "Space and time", Kind::Effect, {
      {"type", "Space", "", 0, 3, 1, Scale::Choice, {"Room", "Hall", "Plate", "Chamber"}, "Space"}, {"decay", "Decay", "s", .1f, 60, 2.2f, Scale::Log, {}, "Space"}, {"size", "Size", "%", 20, 200, 100, Scale::Linear, {}, "Space"}, {"pre", "Pre-delay", "ms", 0, 250, 12, Scale::Linear, {}, "Space"}, {"diffuse", "Density", "%", 0, 100, 100, Scale::Linear, {}, "Space"},
      {"early", "Early reflections", "dB", -48, 6, -9, Scale::Db, {}, "Balance"}, {"tail", "Tail", "dB", -48, 6, 0, Scale::Db, {}, "Balance"},
      {"lowmul", "Low decay", "x", .1f, 4, 1.15f, Scale::Log, {}, "Tone"}, {"lowhz", "Low split", "Hz", 40, 1000, 220, Scale::Log, {}, "Tone"}, {"highmul", "High decay", "x", .05f, 2, .45f, Scale::Log, {}, "Tone"}, {"highhz", "High split", "Hz", 1000, 16000, 5000, Scale::Log, {}, "Tone"},
      {"moddepth", "Movement", "%", 0, 100, 50, Scale::Linear, {}, "Movement"}, {"modrate", "Movement speed", "Hz", .02f, 4, .35f, Scale::Log, {}, "Movement"},
      {"lowcut", "Low cut", "Hz", 10, 1000, 70, Scale::Log, {}, "Output"}, {"highcut", "High cut", "Hz", 1000, 20000, 15000, Scale::Log, {}, "Output"}, {"width", "Width", "%", 0, 150, 100, Scale::Linear, {}, "Output"}, {"duck", "Duck under the dry sound", "dB", 0, 24, 0, Scale::Linear, {}, "Output"}, {"mix", "Mix", "%", 0, 100, 25, Scale::Linear, {}, "Output"}},
      false, "Rooms, halls, plates and chambers. Early reflections set how big and how near the space feels, the tail sets how long it rings."};
    return i;
  }
  Reverb() : Fx(describe(), 40) {}
  void prepare(double rate, int ch) override { base(rate); ch_ = std::clamp(ch, 1, kMaxCh); space_.prepare(rate, 300, 110); for (auto& l : in_) l.prepare(int(rate * .9)); eFade_ = int(rate * .06); clear(); }
  double tail() const override { return get(Decay) * std::max({1.f, get(LowMul), get(HighMul)}) * 1.3 + get(Pre) * .001 + .3; }
  void clear() override { space_.clear(); for (auto& l : in_) l.clear(); for (int c = 0; c < kMaxCh; ++c) { lc_[c] = hc_[c] = {}; ep_[c] = {}; } env_ = 0; eAt_ = 0; }
  void process(Block& b) override {
    bool first = pull(); int n = b.frames, ch = std::min(b.channels, kMaxCh); int type = choice(Type); float size = r(Size).to * .01f;
    if (first || type != type_ || size != size_) { type_ = type; size_ = size; static const SpaceShape sh[4] = {{11, 43, {2.3f, 6, 13, 21}}, {41, 127, {6, 15, 31, 52}}, {17, 67, {1.7f, 4.1f, 7.3f, 11}}, {23, 83, {3.5f, 9, 19, 31}}}; space_.shape(sh[type], size, first); if (first) { eCur_.make(type, size, rate_); eAt_ = 0; eNew_ = false; } else eNew_ = true; }
    if (!eAt_ && eNew_) { eNext_.make(type_, size_, rate_); eAt_ = 1; eNew_ = false; }
    if (first) preTap_.jump(int(get(Pre) * .001 * rate_)); else preTap_.set(int(get(Pre) * .001 * rate_));
    float key[] = {r(Decay).skip(n), r(LowMul).skip(n), r(HighMul).skip(n), r(LowHz).skip(n), r(HighHz).skip(n), size, float(type)}; if (first || std::memcmp(key, key_, sizeof key)) { std::memcpy(key_, key, sizeof key); space_.decay(key[0] * key[1], key[0], key[0] * key[2], key[3], key[4], false); if (first) lvl_.jump(space_.level()); }
    if (first) lvl_.prepare(rate_, 60); lvl_.set(space_.level()); space_.motion(r(ModDepth).skip(n) * .01f, r(ModRate).skip(n)); space_.diffusion(r(Diffuse).skip(n) * .01f);
    SvfK lk = SvfK::make(r(LowCut).skip(n) / float(rate_), .7071f), hk = SvfK::make(std::min(.46f, r(HighCut).skip(n) / float(rate_)), .7071f);
    alignas(32) float in[kMaxCh][kBlock], wet[kMaxCh][kBlock], er[kMaxCh][kBlock], gt[kBlock], ge[kBlock], mix[kBlock], duck[kBlock], wd[kBlock]; float* ip[kMaxCh]; float* wp[kMaxCh];
    int lfe = ch >= 6 && ch <= 14 && ch != 9 ? 3 : -1; FadeTap t0 = preTap_;
    for (int c = 0; c < ch; ++c) { for (int i = 0; i < n; ++i) in[c][i] = finite(b.ch[c][i]); in_[c].push(in[c], n); FadeTap t = t0; t.read(in_[c], n, in[c], n, eFade_); preTap_ = t; ip[c] = c == lfe ? zero_ : in[c]; wp[c] = wet[c]; }
    space_.process(ip, ch, wp, ch, n, nullptr); early(er, ch, n);
    for (int i = 0; i < n; ++i) { gt[i] = r(TailDb).next(); ge[i] = r(EarlyDb).next(); } r(Mix).fill(mix, n); r(Width).fill(wd, n);
    for (int i = 0; i < n; i += 8) { F8 k = f8(.166096405f); st(gt + i, fastExp2(ld(gt + i) * k) ); st(ge + i, fastExp2(ld(ge + i) * k)); } for (int i = 0; i < n; ++i) gt[i] *= lvl_.next();
    float up = 1 - std::exp(-1.f / float(rate_ * .005)), dn = 1 - std::exp(-1.f / float(rate_ * .18));
    for (int i = 0; i < n; ++i) { float p = 0; for (int c = 0; c < ch; ++c) p = std::max(p, std::fabs(finite(b.ch[c][i]))); env_ += (p - env_) * (p > env_ ? up : dn); float dk = r(Duck).next(); duck[i] = dk > 0 ? fastDbToGain(-dk * std::min(1.f, env_ * 4)) : 1.f; }
    float hp = Pole::gain(std::min(.4f, 9000.f / float(rate_)));
    for (int c = 0; c < ch; ++c) { if (c == lfe) continue; for (int i = 0; i < n; ++i) wet[c][i] = hc_[c].low(lc_[c].high(wet[c][i] * gt[i] + ep_[c].low(er[c][i], hp) * ge[i], lk), hk) * duck[i]; }
    for (int c = 0; c + 1 < ch; c += 2) { if (c == lfe || c + 1 == lfe) continue; for (int i = 0; i < n; ++i) { float m = .5f * (wet[c][i] + wet[c + 1][i]), s = .5f * (wet[c][i] - wet[c + 1][i]) * wd[i] * .01f; wet[c][i] = m + s; wet[c + 1][i] = m - s; } }
    for (int c = 0; c < ch; ++c) { if (c == lfe) continue; float* o = b.ch[c]; for (int i = 0; i < n; ++i) { float m = mix[i] * .01f; o[i] = finite(o[i]) * (1 - m) + wet[c][i] * m; } }
  }
private:
  void early(float er[][kBlock], int ch, int n) {
    int pre = preTap_.cur; auto run = [&](const Early& e, float* o, int c) { std::memset(o, 0, sizeof(float) * size_t(n)); for (auto& t : e.t[c]) { const float* x; alignas(32) float tmp[kBlock]; const Line& l = in_[ch == 1 ? 0 : (c & ~1) + t.src < ch ? (c & ~1) + t.src : c]; l.read(n + pre + t.d, tmp, n); x = tmp; for (int i = 0; i < n; ++i) o[i] += t.g * x[i]; } };
    for (int c = 0; c < ch; ++c) run(eCur_, er[c], c); if (!eAt_) return; alignas(32) float o[kBlock]; for (int c = 0; c < ch; ++c) { run(eNext_, o, c); for (int i = 0; i < n; ++i) { float x = std::min(1.f, float(eAt_ + i) / float(eFade_)) * .25f; er[c][i] = er[c][i] * fastCos(x) + o[i] * fastSin(x); } } eAt_ += n; if (eAt_ > eFade_) { eCur_ = eNext_; eAt_ = 0; }
  }
  int ch_ = 2, type_ = -1, eAt_ = 0, eFade_ = 1; bool eNew_ = false; float size_ = 0, env_ = 0, key_[7]{}; Space space_; Line in_[kMaxCh]; FadeTap preTap_; Early eCur_, eNext_; Ramp lvl_; Svf lc_[kMaxCh], hc_[kMaxCh]; Pole ep_[kMaxCh]; float zero_[kBlock]{};
};
REGISTER_PROC(Reverb)
static std::vector<Preset> reverbPresets() {
  return {
    {"Small room", {"room", "natural", "dialogue"}, {{"type", 0}, {"decay", .45f}, {"size", 80}, {"pre", 2}, {"early", -4}, {"tail", -4}, {"highmul", .6f}, {"mix", 20}}, {}},
    {"Living room", {"room", "natural", "dialogue"}, {{"type", 0}, {"decay", .6f}, {"size", 130}, {"pre", 0}, {"early", -2}, {"tail", -6}, {"lowmul", .8f}, {"highmul", .35f}, {"highcut", 7000}, {"mix", 25}}, {}},
    {"Tiled bathroom", {"room", "bright", "post"}, {{"type", 0}, {"decay", 1.3f}, {"size", 60}, {"pre", 0}, {"early", 0}, {"highmul", .95f}, {"highhz", 8000}, {"lowmul", .6f}, {"lowcut", 180}, {"mix", 35}}, {}},
    {"Concert hall", {"hall", "music"}, {{"type", 1}, {"decay", 2.4f}, {"size", 115}, {"pre", 22}, {"early", -8}, {"mix", 25}}, {}},
    {"Cathedral", {"hall", "long", "big"}, {{"type", 1}, {"decay", 7.5f}, {"size", 190}, {"pre", 45}, {"early", -16}, {"lowmul", 1.3f}, {"highmul", .3f}, {"highhz", 3500}, {"mix", 40}}, {}},
    {"Vocal plate", {"plate", "voice", "bright"}, {{"type", 2}, {"decay", 1.7f}, {"pre", 25}, {"early", -48}, {"lowmul", .6f}, {"highmul", .75f}, {"highhz", 7000}, {"lowcut", 220}, {"mix", 22}}, {}},
    {"Snare plate", {"plate", "drums"}, {{"type", 2}, {"decay", 1.1f}, {"size", 70}, {"pre", 0}, {"early", -30}, {"lowcut", 300}, {"highmul", .8f}, {"mix", 30}}, {}},
    {"Warm chamber", {"chamber", "music", "warm"}, {{"type", 3}, {"decay", 1.8f}, {"pre", 14}, {"early", -7}, {"highmul", .35f}, {"highhz", 4000}, {"highcut", 9000}, {"mix", 25}}, {}},
    {"Stone corridor", {"chamber", "post", "dark"}, {{"type", 3}, {"decay", 2.6f}, {"size", 160}, {"pre", 5}, {"early", -2}, {"lowmul", 1.4f}, {"highmul", .4f}, {"diffuse", 55}, {"mix", 40}}, {}},
    {"Endless drone space", {"hall", "long", "ambient"}, {{"type", 1}, {"decay", 40}, {"size", 200}, {"early", -48}, {"lowmul", .8f}, {"highmul", .25f}, {"moddepth", 100}, {"mix", 60}}, {}},
    {"Clear under speech", {"hall", "dialogue", "ducking"}, {{"type", 1}, {"decay", 2}, {"pre", 40}, {"early", -20}, {"lowcut", 250}, {"duck", 12}, {"mix", 30}}, {}}};
}
REGISTER_PRESETS("reverb", reverbPresets)
} // namespace daw
