// Waveform overviews: loaded from beside the audio file, or built on a worker and saved there.
#include "ui/edit.h"
#include <filesystem>
#include <mutex>
namespace fs = std::filesystem;
namespace daw::editui {
namespace {
struct Entry { std::weak_ptr<const Pcm> of; PeaksPtr peaks; bool asked = false; };
struct Todo { Id id; PcmPtr pcm; std::string file; };
std::map<Id, Entry> g_map; std::vector<Todo> g_want; bool g_busy = false;
fs::path u8(const std::string& p) { return fs::path(reinterpret_cast<const char8_t*>(p.c_str())); }
std::string fileOf(App& app, const Media& m) { if (m.path.empty()) return {}; auto p = u8(m.path); if (p.is_relative()) { if (app.sessionPath.empty()) return {}; p = u8(app.sessionPath) / p; } std::error_code ec; if (!fs::is_regular_file(p, ec)) return {}; auto s = p.u8string(); return std::string(s.begin(), s.end()); }
PeaksPtr make(const Todo& t, const std::function<bool(double)>& pr) {
  uint64_t stamp = 0; if (!t.file.empty()) { std::error_code ec; auto p = u8(t.file); stamp = uint64_t(fs::file_size(p, ec)) * 1000003u ^ uint64_t(fs::last_write_time(p, ec).time_since_epoch().count()); if (auto k = loadPeaks(t.file + ".peaks", stamp); k && k->frames == t.pcm->frames && k->channels == t.pcm->channels) return k; } auto k = buildPeaks(*t.pcm, pr); if (k && stamp) savePeaks(*k, t.file + ".peaks", stamp); return k;
}
} // namespace
PeaksPtr peaksFor(App& app, Id media) {
  auto pcm = app.pool.get(media); if (!pcm) return nullptr; auto& e = g_map[media]; if (e.of.lock() != pcm) { e = {}; e.of = pcm; } if (e.peaks || e.asked) return e.peaks;
  auto* m = app.doc.s().findMedia(media); Todo t{media, pcm, m ? fileOf(app, *m) : std::string()}; e.asked = true; if (pcm->frames * pcm->channels < 3000000) return e.peaks = make(t, {}); // a few milliseconds
  g_want.push_back(std::move(t)); return nullptr;
}
void peaksTick(App& app) {
  if (g_busy || g_want.empty()) return; g_busy = true; auto todo = std::make_shared<std::vector<Todo>>(std::move(g_want)); g_want.clear(); auto got = std::make_shared<std::vector<PeaksPtr>>(todo->size());
  app.job("Drawing waveforms", [todo, got](std::atomic<float>& pr, std::atomic<bool>& stop) { for (size_t k = 0; k < todo->size() && !stop; ++k) { (*got)[k] = make((*todo)[k], [&](double x) { pr = float((double(k) + x) / double(todo->size())); return !stop.load(); }); } },
    [todo, got] { g_busy = false; for (size_t k = 0; k < todo->size(); ++k) { auto& e = g_map[(*todo)[k].id]; if (e.of.lock() == (*todo)[k].pcm) e.peaks = (*got)[k]; } });
}
std::string mediaFolder(App& app) { return (app.sessionPath.empty() ? app.settingsDir + "/Unsaved" : app.sessionPath) + "/Rendered"; }
} // namespace daw::editui
