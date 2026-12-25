#pragma once
// MIDI clips: where their content falls on the timeline, and every edit on notes as a plain function.
// "Content beats" count from the start of a clip's content and are what notes store. "Timeline beats" count from the start
// of the session. Inside one pass of a clip the two differ by a constant, so screens and edits only ever add or take away
// MidiPass::beat0. The engine does the same sums, so what is drawn is what is played (tests/midi_map.cpp proves it).
#include "core/model.h"
namespace daw {
// ---- Where a clip's content plays
struct MidiPass { int index = 0; int64_t a = 0, z = 0; double beat0 = 0, from = 0, to = 0; }; // plays samples [a, z); from..to: the same in timeline beats
int midiPasses(const Clip& c);                                                  // 1 unless the clip loops
MidiPass midiPass(const Clip& c, const TempoMap& t, int k);
int midiPassAt(const Clip& c, int64_t sample);                                  // the pass playing at a sample, clamped to the clip
struct NoteSpan { int64_t on = 0, off = 0; bool plays = false; };               // timeline samples
NoteSpan noteSpan(const Note& n, const MidiPass& p, const TempoMap& t);         // cut off where the pass ends; plays: starts inside it

// ---- Notes with a selection. Picks has one flag per note, in the order of MidiData::notes; every edit keeps the two in step
// and leaves the notes sorted by beat. Edits change picked notes only.
using Picks = std::vector<uint8_t>;
int pickCount(const Picks& p);
void sortMidi(MidiData& d, Picks* p = nullptr);
void pickAll(const MidiData& d, Picks& p, bool on = true);
int addNote(MidiData& d, Picks& p, const Note& n);                              // returns where it went
void deleteNotes(MidiData& d, Picks& p);
// Moves as a block: nothing leaves the keyboard, and shapes stay as they are.
void moveNotes(MidiData& d, Picks& p, double beats, int semitones, double earliest = -1e18);
void resizeNotes(MidiData& d, Picks& p, double startBy, double endBy, double shortest = 1.0 / 960);
void copyNotes(const MidiData& d, const Picks& p, MidiData& clip, double from); // picked notes, with beats counted from `from`
void pasteNotes(MidiData& d, Picks& p, const MidiData& clip, double at);        // the pasted notes become the picked ones

// ---- Pitch
struct ScaleRef { int root = 0; uint16_t mask = 0xfff; bool has(int pitch) const { return mask >> ((pitch - root) % 12 + 12) % 12 & 1; } }; // bit n: n semitones above the root
int snapPitch(int pitch, const ScaleRef& s, int prefer = 0);                    // nearest note of the scale; ties go down, or the way prefer points
int stepPitch(int pitch, int steps, const ScaleRef& s);                         // that many scale notes up or down
void transposeNotes(MidiData& d, Picks& p, int semitones, const ScaleRef* lock = nullptr); // locked: result is pulled into the scale
void transposeSteps(MidiData& d, Picks& p, int steps, const ScaleRef& s);
void snapNotes(MidiData& d, Picks& p, const ScaleRef& s);
void invertNotes(MidiData& d, Picks& p, const ScaleRef* s = nullptr);           // upside down around the middle of the picked notes

// ---- Velocity
struct VelocityEdit { enum Mode { Set, Add, Scale, Even, Ramp, Random } mode = Add; double a = 0, b = 0; int lo = 1, hi = 127; uint32_t seed = 1; };
// Set a. Add a. Scale by a percent. Even: move a percent of the way to the average. Ramp from a to b over time. Random: up to a either way.
void editVelocity(MidiData& d, Picks& p, const VelocityEdit& v);

// ---- Length and time
struct LengthEdit { enum Mode { Set, Add, Scale } mode = Set; double a = 1; double lo = 1.0 / 960, hi = 1e9; };
void editLength(MidiData& d, Picks& p, const LengthEdit& e);                    // beats, or percent for Scale
void legatoNotes(MidiData& d, Picks& p, double gap = 0, double chordWindow = 1.0 / 32); // each note or chord reaches the next picked one, less the gap
struct Strum { double perNote = 1.0 / 48; enum Way { Up, Down, Alternate } way = Up; double velocityTilt = 0; double chordWindow = 1.0 / 32; bool keepEnds = true; };
void strumNotes(MidiData& d, Picks& p, const Strum& s);                         // spreads each chord; tilt: velocity change from first to last note
struct Humanise { double time = 0.01, velocity = 6, length = 0; uint32_t seed = 1; double earliest = -1e18; }; // typical size of the change: beats, velocity steps, percent
void humaniseNotes(MidiData& d, Picks& p, const Humanise& h);
void splitNotes(MidiData& d, Picks& p, double at);                              // cuts notes sounding at a content beat
void chopNotes(MidiData& d, Picks& p, int pieces);                              // equal repeats in place (ratchet)
void joinNotes(MidiData& d, Picks& p);                                          // picked notes on one key become one long note
void removeOverlaps(MidiData& d, Picks& p);                                     // a note stops when its key plays again
int removeDuplicates(MidiData& d, Picks& p, double window = 1.0 / 128);         // same key at the same moment; returns how many went
void reverseNotes(MidiData& d, Picks& p);
void stretchNotes(MidiData& d, Picks& p, double factor, double about);          // 0.5 plays twice as fast; controllers between move too when all notes are picked
void repeatNotes(MidiData& d, Picks& p, double length, int times);

// ---- Picking by rule ("Select or split notes")
struct NoteRule { int loPitch = 0, hiPitch = 127, loVel = 1, hiVel = 127; double loLen = 0, hiLen = 1e9; int ch = -1; double from = -1e18, to = 1e18; enum Which { Any, Highest, Lowest } which = Any; const ScaleRef* outside = nullptr; };
void pickNotes(const MidiData& d, Picks& p, const NoteRule& r, bool addTo = false);
std::vector<std::vector<int>> chordsOf(const MidiData& d, const Picks& p, double window); // indices of notes that start together, low to high
// Notes that may sound in [from, to) are at or after this index; needs the longest note, which callers keep.
size_t firstNote(const MidiData& d, double from, double longest);
double longestNote(const MidiData& d);
int notesAt(const MidiData& d, double beat, std::vector<int>& out);             // indices sounding at a content beat

// ---- Clips
Clip* findClip(Session& s, Id clip, Track** owner = nullptr);                   // private copy of the owning track
const Clip* findClip(const Session& s, Id clip, const Track** owner = nullptr); // in the playlist that is showing
std::shared_ptr<MidiData> copyMidi(const Clip& c);
Clip makeMidiClip(Session& s, int64_t start, int64_t len, const std::string& name);
// Removes [a, b) from a list of clips, trimming and splitting what crosses the edges. Loops keep their place in the repeat.
void carveClips(Session& s, std::vector<Clip>& clips, int64_t a, int64_t b);
// The same notes with the loop written out once per repeat, so each repeat can be changed on its own.
bool unrollLoop(Clip& c, const TempoMap& t);
bool playsMidi(const Track& t);                                                 // MIDI and instrument tracks
uint32_t midiRandom(uint32_t& state);                                           // same numbers on every machine
double midiUniform(uint32_t& state);                                            // -1..1
} // namespace daw
