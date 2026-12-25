#include "core/edit_tool.h"
#include "core/tracks.h"
#include <algorithm>
#include <cmath>
namespace daw {
Json prefsToJson(const EditPrefs& p) {
  return Json::object().set("tool", int(p.tool)).set("grab", int(p.grab)).set("trim", int(p.trim)).set("pencil", int(p.pencil)).set("mode", int(p.mode)).set("relative", p.relative).set("gridLines", p.gridLines).set("magnet", p.magnet).set("link", p.link).set("autoFollows", p.autoFollows).set("tabTransients", p.tabTransients).set("gainLines", p.gainLines).set("universe", p.universe).set("focusKeys", p.focusKeys).set("scroll", int(p.scroll)).set("grid", stepToJson(p.grid)).set("nudge", stepToJson(p.nudge)).set("wave", p.wave).set("rulers", p.rulers).set("thin", p.thin).set("crossMs", p.crossMs).set("takeStars", p.takeStars);
}
EditPrefs prefsFromJson(const Json& j) {
  EditPrefs p, d; auto e = [&](const char* k, auto& v, int top) { using T = std::remove_reference_t<decltype(v)>; v = T(std::clamp<int64_t>(j[k].i(int(v)), 0, top)); }; e("tool", p.tool, 6); e("grab", p.grab, 2); e("trim", p.trim, 1); e("pencil", p.pencil, 4); e("mode", p.mode, 3); e("scroll", p.scroll, 2); auto b = [&](const char* k, bool& v) { v = j[k].b(v); }; b("relative", p.relative); b("gridLines", p.gridLines); b("magnet", p.magnet); b("link", p.link); b("autoFollows", p.autoFollows); b("tabTransients", p.tabTransients); b("gainLines", p.gainLines); b("universe", p.universe); b("focusKeys", p.focusKeys);
  p.grid = stepFromJson(j["grid"], d.grid); p.nudge = stepFromJson(j["nudge"], d.nudge); p.wave = std::clamp(j["wave"].f(1), .1f, 64.f); p.rulers = int(j["rulers"].i(p.rulers)) & 255; if (!p.rulers) p.rulers = 1; p.thin = std::clamp(j["thin"].f(d.thin), .001f, .2f); p.crossMs = int(std::clamp<int64_t>(j["crossMs"].i(10), 0, 1000)); p.takeStars = int(std::clamp<int64_t>(j["takeStars"].i(), 0, 5)); return p;
}
std::string trackView(const Track& t) { std::string v = t.extra["view"].s(); return v.empty() ? "clips" : v; }
EditLayout layoutRows(const Session& s, float u, int stars, const std::map<Id, int>& heights) {
  EditLayout l; for (int pass = 0; pass < 2; ++pass) { float y = 0; for (auto& t : s.tracks) {
      if (t->pinned != (pass == 0) || !isShown(s, *t)) continue; auto f = heights.find(t->id); std::string view = trackView(*t); EditRow r; r.track = t->id; r.depth = folderDepth(s, *t); r.pinned = pass == 0; r.y = y; r.h = float(std::clamp(f == heights.end() ? t->height : f->second, 18, 1200)) * u; if (view != "clips" && view != "takes") r.target = view; l.rows.push_back(r); y += r.h;
      if (view == "takes") for (int k = 0; k < int(t->lists.size()); ++k) if (k != t->list && t->lists[size_t(k)].rating >= stars) { EditRow q = r; q.kind = EditRow::Take; q.index = k; q.target.clear(); q.y = y; q.h = std::clamp(r.h * .7f, 30 * u, 90 * u); l.rows.push_back(q); y += q.h; }
      for (auto& a : t->autos) if (a.show) { EditRow q = r; q.kind = EditRow::Lane; q.target = a.target; q.y = y; q.h = float(std::clamp(a.height, 24, 600)) * u; l.rows.push_back(q); y += q.h; } }
    (pass ? l.total : l.pinned) = y; }
  return l;
}
float rowTop(const EditLayout& l, const EditCanvas& c, const EditRow& r) { return r.pinned ? r.y : l.pinned + r.y - c.top; }
const EditRow* rowAt(const EditLayout& l, const EditCanvas& c, float y) { for (auto& r : l.rows) { if (!r.pinned && y < l.pinned) continue; float a = rowTop(l, c, r); if (y >= a && y < a + r.h) return &r; } return nullptr; }
float curveY(const LaneInfo& l, float v, float h, float u) { float p = std::min(5 * u, h * .12f); return p + (1 - laneToY(l, v)) * (h - 2 * p); }
float curveFromY(const LaneInfo& l, float y, float h, float u) { float p = std::min(5 * u, h * .12f); return laneFromY(l, 1 - (y - p) / std::max(1.f, h - 2 * p)); }
int64_t snapFor(const EditScene& e, int64_t t, bool ctrl, Id track) {
  t = std::max<int64_t>(0, t); if ((e.p.mode == EditMode::Grid) != ctrl) return snapTo(e.s, e.p.grid, t); if (!e.p.magnet || ctrl) return t;
  int64_t best = t, reach = int64_t(6 * double(e.c.u) * e.c.spp), d = reach + 1; auto near = [&](int64_t x) { if (std::llabs(x - t) < d) { d = std::llabs(x - t); best = x; } }; near(0); near(e.cursor); for (auto& m : e.s.markers) near(m.t); for (auto& x : e.s.tracks) if (!track || x->id == track) for (auto& c : x->clips()) { near(c.start); near(c.end()); } return best;
}
// The curve a zone works on: an automation lane, or a clip's gain line moved to the timeline.
static bool curveOf(const Session& s, const Hit& h, Curve& c, LaneInfo& l) {
  auto* t = s.track(h.row.track); if (!t) return false; if (h.onGain) { auto* k = findClip(s, h.clip); if (!k) return false; l = gainInfo(); c = k->gain; for (auto& p : c) p.t += k->start; return true; }
  l = laneInfo(s, *t, h.row.target); if (auto* a = t->lane(h.row.target)) c = a->pts; return true;
}
static bool putCurve(Edit& e, const Hit& h, Curve c) {
  if (h.onGain) { const Track* t; auto* k = findClip(e.s, h.clip, &t); if (!k) return false; if (k->lock) { e.msg = "This clip is locked."; return false; } for (auto& x : e.own(t->id)->clips()) if (x.id == h.clip) { for (auto& p : c) p.t -= x.start; x.gain = c; } return true; }
  auto* t = e.own(h.row.track); if (!t) return false; auto* a = t->lane(h.row.target); if (!a) { t->autos.push_back({h.row.target, {}, true, false, 60}); a = &t->autos.back(); } a->pts = std::move(c); return true;
}
Hit hitTest(const EditScene& e, Pointer m) {
  Hit h; auto* r = rowAt(e.rows, e.c, m.y); h.t = std::max<int64_t>(0, e.c.time(m.x)); if (!r) return h; h.row = *r; float u = e.c.u, y = m.y - rowTop(e.rows, e.c, *r); auto* t = e.s.track(r->track); if (!t) return h; Tool tool = e.p.tool; bool smart = tool == Tool::Smart;
  if (tool == Tool::Zoomer) { h.zone = Zone::Zoom; return h; } if (tool == Tool::Scrub) { h.zone = Zone::Scrub; return h; }
  if (r->kind == EditRow::Take) { for (auto& c : t->lists[size_t(r->index)].clips) if (h.t >= c.start && h.t < c.end()) h.clip = c.id; h.zone = Zone::Swipe; return h; }
  auto curve = [&](bool gain) { // points and lines under the pointer
    Hit q = h; q.onGain = gain; Curve c; LaneInfo l; if (!curveOf(e.s, q, c, l) || l.name == "Missing control") return false; float best = 7 * u; for (size_t k = 0; k < c.size(); ++k) { float dx = e.c.x(c[k].t) - m.x, dy = curveY(l, c[k].v, r->h, u) - y, d = std::sqrt(dx * dx + dy * dy); if (d < best) { best = d; h.point = int(k); } } if (h.point >= 0) { h.zone = Zone::CurvePoint; h.onGain = gain; return true; }
    float now = c.empty() ? (gain ? 0 : l.now) : curveAt(c, h.t, l.now); if (std::fabs(curveY(l, now, r->h, u) - y) < 5 * u) { h.zone = m.alt && c.size() > 1 ? Zone::CurveBend : Zone::CurveLine; h.onGain = gain; return true; } return false; };
  if (!r->target.empty()) {
    if (laneInfo(e.s, *t, r->target).name == "Missing control") { h.zone = Zone::Select; return h; }
    if (tool == Tool::Pencil) { h.zone = Zone::Draw; return h; } bool in = e.sel.range() && h.t >= e.sel.a && h.t < e.sel.b && (e.sel.lanes.empty() ? e.sel.tracks.count(r->track) > 0 : e.sel.lanes.count({r->track, r->target}) > 0);
    if (tool == Tool::Trim) { h.zone = Zone::CurveTrim; return h; } if (tool != Tool::Selector && curve(false)) return h; h.point = -1; h.zone = smart && in && y < r->h * .25f ? Zone::CurveTrim : Zone::Select; return h;
  }
  auto& v = t->clips(); int at = -1; for (size_t k = 0; k < v.size(); ++k) if (h.t >= v[k].start && h.t < v[k].end()) at = int(k); // the later clip of a crossfade wins
  float reach = 5 * u; if (at < 0) for (size_t k = 0; k < v.size(); ++k) { if (e.c.x(v[k].start) - m.x < reach && e.c.x(v[k].start) > m.x && e.c.x(v[k].end()) - e.c.x(v[k].start) > 4) at = int(k); else if (m.x - e.c.x(v[k].end()) < reach && m.x >= e.c.x(v[k].end())) { at = int(k); break; } }
  if (at < 0) { h.zone = tool == Tool::Pencil || tool == Tool::Trim ? Zone::None : Zone::Select; return h; }
  auto& c = v[size_t(at)]; h.clip = c.id; float x0 = e.c.x(c.start), x1 = e.c.x(c.end()), w = x1 - x0, edge = std::min(8 * u, w / 4), corner = std::min(16 * u, r->h * .32f);
  if (tool == Tool::Selector) { h.zone = Zone::Select; return h; }
  if (tool == Tool::Pencil) { h.zone = e.p.gainLines && !c.midi ? Zone::Draw : e.c.spp <= .5 && !c.midi ? Zone::Repair : Zone::None; h.onGain = h.zone == Zone::Draw; return h; }
  if (tool == Tool::Trim) { h.zone = m.x < (x0 + x1) / 2 ? Zone::TrimL : Zone::TrimR; return h; }
  if (m.ctrl && m.alt) { h.zone = Zone::Slip; return h; }
  if (tool == Tool::Grabber) { if (e.p.gainLines && !c.midi && curve(true)) return h; h.zone = Zone::Grab; return h; }
  const Clip *prev = at ? &v[size_t(at) - 1] : nullptr, *next = size_t(at) + 1 < v.size() ? &v[size_t(at) + 1] : nullptr; bool xl = prev && crossed(*prev, c), xr = next && crossed(c, *next);
  if (xl && m.x < e.c.x(prev->end())) { float a = x0, b = e.c.x(prev->end()); h.other = prev->id; h.zone = y > r->h - corner ? Zone::Cross : b - a > 3 * edge && (m.x - a < edge || b - m.x < edge) ? Zone::Cross : Zone::CrossMove; if (y < r->h / 2 && y > corner && h.zone == Zone::CrossMove && b - a > 40 * u) h.zone = Zone::Select; return h; }
  if (w > 14 * u && !c.midi) {
    if (y > r->h - corner) { if (prev && !xl && prev->end() == c.start && !prev->midi && m.x - x0 < edge + 2 * u) { h.zone = Zone::Cross; h.other = prev->id; return h; } if (next && !xr && c.end() == next->start && !next->midi && x1 - m.x < edge + 2 * u) { h.zone = Zone::Cross; h.other = c.id; h.clip = next->id; return h; } }
    if (y < corner) { float fi = x0 + float(double(c.in.len) / e.c.spp), fo = x1 - float(double(c.out.len) / e.c.spp); if (!xl && (m.x - x0 < edge + 2 * u || (c.in.len && std::fabs(m.x - fi) < 7 * u))) { h.zone = Zone::FadeIn; return h; } if (!xr && (x1 - m.x < edge + 2 * u || (c.out.len && std::fabs(m.x - fo) < 7 * u))) { h.zone = Zone::FadeOut; return h; } }
  }
  if (w > 10 * u || m.x < x0 || m.x > x1) { if (m.x - x0 < edge) { h.zone = Zone::TrimL; return h; } if (x1 - m.x < edge) { h.zone = Zone::TrimR; return h; } }
  if (!c.midi && w > 74 * u && r->h > 48 * u && m.x > x0 + 9 * u && m.x < x0 + 27 * u && y > r->h - 19 * u) { h.zone = Zone::Gain; return h; }
  if (e.p.gainLines && !c.midi && curve(true)) return h; h.zone = y < r->h / 2 ? Zone::Select : Zone::Grab; return h;
}

static std::string db(float v) { return laneText(gainInfo(), v); }
void EditDrag::show(const EditScene& e) {
  preview = nullptr; refused.clear(); if (!op) return; auto n = std::make_shared<Session>(e.s); EditSel s = start_; Edit x{*n, s, e.p.mode, e.p.autoFollows, {}}; if (op(x)) { preview = n; sel = s; } refused = x.msg;
}
bool EditDrag::begin(const EditScene& e, const Hit& h, Pointer m, int clicks) {
  cancel(); if (!h.ok()) return false; hit = h; from = now = m; sel = start_ = e.sel; t0_ = h.t; active = true; seed_ = unsigned(h.t) * 2654435761u + 1; copy_ = m.alt; auto* t = e.s.track(h.row.track); auto* c = findClip(e.s, h.clip); LaneRef lane{h.row.track, h.row.target}; bool onLane = !h.row.target.empty();
  auto pickTrack = [&](Id id) { sel.tracks = withGroups(e.s, {id}); };
  switch (h.zone) {
  case Zone::Select: case Zone::Swipe: {
    int64_t x = snapFor(e, h.t, m.ctrl, h.row.track); if (clicks == 2 && h.zone == Zone::Select && !onLane) { if (c) { selectClips(e.s, sel, withClipGroups(e.s, {c->id})); locate = true; locateTo = sel.a; } start_ = sel; hit.zone = Zone::None; return true; }
    if (clicks >= 2) { int64_t end = 0; if (t) for (auto& k : t->clips()) end = std::max(end, k.end()); if (!onLane) pickTrack(h.row.track); else { sel.lanes = {lane}; end = std::max(end, e.s.end()); } sel.clips.clear(); if (h.zone == Zone::Swipe && c) { sel.a = c->start; sel.b = c->end(); } else { sel.a = 0; sel.b = end; hit.zone = Zone::None; } start_ = sel; locate = true; locateTo = sel.a; if (h.zone == Zone::Swipe) { moved = true; Id tr = h.row.track; int li = h.row.index; int64_t a = sel.a, b = sel.b, xf = int64_t(e.p.crossMs * e.s.rate / 1000); name = "Comp whole take"; op = [=](Edit& q) { return promote(q, tr, li, a, b, xf); }; show(e); } return true; }
    if (m.shift && e.sel.b >= e.sel.a) { anchor_ = std::llabs(x - e.sel.a) < std::llabs(x - e.sel.b) ? e.sel.b : e.sel.a; sel.tracks.insert(h.row.track); sel.tracks = withGroups(e.s, sel.tracks); if (!onLane) sel.lanes.clear(); sel.a = std::min(x, anchor_); sel.b = std::max(x, anchor_); }
    else { anchor_ = x; pickTrack(h.row.track); sel.a = sel.b = x; sel.lanes.clear(); if (onLane) sel.lanes.insert(lane); } sel.clips.clear(); start_ = sel; locate = true; locateTo = sel.a; return true; }
  case Zone::Grab: case Zone::Slip: {
    if (!c) return active = false; bool in = e.sel.clips.count(c->id) > 0; if (h.zone == Zone::Grab && e.p.grab == GrabKind::Separate && e.sel.range() && !in && e.sel.tracks.count(h.row.track) && h.t >= e.sel.a && h.t < e.sel.b) { clips_.clear(); return true; }
    std::set<Id> ids = withClipGroups(e.s, {c->id}); if (e.p.grab != GrabKind::Object) for (Id g : groupMates(e.s, h.row.track, false)) if (auto* x = e.s.track(g)) for (auto& k : x->clips()) if (k.start == c->start && k.end() == c->end()) ids.insert(k.id);
    if (m.shift) { std::set<Id> all = e.sel.clips; if (in) for (Id i : ids) all.erase(i); else all.insert(ids.begin(), ids.end()); if (e.p.grab == GrabKind::Time && !in) { selectClips(e.s, sel, all); std::vector<Id> between = clipsIn(e.s, sel.tracks, sel.a, sel.b); all.insert(between.begin(), between.end()); } selectClips(e.s, sel, all); if (all.empty()) sel.b = sel.a; }
    else if (!in) selectClips(e.s, sel, ids); start_ = sel; clips_ = sel.clips; locate = true; locateTo = sel.a; if (e.p.mode == EditMode::Spot && h.zone == Zone::Grab) { spot = true; hit.zone = Zone::None; } return true; }
  case Zone::TrimL: case Zone::TrimR: if (!c) return active = false; if (e.p.trim == TrimKind::Stretch && !editHooks().stretch) refused = "No time-stretch is available."; if (e.p.mode == EditMode::Spot) { spot = true; selectClips(e.s, sel, {c->id}); hit.zone = Zone::None; } return true;
  case Zone::Gain: if (!c) return active = false; if (!e.sel.clips.count(c->id)) selectClips(e.s, sel, withClipGroups(e.s, {c->id})); start_ = sel; v0_ = c->gainDb; if (clicks == 2) { moved = true; name = "Reset clip gain"; op = [](Edit& q) { return gainClips(q, 0, false); }; show(e); hit.zone = Zone::None; } return true;
  case Zone::FadeIn: case Zone::FadeOut: if (clicks == 2 && c) { moved = true; bool in = h.zone == Zone::FadeIn; Id id = c->id; name = "Remove fade"; op = [=](Edit& q) { return setFade(q, id, in, {}); }; show(e); hit.zone = Zone::None; } return c != nullptr || (active = false);
  case Zone::Cross: case Zone::CrossMove: if (clicks == 2 && c) { moved = true; Id a = c->id, b = h.other; name = "Remove crossfade"; op = [=](Edit& q) { q.sel.clips = {a, b}; return removeFades(q); }; show(e); hit.zone = Zone::None; } return c != nullptr || (active = false);
  case Zone::CurvePoint: if (m.alt || clicks == 2) { moved = true; Hit k = h; name = "Delete point"; op = [k](Edit& q) { Curve v; LaneInfo l; if (!curveOf(q.s, k, v, l) || k.point >= int(v.size())) return false; v.erase(v.begin() + k.point); return putCurve(q, k, v); }; show(e); hit.zone = Zone::None; } if (onLane) { sel.lanes = {lane}; } return true;
  case Zone::Draw: case Zone::CurveTrim: { LaneInfo l; Curve v; if (!curveOf(e.s, h, v, l)) return active = false; stepped_ = l.stepped(); v0_ = curveFromY(l, m.y - rowTop(e.rows, e.c, h.row), h.row.h, e.c.u); free_[h.t] = v0_; if (h.zone == Zone::CurveTrim && !(e.sel.range() && h.t >= e.sel.a && h.t < e.sel.b)) { sel.a = 0; sel.b = std::max(e.s.end(), h.t + 1); if (c) { sel.a = c->start; sel.b = c->end(); } start_ = sel; } return true; }
  case Zone::Repair: if (!c) return active = false; if (c->lock) { refused = "This clip is locked."; return active = false; } repair.clip = c->id; update(e, m); return true;
  default: return true;
  }
}
void EditDrag::update(const EditScene& e, Pointer m) {
  if (!active || hit.zone == Zone::None) return; now = m; const float u = e.c.u; if (!moved && std::fabs(m.x - from.x) < 4 * u && std::fabs(m.y - from.y) < 4 * u && hit.zone != Zone::Repair && hit.zone != Zone::Draw) return; moved = true; op = nullptr; tip.clear();
  const Id track = hit.row.track, id = hit.clip; const int64_t t = std::max<int64_t>(0, e.c.time(m.x)), d = e.c.time(m.x) - e.c.time(from.x); auto* c = findClip(e.s, id); auto F = [&](int64_t x) { return formatTime(e.s, x, TimeFormat(0)); }; auto len = [&](int64_t n) { return formatLength(e.s, n, TimeFormat::MinSec); };
  Curve cv; LaneInfo li; const float ry = m.y - rowTop(e.rows, e.c, hit.row); bool curve = (hit.onGain || !hit.row.target.empty()) && curveOf(e.s, hit, cv, li); Hit k = hit;
  switch (hit.zone) {
  case Zone::Select: {
    int64_t x = snapFor(e, t, m.ctrl, track); sel.a = std::min(anchor_, x); sel.b = std::max(anchor_, x); std::set<Id> tr; std::set<LaneRef> ln; bool lanes = !hit.row.target.empty(); float y0 = hit.row.y + (hit.row.pinned ? 0 : 1e6f); auto* r = rowAt(e.rows, e.c, m.y); float y1 = r ? r->y + (r->pinned ? 0 : 1e6f) : m.y < 0 ? -1 : 1e9f;
    for (auto& q : e.rows.rows) { float y = q.y + (q.pinned ? 0 : 1e6f); if (y < std::min(y0, y1) || y > std::max(y0, y1)) continue; if (lanes ? !q.target.empty() : q.kind == EditRow::Main) { tr.insert(q.track); if (lanes) ln.insert({q.track, q.target}); } } if (tr.empty()) tr.insert(track); if (from.shift) tr.insert(start_.tracks.begin(), start_.tracks.end()); sel.tracks = lanes ? tr : withGroups(e.s, tr); sel.lanes = ln; locateTo = sel.a; tip = F(sel.a) + "  to  " + F(sel.b) + "   " + len(sel.b - sel.a); return; }
  case Zone::Swipe: { int64_t x = snapFor(e, t, m.ctrl, track), a = std::min(anchor_, x), b = std::max(anchor_, x), xf = int64_t(e.p.crossMs * e.s.rate / 1000); sel.a = a; sel.b = b; sel.clips.clear(); start_ = sel; int l = hit.row.index; name = "Comp from take"; tip = len(b - a); locateTo = a; op = [=](Edit& q) { return promote(q, track, l, a, b, xf); }; break; }
  case Zone::Slip: { name = "Slip contents"; tip = (d < 0 ? "Earlier by " : "Later by ") + len(std::llabs(d)); op = [=](Edit& q) { return slipContents(q, d); }; break; }
  case Zone::Grab: {
    std::set<Id> ids = clips_; bool sep = ids.empty(); int64_t a = INT64_MAX; if (sep) a = e.sel.a; else if (c) a = c->start; int64_t by = d; bool grid = (e.p.mode == EditMode::Grid) != m.ctrl, shuffle = e.p.mode == EditMode::Shuffle && !sep; if (m.shift && std::fabs(m.y - from.y) > std::fabs(m.x - from.x)) by = 0;
    if (by && !shuffle) { if (grid && e.p.relative) by = snapTo(e.s, e.p.grid, std::max<int64_t>(0, t0_ + d)) - snapTo(e.s, e.p.grid, t0_); else if (grid) by = snapTo(e.s, e.p.grid, std::max<int64_t>(0, a + d)) - a; else if (e.p.magnet) { int64_t x = snapFor(e, a + d, m.ctrl), end = c ? c->len : 0, y = snapFor(e, a + d + end, m.ctrl) - end; by = (x != a + d ? x : y) - a; } }
    std::map<Id, Id> to; auto* r = rowAt(e.rows, e.c, m.y); if (r && r->track != track && !(m.shift && std::fabs(m.y - from.y) <= std::fabs(m.x - from.x))) { // the same step down or up for every track, among tracks that can hold the clips
      std::vector<Id> can; const Clip* any = c; for (auto& q : e.rows.rows) if (q.kind == EditRow::Main) if (auto* x = e.s.track(q.track); x && any && canHold(*x, *any)) can.push_back(q.track); auto pos = [&](Id x) { return int(std::find(can.begin(), can.end(), x) - can.begin()); }; int i0 = pos(track), i1 = pos(r->track), n = int(can.size()); if (i0 < n && i1 < n) { int step = i1 - i0, lo = n, hi = -1; std::set<Id> src; for (Id i : ids) { const Track* x; if (findClip(e.s, i, &x)) src.insert(x->id); } if (sep) src = e.sel.tracks; for (Id x : src) { lo = std::min(lo, pos(x)); hi = std::max(hi, pos(x)); } if (hi < n) { step = std::clamp(step, -lo, n - 1 - hi); for (Id x : src) to[x] = can[size_t(pos(x) + step)]; } } }
    bool copy = copy_; name = copy ? "Copy clips" : shuffle ? "Shuffle clips" : "Move clips"; int64_t at = std::max<int64_t>(0, a + by); tip = (copy ? "Copy to " : "") + F(shuffle ? std::max<int64_t>(0, a + d) : at) + "   " + (by < 0 ? "-" : "+") + len(std::llabs(by)); if (!by && to.empty() && !copy) { preview = nullptr; sel = start_; return; }
    op = [=](Edit& q) { std::set<Id> go = ids; if (sep) { separateClips(q); q.msg.clear(); go.clear(); for (Id i : clipsIn(q.s, q.sel.tracks, q.sel.a, q.sel.b)) go.insert(i); if (go.empty()) return false; } return shuffle ? shuffleClips(q, go, d, to, copy) : moveClips(q, go, by, to, copy); }; break; }
  case Zone::TrimL: case Zone::TrimR: { bool s = hit.zone == Zone::TrimL; if (!c) return; int64_t edge = s ? c->start : c->end(), x = snapFor(e, edge + d, m.ctrl); if (e.p.mode == EditMode::Grid && e.p.relative && !m.ctrl) x = edge + snapTo(e.s, e.p.grid, std::max<int64_t>(0, t0_ + d)) - snapTo(e.s, e.p.grid, t0_); bool loop = e.p.trim == TrimKind::Loop, st = e.p.trim == TrimKind::Stretch; name = st ? "Time-stretch" : loop ? "Loop trim" : "Trim clip"; int64_t s0 = c->start, e0 = c->end(); if (st && !editHooks().stretch) { refused = "No time-stretch is available."; return; }
      op = [=](Edit& q) { bool ok = st ? editHooks().stretch(q, id, s ? x : s0, s ? e0 : x) : trimEdge(q, id, s, x, loop); if (ok) { q.sel.clips.clear(); selectClips(q.s, q.sel, {id}); } return ok; }; show(e); if (preview) if (auto* n = findClip(*preview, id)) { tip = F(s ? n->start : n->end()) + "   " + len(n->len); if (n->loopLen > 0) { char b[32]; snprintf(b, sizeof b, "   x %.2f", double(n->len) / double(n->loopLen)); tip += b; } } return; }
  case Zone::FadeIn: case Zone::FadeOut: { bool in = hit.zone == Zone::FadeIn; if (!c) return; int64_t x = snapFor(e, t, m.ctrl), n = std::clamp<int64_t>(in ? x - c->start : c->end() - x, 0, c->len); Fade f{n, in ? c->in.shape : c->out.shape}; std::vector<float> own = fadeCurve(*c, in).own; name = in ? "Fade in" : "Fade out"; tip = (in ? "Fade in " : "Fade out ") + len(n); op = [=](Edit& q) { return setFade(q, id, in, f, own); }; break; }
  case Zone::Cross: { const Track* tr; auto* l = findClip(e.s, hit.other, &tr); if (!l || !c) return; int64_t cut = crossed(*l, *c) ? crossCut(*l, *c) : c->start, n = std::llabs(t - cut); if (n < 8) return; Id a = hit.other; bool was = crossed(*l, *c); Shape so = was ? l->out.shape : Shape::EqualPower, si = was ? c->in.shape : Shape::EqualPower; name = "Crossfade"; op = [=](Edit& q) { return makeCrossfade(q, a, id, cut - n, cut + n, so, si); }; show(e); if (preview) if (auto* p = findClip(*preview, id)) tip = "Crossfade " + len(p->in.len); return; }
  case Zone::CrossMove: { if (!c) return; int64_t x = snapFor(e, c->start + d, m.ctrl); name = "Move crossfade"; tip = F(x); op = [=](Edit& q) { return trimEdge(q, id, true, x); }; break; }
  case Zone::Gain: { float g = std::round(std::clamp(v0_ + (from.y - m.y) / u * (m.ctrl ? .02f : .15f), -60.f, 36.f) * 10) / 10, by = g - v0_; name = "Clip gain"; tip = db(g); op = [=](Edit& q) { return gainClips(q, by, true); }; break; }
  case Zone::CurvePoint: case Zone::CurveLine: { if (!curve) return; bool add = hit.zone == Zone::CurveLine; float fine = m.ctrl ? .15f : 1.f; float y = from.y - rowTop(e.rows, e.c, hit.row) + (m.y - from.y) * fine; int64_t x = add ? hit.t : cv[size_t(hit.point)].t; Curve o = cv; size_t i; if (add) { if (o.empty()) o.push_back({hit.onGain && c ? c->start : 0, hit.onGain ? 0 : li.now, li.stepped() ? Shape::Hold : Shape::Linear}); anchorCurve(o, x); i = 0; while (i < o.size() && o[i].t != x) ++i; if (i == o.size()) return; } else i = size_t(hit.point);
      float base = curveY(li, o[i].v, hit.row.h, u), v = curveFromY(li, base + (y - (from.y - rowTop(e.rows, e.c, hit.row))), hit.row.h, u); bool vert = m.shift && std::fabs(m.y - from.y) >= std::fabs(m.x - from.x), horiz = m.shift && !vert; int64_t nx = vert ? x : snapFor(e, x + d, m.ctrl && e.p.mode == EditMode::Grid); if (i) nx = std::max(nx, o[i - 1].t); if (i + 1 < o.size()) nx = std::min(nx, o[i + 1].t); if (horiz) v = o[i].v; if (li.stepped()) o[i].shape = Shape::Hold; o[i].t = nx; o[i].v = v; tip = laneText(li, v) + "   " + F(nx); name = add ? "Add point" : "Move point"; op = [=](Edit& q) { return putCurve(q, k, o); }; break; }
  case Zone::CurveBend: { if (!curve) return; size_t i = 0; while (i + 1 < cv.size() && cv[i + 1].t <= hit.t) ++i; if (i + 1 >= cv.size() || cv[i].t > hit.t) return; float dy = (from.y - m.y) / u; bool rise = cv[i + 1].v >= cv[i].v; Shape sh = std::fabs(dy) < 8 ? Shape::Linear : (dy > 0) == rise ? Shape::Log : Shape::Exp; if (m.shift) sh = Shape::SCurve; cv[i].shape = sh; static const char* n[] = {"Straight", "Equal power", "S-curve", "Slow start", "Fast start", "Step"}; tip = n[int(sh)]; name = "Bend curve"; op = [=](Edit& q) { return putCurve(q, k, cv); }; break; }
  case Zone::CurveTrim: { if (!curve) return; float dy = (from.y - m.y) * (m.ctrl ? .15f : 1.f) / std::max(1.f, hit.row.h - 10 * u); int64_t a = start_.a, b = start_.b; float ref = cv.empty() ? li.now : curveAt(cv, hit.t, li.now), to = laneFromY(li, laneToY(li, ref) + dy), delta = to - ref; bool lev = li.scale == Scale::Db; tip = lev ? (delta >= 0 ? "+" : "") + db(delta).substr(delta > .049f ? 1 : 0) : laneText(li, to); name = "Trim automation"; op = [=](Edit& q) { Curve v; LaneInfo l; if (!curveOf(q.s, k, v, l)) return false; offsetCurve(v, a, b, [&](float x) { return lev ? std::clamp(x + delta, l.min, l.max) : laneFromY(l, laneToY(l, x) + dy); }, l.now); return putCurve(q, k, v); }; break; }
  case Zone::Draw: { if (!curve) return; float v = curveFromY(li, ry, hit.row.h, u); int64_t x = snapFor(e, t, m.ctrl); if (hit.onGain && c) x = std::clamp(x, c->start, c->end()); int64_t a = t0_, b = e.p.pencil == DrawShape::Free ? t : x; if (hit.onGain && c) b = std::clamp(b, c->start, c->end()); Curve p; name = "Draw automation"; tip = laneText(li, v); float def = hit.onGain ? 0 : li.now;
      if (e.p.pencil == DrawShape::Free) { int64_t last = lastT_ < 0 ? t0_ : lastT_; if (last != b) // drawing back over a stretch replaces it
        { auto i = free_.lower_bound(std::min(last, b)); while (i != free_.end() && i->first <= std::max(last, b)) i = i->first == last ? std::next(i) : free_.erase(i); } free_[b] = v; lastT_ = b; for (auto& [pt, pv] : free_) p.push_back({pt, pv, li.stepped() ? Shape::Hold : Shape::Linear}); thinCurve(p, INT64_MIN / 4, INT64_MAX / 4, li, .004f); a = free_.begin()->first; b = free_.rbegin()->first; }
      else { std::vector<int64_t> g; int64_t lo = std::min(a, b), hi = std::max(a, b); gridLines(e.s, e.p.grid, lo, hi, 3 * e.c.spp, [&](int64_t q, int) { if (g.size() < 20000) g.push_back(q); }); p = drawCurve(e.p.pencil, a, b, v0_, v, g, seed_, li.stepped()); a = lo; b = hi; } if (a == b) return; op = [=](Edit& q) { Curve w; LaneInfo l; if (!curveOf(q.s, k, w, l)) return false; pasteCurve(w, p, a, b, def); return putCurve(q, k, w); }; break; }
  case Zone::Repair: { if (!c) return; auto* tr = e.s.track(track); auto* md = e.s.findMedia(c->media); if (!tr || !md) return; int ch = std::max(1, md->channels); float h = hit.row.h / float(ch); repair.channel = std::clamp(int((from.y - rowTop(e.rows, e.c, hit.row)) / h), 0, ch - 1); float v = std::clamp((h * (float(repair.channel) + .5f) - ry) / (h * .46f) / e.p.wave, -1.f, 1.f); int64_t r = std::clamp(t, c->start, c->end() - 1) - c->start, L = c->loopLen, i = L > 0 ? (r + loopPhase(*c)) % L : r, n = L > 0 ? L : c->len, f = c->offset + (c->reverse ? n - 1 - i : i);
      if (lastT_ >= 0 && lastT_ != f) { float a = repair.drawn.count(lastT_) ? repair.drawn[lastT_] : v; for (int64_t q = std::min(lastT_, f); q <= std::max(lastT_, f); ++q) if (q != lastT_) repair.drawn[q] = a + (v - a) * float(double(q - lastT_) / double(f - lastT_)); } repair.drawn[f] = v; lastT_ = f; tip = laneText(gainInfo(), gainToDb(std::fabs(v))); name = "Repair waveform"; return; }
  case Zone::Zoom: { int64_t a = e.c.time(from.x); sel = start_; zoom.a = std::max<int64_t>(0, std::min(a, t)); zoom.b = std::max(a, t); zoom.set = true; tip = len(zoom.b - zoom.a); return; }
  case Zone::Scrub: tip = F(t); locateTo = t; return;
  default: return;
  }
  show(e);
}
void EditDrag::finish(const EditScene& e, Pointer m) {
  if (!active) return; update(e, m);
  if (!moved && hit.zone == Zone::CurveLine) { moved = true; Hit k = hit; Curve c; LaneInfo l; if (curveOf(e.s, k, c, l)) { if (c.empty()) c.push_back({k.onGain ? hit.t : 0, k.onGain ? 0 : l.now, l.stepped() ? Shape::Hold : Shape::Linear}); anchorCurve(c, hit.t); name = "Add point"; op = [=](Edit& q) { return putCurve(q, k, c); }; } }
  if (!moved && hit.zone == Zone::Grab && !from.shift && start_.clips.size() > 1 && clips_.count(hit.clip)) selectClips(e.s, sel, withClipGroups(e.s, {hit.clip})); // a plain click on one of several picks that one
  if (hit.zone == Zone::Zoom && !(zoom.set && std::fabs(m.x - from.x) >= 4)) { double span = double(e.c.w) * e.c.spp * (from.alt ? 2 : .5); int64_t mid = e.c.time(from.x); zoom.a = std::max<int64_t>(0, mid - int64_t(span * double(from.x) / double(e.c.w))); zoom.b = zoom.a + int64_t(span); zoom.set = true; }
  if (hit.zone == Zone::Scrub) { sel.a = sel.b = std::max<int64_t>(0, e.c.time(m.x)); sel.clips.clear(); locate = true; locateTo = sel.a; }
  active = false;
}
} // namespace daw
