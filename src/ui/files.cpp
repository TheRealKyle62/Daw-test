// Sessions: new, open, save, recover, import. The logic is in src/io; this file joins it to the program.
#include "ui/files.h"
#include "io/session_file.h"
#include "io/templates.h"
#include "ui/files_state.h"
#include "ui/settings.h"
#include "ui/settings_theme.h"
#include <windows.h>
namespace daw {
const FileFilter kAudioFilter{{"Audio", "*.wav;*.bwf;*.rf64;*.aif;*.aiff;*.aifc;*.flac;*.mp3;*.ogg;*.oga;*.m4a;*.aac;*.wma"}, {"All files", "*.*"}};
FilesState& files() { static FilesState* s = new FilesState; return *s; } // never destroyed, so nothing in it outlives the program's own shutdown in the wrong order
std::string sessionsFolder(App& app) { auto s = app.settings["sessionsFolder"].s(); return s.empty() ? joinPath(documentsFolder(), "Sessions") : s; }
std::string templatesFolder(App& app) { return joinPath(app.settingsDir, "Templates"); }
std::string workFolder(App& app) { if (!app.sessionPath.empty()) return app.sessionPath; auto& f = files(); if (f.scratch.empty()) f.scratch = joinPath(app.settingsDir, "Unsaved/" + nowStamp() + " " + std::to_string(GetCurrentProcessId())); return f.scratch; }
std::string audioFolder(App& app) { std::string a = joinPath(workFolder(app), "Audio"); makeFolder(a); return a; }
std::string mediaFile(App& app, const Media& m) { if (m.path.empty()) return {}; if (auto k = files().known.find(m.id); k != files().known.end()) return resolveIn(app.sessionPath, k->second); return resolveIn(app.sessionPath, m.path); }
void showHome(App&, bool on) { auto& f = files(); f.homeFocus = on && !f.home; f.home = on; }

std::vector<Recent> recentSessions(App& app) { std::vector<Recent> v; for (auto& r : app.settings["recent"].arr()) v.push_back({r["path"].s(), r["name"].s(), r["time"].i(), r["rate"].d(48000)}); return v; }
static void putRecent(App& app, const std::vector<Recent>& v) { Json a = Json::array(); for (size_t k = 0; k < v.size() && k < 30; ++k) a.push(Json::object().set("path", v[k].path).set("name", v[k].name).set("time", v[k].time).set("rate", v[k].rate)); app.settings.set("recent", a); app.saveSettings(); }
void addRecent(App& app, const std::string& path, const std::string& name, double rate) { auto v = recentSessions(app); std::erase_if(v, [&](auto& r) { return r.path == path; }); v.insert(v.begin(), {path, name, nowSeconds(), rate}); putRecent(app, v); }
void dropRecent(App& app, const std::string& path) { auto v = recentSessions(app); std::erase_if(v, [&](auto& r) { return r.path == path; }); putRecent(app, v); }

static std::string logPath(App& app) { return app.sessionPath.empty() ? joinPath(workFolder(app), "edits.log") : joinPath(app.sessionPath, "Backups/edits.log"); }
static void restartLog(App& app) { auto& f = files(); f.log.stop(true); f.logging = false; f.logBase = app.doc.ptr(); f.seen = app.doc.version(); f.lastAuto = ImGui::GetTime(); }
void startSession(App& app, SessionPtr s, const std::string& folder, std::map<Id, PcmPtr> audio) {
  auto& f = files(); app.engine->stop(); f.log.stop(true); if (!f.scratch.empty()) f.sweep.push_back(f.scratch); f.scratch.clear(); f.known.clear(); ++f.number;
  auto old = app.doc.ptr(); app.pool.clear(); for (auto& [id, p] : audio) app.pool.put(id, p); app.sel = {}; app.view = {}; app.cursor = 0; app.sessionPath = folder; app.doc.reset(std::move(s)); app.engine->locate(0); restartLog(app); showHome(app, false);
}
void openSessionFile(App& app, const std::string& path) {
  whenSafe(app, "open another session", [&app, path] {
    auto r = std::make_shared<OpenResult>(); auto err = std::make_shared<std::string>(); app.job("Opening " + fileName(fileExt(path) == "json" ? parentPath(path) : path), [=](std::atomic<float>& p, std::atomic<bool>& c) { if (!openSession(path, *r, err.get(), [&](double v) { p = float(v); return !c; })) r->session.reset(); },
      [&app, r, err, path] { if (!r->session) { app.toast(*err, true); return; } startSession(app, r->session, r->folder, std::move(r->audio)); addRecent(app, r->folder, r->session->name, r->session->rate); if (!r->notice.empty()) app.toast(r->notice, true); if (!r->missing.empty()) { app.settings.set("missingAsked", true); app.toast(std::to_string(r->missing.size()) + (r->missing.size() == 1 ? " audio file is" : " audio files are") + " missing. Choose File, Find missing files to look for " + (r->missing.size() == 1 ? "it." : "them."), true); } });
  });
}
void whenSafe(App& app, const std::string& doing, std::function<void()> then) { if (!app.doc.dirty()) then(); else files().safe.push_back({doing, std::move(then)}); }

// Saving. A plain save with every file already in place takes a few milliseconds and happens at once; otherwise audio is copied on a worker.
static void finishSave(App& app, bool untouched, const std::string& name, const std::string& folder, const SaveResult& r, std::function<void()> then) {
  auto& f = files(); app.sessionPath = folder; for (auto& [id, p] : r.paths) f.known[id] = p; for (auto& [id, a] : r.audio) app.pool.put(id, a); if (untouched) app.doc.markSaved(); // edits made while it was saving stay unsaved
  app.doc.quiet([&](Session& s) { for (auto& m : s.media) if (auto k = f.known.find(m->id); k != f.known.end() && m->path != k->second) { auto n = std::make_shared<Media>(*m); n->path = k->second; m = n; } s.name = name; });
  if (!f.scratch.empty()) { f.sweep.push_back(f.scratch); f.scratch.clear(); } restartLog(app); addRecent(app, folder, name, app.doc.s().rate); for (auto& n : r.notes) app.toast(n, true); app.toast("Saved " + name + "."); if (then) then();
}
static void saveTo(App& app, const std::string& folder, const std::string& name, bool copyOnly, bool audio, std::function<void()> then) {
  auto& f = files(); if (f.saving) { app.toast("Still saving. Try again in a moment."); return; } bool same = folder == app.sessionPath; auto snap = std::make_shared<Session>(app.doc.s()); snap->name = name; std::string old = app.sessionPath;
  if (!same) for (auto& m : snap->media) { auto full = mediaFile(app, *m); if (!full.empty() && full != m->path) { auto n = std::make_shared<Media>(*m); n->path = full; m = n; } } SaveOptions o; o.audio = audio; if (same) o.known = f.known; bool heavy = !same; for (auto& m : snap->media) { std::string p = same && f.known.count(m->id) ? f.known[m->id] : m->path; heavy |= !m->video && (p.empty() || (!old.empty() && relativeTo(old, resolveIn(old, p)) == resolveIn(old, p)) || old.empty()); }
  auto was = app.doc.ptr(); auto r = std::make_shared<SaveResult>(); auto err = std::make_shared<std::string>(); auto ok = std::make_shared<bool>(false);
  auto done = [&app, r, err, ok, snap, was, folder, copyOnly, same, then] { auto& g = files(); g.saving = false; if (!*ok) { app.toast("Not saved. " + *err, true); return; } if (copyOnly) { app.toast("A copy was saved in " + folder); if (then) then(); return; } if (!same) g.known.clear(); finishSave(app, app.doc.ptr() == was, snap->name, folder, *r, then); };
  f.saving = true; if (!heavy) { *ok = saveSession(*snap, app.pool, folder, o, *r, err.get()); done(); return; }
  app.job("Saving " + name, [=, &app](std::atomic<float>& p, std::atomic<bool>& c) { auto q = o; q.progress = [&](double v) { p = float(v); return !c; }; *ok = saveSession(*snap, app.pool, folder, q, *r, err.get()); if (!*ok && c) { files().saving = false; } }, done);
}
void saveSessionNow(App& app, std::function<void()> then) { if (app.sessionPath.empty()) { auto& f = files(); f.saveMode = 1; f.saveName = app.doc.s().name; f.saveFolder = sessionsFolder(app); f.saveThen = std::move(then); } else saveTo(app, app.sessionPath, app.doc.s().name, false, true, std::move(then)); }

static void savedDialogDone(App& app) { auto& f = files(); std::string name = f.saveName, folder = joinPath(f.saveFolder, safeName(name)); app.settings.set("sessionsFolder", f.saveFolder); saveTo(app, folder, name, f.saveMode == 3, f.saveAudio || f.saveMode != 3, f.saveThen); f.saveMode = 0; f.saveThen = {}; }
bool centredModal(const char* title, bool* open, float w, float h) { if (!ImGui::IsPopupOpen(title)) ImGui::OpenPopup(title); ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, {.5f, .5f}); ImGui::SetNextWindowSize({ui::px(w), ui::px(h)}, ImGuiCond_Always); return ImGui::BeginPopupModal(title, open, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | (h > 0 ? 0 : ImGuiWindowFlags_AlwaysAutoResize)); }
void drawSaveDialog(App& app) {
  auto& f = files(); if (!f.saveMode) return; bool open = true; const char* t = f.saveMode == 1 ? "Save session" : f.saveMode == 2 ? "Save session as" : "Save a copy";
  if (centredModal(t, &open, 520)) {
    ImGui::TextUnformatted("Name"); if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere(); ImGui::SetNextItemWidth(-FLT_MIN); textInput("##name", f.saveName, "Session name");
    ImGui::TextUnformatted("Folder"); float bw = ui::px(90); ImGui::SetNextItemWidth(-bw - ImGui::GetStyle().ItemSpacing.x); textInput("##folder", f.saveFolder); ImGui::SameLine(); if (ImGui::Button("Browse...", {bw, 0})) if (auto p = pickFolder(app, "Where should the session go?", f.saveFolder); !p.empty()) f.saveFolder = p;
    if (f.saveMode == 3) ImGui::Checkbox("Copy the audio too", &f.saveAudio); std::string to = joinPath(f.saveFolder, safeName(f.saveName)); bool there = isSessionFolder(to) && to != app.sessionPath, bad = f.saveName.find_first_not_of(' ') == std::string::npos || f.saveFolder.empty(); int64_t room = freeBytes(f.saveFolder);
    quietText("Makes the folder " + to + (room >= 0 ? "\n" + plainSize(room) + " free on this disk." : "")); if (there) { ImGui::PushStyleColor(ImGuiCol_Text, ui::theme().red); ImGui::PushTextWrapPos(0); ImGui::TextUnformatted("A session with this name is already there. Choose another name."); ImGui::PopTextWrapPos(); ImGui::PopStyleColor(); }
    ImGui::Spacing(); bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter); if (primaryButton(f.saveMode == 3 ? "Save copy" : "Save", !there && !bad, ui::px(110)) || (enter && !there && !bad)) { ImGui::CloseCurrentPopup(); savedDialogDone(app); } ImGui::SameLine(); if (ImGui::Button("Cancel", {ui::px(90), 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) open = false; if (!open) { f.saveMode = 0; f.saveThen = {}; ImGui::CloseCurrentPopup(); } ImGui::EndPopup();
  } else if (!open) { f.saveMode = 0; f.saveThen = {}; }
}
void drawSafeDialog(App& app) {
  auto& f = files(); if (f.safe.empty() || f.saveMode) return; bool open = true; if (centredModal("Save changes?", &open, 440)) { ImGui::PushTextWrapPos(0); ImGui::Text("%s has changes that are not saved. Save them before you %s?", app.doc.s().name.c_str(), f.safe.front().doing.c_str()); ImGui::PopTextWrapPos(); ImGui::Spacing(); auto then = f.safe.front().then; int a = 0; if (primaryButton("Save", true, ui::px(100))) a = 1; ImGui::SameLine(); if (ImGui::Button("Don't save", {ui::px(100), 0})) a = 2; ImGui::SameLine(); if (ImGui::Button("Cancel", {ui::px(90), 0}) || ImGui::IsKeyPressed(ImGuiKey_Escape)) a = 3;
    if (a) { f.safe.clear(); ImGui::CloseCurrentPopup(); } ImGui::EndPopup(); if (a == 1) saveSessionNow(app, then); else if (a == 2) then(); } else if (!open) f.safe.clear();
}

void importFiles(App& app, const std::vector<std::string>& paths, const PlaceOptions& o) {
  if (paths.empty()) return; showHome(app, false); std::string dir = audioFolder(app); double rate = app.doc.s().rate; int no = files().number; struct Work { std::vector<Imported> ok; std::vector<std::string> bad; }; auto w = std::make_shared<Work>();
  app.job(paths.size() == 1 ? "Importing " + fileName(paths[0]) : "Importing " + std::to_string(paths.size()) + " files", [=](std::atomic<float>& p, std::atomic<bool>& c) { for (size_t k = 0; k < paths.size() && !c; ++k) { Imported i; std::string e; if (importAudio(paths[k], {dir, rate, ""}, i, &e, [&](double v) { p = float((double(k) + v) / double(paths.size())); return !c; })) w->ok.push_back(std::move(i)); else if (!c) w->bad.push_back(e); } if (c) for (auto& i : w->ok) { i.pcm.reset(); removeFile(i.media.path); } },
    [&app, w, o, no] {
      if (files().number != no) { for (auto& i : w->ok) { i.pcm.reset(); removeFile(i.media.path); } app.toast("Another session was opened, so the import was dropped."); return; } for (size_t k = 0; k < w->bad.size() && k < 3; ++k) app.toast(w->bad[k], true); if (w->bad.size() > 3) app.toast(std::to_string(w->bad.size() - 3) + " more files could not be imported.", true); if (w->ok.empty()) return;
      for (auto& i : w->ok) i.media.path = relativeTo(app.sessionPath, i.media.path); std::vector<Id> made; app.doc.edit(w->ok.size() == 1 ? "Import " + w->ok[0].media.name : "Import audio", [&](Session& s) { made = placeAudio(s, app.pool, w->ok, o); return true; }); app.sel.clips = {made.begin(), made.end()}; std::string note = w->ok.size() == 1 ? w->ok[0].note : ""; app.toast((w->ok.size() == 1 ? "Imported " + w->ok[0].media.name + "." : "Imported " + std::to_string(w->ok.size()) + " files.") + (note.empty() ? "" : " " + note));
    });
}
static void findLost(App& app) {
  auto& f = files(); auto look = [&](const std::string& log, const std::string& folder) { if (!fileExists(log) || EditLog::inUse(log)) return; Session s; int n = 0; if (EditLog::replay(log, s, n) && n > 0) f.lost.push_back({log, folder, s.name, n, fileTime(log)}); else removeFile(log); }; std::string root = joinPath(app.settingsDir, "Unsaved");
  for (auto& d : listFolder(root, true, false)) { if (d.empty() || d[0] < '0' || d[0] > '9') continue; std::string p = joinPath(root, d); if (fileExists(joinPath(p, "edits.log"))) look(joinPath(p, "edits.log"), ""); if (!fileExists(joinPath(p, "edits.log"))) f.sweep.push_back(p); } for (auto& r : recentSessions(app)) look(joinPath(r.path, "Backups/edits.log"), r.path);
}
void recoverLost(App& app, const Lost& l) {
  Session s; int n = 0; std::string e; if (!EditLog::replay(l.log, s, n, &e)) { app.toast(e, true); return; } std::string home = l.folder.empty() ? parentPath(l.log) : l.folder; OpenResult r; loadAudio(s, home, r); auto good = std::make_shared<Session>(s); if (l.folder.empty()) for (auto& m : good->media) if (!m->path.empty()) { auto x = std::make_shared<Media>(*m); x->path = resolveIn(home, m->path); m = x; }
  std::string log = l.log; std::erase_if(files().lost, [&](auto& x) { return x.log == log; }); startSession(app, good, l.folder, std::move(r.audio)); if (l.folder.empty()) files().scratch = home; app.doc.edit("Recovered work", [](Session&) { return true; }); files().logBase = app.doc.ptr(); app.toast("Brought back " + std::to_string(n) + (n == 1 ? " change" : " changes") + " to " + good->name + ". Save to keep them.");
}
void forgetLost(const Lost& l) { std::string log = l.log; removeFile(log); if (l.folder.empty()) files().sweep.push_back(parentPath(log)); std::erase_if(files().lost, [&](auto& x) { return x.log == log; }); }

static void filesTick(App& app) {
  auto& f = files(); bool test = testRun(); static bool first = true; if (first) { first = false; if (!test) { findLost(app); if (app.sessionPath.empty() && !app.doc.dirty()) showHome(app, true); } }
  if (!f.drops.empty()) { auto d = std::move(f.drops); f.drops.clear(); std::vector<std::string> p; for (auto& x : d) p.push_back(x.path); PlaceOptions o; o.where = d[0].track ? PlaceOptions::OneTrack : PlaceOptions::NewTracks; o.track = d[0].track; o.at = d[0].at; importFiles(app, p, o); }
  if (f.seen != app.doc.version()) { f.seen = app.doc.version(); if (!test && app.doc.ptr() != f.logBase && !f.home) { if (!f.logging) { std::string e; f.logging = f.log.start(logPath(app), f.logBase ? f.logBase : app.doc.ptr(), &e); if (!f.logging) { static bool told = false; if (!told) app.toast("Crash recovery is off: " + e, true); told = true; } } if (f.logging) f.log.note(app.doc.ptr()); } }
  double now = ImGui::GetTime(), every = std::clamp(app.settings["autosaveMinutes"].d(5), 1.0, 60.0) * 60; if (!test && app.doc.dirty() && !app.sessionPath.empty() && !f.saving && now - f.lastAuto > every) { f.lastAuto = now; auto s = app.doc.ptr(); std::string d = app.sessionPath; f.autoThread = std::jthread([s, d] { autosave(*s, d); }); } if (!app.doc.dirty()) f.lastAuto = now;
  if (!f.sweep.empty() && now > f.nextSweep) { f.nextSweep = now + 3; std::erase_if(f.sweep, [](auto& p) { return removeFolder(p); }); }
  static std::string shown; std::string t = app.doc.s().name + (app.doc.dirty() ? " (changed)" : ""); if (t != shown && app.hwnd) { shown = t; SetWindowTextW(HWND(app.hwnd), osPath(t).wstring().c_str()); }
  if (app.quit) { f.log.stop(true); f.autoThread = {}; if (!f.scratch.empty()) { app.engine->stop(); removeFolder(f.scratch); } }
}
REGISTER_FEATURE(filesFeature) {
  { Session s; makeSession({}, s); app.doc.reset(std::make_shared<Session>(s)); }
  app.perFrame.push_back([&app] { filesTick(app); }); app.overlays.push_back([&app] { if (files().home) drawHome(app); drawSaveDialog(app); drawSafeDialog(app); });
  auto has = [&app] { return !files().home && !app.doc.s().tracks.empty(); };
  app.add(Command{"file.new", "New session...", "File", "Ctrl+N", [&app] { showHome(app, true); }, {}, {}});
  app.add(Command{"file.open", "Open session...", "File", "Ctrl+O", [&app] { auto p = pickFiles(app, "Open a session", {{"Sessions", "session.json;*.json"}}, false, sessionsFolder(app)); if (!p.empty()) openSessionFile(app, p[0]); }, {}, {}});
  app.add(Command{"file.home", "Home and recent sessions", "File", "", [&app] { showHome(app, !files().home); }, {}, [] { return files().home; }});
  app.add(Command{"file.save", "Save", "File", "Ctrl+S", [&app] { saveSessionNow(app); }, has, {}});
  app.add(Command{"file.saveAs", "Save as...", "File", "Ctrl+Shift+S", [&app] { auto& f = files(); f.saveMode = app.sessionPath.empty() ? 1 : 2; f.saveName = app.doc.s().name; f.saveFolder = app.sessionPath.empty() ? sessionsFolder(app) : parentPath(app.sessionPath); }, has, {}});
  app.add(Command{"file.saveCopy", "Save a copy...", "File", "", [&app] { auto& f = files(); f.saveMode = 3; f.saveName = app.doc.s().name + " copy"; f.saveFolder = app.sessionPath.empty() ? sessionsFolder(app) : parentPath(app.sessionPath); }, has, {}});
  app.add(Command{"file.saveTemplate", "Save as template", "File", "", [&app] { std::string e; if (saveTemplate(app.doc.s(), templatesFolder(app), app.doc.s().name, &e)) app.toast("Saved. " + app.doc.s().name + " is now in the list when you make a new session."); else app.toast(e, true); }, has, {}});
  app.add(Command{"file.close", "Close session", "File", "Ctrl+Shift+W", [&app] { whenSafe(app, "close the session", [&app] { Session s; makeSession({}, s); startSession(app, std::make_shared<Session>(s)); showHome(app, true); }); }, has, {}});
  app.add(Command{"file.reveal", "Show session folder", "File", "", [&app] { revealFile(app.sessionPath); }, [&app] { return !app.sessionPath.empty(); }, {}});
  app.add(Command{"file.import", "Audio...", "File/Import", "Ctrl+Shift+I", [&app] { auto p = pickFiles(app, "Import audio", kAudioFilter); PlaceOptions o; o.at = app.cursor; importFiles(app, p, o); }, {}, {}});
  app.add(Command{"file.importStamp", "Audio at its own timestamp...", "File/Import", "", [&app] { auto p = pickFiles(app, "Import audio at its original time", kAudioFilter); PlaceOptions o; o.at = app.cursor; o.byStamp = true; importFiles(app, p, o); }, {}, {}});
  app.add(Command{"file.importTrack", "Audio onto the selected track...", "File/Import", "", [&app] { auto p = pickFiles(app, "Import audio onto the selected track", kAudioFilter); PlaceOptions o; o.where = PlaceOptions::OneTrack; o.track = app.sel.tracks.empty() ? app.sel.focusTrack : *app.sel.tracks.begin(); o.at = app.cursor; importFiles(app, p, o); }, [&app] { return app.sel.focusTrack || !app.sel.tracks.empty(); }, {}});
  app.add(Command{"file.quit", "Quit", "File", "", [&app] { if (files().saving) { app.toast("Still saving. Try again in a moment."); return; } whenSafe(app, "quit", [&app] { app.quit = true; }); }, {}, {}});
  app.importers.push_back([&app](const std::string& p, Id track, int64_t at) { if (isSessionFolder(p) || fileName(p) == "session.json" || (fileExt(p) == "json" && fileName(parentPath(p)) == "Backups")) { openSessionFile(app, p); return true; } if (!looksLikeAudio(p)) return false; files().drops.push_back({p, track, at}); return true; });
}
} // namespace daw
