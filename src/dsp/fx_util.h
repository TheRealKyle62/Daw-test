#pragma once
// Helpers shared by the creative effects and the instruments: smoothed controls, slow oscillators, delay memory,
// interpolation, oversampling, small filters, note lengths, and handing data to the audio thread without waiting.
#include "core/model.h"
#include "dsp/common/buffer.h"
#include "dsp/common/fastmath.h"
#include "dsp/processor.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <immintrin.h>
namespace daw::fxu {
using dsp::Buf; using dsp::Rng; using dsp::fastSin; using dsp::fastCos; using dsp::fastExp2; using dsp::fastLog2; using dsp::fastTanh; using dsp::fastTanPi; using dsp::fastDbToGain;
constexpr float kPi = 3.14159265358979f, kTau = 6.28318530717959f;

// Eight floats at a time. + - * / work on F8 directly.
using F8 = __m256; using I8 = __m256i;
inline F8 f8(float x) { return _mm256_set1_ps(x); }
inline F8 zero8() { return _mm256_setzero_ps(); }
inline F8 ld(const float* p) { return _mm256_loadu_ps(p); }
inline void st(float* p, F8 v) { _mm256_storeu_ps(p, v); }
inline F8 fma(F8 a, F8 b, F8 c) { return _mm256_fmadd_ps(a, b, c); }
inline F8 min8(F8 a, F8 b) { return _mm256_min_ps(a, b); }
inline F8 max8(F8 a, F8 b) { return _mm256_max_ps(a, b); }
inline F8 clamp8(F8 x, float lo, float hi) { return min8(max8(x, f8(lo)), f8(hi)); }
inline F8 abs8(F8 x) { return _mm256_andnot_ps(f8(-0.f), x); }
inline F8 sel(F8 mask, F8 yes, F8 no) { return _mm256_blendv_ps(no, yes, mask); }
inline F8 lt(F8 a, F8 b) { return _mm256_cmp_ps(a, b, _CMP_LT_OQ); }
inline F8 ge(F8 a, F8 b) { return _mm256_cmp_ps(a, b, _CMP_GE_OQ); }
inline F8 floor8(F8 x) { return _mm256_floor_ps(x); }
inline float sum8(F8 v) { __m128 a = _mm_add_ps(_mm256_castps256_ps128(v), _mm256_extractf128_ps(v, 1)); a = _mm_add_ps(a, _mm_movehl_ps(a, a)); return _mm_cvtss_f32(_mm_add_ss(a, _mm_movehdup_ps(a))); }
inline F8 ramp8() { return _mm256_setr_ps(0, 1, 2, 3, 4, 5, 6, 7); }
inline float fma1(float a, float b, float c) { return __builtin_fmaf(a, b, c); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float finite(float x) { return x == x && std::fabs(x) < 1e30f ? x : 0.f; } // something broken upstream must not stay inside a feedback loop for ever

inline const Transport& transport(const Block& b) { static const Transport none; return b.tr ? *b.tr : none; } // previews and tests may leave it out

// A control that glides to its new value in a straight line.
struct Ramp {
  float v = 0, to = 0, step = 0; int left = 0, len = 1;
  void prepare(double rate, double ms) { len = std::max(1, int(rate * ms * 0.001)); jump(to); }
  void jump(float x) { v = to = x; left = 0; step = 0; }
  void set(float x) { if (x == to) return; to = x; left = len; step = (to - v) / float(len); }
  float next() { if (left) { v += step; if (--left == 0) v = to; } return v; }
  float skip(int n) { n = std::min(n, left); v += step * float(n); left -= n; if (!left) v = to; return v; } // n samples on, for controls read once in a while
  bool still() const { return left == 0; }
  void fill(float* o, int n) { int i = 0; for (; i < n && left; ++i) o[i] = next(); for (; i < n; ++i) o[i] = v; }
};
// Base for the effects here: call pull() first in process() and every parameter arrives smoothed as r(k).
class Fx : public Processor {
public:
  explicit Fx(const ProcInfo& i, double ms = 20) : Processor(i), r_(i.params.size()), ms_(ms) {}
  void reset() override { fresh_ = true; clear(); }
protected:
  virtual void clear() = 0; // forget all sound
  void base(double rate) { rate_ = rate; for (auto& x : r_) x.prepare(rate, ms_); fresh_ = true; }
  bool pull() { bool f = fresh_; for (size_t k = 0; k < r_.size(); ++k) if (f) r_[k].jump(get(int(k))); else r_[k].set(get(int(k))); fresh_ = false; return f; } // true on the first block after a reset
  Ramp& r(int k) { return r_[size_t(k)]; }
  double rate_ = 48000; bool fresh_ = true;
private:
  std::vector<Ramp> r_; double ms_;
};
// Counts samples so that slow work always falls on the same ones, however the audio is cut up.
struct Grid { int at = 0; template <int N> bool due() const { return at % N == 0; } int run(int n, int cell) const { return std::min(n, cell - at % cell); } void step(int n, int cell) { at = (at + n) % cell; } };
// Notices a locate, a start or stop, and a loop going back to its beginning.
struct JumpWatch {
  int64_t next = -1; bool was = false;
  void reset() { next = -1; was = false; }
  bool step(const Transport& t, int frames) { bool j = t.jumped || t.playing != was || (t.playing && next >= 0 && t.pos != next); was = t.playing; next = t.playing ? t.pos + frames : -1; return j; }
};

// Note lengths for everything that follows the tempo.
inline const std::vector<std::string>& divNames() { static const std::vector<std::string> v{"4 bars", "2 bars", "1 bar", "1/2 dotted", "1/2", "1/2 triplet", "1/4 dotted", "1/4", "1/4 triplet", "1/8 dotted", "1/8", "1/8 triplet", "1/16 dotted", "1/16", "1/16 triplet", "1/32", "1/32 triplet", "1/64"}; return v; }
enum Div { Div4Bars, Div2Bars, DivBar, Div2d, Div2, Div2t, Div4d, Div4, Div4t, Div8d, Div8, Div8t, Div16d, Div16, Div16t, Div32, Div32t, Div64, kDivs };
inline double divBeats(int k, const Transport& t) { // in quarter notes
  static constexpr double b[kDivs] = {16, 8, 4, 3, 2, 4. / 3, 1.5, 1, 2. / 3, .75, .5, 1. / 3, .375, .25, 1. / 6, .125, 1. / 12, .0625};
  k = std::clamp(k, 0, kDivs - 1); return k <= DivBar && t.den > 0 && t.num > 0 ? b[k] * t.num / t.den : b[k];
}
inline double bpmOf(const Transport& t) { return t.bpm > 1 && t.bpm < 2000 ? t.bpm : 120; }
inline double divSeconds(int k, const Transport& t) { return divBeats(k, t) * 60 / bpmOf(t); }

// Slow oscillator shapes, -1..1 for a phase of 0..1.
enum Wave { Sine, Triangle, SawUp, SawDown, Square, Steps, Drift, kWaves };
inline const std::vector<std::string>& waveNames() { static const std::vector<std::string> v{"Sine", "Triangle", "Saw up", "Saw down", "Square", "Random steps", "Random drift"}; return v; }
inline float hashRandom(uint32_t n) { n = (n ^ 61u) ^ (n >> 16); n *= 9u; n ^= n >> 4; n *= 0x27d4eb2du; n ^= n >> 15; return float(int32_t(n)) * 4.656612873e-10f; } // same number in, same number out
struct Lfo {
  double phase = 0; uint32_t turn = 1, seed = 1; // turn counts whole cycles and picks the random values
  void reset(double p = 0) { phase = p - std::floor(p); turn = 1; }
  void step(double inc) { phase += inc; if (phase >= 1 || phase < 0) { double f = std::floor(phase); phase -= f; turn += uint32_t(int32_t(f)); } }
  void place(double cycles) { double f = std::floor(cycles); phase = cycles - f; turn = uint32_t(int64_t(f)) + 1; }
  float at(int wave, double offset = 0) const {
    double pp = phase + offset, fl = std::floor(pp); float p = float(pp - fl); uint32_t t = turn + uint32_t(int32_t(fl)) + seed * 7919u;
    switch (wave) {
    case Triangle: return p < .25f ? 4 * p : p < .75f ? 2 - 4 * p : 4 * p - 4;
    case SawUp: return 2 * p - 1; case SawDown: return 1 - 2 * p; case Square: return p < .5f ? 1.f : -1.f;
    case Steps: return hashRandom(t);
    case Drift: { float a = hashRandom(t), b = hashRandom(t + 1); return a + (b - a) * p * p * (3 - 2 * p); }
    default: return fastSin(p); }
  }
};

// Windowed-sinc interpolation between samples. Taps is 8, 16 or 32. Bright and clean where straight lines or cubics dull the top.
template <int Taps> class Sinc {
public:
  static constexpr int kRows = 512;
  Sinc(double cutoff, double beta) { // cutoff 1 is half the sample rate
    for (int r = 0; r <= kRows; ++r) { double f = double(r) / kRows, sum = 0, c[Taps]; for (int k = 0; k < Taps; ++k) { double d = double(k - Taps / 2 + 1) - f; c[k] = cutoff * dsp::sinc(cutoff * d) * dsp::kaiserAt(d / (Taps / 2), beta); sum += c[k]; } for (int k = 0; k < Taps; ++k) c_[r][k] = float(c[k] / sum); }
  }
  // x points at the sample just before the wanted place, f (0..1) says how far on. Reads x[-Taps/2+1] to x[Taps/2].
  float read(const float* x, float f) const {
    float p = f * kRows; int r = std::min(int(p), kRows - 1); F8 t = f8(p - float(r)), s = zero8(); const float *a = c_[r], *b = c_[r + 1]; x -= Taps / 2 - 1;
    for (int k = 0; k < Taps; k += 8) { F8 u = _mm256_load_ps(a + k), v = _mm256_load_ps(b + k); s = fma(fma(t, v - u, u), ld(x + k), s); } return sum8(s);
  }
  void read2(const float* x, const float* y, float f, float& a, float& b) const { // two channels at the same place
    float p = f * kRows; int r = std::min(int(p), kRows - 1); F8 t = f8(p - float(r)), s = zero8(), z = zero8(); const float *u = c_[r], *v = c_[r + 1]; x -= Taps / 2 - 1; y -= Taps / 2 - 1;
    for (int k = 0; k < Taps; k += 8) { F8 q = _mm256_load_ps(u + k), c = fma(t, _mm256_load_ps(v + k) - q, q); s = fma(c, ld(x + k), s); z = fma(c, ld(y + k), z); } s = _mm256_hadd_ps(s, z); s = _mm256_hadd_ps(s, s); __m128 w = _mm_add_ps(_mm256_castps256_ps128(s), _mm256_extractf128_ps(s, 1)); a = _mm_cvtss_f32(w); b = _mm_cvtss_f32(_mm_movehdup_ps(w));
  }
  const float* row(int r) const { return c_[r]; }
private:
  alignas(32) float c_[kRows + 1][Taps];
};
const Sinc<8>& sinc8();                  // error under -60 dB up to 10 kHz at 48 kHz, flat to about 15 kHz. Call once in prepare(), then keep the reference
const Sinc<16>& sinc16(double ratio);    // error under -84 dB up to 14 kHz at ratio 1. Ratios up to 8, for playing faster than recorded, keep out what would fold back
inline float cubic(const float* x, float f) { float a = x[-1], b = x[0], c = x[1], d = x[2]; return b + .5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a))); }

