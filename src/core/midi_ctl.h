#pragma once
// Controller lanes as curves, and per-note expression (MPE). The events in the clip are what plays; the points of the curve that
// made them are kept beside them in Clip::extra["lanes"] and are used again only while they still produce those same events.
#include "core/midi.h"
namespace daw {
struct CtlId { uint8_t kind = 0, num = 1, ch = 0; bool operator==(const CtlId&) const = default; }; // as in MidiCtl
struct CtlPoint { double beat = 0; float v = 0; Shape shape = Shape::Linear; bool operator==(const CtlPoint&) const = default; };
using CtlCurve = std::vector<CtlPoint>;
bool inLane(const MidiCtl& c, const CtlId& id);
std::string ctlName(int kind, int num);                                         // "Sustain pedal", "Pitch bend", "CC 21"
float ctlLow(const CtlId& id);                                                  // -1 for bend, otherwise 0
float ctlRest(const CtlId& id);                                                 // the value before the first event
float ctlRound(const CtlId& id, float v);                                       // to what a MIDI message can carry
float ctlCurveAt(const CtlCurve& c, double beat, float before);
void renderCurve(const CtlCurve& c, const CtlId& id, std::vector<MidiCtl>& out); // events that follow the curve to the nearest step a device can take, at most 96 a beat
CtlCurve laneCurve(const Clip& c, const CtlId& id);                             // the saved points, or points worked out from recorded events
void setLaneCurve(Clip& c, const CtlId& id, CtlCurve pts);                      // replaces the whole lane
CtlCurve replaceSpan(const CtlCurve& c, double from, double to, const CtlCurve& with, float before); // what lies outside keeps its shape
CtlCurve thinCurve(const CtlCurve& c, float tolerance);
std::vector<CtlId> lanesIn(const MidiData& d);                                  // what the clip has events for
// ---- Per-note expression: every sounding note has a channel of its own, 2 to 16, and bend, pressure and CC 74 on it are the note's.
bool isMpe(const MidiData& d);
void spreadMpe(MidiData& d);                                                    // gives notes that overlap different channels; controllers on channel 1 stay for all
void gatherMpe(MidiData& d);                                                    // back to one channel; per-note events go
double exprEnd(const MidiData& d, size_t note);                                 // where a note's expression stops: the next note on its channel
void bendRange(MidiData& d, int semitones);                                     // tells instruments how far a full bend goes (registered parameter 0)
} // namespace daw
