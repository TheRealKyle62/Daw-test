#pragma once
// Fourier transforms, AVX2, any power of two from 2 to 131072. Making one allocates; running one never does.
// One object must not be used by two threads at once (it owns scratch memory). Twiddle tables are shared.
#include "dsp/common/buffer.h"
#include <memory>
namespace daw::dsp {
struct FftTables;
class Fft { // complex, real and imaginary parts in separate arrays
public:
  explicit Fft(int n);
  int size() const { return n_; }
  void forward(const float* re, const float* im, float* outRe, float* outIm); // not scaled. out may equal in
  void inverse(const float* re, const float* im, float* outRe, float* outIm) { forward(im, re, outIm, outRe); } // not scaled: forward then inverse gives n times the input
private:
  friend class RealFft;
  void run(int src); // from scratch pair src to scratch pair 0
  int n_; std::shared_ptr<const FftTables> t_; Buf w_[4];
};
class RealFft { // n real samples to n/2 + 1 bins (0 is DC, n/2 is half the sample rate) and back
public:
  explicit RealFft(int n); // 4 to 131072
  int size() const { return n_; } int bins() const { return n_ / 2 + 1; }
  void forward(const float* x, float* re, float* im);       // not scaled: a sine of peak 1 on a bin reads n/2
  void inverse(const float* re, const float* im, float* x); // scaled, so inverse(forward(x)) is x. im of the first and last bin is ignored
private:
  int n_, m_; Fft f_; Buf wr_, wi_;
};
} // namespace daw::dsp
