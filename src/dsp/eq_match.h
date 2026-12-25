#pragma once
// EQ match, visible to its display: two learned spectra on a fixed set of points and the curve between them.
#include "dsp/eq_fir.h"
#include <array>
namespace daw {
class EqMatch final : public Processor, public EqScreen {
public:
  static constexpr int kPoints = 160; static double freqAt(int p) { return 20 * std::pow(2., 9.96578428 * p / (kPoints - 1)); } // 20 Hz to 20 kHz
  enum { LearnSrc, LearnRef, From, Amount, Width, Most, Lo, Hi, Phase, Out };
  static const ProcInfo& describe(); EqMatch();
  void prepare(double rate, int ch) override; void reset() override; void process(Block& b) override; int latency() const override;
  Json saveState() const override; void loadState(const Json& j) override; // {"source": [dB...], "reference": [dB...]}
  void curve(float* db) const; // kPoints values
  struct Side { std::array<std::atomic<float>, size_t(kPoints)> db{}; std::atomic<bool> known{false}; dsp::Buf ring, pow; int at = 0, count = 0; bool was = false; };
  const Side& source() const { return src_; } const Side& reference() const { return ref_; }
private:
  void learn(Side& s, const float* const* x, int ch, int from, int n, bool want); void redraw();
  double rate_ = 48000; int size_ = 4096; bool fresh_ = true; uint32_t seen_ = 0; std::atomic<uint32_t> version_{1}; float was_[6]{}; Side src_, ref_; MatrixFir fir_; FirDesigner des_; dsp::Buf mag_, tap_, win_, x_, re_, im_; std::unique_ptr<dsp::RealFft> f_; dsp::Grid<128> grid_; dsp::Smooth out_;
};
} // namespace daw
