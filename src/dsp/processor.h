#pragma once
// One interface for every effect, instrument, MIDI effect and hosted plugin.
// REAL-TIME RULE: process(), reset() and set() run on the audio thread. No allocation, locks, files or exceptions there.
#include "core/json.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
namespace daw {
constexpr int kMaxCh = 16;    // 9.1.6 and third-order ambisonics
constexpr int kBlock = 128;   // the engine never asks for more frames than this at once
struct Event { // MIDI and notes, sorted by frame
  enum Kind : uint8_t { On, Off, CC, Bend, Pressure, PolyPressure, Program, AllOff };
  int32_t frame = 0; Kind kind = On; uint8_t ch = 0, num = 0; float v = 0; // v: velocity or value 0..1; Bend -1..1
};
struct EventList {
  static constexpr int kMax = 1024; Event e[kMax]; int n = 0;
  void clear() { n = 0; }
  bool add(const Event& x) { if (n >= kMax) return false; int k = n++; while (k > 0 && e[k - 1].frame > x.frame) { e[k] = e[k - 1]; --k; } e[k] = x; return true; }
};
struct Transport { bool playing = false, offline = false, jumped = false; int64_t pos = 0; double beat = 0, bpm = 120, rate = 48000; int num = 4, den = 4; double host = 0; int into = 0; }; // host: steady clock, in seconds, when the device asked for sound; into: frames already done of that request
struct Block {
  float* const* ch; int channels; int frames;          // processed in place, up to kBlock frames
  const float* const* side = nullptr; int sideChannels = 0; // sidechain, or null
  EventList* midi = nullptr;                            // MIDI effects rewrite this list
  const Transport* tr = nullptr;
};
enum class Scale : uint8_t { Linear, Log, Db, Toggle, Choice, Int };
struct ParamInfo { std::string id, name, unit; float min = 0, max = 1, def = 0; Scale scale = Scale::Linear; std::vector<std::string> choices; std::string section; };
enum class Kind : uint8_t { Effect, Instrument, MidiEffect, Analyser };
struct ProcInfo { std::string type, name, category; Kind kind = Kind::Effect; std::vector<ParamInfo> params; bool sidechain = false; std::string help; };
class Processor {
public:
  explicit Processor(const ProcInfo& i) : info_(&i), val_(new std::atomic<float>[i.params.size() + 1]) { for (size_t k = 0; k < i.params.size(); ++k) val_[k] = i.params[k].def; }
  virtual ~Processor() = default;
  const ProcInfo& info() const { return *info_; }
  virtual void prepare(double rate, int channels) = 0;  // not on the audio thread; may allocate. Called again if either changes
  virtual void reset() {}                               // forget all sound: delay tails, envelopes, voices
  virtual void process(Block& b) = 0;
  virtual int latency() const { return 0; }             // samples. Stable between prepare() and a parameter that says it changes it
  virtual double tail() const { return 0; }             // seconds of sound after the input stops
  virtual Json saveState() const { return {}; }         // anything that is not a plain parameter
  virtual void loadState(const Json&) {}                // main thread, while the audio thread may be in process(): swap safely
  virtual float meter(int which) const { return 0; }    // 0: gain reduction in dB (positive), others as the effect documents
  int find(const std::string& id) const { for (size_t k = 0; k < info_->params.size(); ++k) if (info_->params[k].id == id) return int(k); return -1; }
  void set(int k, float v) { auto& p = info_->params[size_t(k)]; val_[size_t(k)].store(v < p.min ? p.min : v > p.max ? p.max : v == v ? v : p.def, std::memory_order_relaxed); }
  float get(int k) const { return val_[size_t(k)].load(std::memory_order_relaxed); }
  bool on(int k) const { return get(k) >= 0.5f; }
  int choice(int k) const { return int(get(k) + 0.5f); }
protected:
  const ProcInfo* info_; std::unique_ptr<std::atomic<float>[]> val_;
};
using ProcFactory = std::function<std::unique_ptr<Processor>()>;
struct ProcEntry { ProcInfo info; ProcFactory make; };
// Built-in processors register themselves: put REGISTER_PROC(MyClass) in the .cpp. MyClass needs static const ProcInfo& describe().
class ProcRegistry {
public:
  static ProcRegistry& get();
  void add(ProcInfo i, ProcFactory f);
  std::unique_ptr<Processor> make(const std::string& type) const; // null when unknown
  const ProcInfo* find(const std::string& type) const;
  std::vector<const ProcInfo*> all() const;
private:
  std::vector<std::unique_ptr<ProcEntry>> v_;
};
struct ProcReg { ProcReg(ProcInfo i, ProcFactory f) { ProcRegistry::get().add(std::move(i), std::move(f)); } };
#define REGISTER_PROC(C) static ProcReg reg_##C(C::describe(), [] { return std::unique_ptr<Processor>(new C()); });
} // namespace daw
