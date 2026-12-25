#include "io/session_file.h"
#include "io/audio_file.h"
#include "io/resample.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <unordered_map>
#include <unordered_set>
namespace daw {
constexpr int kMaxPcm = 16;
static const char kCheck[] = ",\n \"check\": \"";
static std::string hex(uint64_t v, int n) { char b[24]; snprintf(b, sizeof b, "%0*llx", n, (unsigned long long)v); return b; }
std::string sessionText(const Session& s) { std::string t = s.toJson().dump(1); size_t e = t.rfind("\n}"); if (e == t.npos) return t; t.resize(e); return t + kCheck + hex(hashBytes(t.data(), t.size()), 16) + "\"\n}\n"; }
bool sessionFromText(const std::string& t, Session& out, std::string* err, bool* edited) {
  Json j; std::string e; if (!Json::parse(t, j, &e)) { if (err) *err = "The session file is damaged (" + e + ")."; return false; } if (!Session::fromJson(j, out, err)) return false;
  if (edited) { size_t c = t.rfind(kCheck); *edited = c != t.npos && j["check"].s() != hex(hashBytes(t.data(), c), 16); } tidySession(out); return true;
}
void tidySession(Session& s) {
  static constexpr int64_t kFar = int64_t(1) << 46; auto pos = [](int64_t& v, int64_t lo) { v = std::clamp(v, lo, int64_t(kFar)); }; auto num = [](float& v, float lo, float hi, float def) { v = std::isfinite(v) ? std::clamp(v, lo, hi) : def; }; std::unordered_set<Id> seen, media;
  Id top = 0; for (auto& t : s.tracks) top = std::max(top, t->id); if (s.nextId > (Id(1) << 60) || !s.nextId) s.nextId = std::max<Id>(1, std::min(top, Id(1) << 59) + (Id(1) << 32)); auto fresh = [&](Id& id) { if (!id || !seen.insert(id).second) { id = s.newId(); seen.insert(id); } };
  std::vector<std::shared_ptr<const Media>> md; for (auto& m : s.media) if (m && m->id && media.insert(m->id).second) { seen.insert(m->id); if (m->channels < 0 || m->channels > 16 || m->frames < 0 || !(m->rate > 0)) { auto n = std::make_shared<Media>(*m); n->channels = std::clamp(n->channels, 0, 16); n->frames = std::max<int64_t>(0, n->frames); if (!(n->rate > 0)) n->rate = s.rate; md.push_back(n); } else md.push_back(m); } s.media = std::move(md);
  std::vector<TrackPtr> tr; for (auto& p : s.tracks) {
    Track t = *p; fresh(t.id); for (auto& i : t.inserts) fresh(i.id); for (auto& x : t.sends) { fresh(x.id); num(x.db, kMinDb, 24, 0); num(x.pan, -1, 1, 0); } num(t.volDb, kMinDb, 24, 0); num(t.pan, -1, 1, 0); t.height = std::clamp(t.height, 12, 2000); t.delay = std::clamp<int64_t>(t.delay, -(1 << 21), 1 << 21); if (t.lists.empty()) t.lists.emplace_back(); t.list = std::clamp(t.list, 0, int(t.lists.size()) - 1);
    for (auto& l : t.lists) { fresh(l.id); for (auto& c : l.clips) { fresh(c.id); pos(c.start, -kFar); pos(c.len, 0); pos(c.offset, -kFar); pos(c.loopLen, 0); pos(c.in.len, 0); pos(c.out.len, 0); num(c.gainDb, kMinDb, 60, 0); if (c.media && !media.count(c.media)) c.media = 0; } sortClips(l.clips); } tr.push_back(std::make_shared<Track>(std::move(t)));
  }
  for (auto& p : tr) { bool fix = false; auto ok = [&](Id id) { return !id || std::any_of(tr.begin(), tr.end(), [&](auto& t) { return t->id == id; }); }; fix = !ok(p->out) || !ok(p->folder) || !ok(p->vca); for (auto& x : p->sends) fix |= !ok(x.dest) || !x.dest; for (auto& i : p->inserts) fix |= !ok(i.side); for (Id o : p->outs) fix |= !o || !ok(o); if (!fix) continue; Track t = *p; if (!ok(t.out)) t.out = 0; if (!ok(t.folder)) t.folder = 0; if (!ok(t.vca)) t.vca = 0; std::erase_if(t.sends, [&](auto& x) { return !x.dest || !ok(x.dest); }); std::erase_if(t.outs, [&](Id o) { return !o || !ok(o); }); for (auto& i : t.inserts) if (!ok(i.side)) i.side = 0; p = std::make_shared<Track>(std::move(t)); }
  s.tracks = std::move(tr); for (auto& m : s.markers) { fresh(m.id); pos(m.t, -kFar); pos(m.len, 0); } s.bits = s.bits == 16 || s.bits == 32 ? s.bits : 24;
}
bool isSessionFolder(const std::string& p) { return fileExists(joinPath(p, "session.json")); }

bool saveSession(const Session& in, const MediaPool& pool, const std::string& folder, const SaveOptions& o, SaveResult& r, std::string* err) {
  for (const char* d : {"", "/Audio", "/Backups", "/Rendered"}) if (!makeFolder(folder + d, err)) return false; Session s = in; std::string audio = joinPath(folder, "Audio"), file = joinPath(folder, "session.json"); std::unordered_set<Id> used; for (auto& t : s.tracks) for (auto& l : t->lists) for (auto& c : l.clips) used.insert(c.media);
  int64_t total = 1, done = 0; for (auto& m : s.media) total += std::max<int64_t>(1, m->frames);
  for (auto& mp : s.media) {
    Media m = *mp; if (auto k = o.known.find(m.id); k != o.known.end()) m.path = k->second; std::string from = resolveIn(folder, m.path), rel = relativeTo(folder, from); bool inside = !m.path.empty() && rel != from; auto step = [&](double f) { return !o.progress || o.progress((double(done) + f * double(m.frames)) / double(total)); };
    if (m.path.empty() || (!inside && o.audio && !m.video)) {
      std::string to = freePath(audio, safeName(fileStem(m.name.empty() ? "Audio" : m.name)), "wav"); auto pcm = pool.get(m.id); std::string why; bool ok = false;
      if (!m.path.empty() && fileExists(from) && fileExt(from) == "wav") ok = copyFile(from, to, &why, step);
      else if (pcm) { WriteSpec w; w.path = to; w.bits = 32; w.channels = pcm->channels; w.rate = pcm->rate; w.meta = metaFromJson(m.meta); w.meta.loops.clear(); w.meta.markers.clear(); auto f = makeWriter(w, &why); ok = f != nullptr; for (int64_t at = 0; ok && at < pcm->frames;) { int64_t n = std::min<int64_t>(1 << 18, pcm->frames - at); ok = f->write(pcm->data + at * pcm->channels, n) && step(double(at) / double(std::max<int64_t>(1, pcm->frames))); at += n; } ok = ok && f->finish(&why); }
      else { if (!m.path.empty()) { r.notes.push_back(m.name + " is missing, so the link to it was kept as it is."); done += m.frames; continue; } if (used.count(m.id)) r.notes.push_back(m.name + " has no audio to save."); done += m.frames; continue; }
      if (!ok) { if (o.progress && !o.progress(0)) why = "Cancelled."; if (err) *err = why.empty() ? "The disk is full or the audio could not be written." : why; return false; } r.paths[m.id] = m.path = relativeTo(folder, to); if (auto p = mapPcm(to)) r.audio[m.id] = p;
    } else m.path = rel;
    done += std::max<int64_t>(1, m.frames); mp = std::make_shared<Media>(std::move(m));
  }
  if (o.progress && !o.progress(1)) { if (err) *err = "Cancelled."; return false; } std::string text = sessionText(s);
  if (o.backup && fileExists(file)) { std::string old; Session t; if (readFile(file, old) && old != text && sessionFromText(old, t)) { std::string stem = nowStamp(); if (!copyFile(file, freePath(joinPath(folder, "Backups"), stem, "json"))) r.notes.push_back("The version before this one could not be kept."); thinBackups(folder); } }
  return saveFile(file, text, err);
}
void applySaved(Session& s, const SaveResult& r) { for (auto& m : s.media) if (auto i = r.paths.find(m->id); i != r.paths.end()) { auto n = std::make_shared<Media>(*m); n->path = i->second; m = n; } }

bool loadAudio(const Session& s, const std::string& folder, OpenResult& r, const Progress& p) {
  size_t k = 0; for (auto& m : s.media) {
    if (p && !p(double(k++) / double(s.media.size()))) return false; if (m->video) continue; std::string f = resolveIn(folder, m->path); if (m->path.empty() || !fileExists(f)) { r.missing.push_back(m->id); continue; }
    if (auto pcm = mapPcm(f)) { if (pcm->channels <= kMaxPcm) { r.audio[m->id] = pcm; continue; } }
    auto src = openAudio(f); if (!src || src->info.channels > kMaxPcm) { r.missing.push_back(m->id); continue; } int ch = src->info.channels; std::vector<float> b(size_t(65536 * ch)), all; Resampler rs(src->info.rate, s.rate, ch); while (int64_t n = src->read(b.data(), 65536)) { rs.push(b.data(), n, all); if (all.size() > (size_t(1) << 30)) break; } rs.finish(all); r.audio[m->id] = makePcm(std::move(all), ch, s.rate); // someone swapped in an ordinary file
  }
  return true;
}
bool openSession(const std::string& path, OpenResult& r, std::string* err, const Progress& p) {
  std::string folder = fileExt(path) == "json" ? parentPath(path) : path; if (fileName(folder) == "Backups") folder = parentPath(folder); std::string file = joinPath(folder, "session.json"), text, why; Session s; bool edited = false, ok = readFile(file, text, &why) && sessionFromText(text, s, &why, &edited);
  if (!ok) { if (why.find("newer version") != why.npos) { if (err) *err = why; return false; } for (auto& v : listVersions(folder)) if (!v.current && readVersion(v.path, s)) { ok = true; r.notice = (fileExists(file) ? "The session file was damaged" : "The session file was missing") + std::string(", so the newest good backup was opened instead. It was saved ") + plainTime(v.time) + "."; break; } if (!ok) { if (err) *err = why + (folderExists(joinPath(folder, "Backups")) ? " No good backup was found either." : ""); return false; } }
  else if (edited) r.notice = "session.json was changed outside this program. Check that everything looks right."; r.folder = folder; r.session = std::make_shared<Session>(std::move(s)); if (!loadAudio(*r.session, folder, r, p)) { if (err) *err = "Cancelled."; return false; } return true;
}
static int64_t stampTime(const std::string& n) { std::tm t{}; if (sscanf(n.c_str(), "%4d-%2d-%2d %2d.%2d.%2d", &t.tm_year, &t.tm_mon, &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) != 6) return 0; t.tm_year -= 1900; --t.tm_mon; t.tm_isdst = -1; return std::max<int64_t>(0, int64_t(std::mktime(&t))); }
std::vector<Version> listVersions(const std::string& folder) {
  std::vector<Version> v; std::string dir = joinPath(folder, "Backups"); for (auto& n : listFolder(dir, false, true)) if (fileExt(n) == "json") { Version x; x.path = joinPath(dir, n); x.time = stampTime(n); if (!x.time) x.time = fileTime(x.path); x.autosave = n.find(" auto") != n.npos; x.bytes = fileSize(x.path); v.push_back(x); }
  std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.time != b.time ? a.time > b.time : a.path.size() != b.path.size() ? a.path.size() > b.path.size() : naturalLess(b.path, a.path); }); std::string f = joinPath(folder, "session.json"); if (fileExists(f)) v.insert(v.begin(), {f, fileTime(f), false, true, fileSize(f)}); return v;
}
bool readVersion(const std::string& path, Session& out, std::string* err) { std::string t; return readFile(path, t, err) && sessionFromText(t, out, err); }
bool autosave(const Session& s, const std::string& folder, std::string* err) { std::string d = joinPath(folder, "Backups"); if (!makeFolder(d, err) || !saveFile(freePath(d, nowStamp() + " auto", "json"), sessionText(s), err)) return false; thinBackups(folder); return true; }
void thinBackups(const std::string& folder) { auto v = listVersions(folder); int64_t now = nowSeconds(), last = -1; int kept = 0; for (auto& x : v) { if (x.current) continue; if (++kept <= 20) continue; int64_t age = now - x.time, slot = age < 86400 ? x.time / 3600 : age < 60 * 86400 ? x.time / 86400 + (int64_t(1) << 40) : -2; if (slot == -2 || slot == last) removeFile(x.path); else last = slot; } }