// Delay memory. The first samples are mirrored past the end, so wide reads never wrap in the middle.
class Line {
public:
  static constexpr int kGuard = 64;
  void prepare(int longest) { size_ = int(std::bit_ceil(unsigned(std::max(64, longest) + 2 * kGuard + kBlock))); mask_ = size_ - 1; b_.resize(size_t(size_ + kGuard)); w_ = 0; }
  void clear() { b_.clear(); w_ = 0; }
  int longest() const { return size_ - 2 * kGuard - kBlock; }
  void push(float x) { b_[size_t(w_)] = x; if (w_ < kGuard) b_[size_t(size_ + w_)] = x; w_ = (w_ + 1) & mask_; }
  void push(const float* x, int n) { for (int i = 0; i < n;) { int m = std::min(n - i, size_ - w_); std::memcpy(b_.data() + w_, x + i, size_t(m) * 4); if (w_ < kGuard) std::memcpy(b_.data() + size_ + w_, x + i, size_t(std::min(m, kGuard - w_)) * 4); w_ = (w_ + m) & mask_; i += m; } }
  const float* ptr(int d) const { return b_.data() + ((w_ - d) & mask_); } // d = 1 is the newest sample. Up to kGuard samples from here on can be read
  float at(int d) const { return *ptr(d); }
  void read(int d, float* o, int n) const { for (int i = 0; i < n;) { int p = (w_ - d + i) & mask_, m = std::min(n - i, size_ + kGuard - p); std::memcpy(o + i, b_.data() + p, size_t(m) * 4); i += m; } } // o[i] is what at(d - i) gives
  float cubicAt(float d) const { int i = int(std::ceil(d)); return cubic(ptr(i + 1) + 1, float(i) - d); }  // d of 2 or more, counted like at()
  float sincAt(const Sinc<8>& s, float d) const { int i = int(std::ceil(d)); return s.read(ptr(i + 3) + 3, float(i) - d); } // d of 5 or more
private:
  Buf b_; int size_ = 0, mask_ = 0, w_ = 0;
};

