#pragma once
// Making, copying, moving, colouring and hiding tracks. Plain functions on a Session.
//
// Keys this part keeps in Track::extra: "routing" (a folder that carries audio), "closed" (a folder whose tracks are tucked away),
// "freeze" {"media", "start", "len"}: the track plays this file instead of its clips and inserts.
#include "core/mix.h"
namespace daw {
const char* kindName(TrackKind k);                          // "Audio", "Aux", "Instrument"...
bool isRoutingFolder(const Track& t);
const std::vector<uint32_t>& trackPalette();                // 24 colours, 0xAARRGGBB
std::string freeName(const Session& s, const std::string& base); // "Audio 3", the first number not in use

struct NewTracks { TrackKind kind = TrackKind::Audio; int count = 1, channels = 2; std::string name; bool ticks = false, routing = false; Id folder = 0, out = 0; std::string instrument; };
std::vector<Id> newTracks(Session& s, const NewTracks& n, int at = -1); // at: index in the list, -1 for the end (always above the main master)
struct CopyTracks { int copies = 1; bool clips = true, automation = true, inserts = true, sends = true; };
std::vector<Id> duplicateTracks(Session& s, const std::vector<Id>& ids, const CopyTracks& o = {}); // each copy lands under its original
bool deleteTracks(Session& s, const std::set<Id>& ids, bool inside = false); // cleans up everything that pointed at them. inside: a folder takes its tracks with it, otherwise they move out
void renewIds(Session& s, Track& t);                        // fresh ids for clips, inserts, sends and playlists; automation follows

// Order and folders. A folder's tracks sit right below it.
std::vector<Id> tracksInside(const Session& s, Id folder);  // every level down, in list order
int folderDepth(const Session& s, const Track& t);
bool moveTracks(Session& s, const std::vector<Id>& ids, Id before, Id folder); // before: 0 for the end. Folders bring their tracks. False if a folder would end up inside itself
bool putInFolder(Session& s, const std::vector<Id>& ids, Id folder);           // at the end of the folder; 0 takes them out one level
Id folderAround(Session& s, const std::vector<Id>& ids, const std::string& name, bool routing); // new folder holding these tracks
bool isShown(const Session& s, const Track& t);             // not hidden and not inside a closed or hidden folder

// Solo and mute.
enum class SoloClick { Latch, Only };                       // Only: soloing one clears the others
void setSolo(Session& s, const std::set<Id>& ids, bool on, SoloClick how = SoloClick::Latch);
void clearSolos(Session& s); void clearMutes(Session& s); bool anySolo(const Session& s); bool anyMute(const Session& s);

// Heights shared with the Edit window.
struct HeightStep { const char* name; int px; };
const std::vector<HeightStep>& trackHeights();              // Micro to Extreme
void setHeights(Session& s, const std::set<Id>& ids, int px);
int fitHeight(const Session& s, int windowPx);              // the height that makes every shown track fit

// The track list's search. Words match name, kind or comment; "muted", "soloed", "armed", "hidden", "inactive", "empty", "frozen" match state.
bool trackMatches(const Session& s, const Track& t, const std::string& query);

// Presets: the whole channel without its clips.
Json trackPreset(const Session& s, const Track& t);
bool applyTrackPreset(Session& s, Id track, const Json& preset, std::vector<std::string>* missing = nullptr); // missing: destinations this session does not have
Id trackFromPreset(Session& s, const Json& preset, int at = -1, std::vector<std::string>* missing = nullptr);

bool isFrozen(const Track& t);
} // namespace daw
