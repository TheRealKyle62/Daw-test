#pragma once
// Opening, saving and importing, for the rest of the program. Main thread only.
#include "app/app.h"
#include "io/import.h"
#include <map>
namespace daw {
// Where new audio goes: the session's Audio folder, or a holding folder until the session is first saved. Made when missing.
// Write recordings, consolidated clips and freezes here with storeAudio() or importAudio() from io/import.h, then addMedia().
std::string audioFolder(App& app);
std::string workFolder(App& app);                                   // the same, one level up
std::string mediaFile(App& app, const Media& m);                    // full path of a media file, empty when it only lives in memory
void openSessionFile(App& app, const std::string& path);            // folder or session.json. Asks about unsaved changes first
void startSession(App& app, SessionPtr s, const std::string& folder = {}, std::map<Id, PcmPtr> audio = {}); // replaces what is open
void whenSafe(App& app, const std::string& doing, std::function<void()> then); // runs `then` once unsaved changes are saved or given up
void saveSessionNow(App& app, std::function<void()> then = {});     // asks for a name and place the first time
void importFiles(App& app, const std::vector<std::string>& paths, const PlaceOptions& o); // converts in the background, then one undo step
void showHome(App& app, bool on);
// Windows' own file windows. filter: {"Audio files", "*.wav;*.aif"}. Empty when cancelled.
using FileFilter = std::vector<std::pair<std::string, std::string>>;
std::vector<std::string> pickFiles(App& app, const std::string& title, const FileFilter& f, bool several = true, const std::string& folder = {});
std::string pickFolder(App& app, const std::string& title, const std::string& folder = {});
std::string pickSave(App& app, const std::string& title, const FileFilter& f, const std::string& name, const std::string& folder = {});
void revealFile(const std::string& path);                           // shows it in Explorer
std::string documentsFolder();
// Small shared controls
bool textInput(const char* id, std::string& text, const char* hint = nullptr, bool multiline = false, float height = 0);
void quietText(const std::string& t); void headingText(const std::string& t, float scale = 1.25f);
bool primaryButton(const char* label, bool enabled = true, float width = 0);
} // namespace daw
