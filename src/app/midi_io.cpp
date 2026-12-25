// The MIDI thread. Main thread and worker share state under one mutex, held only for moments; the audio thread is never made to
// wait: it leaves its clock in a ring and wakes nobody.
#include "app/midi_io.h"
#include "app/midi_record.h"
#include "core/midi_sync.h"
#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <map>
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 2
#endif
namespace daw {
double hostNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
namespace {
struct Stamped { double seen; DWORD ms; DWORD msg; };
struct TickSink final : CaptureSink { Ring<ClockTick, 4096> ring; void block(const float* const*, int, int n, const Transport& t) override { ring.push({t.host, t.into, n, t.pos, t.playing, t.jumped, t.rate}); } };
std::string utf8(const wchar_t* w) { char b[256]; int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, b, sizeof b, nullptr, nullptr); return n > 0 ? b : ""; }
}
struct MidiIO::Impl {
  struct Port {
    std::string name, use, error; bool input = false, on = true, fake = false; double offset = 0; std::atomic<bool> present{false}, open{false}; std::atomic<uint32_t> activity{0}; int number = 0; HANDLE ev = nullptr; bool wanted = false;
    HMIDIIN in = nullptr; HMIDIOUT out = nullptr; Ring<Stamped, 4096> ring; Ring<MIDIHDR*, 16> sys; MIDIHDR hdr[4]{}; char buf[4][1024]; StampClock stamp; std::function<void(const uint8_t*, int, double)> sent; double retry = 0;
  };
  struct Route { Id track = 0, target = 0; MidiInPort in; MidiOutPort out; };
  struct OutTrack { Id track; MidiOutPort port; int64_t delay; MidiEvents ev; };
  struct Due { double at; Port* port; Id track; uint8_t b[10]; int n; bool sync; uint64_t order; };
  struct HeldLive { std::vector<Id> targets; std::vector<std::pair<Port*, uint8_t>> outs; };
  std::mutex m; std::vector<std::unique_ptr<Port>> ports; std::vector<Route> live; std::vector<OutTrack> outs; SessionPtr session; std::vector<MidiIn> fresh; std::deque<RawMidi> log; PlayClock clk; MidiSyncOut sync; std::vector<Due> due; uint64_t order = 0;
  std::map<std::tuple<Port*, int, int>, Id> sounding, planned; std::map<int, HeldLive> held; bool clockRuns = false, jumpedStop = false; double clockNext = 0;
  TickSink ticks; std::atomic<int> late{0}, request{256}; Engine* engine = nullptr; HANDLE ev = nullptr; std::jthread th; double nextScan = 0;

