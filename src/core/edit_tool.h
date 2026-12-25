#pragma once
// What the mouse does in the Edit window, without any screen: rows, zones under the pointer, and drags. The window draws what this says; tests play the mouse.
#include "core/edit.h"
namespace daw {
enum class Tool : uint8_t { Zoomer, Trim, Selector, Grabber, Scrub, Pencil, Smart };
enum class GrabKind : uint8_t { Time, Separate, Object };  // Time: also selects the clip's time. Separate: cuts the selection out and moves it. Object: any clips, one by one
enum class TrimKind : uint8_t { Normal, Loop, Stretch };
enum class ScrollKind : uint8_t { None, Page, Continuous };
struct EditPrefs {
  Tool tool = Tool::Smart; GrabKind grab = GrabKind::Time; TrimKind trim = TrimKind::Normal; DrawShape pencil = DrawShape::Free; EditMode mode = EditMode::Slip;
  bool relative = false, gridLines = true, magnet = false, link = true, autoFollows = true, tabTransients = false, gainLines = false, universe = true, focusKeys = true; ScrollKind scroll = ScrollKind::Page;
  Step grid{Step::Beats, .25}, nudge{Step::Seconds, .01}; float wave = 1; int rulers = 0b11100011; float thin = .01f; int crossMs = 10; int takeStars = 0; // rulers: one bit each, see RulerKind
};
Json prefsToJson(const EditPrefs& p); EditPrefs prefsFromJson(const Json& j);
enum RulerKind { RulerBars, RulerMinSec, RulerTimecode, RulerSamples, RulerFeet, RulerTempo, RulerMetre, RulerMarkers, RulerCount };

struct EditRow { enum Kind : uint8_t { Main, Take, Lane } kind = Main; Id track = 0; int index = 0; std::string target; float y = 0, h = 0; int depth = 0; bool pinned = false; }; // Main with a target shows automation over the clips. Take: index is the playlist
struct EditLayout { std::vector<EditRow> rows; float pinned = 0, total = 0; }; // pinned rows come first and never scroll. total: height of the rest
EditLayout layoutRows(const Session& s, float unit, int takeStars = 0, const std::map<Id, int>& heights = {}); // heights: while one is being dragged
struct EditCanvas { double spp = 800; int64_t left = 0; float top = 0, w = 1000, h = 600, u = 1; float x(int64_t t) const { return float(double(t - left) / spp); } int64_t time(float px) const { return left + int64_t(double(px) * spp); } };
float rowTop(const EditLayout& l, const EditCanvas& c, const EditRow& r);
const EditRow* rowAt(const EditLayout& l, const EditCanvas& c, float y);
std::string trackView(const Track& t); // "clips", "takes" or an automation target

struct Pointer { float x = 0, y = 0; bool ctrl = false, shift = false, alt = false; };
enum class Zone : uint8_t { None, Select, Grab, TrimL, TrimR, FadeIn, FadeOut, Cross, CrossMove, Gain, CurvePoint, CurveLine, CurveBend, CurveTrim, Draw, Repair, Swipe, Zoom, Scrub, Slip };
struct EditScene { const Session& s; const EditLayout& rows; const EditCanvas& c; const EditPrefs& p; EditSel sel; int64_t cursor = 0; };
struct Hit { Zone zone = Zone::None; EditRow row; Id clip = 0, other = 0; int point = -1; int64_t t = 0; bool onGain = false; bool ok() const { return zone != Zone::None; } }; // onGain: the curve is the clip's gain line
Hit hitTest(const EditScene& e, Pointer m);
int64_t snapFor(const EditScene& e, int64_t t, bool ctrl, Id track = 0); // grid, or clip edges and markers when the magnet is on. ctrl turns snapping round
float curveY(const LaneInfo& l, float v, float h, float u); float curveFromY(const LaneInfo& l, float y, float h, float u);

class EditDrag {
public:
  // clicks: 1, 2 or 3 in a row. False when the press does nothing here.
  bool begin(const EditScene& e, const Hit& h, Pointer m, int clicks = 1);
  void update(const EditScene& e, Pointer m);
  void finish(const EditScene& e, Pointer m);     // afterwards read `op`, `sel`, `locate`, `zoom`, `repair`
  void cancel() { *this = {}; }
  bool active = false, moved = false; Hit hit; Pointer from, now;
  EditSel sel; std::string tip, name;             // what is selected, a note for the pointer, the name for undo
  std::function<bool(Edit&)> op; SessionPtr preview; // the edit so far, and the session with it done. Null when only the selection changes
  bool locate = false, spot = false; int64_t locateTo = 0; std::string refused;
  struct { int64_t a = 0, b = 0; bool out = false; bool set = false; } zoom;
  struct { Id clip = 0; int channel = -1; std::map<int64_t, float> drawn; } repair; // samples of the clip's file
private:
  void show(const EditScene& e); int64_t t0_ = 0, lastT_ = -1; float v0_ = 0; std::map<int64_t, float> free_; EditSel start_; std::set<Id> clips_; int64_t anchor_ = 0; unsigned seed_ = 1; bool stepped_ = false, copy_ = false;
};
} // namespace daw
