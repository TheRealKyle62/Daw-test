#include "core/autowrite.h"
#include "core/tracks.h"
#include "test.h"
#include <algorithm>
using namespace daw;
namespace {
struct Desk { Session s; Id master, a, b, bus; Desk() { NewTracks m; m.kind = TrackKind::Master; master = newTracks(s, m)[0]; NewTracks n; n.count = 2; auto v = newTracks(s, n); a = v[0]; b = v[1]; NewTracks x; x.kind = TrackKind::Aux; x.name = "Reverb"; bus = newTracks(s, x)[0]; } };
bool allThere(const Session& s) { for (auto& t : s.tracks) { auto ok = [&](Id i) { return !i || isDeviceOut(i) || s.track(i); }; if (!ok(t->out) || !ok(t->folder) || !ok(t->vca)) return false; for (auto& x : t->sends) if (!ok(x.dest)) return false; for (auto& x : t->inserts) if (!ok(x.side)) return false; } return true; }
}
TEST("mix: fader travel goes there and back, and 0 dB is where people expect it") {
  for (float db = -80; db <= 12; db += 0.37f) CHECK_NEAR(faderDb(faderPos(db)), db, 1e-3); CHECK(faderPos(kMinDb) == 0); CHECK(faderDb(0) == kMinDb); CHECK_NEAR(faderPos(0), .78, 1e-6); float last = -1; for (int k = 0; k <= 1000; ++k) { float p = faderPos(faderDb(float(k) / 1000)); CHECK(p >= last); last = p; }
  float v = 9; CHECK(parseDb("-6", v) && v == -6); CHECK(parseDb("+3.5 dB", v) && v == 3.5f); CHECK(parseDb("-inf", v) && v == kMinDb); CHECK(parseDb("99", v) && v == 12); CHECK(!parseDb("loud", v)); CHECK(!parseDb("", v)); CHECK(dbText(kMinDb) == "-inf" && dbText(-6.24f) == "-6.2" && dbText(3) == "+3.0" && dbText(-0.01f) == "0.0");
  CHECK(parsePan("L30", v) && v == -.3f); CHECK(parsePan("30 right", v) && v == .3f); CHECK(parsePan("c", v) && v == 0); CHECK(!parsePan("zebra", v)); CHECK(panText(-.3f) == "<30" && panText(0) == "C");
}
TEST("mix: moving faders together keeps their offsets past the end of the travel") {
  Desk d; d.s.edit(d.a)->volDb = 5; d.s.edit(d.b)->volDb = -20; std::map<Id, float> st{{d.a, 5.f}, {d.b, -20.f}}; nudgeFaders(d.s, st, 20); CHECK(d.s.track(d.a)->volDb == 12 && d.s.track(d.b)->volDb == 0); nudgeFaders(d.s, st, 3); CHECK(d.s.track(d.a)->volDb == 8 && d.s.track(d.b)->volDb == -17);
}
TEST("mix: inserts and sends take their automation with them") {
  Desk d; auto& s = d.s; Id i = addInsert(s, d.a, "trim"), j = addInsert(s, d.a, "trim"); std::string key = "ins:" + std::to_string(i) + ":gain"; s.edit(d.a)->autos.push_back({key, {{0, -3}, {100, 3}}}); setModulators(*s.edit(d.a), {[&] { Modulator m; m.id = s.newId(); m.target = key; m.depth = .2f; return m; }()});
  CHECK(moveInsert(s, d.a, i, d.a, 2)); CHECK(s.track(d.a)->inserts[0].id == j && s.track(d.a)->inserts[1].id == i); CHECK(moveInsert(s, d.a, i, d.b, 0)); CHECK(!s.track(d.a)->lane(key) && s.track(d.b)->lane(key) && s.track(d.b)->lane(key)->pts.size() == 2); CHECK(modulators(*s.track(d.a)).empty() && modulators(*s.track(d.b)).size() == 1);
  Id c = copyInsert(s, d.b, i, d.a, 0); CHECK(c && c != i && s.track(d.a)->lane("ins:" + std::to_string(c) + ":gain") && s.track(d.b)->lane(key)); CHECK(removeInsert(s, d.b, i) && s.track(d.b)->autos.empty() && modulators(*s.track(d.b)).empty());
  Id x = addSend(s, d.a, d.bus); CHECK(x); s.edit(d.a)->autos.push_back({"send:" + std::to_string(x) + ":vol", {{0, -9}}}); CHECK(moveSend(s, d.a, x, d.b, 0) && s.track(d.b)->lane("send:" + std::to_string(x) + ":vol") && s.track(d.a)->sends.empty()); CHECK(!addSend(s, d.bus, d.bus)); CHECK(!moveSend(s, d.b, x, d.bus, 0));
  for (int k = 0; k < 20; ++k) addInsert(s, d.b, "trim"); CHECK(int(s.track(d.b)->inserts.size()) == kMaxInserts); CHECK(!moveInsert(s, d.a, c, d.b, 0));
}
TEST("mix: feedback is found through outputs, sends, sidechains, followers and master faders") {
  Desk d; auto& s = d.s; CHECK(!wouldFeedBack(s, d.a, d.bus)); addSend(s, d.a, d.bus); auto p = loopThrough(s, d.bus, d.a); CHECK(p.size() == 2 && p[0] == d.a && p[1] == d.bus); CHECK(feeders(s, d.bus).count(d.a) == 1);
  Id i = addInsert(s, d.b, "trim"); findInsert(*s.edit(d.b), i)->side = d.bus; CHECK(wouldFeedBack(s, d.b, d.a)); Modulator m; m.id = s.newId(); m.follow = true; m.source = d.b; m.target = "vol"; NewTracks n; Id e = newTracks(s, n)[0]; setModulators(*s.edit(e), {m}); CHECK(wouldFeedBack(s, e, d.a)); CHECK(!wouldFeedBack(s, d.a, e));
  NewTracks q; q.kind = TrackKind::Master; q.out = d.bus; q.name = "Reverb trim"; Id mf = newTracks(s, q)[0]; CHECK(mainMaster(s) == d.master && masterOn(s, d.bus) == mf && resolveDest(s, d.a, d.bus) == mf && resolveDest(s, mf, d.bus) == d.bus); CHECK(wouldFeedBack(s, d.bus, d.a));
}
TEST("mix: snapshots come back exactly and say what changed") {
  Desk d; auto& s = d.s; Id i = addInsert(s, d.a, "trim", "Trim"); findInsert(*s.edit(d.a), i)->params["gain"] = -3; Id x = addSend(s, d.a, d.bus, false, -6); s.edit(d.a)->volDb = -3; auto was = trackToJson(*s.track(d.a)).dump(); Id snap = takeSnapshot(s, "Before"); CHECK(compareSnapshot(s, snap).empty());
  s.edit(d.a)->volDb = -5.2f; findInsert(*s.edit(d.a), i)->params["gain"] = 4; findInsert(*s.edit(d.a), i)->bypass = true; removeSend(s, d.a, x); addInsert(s, d.b, "trim", "Trim"); auto c = compareSnapshot(s, snap); CHECK(c.size() == 5); CHECK(std::find(c.begin(), c.end(), "Audio 1: volume -5.2 dB, was -3.0 dB") != c.end());
  CHECK(applySnapshot(s, snap, PartAll)); CHECK(compareSnapshot(s, snap).empty()); s.edit(d.a)->extra = {}; CHECK(trackToJson(*s.track(d.a)).dump() == was); s.edit(d.b)->volDb = -9; applySnapshot(s, snap, PartAll, {d.a}); CHECK(s.track(d.b)->volDb == -9); CHECK(deleteSnapshot(s, snap) && snapshots(s).empty());
}
TEST("mix: pasting a channel copies the parts asked for, with new ids") {
  Desk d; auto& s = d.s; Id i = addInsert(s, d.a, "trim"); s.edit(d.a)->volDb = -7; s.edit(d.a)->autos.push_back({"ins:" + std::to_string(i) + ":gain", {{0, 1}}}); addSend(s, d.a, d.bus); pasteChannel(s, *s.track(d.a), d.b, PartInserts | PartSends | PartAuto); auto* b = s.track(d.b); CHECK(b->volDb == 0 && b->inserts.size() == 1 && b->inserts[0].id != i && b->lane("ins:" + std::to_string(b->inserts[0].id) + ":gain") && b->sends.size() == 1);
  std::vector<std::string> sk; pasteChannel(s, *s.track(d.a), d.bus, PartAll, &sk); CHECK(sk.size() == 1 && s.track(d.bus)->sends.empty() && s.track(d.bus)->volDb == -7);
}
TEST("tracks: names, duplicates and deletes leave nothing dangling") {
  Desk d; auto& s = d.s; CHECK(s.tracks.back()->id == d.master && s.track(d.a)->name == "Audio 1" && s.track(d.b)->name == "Audio 2"); addSend(s, d.a, d.bus); Id i = addInsert(s, d.a, "trim"); findInsert(*s.edit(d.a), i)->side = d.b; Clip c; c.id = s.newId(); c.len = 100; s.edit(d.a)->clips().push_back(c); s.edit(d.a)->autos.push_back({"ins:" + std::to_string(i) + ":gain", {{0, 1}}});
  auto v = duplicateTracks(s, {d.a, d.bus}, {2}); CHECK(v.size() == 4); auto* t = s.track(v[0]); CHECK(t->sends[0].dest == v[1] && t->inserts[0].id != i && t->lane("ins:" + std::to_string(t->inserts[0].id) + ":gain") && t->clips()[0].id != c.id && t->inserts[0].side == d.b); std::set<Id> ids; int n = 0; for (auto& q : s.tracks) { for (auto& k : q->inserts) ids.insert(k.id), ++n; for (auto& k : q->clips()) ids.insert(k.id), ++n; for (auto& k : q->sends) ids.insert(k.id), ++n; } CHECK(int(ids.size()) == n);
  CHECK(deleteTracks(s, {d.bus, d.b, v[1]})); CHECK(allThere(s)); CHECK(s.track(d.a)->sends.empty() && s.track(d.a)->inserts[0].side == 0);
}
TEST("tracks: folders nest, carry audio and never contain themselves") {
  Desk d; auto& s = d.s; Id f = folderAround(s, {d.a, d.b}, "Band", true); CHECK(s.track(d.a)->folder == f && s.track(d.a)->out == f && s.trackIndex(f) == 0 && s.trackIndex(d.b) == 2); Id g = folderAround(s, {d.b}, "Inner", false); CHECK(s.track(g)->folder == f && s.track(d.b)->folder == g && s.track(d.b)->out == f && folderDepth(s, *s.track(d.b)) == 2); CHECK(tracksInside(s, f).size() == 3);
  CHECK(!moveTracks(s, {f}, 0, g)); CHECK(!moveTracks(s, {f}, 0, f)); s.edit(f)->extra.set("closed", true); CHECK(!isShown(s, *s.track(d.b)) && isShown(s, *s.track(f))); s.edit(f)->extra.set("closed", false); CHECK(putInFolder(s, {d.b}, 0)); CHECK(s.track(d.b)->folder == f && s.track(d.b)->out == f); CHECK(putInFolder(s, {d.b}, 0)); CHECK(s.track(d.b)->folder == 0 && s.track(d.b)->out == 0 && s.trackIndex(d.b) > s.trackIndex(g));
  s.edit(g)->mute = true; putInFolder(s, {d.b}, g); CHECK(isMutedByParents(s, *s.track(d.b))); auto all = s; CHECK(deleteTracks(all, {f}, true) && !all.track(d.a) && allThere(all)); CHECK(deleteTracks(s, {f})); CHECK(s.track(d.a) && s.track(d.a)->folder == 0 && s.track(d.a)->out == 0 && allThere(s));
}
TEST("tracks: presets, search and heights") {
  Desk d; auto& s = d.s; addSend(s, d.a, d.bus, true, -12); addInsert(s, d.a, "trim"); s.edit(d.a)->volDb = -4; Json p = trackPreset(s, *s.track(d.a)); Json r; CHECK(Json::parse(p.dump(), r)); Id n = trackFromPreset(s, r); auto* t = s.track(n); CHECK(t && t->sends.size() == 1 && t->sends[0].dest == d.bus && t->sends[0].pre && t->volDb == -4 && t->inserts.size() == 1); Session other; std::vector<std::string> miss; Id o = trackFromPreset(other, r, -1, &miss); CHECK(other.track(o)->sends.empty() && miss.size() == 1 && miss[0] == "Reverb");
  s.edit(d.b)->mute = true; CHECK(trackMatches(s, *s.track(d.b), "muted audio") && !trackMatches(s, *s.track(d.a), "muted") && trackMatches(s, *s.track(d.bus), "rev")); setSolo(s, {d.a}, true); setSolo(s, {d.b}, true, SoloClick::Only); CHECK(!s.track(d.a)->solo && s.track(d.b)->solo); int h = fitHeight(s, 500); CHECK(h * int(s.tracks.size()) <= 500);
}
TEST("mix: names and layouts of inputs and outputs") {
  Desk d; auto& s = d.s; IoSetup io = defaultIo(2, 4); io.out[1].name = "Headphones"; setIoSetup(s, io); CHECK(ioSetup(s) == io); CHECK(destName(s, deviceOut(2)) == "Headphones" && destName(s, deviceOut(6)) == "Out 7-8" && destName(s, 0) == "Main mix" && destName(s, d.bus) == "Reverb"); CHECK(inputName(s, "in:0", 2) == "In 1-2" && inputName(s, "bus:" + std::to_string(d.bus), 2) == "Reverb");
  suspend(s, d.a, AutoVol, true); suspend(s, 0, AutoFx, true); CHECK(suspended(s, *s.track(d.a)) == (AutoVol | AutoFx) && suspended(s, *s.track(d.b)) == AutoFx); AutoLane l{"vol", {{0, 1}}}; CHECK(!autoPlays(s, *s.track(d.a), l) && autoPlays(s, *s.track(d.b), l)); suspend(s, 0, AutoAll, false); CHECK(suspended(s, *s.track(d.b)) == 0);
}
