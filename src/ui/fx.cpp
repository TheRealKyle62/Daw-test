// Effect windows: opening, the bar along the top (power, presets, A/B, sidechain, delay), displays and the page of controls.
#include "ui/fx.h"
#include "dsp/presets.h"
#include "ui/fx_draw.h"
#include "imgui_internal.h"
#include <map>
#include <optional>
namespace daw::fx {
float controlsHeight(View& v, float width); float controlsWidth(View& v);
namespace {
struct Setting { std::map<std::string, float> params; Json state; bool operator==(const Setting& o) const { return params == o.params && state.dump() == o.state.dump(); } };
struct Win { Id id = 0; bool focus = false, sized = false; int side = 0; std::optional<Setting> other; std::string preset; bool presetKnown = false; char search[64]{}, name[64]{}, filter[48]{}; bool favOnly = false; std::string tag; };
std::vector<Win> g_wins; Id g_front = 0;
std::vector<Display>& displays() { static std::vector<Display> v; return v; }
const Display* displayFor(const std::string& t) { for (auto& d : displays()) if (d.type == t) return &d; return nullptr; }
Win* winOf(Id i) { for (auto& w : g_wins) if (w.id == i) return &w; return nullptr; }
std::string presetDir(App& a) { return a.settingsDir + "/Presets"; }
struct Bank { std::string type; std::vector<Preset> v; }; Bank g_bank; // factory then user, for the type last looked at
const std::vector<Preset>& bank(App& a, const std::string& type, bool again = false) { if (again || g_bank.type != type) { g_bank.type = type; g_bank.v = presetsFor(type); for (auto& p : userPresets(presetDir(a), type)) g_bank.v.push_back(p); } return g_bank.v; }
void apply(App& a, Win& w, const Preset& p) { a.doc.edit("Load preset " + p.name, [&](Session& s) { auto* i = editInsert(s, w.id); if (!i) return false; applyPreset(*i, p); return true; }); w.preset = p.name; w.presetKnown = true; }
void step(App& a, Win& w, int by) { auto f = findInsert(a.doc.s(), w.id); if (!f) return; auto& v = bank(a, f.ins->type); if (v.empty()) return; int k = -1; for (size_t i = 0; i < v.size(); ++i) if (v[i].name == w.preset) k = int(i); int n = int(v.size()); k = k < 0 ? (by > 0 ? 0 : n - 1) : (k + by + n) % n; apply(a, w, v[size_t(k)]); }
void compare(App& a, Win& w) { // the side you are leaving is kept, the other one comes back
  auto f = findInsert(a.doc.s(), w.id); if (!f) return; Setting now{f.ins->params, f.ins->state}; if (w.other) { Setting to = *w.other; a.doc.edit(w.side ? "Compare: A" : "Compare: B", [&](Session& s) { auto* i = editInsert(s, w.id); i->params = to.params; i->state = to.state; return true; }); } w.other = now; w.side ^= 1;
}
bool small(const char* t, float w, float h, bool on = false) { Ink k; if (on) { ImGui::PushStyleColor(ImGuiCol_Button, blend(k.field, k.accent, .3f)); ImGui::PushStyleColor(ImGuiCol_Text, k.text); } bool r = ImGui::Button(t, {w, h}); if (on) ImGui::PopStyleColor(2); return r; }
void presetPopup(App& a, Win& w, const std::string& type, float s) {
  ImGui::SetNextWindowSize({430 * s, 420 * s}); if (!ImGui::BeginPopup("presets")) return; auto& v = bank(a, type, ImGui::IsWindowAppearing()); if (ImGui::IsWindowAppearing()) { ImGui::SetKeyboardFocusHere(); w.search[0] = 0; w.tag.clear(); snprintf(w.name, sizeof w.name, "%s", w.preset.c_str()); }
  ImGui::SetNextItemWidth(250 * s); ImGui::InputTextWithHint("##find", "Search presets", w.search, sizeof w.search); ImGui::SameLine(); ImGui::Checkbox("Favourites", &w.favOnly);
  std::vector<std::string> tags; for (auto& p : v) for (auto& t : p.tags) if (std::find(tags.begin(), tags.end(), t) == tags.end()) tags.push_back(t); std::sort(tags.begin(), tags.end());
  if (!tags.empty()) { ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7 * s, 2 * s)); float x = 0, wide = ImGui::GetContentRegionAvail().x; int rows = 1; for (auto& t : tags) { float tw = ImGui::CalcTextSize(t.c_str()).x + 14 * s; if (x > 0 && x + tw + 6 * s <= wide) ImGui::SameLine(0, 6 * s); else if (x > 0) { x = 0; if (++rows > 3) break; } x += tw + 6 * s; if (small(t.c_str(), 0, 0, w.tag == t)) w.tag = w.tag == t ? "" : t; } ImGui::PopStyleVar(); }
  ImGui::BeginChild("list", {0, -36 * s}, ImGuiChildFlags_Borders); int shown = 0; std::string del; const Preset* load = nullptr; bool lastUser = false, any = false;
  for (size_t i = 0; i < v.size(); ++i) {
    auto& p = v[i]; bool fav = isFavourite(a.settings, type, p.name); if ((w.favOnly && !fav) || !presetMatches(p, w.search) || (!w.tag.empty() && std::find(p.tags.begin(), p.tags.end(), w.tag) == p.tags.end())) continue; if (!any || p.user != lastUser) ImGui::SeparatorText(p.user ? "Yours" : "Built in"); any = true; lastUser = p.user; ++shown;
    ImGui::PushID(int(i)); ImVec2 o = ImGui::GetCursorScreenPos(); const float h = ImGui::GetTextLineHeight(); if (ImGui::InvisibleButton("fav", {18 * s, h})) { setFavourite(a.settings, type, p.name, !fav); a.saveSettings(); } ImGui::SetItemTooltip(fav ? "Remove from favourites" : "Add to favourites");
    { Ink k; ImVec2 pt[10]; ImVec2 c{o.x + 8 * s, o.y + h / 2}; for (int q = 0; q < 10; ++q) { float r = (q & 1 ? 2.8f : 6.5f) * s, an = -1.5708f + float(q) * .628319f; pt[q] = {c.x + r * std::cos(an), c.y + r * std::sin(an)}; } auto* dl = ImGui::GetWindowDrawList(); if (fav) dl->AddConcavePolyFilled(pt, 10, u32(k.accent)); else dl->AddPolyline(pt, 10, u32(k.dim, .7f), ImDrawFlags_Closed, 1.2f * s); }
    ImGui::SameLine(); if (ImGui::Selectable(p.name.c_str(), p.name == w.preset, ImGuiSelectableFlags_NoAutoClosePopups | ImGuiSelectableFlags_AllowOverlap)) load = &p; if (p.user && ImGui::BeginPopupContextItem()) { if (ImGui::MenuItem("Delete this preset")) del = p.name; ImGui::EndPopup(); }
    std::string t; for (auto& x : p.tags) t += (t.empty() ? "" : ", ") + x; if (!t.empty()) { float tw = ImGui::CalcTextSize(t.c_str()).x; if (tw < 190 * s) { ImGui::SameLine(ImGui::GetContentRegionMax().x - tw); ImGui::TextDisabled("%s", t.c_str()); } } ImGui::PopID();
  }
  if (!shown) ImGui::TextDisabled("%s", v.empty() ? "No presets yet. Save the first one below." : "Nothing matches."); ImGui::EndChild(); if (load) apply(a, w, Preset(*load));
  if (!del.empty()) { a.ask("Delete preset?", "\"" + del + "\" will be removed from this computer.", "Delete", [&a, type, del] { deleteUserPreset(presetDir(a), type, del); g_bank.type.clear(); }); ImGui::CloseCurrentPopup(); }
  ImGui::SetNextItemWidth(-90 * s); bool save = ImGui::InputTextWithHint("##name", "Name to save as", w.name, sizeof w.name, ImGuiInputTextFlags_EnterReturnsTrue); ImGui::SameLine(); ImGui::BeginDisabled(!w.name[0]); save |= ImGui::Button("Save", {-1, 0}) && w.name[0]; ImGui::EndDisabled();
  if (save && w.name[0]) { auto f = findInsert(a.doc.s(), w.id); std::string e; if (f && saveUserPreset(presetDir(a), type, presetFrom(*f.ins, w.name), &e)) { w.preset = w.name; g_bank.type.clear(); a.toast("Preset saved: " + w.preset); ImGui::CloseCurrentPopup(); } else a.toast(e.empty() ? "The preset could not be saved." : e, true); }
  ImGui::EndPopup();
}
void bar(View& v, Win& w, const Insert& ins, float width) {
  App& a = v.app; const float s = v.scale, h = 26 * s; Ink k; auto* dl = ImGui::GetWindowDrawList(); ImVec2 o = ImGui::GetCursorScreenPos(); bool on = !ins.bypass;
  if (ImGui::InvisibleButton("power", {h, h})) a.doc.edit(on ? "Bypass effect" : "Switch effect on", [&](Session& x) { editInsert(x, w.id)->bypass = on; return true; }); ImGui::SetItemTooltip(on ? "On. Click to bypass" : "Bypassed. Click to switch on"); ImVec2 c{o.x + h / 2, o.y + h / 2}; ImU32 pc = u32(on ? k.accent : k.dim); dl->PathArcTo(c, 7 * s, -.9f, 4.04f, 24); dl->PathStroke(pc, 0, 2 * s); dl->AddLine({c.x, c.y - 9 * s}, {c.x, c.y - 2 * s}, pc, 2 * s);
  const bool same = !w.preset.empty(); std::string nm = same ? w.preset : "Presets"; bool drift = false; if (same) for (auto& p : bank(a, ins.type)) if (p.name == w.preset) { drift = !matchesPreset(ins, p); break; } if (drift) nm += " *";
  auto* st = v.info; const bool side = st && st->sidechain; const int lat = v.proc ? v.proc->latency() : 0; const float right = (side ? 178 * s : 0) + 118 * s + 118 * s, nameW = std::clamp(width - h - 2 * 24 * s - right - 40 * s, 90 * s, 240 * s);
  ImGui::SameLine(0, 8 * s); if (ImGui::ArrowButtonEx("##prev", ImGuiDir_Left, {24 * s, h})) step(a, w, -1); ImGui::SetItemTooltip("Previous preset"); ImGui::SameLine(0, 2 * s); if (ImGui::Button((nm + "##preset").c_str(), {nameW, h})) ImGui::OpenPopup("presets"); ImGui::SetItemTooltip("Choose, search or save presets"); ImGui::SameLine(0, 2 * s); if (ImGui::ArrowButtonEx("##next", ImGuiDir_Right, {24 * s, h})) step(a, w, 1); ImGui::SetItemTooltip("Next preset"); ImGui::SetNextWindowPos({o.x, o.y + h + 4 * s}, ImGuiCond_Appearing); presetPopup(a, w, ins.type, s);
  char lt[48]; if (lat) snprintf(lt, sizeof lt, "%d samples, %.1f ms", lat, lat * 1000. / a.doc.s().rate); else snprintf(lt, sizeof lt, "No delay"); float lw = ImGui::CalcTextSize(lt).x, x = o.x + width - lw; dl->AddText({x, o.y + (h - ImGui::GetTextLineHeight()) / 2}, u32(k.dim), lt); ImGui::SetCursorScreenPos({x, o.y}); ImGui::Dummy({lw, h}); ImGui::SetItemTooltip("How late this effect makes the sound. The mixer lines everything up again.");
  if (side) { x -= 166 * s; ImGui::SetCursorScreenPos({x, o.y}); ImGui::SetNextItemWidth(152 * s); const Track* from = a.doc.s().track(ins.side); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8 * s, (h - ImGui::GetFontSize()) / 2));
    if (ImGui::BeginCombo("##side", from ? ("Key: " + from->name).c_str() : "Key: own signal")) { auto put = [&](Id t) { a.doc.edit("Choose sidechain", [&](Session& z) { editInsert(z, w.id)->side = t; return true; }); }; if (ImGui::Selectable("Own signal", !from)) put(0); for (auto& t : a.doc.s().tracks) if (t->audible() && t->id != v.track && t->kind != TrackKind::Master && !wouldFeedBack(a.doc.s(), t->id, v.track)) { ImGui::PushID(int(t->id)); if (ImGui::Selectable(t->name.c_str(), t->id == ins.side)) put(t->id); ImGui::PopID(); } ImGui::EndCombo(); } ImGui::PopStyleVar(); ImGui::SetItemTooltip("Sidechain: which track this effect listens to"); }
  x -= (side ? 10 : 14) * s + 106 * s; ImGui::SetCursorScreenPos({x, o.y}); if (small("A", 26 * s, h, w.side == 0) && w.side) compare(a, w); ImGui::SetItemTooltip("First setting"); ImGui::SameLine(0, 2 * s); if (small("B", 26 * s, h, w.side == 1) && !w.side) compare(a, w); ImGui::SetItemTooltip("Second setting, to compare with A"); ImGui::SameLine(0, 2 * s); if (ImGui::Button(w.side ? "B > A" : "A > B", {50 * s, h})) { w.other = Setting{ins.params, ins.state}; a.toast(w.side ? "B copied to A" : "A copied to B"); } ImGui::SetItemTooltip(w.side ? "Copy B to A" : "Copy A to B");
  ImGui::SetCursorScreenPos({o.x, o.y + h + 8 * s}); ImGui::Dummy({width, 0});
}
bool draw(App& a, Win& w) { // false when it should close
  auto f = findInsert(a.doc.s(), w.id); if (!f) return false; const Insert ins = *f.ins; View v{a, f.track->id, w.id, a.engine->processor(w.id), nullptr, ImGui::GetStyle().FontSizeBase * ImGui::GetStyle().FontScaleMain * ImGui::GetStyle().FontScaleDpi / 15.f}; v.info = v.proc ? &v.proc->info() : ProcRegistry::get().find(ins.type);
  if (v.scale <= 0) v.scale = ImGui::GetFontSize() / 15.f; const float s = v.scale; if (!w.presetKnown && v.info) { w.presetKnown = true; for (auto& p : bank(a, ins.type)) if (matchesPreset(ins, p)) w.preset = p.name; } const Display* d = displayFor(ins.type); auto& st = ImGui::GetStyle(); const std::string kind = v.info ? v.info->name : ins.type;
  if (!w.sized && v.info) { // big enough to show everything without scrolling
    float cw = std::clamp(controlsWidth(v), 480 * s, 800 * s); if (d) cw = std::max(cw, (d->width > 0 ? d->width : 640) * s); float ch = (d && d->replacesControls ? 0 : controlsHeight(v, cw)) + (d ? d->height * s + 8 * s : 0) + 34 * s; auto* vp = ImGui::GetMainViewport(); ImVec2 z{cw + 2 * st.WindowPadding.x, ch + 2 * st.WindowPadding.y + ImGui::GetFrameHeight() + 3 * st.ItemSpacing.y}; z.x = std::min(z.x, vp->WorkSize.x * .96f); z.y = std::min(z.y, vp->WorkSize.y * .94f); if (z.y >= vp->WorkSize.y * .94f - 1) z.x += st.ScrollbarSize;
    int n = 0; for (auto& q : g_wins) { if (&q == &w) break; ++n; } ImGui::SetNextWindowSize(z, ImGuiCond_Always); ImGui::SetNextWindowPos({vp->WorkPos.x + std::clamp((vp->WorkSize.x - z.x) / 2 + float(n % 6) * 36 * s, 0.f, vp->WorkSize.x - z.x), vp->WorkPos.y + std::clamp((vp->WorkSize.y - z.y) / 3 + float(n % 6) * 36 * s, 0.f, vp->WorkSize.y - z.y)}, ImGuiCond_FirstUseEver); w.sized = true;
  }
  if (w.focus) { ImGui::SetNextWindowFocus(); w.focus = false; } ImGui::SetNextWindowSizeConstraints({460 * s, 120 * s}, {FLT_MAX, FLT_MAX}); bool open = true; std::string title = kind + (ins.name.empty() || ins.name == kind ? "" : " (" + ins.name + ")") + " on " + f.track->name + "###fx" + std::to_string(w.id);
  if (ImGui::Begin(title.c_str(), &open, ImGuiWindowFlags_NoCollapse)) {
    if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) g_front = w.id; const float width = ImGui::GetContentRegionAvail().x; bar(v, w, ins, width);
    if (!v.info || !v.proc) { ImGui::Spacing(); ImGui::TextWrapped(a.doc.s().extra["safeMode"].b() ? "Effects are switched off for this session, so there is nothing to show. Its settings are kept." : f.track->active ? "This effect is not available on this computer. Sound passes through unchanged and its settings are kept." : "This track is inactive, so its effects are not running. Make the track active to use them."); }
    if (v.info) {
      ImGui::BeginDisabled(!v.proc); if (ins.bypass) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, st.Alpha * .55f);
      if (d && d->draw) { float left = ImGui::GetContentRegionAvail().y, rest = d->replacesControls ? 0 : controlsHeight(v, width) + 8 * s, dh = std::max(d->height * s, left - rest); ImVec2 at = ImGui::GetCursorScreenPos(); ImGui::PushID("display"); d->draw(v, {width, dh}); ImGui::PopID(); ImGui::SetCursorScreenPos({at.x, at.y + dh + 8 * s}); ImGui::Dummy({0, 0}); ImGui::SetCursorScreenPos({at.x, at.y + dh + 8 * s}); }
      if (!d || !d->replacesControls) { std::vector<std::string> hide; if (v.info->params.size() > 60) { ImGui::SetNextItemWidth(240 * s); ImGui::InputTextWithHint("##filter", "Find a control", w.filter, sizeof w.filter); if (w.filter[0]) for (auto& p : v.info->params) if (!ImStristr(p.name.c_str(), nullptr, w.filter, nullptr) && !ImStristr(p.section.c_str(), nullptr, w.filter, nullptr)) hide.push_back(p.id); } v.controls(ImGui::GetContentRegionAvail().x, hide); }
      if (ins.bypass) ImGui::PopStyleVar(); ImGui::EndDisabled();
    }
  }
  ImGui::End(); return open;
}
}
void addDisplay(Display d) { for (auto& x : displays()) if (x.type == d.type) { x = std::move(d); return; } displays().push_back(std::move(d)); }
void open(App& a, Id i) { if (!findInsert(a.doc.s(), i)) return; if (auto* w = winOf(i)) w->focus = true; else { g_wins.push_back({}); g_wins.back().id = i; g_wins.back().focus = true; } g_front = i; }
void close(Id i) { std::erase_if(g_wins, [&](auto& w) { return w.id == i; }); }
bool isOpen(Id i) { return winOf(i); }
REGISTER_FEATURE(fxWindows) {
  auto front = [&app]() -> Win* { return findInsert(app.doc.s(), g_front) ? winOf(g_front) : nullptr; }; auto has = [front] { return front() != nullptr; };
  app.add(Command{"fx.open", "Open effect window", "", "", [&app] { Id i = Id(app.settings["fxTarget"].i()); if (!findInsert(app.doc.s(), i)) { app.toast("Choose an effect in the mixer first."); return; } open(app, i); }, {}, {}});
  app.add(Command{"fx.closeAll", "Close all effect windows", "Window", "Ctrl+Alt+W", [] { g_wins.clear(); }, [] { return !g_wins.empty(); }, {}});
  app.add(Command{"fx.bypass", "Bypass the effect in front", "Mix/Effects", "", [&app] { auto f = findInsert(app.doc.s(), g_front); bool b = !f.ins->bypass; app.doc.edit(b ? "Bypass effect" : "Switch effect on", [&](Session& s) { editInsert(s, g_front)->bypass = b; return true; }); }, has, [&app] { auto f = findInsert(app.doc.s(), g_front); return f && f.ins->bypass; }});
  app.add(Command{"fx.compare", "Swap A and B", "Mix/Effects", "", [&app, front] { compare(app, *front()); }, has, {}});
  app.add(Command{"fx.nextPreset", "Next preset", "Mix/Effects", "", [&app, front] { step(app, *front(), 1); }, has, {}});
  app.add(Command{"fx.prevPreset", "Previous preset", "Mix/Effects", "", [&app, front] { step(app, *front(), -1); }, has, {}});
  app.overlays.push_back([&app] { for (size_t k = 0; k < g_wins.size();) { Win w = g_wins[k]; Id id = w.id; bool keep = draw(app, g_wins[k]); if (!keep) close(id); else ++k; } });
}
} // namespace daw::fx