  Port* find(const std::string& n, bool in) { for (auto& p : ports) if (p->input == in && p->name == n) return p.get(); return nullptr; }
  Port* make(const std::string& n, bool in) { if (auto* p = find(n, in)) return p; auto p = std::make_unique<Port>(); p->name = n; p->input = in; p->number = int(ports.size()); p->ev = ev; ports.push_back(std::move(p)); return ports.back().get(); }
  static void CALLBACK onIn(HMIDIIN, UINT msg, DWORD_PTR inst, DWORD_PTR a, DWORD_PTR b) {
    auto* p = reinterpret_cast<Port*>(inst); if (msg == MIM_DATA) p->ring.push({hostNow(), DWORD(b), DWORD(a)}); else if (msg == MIM_LONGDATA) p->sys.push(reinterpret_cast<MIDIHDR*>(a)); else return; SetEvent(p->ev);
  }
  // ---- Opening and closing, on the worker
  void scan() {
    for (bool in : {true, false}) {
      std::map<std::string, int> seen; std::vector<std::string> names; UINT n = in ? midiInGetNumDevs() : midiOutGetNumDevs(); std::vector<std::pair<std::string, UINT>> found;
      for (UINT k = 0; k < n; ++k) { std::string s; if (in) { MIDIINCAPSW c; if (midiInGetDevCapsW(k, &c, sizeof c) != MMSYSERR_NOERROR) continue; s = utf8(c.szPname); } else { MIDIOUTCAPSW c; if (midiOutGetDevCapsW(k, &c, sizeof c) != MMSYSERR_NOERROR) continue; s = utf8(c.szPname); } int c = ++seen[s]; if (c > 1) s += " (" + std::to_string(c) + ")"; found.push_back({s, k}); }
      std::lock_guard l(m); for (auto& p : ports) if (p->input == in && !p->fake) { bool is = false; for (auto& f : found) is |= f.first == p->name; if (!is) { if (p->open) shut(*p); p->present = false; p->error.clear(); } }
      for (auto& [name, id] : found) { auto* p = make(name, in); p->present = true; bool want = p->on && (in || p->wanted); if (want && !p->open && hostNow() > p->retry) openPort(*p, id); else if (!want && p->open) shut(*p); }
    }
  }
  void openPort(Port& p, UINT id) {
    MMRESULT r; if (p.input) {
      r = midiInOpen(&p.in, id, DWORD_PTR(&onIn), DWORD_PTR(&p), CALLBACK_FUNCTION); if (r == MMSYSERR_NOERROR) { p.stamp = {}; for (int k = 0; k < 4; ++k) { p.hdr[k] = {}; p.hdr[k].lpData = p.buf[k]; p.hdr[k].dwBufferLength = sizeof p.buf[k]; midiInPrepareHeader(p.in, &p.hdr[k], sizeof(MIDIHDR)); midiInAddBuffer(p.in, &p.hdr[k], sizeof(MIDIHDR)); } midiInStart(p.in); }
    } else r = midiOutOpen(&p.out, id, 0, 0, CALLBACK_NULL);
    p.open = r == MMSYSERR_NOERROR; p.retry = hostNow() + 5; p.error = p.open ? "" : r == MMSYSERR_ALLOCATED || r == MMSYSERR_NOMEM ? "Another program is using it. Close that program; this one keeps trying." : "Windows could not open it. Unplug it and plug it in again.";
  }
  void shut(Port& p) {
    p.open = false; if (p.input && p.in) { midiInStop(p.in); midiInReset(p.in); for (auto& h : p.hdr) midiInUnprepareHeader(p.in, &h, sizeof(MIDIHDR)); midiInClose(p.in); p.in = nullptr; MIDIHDR* h; while (p.sys.pop(h)) {} }
    if (!p.input && p.out) { release(&p); midiOutReset(p.out); midiOutClose(p.out); p.out = nullptr; }
  }
  // ---- Sending, on the worker with the mutex held
  void out(Port& p, const uint8_t* b, int n) {
    if (p.fake) { if (p.sent) p.sent(b, n, hostNow()); } else if (p.out) {
      if (b[0] != 0xF0) midiOutShortMsg(p.out, DWORD(b[0]) | DWORD(n > 1 ? b[1] : 0) << 8 | DWORD(n > 2 ? b[2] : 0) << 16);
      else { MIDIHDR h{}; h.lpData = LPSTR(const_cast<uint8_t*>(b)); h.dwBufferLength = h.dwBytesRecorded = DWORD(n); if (midiOutPrepareHeader(p.out, &h, sizeof h) == MMSYSERR_NOERROR) { if (midiOutLongMsg(p.out, &h, sizeof h) == MMSYSERR_NOERROR) for (int k = 0; k < 200 && !(h.dwFlags & MHDR_DONE); ++k) Sleep(1); midiOutUnprepareHeader(p.out, &h, sizeof h); } }
    }
    if (b[0] < 0xF8) ++p.activity;
  }
  void play(Port& p, Id track, const uint8_t* b, int n) { int st = b[0] & 0xF0, ch = b[0] & 15; auto key = std::make_tuple(&p, ch, int(b[1])); if (st == 0x90 && b[2]) sounding[key] = track; else if (st == 0x80 || st == 0x90) sounding.erase(key); out(p, b, n); }
  void release(Port* only = nullptr, Id track = 0) { // ends whatever is still sounding on external devices
    std::set<std::pair<Port*, int>> chans; for (auto i = sounding.begin(); i != sounding.end();) { auto [p, ch, note] = i->first; if ((only && p != only) || (track && i->second != track)) { ++i; continue; } uint8_t b[3] = {uint8_t(0x80 | ch), uint8_t(note), 64}; out(*p, b, 3); chans.insert({p, ch}); i = sounding.erase(i); }
    if (!track) for (auto& [p, ch] : chans) { uint8_t a[3] = {uint8_t(0xB0 | ch), 64, 0}, z[3] = {uint8_t(0xB0 | ch), 123, 0}; out(*p, a, 3); out(*p, z, 3); }
  }
  void plan(double at, Port* p, Id track, const uint8_t* b, int n, bool sy = false) { if (!p) return; Due d{at + p->offset / 1000, p, track, {}, n, sy, order++}; memcpy(d.b, b, size_t(n)); due.push_back(d); }
  void tick(const ClockTick& t) {
    int64_t f0 = clk.frames(); bool was = clk.spotOf(f0 - 1).playing; bool looped = was && t.playing && !t.jumped && clk.spotOf(f0 - 1).pos + 1 != t.pos; clk.push(t); double lag = double(late.load()); auto when = [&](int64_t frames) { return clk.hostOf(double(f0 + frames) + lag); };
    bool stopped = (was && !t.playing) || t.jumped;
    if (stopped) { std::erase_if(due, [](auto& d) { return !d.sync || d.b[0] != 0xFC; }); planned.clear(); release(); if (was && clockRuns) { if (auto* p = find(sync.clockPort, false)) { uint8_t b = 0xFC; plan(0, p, 0, &b, 1, true); } clockRuns = false; } if (!t.playing && session) if (auto* p = find(sync.mtcPort, false)) { auto x = mtcFull(*session, t.pos); plan(0, p, 0, x.b.data(), x.n, true); } }
    if (looped) { for (auto& [k, tr] : planned) { auto [p, ch, note] = k; uint8_t b[3] = {uint8_t(0x80 | ch), uint8_t(note), 64}; plan(when(0) - 1e-4, p, tr, b, 3); } planned.clear(); }
    if (!t.playing || !session) return; const auto& tempo = *session->tempo; bool fresh = t.jumped || !was;
    for (auto& o : outs) {
      auto* p = find(o.port.device, false); if (!p || !o.ev) continue; auto put = [&](double at, Event e) { if (o.port.ch >= 0) e.ch = uint8_t(o.port.ch); uint8_t b[3]; int n = midiBytes(e, b); if (!n) return; auto key = std::make_tuple(p, int(e.ch), int(e.num)); if (e.kind == Event::On) planned[key] = o.track; else if (e.kind == Event::Off) planned.erase(key); plan(at, p, o.track, b, n); };
      int64_t a = t.pos - o.delay; if (fresh || looped) { EventList l; chaseMidi(*o.ev, a, l); for (int k = 0; k < l.n; ++k) put(when(0), l.e[k]); } for (size_t k = eventsFrom(*o.ev, a); k < o.ev->size() && (*o.ev)[k].t < a + t.frames; ++k) put(when((*o.ev)[k].t - a), (*o.ev)[k].e);
    }
    std::vector<SyncMsg> v; if (auto* p = find(sync.clockPort, false)) { if (fresh || looped) { if (looped) { uint8_t b = 0xFC; plan(when(0) - 2e-4, p, 0, &b, 1, true); } clockStart(tempo, t.pos, v); for (auto& x : v) plan(when(x.t - t.pos) - 1e-4, p, 0, x.b.data(), x.n, true); v.clear(); clockRuns = true; } clockBetween(tempo, t.pos, t.pos + t.frames, v); for (auto& x : v) plan(when(x.t - t.pos), p, 0, x.b.data(), x.n, true); }
    v.clear(); if (auto* p = find(sync.mtcPort, false)) { if (fresh || looped) { auto x = mtcFull(*session, t.pos); plan(when(0) - 1e-4, p, 0, x.b.data(), x.n, true); } mtcBetween(*session, t.pos, t.pos + t.frames, v); for (auto& x : v) plan(when(x.t - t.pos), p, 0, x.b.data(), x.n, true); }
  }
  void sendDue(double now) {
    if (due.empty()) return; std::stable_sort(due.begin(), due.end(), [](auto& a, auto& b) { return a.at != b.at ? a.at < b.at : a.order < b.order; }); size_t k = 0; for (; k < due.size() && due[k].at <= now + 5e-5; ++k) { auto& d = due[k]; if (d.sync) out(*d.port, d.b, d.n); else play(*d.port, d.track, d.b, d.n); } due.erase(due.begin(), due.begin() + long(k));
  }
  void arrived(Port& p, double host, const uint8_t* b, int n) { // one message from a device
    host += p.offset / 1000; ++p.activity; if (n && b[0] < 0xF8) { fresh.push_back({p.name, host, {b, b + n}}); if (fresh.size() > 20000) fresh.erase(fresh.begin(), fresh.begin() + 10000); } else if (n) { fresh.push_back({p.name, host, {b[0]}}); }
    Event e; if (p.use == "surface" || !midiParse(b, n, e)) return; RawMidi r; auto s = clk.at(host, late); r.pos = s.pos; r.round = s.round; r.run = s.run; r.playing = s.playing; r.host = host; r.e = e; r.port = p.number; log.push_back(r); while (log.size() > 60000 || (!log.empty() && log.front().host < host - 600)) log.pop_front();
    int bs = std::max(1, request.load()), frame = clk.ready() ? int(std::clamp<int64_t>(std::llround(clk.frameAt(host)) + bs - clk.frames(), 0, bs - 1)) : 0; // one request later, always: an even delay instead of a wobbling one
    e.frame = frame; int key = p.number * 4096 + e.ch * 128 + e.num; HeldLive now; if (e.kind == Event::Off) { auto h = held.find(key); if (h != held.end()) { now = h->second; held.erase(h); } }
    else for (auto& r2 : live) { if (!r2.in.device.empty() && r2.in.device != p.name) continue; if (r2.in.ch >= 0 && r2.in.ch != e.ch) continue; if (r2.target) { if (std::find(now.targets.begin(), now.targets.end(), r2.target) == now.targets.end()) now.targets.push_back(r2.target); } if (!r2.out.device.empty()) if (auto* o = find(r2.out.device, false)) now.outs.push_back({o, uint8_t(r2.out.ch >= 0 ? r2.out.ch : e.ch)}); }
    for (Id t : now.targets) engine->midi(t, e); for (auto& [o, ch] : now.outs) { Event x = e; x.ch = ch; uint8_t m3[3]; if (int k = midiBytes(x, m3)) play(*o, 0, m3, k); } if (e.kind == Event::On) held[key] = now;
  }
  void run(std::stop_token st) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); timeBeginPeriod(1); HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS); if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    while (!st.stop_requested()) {
      double wait; { std::lock_guard l(m); double now = hostNow(), soon = now + (outs.empty() && sync.clockPort.empty() && sync.mtcPort.empty() ? .01 : .001); if (!due.empty()) for (auto& d : due) soon = std::min(soon, d.at); wait = std::clamp(soon - now, 0.0001, .01); }
      LARGE_INTEGER li; li.QuadPart = -LONGLONG(wait * 1e7); SetWaitableTimer(timer, &li, 0, nullptr, nullptr, FALSE); HANDLE h[2] = {ev, timer}; WaitForMultipleObjects(2, h, FALSE, 50); double now = hostNow();
      if (now > nextScan) { scan(); nextScan = now + 1; }
      std::lock_guard l(m); ClockTick t; while (ticks.ring.pop(t)) tick(t);
      for (size_t k = 0; k < ports.size(); ++k) { auto& p = *ports[k]; Stamped s; if (p.input) while (p.ring.pop(s)) { uint8_t b[3] = {uint8_t(s.msg), uint8_t(s.msg >> 8), uint8_t(s.msg >> 16)}; int c = b[0] & 0xF0; arrived(p, p.fake ? s.seen : p.stamp.host(s.ms, s.seen), b, c == 0xC0 || c == 0xD0 || b[0] == 0xF1 || b[0] == 0xF3 ? 2 : b[0] >= 0xF6 ? 1 : 3); }
        MIDIHDR* x; while (p.input && p.sys.pop(x)) if (p.open) { if (x->dwBytesRecorded) fresh.push_back({p.name, hostNow(), {reinterpret_cast<uint8_t*>(x->lpData), reinterpret_cast<uint8_t*>(x->lpData) + x->dwBytesRecorded}}); midiInAddBuffer(p.in, x, sizeof(MIDIHDR)); } }
      sendDue(hostNow());
    }
    { std::lock_guard l(m); release(); if (clockRuns) if (auto* p = find(sync.clockPort, false)) { uint8_t b = 0xFC; out(*p, &b, 1); } for (auto& p : ports) if (p->open && !p->fake) shut(*p); } CloseHandle(timer); timeEndPeriod(1);
  }
};
MidiIO& MidiIO::get() { static MidiIO i; if (!i.p_) i.p_ = std::make_shared<Impl>(); return i; }
void MidiIO::start(App& app) {
  auto& s = *p_; s.engine = app.engine.get(); s.ev = CreateEventW(nullptr, FALSE, FALSE, nullptr); auto& j = app.settings["midi"]; for (bool in : {true, false}) for (auto& [name, v] : j[in ? "in" : "out"].obj()) { auto* p = s.make(name, in); p->on = v["on"].b(true); p->offset = std::clamp(v["offset"].d(), -500.0, 500.0); p->use = v["use"].s(); } for (auto& p : s.ports) p->ev = s.ev;
  s.sync = {j["clockPort"].s(), j["mtcPort"].s(), false}; captureHub().add(&s.ticks); s.th = std::jthread([&s](std::stop_token st) { s.run(st); });
}
void MidiIO::stop() { auto& s = *p_; if (!s.th.joinable()) return; captureHub().remove(&s.ticks); s.th.request_stop(); SetEvent(s.ev); s.th.join(); }
std::vector<MidiPort> MidiIO::ports() { std::lock_guard l(p_->m); std::vector<MidiPort> v; for (auto& p : p_->ports) v.push_back({p->name, p->input, p->present, p->on, p->open, p->offset, p->use, p->error, p->activity}); std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.input != b.input ? a.input : a.name < b.name; }); return v; }
void MidiIO::setPort(const std::string& n, bool in, bool on, double off, const std::string& use) {
  { std::lock_guard l(p_->m); auto* p = p_->make(n, in); p->on = on; p->offset = std::clamp(off, -500.0, 500.0); p->use = use; p->retry = 0; p_->nextScan = 0; }
  auto& app = App::get(); Json j = app.settings["midi"], d = j[in ? "in" : "out"]; d.set(n, Json::object().set("on", on).set("offset", off).set("use", use)); j.set(in ? "in" : "out", d); app.settings.set("midi", j); app.saveSettings();
}
void MidiIO::send(const std::string& n, const uint8_t* b, int c) { std::lock_guard l(p_->m); auto* p = p_->find(n, false); if (!p) return; p->wanted = true; if (p->open || p->fake) p_->out(*p, b, c); }
std::vector<MidiIn> MidiIO::take() { std::lock_guard l(p_->m); return std::exchange(p_->fresh, {}); }
std::vector<RawMidi> MidiIO::log(double since) { std::lock_guard l(p_->m); auto it = std::lower_bound(p_->log.begin(), p_->log.end(), since, [](auto& a, double h) { return a.host < h; }); return {it, p_->log.end()}; }
std::string MidiIO::portName(int n) { std::lock_guard l(p_->m); return n >= 0 && n < int(p_->ports.size()) ? p_->ports[size_t(n)]->name : ""; }
PlayClock::Spot MidiIO::now() { std::lock_guard l(p_->m); ClockTick t; return p_->clk.at(hostNow(), p_->late); }
bool MidiIO::loop(int64_t& a, int64_t& b) { std::lock_guard l(p_->m); a = p_->clk.loopA(); b = p_->clk.loopB(); return p_->clk.wrapped(); }
void MidiIO::allNotesOff() { auto& app = App::get(); for (auto& t : app.doc.s().tracks) if (t->kind == TrackKind::Instrument) app.engine->midi(t->id, {0, Event::AllOff, 0, 0, 0}); std::lock_guard l(p_->m); p_->held.clear(); std::erase_if(p_->due, [](auto& d) { return !d.sync; }); p_->release(); for (auto& p : p_->ports) if (!p->input && (p->open || p->fake)) for (int c = 0; c < 16; ++c) for (int n : {64, 120, 123}) { uint8_t b[3] = {uint8_t(0xB0 | c), uint8_t(n), 0}; p_->out(*p, b, 3); } }
void MidiIO::frame(App& app) {
  auto& s = *p_; s.late = int(app.engine->stats.latency) + app.device->latency(); s.request = std::max(1, app.device->frames() ? app.device->frames() : 256); auto ses = app.doc.ptr(); std::vector<Impl::Route> r; std::vector<Impl::OutTrack> o; bool any = false;
  for (auto& t : ses->tracks) if (playsMidi(*t) && t->active && (t->arm || t->monitor)) { any = true; r.push_back({t->id, liveTarget(*ses, *t), midiIn(*t), midiOut(*t)}); }
  if (!any) { Id f = app.sel.focusTrack; if (!f && app.sel.tracks.size()) f = *app.sel.tracks.begin(); if (auto* t = ses->track(f); t && playsMidi(*t)) r.push_back({t->id, liveTarget(*ses, *t), midiIn(*t), midiOut(*t)}); }
  std::set<std::string> want; for (auto& t : ses->tracks) if (playsMidi(*t)) { auto p = midiOut(*t); if (p.device.empty()) continue; want.insert(p.device); o.push_back({t->id, p, t->delay, midiSilent(*ses, *t) ? MidiEvents{} : trackMidi(*ses, *t)}); }
  std::lock_guard l(s.m); want.insert(s.sync.clockPort); want.insert(s.sync.mtcPort); for (auto& p : s.ports) if (!p->input) p->wanted |= want.count(p->name) > 0;
  for (auto& x : s.outs) { bool same = false; for (auto& y : o) same |= y.track == x.track && y.ev == x.ev && y.port.device == x.port.device && y.port.ch == x.port.ch; if (!same) s.release(nullptr, x.track); } // a change under a sounding note must not leave it hanging
  s.live.swap(r); s.outs.swap(o); s.session = ses;
}
void MidiIO::addFake(const std::string& n, bool in, std::function<void(const uint8_t*, int, double)> f) { std::lock_guard l(p_->m); auto* p = p_->make(n, in); p->fake = true; p->present = true; p->open = true; p->sent = std::move(f); }
void MidiIO::inject(const std::string& n, const uint8_t* b, int c) { std::lock_guard l(p_->m); if (auto* p = p_->find(n, true)) p_->arrived(*p, hostNow(), b, c); }
MidiSyncOut MidiIO::sync() { std::lock_guard l(p_->m); return p_->sync; }
void MidiIO::setSync(const MidiSyncOut& v) { { std::lock_guard l(p_->m); p_->sync = v; } auto& app = App::get(); Json j = app.settings["midi"]; j.set("clockPort", v.clockPort).set("mtcPort", v.mtcPort); app.settings.set("midi", j); app.saveSettings(); }
EngineView& engineView() { static EngineView v; return v; }
void EngineView::refresh() { auto& app = App::get(); if (app.doc.onChange) app.doc.onChange(app.doc.ptr()); }
REGISTER_FEATURE(midiIo) {
  auto play = app.doc.onChange; app.doc.onChange = [play](SessionPtr s) { for (auto& f : engineView().steps) s = f(s); play(s); };
  MidiIO::get().start(app); app.perFrame.push_back([&app] { if (app.quit) MidiIO::get().stop(); else MidiIO::get().frame(app); });
  app.add(Command{"midi.panic", "All notes off", "Event", "Ctrl+Shift+Period", [] { MidiIO::get().allNotesOff(); }});
}
} // namespace daw