// Filters. fc is always frequency divided by sample rate.
struct Pole { // one pole, 6 dB per octave, steady while it is being moved
  float s = 0;
  static float gain(float fc) { float g = fastTanPi(std::clamp(fc, 1e-6f, .49f)); return g / (1 + g); }
  float low(float x, float g) { float v = (x - s) * g, y = v + s; s = y + v; return y; }
  float high(float x, float g) { return x - low(x, g); }
};
struct SvfK { float a1 = 1, a2 = 0, a3 = 0, k = 1.4142f; static SvfK make(float fc, float q) { float g = fastTanPi(std::clamp(fc, 1e-6f, .49f)); SvfK c; c.k = 1 / q; c.a1 = 1 / (1 + g * (g + c.k)); c.a2 = g * c.a1; c.a3 = g * c.a2; return c; } };
struct Svf { // two poles, 12 dB per octave
  float s1 = 0, s2 = 0; struct Out { float low, band, high; };
  Out tick(float x, const SvfK& c) { float v3 = x - s2, v1 = c.a1 * s1 + c.a2 * v3, v2 = s2 + c.a2 * s1 + c.a3 * v3; s1 = 2 * v1 - s1; s2 = 2 * v2 - s2; return {v2, v1, x - c.k * v1 - v2}; }
  float low(float x, const SvfK& c) { return tick(x, c).low; }
  float high(float x, const SvfK& c) { return tick(x, c).high; }
  float band(float x, const SvfK& c) { return c.k * tick(x, c).band; } // 0 dB at the centre
};
struct DcCut { float x1 = 0, y1 = 0; static float coef(double rate) { return float(1 - 6.2831853 * 8 / rate); } float tick(float x, float c) { float y = x - x1 + c * y1; x1 = x; y1 = y; return y; } }; // 8 Hz

