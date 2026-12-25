#pragma once
// The MIDI side of the record button, and capturing what was played before anyone pressed it.
#include "app/midi_io.h"
namespace daw {
struct MidiRecordOptions { bool merge = false, quantise = false; Quantise q; };  // in the program's settings as "midiRecord"
MidiRecordOptions midiRecordOptions(); void setMidiRecordOptions(const MidiRecordOptions& o);
bool midiRecording(Id track);                                                    // being recorded right now
std::vector<RecordedRound> midiRecordingSoFar(Id track);                         // for drawing notes as they come in
bool midiCapture();                                                              // retrospective record; false when there was nothing
bool hears(const MidiInPort& p, const RawMidi& r);                               // does a track with this input take this message?
} // namespace daw
