#pragma once
// Everything the interface shares. Main thread only.
#include "core/doc.h"
#include "engine/engine.h"
#include <functional>
#include <set>
#include <string>
#include <vector>
namespace daw {
struct Command { std::string id, name, menu, keys; std::function<void()> run; std::function<bool()> enabled, checked; }; // menu: "Edit/Clip"; keys: "Ctrl+Shift+Z"
struct Panel { std::string id, title; std::function<void(bool* open)> draw; bool open = false; std::string dock; }; // dock: "center", "left", "right", "bottom" or "" to float. draw calls ImGui::Begin(title) itself
struct Selection { std::set<Id> tracks, clips; int64_t a = 0, b = 0; Id focusTrack = 0; bool range() const { return b > a; } };
struct View { double samplesPerPixel = 800; int64_t left = 0; float top = 0; };
class AudioDevice;
class App {
public:
  App(); ~App();
  static App& get();
  Doc doc; MediaPool pool; std::unique_ptr<Engine> engine; std::unique_ptr<AudioDevice> device;
  Selection sel; View view; std::string sessionPath; // folder of the open session, empty until saved
  // Extension points: features register at start-up with REGISTER_FEATURE and never edit shared files.
  std::vector<Command> commands; std::vector<Panel> panels; std::vector<std::function<void()>> perFrame; std::vector<std::function<void()>> overlays;
  std::vector<std::function<bool(const std::string& path, Id track, int64_t at)>> importers; // return true when handled
  void add(Command c); void add(Panel p); Command* command(const std::string& id); bool run(const std::string& id); Panel* panel(const std::string& id); void show(const std::string& id);
  // Messages
  void toast(const std::string& text, bool bad = false); void ask(const std::string& title, const std::string& text, const std::string& yes, std::function<void()> onYes);
  // Transport
  std::function<void()> onTogglePlay; // set by the transport: play and stop with its rolls, count-in and play range
  void togglePlay(); void locate(int64_t s); int64_t cursor = 0; // where playback starts
  int64_t playhead() const; // what is being heard now, device and mixer delay taken off
  // Work off the main thread: work runs on a worker, done runs back here. progress is 0..1.
  void job(const std::string& name, std::function<void(std::atomic<float>& progress, std::atomic<bool>& cancel)> work, std::function<void()> done = {});
  struct Job { std::string name; std::atomic<float> progress{0}; std::atomic<bool> cancel{false}, finished{false}; std::string error; std::function<void()> done; std::jthread th; };
  std::vector<std::shared_ptr<Job>> jobs;
  struct Toast { std::string text; bool bad; double until; }; std::vector<Toast> toasts;
  struct Ask { std::string title, text, yes; std::function<void()> run; }; std::vector<Ask> asks;
  // Settings kept between runs (%APPDATA%)
  Json settings; void saveSettings(); std::string settingsDir;
  void* hwnd = nullptr; void* d3d = nullptr; bool quit = false;
  void frame(); // draws the whole interface once
  void tick();  // housekeeping, once a frame before drawing
};
using Feature = void (*)(App&);
std::vector<Feature>& features();
struct AddFeature { explicit AddFeature(Feature f) { features().push_back(f); } };
#define REGISTER_FEATURE(name) static void name(App&); static AddFeature af_##name(name); static void name([[maybe_unused]] App& app)
class AudioDevice {
public:
  struct Info { std::string id, name; bool def = false; };
  AudioDevice(); ~AudioDevice();
  std::vector<Info> outputs(), inputs();
  bool open(Engine& e, const std::string& out, const std::string& in, double rate, int frames, int outCh, int inCh, bool exclusive, std::string* err);
  void close(); bool running() const; double rate() const; int frames() const; int latency() const; int outChannels() const; int inChannels() const; std::string name() const;
private:
  struct Impl; std::unique_ptr<Impl> p_;
};
} // namespace daw
