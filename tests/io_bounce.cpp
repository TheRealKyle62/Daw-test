#include "io/bounce.h"
#include "io/demo.h"
#include "test.h"
#include <random>
#include <set>
using namespace daw;
namespace {
const std::string kDir = "/tmp/io/bounce_test";
std::vector<float> all(const std::string& p) { auto s = openAudio(p); std::vector<float> v; if (!s) { CHECK(!"open"); return v; } std::vector<float> b(size_t(4096 * s->info.channels)); while (int64_t n = s->read(b.data(), 4096)) v.insert(v.end(), b.begin(), b.begin() + n * s->info.channels); return v; }
double worst(const std::vector<float>& a, const std::vector<float>& b) { double m = a.size() == b.size() ? 0 : 99; for (size_t k = 0; k < std::min(a.size(), b.size()); ++k) m = std::max(m, double(std::fabs(a[k] - b[k]))); return m; }
struct Echo final : Processor { // repeats every quarter second at half level, so the tail has a known length
  static const ProcInfo& describe() { static const ProcInfo i{"test.echo", "Echo", "Test", Kind::Effect, {}, false, ""}; return i; } Echo() : Processor(describe()) {} std::vector<float> r[2]; size_t at = 0; void prepare(double, int) override { for (auto& x : r) x.assign(12000, 0.f); }
  void process(Block& b) override { for (int i = 0; i < b.frames; ++i) { for (int c = 0; c < std::min(2, b.channels); ++c) { float y = r[c][at] * .5f + b.ch[c][i]; b.ch[c][i] = r[c][at] = y; } if (++at == 12000) at = 0; } }
};
REGISTER_PROC(Echo)
}
TEST("io bounce: float file is the mix, and FLAC from the same pass matches the WAV") {
  removeFolder(kDir); MediaPool p; BounceSpec b; b.session = std::make_shared<Session>(makeDemoSession(p)); b.to = 300000; b.folder = kDir; b.targets = {{Format::Wav, 32, 0, 0}, {Format::Wav, 24, 0, 0}, {Format::Flac, 24, 0, 0}, {Format::Aiff, 16, 0, 44100}}; b.dither = Dither::None; b.naming = "{session} v{version} {bits}{format}"; BounceReport r; std::string e; CHECK(runBounce(b, p, r, &e)); CHECK(r.files.size() == 4); if (r.files.size() < 4) { puts(e.c_str()); return; }
  std::vector<float> ref; renderSession(b.session, p, {0, 300000, 0, 2, {}}, ref); CHECK(worst(all(r.files[0].path), ref) < 5e-7); CHECK(all(r.files[1].path) == all(r.files[2].path)); CHECK_NEAR(openAudio(r.files[3].path)->info.frames, 275625, 1); CHECK(fileName(r.files[0].path) == "Demo v1 32WAV.wav"); CHECK(listFolder(kDir, false, true).size() == 4); auto w = openAudio(r.files[1].path); CHECK(w->meta.stamp == 0 && w->meta.tags["title"] == "Demo");
}
TEST("io bounce: stems add up to the mix") {
  removeFolder(kDir); MediaPool p; Session s = makeDemoSession(p); BounceSpec b; b.session = std::make_shared<Session>(s); b.from = 480000; b.to = 780000; b.folder = kDir; b.targets = {{Format::Wav, 32, 0, 0}}; b.masterFx = false; BounceReport r; std::string e; CHECK(runBounce(b, p, r, &e)); auto mix = all(r.files[0].path);
  std::set<Id> buses; for (auto& t : s.tracks) if (t->kind == TrackKind::Audio) b.items.push_back(t->id); b.what = BounceSpec::Stems; BounceReport q; CHECK(runBounce(b, p, q, &e)); std::vector<float> sum(mix.size()); for (auto& f : q.files) { auto v = all(f.path); CHECK(v.size() == mix.size()); for (size_t k = 0; k < std::min(v.size(), sum.size()); ++k) sum[k] += v[k]; } double w = worst(sum, mix); printf("  stems against mix: %.0f dB\n", 20 * std::log10(w + 1e-12)); CHECK(w < 1e-3); // instruments may be missing from the stems but are silent or tiny here
  b.what = BounceSpec::Tracks; b.items = {s.tracks[3]->id}; CHECK(s.tracks[3]->channels == 1); BounceReport t; CHECK(runBounce(b, p, t, &e)); CHECK(openAudio(t.files[0].path)->info.channels == 1);
}
TEST("io bounce: tails ring out, loudness lands on target, cancelling leaves nothing") {
  removeFolder(kDir); MediaPool p; Session s; std::vector<float> n(48000 * 2 * 4); std::mt19937 g(1); for (auto& x : n) x = float(g() >> 8) / 1.6e8f - .05f; auto m = std::make_shared<Media>(); m->id = s.newId(); m->channels = 2; m->frames = 48000 * 4; s.media.push_back(m); p.put(m->id, makePcm(n, 2, 48000)); Track t; t.name = "N"; t.inserts.push_back({s.newId(), "test.echo"}); Clip c; c.id = s.newId(); c.media = m->id; c.len = 48000 * 4; t.clips().push_back(c); s.add(t);
  BounceSpec b; b.session = std::make_shared<Session>(s); b.to = 48000 * 2; b.tail = 20; b.folder = kDir; b.targets = {{Format::Wav, 24, 0, 0}}; b.level = BounceSpec::Loudness; b.lufs = -23; b.stamp = false; BounceReport r; std::string e; CHECK(runBounce(b, p, r, &e)); auto v = all(r.files[0].path); double sec = double(v.size()) / 96000; CHECK(sec > 4 && sec < 6.5); auto l = measureLoudness(v.data(), 2, int64_t(v.size()) / 2, 48000); CHECK_NEAR(l.integrated, -23, .05); CHECK_NEAR(r.files[0].heard.integrated, l.integrated, .05);
  b.lufs = -5; b.ceiling = -1; BounceReport q; CHECK(runBounce(b, p, q, &e)); CHECK(q.notes.size() == 1); auto w = all(q.files[0].path); CHECK(measureLoudness(w.data(), 2, int64_t(w.size()) / 2, 48000).truePeak < -.95); CHECK(q.text(b).find("LUFS") != std::string::npos); size_t before = listFolder(kDir, false, true).size(); int k = 0; CHECK(!runBounce(b, p, q, &e, [&](double) { return ++k < 5; })); CHECK(e == "Cancelled." && listFolder(kDir, false, true).size() == before); NameParts np; np.session = "A/B"; np.name = "Kick"; CHECK(expandName("{session}_{name} {number} {what}", np) == "A-B_Kick 01 {what}");
}
