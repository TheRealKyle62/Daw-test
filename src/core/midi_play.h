#pragma once
// What a track's MIDI clips come to when played: one sorted list of events at exact samples. The engine, the outputs to
// external devices and the tests all use this one function. Safe to call from any thread but the audio thread.
#include "core/midi.h"
#include "dsp/processor.h"
namespace daw {
struct MidiEvent { int64_t t = 0; Event e; };
using MidiEvents = std::shared_ptr<const std::vector<MidiEvent>>;
// Events of a track's own clips and, for an instrument, of every MIDI track whose output it is. At one sample, note ends come
// first, then controllers, then note starts. Results are kept, so an edit that leaves the notes alone costs nothing.
MidiEvents trackMidi(const Session& s, const Track& t);
size_t eventsFrom(const std::vector<MidiEvent>& v, int64_t t);                  // index of the first event at or after t
// What the listener would have received before `t`: the last value of each controller, bend, pressure and program. Playback that
// starts in the middle sends these first. frame is 0 in all of them.
void chaseMidi(const std::vector<MidiEvent>& v, int64_t t, EventList& out);
struct MidiOutPort { std::string device; int ch = -1; };                        // Track::extra["midiOut"]: {"device", "ch"}. ch -1 keeps each note's own
MidiOutPort midiOut(const Track& t); void setMidiOut(Track& t, const MidiOutPort& p);
struct MidiInPort { std::string device; int ch = -1; };                         // Track::extra["midiIn"]. No device name: every device
MidiInPort midiIn(const Track& t); void setMidiIn(Track& t, const MidiInPort& p);
Id liveTarget(const Session& s, const Track& t);                                // the instrument track that live notes on this track reach, 0 when none
bool midiSilent(const Session& s, const Track& t);                              // muted, or another track is soloed
int midiBytes(const Event& e, uint8_t out[3]);                                  // as a MIDI message; how many bytes, 0 when there is none
bool midiParse(const uint8_t* b, int n, Event& e);                              // the other way. Note on with velocity 0 is a note off
} // namespace daw
