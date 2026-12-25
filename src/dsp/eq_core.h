#pragma once
// Bands shared by every equaliser here: what a band is, the filters it turns into, its curve for the screen, and a bank that runs up to
// eight of them without clicks.
#include "dsp/common/buffer.h"
#include "dsp/common/filters.h"
#include "dsp/common/smooth.h"
#include "dsp/common/snapshot.h"
#include "dsp/processor.h"
namespace daw {
constexpr int kEqBands = 8, kEqCell = 32; // coefficients move on a grid of kEqCell samples
enum class EqType : uint8_t { Bell, LowShelf, HighShelf, LowCut, HighCut, Notch, BandPass, Tilt };
enum class EqPlace : uint8_t { Stereo, Left, Right, Mid, Side };
struct EqBand { bool on = false; EqType type = EqType::Bell; float freq = 1000, gain = 0, q = 0.71f; int slope = 1; EqPlace place = EqPlace::Stereo; bool operator==(const EqBand&) const = default; }; // slope: index into eqOrder
constexpr int eqOrder[6] = {1, 2, 3, 4, 6, 8}; // 6, 12, 18, 24, 36, 48 dB per octave
int designEqBand(const EqBand& b, double rate, dsp::SvfCoef out[4]); // how many sections
double eqBandDb(const EqBand& b, double freq, double rate);          // curve of the running filter
double eqBandAnalogDb(const EqBand& b, double freq);                 // the ideal curve, used by the linear phase EQ
inline bool eqHasGain(EqType t) { return t == EqType::Bell || t == EqType::LowShelf || t == EqType::HighShelf || t == EqType::Tilt; }
inline bool eqHasSlope(EqType t) { return t == EqType::LowCut || t == EqType::HighCut; }
// Adds the seven parameters of each band: on1 type1 freq1 gain1 q1 slope1 place1 ... In that order, so band k starts at first + 7 * k.
enum EqField { EqOn, EqKind, EqFreq, EqGain, EqQ, EqSlope, EqWhere, kEqFields };
void addEqParams(std::vector<ParamInfo>& p, int bands);
EqBand readEqBand(const Processor& p, int first, int k);

class EqBank {
public:
  void prepare(double rate, int channels);
  void reset();
  // Audio thread, once at the start of process(): new settings. Smoothing and type changes are taken care of.
  void set(int k, const EqBand& b);
  void push(int k, float gainDb) { b_[k].extra = gainDb; }     // moves the gain on top of the setting, from the next cell on, without smoothing (dynamic EQ)
  bool idle() const;                                           // nothing to do: every band off and settled
  void run(float* const* x, int channels, int from, int n, bool first); // a piece from dsp::Grid<kEqCell>
private:
  struct Sec { dsp::SvfCoef now, to; bool moving = false; };
  struct Band { EqBand want, have; dsp::Smooth f, g, q; dsp::Ramp wet; float wetFrom = 0, wetTo = 0; float extra = 0, extraDone = 0; int n = 0; Sec s[4]; bool live = false, dirty = true; };
  void cell(); void design(Band& b, bool snap);
  double rate_ = 48000; int at_ = 0; Band b_[kEqBands]; dsp::Svf8 st_[kEqBands][4][2]; bool fresh_ = true;
};
// What an equaliser offers the screen.
struct EqScreen {
  virtual ~EqScreen() = default;
  dsp::Tap before, after;                                      // two channels each
  virtual int eqBands() const { return kEqBands; } virtual int eqFirst() const { return 0; } // first parameter of band 1
  virtual float eqMoved(int) const { return 0; }               // dB a dynamic band is adding right now
  virtual bool eqAnalog() const { return false; }              // the curve is the ideal one (linear phase)
};
// Hears one band alone: a band-pass at its frequency replaces the output, faded in and out.
class EqListen {
public:
  void prepare(double rate) { rate_ = rate; w_.setTime(.006, rate); f_.setTime(.02, rate); reset(); }
  void reset() { for (auto& s : s_) s.reset(); w_.snap(0); }
  void set(bool on, float freq, float q, bool low = false, bool high = false) { w_.target(on ? 1.f : 0.f); if (on) { if (w_.value() == 0) f_.snap(dsp::fastLog2(freq)); else f_.target(dsp::fastLog2(freq)); q_ = q; low_ = low; high_ = high; } }
  void run(float* const* x, int channels, int n);
private:
  double rate_ = 48000; dsp::Ramp w_; dsp::Smooth f_; float q_ = 1; bool low_ = false, high_ = false; dsp::Svf8 s_[2];
};
} // namespace daw
