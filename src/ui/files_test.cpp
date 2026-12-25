// Hidden command "test.files": saves, reopens, imports and bounces through the real program and Windows' own codecs.
// Results go to files-test.txt in the settings folder; the program's exit code is 4 when something failed.
#include "io/bounce.h"
#include "offline/loudness.h"
#include "ui/files_state.h"
#include <cmath>
#include <numbers>
namespace daw {
namespace {
struct Log { std::string text, path; bool bad = false; void say(bool ok, const std::string& t) { text += (ok ? "ok    " : "FAIL  ") + t + "\r\n"; bad |= !ok; saveFile(path, text); } void note(const std::string& t) { text += "note  " + t + "\r\n"; saveFile(path, text); } };
// Level of a tone in a file and how far its start has moved, found by matching against the original.
void codec(Log& l, const std::string& dir, Format f, int kbps, double rate) {
  const int n = int(rate * 3); std::vector<float> x(size_t(n * 2)); for (int i = 0; i < n; ++i) { double e = i < rate || i > rate * 2 ? 0 : std::sin((i - rate) / rate * std::numbers::pi); x[size_t(2 * i)] = float(.5 * e * std::sin(2 * std::numbers::pi * 997 * i / rate)); x[size_t(2 * i + 1)] = float(.25 * e * std::sin(2 * std::numbers::pi * 3001 * i / rate)); }
  const char* name = f == Format::Mp3 ? "MP3" : "AAC"; std::string e, why = systemCanWrite(f), p = joinPath(dir, std::string("tone") + (f == Format::Mp3 ? ".mp3" : ".m4a")); if (!why.empty()) { l.note(std::string(name) + " cannot be written here: " + why); return; }
  WriteSpec w; w.path = p; w.format = f; w.kbps = kbps; w.rate = rate; w.meta.tags["title"] = "Tone"; auto o = makeWriter(w, &e); if (!o) { l.note(std::string(name) + " encoder would not start: " + e); return; } bool ok = o->write(x.data(), n) && o->finish(&e); l.say(ok, std::string(name) + " written, " + plainSize(fileSize(p)) + " " + e); if (!ok) return;
  auto s = openAudio(p, &e); if (!s) { l.say(false, std::string(name) + " did not read back: " + e); return; } std::vector<float> y, b(size_t(4096 * s->info.channels)); while (int64_t k = s->read(b.data(), 4096)) y.insert(y.end(), b.begin(), b.begin() + k * s->info.channels); int ch = s->info.channels; double q = 0, r = 0; for (size_t i = 0; i < y.size(); i += size_t(ch)) q += y[i] * y[i]; for (size_t i = 0; i < x.size(); i += 2) r += x[i] * x[i]; char t[200]; double c1 = 0, c0 = 0; for (size_t i = 0; i < y.size(); i += size_t(ch)) { c1 += double(i / size_t(ch)) * y[i] * y[i]; c0 += y[i] * y[i]; }
  snprintf(t, sizeof t, "%s reads back: %d channels, %.0f Hz, %.3f s, level %+.2f dB, moved %+.1f ms", name, ch, s->info.rate, double(y.size()) / ch / s->info.rate, 10 * std::log10(q / r + 1e-12), (c1 / (c0 + 1e-12) / s->info.rate - 1.5) * 1000); l.say(ch == 2 && s->info.rate == rate && std::fabs(10 * std::log10(q / r + 1e-12)) < .5, t);
}
}
REGISTER_FEATURE(filesTestFeature) {
  app.add(Command{"test.files", "Test files", "", "", [&app] {
    app.settings.set("testFailed", false); auto l = std::make_shared<Log>(); l->path = joinPath(app.settingsDir, "files-test.txt"); std::string dir = joinPath(app.settingsDir, "FilesTest"); app.sessionPath.clear(); removeFolder(dir); makeFolder(dir); auto end = [&app, l] { l->text += l->bad ? "FAILED\r\n" : "ALL GOOD\r\n"; saveFile(l->path, l->text); if (l->bad) app.settings.set("testFailed", true); };
    app.doc.markSaved(); app.run("help.demo"); app.doc.edit("Change", [](Session& s) { s.edit(s.tracks[1]->id)->volDb = -7; return true; }); auto& f = files(); f.saveMode = 1; f.saveName = "Test: one"; f.saveFolder = dir; f.saveAudio = true;
    f.saveThen = [&app, l, dir, end] {
      l->say(app.sessionPath == joinPath(dir, "Test- one") && !app.doc.dirty(), "saved in " + app.sessionPath); l->say(listFolder(joinPath(app.sessionPath, "Audio"), false, true).size() == app.doc.s().media.size(), "every sound is in the Audio folder"); auto before = std::make_shared<std::string>(app.doc.s().toJson().dump());
      std::vector<float> x(48000); for (size_t i = 0; i < x.size(); ++i) x[i] = float(std::sin(double(i) * .05)); WriteSpec w; w.path = joinPath(dir, "In.wav"); w.channels = 1; w.rate = 44100; { auto o = makeWriter(w); o->write(x.data(), 48000); o->finish(); }
      for (auto& i : app.importers) if (i(w.path, 0, 96000)) break; app.job("Waiting", [](auto&, auto&) { std::this_thread::sleep_for(std::chrono::milliseconds(1500)); }, [&app, l, dir, end, before] {
        auto& s = app.doc.s(); auto* m = s.media.back().get(); l->say(m->name == "In" && m->frames == 52245 && !resolveIn(app.sessionPath, m->path).empty() && m->path == "Audio/In.wav", "imported and converted: " + m->path + ", " + std::to_string(m->frames) + " frames"); l->say(app.doc.stepName(app.doc.step()) == "Import In", "import is one undo step"); app.doc.undo(); app.doc.redo(); saveSessionNow(app); l->say(!app.doc.dirty(), "saved again at once"); auto text = std::make_shared<std::string>(app.doc.s().toJson().dump()); size_t vers = listVersions(app.sessionPath).size(); l->say(vers == 2, std::to_string(vers) + " versions kept");
        openSessionFile(app, app.sessionPath); app.job("Waiting", [](auto&, auto&) { std::this_thread::sleep_for(std::chrono::milliseconds(1500)); }, [&app, l, dir, end, text] {
          l->say(app.doc.s().toJson().dump() == *text, "opened again exactly as saved"); auto pcm = app.pool.get(app.doc.s().media[0]->id); l->say(bool(pcm), "audio is mapped from disk"); BounceSpec b; b.session = app.doc.ptr(); b.to = 480000; b.folder = joinPath(dir, "Out"); b.targets = {{Format::Wav, 24, 0, 0}, {Format::Flac, 24, 0, 0}}; b.dither = Dither::None; for (Format k : {Format::Mp3, Format::Aac}) if (systemCanWrite(k).empty()) b.targets.push_back({k, 24, 192, 0});
          app.job("Bouncing", [&app, l, dir, b](auto&, auto&) { BounceReport r; std::string e; bool ok = runBounce(b, app.pool, r, &e); l->say(ok, "bounced " + std::to_string(r.files.size()) + " files " + e); for (auto& x : r.files) { auto s = openAudio(x.path, &e); l->say(bool(s), fileName(x.path) + " " + plainSize(fileSize(x.path)) + (s ? "" : " " + e)); } l->say(listFolder(b.folder, false, true).size() == r.files.size(), "no leftovers beside the bounces"); codec(*l, dir, Format::Mp3, 256, 48000); codec(*l, dir, Format::Aac, 192, 44100); std::string made = joinPath(app.settingsDir, "given.m4a"); if (fileExists(made)) { auto s = openAudio(made, &e); l->say(bool(s), "given.m4a " + (s ? s->info.kind : e)); if (s) { int64_t n = 0; std::vector<float> q(size_t(4096 * s->info.channels)); while (int64_t k = s->read(q.data(), 4096)) n += k; l->say(n > 0, "given.m4a decoded to " + std::to_string(n) + " frames at " + std::to_string(int(s->info.rate))); } } }, end);
        });
      });
    };
    confirmSave(app);
  }, {}, {}});
}
} // namespace daw
