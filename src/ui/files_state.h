#pragma once
// Shared by the files_*.cpp screens only.
#include "io/session_file.h"
#include "ui/files.h"
namespace daw {
struct Recent { std::string path, name; int64_t time = 0; double rate = 48000; };
struct Lost { std::string log, folder, name; int changes = 0; int64_t time = 0; }; // work left behind by a crash
struct FilesState {
  std::string scratch; std::map<Id, std::string> known; EditLog log; bool logging = false; SessionPtr logBase; uint64_t seen = 0; int number = 0; // number: goes up each time another session is opened
  double lastAuto = 0; std::jthread autoThread; bool saving = false; std::vector<std::string> sweep; double nextSweep = 0; // sweep: holding folders to delete once nothing uses them
  bool home = false, homeFocus = false; std::vector<Lost> lost;
  struct Safe { std::string doing; std::function<void()> then; }; std::vector<Safe> safe;
  struct Drop { std::string path; Id track; int64_t at; }; std::vector<Drop> drops;
  int saveMode = 0; std::string saveName, saveFolder; bool saveAudio = true; std::function<void()> saveThen; // 1 first save, 2 save as, 3 copy
};
FilesState& files();
std::vector<Recent> recentSessions(App& app); void addRecent(App& app, const std::string& path, const std::string& name, double rate); void dropRecent(App& app, const std::string& path);
std::string sessionsFolder(App& app); std::string templatesFolder(App& app);
void recoverLost(App& app, const Lost& l); void forgetLost(const Lost& l);
void drawHome(App& app); void drawSaveDialog(App& app); void drawSafeDialog(App& app); void confirmSave(App& app); // confirmSave: what the Save button in the dialog does
bool centredModal(const char* title, bool* open, float width, float height = 0); // begins a modal in the middle of the window; end with ImGui::EndPopup()
extern const FileFilter kAudioFilter;
} // namespace daw
