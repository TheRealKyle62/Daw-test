#pragma once
// Sample rate conversion for files: a long windowed sinc, worked out as one independent dot product per output sample,
// so the result is identical however the audio is cut into blocks. Flat to 20.5 kHz at 44.1 kHz, everything that would
// alias or image is more than 130 dB down, and the output lines up with the input to a fraction of a sample.
#include <cstdint>
#include <memory>
#include <vector>
namespace daw {
class Resampler {
public:
  Resampler(double inRate, double outRate, int channels);
  void push(const float* interleaved, int64_t frames, std::vector<float>& out); // appends what is ready, interleaved
  void finish(std::vector<float>& out);                                         // the rest. Total length is framesOut(everything pushed)
  static int64_t framesOut(int64_t framesIn, double inRate, double outRate);
  bool passThrough() const { return up_ == down_; }
private:
  void run(std::vector<float>& out, int64_t limit);
  struct Table; std::shared_ptr<const Table> t_;
  int ch_ = 1; int64_t up_ = 1, down_ = 1;       // output:input rate in lowest terms
  std::vector<std::vector<float>> h_; size_t have_ = 0; // history for each channel
  int64_t base_ = 0, at_ = 0, phase_ = 0, in_ = 0, made_ = 0; // base_: input frame held in h_[c][0]
};
std::vector<float> resample(const float* interleaved, int channels, int64_t frames, double inRate, double outRate);
} // namespace daw
