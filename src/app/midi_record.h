#pragma once
// One place starts and stops recording. The MIDI recorder and the audio recorder each join with a RecordClient, so one
// press of the record button (command "record.toggle") starts both on the same sample and one undo takes both away again.
// Main thread only, except CaptureHub::block.
//
// To join: in your feature, recordControl().clients.push_back({...}). Order of calls for one recording:
//   armed()   any client says yes, or the user is told to arm a track
//   problem() every armed client; the first text that comes back is shown and nothing starts
//   start(p)  every armed client, before the transport rolls, so the first sample is never missed
//   stop(p)   every client that was started, once p.end is known. Put the result in the session here, or later when the
//             file is ready: app.doc.edit("Record", fn, p.undoKey). Edits with the same key in a row share one undo step.
// Loop recording needs no special call: when playback goes round, Transport.pos in your capture block falls back from the
// loop end to the loop start without Transport.jumped being set. Give every full round its own take with core/midi_rec.h
// addTakes(), which works on any kind of clip, so audio and MIDI takes sit in playlists the same way.
#include "app/app.h"
#include <array>
#include <atomic>
namespace daw {
struct RecordPass {
  int number = 0;              // 1, 2, 3... since the program started, for naming files
  int64_t from = 0;            // first sample to keep
  int64_t to = 0;              // punch-out: one past the last sample to keep. 0: until the user stops
  int64_t roll = 0;            // where the transport starts. Before `from` when there is pre-roll
  bool onTheFly = false;       // started during playback; the transport keeps going when recording ends
  int64_t end = 0;             // set before stop(): one past the last sample heard while recording (after a loop, in the last round)
  int rounds = 0;              // set before stop(): how many times playback went round the loop
  std::string undoKey;         // for doc.edit("Record", ..., undoKey)
};
struct RecordClient {
  std::string name;                                  // "MIDI", "Audio"
  std::function<bool()> armed;                       // is any track of yours ready to record?
  std::function<std::string()> problem;              // may be empty. Plain words: what is wrong and what to do
  std::function<void(const RecordPass&)> start;
  std::function<void(const RecordPass&)> stop;
};
struct RecordControl {
  std::vector<RecordClient> clients;
  RecordPass pass; bool on = false;                  // on: recording, or rolling towards the punch-in point
  bool keeping() const;                              // true once the punch-in point has been reached
  void toggle(); void begin(); void finish();
  // The transport's owner may replace these. rollFrom: where to start for a given punch-in point (pre-roll).
  // startTransport: locate and play, for example after a count-in. By default playback starts at the punch-in point.
  std::function<int64_t(int64_t from)> rollFrom;
  std::function<void(int64_t roll)> startTransport;
private:
  friend void recordTick(App&);
  std::vector<size_t> started_; bool rolled_ = false; double since_ = 0; int count_ = 0; int64_t last_ = 0;
};
RecordControl& recordControl();

// Engine::setCapture takes a single listener. The hub is that listener and hands every block on, so the MIDI clock, the
// audio recorder and anything that measures can listen at once. Use captureHub().add(sink) instead of setCapture.
class CaptureHub final : public CaptureSink {
public:
  static constexpr int kMax = 8;
  bool add(CaptureSink* s);                          // false when all places are taken
  void remove(CaptureSink* s);                       // when this returns the audio thread is done with s, so it may be freed
  void block(const float* const* in, int inCh, int frames, const Transport& t) override;
private:
  std::array<std::atomic<CaptureSink*>, kMax> slot_{}; std::atomic<int> inside_{0};
};
CaptureHub& captureHub();
} // namespace daw
