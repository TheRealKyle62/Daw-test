#pragma once
// Clip editing: plain functions on a session and a selection, used by the Edit window, other screens, scripts and tests.
//   app.doc.edit("Cut", [&](Session& s) { Edit e{s, sel}; bool ok = cutClips(e, clipboard); message = e.msg; return ok; });
// Each function returns false when it changed nothing and then says why in e.msg, in words for the user. Afterwards the selection is on what was edited.
//
// What always holds
// - Clips in a playlist overlap only in a crossfade: the earlier clip fades out over the stretch where the later one fades in. Whatever is placed on top cuts away what was under it.
// - Separating, healing, grouping and locking never change the sound. Tests null them through renderSession.
// - Edit-locked clips are never changed. Time-locked clips may be trimmed but keep their place, and shuffle stops at them.
//
// Hooks for later people
// - Time-stretch trim: set editHooks().stretch. The Trim tool then offers a stretch mode; the hook gets the clip and its new edges and returns true once it has changed the session.
// - Scrub: set editHooks().scrub to replace the built-in scrub (short pieces played as the mouse moves). It gets the position, the speed in session seconds per second, and whether the button is still down.
// - Sound library spotting: call spotMedia() with a file already added to the session. It follows the edit mode, locks and crossfades like any other edit.
//
// Keys kept in extra
//   Clip:    "phase", "fadeIn", "fadeOut" (see model.h), "xfade" (where the cut under a crossfade was, in samples from the clip's start), "take" (id of the playlist a comp piece came from), "clipFx" (see edit_audio.h)
//   Track:   "comps" (ids of playlists made for comping), "target" (the comp that chosen parts go to), "view" ("clips", "takes" or an automation target), "closed" (a folder shown closed)
//   Session: "clipGroups" {id: parent}, "ungrouped" (for Regroup), "groups" (edit and mix groups), "edgeFade" (samples)
#include "core/edit_auto.h"
#include "core/edit_time.h"
#include <set>
namespace daw {
enum class EditMode : uint8_t { Shuffle, Slip, Spot, Grid };
struct LaneRef { Id track = 0; std::string target; auto operator<=>(const LaneRef&) const = default; };
struct EditSel { std::set<Id> tracks, clips; int64_t a = 0, b = 0; std::set<LaneRef> lanes; bool range() const { return b > a; } }; // clips set: exactly those clips. Otherwise a..b on tracks. lanes set: only those automation lanes
struct Edit {
  Session& s; EditSel& sel; EditMode mode = EditMode::Slip; bool autoFollows = true; std::string msg;
  Track* own(Id track); // the private copy to change, made once per edit
  std::map<Id, Track*> own_ = {};
};

// ---- One clip
Json withoutKey(const Json& j, std::string_view key);
Clip sliceClip(const Session& s, const Clip& c, int64_t a, int64_t b); // the part from a to b, sounding exactly as it did
void clipReach(const Session& s, const Clip& c, int64_t& lo, int64_t& hi); // the earliest start and latest end its audio allows
void trimClip(const Session& s, Clip& c, int64_t a, int64_t b);        // new edges, showing more or less of the audio as far as there is any. Fades stay on the edges
void moveClip(const Session& s, Clip& c, int64_t start);               // MIDI keeps its musical length
Clip unrollMidi(const Session& s, const Clip& c);                      // a looped MIDI clip written out
const Clip* findClip(const Session& s, Id clip, const Track** track = nullptr, int* list = nullptr);
bool canHold(const Track& t, const Clip& c);

// ---- A playlist
bool crossed(const Clip& a, const Clip& b);                            // do these neighbours crossfade?
void openCross(const Session& s, Clip& a, Clip& b, int64_t at);        // a crossfade back to a cut at `at`
int64_t crossCut(const Clip& a, const Clip& b);                        // where the cut under a crossfade was
void openCrossesAt(const Session& s, std::vector<Clip>& list, int64_t a, int64_t b); // crossfades that a..b would cut through become cuts at its edges
void clearRange(Session& s, std::vector<Clip>& list, int64_t a, int64_t b);
void placeClips(Session& s, std::vector<Clip>& list, std::vector<Clip> v); // cuts away what is underneath
bool healPair(Clip& a, const Clip& b);                                 // joins b onto a when nothing was changed since they were cut

// ---- What an edit reaches
std::set<Id> withGroups(const Session& s, const std::set<Id>& tracks); // adds edit-group members and the contents of folders
std::set<Id> withClipGroups(const Session& s, const std::set<Id>& clips);
std::vector<Id> clipsIn(const Session& s, const std::set<Id>& tracks, int64_t a, int64_t b); // touching the range; with an empty range, under the cursor
void selectClips(const Session& s, EditSel& sel, const std::set<Id>& clips); // and the time and tracks they cover

// ---- Cut, copy, paste
struct ClipRow { Id track = 0; bool midi = false, video = false; std::vector<Clip> clips; std::vector<AutoLane> autos; };
struct Clipboard { std::vector<ClipRow> rows; int64_t a = 0, len = 0; bool lanes = false; std::map<Id, std::string> media; bool empty() const { return rows.empty(); } };
struct PasteOpts { bool clips = true, automation = true, fill = false, merge = false; std::string lane; }; // fill: repeat to fill the selection. merge: only into empty space. lane: put copied automation on this lane instead
bool copyClips(Edit& e, Clipboard& c);
bool cutClips(Edit& e, Clipboard& c);
bool clearClips(Edit& e);
bool pasteClips(Edit& e, const Clipboard& c, PasteOpts o = {});
bool duplicateClips(Edit& e, int times = 1);
bool spotMedia(Edit& e, Id media, int64_t from, int64_t len, Id track, int64_t at, const std::string& name = {});

// ---- Cutting and joining
bool separateClips(Edit& e, std::vector<int64_t> at = {});             // at the given places, or at the selection edges
bool healClips(Edit& e);
bool trimToSelection(Edit& e);
bool trimToCursor(Edit& e, bool start);
bool trimEdge(Edit& e, Id clip, bool start, int64_t t, bool loop = false); // the Trim tool: follows shuffle, edit groups and crossfades. loop: repeats the content instead of showing more
bool slipContents(Edit& e, int64_t dt);                                // moves the audio inside clips that stay put

// ---- Moving
bool moveClips(Edit& e, const std::set<Id>& clips, int64_t dt, const std::map<Id, Id>& to = {}, bool copy = false); // to: source track to destination track
bool shuffleClips(Edit& e, const std::set<Id>& clips, int64_t dt, const std::map<Id, Id>& to = {}, bool copy = false); // takes them out, closes up, and slots them in at the nearest cut
enum class NudgeWhat : uint8_t { Clips, Start, End, Contents, Selection };
bool nudgeClips(Edit& e, Step step, double times, NudgeWhat what = NudgeWhat::Clips);
enum class ClipPoint : uint8_t { Start, Sync, End };
int64_t clipPoint(const Clip& c, ClipPoint p);
bool snapClips(Edit& e, ClipPoint p, int64_t to);                      // each selected clip's point to one place
bool quantiseClips(Edit& e, Step grid);                                // sync point, or start, of each clip to the nearest line
bool setSync(Edit& e, int64_t t, bool on);

// ---- Clip properties
bool muteClips(Edit& e); bool lockClips(Edit& e, bool timeOnly); bool colourClips(Edit& e, uint32_t colour); bool renameClips(Edit& e, const std::string& name); bool reverseClips(Edit& e); bool rateClips(Edit& e, int stars);
bool groupClips(Edit& e); bool ungroupClips(Edit& e, bool all = false); bool regroupClips(Edit& e);
struct LoopOpts { int count = 0; int64_t length = 0; bool toNext = false; }; // whichever is set
bool loopClips(Edit& e, LoopOpts o); bool unloopClips(Edit& e, bool flatten); // flatten: write the repeats out as separate clips
struct ReplaceOpts { enum Match { This, SameClip, SameFile } match = SameClip; bool selectedTracks = false, keepLength = true; };
int replaceClips(Edit& e, Id clip, const Clip& with, ReplaceOpts o);   // returns how many were swapped
bool gainClips(Edit& e, float db, bool relative);
bool clearGainLines(Edit& e);
bool gainToVolume(Edit& e); bool volumeToGain(Edit& e);                // clip gain into volume automation and back, sounding the same

// ---- Fades
struct FadeOpts { int64_t in = 480, out = 480, cross = 480; Shape inShape = Shape::EqualPower, outShape = Shape::EqualPower, crossIn = Shape::EqualPower, crossOut = Shape::EqualPower; std::vector<float> ownIn, ownOut; int place = 0; bool makeIn = true, makeOut = true, makeCross = true, onlyExisting = false; }; // place: crossfade -1 before the cut, 0 across it, 1 after it
bool setFade(Edit& e, Id clip, bool in, Fade f, const std::vector<float>& own = {}); // follows edit groups
bool makeCrossfade(Edit& e, Id left, Id right, int64_t from, int64_t to, Shape out, Shape in);
bool fadeSelection(Edit& e, const FadeOpts& o);                        // over a clip's start: fade in. Over its end: fade out. Across a cut: crossfade
bool batchFades(Edit& e, const FadeOpts& o);                           // every edge of every selected clip
bool fadeToCursor(Edit& e, bool in, Shape shape);
bool removeFades(Edit& e);

// ---- Time for the whole session: every track and playlist, automation, markers, tempo and metre
bool insertTime(Edit& e, int64_t at, int64_t len);
bool cutTime(Edit& e, int64_t a, int64_t b);

// ---- Playlists and comping
int newPlaylist(Edit& e, Id track, bool copy, const std::string& name = {}); // becomes the one that plays. Returns its place in the list
bool choosePlaylist(Edit& e, Id track, int list);
bool deletePlaylist(Edit& e, Id track, int list);
bool renamePlaylist(Edit& e, Id track, int list, const std::string& name);
bool ratePlaylist(Edit& e, Id track, int list, int stars);
bool isComp(const Track& t, int list);
int compTarget(const Track& t);                                        // the playlist that chosen parts go to
bool setCompTarget(Edit& e, Id track, Id playlist);                    // 0: the one that plays
bool promote(Edit& e, Id track, int fromList, int64_t a, int64_t b, int64_t cross); // copies a stretch of a take into the comp with crossfades. The first time, it makes a comp so that no take is ever overwritten
struct Span { int64_t a, b; };
std::vector<Span> usedSpans(const Track& t, int list);                 // the parts of a take that the comp uses

// ---- Edit and mix groups. A track can be in several.
struct TrackGroup { Id id = 0; std::string name; uint32_t color = 0; bool edit = true, mix = true, on = true; std::set<Id> tracks; };
std::vector<TrackGroup> trackGroups(const Session& s);
void setTrackGroups(Session& s, const std::vector<TrackGroup>& g);
bool groupsSuspended(const Session& s); void suspendGroups(Session& s, bool off);
std::set<Id> groupMates(const Session& s, Id track, bool mix);         // tracks linked to this one, itself included. Faders use mix = true

struct EditHooks {
  std::function<bool(Edit& e, Id clip, int64_t newStart, int64_t newEnd)> stretch;
  std::function<void(int64_t pos, double speed, bool down)> scrub;
};
EditHooks& editHooks();
} // namespace daw
