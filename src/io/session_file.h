#pragma once
// A session on disk is a folder: session.json, Audio, Backups and Rendered. Everything here works without a window and
// from any thread, as long as only one thread works on a folder at a time.
#include "core/model.h"
#include "engine/pcm.h"
#include "io/file.h"
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
namespace daw {
using Progress = std::function<bool(double)>; // 0..1; return false to stop
std::string sessionText(const Session& s);     // what goes in session.json, with a fingerprint at the end
bool sessionFromText(const std::string& text, Session& out, std::string* err = nullptr, bool* edited = nullptr); // edited: readable, but changed by something other than this program
void tidySession(Session& s);                  // makes any session safe to use: no wild positions, duplicate ids or links to nowhere
bool isSessionFolder(const std::string& path);

struct SaveOptions {
  std::map<Id, std::string> known;             // media already in place from earlier saves, so undoing never copies twice
  bool audio = true;                           // false: leave the audio where it is (Save Copy In without audio)
  bool backup = true;                          // keep the version being replaced
  Progress progress;
};
struct SaveResult { std::map<Id, std::string> paths; std::map<Id, PcmPtr> audio; std::vector<std::string> notes; }; // paths and audio: media that were brought into the folder
bool saveSession(const Session& s, const MediaPool& pool, const std::string& folder, const SaveOptions& o, SaveResult& r, std::string* err = nullptr);
void applySaved(Session& s, const SaveResult& r); // points a session at the files that were brought in

struct OpenResult { SessionPtr session; std::string folder, notice; std::vector<Id> missing; std::map<Id, PcmPtr> audio; }; // notice: something the user should know, such as a damaged file being replaced by a backup
bool openSession(const std::string& path, OpenResult& r, std::string* err = nullptr, const Progress& p = {}); // path: the folder or its session.json
bool loadAudio(const Session& s, const std::string& folder, OpenResult& r, const Progress& p = {});       // finds and maps the media of a session read some other way

struct Version { std::string path; int64_t time = 0; bool autosave = false, current = false; int64_t bytes = 0; };
std::vector<Version> listVersions(const std::string& folder); // newest first, starting with session.json itself
bool readVersion(const std::string& path, Session& out, std::string* err = nullptr);
bool autosave(const Session& s, const std::string& folder, std::string* err = nullptr); // into Backups
void thinBackups(const std::string& folder);                  // all of the newest 20, then one an hour for a day, then one a day for two months

// Writes every edit to disk within a second, so a crash loses next to nothing. Only what changed is written.
class EditLog {
public:
  ~EditLog() { stop(false); }
  bool start(const std::string& path, SessionPtr base, std::string* err = nullptr); // replaces an older log
  void note(SessionPtr s);                     // call on every change; returns at once
  void flush();                                // waits until the newest change is on the disk
  void stop(bool remove);
  static bool replay(const std::string& path, Session& out, int& changes, std::string* err = nullptr); // up to the last complete entry
  static bool inUse(const std::string& path);  // another copy of the program is writing it
private:
  void work(std::stop_token st); void put(const Json& j); void record(const Session& s);
  std::string path_; File f_; SessionPtr last_, next_; std::string head_; std::mutex m_; std::condition_variable_any cv_; bool busy_ = false; int64_t bytes_ = 0; std::jthread th_;
};
} // namespace daw
