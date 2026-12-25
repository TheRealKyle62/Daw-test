// The settings window and the audio device.
#include "ui/settings.h"
#include "core/mix.h"
#include "imgui_internal.h"
#include "ui/settings_theme.h"
#include <algorithm>
#include <cmath>
#include <map>
namespace daw {
using namespace ui;
static bool g_open = false; static std::string g_page = "Audio", g_why; static double g_triedRate = 0;
bool testRun() { return !ImGui::GetIO().IniFilename; }
std::string rateText(double r) { char b[24]; snprintf(b, sizeof b, std::fmod(r, 1000) ? "%.1f kHz" : "%.0f kHz", r / 1000); return b; }
void openSettings(App&, const char* page) { g_open = true; if (page) g_page = page; }

bool openAudio(App& app, std::string* why) {
  auto& s = app.settings; double rate = app.doc.s().rate; std::string e; bool excl = s["exclusive"].b(); g_triedRate = rate;
  bool ok = app.device->open(*app.engine, s["output"].s(), s["input"].s(), rate, int(s["buffer"].i(256)), int(s["outCh"].i(2)), int(s["inCh"].i(0)), excl, &e); g_why.clear();
  if (!ok) {
    if (e.find("not connected") != e.npos) e += " Plug it in and press Try again, or choose another device.";
    else if (excl) e += " Exclusive mode takes the device away from other programs and only works at rates the hardware has. Close other programs that play sound, or turn exclusive mode off.";
    else if (s["inCh"].i(0) > 0) e += " The input may be the cause: check that Windows lets desktop programs use the microphone (Privacy settings), or set Input channels to 0.";
    else e += " Check that the device is on and not disabled in Windows sound settings, then press Try again. Another output is worth a try too.";
    g_why = e;
  }
  s.set("deviceError", g_why); if (why) *why = g_why; return ok;
}
std::string audioProblem(App& app) {
  if (!app.device->running()) { if (testRun()) return {}; return app.settings["deviceError"].s("No audio device is open."); }
  double a = app.doc.s().rate, b = app.device->rate(); if (std::fabs(a - b) < 1) return {}; char t[200];
  snprintf(t, sizeof t, "The session is %s but the device runs at %s, so everything plays %.0f %% too %s. Open Settings, Audio to fix it.", rateText(a).c_str(), rateText(b).c_str(), std::fabs(b / a - 1) * 100, b > a ? "fast" : "slow"); return t;
}
static void watchRate(App& app) { // a session with another sample rate was opened: move the device to it, once
  if (testRun() || app.engine->playing()) return; double r = app.doc.s().rate; if (r == g_triedRate || (app.device->running() && std::fabs(app.device->rate() - r) < 1)) { g_triedRate = r; return; } std::string e; if (!openAudio(app, &e)) app.toast(e, true); else if (auto p = audioProblem(app); !p.empty()) app.toast(p, true);
}
static void label(const char* t, const char* help = nullptr) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(t); if (help) { ImGui::SameLine(); ImGui::TextDisabled("(?)"); if (ImGui::IsItemHovered() && ImGui::BeginTooltip()) { ImGui::PushTextWrapPos(px(340)); ImGui::TextUnformatted(help); ImGui::PopTextWrapPos(); ImGui::EndTooltip(); } } ImGui::SameLine(px(190)); ImGui::SetNextItemWidth(px(330)); }
static void title(const char* t) { ImGui::PushFont(boldFont(), ImGui::GetStyle().FontSizeBase * 1.2f); ImGui::TextUnformatted(t); ImGui::PopFont(); ImGui::Spacing(); }
static void quiet(const char* t) { ImGui::PushStyleColor(ImGuiCol_Text, theme().dim); ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(t); ImGui::PopTextWrapPos(); ImGui::PopStyleColor(); }

