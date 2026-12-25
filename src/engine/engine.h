#pragma once
// The mixer engine. The main thread publishes sessions; the audio thread plays them; neither ever waits for the other.
#include "core/model.h"
#include "dsp/processor.h"
#include "engine/pcm.h"
#include <array>
#include <mutex>
#include <semaphore>
#include <thread>
#include <unordered_map>
namespace daw {
template <class T, int N> class Ring { // one writer, one reader
public:
  bool push(const T& v) { uint32_t w = w_.load(std::memory_order_relaxed); if (w - r_.load(std::memory_order_acquire) >= N) return false; a_[w % N] = v; w_.store(w + 1, std::memory_order_release); return true; }
  bool pop(T& v) { uint32_t r = r_.load(std::memory_order_relaxed); if (r == w_.load(std::memory_order_acquire)) return false; v = a_[r % N]; r_.store(r + 1, std::memory_order_release); return true; }
private:
  std::array<T, N> a_{}; alignas(64) std::atomic<uint32_t> w_{0}; alignas(64) std::atomic<uint32_t> r_{0};
};
struct Meter { // written by the audio thread; the screen takes the peak since it last looked
  std::array<std::atomic<float>, kMaxCh> peak{}, rms{}; std::atomic<bool> clip{false}; std::atomic<int> channels{0};
  float take(int c) { return peak[size_t(c)].exchange(0, std::memory_order_relaxed); }
};
struct CaptureSink { // recording and analysis hook. Runs on the audio thread
  virtual ~CaptureSink() = default;
  virtual void block(const float* const* in, int inCh, int frames, const Transport& t) = 0;
};
struct EngineStats { std::atomic<float> load{0}, peakLoad{0}; std::atomic<uint32_t> overruns{0}; std::atomic<int> latency{0}, nodes{0}; };
struct Graph; struct NodeState; struct EdgeState; struct ProcSlot;
class Engine {
public:
  explicit Engine(const MediaPool& pool, int threads = -1, bool offline = false); // threads: helpers besides the audio thread, -1 picks
  ~Engine();
  // Main thread
  void prepare(double rate, int outChannels);   // before the first process(), or while the device is stopped
  void setSession(SessionPtr s);
  void play(); void stop(); void locate(int64_t pos); void setLoop(bool on, int64_t a, int64_t b);
  void midi(Id track, Event e);                 // live notes, from any thread but the audio thread. Played e.frame samples into the next request from the device
  std::shared_ptr<Processor> processor(Id insert) const; // for editors and meters
  std::shared_ptr<Meter> meter(Id track) const;
  void setCapture(CaptureSink* s) { capture_.store(s, std::memory_order_release); }
  void collect();                               // call a few times a second: frees retired graphs, prefetches audio
  std::vector<std::string> problems() const { return problems_; } // feedback loops, unknown effects
  int trackLatency(Id track) const;             // samples of compensation shown per track
  // Any thread
  bool playing() const { return playing_.load(std::memory_order_relaxed); }
  int64_t position() const { return pos_.load(std::memory_order_relaxed); } // next sample to be mixed
  EngineStats stats;
  // Audio thread. Planar buffers, any number of frames. out is overwritten.
  void process(const float* const* in, int inCh, float* const* out, int outCh, int frames);
private:
  struct Cmd { enum T : uint8_t { Play, Stop, Locate, Loop } t; bool on; int64_t a, b; };
  struct Live { Id track; Event e; };
  void chunk(const float* const* in, int inCh, float* const* out, int outCh, int frames);
  void runNode(int k); void work(); void helper(std::stop_token st);
  void renderClips(Graph& g, int node, float* const* ch, int64_t pos, int frames);
  const MediaPool& pool_; bool offline_; double rate_ = 48000; int outCh_ = 2;
  Graph* cur_ = nullptr; std::atomic<Graph*> next_{nullptr}; Ring<Graph*, 256> trash_;
  std::shared_ptr<Graph> last_; // newest graph, for the main thread
  std::unordered_map<Id, std::shared_ptr<ProcSlot>> procs_; std::unordered_map<Id, std::shared_ptr<NodeState>> nodes_; std::unordered_map<std::string, std::shared_ptr<EdgeState>> edges_;
  std::vector<std::string> problems_; Ring<Cmd, 256> cmds_; Ring<Live, 1024> live_; std::mutex liveM_;
  std::atomic<CaptureSink*> capture_{nullptr}; std::atomic<bool> playing_{false}; std::atomic<int64_t> pos_{0};
  // audio thread
  Transport tr_; bool loop_ = false, wrapped_ = false; int64_t loopA_ = 0, loopB_ = 0; bool pend_ = false, pendPlay_ = false; int64_t pendPos_ = -1; float gateA_ = 1, gateB_ = 1;
  const float* const* in_ = nullptr; int inCh_ = 0, n_ = 0;
  // helpers
  std::vector<std::jthread> pool2_; std::counting_semaphore<1024> wake_{0}; static constexpr int cap_ = 4096; std::unique_ptr<std::atomic<int>[]> ready_, left_; std::array<Live, 256> extra_{}, later_{}; int extraEvents_ = 0, laterN_ = 0;
  alignas(64) std::atomic<int> rd_{0}; alignas(64) std::atomic<int> wr_{0}; alignas(64) std::atomic<int> done_{0}; alignas(64) std::atomic<int> inside_{0}; std::atomic<bool> open_{false}; int total_ = 0;
};
bool wouldFeedBack(const Session& s, Id from, Id to); // would sending from one track to another make a loop?
void panMatrix(int srcCh, int dstCh, float pan, float lawDb, float m[kMaxCh][kMaxCh]); // m[dst][src]; lawDb is the centre level, for example -3
struct RenderOptions { int64_t from = 0, to = 0; double maxTail = 0; int channels = 2; std::vector<Id> solo; }; // solo: only these tracks feed the output
// Renders faster than real time with its own copies of every processor. progress returns false to cancel.
bool renderSession(SessionPtr s, const MediaPool& pool, const RenderOptions& o, std::vector<float>& interleaved, const std::function<bool(double)>& progress = {}, std::string* err = nullptr);
} // namespace daw
