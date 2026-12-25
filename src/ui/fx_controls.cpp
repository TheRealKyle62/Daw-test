// Knobs, switches and lists for one effect window, and the automatic page made from ParamInfo.
#include "ui/fx.h"
#include "ui/fx_draw.h"
#include "imgui_internal.h"
#include <map>
namespace daw::fx {
std::vector<TouchFn>& onTouch() { static std::vector<TouchFn> v; return v; }
std::vector<MenuFn>& paramMenus() { static std::vector<MenuFn> v; return v; }
namespace {
struct Drag { Id insert = 0; int param = -1; float pos = 0; bool down = false; } g_drag;       // the parameter being held
struct Typing { Id insert = 0; int param = -1; char text[64]{}; bool focus = false; } g_type;  // the value being typed
bool typing(const View& v, int p) { return g_type.insert == v.insert && g_type.param == p; }
void beginTyping(View& v, int p) { g_type = {v.insert, p, {}, true}; snprintf(g_type.text, sizeof g_type.text, "%s", paramText((*v.info).params[size_t(p)], v.stored(p), false).c_str()); }
void typeBox(View& v, int p, ImVec2 at, float w) {
  ImGui::SetCursorScreenPos(at); ImGui::SetNextItemWidth(w); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4 * v.scale, 1 * v.scale)); if (g_type.focus) ImGui::SetKeyboardFocusHere();
  bool enter = ImGui::InputText("##type", g_type.text, sizeof g_type.text, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll); ImGui::PopStyleVar(); bool left = !g_type.focus && ImGui::IsItemDeactivated(); g_type.focus = false;
  if (enter || (left && !ImGui::IsKeyPressed(ImGuiKey_Escape))) { float x; if (parseParam(v.info->params[size_t(p)], g_type.text, x)) { if (x != v.stored(p)) { v.set(p, x); v.release(); } } else v.app.toast("\"" + std::string(g_type.text) + "\" is not a value for " + v.info->params[size_t(p)].name + ".", true); }
  if (enter || left) g_type = {};
}
// Mouse and keyboard behaviour shared by knobs and draggable numbers. Call straight after the item.
bool behave(View& v, int p) {
  auto& pi = v.info->params[size_t(p)]; auto& io = ImGui::GetIO(); bool changed = false;
  if (ImGui::IsItemActivated()) {
    if (!ImGui::IsMouseDown(0) || ImGui::IsMouseDoubleClicked(0)) beginTyping(v, p); // Enter or space on a focused control types too
    else if (io.KeyAlt) { v.set(p, pi.def); v.release(); changed = true; } else { g_drag = {v.insert, p, paramToKnob(pi, v.get(p)), true}; if (const Session& s = v.app.doc.s(); s.track(v.track)) for (auto& f : onTouch()) f(v.app, v.track, insertTarget(v.insert, pi.id), v.get(p), Touch::Down); }
  }
  if (g_drag.down && g_drag.insert == v.insert && g_drag.param == p) {
    if (ImGui::IsItemActive() && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) { g_drag.pos = std::clamp(g_drag.pos + (io.MouseDelta.x - io.MouseDelta.y) / v.scale / (io.KeyShift ? 2000.f : 200.f), 0.f, 1.f); float x = knobToParam(pi, g_drag.pos); if (x != v.stored(p)) { v.set(p, x); changed = true; } }
    if (!ImGui::IsItemActive()) { g_drag = {}; v.release(); for (auto& f : onTouch()) f(v.app, v.track, insertTarget(v.insert, pi.id), v.stored(p), Touch::Up); }
  }
  if (ImGui::IsItemHovered()) { ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY); if (io.MouseWheel != 0) { v.set(p, stepParam(pi, v.stored(p), io.MouseWheel > 0 ? 1 : -1, io.KeyShift)); changed = true; } if (!ImGui::IsItemActive()) ImGui::SetItemTooltip("%s: %s\nDefault %s%s", pi.name.c_str(), paramText(pi, v.get(p)).c_str(), paramText(pi, pi.def).c_str(), v.automated(p) ? "\nMoved by automation" : ""); }
  v.paramMenu(p); return changed;
}
void centred(const char* t, float x, float w, float y, ImU32 c, float size, ImFont* f = nullptr) { // shortened with ".." when it does not fit
  if (!f) f = ImGui::GetFont(); std::string s = t; ImVec2 z = f->CalcTextSizeA(size, 1e9f, 0, t); while (z.x > w && s.size() > 3) { s = s.substr(0, s.size() - (s.ends_with("..") ? 3 : 1)) + ".."; z = f->CalcTextSizeA(size, 1e9f, 0, s.c_str()); } ImGui::GetWindowDrawList()->AddText(f, size, {std::round(x + (w - z.x) / 2), y}, c, s.c_str());
}
constexpr float kCell = 78, kRow = 88, kSmall = 44; // widths and heights at 100%
}
int View::find(const char* id) const { for (size_t k = 0; info && k < info->params.size(); ++k) if (info->params[k].id == id) return int(k); return -1; }
float View::stored(int p) const { auto f = findInsert(app.doc.s(), insert); auto& pi = info->params[size_t(p)]; return f ? insertValue(*f.ins, pi) : pi.def; }
float View::get(int p) const { return proc ? proc->get(p) : stored(p); }
bool View::automated(int p) const { auto* t = app.doc.s().track(track); if (!t || t->autoMode == AutoMode::Off) return false; auto* l = t->lane(insertTarget(insert, info->params[size_t(p)].id)); return l && l->on && !l->pts.empty(); }
void View::set(int p, float v) {
  auto& pi = info->params[size_t(p)]; v = std::clamp(v, pi.min, pi.max); if (proc) proc->set(p, v); // heard at once; the edit below makes it stay
  app.doc.edit("Change " + pi.name, [&](Session& s) { auto* i = editInsert(s, insert); if (!i) return false; i->params[pi.id] = v; return true; }, "fx:" + insertTarget(insert, pi.id)); for (auto& f : onTouch()) f(app, track, insertTarget(insert, pi.id), v, Touch::Move);
}
void View::release() { app.doc.endMerge(); }
void View::setState(const std::string& name, const Json& j, const std::string& key) { app.doc.edit(name, [&](Session& s) { auto* i = editInsert(s, insert); if (!i) return false; i->state = j; return true; }, key); }
Json View::state() const { auto f = findInsert(app.doc.s(), insert); return f ? f.ins->state : Json(); }
void View::paramMenu(int p) {
  auto& pi = info->params[size_t(p)]; if (!ImGui::BeginPopupContextItem(("##m" + pi.id).c_str())) return;
  ImGui::TextDisabled("%s", pi.name.c_str()); ImGui::Separator(); if (pi.scale != Scale::Toggle && pi.scale != Scale::Choice && ImGui::MenuItem("Type a value")) beginTyping(*this, p); if (ImGui::MenuItem(("Back to " + paramText(pi, pi.def)).c_str())) { set(p, pi.def); release(); }
  if (ImGui::MenuItem("Copy value")) ImGui::SetClipboardText(paramText(pi, get(p)).c_str()); { float x; auto* c = ImGui::GetClipboardText(); if (ImGui::MenuItem("Paste value", nullptr, false, c && parseParam(pi, c, x))) { set(p, x); release(); } }
  auto* t = app.doc.s().track(track); const std::string target = insertTarget(insert, pi.id); auto* l = t ? t->lane(target) : nullptr; bool shown = l && l->show;
  if (t && ImGui::MenuItem("Show automation lane", nullptr, shown)) app.doc.edit(shown ? "Hide automation lane" : "Show automation lane", [&](Session& s) { auto* e = s.edit(track); if (!e) return false; if (auto* k = e->lane(target)) k->show = !shown; else { AutoLane n; n.target = target; n.show = true; e->autos.push_back(n); } return true; });
  if (!paramMenus().empty()) { ImGui::Separator(); for (auto& f : paramMenus()) f(app, track, insert, pi); } ImGui::EndPopup();
}
bool View::knob(int p, float size) {
  auto& pi = info->params[size_t(p)]; Ink k; ImGui::PushID(p); const float s = scale, d = size * s, w = std::max(kCell * s, d); ImVec2 o = ImGui::GetCursorScreenPos(); auto* dl = ImGui::GetWindowDrawList(); const float fs = 12.5f * s;
  centred(pi.name.c_str(), o.x, w, o.y, u32(k.dim), fs); ImVec2 c{o.x + w / 2, o.y + 18 * s + d / 2}; ImGui::SetCursorScreenPos({o.x + (w - d) / 2 - 6 * s, o.y + 15 * s}); ImGui::InvisibleButton("k", {d + 12 * s, d + 4 * s}); bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive(), ch = behave(*this, p), foc = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
  float v = get(p), n = paramToKnob(pi, v), z = pi.min < 0 && pi.max > 0 ? paramToKnob(pi, 0) : 0; const float a0 = 2.356f, sweep = 4.712f, r = d / 2 - 2 * s; bool au = automated(p); ImVec4 arc = au ? k.good : k.accent;
  dl->PathArcTo(c, r, a0, a0 + sweep, 40); dl->PathStroke(u32(k.line), 0, 3.5f * s); if (std::fabs(n - z) > .002f) { dl->PathArcTo(c, r, a0 + sweep * std::min(n, z), a0 + sweep * std::max(n, z), 40); dl->PathStroke(u32(arc), 0, 3.5f * s); }
  dl->AddCircleFilled(c, r - 5 * s, u32(hot ? blend(k.field, k.text, .12f) : k.field), 32); dl->AddCircle(c, r - 5 * s, u32(foc ? k.accent : k.line), 32, foc ? 2 * s : 1); float an = a0 + sweep * n; ImVec2 u{std::cos(an), std::sin(an)}; dl->AddLine({c.x + u.x * (r - 14 * s), c.y + u.y * (r - 14 * s)}, {c.x + u.x * (r - 7 * s), c.y + u.y * (r - 7 * s)}, u32(k.text), 2.2f * s);
  const float y = o.y + 20 * s + d; if (typing(*this, p)) typeBox(*this, p, {o.x + 4 * s, y - 2 * s}, w - 8 * s);
  else { centred(paramText(pi, v).c_str(), o.x, w, y, u32(hot ? k.accent : k.text), fs); ImGui::SetCursorScreenPos({o.x, y - 1 * s}); ImGui::InvisibleButton("v", {w, 17 * s}); if (ImGui::IsItemClicked()) beginTyping(*this, p); if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_TextInput); paramMenu(p); }
  ImGui::SetCursorScreenPos(o); ImGui::Dummy({w, 38 * s + d}); ImGui::PopID(); return ch;
}
bool View::toggle(int p, float width) {
  auto& pi = info->params[size_t(p)]; Ink k; ImGui::PushID(p); const float s = scale, w = width > 0 ? width : std::max(60 * s, ImGui::CalcTextSize(pi.name.c_str()).x * .87f + 34 * s), h = 26 * s; ImVec2 o = ImGui::GetCursorScreenPos(); bool on = get(p) >= .5f, ch = ImGui::InvisibleButton("t", {w, h}); bool hot = ImGui::IsItemHovered(); auto* dl = ImGui::GetWindowDrawList();
  if (ch) { set(p, stored(p) >= .5f ? 0.f : 1.f); release(); } if (hot) ImGui::SetItemTooltip("%s: %s%s", pi.name.c_str(), on ? "on" : "off", automated(p) ? "\nMoved by automation" : ""); paramMenu(p); bool foc = ImGui::IsItemFocused() && ImGui::GetIO().NavVisible;
  dl->AddRectFilled(o, {o.x + w, o.y + h}, u32(on ? blend(k.field, k.accent, .22f) : hot ? blend(k.field, k.text, .08f) : k.field), 5 * s); dl->AddRect(o, {o.x + w, o.y + h}, u32(on || foc ? k.accent : k.line, on && !foc ? .7f : 1), 5 * s); dl->AddCircleFilled({o.x + 12 * s, o.y + h / 2}, 3.5f * s, u32(on ? (automated(p) ? k.good : k.accent) : k.dim, on ? 1 : .5f)); centred(pi.name.c_str(), o.x + 20 * s, w - 26 * s, o.y + (h - 13 * s) / 2, u32(on ? k.text : k.dim), 13 * s); ImGui::PopID(); return ch;
}
bool View::choice(int p, float width) {
  auto& pi = info->params[size_t(p)]; Ink k; ImGui::PushID(p); const float s = scale; float w = width; if (w <= 0) { for (auto& c : pi.choices) w = std::max(w, ImGui::CalcTextSize(c.c_str()).x); w = std::clamp(w + 40 * s, 78 * s, 190 * s); } ImVec2 o = ImGui::GetCursorScreenPos(); centred(pi.name.c_str(), o.x, w, o.y, u32(k.dim), 12.5f * s);
  ImGui::SetCursorScreenPos({o.x, o.y + 16 * s}); ImGui::SetNextItemWidth(w); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8 * s, 4 * s)); bool ch = false; int cur = int(get(p) + .5f);
  if (ImGui::BeginCombo("##c", paramText(pi, float(cur)).c_str(), ImGuiComboFlags_HeightLarge)) { for (int i = 0; i < int(pi.choices.size()); ++i) if (ImGui::Selectable(pi.choices[size_t(i)].c_str(), i == cur)) { set(p, float(i)); release(); ch = true; } ImGui::EndCombo(); }
  ImGui::PopStyleVar(); if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0) { ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY); set(p, stepParam(pi, stored(p), ImGui::GetIO().MouseWheel > 0 ? -1 : 1, false)); release(); ch = true; } paramMenu(p); ImGui::SetCursorScreenPos(o); ImGui::Dummy({w, kSmall * s}); ImGui::PopID(); return ch;
}
bool View::value(int p, float width) {
  auto& pi = info->params[size_t(p)]; Ink k; ImGui::PushID(p); const float s = scale, w = width > 0 ? width : 70 * s, h = 22 * s; ImVec2 o = ImGui::GetCursorScreenPos(); bool ch = false; if (typing(*this, p)) { typeBox(*this, p, {o.x, o.y + 1 * s}, w); ImGui::SetCursorScreenPos(o); ImGui::Dummy({w, h}); ImGui::PopID(); return false; }
  ImGui::InvisibleButton("n", {w, h}); bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive(); ch = behave(*this, p); auto* dl = ImGui::GetWindowDrawList(); dl->AddRectFilled(o, {o.x + w, o.y + h}, u32(hot ? blend(k.field, k.text, .08f) : k.field), 4 * s); centred(paramText(pi, get(p)).c_str(), o.x + 3 * s, w - 6 * s, o.y + (h - 13 * s) / 2, u32(automated(p) ? k.good : k.text), 13 * s); ImGui::PopID(); return ch;
}

