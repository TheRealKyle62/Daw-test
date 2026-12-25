#pragma once
// Standard MIDI files, both ways, with tempo, metre, names and markers.
#include "core/model.h"
#include "engine/pcm.h"
namespace daw {
struct MidiFileTrack { std::string name, instrument; MidiData data; double length = 0; }; // beats
struct MidiFile { std::vector<TempoPoint> tempo; std::vector<MeterPoint> meter; std::vector<std::pair<double, std::string>> markers; std::vector<MidiFileTrack> tracks; std::vector<std::string> notes; bool hasTempo = false; int division = 480; }; // notes: things that could not be read
bool readMidi(const std::string& bytes, MidiFile& out, std::string* err = nullptr); // format 0 is split by channel
std::string writeMidi(const MidiFile& f);                                          // format 1, 960 ticks a beat

struct MidiPlace { int64_t at = 0; enum Mode : uint8_t { NewTracks, Merge, Replace } mode = NewTracks; Id track = 0; bool tempo = false, markers = false; }; // Merge and Replace: put everything into this track. tempo: take over the file's tempo and metre maps
std::vector<Id> placeMidi(Session& s, const MidiFile& f, const MidiPlace& p); // the clips made or changed
MidiFile midiFromSession(const Session& s, const std::vector<Id>& tracks = {}, int64_t from = 0, int64_t to = INT64_MAX); // empty tracks: all with notes. Loops are written out, ramps become small steps
} // namespace daw
