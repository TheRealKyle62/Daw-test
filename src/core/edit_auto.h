#pragma once
// Automation curves: what can be automated, how it is shown, and the maths of drawing, cutting, moving and thinning.
// The same functions work on clip gain lines, which are curves in dB as well.
#include "core/model.h"
#include "dsp/processor.h"
#include <functional>
namespace daw {
struct LaneInfo {
  std::string target, name, unit; float min = 0, max = 1, def = 0; Scale scale = Scale::Linear; std::vector<std::string> choices;
  float now = 0; // the value the control has without automation
  bool stepped() const { return scale == Scale::Toggle || scale == Scale::Choice || scale == Scale::Int; }
};
LaneInfo laneInfo(const Session& s, const Track& t, const std::string& target);
std::vector<LaneInfo> lanesFor(const Session& s, const Track& t); // volume, pan, mute, sends, then every parameter of every insert
LaneInfo gainInfo();                                              // the scale used for clip gain, -inf to +36 dB
float laneToY(const LaneInfo& l, float v);                        // 0 at the bottom, 1 at the top; levels use a fader scale with 0 dB at three quarters
float laneFromY(const LaneInfo& l, float y);
std::string laneText(const LaneInfo& l, float v);                 // "-3.2 dB", "25 left", "Muted"
bool laneParse(const LaneInfo& l, const std::string& text, float& v);

// Two points at the same time make a step: the first ends what comes before, the second starts what comes after.
void anchorCurve(Curve& c, int64_t t);                            // puts a point at t without changing the curve
Curve copyCurve(const Curve& c, int64_t a, int64_t b);            // the stretch from a to b with a point on both edges
void clearCurve(Curve& c, int64_t a, int64_t b);                  // removes the points inside; everything outside stays exactly as it was
void pasteCurve(Curve& c, const Curve& piece, int64_t a, int64_t b, float def); // puts piece (already on this timeline) into a..b
void shiftCurve(Curve& c, int64_t from, int64_t delta);           // opens time at from (delta over 0) or closes the stretch from+delta..from
void offsetCurve(Curve& c, int64_t a, int64_t b, const std::function<float(float)>& f, float def); // changes values inside a..b only, with clean steps at the edges
int thinCurve(Curve& c, int64_t a, int64_t b, const LaneInfo& l, float amount); // amount: largest error allowed as a part of the lane's height, for example 0.01. Returns how many points went
void tidyCurve(Curve& c);                                         // drops points that change nothing
void straightenCurve(Curve& c, int64_t a, int64_t b);             // turns bent segments into short straight ones, within 0.02 of a unit
enum class DrawShape : uint8_t { Free, Line, Triangle, Square, Random };
// The curve a pencil stroke makes between a and b. v0: where the stroke began, v1: where it is now. edges: the times where triangle, square and random change direction (grid lines).
Curve drawCurve(DrawShape k, int64_t a, int64_t b, float v0, float v1, const std::vector<int64_t>& edges, unsigned seed, bool stepped);
} // namespace daw
