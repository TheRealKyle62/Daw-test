#pragma once
// Loudness as broadcasters and streaming services measure it: ITU-R BS.1770-4, EBU R 128, EBU Tech 3341 and 3342.
// One meter serves live display and whole files. After prepare() nothing here allocates, locks or throws,
// so add() is safe on the audio thread; read the results from one thread at a time, or between calls to add().
#include <array>
#include <cstdint>
#include <functional>
#include <vector>
namespace daw {
constexpr double kNoLoudness = -200; // LUFS or dB shown when there is nothing to measure yet (silence, or too short)

struct LoudnessResult {
  double integrated = kNoLoudness;    // LUFS over the whole programme, gated
  double range = 0;                   // LRA in LU
  double momentaryMax = kNoLoudness;  // LUFS, 400 ms window
  double shortMax = kNoLoudness;      // LUFS, 3 s window
  double truePeak = kNoLoudness;      // dBTP
  double samplePeak = kNoLoudness;    // dBFS
  int64_t frames = 0; double rate = 48000;
  // One value every 100 ms, in LUFS. Entry k is the window that ends (k + 1) * 0.1 s in. Only measureLoudness() fills these.
  std::vector<float> momentary, shortTerm, peak; // peak: true peak of that 100 ms in dBTP
  double peakToLoudness() const { return integrated > kNoLoudness && truePeak > kNoLoudness ? truePeak - integrated : 0; }
};

class LoudnessMeter {
public:
  static constexpr int kMaxChannels = 16;
  // weights: how much each channel counts. Empty picks them from the channel count, with the order
  // L R C LFE Ls Rs (Lrs Rrs, then heights): the LFE is left out and side surrounds count 1.5 dB more.
  void prepare(double rate, int channels, const std::vector<float>& weights = {});
  void reset();                                           // forget everything measured
  void add(const float* const* ch, int64_t frames);       // planar, any number of frames
  void addInterleaved(const float* x, int64_t frames);
  // Running values, refreshed every 100 ms of audio
  double momentary() const { return m_; }
  double shortTerm() const { return s_; }
  double momentaryMax() const { return mMax_; }
  double shortMax() const { return sMax_; }
  double integrated() const;                              // costs a pass over a small histogram, fine a few times a second
  double range() const;
  double truePeak() const;                                // dBTP, highest of all channels
  double truePeak(int channel) const;
  double samplePeak() const;
  int64_t frames() const { return frames_; }
  LoudnessResult result() const;
  // Called at the end of every 100 ms with momentary and short-term LUFS and the true peak inside it. Must be real-time safe if add() is.
  std::function<void(double momentary, double shortTerm, double truePeak)> onStep;
  static std::vector<float> defaultWeights(int channels);
private:
  static constexpr int kBins = 10000, kTaps = 32;         // histogram from -70 LUFS in steps of 0.01
  struct Bin { uint32_t n = 0; double e = 0; };
  void step(); void filterBlock(const float* const* ch, int frames); void peaks(const float* const* ch, int frames);
  double rate_ = 48000; int ch_ = 0, hop_ = 4800, at_ = 0, over_ = 4; int64_t frames_ = 0, steps_ = 0;
  std::array<double, 5> hs_{}, hp_{};                     // b0 b1 b2 a1 a2 of the two K-weighting stages
  alignas(32) double z_[kMaxChannels][4]{}; double w_[kMaxChannels]{}, sum_[kMaxChannels]{};
  std::array<double, 30> sub_{};                          // energy of the last thirty 100 ms pieces
  double m_ = kNoLoudness, s_ = kNoLoudness, mMax_ = kNoLoudness, sMax_ = kNoLoudness;
  std::vector<Bin> gate_, lra_;                           // momentary blocks for the gate, short-term blocks for the range
  alignas(32) float fir_[4][kTaps]{}; std::vector<float> hist_; // hist_: last kTaps samples and the current block, for each channel
  float tp_[kMaxChannels]{}, sp_[kMaxChannels]{}, tpStep_ = 0;
};

// Measures a whole buffer. progress gets 0..1 and returns false to stop early.
LoudnessResult measureLoudness(const float* interleaved, int channels, int64_t frames, double rate, const std::vector<float>& weights = {}, const std::function<bool(double)>& progress = {});
// Gain in dB that brings a programme to the wanted loudness without the true peak passing the ceiling.
double loudnessGain(const LoudnessResult& r, double targetLufs, double ceilingDbtp);
} // namespace daw
