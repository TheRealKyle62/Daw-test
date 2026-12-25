#pragma once
// What the MIDI editors share: which clips are open, which notes are picked, the grid, and one way to change notes.
#include "app/app.h"
#include "core/midi_ctl.h"
#include "core/midi_roll.h"
#include "core/midi_theory.h"
#include "ui/settings_theme.h"
#include <map>
namespace daw::midi_ui {
struct Picked { std::shared_ptr<const MidiData> of; Picks p; };
struct Work { std::shared_ptr<MidiData> d; Picks p; };
struct Editor {
  std::vector<Id> clips; Id active = 0;            // open clips, the active one first. New notes go to it
  std::map<Id, Picked> sel;
  GridSet grid; bool lock = false, ghosts = true, audition = true, follow = true; int vel = 100; double len = 0; // len 0: one grid step
  bool focused = false; bool fit = true;           // focused: keys go to notes. fit: show the whole clip next frame
  std::string scope;                               // the panel that has the keys: "roll", "drums", "list", "score"
};
Editor& ed();
const Clip* activeClip(App& app, const Track** track = nullptr);
const Clip* clipOf(App& app, Id id, const Track** track = nullptr);
Picks& picksOf(App& app, Id clip);                 // always as long as the clip's notes
int pickedCount(App& app); void clearPicks();
ScaleRef scaleAt(App& app, double beat); const Key* keyHere(App& app, double beat); // the key track, or every note when there is none
void openClip(App& app, Id clip);
// Changes the picked notes of every open clip as one undo step. With nothing picked: all notes of the active clip.
bool editNotes(App& app, const std::string& name, const std::function<void(MidiData&, Picks&, const MidiPass&)>& f, const std::string& mergeKey = {});
bool commit(App& app, const std::string& name, std::map<Id, Work>& w, const std::string& mergeKey = {}); // clips grow when notes pass their end
void play(App& app, Id track, int pitch, int vel, float seconds = .3f, int ch = 0); void stopPlaying(App& app); // audition, through the track's instrument or device
ImU32 noteColour(const Track& t, int vel, bool picked);
bool gridPicker(App& app, const char* id, GridSet& g, float width);  // a drop-down: note value, triplets, dotted
bool combo(const char* id, const std::string& shown, float width);   // starts a drop-down in the look of the rest; end with ImGui::EndCombo()
bool chip(const char* id, const char* label, bool lit = false);       // a toolbar button as wide as its words
void newClip(App& app);                                              // on the focused track, or on a new instrument track
bool emptyNote(App& app, const char* what);                          // draws "no clip open" with a way on; true when there is nothing to edit
void operationsButton(App& app);
} // namespace daw::midi_ui