// Runs a stage at 1, 2, 4 or 8 times the rate through linear-phase filters. Up and down again delays by latency() whole samples.
// halfStep: the work done at the high rate delays by half a sample there (averaged curves do), and the last filter makes up for it.
class Over {
public:
  void prepare(int factor, bool halfStep = false, int quality = 32); // quality: 16 for instruments, 32 where the very top matters
  void reset();
  int factor() const { return f_; } int latency() const { return lat_; }
  float* up(const float* x, int n);            // n * factor samples, valid until the next call. n up to kBlock
  void down(const float* y, float* out, int n); // y as long as up() gave
private:
  struct Stage { int k = 0, m = 0, extra = 0; Buf h, g; Buf ux, de, dn; };
  void half(Stage& s, int k); int f_ = 1, lat_ = 0, stages_ = 0; Stage s_[3]; Buf buf_[3], tmp_; bool even_ = false;
};
// Only the way down, for instruments that make their sound at twice the rate. The delay is latency() samples at the low rate.
class Halve {
public:
  void prepare(int k = 16); void reset(); int latency() const { return k_ - 1; }
  void run(const float* y, float* out, int n); // reads 2n samples, writes n. n up to kBlock
private:
  int k_ = 16; Buf h_, e_, o_;
};

// Gives objects to the audio thread without either side ever waiting. The audio thread never frees memory: what it has finished
// with goes on a list that the other side empties. T needs a member "T* retired = nullptr".
template <class T> class Handoff {
public:
  Handoff() = default; Handoff(const Handoff&) = delete; Handoff& operator=(const Handoff&) = delete;
  ~Handoff() { delete next_.load(); sweep(); }
  void publish(std::unique_ptr<T> p) { delete next_.exchange(p.release(), std::memory_order_acq_rel); sweep(); } // any thread but the audio thread
  T* take() { return next_.load(std::memory_order_relaxed) ? next_.exchange(nullptr, std::memory_order_acq_rel) : nullptr; } // audio thread: the newest object, now yours, or null
  void retire(T* p) { if (!p) return; p->retired = old_.load(std::memory_order_relaxed); while (!old_.compare_exchange_weak(p->retired, p, std::memory_order_release, std::memory_order_relaxed)) {} } // audio thread
  void sweep() { T* p = old_.exchange(nullptr, std::memory_order_acquire); while (p) { T* n = p->retired; delete p; p = n; } }
private:
  std::atomic<T*> next_{nullptr}, old_{nullptr};
};
} // namespace daw::fxu