static void audioPage(App& app) {
  title("Audio"); static std::vector<AudioDevice::Info> outs, ins; static bool got = false; if (!got) { got = true; outs = app.device->outputs(); ins = app.device->inputs(); } auto& s = app.settings; bool change = false;
  auto pick = [&](const char* id, const char* key, std::vector<AudioDevice::Info>& v) {
    std::string cur = s[key].s(), name = cur.empty() ? "Windows default" : "Not connected"; for (auto& d : v) { if (d.id == cur) name = d.name; else if (cur.empty() && d.def) name = "Windows default (" + d.name + ")"; }
    if (ImGui::BeginCombo(id, name.c_str())) { if (ImGui::Selectable("Windows default", cur.empty())) { s.set(key, ""); change = true; } for (auto& d : v) { ImGui::PushID(d.id.c_str()); if (ImGui::Selectable(d.name.c_str(), d.id == cur)) { s.set(key, d.id); change = true; } ImGui::PopID(); } ImGui::EndCombo(); }
  };
  label("Output"); pick("##out", "output", outs); label("Output channels", "Two for speakers or headphones. More lets you send headphone mixes and stems to other sockets of an audio interface."); int oc = int(s["outCh"].i(2)); static const int chans[] = {2, 4, 6, 8, 10, 16}; if (ImGui::BeginCombo("##oc", std::to_string(oc).c_str())) { for (int c : chans) if (ImGui::Selectable(std::to_string(c).c_str(), c == oc)) { s.set("outCh", c); change = true; } ImGui::EndCombo(); }
  label("Input"); pick("##in", "input", ins); label("Input channels", "0 leaves the input closed, which is the safest choice when you only play back."); int ic = int(s["inCh"].i(0)); static const int inch[] = {0, 1, 2, 4, 8, 16, 32}; if (ImGui::BeginCombo("##ic", ic ? std::to_string(ic).c_str() : "0 (input off)")) { for (int c : inch) if (ImGui::Selectable(c ? std::to_string(c).c_str() : "0 (input off)", c == ic)) { s.set("inCh", c); change = true; } ImGui::EndCombo(); }
  int bf = int(s["buffer"].i(256)); double rate = app.doc.s().rate; auto bt = [&](int f) { char b[64]; snprintf(b, sizeof b, "%d samples (%.1f ms)", f, f * 1000 / rate); return std::string(b); };
  label("Buffer size", "Smaller feels more direct when you play or record. Larger gives the computer more time, so big mixes play without dropouts."); if (ImGui::BeginCombo("##buf", bt(bf).c_str())) { for (int f : {32, 64, 128, 256, 512, 1024, 2048}) if (ImGui::Selectable(bt(f).c_str(), f == bf)) { s.set("buffer", f); change = true; } ImGui::EndCombo(); }
  bool ex = s["exclusive"].b(); label("Exclusive mode", "Shortest delay, and Windows changes nothing in the sound. Other programs cannot play while it is on."); if (ImGui::Checkbox("Use the device for this program only", &ex)) { s.set("exclusive", ex); change = true; }
  ImGui::Dummy({0, px(6)}); if (ImGui::Button("Try again")) change = true; ImGui::SameLine(); if (ImGui::Button("Look for devices")) got = false; ImGui::SameLine(); if (ImGui::Button("Windows sound settings")) app.run("settings.windowsSound");
  if (change) { std::string e; app.engine->stop(); if (openAudio(app, &e)) app.toast("Audio is running on " + app.device->name() + "."); app.saveSettings(); }
  ImGui::Dummy({0, px(8)}); ImGui::Separator(); ImGui::Dummy({0, px(4)});
  std::string p = audioProblem(app); if (!p.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, theme().red); ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(p.c_str()); ImGui::PopTextWrapPos(); ImGui::PopStyleColor(); }
  if (app.device->running()) { char b[300]; double r = app.device->rate(); snprintf(b, sizeof b, "Running on %s at %s. Blocks of %d samples. From mixer to speakers: %.1f ms, plus %.1f ms for effects that look ahead.", app.device->name().c_str(), rateText(r).c_str(), app.device->frames(), app.device->latency() * 1000 / r, app.engine->stats.latency * 1000 / r); quiet(b); }
  else if (testRun()) quiet("The audio device stays closed during test runs."); quiet(("The session's sample rate is " + rateText(rate) + ". The device follows it whenever a session is opened.").c_str());
}
static void lookPage(App& app) {
  title("Appearance"); auto& s = app.settings; bool ch = false; std::string t = s["theme"].s("dark");
  label("Theme"); if (ImGui::RadioButton("Dark", t != "light")) { s.set("theme", "dark"); ch = true; } ImGui::SameLine(); if (ImGui::RadioButton("Light", t == "light")) { s.set("theme", "light"); ch = true; }
  bool hi = s["contrast"].b(); label("High contrast"); if (ImGui::Checkbox("Stronger text and borders", &hi)) { s.set("contrast", hi); ch = true; }
  int m = int(s["meterColours"].i(0)); const char* mc[] = {"Green, yellow, red", "Blue, yellow, orange (colour-blind safe)", "Greys"}; label("Meter colours"); if (ImGui::Combo("##mc", &m, mc, 3)) { s.set("meterColours", m); ch = true; }
  float sc = s["uiScale"].f(1); char b[16]; snprintf(b, sizeof b, "%.0f %%", double(sc * 100)); label("Interface scale"); if (ImGui::BeginCombo("##scale", b)) { for (int k : {75, 90, 100, 110, 125, 150, 175, 200}) { snprintf(b, sizeof b, "%d %%", k); if (ImGui::Selectable(b, std::lround(sc * 100) == k)) { s.set("uiScale", k / 100.0); ch = true; } } ImGui::EndCombo(); }
  bool tt = s["tooltips"].b(true); label("Tooltips"); if (ImGui::Checkbox("Show names and shortcuts under the mouse", &tt)) { s.set("tooltips", tt); ch = true; } if (ch) { applyTheme(app); app.saveSettings(); }
}
static void mixPage(App& app) {
  title("Mixing"); auto& se = app.doc.s(); float law = float(se.extra["panLaw"].d(-3)); label("Pan law", "How much a mono track drops in the middle, so it keeps the same loudness as it moves across. Saved with the session."); char b[32]; auto nm = [&](float v) { snprintf(b, sizeof b, v == 0 ? "0 dB" : "%.1f dB", double(v)); return b; };
  if (ImGui::BeginCombo("##law", nm(law))) { for (float v : {0.f, -2.5f, -3.f, -4.5f, -6.f}) if (ImGui::Selectable(nm(v), v == law)) app.doc.edit("Pan law", [&](Session& s) { s.extra.set("panLaw", double(v)); return true; }); ImGui::EndCombo(); }
  bool dc = !se.extra["noDelayComp"].b(); label("Delay compensation", "Lines tracks up again when effects need time to look ahead. Leave it on unless you are chasing the lowest delay while recording."); if (ImGui::Checkbox("Keep all tracks in time", &dc)) app.doc.edit("Delay compensation", [&](Session& s) { s.extra.set("noDelayComp", !dc); return true; });
  int k = int(app.settings["meterKind"].i()); label("Meters"); if (ImGui::BeginCombo("##mk", meterName(MeterKind(std::clamp(k, 0, 5))))) { for (int q = 0; q < 6; ++q) if (ImGui::Selectable(meterName(MeterKind(q)), q == k)) app.settings.set("meterKind", q); ImGui::EndCombo(); }
}

