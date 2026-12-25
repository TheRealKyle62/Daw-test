#pragma once
// The part every synth here shares: notes and voices, MPE, glide, three envelopes, two slow oscillators, the modulation list, the
// filter and the output. A synth adds its own sound source by writing osc(). Voices run eight side by side, one per AVX2 lane.
#include "dsp/fx_util.h"
#include "dsp/presets.h"
namespace daw::inst {
using namespace fxu;
constexpr int kGroups = 6, kSlots = kGroups * 8; // more slots than notes, so a voice that has to go can fade while its place is taken

struct EnvK { float a = 1, d = 1, s = 1, r = 1, kill = 1; static EnvK make(float a, float d, float s, float r, float cell); }; // times in seconds, s 0..1, cell: seconds between steps
struct Env { // attack bends over towards full, decay and release fall evenly in dB
  uint8_t st = 0; float v = 0; // 0 idle, 1 attack, 2 decay and hold, 3 release, 4 quick fade
  void on(bool zero) { st = 1; if (zero) v = 0; } void off() { if (st && st < 4) st = 3; } void kill() { if (st) st = 4; }
  float step(const EnvK& k, float part) {
    switch (st) { case 1: v += (1.3f - v) * std::min(1.f, k.a * part); if (v >= 1) { v = 1; st = 2; } break; case 2: v += (k.s - v) * std::min(1.f, k.d * part); break; case 3: v += (-.0004f - v) * std::min(1.f, k.r * part); if (v <= 0) { v = 0; st = 0; } break; case 4: v -= k.kill * part; if (v <= 0) { v = 0; st = 0; } break; default: v = 0; } return v; }
};
enum Common { Volume, Width, Voices, Mode, Glide, BendRange, Mpe, Velo, Drift, FType, Cutoff, Reso, FDrive, FTrack, FEnv, LowCutHz, E1, L1 = E1 + 12, M1 = L1 + 12, kCommon = M1 + 24 };
enum Src { SrcOff, SrcVelocity, SrcKey, SrcWheel, SrcPressure, SrcSlide, SrcEnv2, SrcEnv3, SrcLfo1, SrcLfo2, SrcRandom, SrcBend, kSrc };
enum Dst { DstOff, DstPitch, DstP1, DstP2, DstP3, DstL1, DstL2, DstL3, DstNoise, DstS1, DstS2, DstFm, DstDetune, DstCutoff, DstReso, DstLevel, DstPan, DstLfo1, kDst };
struct Mod { int src, dst; float amt; }; // for presets
// Names for DstP1 .. DstDetune differ from synth to synth. An empty name means this synth has no such target, and it is left out of the lists.
std::vector<ParamInfo> commonParams(const std::vector<std::string>& dstNames);
std::map<std::string, float> patch(std::map<std::string, float> p, const std::vector<Mod>& m = {}, const std::vector<std::string>* dstNames = nullptr); // dstNames: needed when the synth leaves targets out

class Synth : public Processor {
public:
  Synth(const ProcInfo& i, bool twice, const std::vector<std::string>* dstNames = nullptr);
  void prepare(double rate, int ch) override; void reset() override; void process(Block& b) override;
  int latency() const override { return os_ == 2 ? half_[0].latency() : 0; }
  double tail() const override { return get(E1 + 3) * 1.5 + .1; }
  int sounding() const { return shown_.load(std::memory_order_relaxed); } float envelopeAt(int which) const { return envShown_[which].load(std::memory_order_relaxed); } // for the screen: newest voice
protected:
  static constexpr int kSpan = 64; // most samples in one call of osc(), at the inner rate
  struct Slot { bool on = false, held = false, pedal = false; uint8_t key = 0, ch = 0; float vel = 0, note = 60, to = 60, poly = 0, rnd = 0; uint32_t age = 0; Env e[3]; Lfo l[2]; float since = 0; int layer = 0; };
  virtual void osc(int g, int n, F8* l, F8* r) = 0;                              // writes n samples for the eight voices of group g
  virtual void control(int g, F8 mask, F8 inv, bool start, float part) = 0;      // new targets for lanes in mask; they are to be reached after 1 / inv samples. part: length in cells
  virtual void begin(int slot) {}                                                // a new note took this slot: clear its phases
  virtual void ended(int slot) {}                                                // the note in this slot is over, or lost its place
  virtual int layers(int ch, int key, float vel) { return 1; }                   // how many slots a new note needs. slots_[slot].layer counts them
  virtual const EnvK* envelope(int slot) const { return nullptr; }               // a level envelope of its own
  virtual bool holds(int slot) const { return false; }                           // plays to its end whatever the key does
  virtual void released(int slot) {}                                             // the key came up
  void start(int ch, int key, float vel, int layer); void choke(int slot) { for (auto& e : slots_[slot].e) e.kill(); slots_[slot].held = slots_[slot].pedal = false; }
  float cell() const { return cellSec_; }
  virtual void block(const Transport& t) {}                                      // once per call of process()
  virtual bool hard(int k) const { return k == FType; }                          // switches that cannot glide. The sound dips for a few milliseconds while they change; read them with pick()
  int pick(int k) const { return latched_[size_t(k)]; }
  virtual bool wantsDip() const { return false; } virtual void dipped() {}      // the same dip for something bigger, such as a new wavetable
  virtual void done() {} virtual bool alive(int slot) const { return slots_[slot].e[0].st != 0; }
  struct Glider { F8 v{}, d{}; void to(F8 x, F8 mask, F8 inv, bool start) { v = start ? sel(mask, x, v) : v; d = sel(mask, (x - v) * inv, d); } F8 next() { v = v + d; return v; } }; // one control for eight voices, moving in a straight line
  float p(int k) const { return soft_[size_t(k)]; } // a parameter, smoothed
  F8 hz(F8 semis) const { return fastExp2((semis - f8(69)) * f8(1.f / 12)) * f8(440.f / inner_); } // cycles per inner sample
  Slot slots_[kSlots]; F8 mod_[kGroups][kDst]; F8 pitch_[kGroups]; // pitch_: glide, bend and pitch modulation in semitones
  double rate_ = 48000; float inner_ = 96000, cellSec_ = 0; int os_ = 2, cell_ = 16; Rng rng_; bool wantTwice_;
private:
  void handle(const Event& e); void noteOn(int ch, int key, float vel); void noteOff(int ch, int key); void quiet(bool now); void place(int s, int ch, int key, float vel, bool fresh, int layer = 0); void release(int s);
  void controls(int g, unsigned lanes, int left, bool start); void render(int n); template <int T> void filter(int g, int n, F8* l, F8* r); void output(int g, int n, const F8* l, const F8* r);
  bool shownNone() const { for (auto& s : slots_) if (s.on) return false; return true; }
  float bendOf(int ch) const; std::vector<float> soft_; std::vector<int> latched_, dst_; Ramp gate_; EnvK ek_[3]; Lfo free_[2]; float lfoInc_[2]{}; int at_ = 0; uint32_t age_ = 0; bool fresh_ = true, pedal_ = false; float bend_[16]{}, press_[16]{}, slide_[16]{}, wheel_ = 0; int newest_ = 0;
  uint8_t stack_[128]{}, stackCh_[128]{}; int held_ = 0; JumpWatch jump_; Halve half_[2]; Ramp vol_, wid_; alignas(32) float sum_[2][kBlock * 2];
  Glider cut_[kGroups], res_[kGroups], drv_[kGroups], ampL_[kGroups], ampR_[kGroups], low_[kGroups]; F8 f_[kGroups][2][6]; std::atomic<int> shown_{0}; int done_ = 0; float m1_[kSlots]{}, ekey_[3][4]{}; std::atomic<float> envShown_[3]{};
};
} // namespace daw::inst
