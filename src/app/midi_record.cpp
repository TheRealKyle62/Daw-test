// The record button, and the hub that lets several listeners share the engine's capture hook. See midi_record.h.
#include "app/midi_record.h"
#include "ui/transport.h"
#include "imgui.h"
#include <algorithm>
namespace daw {
RecordControl& recordControl() { static RecordControl r; return r; }
CaptureHub& captureHub() { static CaptureHub h; return h; }

bool CaptureHub::add(CaptureSink* s) { for (auto& x : slot_) if (x.load() == s) return true; for (auto& x : slot_) { CaptureSink* e = nullptr; if (x.compare_exchange_strong(e, s)) return true; } return false; }
void CaptureHub::remove(CaptureSink* s) {
  for (auto& x : slot_) { CaptureSink* e = s; x.compare_exchange_strong(e, nullptr); }
  while (inside_.load()) std::this_thread::yield(); // a block that began before the slot was cleared may still hold it
}
void CaptureHub::block(const float* const* in, int inCh, int frames, const Transport& t) { inside_.store(1); for (auto& x : slot_) if (auto* s = x.load()) s->block(in, inCh, frames, t); inside_.store(0); }

namespace {
struct LoopWatch final : CaptureSink { // sees the transport go round exactly, whatever the screen is doing
  std::atomic<int> rounds{0}; std::atomic<int64_t> next{0}, a{0}, b{0}; int64_t expect = -1;
  void block(const float* const*, int, int n, const Transport& t) override {
    if (!t.playing) { expect = -1; return; }
    if (expect >= 0 && !t.jumped && t.pos != expect) { a.store(t.pos, std::memory_order_relaxed); b.store(expect, std::memory_order_relaxed); rounds.fetch_add(1, std::memory_order_release); }
    expect = t.pos + n; next.store(expect, std::memory_order_relaxed);
  }
};
LoopWatch g_watch;
}
bool RecordControl::keeping() const { return on && rolled_ && (pass.onTheFly || g_watch.rounds > 0 || App::get().playhead() >= pass.from); }
void RecordControl::toggle() { if (!on) { begin(); return; } finish(); if (!pass.onTheFly && App::get().engine->playing()) stopPlayback(App::get()); }
void RecordControl::begin() {
  if (on) return; App& app = App::get(); std::vector<size_t> go;
  for (size_t k = 0; k < clients.size(); ++k) if (clients[k].armed && clients[k].armed()) go.push_back(k);
  if (go.empty()) { app.toast("Nothing is armed. Press the record button on a track, then start recording.", true); return; }
  for (size_t k : go) if (clients[k].problem) if (auto why = clients[k].problem(); !why.empty()) { app.toast(why, true); return; }
  pass = {}; pass.number = ++count_; pass.undoKey = "record" + std::to_string(count_); pass.onTheFly = app.engine->playing();
  if (pass.onTheFly) pass.from = pass.roll = app.playhead();
  else { auto o = playOptions(app.doc.s()); auto plan = planPlay(app.doc.s(), o, app.cursor, app.sel.a, app.sel.b); int64_t a = o.own ? o.a : app.sel.a, b = o.own ? o.b : app.sel.b; pass.from = b > a ? a : app.cursor; pass.to = b > a ? b : 0; pass.roll = std::min(plan.from, pass.from); } // the play range or selection is the punch range, with the transport's own pre-roll and loop
  g_watch.rounds = 0; g_watch.next = pass.roll; started_ = go; on = true; rolled_ = pass.onTheFly;
  for (size_t k : go) if (clients[k].start) clients[k].start(pass);
  if (pass.onTheFly) return;
  if (startTransport) startTransport(pass.roll); else startPlayback(app);
}
void RecordControl::finish() {
  if (!on) return; on = false; App& app = App::get();
  // Where the listener was when it stopped: the last block played, less what was still on its way to the speakers.
  int64_t end = g_watch.next - app.engine->stats.latency - app.device->latency(); pass.rounds = g_watch.rounds.load(std::memory_order_acquire);
  if (int64_t a = g_watch.a, b = g_watch.b; pass.rounds > 0 && end < a) { end += b - a; --pass.rounds; }
  if (pass.to > 0 && !pass.rounds && g_watch.next >= pass.to) end = pass.to; // the transport stops as soon as the last sample is mixed
  pass.end = std::max(pass.from, pass.to > 0 && !pass.rounds ? std::min(end, pass.to) : end);
  auto s = started_; started_.clear(); for (size_t k : s) if (k < clients.size() && clients[k].stop) clients[k].stop(pass);
}
void recordTick(App& app) {
  auto& r = recordControl(); if (!r.on) return; bool playing = app.engine->playing(); r.rolled_ |= playing;
  if (app.quit || (r.rolled_ && !playing) || (r.pass.to > 0 && playing && !g_watch.rounds && app.playhead() >= r.pass.to)) r.finish();
}
REGISTER_FEATURE(recordFeature) {
  app.engine->setCapture(&captureHub()); captureHub().add(&g_watch); app.perFrame.push_back([&app] { recordTick(app); });
  app.add(Command{"record.toggle", "Record", "Options", "F12", [] { recordControl().toggle(); }, {}, [] { return recordControl().on; }});
}
} // namespace daw
