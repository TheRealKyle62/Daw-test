#pragma once
// MIDI ports: several at once, plugged in and out while running. One thread of its own reads every input, plays live notes
// through, keeps the log that recording uses, and sends notes, clock and timecode to devices at the moment they should be heard.
// All members are for the main thread; the work happens behind them.
#include "app/app.h"
#include "core/midi_clock.h"
#include "core/midi_play.h"
#include "core/midi_rec.h"
namespace daw {
struct MidiPort { std::string name; bool input = false, present = false, on = false, open = false; double offsetMs = 0; std::string use, error; uint32_t activity = 0; }; // use: "" for notes, "surface" for a control surface
struct MidiIn { std::string port; double host = 0; std::vector<uint8_t> bytes; };
struct MidiSyncOut { std::string clockPort, mtcPort; bool clockWhenStopped = false; };
class MidiIO {
public:
  static MidiIO& get();
  void start(App& app); void stop();
  std::vector<MidiPort> ports();
  void setPort(const std::string& name, bool input, bool on, double offsetMs, const std::string& use); // saved in the program's settings
  void send(const std::string& port, const uint8_t* bytes, int n);              // straight away; opens the port when needed
  std::vector<MidiIn> take();                                                   // everything that arrived since the last call
  std::vector<RawMidi> log(double sinceHost = 0);                               // notes and controllers of the last ten minutes, as heard
  std::string portName(int number);                                             // RawMidi::port
  PlayClock::Spot now(); bool loop(int64_t& a, int64_t& b);                      // what is being heard; the loop last gone round
  void frame(App& app);                                                         // once a frame: hands the worker the tracks as they are now
  void allNotesOff();
  // For tests and simulated devices: a port that exists only in here. Sent messages go to `sent` on the worker thread.
  void addFake(const std::string& name, bool input, std::function<void(const uint8_t*, int, double)> sent = {}); void inject(const std::string& name, const uint8_t* b, int n);
  MidiSyncOut sync();  void setSync(const MidiSyncOut& s);
private:
  struct Impl; std::shared_ptr<Impl> p_;
};
double hostNow(); // steady clock, seconds: the clock of Transport::host
// What the engine plays can differ from the saved session for a while: launched clips, tracks being recorded over. Each step
// returns the session to play. Call refresh() when a step's own state changed.
struct EngineView { std::vector<std::function<SessionPtr(SessionPtr)>> steps; void refresh(); };
EngineView& engineView();
} // namespace daw