// ---- Edit log. One line an entry: a checksum, then JSON holding only what changed.
void EditLog::put(const Json& j) { std::string t = j.dump(); t = hex(crc32(t.data(), t.size()), 8) + " " + t + "\n"; f_.write(t); f_.flush(); bytes_ += int64_t(t.size()); }
static Json headOf(const Session& s) { Session h = s; h.tracks.clear(); return h.toJson(); }
void EditLog::record(const Session& s) {
  Json j = Json::object(), tr = Json::array(), order = Json::array(); std::unordered_map<Id, const Track*> old; if (last_) for (auto& t : last_->tracks) old[t->id] = t.get(); bool same = last_ && last_->tracks.size() == s.tracks.size(); for (size_t k = 0; k < s.tracks.size(); ++k) { auto& t = s.tracks[k]; if (auto i = old.find(t->id); i == old.end() || i->second != t.get()) tr.push(trackToJson(*t)); same = same && last_->tracks[k]->id == t->id; order.push(t->id); }
  Json h = headOf(s); std::string ht = h.dump(); if (ht != head_) { j.set("head", h); head_ = ht; } if (tr.size()) j.set("tracks", tr); if (!same) j.set("order", order); if (j.size()) put(j);
}
bool EditLog::start(const std::string& path, SessionPtr base, std::string* err) { stop(false); path_ = path; head_.clear(); bytes_ = 0; if (!makeFolder(parentPath(path), err) || !f_.create(path, err)) return false; put(Json::object().set("all", base->toJson())); head_ = headOf(*base).dump(); last_ = std::move(base); next_.reset(); th_ = std::jthread([this](std::stop_token st) { work(st); }); return f_.ok(); }
void EditLog::note(SessionPtr s) { { std::lock_guard l(m_); next_ = std::move(s); } cv_.notify_all(); }
void EditLog::flush() { std::unique_lock l(m_); cv_.wait(l, [&] { return (!next_ && !busy_) || !th_.joinable(); }); }
void EditLog::work(std::stop_token st) {
  std::unique_lock l(m_); for (;;) {
    cv_.wait(l, st, [&] { return bool(next_); }); if (!next_) return; auto s = std::move(next_); next_.reset(); busy_ = true; l.unlock();
    if (s != last_) { if (bytes_ > (64 << 20)) { std::string tmp = path_ + ".new"; File old = std::move(f_); if (f_.create(tmp)) { bytes_ = 0; put(Json::object().set("all", s->toJson())); f_.close(); old.close(); moveFile(tmp, path_); f_.append(path_); head_ = headOf(*s).dump(); } else f_ = std::move(old); } else record(*s); last_ = s; }
    l.lock(); busy_ = false; cv_.notify_all(); if (!st.stop_requested()) cv_.wait_for(l, st, std::chrono::milliseconds(600), [] { return false; }); // dragging a fader becomes one or two entries, not hundreds
  }
}
void EditLog::stop(bool remove) { if (th_.joinable()) { flush(); th_.request_stop(); th_.join(); } th_ = {}; if (f_) f_.close(); if (remove && !path_.empty()) removeFile(path_); last_.reset(); }
bool EditLog::inUse(const std::string& p) {
#ifdef _WIN32
  std::error_code e; auto a = osPath(p), b = osPath(p + ".t"); std::filesystem::rename(a, b, e); if (e) return true; std::filesystem::rename(b, a, e); // Windows will not rename a file someone has open for writing
#endif
  return false;
}
bool EditLog::replay(const std::string& p, Session& out, int& changes, std::string* err) {
  std::string t; changes = 0; if (!readFile(p, t, err)) return false; bool have = false; Json head; std::vector<Id> order; std::unordered_map<Id, TrackPtr> tr;
  for (size_t at = 0; at < t.size();) {
    size_t e = t.find('\n', at); if (e == t.npos || e - at < 10) break; std::string_view line(t.data() + at, e - at); at = e + 1; auto body = line.substr(9); Json j; if (line.substr(0, 8) != hex(crc32(body.data(), body.size()), 8) || !Json::parse(body, j)) break;
    if (j["all"].isObj()) { Session s; if (!Session::fromJson(j["all"], s)) break; head = headOf(s); order.clear(); tr.clear(); for (auto& x : s.tracks) { order.push_back(x->id); tr[x->id] = x; } if (!have) changes = 0; have = true; continue; } if (!have) break;
    ++changes; if (j["head"].isObj()) head = j["head"]; for (auto& x : j["tracks"].arr()) { auto n = std::make_shared<Track>(trackFromJson(x)); Id id = n->id; tr[id] = std::move(n); } if (j["order"].isArr()) { order.clear(); for (auto& x : j["order"].arr()) order.push_back(Id(x.i())); }
  }
  if (!have) { if (err) *err = "The recovery file is damaged from the start."; return false; } Session s; if (!Session::fromJson(head, s, err)) return false; for (Id id : order) if (auto i = tr.find(id); i != tr.end()) s.tracks.push_back(i->second); out = std::move(s); tidySession(out); return true;
}
} // namespace daw
