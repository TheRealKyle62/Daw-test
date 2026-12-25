#pragma once
// Keys, scales and chords, and the session's key and chord tracks. Both tracks live in Session::extra as readable lists:
// "keyTrack": [[beat, root 0-11, "Major"], ...] and "chordTrack": [[beat, "F#m7/C#"], ...], beats on the timeline.
#include "core/midi.h"
#include <functional>
namespace daw {
struct ScaleDef { const char* name; uint16_t mask; int majorFrom; };            // majorFrom: semitones from the root up to the major scale with the same notes, for key signatures
const std::vector<ScaleDef>& scales();
int findScale(const std::string& name);                                         // -1 when unknown
struct Key { double beat = 0; int root = 0, scale = 0; ScaleRef ref() const { return {root, scales()[size_t(scale)].mask}; } bool operator==(const Key&) const = default; };
int keyFifths(const Key& k);                                                    // sharps, or minus flats, in the signature: -6..6
bool keyFlats(const Key& k);                                                    // write black keys as flats?
std::string keyName(const Key& k);                                              // "Eb Major"

int& middleC();                                                                 // the octave number shown for note 60. Pro Tools-style is 3
std::string pitchClassName(int pc, bool flats = false);
std::string pitchName(int pitch, bool flats = false);                           // "C#3"
bool parsePitch(const std::string& text, int& pitch);                           // "C#3", "eb2" or "61"

struct ChordDef { const char* suffix; uint16_t mask; const char* name; };       // bit n: n semitones above the root
const std::vector<ChordDef>& chordTypes();
struct Chord { double beat = 0; int root = 0, type = -1, bass = -1; bool none() const { return type < 0; } bool operator==(const Chord&) const = default; }; // type -1: no chord from here
std::string chordName(const Chord& c, bool flats = false);                      // "F#m7/C#", "N.C."
bool parseChord(const std::string& text, Chord& c);
uint16_t chordMask(const Chord& c);                                             // absolute pitch classes, bass included
std::vector<int> chordNotes(const Chord& c, int around = 60);                   // close voicing with the bass underneath
bool detectChord(const std::vector<int>& pitches, Chord& c);                    // false when the notes fit no known chord
Key guessKey(const std::vector<Note>& notes);                                   // major or minor, from how long each pitch class sounds
std::vector<Chord> chordsFromNotes(const std::vector<Note>& notes, const TempoMap& t, double step); // timeline beats in, one chord per step where it changes

std::vector<Key> keyTrack(const Session& s); void setKeyTrack(Session& s, std::vector<Key> k);
std::vector<Chord> chordTrack(const Session& s); void setChordTrack(Session& s, std::vector<Chord> c);
const Key* keyAt(const std::vector<Key>& v, double beat);                       // null before the first
const Chord* chordAt(const std::vector<Chord>& v, double beat);                 // null where there is none
// Runs an edit once for each key the picked notes pass through, with that key's scale.
void perKey(MidiData& d, Picks& p, const std::vector<Key>& keys, double beat0, const std::function<void(MidiData&, Picks&, const ScaleRef&)>& f);
void fitToChords(MidiData& d, Picks& p, const std::vector<Chord>& chords, double beat0); // moves notes to the nearest note of the chord at that moment
} // namespace daw
