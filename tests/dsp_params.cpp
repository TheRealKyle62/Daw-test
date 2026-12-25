#include "dsp/common/params.h"
#include "test.h"
using namespace daw;
TEST("dsp params: knob travel, text and typing") {
  ParamInfo hz{"f", "F", "Hz", 20, 20000, 1000, Scale::Log, {}, ""}, db{"g", "G", "dB", -60, 12, 0, Scale::Db, {}, ""}, ms{"a", "A", "ms", .1f, 2000, 10, Scale::Log, {}, ""}, ch{"c", "C", "", 0, 2, 0, Scale::Choice, {"Peak", "RMS", "Both ways"}, ""}, fade{"v", "V", "dB", -96, 12, 0, Scale::Db, {}, ""}, r{"r", "R", ":1", 1, 20, 4, Scale::Log, {}, ""}, z{"t", "T", "ms", 0, 500, 0, Scale::Log, {}, ""};
  for (auto* p : {&hz, &db, &ms, &fade, &r, &z}) for (float k = 0; k <= 1; k += .05f) CHECK_NEAR(paramToKnob(*p, knobToParam(*p, k)), k, 2e-3);
  CHECK(knobToParam(hz, 0) == 20 && knobToParam(hz, 1) == 20000 && knobToParam(z, 0) == 0); CHECK_NEAR(paramToKnob(hz, 632.4555f), .5, 1e-4);
  CHECK(paramText(hz, 1250) == "1.25 kHz"); CHECK(paramText(hz, 80) == "80.0 Hz"); CHECK(paramText(db, -12) == "-12.0 dB"); CHECK(paramText(db, -.01f) == "0.0 dB"); CHECK(paramText(fade, -96) == "-inf dB"); CHECK(paramText(r, 4) == "4.00:1"); CHECK(paramText(ms, 1500) == "1.50 s"); CHECK(paramText(ch, 1) == "RMS");
  float v = 0; CHECK(parseParam(hz, "1.2k", v) && v == 1200); CHECK(parseParam(hz, "A4", v)); CHECK_NEAR(v, 440, .01); CHECK(parseParam(hz, "c#3", v)); CHECK_NEAR(v, 138.59, .01); CHECK(parseParam(hz, "99999", v) && v == 20000); CHECK(parseParam(ms, "0.5 s", v) && v == 500); CHECK(parseParam(db, "-6,5 dB", v) && v == -6.5f); CHECK(parseParam(ch, "both", v) && v == 2); CHECK(parseParam(fade, "-inf", v) && v == -96); CHECK(parseParam(r, "3:1", v) && v == 3);
  for (const char* bad : {"", "x", "12 apples", "nan", "--3"}) CHECK(!parseParam(hz, bad, v));
  CHECK_NEAR(dragParam(db, -20, 50, false), -2, 1e-3); CHECK_NEAR(dragParam(db, -20, 50, true), -18.2, 1e-3); CHECK(dragParam(db, 0, 9999, false) == 12); CHECK(stepParam(ch, 0, 1, false) == 1); CHECK(stepParam(ch, 2, 5, false) == 2);
}
