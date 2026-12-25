#include "core/midi_ctl.h"
#include "test.h"
using namespace daw;
TEST("midi: a controller curve plays what is drawn, within one step, and keeps its points") {
  Clip c; c.midi = std::make_shared<MidiData>(); CtlId id{0, 1, 0}; CtlCurve p{{0, 0, Shape::SCurve}, {4, 1, Shape::Hold}, {5, .5f, Shape::Exp}, {7, .1f, Shape::Linear}}; setLaneCurve(c, id, p); CHECK(laneCurve(c, id) == p); auto& ev = c.midi->ctl; float v = 0; size_t k = 0; double worst = 0;
  for (double b = 0; b < 8; b += .001) { while (k < ev.size() && ev[k].beat <= b) v = ev[k++].v; worst = std::max(worst, double(std::fabs(v - ctlCurveAt(p, b, 0)))); } CHECK(worst < .5 / 127 + .012); CHECK(ev.size() < 400); for (auto& e : ev) CHECK_NEAR(e.v * 127, std::round(e.v * 127), 1e-4);
  auto d = copyMidi(c); d->ctl[3].v = 1; c.midi = d; CHECK(laneCurve(c, id) != p); Clip r; auto rd = std::make_shared<MidiData>(); for (int i = 0; i < 500; ++i) rd->ctl.push_back({i * .01, 1, 0, 0, float(std::sin(i * .02))}); r.midi = rd; auto f = laneCurve(r, {1, 0, 0}); CHECK(f.size() < 60); for (int i = 0; i < 500; ++i) if (std::fabs(ctlCurveAt(f, i * .01, 0) - std::sin(i * .02)) > .007) { CHECK(!"fit"); break; } // recorded events become few points
  auto q = replaceSpan(p, 1, 2, {{1, .9f}, {2, .2f}}, 0); CHECK_NEAR(ctlCurveAt(q, 1.5, 0), .55, 1e-6); CHECK(q.size() == 5 && ctlCurveAt(q, 4.5, 0) == 1);
}
TEST("midi: per-note expression gives overlapping notes channels of their own") {
  MidiData d; for (int k = 0; k < 60; ++k) d.notes.push_back({k * .25, 2, uint8_t(40 + k)}); d.ctl.push_back({1.1, 3, 44, 0, .7f}); spreadMpe(d); CHECK(isMpe(d)); for (size_t a = 0; a < 60; ++a) for (size_t b = a + 1; b < 60; ++b) if (d.notes[b].beat < d.notes[a].beat + d.notes[a].len && d.notes[a].ch == d.notes[b].ch) { CHECK(!"shared channel"); return; }
  CHECK(d.ctl.size() == 1 && d.ctl[0].kind == 2 && d.ctl[0].ch == d.notes[4].ch); CHECK(exprEnd(d, 0) == d.notes[15].beat); bendRange(d, 48); CHECK(d.ctl.size() == 1 + 15 * 4); gatherMpe(d); CHECK(!isMpe(d));
}