// ---- Shortcuts
static std::map<std::string, std::string> g_defaults, g_held; static std::string g_catch;
static std::string tidyKeys(const std::string& k) { // the same keys always spell the same way
  bool c = false, s = false, a = false; std::string key, p; for (size_t i = 0; i <= k.size(); ++i) if (i == k.size() || (k[i] == '+' && !p.empty())) { if (p == "Ctrl") c = true; else if (p == "Shift") s = true; else if (p == "Alt") a = true; else key = p; p.clear(); } else p += k[i];
  return key.empty() ? "" : std::string(c ? "Ctrl+" : "") + (s ? "Shift+" : "") + (a ? "Alt+" : "") + key;
}
static void applyKeys(App& app) { auto& o = app.settings["keys"]; for (auto& c : app.commands) { auto d = g_defaults.find(c.id); if (d == g_defaults.end()) d = g_defaults.emplace(c.id, c.keys).first; c.keys = o[c.id].isStr() ? o[c.id].s() : d->second; } }
static void setKeys(App& app, const std::string& id, const std::string& k) { Json o = app.settings["keys"].isObj() ? app.settings["keys"] : Json::object(); if (k == g_defaults[id]) { Json n = Json::object(); for (auto& [a, b] : o.obj()) if (a != id) n.set(a, b); o = n; } else o.set(id, k); app.settings.set("keys", o); applyKeys(app); app.saveSettings(); }
static void letKeysGo(App& app) { for (auto& c : app.commands) if (auto h = g_held.find(c.id); h != g_held.end()) c.keys = h->second; g_held.clear(); g_catch.clear(); }
static void keysPage(App& app) {
  title("Shortcuts"); static char find[64] = ""; static bool clashOnly = false; std::multimap<std::string, std::string> by; auto keysOf = [&](const Command& c) { auto h = g_held.find(c.id); return h != g_held.end() ? h->second : c.keys; };
  for (auto& c : app.commands) if (auto k = tidyKeys(keysOf(c)); !k.empty()) by.emplace(k, c.id); int clashes = 0; for (auto i = by.begin(); i != by.end(); i = by.upper_bound(i->first)) clashes += by.count(i->first) > 1;
  ImGui::SetNextItemWidth(px(240)); ImGui::InputTextWithHint("##find", "Search by name or keys", find, sizeof find); ImGui::SameLine(); ImGui::BeginDisabled(!clashes); ImGui::Checkbox(clashes ? (std::to_string(clashes) + (clashes == 1 ? " conflict" : " conflicts")).c_str() : "No conflicts", &clashOnly); ImGui::EndDisabled(); if (!clashes) clashOnly = false;
  ImGui::SameLine(); if (ImGui::Button("Sets")) ImGui::OpenPopup("sets");
  if (ImGui::BeginPopup("sets")) {
    if (ImGui::MenuItem("Pro Tools-style (standard)")) { app.settings.set("keys", Json::object()); applyKeys(app); app.saveSettings(); }
    for (auto& [n, v] : app.settings["keySets"].obj()) if (ImGui::MenuItem(n.c_str())) { app.settings.set("keys", v); applyKeys(app); app.saveSettings(); break; }
    ImGui::Separator(); static char nm[48] = ""; ImGui::SetNextItemWidth(px(170)); ImGui::InputTextWithHint("##n", "Name for this set", nm, sizeof nm); ImGui::SameLine(); if (ImGui::Button("Save") && nm[0]) { Json a = app.settings["keySets"].isObj() ? app.settings["keySets"] : Json::object(); a.set(nm, app.settings["keys"].isObj() ? app.settings["keys"] : Json::object()); app.settings.set("keySets", a); app.saveSettings(); nm[0] = 0; ImGui::CloseCurrentPopup(); } ImGui::EndPopup();
  }
  if (!g_catch.empty()) { // waiting for keys
    auto& io = ImGui::GetIO(); if (ImGui::IsKeyPressed(ImGuiKey_Escape)) letKeysGo(app); else for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_GamepadStart; ++k) { if ((k >= ImGuiKey_LeftCtrl && k <= ImGuiKey_RightSuper) || !ImGui::IsKeyPressed(ImGuiKey(k), false)) continue; std::string id = g_catch, n = std::string(io.KeyCtrl ? "Ctrl+" : "") + (io.KeyShift ? "Shift+" : "") + (io.KeyAlt ? "Alt+" : "") + ImGui::GetKeyName(ImGuiKey(k)); letKeysGo(app); setKeys(app, id, n); break; }
  }
  auto low = [](std::string x) { for (auto& c : x) c = char(tolower(static_cast<unsigned char>(c))); return x; }; std::string q = low(find);
  if (ImGui::BeginTable("keys", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH, {0, 0})) {
    ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableSetupColumn("Command"); ImGui::TableSetupColumn("Menu", ImGuiTableColumnFlags_WidthFixed, px(130)); ImGui::TableSetupColumn("Keys", ImGuiTableColumnFlags_WidthFixed, px(210)); ImGui::TableHeadersRow();
    for (auto& c : app.commands) {
      if (c.menu.empty() && c.keys.empty()) continue; std::string k = tidyKeys(keysOf(c)); bool clash = !k.empty() && by.count(k) > 1; if (clashOnly && !clash) continue; if (!q.empty() && low(c.name + " " + k + " " + c.menu).find(q) == std::string::npos) continue;
      ImGui::PushID(c.id.c_str()); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(c.name.c_str()); ImGui::TableNextColumn(); ImGui::TextDisabled("%s", c.menu.c_str()); ImGui::TableNextColumn();
      if (g_catch == c.id) { ImGui::PushStyleColor(ImGuiCol_Text, theme().accent); ImGui::TextUnformatted("Press keys, or Esc"); ImGui::PopStyleColor(); }
      else { if (clash) ImGui::PushStyleColor(ImGuiCol_Text, theme().red); if (ImGui::Button(k.empty() ? "Set" : k.c_str(), {px(130), 0})) { letKeysGo(app); g_catch = c.id; for (auto& x : app.commands) { g_held[x.id] = x.keys; x.keys.clear(); } } if (clash) { ImGui::PopStyleColor(); if (ImGui::IsItemHovered() && ImGui::BeginTooltip()) { ImGui::TextUnformatted("Also used by:"); auto r = by.equal_range(k); for (auto i = r.first; i != r.second; ++i) if (i->second != c.id) if (auto* o = app.command(i->second)) ImGui::BulletText("%s", o->name.c_str()); ImGui::EndTooltip(); } }
        if (!k.empty()) { ImGui::SameLine(); if (ImGui::SmallButton("Clear")) setKeys(app, c.id, ""); } if (app.settings["keys"][c.id].isStr()) { ImGui::SameLine(); if (ImGui::SmallButton("Reset")) setKeys(app, c.id, g_defaults[c.id]); } }
      ImGui::PopID();
    }
    ImGui::EndTable();
  }
}

