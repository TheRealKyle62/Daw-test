#pragma once
// From played notes to clips: rounds of a loop, merge, replace and takes, and capturing what was played before recording.
#include "core/midi_quantise.h"
#include "dsp/processor.h"
namespace daw {
struct RawMidi { int64_t pos = 0; int round = 0, run = 0; bool playing = false; double host = 0; Event e; int port = 0; }; // as heard: where the listener was when the key went down
struct RecordSpan { int64_t from = 0, end = 0, loopA = 0, loopB = 0; int rounds = 0; double early = 0.125; }; // rounds: how often playback went round. early: beats; notes this much ahead of the start or the loop point count as on it
struct RecordedRound { int round = 0; int64_t a = 0, z = 0; std::shared_ptr<MidiData> d; bool full = false; }; // beats count from a; full: reached its end
std::vector<RecordedRound> roundsFrom(const std::vector<RawMidi>& raw, const RecordSpan& s, const TempoMap& t); // one per round, empty ones too. Notes still held end where recording did
void quantiseRounds(std::vector<RecordedRound>& r, const Quantise& q, const TempoMap& t);
enum class RecordInto { Replace, Merge, Takes };
// Puts recorded rounds on a track. Replace: the new clip takes the place of what was there. Merge: notes join the clips under
// them. Takes: each round gets a playlist of its own and the last full one is put in the playlist that is showing.
std::vector<Id> placeRounds(Session& s, Id track, const std::vector<RecordedRound>& r, RecordInto into, const std::string& name); // ids of clips made or changed
// For any kind of clip: gives every take a playlist "Take n" of its own and puts a copy of takes[show] in the showing playlist, in place of what was there.
void addTakes(Session& s, Id track, std::vector<Clip> takes, int show = -1);    // -1: the last one
// The phrase played most recently, cut at a pause. Played along with playback it keeps its place; played while stopped, the first note goes to `cursor`.
bool capturePhrase(const std::vector<RawMidi>& log, int64_t cursor, const TempoMap& t, double pauseSec, std::vector<RawMidi>& raw, RecordSpan& span);
} // namespace daw
