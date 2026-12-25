#include "engine/engine.h"
#include "test.h"
#include <algorithm>
#include <chrono>
#include <random>
#include <cstring>
using namespace daw;
namespace {
struct Lag final : Processor { // delays by 777 samples and says so
  static const ProcInfo& describe() { static const ProcInfo i{"test.lag", "Lag", "Test", Kind::Effect, {}, false, ""}; return i; }
  Lag() : Processor(describe()) {} std::vector<float> r[kMaxCh]; int at = 0;
  void prepare(double, int) override { for (auto& x : r) x.assign(777, 0.f); } int latency() const override { return 777; }
  void process(Block& b) override { int w = at; for (int c = 0; c < b.channels; ++c) { w = at; for (int i = 0; i < b.frames; ++i) { std::swap(r[c][size_t(w)], b.ch[c][i]); if (++w == 777) w = 0; } } at = w; }
};
struct Beep final : Processor { // writes 1 at each note on, -1 at each off
  static const ProcInfo& describe() { static const ProcInfo i{"test.beep", "Beep", "Test", Kind::Instrument, {}, false, ""}; return i; }
  Beep() : Processor(describe()) {} void prepare(double, int) override {}
  void process(Block& b) override { for (int k = 0; k < b.midi->n; ++k) { auto& e = b.midi->e[k]; if (e.kind == Event::On) b.ch[0][e.frame] += 1; if (e.kind == Event::Off) b.ch[0][e.frame] -= 1; if (e.kind == Event::AllOff) b.ch[0][e.frame] = -9; } }
};
struct SideCopy final : Processor { static const ProcInfo& describe() { static const ProcInfo i{"test.side", "Side", "Test", Kind::Effect, {}, true, ""}; return i; } SideCopy() : Processor(describe()) {} void prepare(double, int) override {}
  void process(Block& b) override { for (int c = 0; c < b.channels; ++c) for (int i = 0; i < b.frames; ++i) b.ch[c][i] -= b.side ? b.side[std::min(c, b.sideChannels - 1)][i] : 0; } };
REGISTER_PROC(Lag) REGISTER_PROC(Beep) REGISTER_PROC(SideCopy)
std::vector<float> noise(int n, int ch, unsigned seed) { std::mt19937 g(seed); std::uniform_real_distribution<float> d(-.25f, .25f); std::vector<float> v(size_t(n * ch)); for (auto& x : v) x = d(g); return v; }
struct Rig {
  MediaPool pool; Session s; Id master; std::vector<std::vector<float>> src;
  Rig() { Track m; m.name = "Master"; m.kind = TrackKind::Master; master = s.add(m).id; }
  Id media(int n, int ch = 2) { src.push_back(noise(n, ch, unsigned(src.size()) + 1)); auto m = std::make_shared<Media>(); m->id = s.newId(); m->channels = ch; m->frames = n; s.media.push_back(m); pool.put(m->id, makePcm(src.back(), ch, 48000)); return m->id; }
  Track& audio(Id med, int64_t start, int64_t len, int64_t off = 0) { Track t; t.name = "A"; Clip c; c.id = s.newId(); c.media = med; c.start = start; c.len = len; c.offset = off; t.clips().push_back(c); return s.add(t); }
  std::vector<float> render(int64_t to, int64_t from = 0) { std::vector<float> o; std::string e; CHECK(renderSession(std::make_shared<Session>(s), pool, {from, to, 0, 2, {}}, o, {}, &e)); return o; }
};
double diff(const std::vector<float>& a, const std::vector<float>& b, size_t from = 0) { double m = 0; if (a.size() != b.size()) return 99; for (size_t i = from; i < a.size(); ++i) m = std::max(m, double(std::fabs(a[i] - b[i]))); return m; }
}
TEST("engine: plays a file bit for bit") { Rig r; r.audio(r.media(20000), 0, 20000); CHECK(diff(r.render(20000), r.src[0]) == 0); }
TEST("engine: a cut clip is identical to the whole, including split points") {
  Rig r; Id m = r.media(20000); r.audio(m, 0, 20000); auto a = r.render(20000); auto& t = *r.s.edit(r.s.tracks[1]->id); auto c = t.clips()[0]; t.clips().clear(); int64_t cuts[] = {0, 77, 5000, 5001, 12345, 20000};
  for (int k = 0; k < 5; ++k) { c.start = c.offset = cuts[k]; c.len = cuts[k + 1] - cuts[k]; t.clips().push_back(c); } CHECK(diff(r.render(20000), a) == 0);
}
TEST("engine: paths with different delay null, bypassed or not") {
  for (int by = 0; by < 2; ++by) {
    Rig r; Id m = r.media(20000); Track bus; bus.kind = TrackKind::Aux; bus.inserts.push_back({r.s.newId(), "test.lag"}); Id b = r.s.add(bus).id; auto& a = r.audio(m, 0, 20000); a.out = b; a.inserts.push_back({r.s.newId(), "test.lag", "", bool(by)});
    auto& c = r.audio(m, 0, 20000); c.inserts.push_back({r.s.newId(), "trim", "", false, {}, 0, {{"flipL", 1.f}, {"flipR", 1.f}}}); auto o = r.render(20000); double pk = 0; for (float x : o) pk = std::max(pk, double(std::fabs(x))); CHECK(pk < 1e-6);
  }
}
TEST("engine: sidechain and sends arrive in time") {
  Rig r; Id m = r.media(9000); Id a; { auto& t = r.audio(m, 0, 9000); a = t.id; t.inserts.push_back({r.s.newId(), "test.lag"}); t.mute = false; } auto& b = r.audio(m, 0, 9000); Insert i{r.s.newId(), "test.side"}; i.side = a; b.inserts.push_back(i);
  auto o = r.render(9000); CHECK(diff(o, r.src[0]) < 1e-6); // b cancels itself, a remains
}
TEST("engine: result does not depend on threads or device block size") {
  Rig r; for (int k = 0; k < 12; ++k) { auto& t = r.audio(r.media(30000), 100 * k, 30000); t.volDb = float(-k); t.pan = float(k) / 12; t.autos.push_back({"vol", {{0, -20, Shape::Linear}, {25000, 0, Shape::SCurve}, {30000, -60, Shape::Hold}}}); }
  std::vector<float> ref; for (int th : {0, 1, 3}) for (int bs : {64, 480, 1111}) { Engine e(r.pool, th, true); e.setSession(std::make_shared<Session>(r.s)); e.play(); std::vector<float> o, L(size_t(bs), 0.f), R(size_t(bs), 0.f); float* p[] = {L.data(), R.data()}; while (o.size() < 60000) { e.process(nullptr, 0, p, 2, bs); for (int i = 0; i < bs; ++i) { o.push_back(L[size_t(i)]); o.push_back(R[size_t(i)]); } } o.resize(60000); if (ref.empty()) ref = o; CHECK(diff(o, ref) < 5e-7); } // float rounding only, about -126 dB
}
TEST("engine: loops are seamless and exact") {
  Rig r; r.audio(r.media(20000), 0, 20000); Engine e(r.pool, 0, true); e.setSession(std::make_shared<Session>(r.s)); e.setLoop(true, 1000, 4333); e.play(); float L[500], R[500]; float* p[] = {L, R}; int64_t pos = 0; double m = 0;
  for (int k = 0; k < 60; ++k) { e.process(nullptr, 0, p, 2, 500); for (int i = 0; i < 500; ++i) { m = std::max(m, double(std::fabs(L[i] - r.src[0][size_t(pos * 2)]))); if (++pos == 4333) pos = 1000; } } CHECK(m == 0);
}
TEST("engine: loops stay exact behind delay compensation") {
  Rig r; Id m = r.media(20000); r.audio(m, 0, 20000).inserts.push_back({r.s.newId(), "test.lag"}); auto& b = r.audio(m, 0, 20000); b.inserts.push_back({r.s.newId(), "trim", "", false, {}, 0, {{"flipL", 1.f}, {"flipR", 1.f}}}); Insert i{r.s.newId(), "test.side"}; i.side = r.s.tracks[1]->id; b.inserts.push_back(i);
  // b plays minus the file and then takes a away again, so the pair sums to minus the file, 777 samples late
  Engine e(r.pool, 0, true); e.setSession(std::make_shared<Session>(r.s)); e.setLoop(true, 1000, 4333); e.locate(1000); e.play(); float L[500], R[500]; float* p[] = {L, R}; int64_t pos = 1000 - 777; double w = 0;
  for (int k = 0; k < 60; ++k) { e.process(nullptr, 0, p, 2, 500); for (int q = 0; q < 500; ++q) { if (k > 2) w = std::max(w, double(std::fabs(L[q] + r.src[0][size_t(pos * 2)]))); if (++pos == 4333) pos = 1000; } } CHECK(w < 1e-6);
}
TEST("engine: notes land on the sample and stopping releases them") {
  Rig r; Track t; t.kind = TrackKind::Instrument; t.inserts.push_back({r.s.newId(), "test.beep"}); Clip c; c.id = r.s.newId(); c.start = 24000; c.len = 96000; auto m = std::make_shared<MidiData>(); m->notes = {{0, .5, 60}, {1, 9, 62}}; c.midi = m; t.clips().push_back(c); r.s.add(t);
  auto o = r.render(130000); CHECK(o[24000 * 2] == 1); CHECK(o[36000 * 2] == -1); CHECK(o[48000 * 2] == 1); CHECK(o[120000 * 2] == -1); int cnt = 0; for (float x : o) cnt += x != 0; CHECK(cnt == 4);
  Engine e(r.pool, 0, true); e.setSession(std::make_shared<Session>(r.s)); e.locate(47000); e.play(); std::vector<float> L(4000), R(4000); float* p[] = {L.data(), R.data()}; e.process(nullptr, 0, p, 2, 4000); e.stop(); e.process(nullptr, 0, p, 2, 64); CHECK(L[0] == -9);
}
TEST("engine: mute, solo, VCA, pan and feedback") {
  Rig r; Id m = r.media(4000); Id a = r.audio(m, 0, 4000).id, b = r.audio(m, 0, 4000).id; Track aux; aux.kind = TrackKind::Aux; Id x = r.s.add(aux).id; r.s.edit(a)->out = x; r.s.edit(a)->solo = true; CHECK(diff(r.render(4000), r.src[0]) == 0); r.s.edit(b)->mute = true; r.s.edit(a)->solo = false; CHECK(diff(r.render(4000), r.src[0]) == 0);
  Track v; v.kind = TrackKind::Vca; v.volDb = kMinDb; Id vv = r.s.add(v).id; r.s.edit(a)->vca = vv; auto o = r.render(4000); CHECK(*std::max_element(o.begin(), o.end()) == 0);
  CHECK(wouldFeedBack(r.s, x, a)); CHECK(!wouldFeedBack(r.s, a, x)); r.s.edit(x)->out = a; Engine e(r.pool, 0, true); e.setSession(std::make_shared<Session>(r.s)); CHECK(!e.problems().empty());
  float q[kMaxCh][kMaxCh]; panMatrix(1, 2, 0, -3, q); CHECK_NEAR(q[0][0], .7071, 1e-3); panMatrix(1, 2, 0, -6, q); CHECK_NEAR(gainToDb(q[1][0]), -6, .02); panMatrix(2, 2, 1, -3, q); CHECK_NEAR(q[0][0], 0, 1e-6);
}
TEST("engine: survives session changes while playing") {
  Rig r; for (int k = 0; k < 8; ++k) r.audio(r.media(48000), 0, 48000).inserts.push_back({r.s.newId(), "trim"}); Engine e(r.pool, 2); e.setSession(std::make_shared<Session>(r.s)); e.setLoop(true, 0, 40000); e.play(); std::atomic<bool> stop{false}; std::atomic<int> bad{0};
  std::thread au([&] { float L[256], R[256]; float* p[] = {L, R}; while (!stop) { e.process(nullptr, 0, p, 2, 256); for (float x : L) if (!(std::fabs(x) < 9)) ++bad; } });
  std::mt19937 g(5); for (int k = 0; k < 1500; ++k) { Session s = r.s; auto& t = *s.edit(s.tracks[1 + g() % 8]->id); switch (g() % 4) { case 0: t.volDb = -float(g() % 20); break; case 1: t.inserts.push_back({s.newId() + 1000 + Id(k), g() % 2 ? "test.lag" : "trim"}); break; case 2: t.clips().clear(); break; default: s.tracks.pop_back(); } e.setSession(std::make_shared<Session>(s)); if (k % 9 == 0) e.locate(int64_t(g() % 40000)); }
  stop = true; au.join(); CHECK(bad == 0);
}
TEST("engine: speed of a 128-track session") {
  Rig r; Id m = r.media(480000); for (int k = 0; k < 128; ++k) { auto& t = r.audio(m, 0, 480000); t.volDb = -30; for (int i = 0; i < 4; ++i) t.inserts.push_back({r.s.newId(), "trim"}); }
  auto t0 = std::chrono::steady_clock::now(); r.render(480000); double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); printf("  128 tracks, 512 inserts: %.0fx real time on %u cores\n", 10 / s, std::thread::hardware_concurrency()); CHECK(s < 10);
}
TEST("pcm: float WAV maps back exactly") { auto v = noise(5000, 3, 9); std::string e; CHECK(writeFloatWav("/tmp/daw_t.wav", v.data(), 3, 5000, 96000, &e)); auto p = mapPcm("/tmp/daw_t.wav", &e); CHECK(p); if (p) { CHECK(p->channels == 3 && p->frames == 5000 && p->rate == 96000); CHECK(!memcmp(p->data, v.data(), v.size() * 4)); p->want(4000, 9999); } CHECK(!mapPcm("/tmp/nope.wav", &e)); }
