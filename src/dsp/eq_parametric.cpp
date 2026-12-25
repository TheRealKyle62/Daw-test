// Parametric EQ (eight bands) and the high and low-pass filter.
#include "dsp/eq_core.h"
#include "dsp/presets.h"
namespace daw {
using namespace dsp;
namespace {
class ParametricEq final : public Processor, public EqScreen {
public:
  static constexpr int Out = kEqBands * kEqFields, Listen = Out + 1;
  static const ProcInfo& describe() {
    static const ProcInfo i = [] { ProcInfo p{"eq", "Equaliser", "EQ", Kind::Effect, {}, false, "Eight bands that follow analogue curves right up to the top, with no delay."}; addEqParams(p.params, kEqBands); p.params.push_back({"out", "Output", "dB", -30, 30, 0, Scale::Db, {}, "Output"}); p.params.push_back({"listen", "Listen to band", "", 0, 8, 0, Scale::Choice, {"Off", "1", "2", "3", "4", "5", "6", "7", "8"}, "Output"}); return p; }(); return i;
  }
  ParametricEq() : Processor(describe()) {}
  void prepare(double rate, int ch) override { bank_.prepare(rate, ch); ear_.prepare(rate); out_.setTime(.01, rate); before.prepare(2, 65536); after.prepare(2, 65536); reset(); }
  void reset() override { bank_.reset(); grid_.reset(); ear_.reset(); fresh_ = true; }
  void process(Block& b) override {
    before.push(b.ch, b.channels, b.frames); for (int k = 0; k < kEqBands; ++k) bank_.set(k, readEqBand(*this, 0, k));
    grid_.run(b.frames, [&](int from, int n, bool first) { bank_.run(b.ch, b.channels, from, n, first); });
    out_.target(fastDbToGain(get(Out))); if (fresh_) { out_.snap(out_.goal()); fresh_ = false; } applyGain(out_, b.ch, b.channels, b.frames);
    int l = choice(Listen); if (l) { EqBand e = readEqBand(*this, 0, l - 1); ear_.set(true, e.freq, std::max(e.q, 1.f), e.type == EqType::LowShelf || e.type == EqType::LowCut, e.type == EqType::HighShelf || e.type == EqType::HighCut); } else ear_.set(false, 0, 0); ear_.run(b.ch, b.channels, b.frames); after.push(b.ch, b.channels, b.frames);
  }
private:
  EqBank bank_; Grid<kEqCell> grid_; Smooth out_; EqListen ear_; bool fresh_ = true;
};
REGISTER_PROC(ParametricEq)

class CutFilter final : public Processor, public EqScreen {
public:
  enum { HpOn, HpFreq, HpSlope, HpQ, LpOn, LpFreq, LpSlope, LpQ, Place, Out };
  static const ProcInfo& describe() {
    static const std::vector<std::string> sl{"6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct"};
    static const ProcInfo i{"filter", "High and Low-pass Filter", "EQ", Kind::Effect,
      {{"hpOn", "On", "", 0, 1, 1, Scale::Toggle, {}, "High-pass"}, {"hp", "Frequency", "Hz", 10, 20000, 80, Scale::Log, {}, "High-pass"}, {"hpSlope", "Slope", "", 0, 5, 3, Scale::Choice, sl, "High-pass"}, {"hpQ", "Resonance", "", .3f, 12, .71f, Scale::Log, {}, "High-pass"},
       {"lpOn", "On", "", 0, 1, 0, Scale::Toggle, {}, "Low-pass"}, {"lp", "Frequency", "Hz", 20, 30000, 12000, Scale::Log, {}, "Low-pass"}, {"lpSlope", "Slope", "", 0, 5, 3, Scale::Choice, sl, "Low-pass"}, {"lpQ", "Resonance", "", .3f, 12, .71f, Scale::Log, {}, "Low-pass"},
       {"place", "Channels", "", 0, 4, 0, Scale::Choice, {"Stereo", "Left", "Right", "Mid", "Side"}, "Output"}, {"out", "Output", "dB", -30, 30, 0, Scale::Db, {}, "Output"}}, false, "Takes away low or high sound, from gentle to 48 dB per octave."}; return i;
  }
  CutFilter() : Processor(describe()) {}
  void prepare(double rate, int ch) override { bank_.prepare(rate, ch); out_.setTime(.01, rate); before.prepare(2, 65536); after.prepare(2, 65536); reset(); }
  void reset() override { bank_.reset(); grid_.reset(); fresh_ = true; }
  EqBand band(int k) const { int i = k ? LpOn : HpOn; EqBand e; e.on = on(i); e.type = k ? EqType::HighCut : EqType::LowCut; e.freq = get(i + 1); e.slope = choice(i + 2); e.q = get(i + 3); e.place = EqPlace(choice(Place)); return e; }
  void process(Block& b) override {
    before.push(b.ch, b.channels, b.frames); bank_.set(0, band(0)); bank_.set(1, band(1)); grid_.run(b.frames, [&](int from, int n, bool first) { bank_.run(b.ch, b.channels, from, n, first); });
    out_.target(fastDbToGain(get(Out))); if (fresh_) { out_.snap(out_.goal()); fresh_ = false; } applyGain(out_, b.ch, b.channels, b.frames); after.push(b.ch, b.channels, b.frames);
  }
private:
  EqBank bank_; Grid<kEqCell> grid_; Smooth out_; bool fresh_ = true;
};
REGISTER_PROC(CutFilter)
}
} // namespace daw
