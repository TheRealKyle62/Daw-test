#include "core/doc.h"
#include "test.h"
using namespace daw;
TEST("model: a full session survives saving") {
  Session s; s.name = "T"; s.fps = {30000, 1001, true}; s.tempo = std::make_shared<TempoMap>(std::vector<TempoPoint>{{0, 97.3, true}, {16, 140, false}}, std::vector<MeterPoint>{{0, 7, 8}}, 48000);
  Track t; t.name = "Gtr"; t.volDb = -3.3f; t.inserts.push_back({s.newId(), "comp", "Comp", true, Json::object().set("x", 1), 0, {{"thresh", -20.f}}}); t.sends.push_back({s.newId(), 9, -6, .5f, true, false});
  t.autos.push_back({"vol", {{0, -3, Shape::SCurve}, {100, 0, Shape::Hold}}, true, true, 70});
  Clip c; c.id = s.newId(); c.name = "a"; c.start = 5; c.len = 1000; c.in = {64, Shape::Log}; c.gain = {{0, -3}, {50, 2}}; auto m = std::make_shared<MidiData>(); m->notes.push_back({1.5, .25, 64, 99, 10, 3, .5f, true}); m->ctl.push_back({0, 1, 0, 0, -.5f}); c.midi = m; t.clips().push_back(c); s.add(t);
  s.markers.push_back({s.newId(), 77, 0, "Verse", "", 0, 1, 0, {}});
  Json j; CHECK(Json::parse(s.toJson().dump(1), j)); Session r; CHECK(Session::fromJson(j, r)); CHECK(r.toJson().dump() == s.toJson().dump()); CHECK(r.nextId == s.nextId); CHECK(r.tracks[0]->clips()[0].midi->notes[0] == m->notes[0]);
  std::string e; CHECK(!Session::fromJson(Json::object(), r, &e) && !e.empty());
}
TEST("doc: undo, redo, merging and sharing") {
  Doc d; Id a = 0, b = 0; d.edit("Add", [&](Session& s) { a = s.add({}).id; b = s.add({}).id; return true; }); auto before = d.ptr();
  for (int k = 0; k < 10; ++k) d.edit("Fader", [&](Session& s) { s.edit(a)->volDb = float(-k); return true; }, "f1");
  CHECK(d.steps() == 3); CHECK(d.s().track(a)->volDb == -9); CHECK(before->track(a)->volDb == 0); CHECK(d.s().track(b) == before->track(b)); // untouched track is shared
  d.endMerge(); d.edit("Fader", [&](Session& s) { s.edit(a)->volDb = 1; return true; }, "f1"); CHECK(d.steps() == 4);
  CHECK(d.undo() && d.undo()); CHECK(d.ptr() == before); CHECK(d.redo()); CHECK(d.s().track(a)->volDb == -9); CHECK(!d.edit("no", [](Session&) { return false; })); CHECK(d.steps() == 4);
  CHECK(d.dirty()); d.markSaved(); CHECK(!d.dirty()); d.undo(); CHECK(d.dirty()); d.redo(); CHECK(!d.dirty());
}
