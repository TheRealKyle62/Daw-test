#pragma once
// The musical grid, swing, grooves and quantising. All positions here are timeline beats. Grid lines start again at every
// bar, so odd metres and metre changes work. The recorder calls quantiseNotes() on what it has just taken in.
#include "core/midi.h"
namespace daw {
double gridStep(double noteBeats, int num, int den);                            // tuplets: num notes in the time of den
double gridFloor(const TempoMap& t, double beat, double step);                  // the line at or before
double gridNext(const TempoMap& t, double beat, double step);                   // the line after
double gridNear(const TempoMap& t, double beat, double step);
struct GridLine { double beat = 0; int level = 0, bar = 0; };                   // level 0: bar, 1: beat of the metre, 2: in between
void gridLines(const TempoMap& t, double from, double to, double step, std::vector<GridLine>& out, size_t most = 4000);

struct GrooveStep { double shift = 0; float vel = 1, len = 1; bool operator==(const GrooveStep&) const = default; }; // beats late (minus: early); velocity and length as a multiple
struct Groove { std::string name; double step = 0.25; std::vector<GrooveStep> steps; double length() const { return step * double(steps.size()); } };
Json grooveToJson(const Groove& g); bool grooveFromJson(const Json& j, Groove& g);
const std::vector<Groove>& factoryGrooves();
Groove swingGroove(const std::string& name, double step, double percent);
// Learns a feel from played notes: how late, how loud and how long each step of the pattern is on average.
Groove grooveFromNotes(const MidiData& d, const Picks& p, const TempoMap& t, double beat0, double step, double patternBeats, const std::string& name);
std::vector<Groove> sessionGrooves(const Session& s);                           // kept in Session::extra["grooves"]; add your own with addGroove
void addGroove(Session& s, const Groove& g);                                    // replaces one with the same name

struct Quantise {
  double grid = 0.25; int num = 1, den = 1;                                     // in quarter notes: 0.25 is a sixteenth. {3, 2} makes triplets
  double swing = 50;                                                            // percent of a pair of steps where the second one falls: 50 straight, 66.7 triplet feel
  double strength = 100;                                                        // percent of the way to the grid
  double offset = 0;                                                            // beats added to every line
  double reach = 100, leave = 0;                                                // percent of half a step: only notes this close move, and notes closer than `leave` stay
  double random = 0;                                                            // up to this many beats either way, afterwards
  bool starts = true, ends = false, keepLength = true;
  std::shared_ptr<const Groove> groove; double grooveTiming = 100, grooveVelocity = 0, grooveLength = 0; // percent; a groove brings its own grid
  uint32_t seed = 1;
};
double quantiseBeat(double beat, const Quantise& q, const TempoMap& t, const GrooveStep** step = nullptr); // before strength
void quantiseNotes(MidiData& d, Picks& p, const Quantise& q, const TempoMap& t, double beat0);
Json quantiseToJson(const Quantise& q); Quantise quantiseFromJson(const Json& j, const std::vector<Groove>& grooves);
} // namespace daw
