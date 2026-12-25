#include "engine/engine.h"
#include "io/demo.h"
#include "io/import.h"
#include "io/session_file.h"
#include "io/templates.h"
#include "test.h"
#include <cstring>
#include <numbers>
#include <random>
using namespace daw;
namespace {
const std::string kDir = "/tmp/io/session_test";
std::vector<float> mix(const Session& s, const MediaPool& p) { std::vector<float> o; renderSession(std::make_shared<Session>(s), p, {0, 480000, 0, 2, {}}, o); return o; }
void take(const OpenResult& r, MediaPool& p) { for (auto& [id, a] : r.audio) p.put(id, a); }
bool save(Session& s, MediaPool& p, const std::string& d, std::string* e = nullptr) { SaveResult r; bool ok = saveSession(s, p, d, {}, r, e); applySaved(s, r); return ok; }
}
TEST("io session: saved, moved and opened again it sounds the same") {
  removeFolder(kDir); MediaPool p; Session s = makeDemoSession(p); auto before = mix(s, p); std::string e, d = kDir + "/Caf\xC3\xA9"; CHECK(save(s, p, d, &e)); CHECK(listFolder(d + "/Audio", false, true).size() == s.media.size()); CHECK(save(s, p, d, &e)); CHECK(listFolder(d + "/Audio", false, true).size() == s.media.size()); CHECK(moveFile(d, kDir + "/Moved", &e));
  OpenResult r; CHECK(openSession(kDir + "/Moved", r, &e)); CHECK(r.notice.empty() && r.missing.empty()); if (!r.session) return; CHECK(r.session->toJson().dump() == s.toJson().dump()); MediaPool q; take(r, q); auto after = mix(*r.session, q); CHECK(before == after);
  SaveResult w; CHECK(saveSession(*r.session, q, kDir + "/As", {}, w, &e)); CHECK(w.paths.empty()); // paths were relative to the old folder, so a plain save cannot find them
}
TEST("io session: Save As brings the audio, a copy without audio leaves it") {
  removeFolder(kDir); MediaPool p; Session s = makeDemoSession(p); std::string e; CHECK(save(s, p, kDir + "/A", &e)); Session t = s; for (auto& m : t.media) { auto n = std::make_shared<Media>(*m); n->path = resolveIn(kDir + "/A", m->path); m = n; } // what the program does before saving elsewhere
  SaveResult r; CHECK(saveSession(t, p, kDir + "/B", {}, r, &e)); CHECK(r.paths.size() == s.media.size()); CHECK(listFolder(kDir + "/B/Audio", false, true).size() == s.media.size()); SaveOptions o; o.audio = false; SaveResult q; CHECK(saveSession(t, p, kDir + "/C", o, q, &e)); CHECK(q.paths.empty() && listFolder(kDir + "/C/Audio", false, true).empty()); OpenResult back; CHECK(openSession(kDir + "/C", back, &e) && back.missing.empty());
  removeFile(kDir + "/B/Audio/Hats.wav"); OpenResult m; CHECK(openSession(kDir + "/B", m, &e) && m.missing.size() == 1);
}
TEST("io session: a damaged file opens the newest good backup and says so") {
  removeFolder(kDir); MediaPool p; Session s = makeDemoSession(p); std::string e, d = kDir + "/D"; CHECK(save(s, p, d)); s.name = "Two"; CHECK(save(s, p, d)); s.name = "Three"; CHECK(save(s, p, d)); CHECK(listVersions(d).size() == 3); std::string t; readFile(d + "/session.json", t); std::mt19937 g(4);
  { File f; f.create(d + "/session.json"); f.write(t.substr(0, t.size() / 2)); } OpenResult r; CHECK(openSession(d, r, &e)); CHECK(r.session && r.session->name == "Two" && r.notice.find("backup") != r.notice.npos); removeFile(d + "/session.json"); OpenResult q; CHECK(openSession(d, q, &e) && q.session->name == "Two");
  auto u = t; u.replace(u.find("\"Three\""), 7, "\"Threa\""); { File f; f.create(d + "/session.json"); f.write(u); } OpenResult w; CHECK(openSession(d, w, &e) && w.session->name == "Threa" && !w.notice.empty()); CHECK(!openSession(kDir + "/none", r, &e) && !e.empty());
  MediaPool none; for (int k = 0; k < 150; ++k) { auto x = t; for (int i = 0; i < 1 + int(g() % 5); ++i) x[g() % x.size()] = "0123456789[]{},:\"-e"[g() % 19]; Session y; if (sessionFromText(x, y) && k % 10 == 0) { std::vector<float> o; renderSession(std::make_shared<Session>(y), none, {0, 5000, 0, 2, {}}, o); } }
}
TEST("io session: the edit log brings back every change") {
  removeFolder(kDir); makeFolder(kDir); MediaPool p; auto base = std::make_shared<Session>(makeDemoSession(p)); std::string f = kDir + "/edits.log", e; EditLog log; CHECK(log.start(f, base, &e)); Session s = *base; std::mt19937 g(3); int n = 0; Session r;
  for (int k = 0; k < 6; ++k) { switch (k) { case 0: s.edit(s.tracks[3]->id)->volDb = -7; break; case 1: s.tracks.erase(s.tracks.begin() + 2); break; case 2: std::swap(s.tracks[0], s.tracks[4]); break; case 3: s.markers.pop_back(); break; case 4: s.add({}); break; default: s.edit(s.tracks[5]->id)->clips().clear(); } log.note(std::make_shared<Session>(s)); if (k % 2) log.flush(); } log.flush(); CHECK(EditLog::replay(f, r, n, &e)); CHECK(n >= 3 && r.toJson().dump() == s.toJson().dump());
  std::string t; readFile(f, t); int64_t one = int64_t(t.size()); log.note(std::make_shared<Session>(s)); s.edit(s.tracks[1]->id)->pan = .5f; log.note(std::make_shared<Session>(s)); log.flush(); CHECK(fileSize(f) - one < 40000); log.stop(false); readFile(f, t); { File x; x.create(f); x.write(t.substr(0, t.size() - 30)); } int m = 0; CHECK(EditLog::replay(f, r, m) && r.tracks[1]->pan != .5f); // the torn last entry is dropped
  for (int k = 0; k < 60; ++k) { auto x = t; x[g() % x.size()] = char(g()); { File y; y.create(f); y.write(x); } EditLog::replay(f, r, m); }
}
TEST("io session: importing converts, keeps the stamp and says what it did") {
  removeFolder(kDir); makeFolder(kDir); std::vector<float> v; for (int k = 0; k < 44100 * 2; ++k) v.push_back(float(.5 * std::sin(2 * std::numbers::pi * 440 * (k / 2) / 44100))); WriteSpec w; w.path = kDir + "/Tone.wav"; w.rate = 44100; w.meta.stamp = 441000; w.meta.loops = {{0, 44100, 0}}; std::string e; { auto f = makeWriter(w, &e); f->write(v.data(), 44100); CHECK(f->finish(&e)); }
  Imported i, j; CHECK(importAudio(w.path, {kDir + "/Audio", 48000, ""}, i, &e)); CHECK(i.media.frames == 48000 && i.media.stamp == 480000 && i.media.meta["loops"].arr()[0].arr()[1].i() == 48000 && !i.note.empty()); CHECK(i.pcm && i.pcm->rate == 48000); if (i.pcm) CHECK_NEAR(i.pcm->data[2 * 24000 + 0], .5 * std::sin(2 * std::numbers::pi * 440 * .5), 1e-4);
  CHECK(importAudio(w.path, {kDir + "/Audio", 48000, ""}, j, &e) && j.media.path != i.media.path && j.media.meta["print"].s() == i.media.meta["print"].s()); CHECK(!importAudio(w.path, {kDir + "/Audio", 48000, ""}, j, &e, [](double) { return false; })); CHECK(listFolder(kDir + "/Audio", false, true).size() == 2); // nothing left behind
  CHECK(storeAudio(kDir + "/Audio", "Made: here", v.data(), 2, 100, 48000, j, &e) && fileName(j.media.path) == "Made- here.wav"); Session s; MediaPool p; Id id = addMedia(s, p, j); CHECK(p.get(id) && s.findMedia(id)->frames == 100);
}
TEST("io session: placing files on tracks, by order and by timestamp") {
  MediaPool p; Session s; s.startFrame = 25 * 3600; Track m; m.kind = TrackKind::Master; s.add(m); std::vector<Imported> f(3); for (int k = 0; k < 3; ++k) { f[size_t(k)].media.name = "F" + std::to_string(k); f[size_t(k)].media.channels = 1; f[size_t(k)].media.frames = 1000; f[size_t(k)].media.stamp = int64_t(3600 + k) * 48000; }
  CHECK(placeAudio(s, p, f, {PlaceOptions::NewTracks, 0, 500, false}).size() == 3); CHECK(s.tracks.size() == 4 && s.tracks.back()->kind == TrackKind::Master && s.tracks[0]->name == "F0" && s.tracks[2]->clips()[0].start == 500); Id t = s.tracks[0]->id; placeAudio(s, p, f, {PlaceOptions::OneTrack, t, 5000, false}); auto& c = s.track(t)->clips(); CHECK(c.size() == 4 && c[3].start == 7000);
  Id q = placeAudio(s, p, f, {PlaceOptions::OneTrack, 0, 0, true})[2]; bool ok = false; for (auto& x : s.tracks) for (auto& y : x->clips()) ok |= y.id == q && y.start == 96000; CHECK(ok); CHECK(placeAudio(s, p, f, {PlaceOptions::ListOnly, 0, 0, false}).empty() && s.media.size() == 12);
}
TEST("io session: every template is a sound session") {
  for (auto& t : templates()) { NewSession n; n.kind = t.id; n.rate = 96000; Session s; std::string e; CHECK(makeSession(n, s, &e)); CHECK(s.rate == 96000 && s.tempo->rate() == 96000); auto before = s.toJson().dump(); tidySession(s); CHECK(s.toJson().dump() == before); } removeFolder(kDir); MediaPool p; Session d = makeDemoSession(p); std::string e; CHECK(saveTemplate(d, kDir, "Mine", &e)); auto l = templates(kDir); CHECK(l.back().own && l.back().name == "Mine"); NewSession n; n.kind = l.back().id; n.rate = 96000; Session s; CHECK(makeSession(n, s, &e)); CHECK(s.tracks.size() == d.tracks.size() && s.media.empty() && s.end() == 0 && s.markers[1].t == 2 * d.markers[1].t); n.kind = "zzz"; CHECK(!makeSession(n, s, &e));
}
