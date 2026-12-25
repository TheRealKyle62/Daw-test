#include "ui/midi_ui.h"
#include "app/midi_io.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
namespace daw::midi_ui {
Editor& ed() { static Editor e; return e; }
const Clip* clipOf(App& app, Id id, const Track** t) { return findClip(app.doc.s(), id, t); }
const Clip* activeClip(App& app, const Track** t) { auto* c = clipOf(app, ed().active, t); return c && c->midi ? c : nullptr; }
Picks& picksOf(App& app, Id id) { auto& s = ed().sel[id]; auto* c = clipOf(app, id); if (!c || !c->midi) { s = {}; return s.p; } if (s.of != c->midi) { s.p = s.of ? matchPicks(*s.of, s.p, *c->midi) : Picks(c->midi->notes.size(), 0); s.of = c->midi; } s.p.resize(c->midi->notes.size()); return s.p; }
int pickedCount(App& app) { int n = 0; for (Id id : ed().clips) n += pickCount(picksOf(app, id)); return n; }
void clearPicks() { for (auto& [id, s] : ed().sel) std::fill(s.p.begin(), s.p.end(), 0); }
const Key* keyHere(App& app, double b) { static std::vector<Key> k; static Json seen; static uint64_t ver = ~0ull; if (ver != app.doc.version()) { ver = app.doc.version(); k = keyTrack(app.doc.s()); } auto* x = keyAt(k, b); return x ? x : k.empty() ? nullptr : &k[0]; }
ScaleRef scaleAt(App& app, double b) { auto* k = keyHere(app, b); return k ? k->ref() : ScaleRef{}; }
void openClip(App& app, Id id) { auto& e = ed(); if (e.active != id) e.fit = true; e.active = id; std::erase(e.clips, id); e.clips.insert(e.clips.begin(), id); }
static void refresh(App& app) { // the editors follow the selection; with no MIDI clip selected they keep what they had
  auto& e = ed(); static std::set<Id> last; std::vector<Id> want; if (app.sel.clips != last) { last = app.sel.clips; for (Id id : last) if (auto* c = clipOf(app, id); c && c->midi) want.push_back(id); if (!want.empty()) { bool keep = std::find(want.begin(), want.end(), e.active) != want.end(); if (!keep) { e.active = want[0]; e.fit = true; } e.clips = want; std::erase(e.clips, e.active); e.clips.insert(e.clips.begin(), e.active); } }
  std::erase_if(e.clips, [&](Id id) { auto* c = clipOf(app, id); return !c || !c->midi; }); if (!activeClip(app)) { e.active = e.clips.empty() ? 0 : e.clips[0]; e.fit = true; }
  if (!e.active) if (auto* t = app.doc.s().track(app.sel.focusTrack); t && playsMidi(*t)) for (auto& c : t->clips()) if (c.midi && c.end() > app.cursor) { openClip(app, c.id); break; }
  std::erase_if(e.sel, [&](auto& s) { return !clipOf(app, s.first); });
}
bool commit(App& app, const std::string& name, std::map<Id, Work>& w, const std::string& key) {
  bool ok = app.doc.edit(name, [&](Session& s) { bool any = false; for (auto& [id, x] : w) { auto* c = findClip(s, id); if (!c || c->lock || !c->midi) continue; if (x.d->notes == c->midi->notes && x.d->ctl == c->midi->ctl) continue; c->midi = x.d; any = true; if (!c->loopLen) { auto p = midiPass(*c, *s.tempo, 0); double top = -1e18; for (size_t k = 0; k < x.p.size(); ++k) if (x.p[k]) top = std::max(top, p.beat0 + x.d->notes[k].beat + x.d->notes[k].len); if (int64_t z = s.tempo->beatsToSamples(top); top > p.to && z > c->end()) c->len = z - c->start; } } return any; }, key);
  if (ok) for (auto& [id, x] : w) ed().sel[id] = {x.d, x.p}; else for (auto& [id, x] : w) if (auto* c = clipOf(app, id); c && c->lock) { app.toast("This clip is locked. Unlock it to edit its notes."); break; } return ok;
}
bool editNotes(App& app, const std::string& name, const std::function<void(MidiData&, Picks&, const MidiPass&)>& f, const std::string& key) {
  std::map<Id, Work> w; for (Id id : ed().clips) if (pickCount(picksOf(app, id))) { auto* c = clipOf(app, id); w[id] = {copyMidi(*c), picksOf(app, id)}; } bool all = w.empty(); if (all) { auto* c = activeClip(app); if (!c) return false; Work x{copyMidi(*c), {}}; pickAll(*x.d, x.p); w[c->id] = x; }
  for (auto& [id, x] : w) f(*x.d, x.p, midiPass(*clipOf(app, id), *app.doc.s().tempo, 0)); if (all) for (auto& [id, x] : w) std::fill(x.p.begin(), x.p.end(), 0); return commit(app, name, w, key);
}
struct Sounding { Id track; int pitch, ch; double until; }; static std::vector<Sounding> g_on;
static void sendNote(App& app, Id track, bool on, int pitch, int vel, int ch) { auto* t = app.doc.s().track(track); if (!t) return; Event e{0, on ? Event::On : Event::Off, uint8_t(ch), uint8_t(pitch), float(on ? vel : 64) / 127}; if (Id to = liveTarget(app.doc.s(), *t)) app.engine->midi(to, e); if (auto o = midiOut(*t); !o.device.empty()) { if (o.ch >= 0) e.ch = uint8_t(o.ch); uint8_t b[3]; if (int n = midiBytes(e, b)) MidiIO::get().send(o.device, b, n); } }
void stopPlaying(App& app) { for (auto& s : g_on) sendNote(app, s.track, false, s.pitch, 0, s.ch); g_on.clear(); }
void play(App& app, Id track, int pitch, int vel, float sec, int ch) { std::erase_if(g_on, [&](auto& s) { bool same = s.track == track && s.pitch == pitch && s.ch == ch; if (same) sendNote(app, track, false, pitch, 0, ch); return same; }); sendNote(app, track, true, pitch, vel, ch); g_on.push_back({track, pitch, ch, ImGui::GetTime() + sec}); }
ImU32 noteColour(const Track& t, int vel, bool picked) { auto& th = ui::theme(); ImU32 c = ui::rgb(t.color); if (picked) return ui::mixColour(c, th.dark ? IM_COL32_WHITE : IM_COL32_BLACK, .62f); return ui::mixColour(th.panel, c, .35f + .65f * float(vel) / 127); }
bool combo(const char* id, const std::string& s, float w) { ImGui::SetNextItemWidth(w); return ImGui::BeginCombo(id, s.c_str(), ImGuiComboFlags_HeightLarge); }
bool chip(const char* id, const char* label, bool lit) { return ui::button(id, label, {ImGui::CalcTextSize(label).x + ui::px(16), ui::px(24)}, lit, ui::theme().accent); }
static std::string gridName(const GridSet& g) { static const std::pair<double, const char*> n[] = {{4, "1 bar"}, {2, "1/2"}, {1, "1/4"}, {.5, "1/8"}, {.25, "1/16"}, {.125, "1/32"}, {.0625, "1/64"}}; std::string s = "1/16"; for (auto& [v, t] : n) if (std::fabs(v - g.note) < 1e-6) s = t; return s + (g.num == 3 ? " triplet" : g.num == 2 && g.den == 3 ? " dotted" : g.num == 5 ? " quintuplet" : ""); }
bool gridPicker(App& app, const char* id, GridSet& g, float w) {
  bool ch = false; if (combo(id, gridName(g), w)) { for (auto [v, t] : {std::pair<double, const char*>{4, "1 bar"}, {2, "1/2"}, {1, "1/4"}, {.5, "1/8"}, {.25, "1/16"}, {.125, "1/32"}, {.0625, "1/64"}}) if (ImGui::Selectable(t, std::fabs(g.note - v) < 1e-6)) { g.note = v; ch = true; } ImGui::Separator(); for (auto [n, d, t] : {std::tuple<int, int, const char*>{1, 1, "Straight"}, {3, 2, "Triplet"}, {2, 3, "Dotted"}, {5, 4, "Quintuplet"}}) if (ImGui::Selectable(t, g.num == n && g.den == d)) { g.num = n; g.den = d; ch = true; } ImGui::EndCombo(); } return ch;
}
void newClip(App& app) {
  auto& s = app.doc.s(); auto* t = s.track(app.sel.focusTrack); if (!t || !playsMidi(*t)) { t = nullptr; for (Id id : app.sel.tracks) if (auto* x = s.track(id); x && playsMidi(*x)) t = x; } Id made = 0, on = t ? t->id : 0; double b = gridFloor(*s.tempo, s.tempo->samplesToBeats(app.sel.range() ? app.sel.a : app.cursor) + 1e-6, 4); int bar = s.tempo->barAt(b + 1e-6);
  int64_t a = app.sel.range() ? app.sel.a : s.tempo->beatsToSamples(b), z = app.sel.range() ? app.sel.b : s.tempo->beatsToSamples(s.tempo->barStart(bar + 4));
  app.doc.edit("New MIDI clip", [&](Session& x) { if (!on) { Track n; n.name = "Instrument " + std::to_string(x.tracks.size()); n.kind = TrackKind::Instrument; n.color = 0xff6fb58a; for (auto* i : ProcRegistry::get().all()) if (i->type == "synth.sub") n.inserts.push_back({x.newId(), i->type, i->name}); on = x.add(n).id; } auto* tr = x.edit(on); int64_t end = z; for (auto& c : tr->clips()) { if (a >= c.start && a < c.end()) { app.toast("There is already a clip here. Move the insertion point to an empty place on the track."); return false; } if (c.start > a) end = std::min(end, c.start); } Clip c = makeMidiClip(x, a, end - a, tr->name); made = c.id; tr->clips().push_back(c); sortClips(tr->clips()); return true; });
  if (made) { app.sel.focusTrack = on; app.sel.tracks = {on}; app.sel.clips = {made}; openClip(app, made); }
}
bool emptyNote(App& app, const char* what) {
  if (activeClip(app)) return false; auto r = ImGui::GetContentRegionAvail(); std::string a = std::string("Select a MIDI clip to ") + what + ", or make one."; auto sz = ImGui::CalcTextSize(a.c_str()); ImGui::SetCursorPos({ImGui::GetCursorPosX() + std::max(0.f, (r.x - sz.x) / 2), ImGui::GetCursorPosY() + std::max(0.f, r.y / 2 - ui::px(30))}); ImGui::TextUnformatted(a.c_str()); ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (r.x - ui::px(140)) / 2)); if (ui::button("new", "New MIDI clip", {ui::px(140), ui::px(28)})) newClip(app); return true;
}
static MidiData g_clip; // copied notes

