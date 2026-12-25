#pragma once
// Decoded audio the engine reads straight from memory: interleaved 32-bit float, held in RAM or mapped from disk.
#include "core/model.h"
#include <atomic>
#include <mutex>
#include <unordered_map>
namespace daw {
class Pcm {
public:
  virtual ~Pcm() = default;
  int channels = 0; int64_t frames = 0; double rate = 48000; const float* data = nullptr;
  // Asks the system to have this range in memory soon. Any thread except the audio thread.
  virtual void want(int64_t from, int64_t count) const {}
};
using PcmPtr = std::shared_ptr<const Pcm>;
PcmPtr makePcm(std::vector<float> interleaved, int channels, double rate);
// Maps a 32-bit float WAV or RF64 file written by this program. Null and a reason if it cannot.
PcmPtr mapPcm(const std::string& path, std::string* err = nullptr);
bool writeFloatWav(const std::string& path, const float* interleaved, int channels, int64_t frames, double rate, std::string* err = nullptr);
class MediaPool { // finds the audio for a media id; safe from any thread but the audio thread
public:
  void put(Id id, PcmPtr p) { std::lock_guard l(m_); map_[id] = std::move(p); }
  PcmPtr get(Id id) const { std::lock_guard l(m_); auto i = map_.find(id); return i == map_.end() ? nullptr : i->second; }
  void clear() { std::lock_guard l(m_); map_.clear(); }
private:
  mutable std::mutex m_; std::unordered_map<Id, PcmPtr> map_;
};
} // namespace daw