// ---- Window layouts
static std::string g_wantLayout; static ImGuiDockNode* rootNode() { for (const char* n : {"Transport", "Mix", "Edit"}) if (auto* w = ImGui::FindWindowByName(n); w && w->DockNode) return ImGui::DockNodeGetRootNode(w->DockNode); return nullptr; }
static ImGuiDockNode* centre() { auto* r = rootNode(); return r ? r->CentralNode : nullptr; }
static void saveLayout(App& app, const std::string& name) { size_t n = 0; const char* ini = ImGui::SaveIniSettingsToMemory(&n); Json open = Json::array(); for (auto& p : app.panels) if (p.open) open.push(p.id); Json a = app.settings["layouts"].isObj() ? app.settings["layouts"] : Json::object(); a.set(name, Json::object().set("ini", std::string(ini, n)).set("open", open)); app.settings.set("layouts", a); app.saveSettings(); }
static void standardLayout(App& app, const std::string& kind) { // built from scratch, so it always works
  auto* r = rootNode(); if (!r) return; ImGuiID dock = r->ID; ImVec2 size = r->Size; ImGui::DockBuilderRemoveNodeChildNodes(dock); ImGui::DockBuilderSetNodeSize(dock, size); ImGuiID mid = dock, l = 0, ri = 0, b = 0, t = 0; bool one = kind == "Edit window" || kind == "Mix window";
  ImGui::DockBuilderSplitNode(mid, ImGuiDir_Up, .075f, &t, &mid); if (!one) { ImGui::DockBuilderSplitNode(mid, ImGuiDir_Left, .16f, &l, &mid); ImGui::DockBuilderSplitNode(mid, ImGuiDir_Right, .22f, &ri, &mid); ImGui::DockBuilderSplitNode(mid, ImGuiDir_Down, kind == "Tall mixer" ? .62f : .36f, &b, &mid); }
  for (auto& p : app.panels) { ImGuiID to = p.dock == "center" ? mid : p.dock == "left" ? l : p.dock == "right" ? ri : p.dock == "bottom" ? (b ? b : mid) : p.dock == "top" ? t : 0; if (to) ImGui::DockBuilderDockWindow(p.title.c_str(), to); if (one && (p.dock == "left" || p.dock == "right")) p.open = false; }
  ImGui::DockBuilderFinish(dock); for (const char* id : {"transport", "mix", "edit"}) if (auto* p = app.panel(id)) p->open = true; if (kind == "Mix window") app.show("mix"); else app.show("edit");
}
static void useLayout(App& app) { if (g_wantLayout.empty()) return; std::string n = g_wantLayout; g_wantLayout.clear(); if (n[0] == '*') return standardLayout(app, n.substr(1)); const Json& l = app.settings["layouts"][n]; if (!l.isObj()) return; std::string ini = l["ini"].s(); ImGui::LoadIniSettingsFromMemory(ini.c_str(), ini.size()); for (auto& p : app.panels) p.open = false; for (auto& o : l["open"].arr()) if (auto* p = app.panel(o.s())) p->open = true; }
static void windowsPage(App& app) {
  title("Window layouts"); quiet("Arrange the windows, then save the arrangement under a name."); static char nm[48] = ""; ImGui::SetNextItemWidth(px(240)); ImGui::InputTextWithHint("##n", "Name", nm, sizeof nm); ImGui::SameLine(); ImGui::BeginDisabled(!nm[0]); if (ImGui::Button("Save this layout")) { saveLayout(app, nm); nm[0] = 0; } ImGui::EndDisabled(); ImGui::Dummy({0, px(6)});
  for (const char* k : {"Edit and mix", "Tall mixer", "Edit window", "Mix window"}) { ImGui::PushID(k); if (ImGui::Button("Use")) g_wantLayout = std::string("*") + k; ImGui::SameLine(); ImGui::TextUnformatted(k); ImGui::PopID(); }
  std::string gone; for (auto& [n, v] : app.settings["layouts"].obj()) { ImGui::PushID(n.c_str()); if (ImGui::Button("Use")) g_wantLayout = n; ImGui::SameLine(); ImGui::TextUnformatted(n.c_str()); ImGui::SameLine(px(320)); if (ImGui::SmallButton("Save over")) { saveLayout(app, n); ImGui::PopID(); break; } ImGui::SameLine(); if (ImGui::SmallButton("Delete")) gone = n; ImGui::PopID(); }
  if (!gone.empty()) { Json a = Json::object(); for (auto& [n, v] : app.settings["layouts"].obj()) if (n != gone) a.set(n, v); app.settings.set("layouts", a); app.saveSettings(); }
}
static void draw(App& app) {
  if (!g_open) { if (!g_catch.empty()) letKeysGo(app); return; } auto* vp = ImGui::GetMainViewport(); ImGui::SetNextWindowSize({std::min(px(860), vp->WorkSize.x - 40), std::min(px(580), vp->WorkSize.y - 60)}, ImGuiCond_Appearing); ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
  if (ImGui::Begin("Settings", &g_open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) {
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(.06f, .5f)); ImGui::BeginChild("nav", {px(150), 0}, ImGuiChildFlags_None); for (const char* p : {"Audio", "Appearance", "Mixing", "Shortcuts", "Windows"}) if (ImGui::Selectable(p, g_page == p, 0, {0, px(24)})) { if (g_page == "Shortcuts") letKeysGo(app); g_page = p; } ImGui::EndChild(); ImGui::PopStyleVar(); ImGui::SameLine(0, px(16));
    ImGui::BeginChild("page"); if (g_page == "Audio") audioPage(app); else if (g_page == "Appearance") lookPage(app); else if (g_page == "Mixing") mixPage(app); else if (g_page == "Shortcuts") keysPage(app); else windowsPage(app); ImGui::EndChild();
  }
  ImGui::End();
}
REGISTER_FEATURE(settingsFeature) {
  app.perFrame.push_back([&app] { static bool first = true; if (first) { first = false; applyTheme(app); applyKeys(app); g_triedRate = app.doc.s().rate; g_why = app.settings["deviceError"].s(); } useLayout(app); watchRate(app); }); app.overlays.push_back([&app] { draw(app); });
  app.add(Command{"settings.open", "Settings...", "Options", "Ctrl+Comma", [&app] { openSettings(app); }, {}, {}}); for (const char* p : {"Audio", "Appearance", "Mixing", "Shortcuts", "Windows"}) app.add(Command{std::string("settings.") + p, std::string("Settings: ") + p, "", "", [&app, p] { openSettings(app, p); }, {}, {}});
  app.add(Command{"settings.theme", "Switch between dark and light", "View", "", [&app] { app.settings.set("theme", theme().dark ? "light" : "dark"); applyTheme(app); app.saveSettings(); }, {}, {}});
  app.add(Command{"settings.tooltips", "Tooltips", "View", "", [&app] { app.settings.set("tooltips", !app.settings["tooltips"].b(true)); }, {}, [&app] { return app.settings["tooltips"].b(true); }});
  app.add(Command{"settings.windowsSound", "Windows sound settings", "Options", "", [] { (void)system("start ms-settings:sound"); }, {}, {}});
  for (const char* k : {"Edit and mix", "Tall mixer", "Edit window", "Mix window"}) app.add(Command{std::string("layout.") + k, std::string("Layout: ") + k, "Window/Layouts", "", [k] { g_wantLayout = std::string("*") + k; }, {}, {}});
  app.add(Command{"window.switch", "Switch between Edit and Mix", "Window", "Ctrl+Equal", [&app] { // Mix joins Edit as a full-size tab, then each press flips between them
    auto* c = centre(); auto *m = ImGui::FindWindowByName("Mix"), *e = ImGui::FindWindowByName("Edit"); auto* mp = app.panel("mix"); if (!c || !mp) return; bool front = m && m->DockNode == c && c->SelectedTabId == m->TabId && mp->open; if (front && e) { app.show("edit"); return; } if (!m || m->DockNode != c) ImGui::DockBuilderDockWindow("Mix", c->ID); app.show("mix"); }, {}, {}});
}
} // namespace daw
