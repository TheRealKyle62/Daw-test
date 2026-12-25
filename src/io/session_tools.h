#pragma once
// Work on whole sessions: compare versions, find missing files, clear out unused ones, rename in bulk, borrow tracks from another session.
#include "core/model.h"
#include "engine/pcm.h"
#include "io/session_file.h"
namespace daw {
// ---- Compare. Plain sentences saying how b differs from a, grouped by what they are about.
struct Difference { std::string about, text; Id track = 0; };  // about: a track's name, "Session", "Markers", "Files"
std::vector<Difference> compareSessions(const Session& a, const Session& b);

// ---- Missing files
struct RelinkFind { Id media = 0; std::string path; int sure = 0; }; // sure: 3 same sound for certain, 2 same name and length, 1 same name only
std::vector<RelinkFind> findMissing(const Session& s, const std::vector<Id>& missing, const std::vector<std::string>& folders, const Progress& p = {}); // best match for each, looking in folders and everything inside them

// ---- Unused
struct UnusedFile { Id media = 0; std::string name, path; int64_t bytes = 0; }; // media 0: a file in the Audio folder the session does not know
std::vector<UnusedFile> findUnused(const Session& s, const std::string& folder, const std::vector<SessionPtr>& alsoKeep = {}); // alsoKeep: undo history and other versions that must keep working
struct Storage { int64_t audio = 0, backups = 0, rendered = 0, other = 0, unused = 0, free = -1; int64_t total() const { return audio + backups + rendered + other; } };
Storage measureStorage(const Session& s, const std::string& folder);

// ---- Rename. Every field is optional; they run in the order they are listed.
struct RenameRule { std::string find, replace, prefix, suffix; bool matchCase = false, whole = false; int from = 1, step = 1, digits = 0; enum Case : uint8_t { Keep, Lower, Upper, Title } letters = Keep; }; // digits over 0 adds a number. whole: throw the old name away and use prefix, number and suffix. {track} and {n} work in prefix, suffix and replace
std::vector<std::string> renameAll(const std::vector<std::string>& names, const RenameRule& r, const std::vector<std::string>& tracks = {});

// ---- Import session data
struct BorrowSpec { std::vector<Id> tracks; bool clips = true, effects = true, sends = true, automation = true, mix = true, tempo = false, markers = false, allPlaylists = false; int64_t shift = 0; };
struct BorrowResult { std::vector<Id> tracks; std::vector<std::pair<Id, std::string>> media; std::vector<std::string> notes; }; // media: new id in the session and the full path of its file
// Copies tracks from another session. Positions follow the clock, so different sample rates line up; audio at another rate must be converted by the caller, who gets the list.
BorrowResult borrowTracks(Session& to, const Session& from, const std::string& fromFolder, const BorrowSpec& b);
} // namespace daw
