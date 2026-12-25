#pragma once
// Getting pictures of the sound from the audio thread to the screen. Nobody ever waits: the audio thread overwrites, the screen takes what is newest.
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <memory>
#include <type_traits>
namespace daw::dsp {
// The newest complete T. One writer, one reader: writer fills back() and calls publish(); reader calls read().
template <class T> class Snapshot {
public:
  T& back() { return b_[w_]; }
  void publish() { w_ = mid_.exchange(uint8_t(w_ | 4), std::memory_order_acq_rel) & 3; }
  bool fresh() const { return mid_.load(std::memory_order_relaxed) & 4; }
  const T& read() { if (fresh()) r_ = mid_.exchange(r_, std::memory_order_acq_rel) & 3; return b_[r_]; } // stays valid until the next read()
private:
  std::array<T, 3> b_{}; uint8_t w_ = 0, r_ = 1; std::atomic<uint8_t> mid_{2};
};
// A stream of small records (level, gain reduction, ...). Readers keep their own place, so several screens can follow one stream; a slow reader skips ahead.
template <class T, int N> class Feed {
  static_assert(std::has_single_bit(unsigned(N)) && std::is_trivially_copyable_v<T> && sizeof(T) % 4 == 0);
  static constexpr size_t W = sizeof(T) / 4; using Raw = std::array<uint32_t, W>;
public:
  void push(const T& v) { uint64_t w = n_.load(std::memory_order_relaxed); Raw r = std::bit_cast<Raw>(v); start_.store(w + 1, std::memory_order_relaxed); std::atomic_thread_fence(std::memory_order_release); auto& c = a_[size_t(w % N)]; for (size_t k = 0; k < W; ++k) c[k].store(r[k], std::memory_order_relaxed); n_.store(w + 1, std::memory_order_release); }
  uint64_t count() const { return n_.load(std::memory_order_acquire); }
  // Copies what arrived since place (up to most, newest kept) and moves place on. Returns how many.
  int read(uint64_t& place, T* out, int most) const {
    uint64_t end = count(), from = std::max(place, end > uint64_t(N) ? end - uint64_t(N) : 0); from = std::max(from, end > uint64_t(most) ? end - uint64_t(most) : 0); int got = 0;
    for (uint64_t k = from; k < end; ++k) { Raw r; auto& c = a_[size_t(k % N)]; for (size_t j = 0; j < W; ++j) r[j] = c[j].load(std::memory_order_relaxed); out[got++] = std::bit_cast<T>(r); }
    std::atomic_thread_fence(std::memory_order_acquire); uint64_t s = start_.load(std::memory_order_relaxed); int lost = int(std::clamp<int64_t>(int64_t(s) - int64_t(N) - int64_t(from), 0, got)); // overwritten while copying
    if (lost) { std::move(out + lost, out + got, out); got -= lost; } place = end; return got;
  }
private:
  std::array<std::array<std::atomic<uint32_t>, W>, N> a_{}; std::atomic<uint64_t> n_{0}, start_{0};
};
// The last stretch of audio for scopes and spectrum displays. The audio thread copies only while a screen keeps asking.
class Tap {
public:
  void prepare(int channels, int frames) { ch_ = channels; size_ = int(std::bit_ceil(unsigned(std::max(frames, 256)))); b_.reset(new std::atomic<float>[size_t(ch_) * size_t(size_)]()); n_ = 0; start_ = 0; }
  void want() { hot_.store(1 << 16, std::memory_order_relaxed); } // the screen calls this every frame it draws
  bool wanted() const { return hot_.load(std::memory_order_relaxed) > 0; }
  void push(const float* const* x, int channels, int frames) { // audio thread; at most half the ring at once
    int h = hot_.load(std::memory_order_relaxed); if (h <= 0 || !b_) return; hot_.compare_exchange_strong(h, h - frames, std::memory_order_relaxed); uint64_t w = n_.load(std::memory_order_relaxed); start_.store(w + uint64_t(frames), std::memory_order_relaxed); std::atomic_thread_fence(std::memory_order_release);
    for (int c = 0; c < ch_; ++c) { auto* d = b_.get() + size_t(c) * size_t(size_); const float* s = x[std::min(c, channels - 1)]; for (int i = 0; i < frames; ++i) d[size_t((w + uint64_t(i)) & uint64_t(size_ - 1))].store(s[i], std::memory_order_relaxed); } n_.store(w + uint64_t(frames), std::memory_order_release);
  }
  int channels() const { return ch_; } int frames() const { return size_; } uint64_t count() const { return n_.load(std::memory_order_acquire); }
  // Copies `frames` samples of one channel ending at sample number `end` (count() is the newest). False if they are gone or not there yet.
  bool read(int c, uint64_t end, int frames, float* out) const {
    if (!b_ || c >= ch_ || frames > size_ || end > count() || end < uint64_t(frames)) return false; auto* d = b_.get() + size_t(c) * size_t(size_); for (int i = 0; i < frames; ++i) out[i] = d[size_t((end - uint64_t(frames) + uint64_t(i)) & uint64_t(size_ - 1))].load(std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_acquire); return start_.load(std::memory_order_relaxed) <= end - uint64_t(frames) + uint64_t(size_);
  }
private:
  std::unique_ptr<std::atomic<float>[]> b_; int ch_ = 0, size_ = 0; std::atomic<uint64_t> n_{0}, start_{0}; std::atomic<int> hot_{0};
};
} // namespace daw::dsp