static void copy(App& app) { double from = 1e18; auto& s = app.doc.s(); std::vector<std::pair<MidiData, double>> v; for (Id id : ed().clips) if (pickCount(picksOf(app, id))) { auto* c = clipOf(app, id); MidiData m; copyNotes(*c->midi, picksOf(app, id), m, 0); double b0 = midiPass(*c, *s.tempo, 0).beat0; from = std::min(from, b0 + m.notes[0].beat); v.push_back({m, b0}); } if (v.empty()) return; from = gridFloor(*s.tempo, from + 1e-6, ed().grid.step()); g_clip = {}; for (auto& [m, b0] : v) for (auto n : m.notes) { n.beat += b0 - from; g_clip.notes.push_back(n); } sortMidi(g_clip); }
static void remove(App& app, const char* name) { std::map<Id, Work> w; for (Id id : ed().clips) if (pickCount(picksOf(app, id))) { w[id] = {copyMidi(*clipOf(app, id)), picksOf(app, id)}; deleteNotes(*w[id].d, w[id].p); } commit(app, name, w); }
static void paste(App& app, double at) { auto* c = activeClip(app); if (!c || g_clip.notes.empty()) return; std::map<Id, Work> w; w[c->id] = {copyMidi(*c), {}}; clearPicks(); pasteNotes(*w[c->id].d, w[c->id].p, g_clip, at - midiPass(*c, *app.doc.s().tempo, 0).beat0); commit(app, "Paste notes", w); }
static void repeat(App& app) { // duplicates right after the picked notes, on the grid
  double a = 1e18, z = -1e18; auto& s = app.doc.s(); for (Id id : ed().clips) { auto& p = picksOf(app, id); auto* c = clipOf(app, id); double b0 = midiPass(*c, *s.tempo, 0).beat0; for (size_t k = 0; k < p.size(); ++k) if (p[k]) { auto& n = c->midi->notes[k]; a = std::min(a, b0 + n.beat); z = std::max(z, b0 + n.beat + n.len); } } if (a > z) return;
  double st = ed().grid.step(), by = gridNext(*s.tempo, z - st * .25, st) - gridFloor(*s.tempo, a + 1e-6, st); std::map<Id, Work> w; for (Id id : ed().clips) if (pickCount(picksOf(app, id))) { auto* c = clipOf(app, id); Work x{copyMidi(*c), picksOf(app, id)}; MidiData m; copyNotes(*x.d, x.p, m, 0); pasteNotes(*x.d, x.p, m, by); w[id] = x; } commit(app, "Duplicate notes", w);
}
static void nudge(App& app, double beats, int semis) { bool lock = ed().lock; editNotes(app, semis ? "Transpose" : "Nudge notes", [&](MidiData& d, Picks& p, const MidiPass& m) { if (semis) { if (lock && std::abs(semis) != 12) perKey(d, p, keyTrack(app.doc.s()), m.beat0, [&](MidiData& x, Picks& q, const ScaleRef& r) { transposeSteps(x, q, semis > 0 ? 1 : -1, r); }); else transposeNotes(d, p, semis); } if (beats) moveNotes(d, p, beats, 0); }, "nudge"); app.doc.endMerge(); if (ed().audition && semis) if (const Track* t; auto* c = activeClip(app, &t)) { auto& p = picksOf(app, c->id); int n = 0; for (size_t k = 0; k < p.size() && n < 6; ++k) if (p[k]) { play(app, t->id, c->midi->notes[k].pitch, c->midi->notes[k].vel, .25f); ++n; } } }
struct Key2 { const char* id; const char* name; const char* keys; std::function<void(App&)> run; };
static std::vector<Key2>& table() {
  static std::vector<Key2> t{{"midi.delete", "Delete notes", "Delete", [](App& a) { remove(a, "Delete notes"); }}, {"midi.delete2", "", "Backspace", [](App& a) { remove(a, "Delete notes"); }}, {"midi.copy", "Copy notes", "Ctrl+C", copy}, {"midi.cut", "Cut notes", "Ctrl+X", [](App& a) { copy(a); remove(a, "Cut notes"); }},
    {"midi.paste", "Paste notes at the insertion point", "Ctrl+V", [](App& a) { paste(a, a.doc.s().tempo->samplesToBeats(a.engine->playing() ? a.playhead() : a.cursor)); }}, {"midi.duplicate", "Duplicate notes", "Ctrl+D", repeat}, {"midi.selectAll", "Select all notes", "Ctrl+A", [](App& a) { for (Id id : ed().clips) { auto& p = picksOf(a, id); std::fill(p.begin(), p.end(), id == ed().active || !ed().ghosts); } }}, {"midi.selectNone", "", "Escape", [](App&) { clearPicks(); }},
    {"midi.up", "Notes up", "UpArrow", [](App& a) { nudge(a, 0, 1); }}, {"midi.down", "Notes down", "DownArrow", [](App& a) { nudge(a, 0, -1); }}, {"midi.octaveUp", "Notes up an octave", "Shift+UpArrow", [](App& a) { nudge(a, 0, 12); }}, {"midi.octaveDown", "Notes down an octave", "Shift+DownArrow", [](App& a) { nudge(a, 0, -12); }},
    {"midi.left", "Notes earlier by the grid", "LeftArrow", [](App& a) { nudge(a, -ed().grid.step(), 0); }}, {"midi.right", "Notes later by the grid", "RightArrow", [](App& a) { nudge(a, ed().grid.step(), 0); }}};
  return t;
}
static bool pressed(const std::string& keys) { ImGuiKeyChord c = 0; size_t a = 0; while (a <= keys.size()) { size_t z = keys.find('+', a); if (z == std::string::npos) z = keys.size(); auto p = keys.substr(a, z - a); if (p == "Ctrl") c |= ImGuiMod_Ctrl; else if (p == "Shift") c |= ImGuiMod_Shift; else if (p == "Alt") c |= ImGuiMod_Alt; else for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) if (p == ImGui::GetKeyName(ImGuiKey(k))) c |= k; a = z + 1; } return (c & ~ImGuiMod_Mask_) && ImGui::IsKeyChordPressed(c); }
REGISTER_FEATURE(midiEditors) {
  auto& j = app.settings["midiEditor"]; auto& e = ed(); e.ghosts = j["ghosts"].b(true); e.audition = j["audition"].b(true); e.follow = j["follow"].b(true); if (int o = int(j["middleC"].i(3)); o >= 3 && o <= 5) middleC() = o;
  app.perFrame.push_back([&app] { refresh(app); double now = ImGui::GetTime(); std::erase_if(g_on, [&](auto& s) { if (s.until > now) return false; sendNote(app, s.track, false, s.pitch, 0, s.ch); return true; });
    // While a note editor has the keys they mean notes; everything it does not use goes on to the rest of the program.
    auto& io = ImGui::GetIO(); if (ed().focused && !io.WantTextInput && activeClip(app) && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)) for (auto& k : table()) if (pressed(k.keys)) { io.WantTextInput = true; k.run(app); break; } ed().focused = false; });
  for (auto& k : table()) if (*k.name) app.add(Command{k.id, k.name, "", "", [&app, r = k.run] { r(app); }, [&app] { return activeClip(app) != nullptr; }});
  app.add(Command{"midi.newClip", "New MIDI clip", "Clip", "Ctrl+Alt+N", [&app] { newClip(app); app.show("midi.roll"); }});
}
} // namespace daw::midi_ui
