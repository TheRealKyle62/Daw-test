#include "app/app.h"
#include "imgui.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <filesystem>
#include <fstream>
#include <sstream>
namespace fs = std::filesystem;
namespace daw {
static App* g_app = nullptr;
App& App::get() { return *g_app; }
std::vector<Feature>& features() { static std::vector<Feature> v; return v; }
App::App() {
  g_app = this; const char* ad = getenv("APPDATA"); settingsDir = std::string(ad ? ad : ".") + "/DawNative"; std::error_code ec; fs::create_directories(fs::u8path(settingsDir), ec);
  std::ifstream f(fs::u8path(settingsDir + "/settings.json")); std::stringstream ss; ss << f.rdbuf(); if (!ss.str().empty()) Json::parse(ss.str(), settings);
  engine = std::make_unique<Engine>(pool); device = std::make_unique<AudioDevice>(); doc.onChange = [this](SessionPtr s) { engine->setSession(s); }; engine->setSession(doc.ptr());
  for (auto f : features()) f(*this);
}
App::~App() { for (auto& j : jobs) j->cancel = true; jobs.clear(); device->close(); saveSettings(); }
void App::saveSettings() { std::string p = settingsDir + "/settings.json"; { std::ofstream f(fs::u8path(p + ".new"), std::ios::binary); f << settings.dump(2); if (!f) return; } std::error_code ec; fs::rename(fs::u8path(p + ".new"), fs::u8path(p), ec); }
void App::add(Command c) { for (auto& x : commands) if (x.id == c.id) { x = std::move(c); return; } commands.push_back(std::move(c)); }
void App::add(Panel p) { panels.push_back(std::move(p)); }
Command* App::command(const std::string& id) { for (auto& c : commands) if (c.id == id) return &c; return nullptr; }
bool App::run(const std::string& id) { auto* c = command(id); if (!c || (c->enabled && !c->enabled())) return false; auto f = c->run; f(); return true; }
Panel* App::panel(const std::string& id) { for (auto& p : panels) if (p.id == id) return &p; return nullptr; }
void App::show(const std::string& id) { if (auto* p = panel(id)) { p->open = true; ImGui::SetWindowFocus(p->title.c_str()); } }
void App::toast(const std::string& t, bool bad) { toasts.push_back({t, bad, ImGui::GetTime() + (bad ? 8 : 4)}); if (toasts.size() > 5) toasts.erase(toasts.begin()); }
void App::ask(const std::string& a, const std::string& b, const std::string& y, std::function<void()> f) { asks.push_back({a, b, y, std::move(f)}); }
void App::togglePlay() { if (onTogglePlay) return onTogglePlay(); if (engine->playing()) engine->stop(); else { engine->locate(cursor); engine->play(); } }
void App::locate(int64_t s) { cursor = std::max<int64_t>(0, s); engine->locate(cursor); }
int64_t App::playhead() const { if (!engine->playing()) return cursor; return std::max<int64_t>(0, engine->position() - engine->stats.latency - device->latency()); }
void App::job(const std::string& n, std::function<void(std::atomic<float>&, std::atomic<bool>&)> w, std::function<void()> d) {
  auto j = std::make_shared<Job>(); j->name = n; j->done = std::move(d); Job* p = j.get();
  j->th = std::jthread([p, w = std::move(w)] { try { w(p->progress, p->cancel); } catch (const std::exception& e) { p->error = e.what(); } catch (...) { p->error = "Unknown problem"; } p->finished = true; }); jobs.push_back(std::move(j));
}
void App::tick() {
  static double next = 0; if (ImGui::GetTime() > next) { engine->collect(); next = ImGui::GetTime() + 0.2; }
  for (size_t k = 0; k < jobs.size();) if (jobs[k]->finished) { auto j = jobs[k]; jobs.erase(jobs.begin() + long(k)); if (!j->error.empty()) toast(j->name + " failed: " + j->error, true); else if (!j->cancel && j->done) j->done(); } else ++k;
  for (auto& f : perFrame) f();
}
static bool chord(const std::string& keys) { // "Ctrl+Shift+S"
  static std::unordered_map<std::string, ImGuiKeyChord> cache; auto it = cache.find(keys);
  if (it == cache.end()) {
    ImGuiKeyChord c = 0; std::stringstream ss(keys); std::string p;
    while (std::getline(ss, p, '+')) { if (p == "Ctrl") c |= ImGuiMod_Ctrl; else if (p == "Shift") c |= ImGuiMod_Shift; else if (p == "Alt") c |= ImGuiMod_Alt; else for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) if (p == ImGui::GetKeyName(ImGuiKey(k))) c |= k; }
    it = cache.emplace(keys, c).first;
  }
  return (it->second & ~ImGuiMod_Mask_) && ImGui::IsKeyChordPressed(it->second);
}
void App::frame() {
  auto& io = ImGui::GetIO();
  if (!io.WantTextInput && asks.empty()) for (size_t k = 0; k < commands.size(); ++k) if (!commands[k].keys.empty() && chord(commands[k].keys)) { run(commands[k].id); break; }
  if (ImGui::BeginMainMenuBar()) {
    static const char* tops[] = {"File", "Edit", "View", "Track", "Clip", "Event", "Audio", "Mix", "Video", "Post", "Game", "Options", "Window", "Help"};
    for (auto* top : tops) {
      bool any = !strcmp(top, "Window"); for (auto& c : commands) any |= c.menu == top || c.menu.rfind(std::string(top) + "/", 0) == 0; if (!any || !ImGui::BeginMenu(top)) continue;
      std::vector<std::string> subs; std::string todo; auto item = [&](Command& c) { if (ImGui::MenuItem(c.name.c_str(), c.keys.c_str(), c.checked && c.checked(), !c.enabled || c.enabled())) todo = c.id; };
      for (auto& c : commands) { if (c.menu == top) item(c); else if (c.menu.rfind(std::string(top) + "/", 0) == 0) { auto s = c.menu.substr(strlen(top) + 1); if (std::find(subs.begin(), subs.end(), s) == subs.end()) subs.push_back(s); } }
      for (auto& s : subs) if (ImGui::BeginMenu(s.c_str())) { for (auto& c : commands) if (c.menu == std::string(top) + "/" + s) item(c); ImGui::EndMenu(); }
      if (!strcmp(top, "Window")) for (auto& p : panels) ImGui::MenuItem(p.title.c_str(), nullptr, &p.open);
      ImGui::EndMenu(); if (!todo.empty()) run(todo);
    }
    ImGui::EndMainMenuBar();
  }
  ImGuiID dock = ImGui::DockSpaceOverViewport(0, nullptr, ImGuiDockNodeFlags_PassthruCentralNode); static bool laid = false;
  if (!laid) { laid = true; if (!ImGui::DockBuilderGetNode(dock) || !ImGui::DockBuilderGetNode(dock)->IsSplitNode()) {
    ImGui::DockBuilderRemoveNode(dock); ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace); ImGui::DockBuilderSetNodeSize(dock, ImGui::GetMainViewport()->WorkSize); ImGuiID mid = dock, l, r, b, t;
    ImGui::DockBuilderSplitNode(mid, ImGuiDir_Up, .075f, &t, &mid); ImGui::DockBuilderSplitNode(mid, ImGuiDir_Left, .16f, &l, &mid); ImGui::DockBuilderSplitNode(mid, ImGuiDir_Right, .22f, &r, &mid); ImGui::DockBuilderSplitNode(mid, ImGuiDir_Down, .36f, &b, &mid);
    for (auto& p : panels) { ImGuiID to = p.dock == "center" ? mid : p.dock == "left" ? l : p.dock == "right" ? r : p.dock == "bottom" ? b : p.dock == "top" ? t : 0; if (to) ImGui::DockBuilderDockWindow(p.title.c_str(), to); } ImGui::DockBuilderFinish(dock); } }
  for (size_t k = 0; k < panels.size(); ++k) if (panels[k].open) { auto d = panels[k].draw; bool o = true; d(&o); if (!o) panels[k].open = false; }
  for (auto& f : overlays) f();
  auto* vp = ImGui::GetMainViewport(); float y = vp->WorkPos.y + vp->WorkSize.y - 16; const auto fl = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoDocking;
  for (auto& j : jobs) { ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x - 16, y}, 0, {1, 1}); ImGui::Begin(("##job" + std::to_string(size_t(j.get()))).c_str(), nullptr, fl); ImGui::TextUnformatted(j->name.c_str()); ImGui::ProgressBar(j->progress, {240, 0}); ImGui::SameLine(); if (ImGui::Button("Cancel")) j->cancel = true; y -= ImGui::GetWindowHeight() + 8; ImGui::End(); }
  std::erase_if(toasts, [](auto& t) { return t.until < ImGui::GetTime(); });
  for (size_t k = 0; k < toasts.size(); ++k) { ImGui::SetNextWindowPos({vp->WorkPos.x + vp->WorkSize.x - 16, y}, 0, {1, 1}); ImGui::PushStyleColor(ImGuiCol_Border, toasts[k].bad ? ImVec4(.95f, .4f, .35f, 1) : ImVec4(.35f, .4f, .48f, 1)); ImGui::Begin(("##toast" + std::to_string(k)).c_str(), nullptr, fl | ImGuiWindowFlags_NoInputs); ImGui::PushTextWrapPos(420); ImGui::TextUnformatted(toasts[k].text.c_str()); ImGui::PopTextWrapPos(); y -= ImGui::GetWindowHeight() + 8; ImGui::End(); ImGui::PopStyleColor(); }
  if (!asks.empty()) { auto a = asks.front(); std::string id = a.title + "##ask"; if (!ImGui::IsPopupOpen(id.c_str())) ImGui::OpenPopup(id.c_str()); ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, {.5f, .5f});
    if (ImGui::BeginPopupModal(id.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) { ImGui::PushTextWrapPos(460); ImGui::TextUnformatted(a.text.c_str()); ImGui::PopTextWrapPos(); ImGui::Spacing(); bool y1 = ImGui::Button(a.yes.c_str()), n1 = false; ImGui::SameLine(); n1 = ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape); if (y1 || n1) { asks.erase(asks.begin()); ImGui::CloseCurrentPopup(); if (y1 && a.run) a.run(); } ImGui::EndPopup(); } }
}
} // namespace daw
