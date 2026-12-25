#include "core/edit_tool.h"
#include "test.h"
using namespace daw;
namespace {
struct Desk { // a 1000 x 600 window, 100 samples a pixel, tracks 100 px high
  Session s; EditPrefs p; EditCanvas c; EditSel sel; int64_t cursor = 0; std::vector<Id> trk; std::string tip, msg; int64_t at = -1; EditDrag last;
  Desk() { s.tempo = std::make_shared<TempoMap>(std::vector<TempoPoint>{}, std::vector<MeterPoint>{}, 48000); c.spp = 100; auto m = std::make_shared<Media>(); m->id = s.newId(); m->channels = 1; m->frames = 1000000; s.media.push_back(m); for (int k = 0; k < 3; ++k) { Track t; t.height = 100; trk.push_back(s.add(t).id); } }
  Id clip(int t, int64_t start, int64_t len, int64_t off = 100000) { Clip k; k.id = s.newId(); k.media = s.media[0]->id; k.start = start; k.len = len; k.offset = off; auto& v = s.edit(trk[size_t(t)])->clips(); v.push_back(k); sortClips(v); return k.id; }
  const Clip& get(Id id) { static Clip none; auto* k = findClip(s, id); return k ? *k : none; }
  Zone zone(float x, float y, bool alt = false) { auto l = layoutRows(s, 1); EditScene e{s, l, c, p, sel, cursor}; return hitTest(e, {x, y, false, false, alt}).zone; }
  bool drag(float x0, float y0, float x1, float y1, int clicks = 1, bool ctrl = false, bool shift = false, bool alt = false) {
    auto l = layoutRows(s, 1); EditScene e{s, l, c, p, sel, cursor}; EditDrag d; Pointer a{x0, y0, ctrl, shift, alt}; if (!d.begin(e, hitTest(e, a), a, clicks)) return false; for (int k = 1; k <= 8; ++k) d.update(e, {x0 + (x1 - x0) * float(k) / 8, y0 + (y1 - y0) * float(k) / 8, ctrl, shift, alt}); tip = d.tip; d.finish(e, {x1, y1, ctrl, shift, alt}); last = d; bool ok = true; if (d.op) { Edit q{s, sel, p.mode, p.autoFollows, {}}; ok = d.op(q); msg = q.msg; } if (!d.op) sel = d.sel; if (d.locate) at = d.locateTo; return ok;
  }
};
}
TEST("edit tool: smart tool zones") {
  Desk d; d.clip(0, 10000, 20000); d.clip(0, 30000, 20000); CHECK(d.zone(200, 20) == Zone::Select); CHECK(d.zone(200, 70) == Zone::Grab); CHECK(d.zone(103, 40) == Zone::TrimL); CHECK(d.zone(296, 40) == Zone::TrimR); CHECK(d.zone(104, 5) == Zone::FadeIn); CHECK(d.zone(296, 5) == Zone::FadeOut); CHECK(d.zone(297, 95) == Zone::Cross); CHECK(d.zone(303, 95) == Zone::Cross); CHECK(d.zone(115, 90) == Zone::Gain); CHECK(d.zone(700, 50) == Zone::Select); CHECK(d.zone(200, 450) == Zone::None);
  d.s.edit(d.trk[1])->extra.set("view", "vol"); d.s.edit(d.trk[1])->autos.push_back({"vol", {{20000, 0}, {60000, -10}}}); LaneInfo l = laneInfo(d.s, *d.s.track(d.trk[1]), "vol"); float y = 100 + curveY(l, 0, 100, 1); CHECK(d.zone(200, y) == Zone::CurvePoint); CHECK(d.zone(100, y) == Zone::CurveLine); CHECK(d.zone(100, 190) == Zone::Select); float ym = 100 + curveY(l, -5, 100, 1); CHECK(d.zone(400, ym, true) == Zone::CurveBend);
  d.s.edit(d.trk[1])->autos[0].show = true; auto rows = layoutRows(d.s, 1); CHECK(rows.rows.size() == 4 && rows.rows[2].kind == EditRow::Lane && rows.rows[3].y == 260); d.s.edit(d.trk[2])->pinned = true; rows = layoutRows(d.s, 1); CHECK(rows.rows[0].track == d.trk[2] && rows.pinned == 100); d.c.top = 50; CHECK(rowAt(rows, d.c, 99)->track == d.trk[2]); CHECK(rowAt(rows, d.c, 101)->track == d.trk[0]);
}
TEST("edit tool: selecting with grid, shift and groups") {
  Desk d; Id a = d.clip(0, 10000, 20000); CHECK(d.drag(400, 20, 603, 220)); CHECK(d.sel.a == 40000 && d.sel.b == 60300 && d.sel.tracks.size() == 3 && d.at == 40000); d.drag(800, 20, 800, 20, 1, false, true); CHECK(d.sel.a == 40000 && d.sel.b == 80000); d.p.mode = EditMode::Grid; d.p.grid = {Step::Beats, 1}; d.drag(400, 20, 803, 20); CHECK(d.sel.a == 48000 && d.sel.b == 72000 && d.sel.tracks.size() == 1); d.drag(400, 20, 803, 20, 1, true); CHECK(d.sel.a == 40000);
  d.drag(200, 20, 200, 20, 2); CHECK(d.sel.clips == std::set<Id>{a} && d.sel.a == 10000 && d.sel.b == 30000); TrackGroup g; g.id = 99; g.tracks = {d.trk[0], d.trk[2]}; setTrackGroups(d.s, {g}); d.drag(700, 20, 700, 20); CHECK(d.sel.tracks.size() == 2);
}
TEST("edit tool: grabbing moves, copies, changes track and snaps") {
  Desk d; Id a = d.clip(0, 10000, 20000), b = d.clip(1, 10000, 5000); CHECK(d.drag(200, 70, 300, 70)); CHECK(d.get(a).start == 20000 && d.sel.clips.count(a)); CHECK(d.drag(300, 70, 350, 270)); const Track* t; findClip(d.s, a, &t); CHECK(t->id == d.trk[2] && d.get(a).start == 25000); CHECK(d.drag(300, 270, 400, 70, 1, false, false, true)); CHECK(d.s.track(d.trk[0])->clips().size() == 1 && d.get(a).start == 25000);
  d.p.mode = EditMode::Grid; d.p.grid = {Step::Beats, 1}; CHECK(d.drag(120, 170, 220, 170)); CHECK(d.get(b).start == 24000); d.s.edit(d.trk[1])->clips()[0].start = 25000; d.p.relative = true; CHECK(d.drag(260, 170, 520, 170)); CHECK(d.get(b).start == 49000); // whole beats from where it was
  d.p.mode = EditMode::Slip; d.sel = {}; auto keep = d.get(a).start; d.drag(300, 270, 302, 271); CHECK(d.get(a).start == keep); CHECK(d.last.op == nullptr); d.drag(300, 270, 310, 170, 1, false, true); CHECK(d.sel.clips.empty() || d.get(a).start == keep); // held shift only toggles or goes straight
  Desk q; Id c = q.clip(0, 10000, 20000); q.p.tool = Tool::Grabber; q.p.grab = GrabKind::Separate; q.sel.tracks = {q.trk[0]}; q.sel.a = 15000; q.sel.b = 20000; CHECK(q.drag(170, 50, 470, 50)); CHECK(q.s.track(q.trk[0])->clips().size() == 3 && q.get(c).len == 5000 && q.s.track(q.trk[0])->clips()[2].start == 45000);
  Desk w; Id x = w.clip(0, 0, 10000), y = w.clip(0, 10000, 6000); w.p.mode = EditMode::Shuffle; CHECK(w.drag(50, 70, 95, 70)); CHECK(w.get(y).start == 0 && w.get(x).start == 6000); w.p.mode = EditMode::Spot; w.drag(80, 70, 200, 70); CHECK(w.last.spot && w.get(x).start == 6000);
}
TEST("edit tool: trims, fades, crossfades, gain and slip") {
  Desk d; Id a = d.clip(0, 10000, 20000), b = d.clip(0, 30000, 20000); CHECK(d.drag(103, 40, 53, 40)); CHECK(d.get(a).start == 5000 && d.get(a).offset == 95000); CHECK(d.drag(52, 5, 102, 5)); CHECK(d.get(a).in.len == 5200 || d.get(a).in.len == 5000); CHECK(d.drag(303, 95, 320, 95)); CHECK(crossed(d.get(a), d.get(b)) && d.get(b).start == 28000 && d.get(b).in.len == 4000); CHECK(d.zone(300, 70) == Zone::CrossMove); CHECK(d.drag(300, 70, 330, 70)); CHECK(d.get(b).start == 31000 && d.get(a).end() == 35000); CHECK(d.drag(330, 70, 330, 70, 2)); CHECK(!crossed(d.get(a), d.get(b)));
  CHECK(d.drag(65, 92, 65, 52)); CHECK_NEAR(d.get(a).gainDb, 6, .01); CHECK(d.drag(200, 70, 250, 70, 1, true, false, true)); CHECK(d.get(a).start == 5000 && d.get(a).offset == 90000);
  d.p.trim = TrimKind::Loop; d.p.tool = Tool::Trim; CHECK(d.drag(500, 40, 800, 40)); CHECK(d.get(b).loopLen > 0 && d.get(b).end() == 83000 - 3000 + 0); CHECK(!d.tip.empty());
}
TEST("edit tool: automation by hand") {
  Desk d; Id t = d.trk[0]; d.s.edit(t)->extra.set("view", "vol"); auto L = [&] { return d.s.track(t)->lane("vol")->pts; }; LaneInfo l = laneInfo(d.s, *d.s.track(t), "vol"); auto Y = [&](float v) { return curveY(l, v, 100, 1); };
  CHECK(d.drag(200, Y(0), 200, Y(0))); CHECK(L().size() == 2); CHECK(d.drag(400, Y(0), 400, Y(-12))); CHECK(L().size() == 3); CHECK_NEAR(curveAt(L(), 40000, 0), -12, .1); CHECK(d.drag(400, Y(-12), 500, Y(-12))); CHECK_NEAR(curveAt(L(), 50000, 0), -12, .1); CHECK(d.drag(500, Y(-12), 500, Y(-12), 1, false, false, true)); CHECK(L().size() == 2);
  d.sel.tracks = {t}; d.sel.lanes.clear(); d.sel.a = 30000; d.sel.b = 60000; CHECK(d.drag(400, 10, 400, 10 + (Y(-6) - Y(0)))); CHECK_NEAR(curveAt(L(), 45000, 0), -6, .1); CHECK_NEAR(curveAt(L(), 29999, 0), 0, .01); CHECK_NEAR(curveAt(L(), 60001, 0), 0, .01);
  d.p.tool = Tool::Pencil; CHECK(d.drag(700, Y(0), 900, Y(-20))); CHECK_NEAR(curveAt(L(), 90000, 0), 0, .2); CHECK(curveAt(L(), 80000, 0) < -4); d.p.pencil = DrawShape::Square; d.p.mode = EditMode::Grid; d.p.grid = {Step::Beats, .25}; CHECK(d.drag(120, Y(0), 360, Y(-10))); int lo = 0, hi = 0; for (int64_t x = 12000; x < 36000; x += 600) { float v = curveAt(L(), x, 0); lo += std::fabs(v + 10) < .2f; hi += std::fabs(v) < .2f; } CHECK(lo > 15 && hi > 15);
  Desk q; Id c = q.clip(0, 10000, 20000); q.p.gainLines = true; auto G = gainInfo(); CHECK(q.drag(200, curveY(G, 0, 100, 1), 200, curveY(G, -9, 100, 1))); CHECK(q.get(c).gain.size() >= 1); CHECK_NEAR(curveAt(q.get(c).gain, 10000, 0), -9, .1);
}
TEST("edit tool: swiping takes, zooming, repairing") {
  Desk d; Id t = d.trk[0]; auto* x = d.s.edit(t); for (int k = 0; k < 3; ++k) { Playlist p; p.id = d.s.newId(); Clip c; c.id = d.s.newId(); c.media = 1; c.len = 80000; c.offset = 100000 * k; p.clips.push_back(c); x->lists.push_back(p); } x->list = 1; x->extra.set("view", "takes"); auto l = layoutRows(d.s, 1); CHECK(l.rows[1].kind == EditRow::Take && l.rows[1].index == 0 && l.rows[2].index == 2); CHECK(d.zone(300, l.rows[2].y + 20) == Zone::Swipe);
  CHECK(d.drag(200, l.rows[2].y + 20, 500, l.rows[2].y + 20)); auto* q = d.s.track(t); CHECK(q->lists.size() == 5 && isComp(*q, q->list) && q->clips().size() == 3); CHECK(q->lists[1].clips.size() == 1);
  d.p.tool = Tool::Zoomer; d.drag(200, 20, 400, 20); CHECK(d.last.zoom.set && d.last.zoom.a == 20000 && d.last.zoom.b == 40000); d.drag(200, 20, 200, 20); CHECK(d.last.zoom.b - d.last.zoom.a == 50000);
  Desk r; Id c = r.clip(0, 0, 20000); r.c.spp = .1; r.p.tool = Tool::Pencil; CHECK(r.zone(500, 50) == Zone::Repair); r.drag(500, 30, 700, 70); CHECK(r.last.repair.clip == c && r.last.repair.drawn.size() == 21 && r.last.repair.drawn.begin()->first == 100050); CHECK(r.last.repair.drawn.begin()->second > .3f && r.last.repair.drawn.rbegin()->second < -.3f);
}
