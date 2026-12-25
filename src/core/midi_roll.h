#pragma once
// The arithmetic of a note editor: from pixels to notes and back, what is under the pointer, and what a drag does. Used by the
// piano roll and the drum editor; the screen only draws and passes the pointer on.
#include "core/midi_quantise.h"
#include <algorithm>
namespace daw {
struct RollView { double left = 0, ppb = 60, top = 84, row = 12; };             // timeline beat at the left edge, pixels a beat, highest pitch + 1 at the top edge, pixels a key
inline double rollX(const RollView& v, double beat) { return (beat - v.left) * v.ppb; }
inline double rollBeat(const RollView& v, double x) { return v.left + x / v.ppb; }
inline double rollY(const RollView& v, int pitch) { return (v.top - 1 - pitch) * v.row; }
inline int rollPitch(const RollView& v, double y) { return int(std::max(0.0, std::min(127.0, v.top - y / v.row))); }
void zoomRoll(RollView& v, double factor, double atX);                          // the beat under the pointer stays put
void zoomRows(RollView& v, double factor, double atY);
void fitRoll(RollView& v, double from, double to, int lo, int hi, double w, double h);
void limitRoll(RollView& v, double h);
struct RollHit { Id clip = 0; int pass = -1, note = -1; enum Zone { None, Start, Body, End } zone = None; double beat = 0; int pitch = 0; }; // clip and pass are set over a clip even when no note is hit; beat is on the timeline
RollHit hitRoll(const Session& s, const std::vector<Id>& clips, const RollView& v, double x, double y, double edge = 5); // first clip in the list wins
struct GridSet { double note = .25; int num = 1, den = 1; bool on = true; double step() const { return gridStep(note, num, den); } };
double snapBeat(const TempoMap& t, double beat, const GridSet& g);
double snapMove(const TempoMap& t, double noteBeat, double by, const GridSet& g); // how far to move so that the grabbed edge lands on the grid. No movement stays none
struct NoteDrag { enum Kind { Move, Start, End, Velocity } kind = Move; double beats = 0; int semis = 0, vel = 0; bool copy = false; };
void applyDrag(MidiData& d, Picks& p, const NoteDrag& g, const ScaleRef* lock); // copy leaves the originals and moves twins
void pickBox(const Clip& c, const TempoMap& t, double b0, double b1, int lo, int hi, Picks& p); // every note a box touches, in any repeat; adds to p
Picks matchPicks(const MidiData& before, const Picks& p, const MidiData& now);  // the same notes picked after someone else changed the clip
} // namespace daw
