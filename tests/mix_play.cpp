#include "core/markers_play.h"
#include "test.h"
using namespace daw;
TEST("transport: where playback starts, stops and goes round") {
  Session s; s.tempo = std::make_shared<TempoMap>(std::vector<TempoPoint>{{0, 120, false}}, std::vector<MeterPoint>{{0, 4, 4}, {2, 3, 4}}, 48000); // a bar of four lasts 96000 samples, a bar of three 72000
  PlayOptions o; auto p = planPlay(s, o, 5000, 0, 0); CHECK(p.from == 5000 && p.stop == -1 && !p.loop); p = planPlay(s, o, 5000, 96000, 192000); CHECK(p.from == 96000 && p.stop == 192000);
  o.pre = o.post = true; p = planPlay(s, o, 0, 96000, 192000); CHECK(p.from == 0 && p.stop == 192000 + 72000); o.bars = false; o.preLen = .5; p = planPlay(s, o, 0, 96000, 192000); CHECK(p.from == 72000 && p.stop == 240000); p = planPlay(s, o, 100, 0, 0); CHECK(p.from == 0);
  o.loop = true; p = planPlay(s, o, 0, 96000, 192000); CHECK(p.loop && p.a == 96000 && p.b == 192000 && p.stop == -1); o.own = true; o.a = 10; o.b = 5000; p = planPlay(s, o, 0, 96000, 192000); CHECK(p.a == 10 && p.b == 5000);
  setPlayOptions(s, o); CHECK(playOptions(s) == o); CHECK(barStep(s, 100, 1) == 96000 && barStep(s, 100, -1) == 0 && barStep(s, 96000, -1) == 0 && barStep(s, 192000, 1) == 264000); o.countBars = 2; CHECK(countBeats(s, o, 0) == 8 && countBeats(s, o, 200000) == 6);
}