// ---- the automatic page
namespace {
struct Item { int p; float w, h; }; struct Column { std::vector<Item> it; float w = 0, h = 0; }; struct Group { std::string name; std::vector<Column> col; float w = 0; };
bool isKnob(const ParamInfo& p) { return p.scale != Scale::Toggle && p.scale != Scale::Choice; }
std::vector<Group> groups(const View& v, const std::vector<std::string>& skip) { // small items stack, two or three to a column
  std::vector<Group> g; const float s = v.scale;
  for (size_t k = 0; k < v.info->params.size(); ++k) {
    auto& p = v.info->params[k]; if (std::find(skip.begin(), skip.end(), p.id) != skip.end()) continue; auto f = std::find_if(g.begin(), g.end(), [&](auto& x) { return x.name == p.section; }); if (f == g.end()) { g.push_back({p.section, {}, 0}); f = g.end() - 1; }
    int run = 0; { size_t q = k; while (q > 0 && v.info->params[q - 1].section == p.section && !isKnob(v.info->params[q - 1])) --q; while (q < v.info->params.size() && v.info->params[q].section == p.section && !isKnob(v.info->params[q])) { ++run; ++q; } } // four in a row look better as two and two
    auto& c = f->col; Item it{int(k), kCell * s, kRow * s}; if (!isKnob(p)) { float w = 0; if (p.scale == Scale::Toggle) w = std::max(60 * s, ImGui::CalcTextSize(p.name.c_str()).x * .87f + 34 * s); else { for (auto& t : p.choices) w = std::max(w, ImGui::CalcTextSize(t.c_str()).x); w = std::clamp(w + 40 * s, 78 * s, 190 * s); } it.w = w; it.h = (p.scale == Scale::Toggle ? 30 : kSmall) * s; }
    if (!isKnob(p) && !c.empty() && !isKnob(v.info->params[size_t(c.back().it[0].p)]) && c.back().h + it.h <= (kRow + 4) * s && !(run == 4 && c.back().it.size() == 2)) { c.back().it.push_back(it); c.back().h += it.h; c.back().w = std::max(c.back().w, it.w); } else c.push_back({{it}, it.w, it.h});
  }
  for (auto& x : g) { x.w = 0; for (auto& c : x.col) x.w += c.w + 10 * s; x.w += 14 * s; } return g;
}
float lay(View& v, float width, const std::vector<std::string>& skip, bool draw) { // returns the height used
  const float s = v.scale, gap = 8 * s, inX = 12 * s, pad = 10 * s; auto g = groups(v, skip); Ink k; auto* dl = ImGui::GetWindowDrawList(); ImVec2 o = draw ? ImGui::GetCursorScreenPos() : ImVec2(); float y = 0;
  for (size_t i = 0; i < g.size();) {
    float used = 0; size_t e = i; while (e < g.size() && (e == i || used + gap + g[e].w <= width)) { used += (e == i ? 0 : gap) + g[e].w; ++e; } float spare = std::max(0.f, width - used); if (e == g.size() && i > 0) spare = std::min(spare, used * .35f); float x = 0, tall = 0;
    struct Placed { Group* g; float x, w; std::vector<std::vector<Column*>> rows; float head; }; std::vector<Placed> ps;
    for (size_t q = i; q < e; ++q) { Placed p{&g[q], x, std::min(width, g[q].w + spare * g[q].w / used), {}, g[q].name.empty() ? 0 : 20 * s}; float rw = 0; p.rows.emplace_back(); for (auto& c : g[q].col) { if (rw + c.w > p.w - 2 * inX && rw > 0) { p.rows.emplace_back(); rw = 0; } p.rows.back().push_back(&c); rw += c.w + 10 * s; } tall = std::max(tall, p.head + 2 * pad + float(p.rows.size()) * kRow * s + float(p.rows.size() - 1) * 6 * s); x += p.w + gap; ps.push_back(std::move(p)); }
    if (draw) for (auto& p : ps) {
      ImVec2 a{o.x + p.x, o.y + y}, b{a.x + p.w, a.y + tall}; dl->AddRectFilled(a, b, u32(blend(ImGui::GetStyle().Colors[ImGuiCol_WindowBg], k.text, .035f)), 6 * s); dl->AddRect(a, b, u32(k.line, .8f), 6 * s); if (p.head > 0) smallText(p.g->name.c_str(), {a.x + inX, a.y + 7 * s}, u32(k.dim), 12.5f * s); float ry = a.y + p.head + pad;
      for (auto& r : p.rows) { float t = 0; for (auto* c : r) t += c->w; float space = std::min((p.w - 2 * inX - t) / std::max(1.f, float(r.size())), 36 * s), cx = a.x + (p.w - t - space * float(r.size() - 1)) / 2; for (auto* c : r) { float iy = ry + (kRow * s - c->h) / 2; for (auto& it : c->it) { ImGui::SetCursorScreenPos({cx, iy}); auto& pi = v.info->params[size_t(it.p)]; if (pi.scale == Scale::Toggle) v.toggle(it.p, c->w); else if (pi.scale == Scale::Choice) v.choice(it.p, c->w); else v.knob(it.p); iy += it.h; } cx += c->w + space; } ry += (kRow + 6) * s; }
    }
    y += tall + gap; i = e;
  }
  if (draw) { ImGui::SetCursorScreenPos({o.x, o.y}); ImGui::Dummy({width, std::max(1.f, y - gap)}); } return std::max(0.f, y - gap);
}
}
void View::controls(float width, const std::vector<std::string>& skip) { if (info) lay(*this, width, skip, true); }
float controlsHeight(View& v, float width) { return v.info ? lay(v, width, {}, false) : 0; }
float controlsWidth(View& v) { float w = 0; for (auto& g : groups(v, {})) w += g.w + 8 * v.scale; return w; }
} // namespace daw::fx
