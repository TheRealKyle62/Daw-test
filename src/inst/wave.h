#pragma once
// Wavetables: up to 256 single cycles, each kept in versions with fewer and fewer partials so that no key can fold.
#include "inst/samples.h"
namespace daw::inst {
class WaveTable {
public:
  static constexpr int kMips = 11; std::string ref; int frames = 0; std::vector<std::vector<float>> cycles; // cycles: 2048 samples each, for the screen
  int log2len[kMips]{}; const float* at(int mip) const { return data_[size_t(mip)].data(); } // frame f starts at f * ((1 << log2len[mip]) + 1)
  static std::shared_ptr<const WaveTable> make(std::vector<std::vector<float>> cycles, std::string ref);
private:
  std::vector<float> data_[kMips];
};
using TablePtr = std::shared_ptr<const WaveTable>;
const std::vector<std::string>& builtInTables();                               // names for "wt:<name>"
TablePtr loadTable(const std::string& ref, int cycle = 0, std::string* err = nullptr); // a built-in name or any audio file. cycle: samples in one cycle, 0 works it out (2048 when the length allows, else the whole file is one cycle)
} // namespace daw::inst
