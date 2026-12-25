// Edits on a selection.
#include "core/edit.h"
#include <algorithm>
#include <cmath>
namespace daw {
using Ids = std::set<Id>;
Track* Edit::own(Id t) { auto& p = own_[t]; if (!p) p = s.edit(t); return p; }
static bool fail(Edit& e, const char* why) { if (e.msg.empty()) e.msg = why; return false; }
static Clip* at(Track& t, Id id) { for (auto& c : t.clips()) if (c.id == id) return &c; return nullptr; }
static size_t indexOf(const std::vector<Clip>& v, Id id) { for (size_t k = 0; k < v.size(); ++k) if (v[k].id == id) return k; return v.size(); }
static bool lockedIn(const std::vector<Clip>& v, int64_t a, int64_t b, const Ids& but = {}) { for (auto& c : v) if (c.lock && c.start < b && c.end() > a && !but.count(c.id)) return true; return false; }

std::vector<Id> clipsIn(const Session& s, const Ids& tracks, int64_t a, int64_t b) {
  std::vector<Id> v; if (b <= a) b = a + 1; for (auto& t : s.tracks) if (tracks.count(t->id)) for (auto& c : t->clips()) if (c.start < b && c.end() > a) v.push_back(c.id); return v;
}
// The clips an edit works on, by track.
static std::map<Id, Ids> chosen(Edit& e, bool locked = false) {
  std::map<Id, Ids> o; int held = 0; if (!e.sel.lanes.empty()) return o; int64_t a = e.sel.a, b = std::max(e.sel.b, a + 1);
  for (auto& t : e.s.tracks) { if (e.sel.clips.empty() && !e.sel.tracks.count(t->id)) continue; for (auto& c : t->clips()) if (e.sel.clips.empty() ? c.start < b && c.end() > a : e.sel.clips.count(c.id) > 0) { if (c.lock && !locked) ++held; else o[t->id].insert(c.id); } }
  if (held) e.msg = held == 1 ? "A locked clip was left alone." : std::to_string(held) + " locked clips were left alone."; else if (o.empty()) e.msg = "Select one or more clips first."; return o;
}
static bool eachClip(Edit& e, const std::function<bool(Clip&)>& f, bool locked = false) { bool any = false; for (auto& [t, ids] : chosen(e, locked)) { auto* x = e.own(t); for (auto& c : x->clips()) if (ids.count(c.id)) any |= f(c); } return any; }
void selectClips(const Session& s, EditSel& sel, const Ids& ids) {
  sel.clips = ids; sel.lanes.clear(); if (ids.empty()) return; sel.tracks.clear(); int64_t a = INT64_MAX, b = 0; for (auto& t : s.tracks) for (auto& c : t->clips()) if (ids.count(c.id)) { a = std::min(a, c.start); b = std::max(b, c.end()); sel.tracks.insert(t->id); } if (b > 0) { sel.a = a; sel.b = b; }
}

// ---- Groups
static Id parentOf(const Session& s, Id g) { return Id(s.extra["clipGroups"][std::to_string(g)].i()); }
static Id topGroup(const Session& s, Id g) { for (int k = 0; g && k < 64; ++k) { Id p = parentOf(s, g); if (!p) break; g = p; } return g; }
Ids withClipGroups(const Session& s, const Ids& ids) {
  Ids tops, o = ids; for (auto& t : s.tracks) for (auto& c : t->clips()) if (c.group && ids.count(c.id)) tops.insert(topGroup(s, c.group)); if (tops.empty()) return o;
  for (auto& t : s.tracks) for (auto& c : t->clips()) if (c.group && tops.count(topGroup(s, c.group))) o.insert(c.id); return o;
}
static void setParent(Session& s, Id g, Id p) { Json j = s.extra["clipGroups"]; if (p) j.set(std::to_string(g), p); else j = withoutKey(j, std::to_string(g)); if (j.isNull()) s.extra = withoutKey(s.extra, "clipGroups"); else s.extra.set("clipGroups", j); }
bool groupClips(Edit& e) {
  auto ids = chosen(e, true); size_t n = 0; for (auto& [t, v] : ids) n += v.size(); if (n < 2) return fail(e, "Select at least two clips to group."); Id g = e.s.newId(); Ids tops; e.msg.clear();
  for (auto& [t, v] : ids) for (auto& c : e.own(t)->clips()) if (v.count(c.id)) { if (c.group) tops.insert(topGroup(e.s, c.group)); else c.group = g; } for (Id x : tops) setParent(e.s, x, g); selectClips(e.s, e.sel, withClipGroups(e.s, [&] { Ids o; for (auto& [t, v] : ids) o.insert(v.begin(), v.end()); return o; }())); return true;
}
bool ungroupClips(Edit& e, bool all) {
  Ids tops; for (auto& t : e.s.tracks) for (auto& c : t->clips()) if (c.group && (e.sel.clips.empty() ? e.sel.tracks.count(t->id) && c.start < std::max(e.sel.b, e.sel.a + 1) && c.end() > e.sel.a : e.sel.clips.count(c.id) > 0)) tops.insert(topGroup(e.s, c.group)); if (tops.empty()) return fail(e, "None of the selected clips are in a group.");
  Json undo = Json::array(); auto one = [&](Id g) { Json m = Json::array(), k = Json::array(); for (size_t x = 0; x < e.s.tracks.size(); ++x) { auto t = e.s.tracks[x]; bool any = false; for (auto& c : t->clips()) any |= c.group == g; if (any) for (auto& c : e.own(t->id)->clips()) if (c.group == g) { c.group = 0; m.push(c.id); } } Json tree = e.s.extra["clipGroups"]; for (auto& [n, p] : tree.obj()) if (Id(p.i()) == g) k.push(n); for (auto& n : k.arr()) setParent(e.s, Id(std::stoull(n.s())), 0); undo.push(Json::object().set("id", g).set("clips", m).set("groups", k)); return k; };
  std::vector<Id> q(tops.begin(), tops.end()); while (!q.empty()) { Id g = q.back(); q.pop_back(); Json k = one(g); if (all) for (auto& n : k.arr()) q.push_back(Id(std::stoull(n.s()))); } e.s.extra.set("ungrouped", undo); return true;
}
bool regroupClips(Edit& e) {
  Json u = e.s.extra["ungrouped"]; bool any = false; if (!u.size()) return fail(e, "There is no ungrouped group to bring back."); Ids all; auto& v = u.arr();
  for (size_t k = v.size(); k-- > 0;) { Id g = Id(v[k]["id"].i()); Ids m; for (auto& c : v[k]["clips"].arr()) m.insert(Id(c.i())); for (size_t x = 0; x < e.s.tracks.size(); ++x) { auto t = e.s.tracks[x]; bool hit = false; for (auto& c : t->clips()) hit |= m.count(c.id) && !c.group; if (hit) for (auto& c : e.own(t->id)->clips()) if (m.count(c.id) && !c.group) { c.group = g; all.insert(c.id); any = true; } } for (auto& n : v[k]["groups"].arr()) { setParent(e.s, Id(std::stoull(n.s())), g); any = true; } }
  if (!any) return fail(e, "The clips of the last group are gone."); e.s.extra = withoutKey(e.s.extra, "ungrouped"); selectClips(e.s, e.sel, withClipGroups(e.s, all)); return true;
}
static void freshGroups(Session& s, std::vector<Clip*> v) { // copies get groups of their own, nested the same way
  std::map<Id, Id> made; std::function<Id(Id)> twin = [&](Id g) -> Id { if (!g) return 0; if (auto f = made.find(g); f != made.end()) return f->second; Id n = made[g] = s.newId(); if (Id p = parentOf(s, g)) setParent(s, n, twin(p)); return n; }; for (auto* c : v) c->group = twin(c->group);
}
std::vector<TrackGroup> trackGroups(const Session& s) {
  std::vector<TrackGroup> v; for (auto& j : s.extra["groups"].arr()) { TrackGroup g; g.id = Id(j["id"].i()); g.name = j["name"].s(); g.color = uint32_t(j["color"].i()); g.edit = j["edit"].b(true); g.mix = j["mix"].b(true); g.on = j["on"].b(true); for (auto& t : j["tracks"].arr()) g.tracks.insert(Id(t.i())); v.push_back(std::move(g)); } return v;
}
void setTrackGroups(Session& s, const std::vector<TrackGroup>& g) { Json a = Json::array(); for (auto& x : g) { Json t = Json::array(); for (Id i : x.tracks) t.push(i); a.push(Json::object().set("id", x.id).set("name", x.name).set("color", int64_t(x.color)).set("edit", x.edit).set("mix", x.mix).set("on", x.on).set("tracks", t)); } s.extra.set("groups", a); }
bool groupsSuspended(const Session& s) { return s.extra["groupsOff"].b(); }
void suspendGroups(Session& s, bool off) { if (off) s.extra.set("groupsOff", true); else s.extra = withoutKey(s.extra, "groupsOff"); }
static Ids grow(const Session& s, Ids o, bool mix) { if (groupsSuspended(s)) return o; auto g = trackGroups(s); for (bool more = true; more;) { more = false; for (auto& x : g) if (x.on && (mix ? x.mix : x.edit)) { bool in = false; for (Id t : x.tracks) in |= o.count(t) > 0; if (in) for (Id t : x.tracks) if (s.track(t)) more |= o.insert(t).second; } } return o; }
Ids groupMates(const Session& s, Id t, bool mix) { return grow(s, {t}, mix); }
Ids withGroups(const Session& s, const Ids& tracks) { Ids o = tracks; for (bool more = true; more;) { more = false; for (auto& t : s.tracks) if (t->folder && o.count(t->folder)) more |= o.insert(t->id).second; } return grow(s, o, false); }

// ---- Shared steps
// Moves everything from `from` on by d, up to the first clip that must stay. False when that clip is in the way.
static bool ripple(Edit& e, Track& t, int64_t from, int64_t d) {
  if (!d) return true; auto& v = t.clips(); int64_t wall = INT64_MAX; for (auto& c : v) if (c.start >= from && (c.lock || c.timeLock)) { wall = c.start; break; }
  if (d > 0) for (auto& c : v) if (c.start >= from && c.start < wall && c.end() + d > wall) return fail(e, "A locked clip is in the way. Unlock it, or make room first.");
  for (auto& c : v) if (c.start >= from && c.start < wall) moveClip(e.s, c, c.start + d); if (e.autoFollows && wall == INT64_MAX) for (auto& l : t.autos) shiftCurve(l.pts, from, d); sortClips(v); return true;
}
static void uncrossAlone(Session& s, std::vector<Clip>& v, const Ids& ids) { for (size_t k = 0; k + 1 < v.size(); ++k) if (crossed(v[k], v[k + 1]) && ids.count(v[k].id) != ids.count(v[k + 1].id)) openCross(s, v[k], v[k + 1], crossCut(v[k], v[k + 1])); }
static bool crossTracks(const std::string& t) { return t == "vol" || t == "pan" || t == "mute"; }
static std::vector<AutoLane> copyLanes(const Track& t, int64_t a, int64_t b) { std::vector<AutoLane> v; for (auto& l : t.autos) if (!l.pts.empty()) { v.push_back(l); v.back().pts = copyCurve(l.pts, a, b); } return v; }
static void pasteLanes(Edit& e, Track& t, const std::vector<AutoLane>& v, int64_t d) {
  for (auto& l : v) { if (l.pts.empty()) continue; auto* x = t.lane(l.target); if (!x) { if (!crossTracks(l.target)) continue; AutoLane n = l; n.pts.clear(); n.show = false; t.autos.push_back(n); x = &t.autos.back(); } Curve c = l.pts; for (auto& p : c) p.t += d; pasteCurve(x->pts, c, c.front().t, c.back().t, laneInfo(e.s, t, l.target).now); }
}

// ---- Clipboard
bool copyClips(Edit& e, Clipboard& c) {
  Clipboard o;
  if (!e.sel.lanes.empty()) {
    if (!e.sel.range()) return fail(e, "Drag over some automation first."); o.lanes = true; o.a = e.sel.a; o.len = e.sel.b - e.sel.a;
    for (auto& r : e.sel.lanes) if (auto* t = e.s.track(r.track)) { ClipRow w; w.track = r.track; auto* l = t->lane(r.target); AutoLane n; if (l) n = *l; n.target = r.target; n.pts = l && !l->pts.empty() ? copyCurve(l->pts, o.a, e.sel.b) : Curve{{o.a, laneInfo(e.s, *t, r.target).now}, {e.sel.b, laneInfo(e.s, *t, r.target).now}}; w.autos.push_back(n); o.rows.push_back(w); }
    c = std::move(o); return !c.empty();
  }
  auto ids = chosen(e, true); e.msg.clear(); int64_t a = e.sel.a, b = e.sel.b; if (!e.sel.clips.empty()) { a = INT64_MAX; b = 0; for (auto& [t, v] : ids) for (auto& x : e.s.track(t)->clips()) if (v.count(x.id)) { a = std::min(a, x.start); b = std::max(b, x.end()); } }
  if (b <= a) return fail(e, "Select something to copy first."); o.a = a; o.len = b - a;
  for (auto& t : e.s.tracks) {
    if (e.sel.clips.empty() ? !e.sel.tracks.count(t->id) : !ids.count(t->id)) continue; ClipRow w; w.track = t->id; w.midi = t->kind == TrackKind::Midi || t->kind == TrackKind::Instrument; w.video = t->kind == TrackKind::Video; auto v = t->clips();
    if (e.sel.clips.empty()) { openCrossesAt(e.s, v, a, b); for (auto& x : v) if (x.start < b && x.end() > a) w.clips.push_back(sliceClip(e.s, x, a, b)); }
    else { uncrossAlone(e.s, v, ids[t->id]); for (auto& x : v) if (ids[t->id].count(x.id)) w.clips.push_back(x); }
    if (e.autoFollows) w.autos = copyLanes(*t, a, b); for (auto& x : w.clips) if (auto* m = e.s.findMedia(x.media)) o.media[x.media] = m->path + "|" + m->name; o.rows.push_back(std::move(w));
  }
  if (o.rows.empty()) return fail(e, "Select a track to copy from first."); c = std::move(o); return true;
}
bool clearClips(Edit& e) {
  auto& s = e.s; auto& sel = e.sel; bool any = false;
  if (!sel.lanes.empty()) { for (auto& r : sel.lanes) if (auto* t = s.track(r.track); t && t->lane(r.target)) { auto* l = e.own(r.track)->lane(r.target); size_t n = l->pts.size(); if (sel.range()) clearCurve(l->pts, sel.a, sel.b); any |= n != l->pts.size(); } return any || fail(e, "There are no automation points in the selection."); }
  if (!sel.clips.empty()) {
    for (auto& [t, ids] : chosen(e)) { auto& x = *e.own(t); uncrossAlone(s, x.clips(), ids); std::vector<Span> gone; for (auto& c : x.clips()) if (ids.count(c.id)) gone.push_back({c.start, c.end()});
      if (e.autoFollows) for (auto& l : x.autos) for (auto& g : gone) clearCurve(l.pts, g.a, g.b); std::erase_if(x.clips(), [&](auto& c) { return ids.count(c.id) > 0; }); any = true; if (e.mode == EditMode::Shuffle) for (size_t k = gone.size(); k-- > 0;) { int64_t a = k ? std::max(gone[k].a, gone[k - 1].b) : gone[k].a; ripple(e, x, gone[k].b, a - gone[k].b); } }
    if (any) { sel.clips.clear(); sel.b = sel.a; } return any;
  }
  if (!sel.range()) return fail(e, "Select something to remove first.");
  for (size_t k = 0; k < s.tracks.size(); ++k) { Id id = s.tracks[k]->id; if (!sel.tracks.count(id)) continue; bool has = false; for (auto& c : s.tracks[k]->clips()) has |= c.start < sel.b && c.end() > sel.a; bool lanes = false; for (auto& l : s.tracks[k]->autos) lanes |= !l.pts.empty(); if (!has && !lanes && e.mode != EditMode::Shuffle) continue;
    if (lockedIn(s.tracks[k]->clips(), sel.a, sel.b)) { e.msg = "A locked clip was left alone."; continue; } auto& t = *e.own(id); clearRange(s, t.clips(), sel.a, sel.b); if (e.autoFollows) for (auto& l : t.autos) clearCurve(l.pts, sel.a, sel.b); if (e.mode == EditMode::Shuffle) ripple(e, t, sel.b, sel.a - sel.b); any = true; }
  if (any) sel.b = sel.a; return any || fail(e, "There is nothing in the selection to remove.");
}
bool cutClips(Edit& e, Clipboard& c) { Clipboard o; if (!copyClips(e, o) || !clearClips(e)) return false; c = std::move(o); return true; }

static std::vector<Id> below(const Session& s, Id first) { std::vector<Id> v; bool on = false; for (auto& t : s.tracks) { on |= t->id == first; if (on && !t->hidden) v.push_back(t->id); } return v; }
bool pasteClips(Edit& e, const Clipboard& c, PasteOpts o) {
  auto& s = e.s; auto& sel = e.sel; if (c.empty()) return fail(e, "Nothing has been copied yet."); for (auto& [id, was] : c.media) if (auto* m = s.findMedia(id); !m || m->path + "|" + m->name != was) return fail(e, "The copied clips belong to another session. Import their audio here first.");
  Id first = 0; for (auto& t : s.tracks) if (sel.tracks.count(t->id) || (!sel.lanes.empty() && sel.lanes.begin()->track == t->id)) { first = t->id; break; } if (!first) return fail(e, "Click in the track where the copy should go first.");
  int64_t at = sel.a, len = std::max<int64_t>(1, c.len), end = o.fill && sel.range() ? sel.b : at + len; int reps = int(std::min<int64_t>(10000, (end - at + len - 1) / len));
  if (c.lanes || !o.lane.empty()) { // automation onto automation
    std::vector<LaneRef> to(sel.lanes.begin(), sel.lanes.end()); size_t k = 0; bool any = false; auto down = below(s, first);
    for (auto& r : c.rows) { const AutoLane* l = nullptr; for (auto& x : r.autos) if (o.lane.empty() || x.target == o.lane || r.autos.size() == 1) { l = &x; break; } if (!l && !r.autos.empty()) l = &r.autos[0]; if (!l || l->pts.empty()) { ++k; continue; }
      LaneRef d = k < to.size() ? to[k] : LaneRef{k < down.size() ? down[k] : 0, o.lane.empty() ? l->target : o.lane}; ++k; auto* t = s.track(d.track); if (!t) continue; auto& own = *e.own(d.track); auto* home = s.track(r.track); LaneInfo from = laneInfo(s, home ? *home : own, l->target), into = laneInfo(s, own, d.target); if (into.name == "Missing control") continue; auto* x = own.lane(d.target); if (!x) { own.autos.push_back({d.target, {}, true, true, 60}); x = &own.autos.back(); }
      for (int q = 0; q < reps; ++q) { Curve p = l->pts; int64_t dt = at + q * len - c.a; for (auto& y : p) { y.t += dt; if (d.target != l->target) y.v = laneFromY(into, laneToY(from, y.v)); } std::erase_if(p, [&](auto& y) { return y.t > end; }); if (!p.empty()) { pasteCurve(x->pts, p, at + q * len, std::min(end, at + (q + 1) * len), into.now); any = true; } } }
    if (any) sel.b = end; return any || fail(e, "The copied automation has no matching lane here.");
  }
  auto down = below(s, first); size_t k = 0; Ids made, tracks; std::vector<Clip*> fresh; std::vector<std::pair<const ClipRow*, Id>> plan;
  for (auto& r : c.rows) { while (k < down.size()) { auto& t = *s.track(down[k]); bool midi = t.kind == TrackKind::Midi || t.kind == TrackKind::Instrument, vid = t.kind == TrackKind::Video; if (r.clips.empty() || (midi == r.midi && vid == r.video && (midi || vid || t.kind == TrackKind::Audio))) break; ++k; } if (k >= down.size()) return fail(e, r.midi ? "There is no MIDI or instrument track below for the copied MIDI." : "There are not enough audio tracks below for everything that was copied."); plan.push_back({&r, down[k++]}); }
  for (auto& [r, to] : plan) if (e.mode == EditMode::Shuffle ? lockedIn(s.track(to)->clips(), at, at + 1) : lockedIn(s.track(to)->clips(), at, end)) return fail(e, "A locked clip is in the way. Unlock it, or paste somewhere else.");
  std::map<Id, std::vector<Clip>> all;
  for (auto& [r, to] : plan) { if (o.clips) for (int q = 0; q < reps; ++q) for (auto x : r->clips) { moveClip(s, x, at + q * len + (x.start - c.a)); x.id = s.newId(); if (x.end() > end) x = sliceClip(s, x, x.start, end); if (x.len > 0 && x.start < end) { all[to].push_back(x); made.insert(x.id); } } tracks.insert(to); }
  for (auto& [t, v] : all) for (auto& x : v) fresh.push_back(&x); freshGroups(s, fresh);
  for (auto& [r, to] : plan) { auto& t = *e.own(to); auto& v = all[to]; if (e.mode == EditMode::Shuffle && o.clips) { auto& l = t.clips(); openCrossesAt(s, l, at, at); for (size_t i = 0; i < l.size(); ++i) if (l[i].start < at && l[i].end() > at) { Clip b = sliceClip(s, l[i], at, l[i].end()); b.id = s.newId(); l[i] = sliceClip(s, l[i], l[i].start, at); l.insert(l.begin() + long(i) + 1, b); break; } if (!ripple(e, t, at, end - at)) return false; }
    if (o.merge) { std::vector<Clip> keep; for (auto& x : v) { std::vector<Clip> part{x}; for (auto& w : t.clips()) clearRange(s, part, w.start, w.end()); keep.insert(keep.end(), part.begin(), part.end()); } v = keep; } else if (o.clips) clearRange(s, t.clips(), at, end);
    placeClips(s, t.clips(), v); if (o.automation && e.autoFollows) for (int q = 0; q < reps; ++q) if (at + (q + 1) * len <= end) pasteLanes(e, t, r->autos, at + q * len - c.a); }
  sel.clips = made; sel.lanes.clear(); sel.tracks = tracks; sel.a = at; sel.b = end; return true;
}
bool duplicateClips(Edit& e, int times) {
  Clipboard c; if (times < 1 || !copyClips(e, c)) return false; EditSel keep = e.sel; int64_t len = c.len; e.sel.a = c.a + len; e.sel.b = c.a + len * (times + 1); if (e.mode == EditMode::Shuffle && !c.lanes) { Ids all; for (int k = 0; k < times; ++k) { e.sel.a = c.a + len * (k + 1); e.sel.b = e.sel.a; if (!pasteClips(e, c)) { e.sel = keep; return false; } all.insert(e.sel.clips.begin(), e.sel.clips.end()); } e.sel.clips = all; e.sel.a = c.a + len; return true; }
  PasteOpts o; o.fill = true; if (!pasteClips(e, c, o)) { e.sel = keep; return false; } return true;
}
bool spotMedia(Edit& e, Id media, int64_t from, int64_t len, Id track, int64_t at, const std::string& name) {
  auto* m = e.s.findMedia(media); auto* t = e.s.track(track); if (!m || !t) return fail(e, "Choose a track first."); Clip c; c.media = media; c.name = name.empty() ? m->name : name; c.offset = std::clamp<int64_t>(from, 0, std::max<int64_t>(0, m->frames - 1)); c.len = std::min(len > 0 ? len : m->frames, m->frames - c.offset); c.start = std::max<int64_t>(0, at); if (!canHold(*t, c)) return fail(e, "This track does not hold audio."); if (c.len <= 0) return fail(e, "That file has no audio in it.");
  Clipboard b; ClipRow r; r.track = track; r.video = t->kind == TrackKind::Video; r.clips = {c}; b.rows = {r}; b.a = c.start; b.len = c.len; e.sel.tracks = {track}; e.sel.clips.clear(); e.sel.lanes.clear(); e.sel.a = e.sel.b = c.start; return pasteClips(e, b);
}

// ---- Cutting and joining
bool separateClips(Edit& e, std::vector<int64_t> cuts) {
  bool given = !cuts.empty(), whole = false, any = false; if (!given) cuts = e.sel.range() ? std::vector<int64_t>{e.sel.a, e.sel.b} : std::vector<int64_t>{e.sel.a}; std::sort(cuts.begin(), cuts.end()); cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end()); auto ids = chosen(e); Ids now;
  for (auto& [tid, in] : ids) { auto& t = *e.own(tid); std::vector<Clip> o; auto& v = t.clips();
    for (size_t k = 0; k < v.size(); ++k) { Clip c = v[k]; if (in.count(c.id)) for (int64_t x : cuts) if (x > c.start && x < c.end()) { if ((k + 1 < v.size() && crossed(v[k], v[k + 1]) && x >= v[k + 1].start) || (k && crossed(v[k - 1], v[k]) && x <= v[k - 1].end())) { whole = true; continue; } Clip l = sliceClip(e.s, c, c.start, x), r = sliceClip(e.s, c, x, c.end()); if (l.end() <= e.sel.a || l.start >= std::max(e.sel.b, e.sel.a + 1)) {} else now.insert(l.id); r.id = e.s.newId(); o.push_back(l); c = r; any = true; } if (in.count(c.id) || c.start >= e.sel.a) if (c.start < e.sel.b && c.end() > e.sel.a) now.insert(c.id); o.push_back(c); }
    v = std::move(o); sortClips(v); }
  if (whole) e.msg = "A crossfade was left whole."; if (any && e.sel.range()) { e.sel.clips.clear(); for (Id id : now) if (auto* c = findClip(e.s, id); c && c->start >= e.sel.a && c->end() <= e.sel.b) e.sel.clips.insert(id); } else if (any) e.sel.clips.clear();
  return any || fail(e, "There is no clip to cut at that place.");
}
bool healClips(Edit& e) {
  bool any = false; Ids now; int64_t a = e.sel.a, b = std::max(e.sel.b, a + 1); auto ids = chosen(e);
  for (auto& [tid, in] : ids) { auto& v = e.own(tid)->clips(); if (!e.sel.range()) for (auto& c : v) if (c.end() == a || c.start == b - 1) in.insert(c.id);
    for (size_t k = 0; k + 1 < v.size();) { if (!in.count(v[k].id) || !in.count(v[k + 1].id)) { ++k; continue; } Clip l = v[k], r = v[k + 1]; if (crossed(l, r)) openCross(e.s, l, r, crossCut(l, r)); if (healPair(l, r)) { in.erase(r.id); v[k] = l; v.erase(v.begin() + long(k) + 1); any = true; now.insert(l.id); } else ++k; } }
  if (any && !now.empty()) selectClips(e.s, e.sel, now); return any || fail(e, "These clips cannot be joined: they are not neighbouring parts of the same audio any more. Consolidate makes one file of them.");
}
static bool retrim(Edit& e, Track& t, Id id, int64_t a, int64_t b); // below
bool trimToSelection(Edit& e) {
  if (!e.sel.range()) return fail(e, "Select the part of the clip to keep first."); int64_t a = e.sel.a, b = e.sel.b; e.sel.clips.clear(); bool any = false;
  for (auto& [tid, ids] : chosen(e)) { auto& t = *e.own(tid); for (Id id : ids) { auto* c = at(t, id); if (!c) continue; int64_t x = std::max(a, c->start), y = std::min(b, c->end()); if (x == c->start && y == c->end()) continue; uncrossAlone(e.s, t.clips(), {id}); c = at(t, id); if (!c || c->start >= b || c->end() <= a) continue; int64_t start = c->start, was = c->end(), len = c->len; retrim(e, t, id, std::max(a, c->start), std::min(b, c->end())); any = true; if (e.mode == EditMode::Shuffle) { c = at(t, id); moveClip(e.s, *c, start); ripple(e, t, was, c->len - len); } } }
  return any || fail(e, "No clip reaches beyond the selection.");
}
bool trimToCursor(Edit& e, bool start) {
  int64_t x = start ? e.sel.a : e.sel.range() ? e.sel.b : e.sel.a; std::vector<Id> ids; for (auto& t : e.s.tracks) if (e.sel.tracks.count(t->id)) for (auto& c : t->clips()) if (c.start < x && c.end() > x) ids.push_back(c.id); bool any = false; EditSel keep = e.sel; for (Id id : ids) { const Track* t; if (!findClip(e.s, id, &t)) continue; auto* c = at(*e.own(t->id), id); if (!c || (start ? c->start : c->end()) == x) continue; any |= trimEdge(e, id, start, x); } e.sel = keep; e.sel.clips.clear(); return any || fail(e, "Put the cursor inside a clip first.");
}
// A trim that reaches into the crossfade on the clip's other end turns it back into a cut.
static void freeOther(Edit& e, std::vector<Clip>& v, size_t k, int64_t a, int64_t b) { if (k && crossed(v[k - 1], v[k]) && b <= v[k - 1].end()) openCross(e.s, v[k - 1], v[k], crossCut(v[k - 1], v[k])); if (k + 1 < v.size() && crossed(v[k], v[k + 1]) && a >= v[k + 1].start) openCross(e.s, v[k], v[k + 1], crossCut(v[k], v[k + 1])); }
static bool retrim(Edit& e, Track& t, Id id, int64_t a, int64_t b) { size_t k = indexOf(t.clips(), id); if (k == t.clips().size()) return false; freeOther(e, t.clips(), k, a, b); auto* c = at(t, id); a = std::min(a, c->end() - 1); b = std::max(b, c->start + 1); Clip x = *c; trimClip(e.s, x, a, b); if (x.start == c->start && x.end() == c->end()) return false; std::erase_if(t.clips(), [&](auto& y) { return y.id == id; }); placeClips(e.s, t.clips(), {x}); return true; }
bool trimEdge(Edit& e, Id id, bool start, int64_t to, bool loop) {
  const Track* tr; auto* c = findClip(e.s, id, &tr); if (!c) return false; if (c->lock) return fail(e, "This clip is locked."); int64_t was = start ? c->start : c->end(); bool any = false; to = std::max<int64_t>(0, to);
  for (Id tid : groupMates(e.s, tr->id, false)) {
    auto* t = e.s.track(tid); if (!t) continue; Id one = tid == tr->id ? id : 0; if (!one) for (auto& x : t->clips()) if (!x.lock && (start ? x.start : x.end()) == was) one = x.id; if (!one) continue; auto& o = *e.own(tid); auto& v = o.clips(); size_t k = indexOf(v, one); if (k == v.size()) continue; Clip& x = v[k];
    size_t n = start ? k - 1 : k + 1; if (!loop && n < v.size() && (start ? crossed(v[n], x) : crossed(x, v[n]))) { // the cut under a crossfade moves for both clips
      Clip &l = start ? v[n] : x, &r = start ? x : v[n]; if (l.lock || r.lock) continue; int64_t d = to - was, lo, hi, z; clipReach(e.s, l, z, hi); clipReach(e.s, r, lo, z); int64_t w = l.end() - r.start, least = std::max(lo - r.start, l.start + l.in.len - r.start), most = std::min(hi - l.end(), r.end() - r.out.len - l.end()); if (least > most || !(d = std::clamp(d, least, most))) continue; Json xf = r.extra["xfade"], fo = l.extra["fadeOut"], fi = r.extra["fadeIn"]; Fade a = l.out, b = r.in; trimClip(e.s, l, l.start, l.end() + d); trimClip(e.s, r, r.start + d, r.end()); l.out = a; r.in = b; l.out.len = r.in.len = w; if (!fo.isNull()) l.extra.set("fadeOut", fo); if (!fi.isNull()) r.extra.set("fadeIn", fi); if (!xf.isNull()) r.extra.set("xfade", xf); any = true; continue;
    }
    if (loop && n < v.size()) { Clip &l = start ? v[n] : x, &r = start ? x : v[n]; if (crossed(l, r)) openCross(e.s, l, r, crossCut(l, r)); }
    if (loop && x.loopLen <= 0) { x.loopLen = x.len; x.sync = -1; } int64_t a = start ? std::min(to, x.end() - 1) : x.start, b = start ? x.end() : std::max(to, x.start + 1), lo, hi; clipReach(e.s, x, lo, hi); a = std::max(a, std::min(lo, x.start)); b = std::min(b, std::max(hi, x.end()));
    if (e.mode == EditMode::Shuffle) { uncrossAlone(e.s, v, {one}); a = std::min(std::max(a, start ? a : x.start), x.end() - 1); b = std::max(start ? x.end() : b, x.start + 1); int64_t s0 = x.start, end = x.end(), len = b - a; if (len == x.len) continue; Clip y = x; trimClip(e.s, y, a, b); len = y.len; Track undo = o; v.erase(v.begin() + long(k)); if (!ripple(e, o, end, len - (end - s0))) { o = undo; continue; } y.start = s0; v.push_back(y); sortClips(v); any = true; continue; }
    if (lockedIn(v, a, b, {one})) { fail(e, "A locked clip is in the way."); if (start) { for (auto& y : v) if (y.lock && y.id != one && y.end() <= x.start) a = std::max(a, y.end()); } else for (auto& y : v) if (y.lock && y.id != one && y.start >= x.end()) b = std::min(b, y.start); }
    any |= retrim(e, o, one, a, b) || loop;
  }
  return any || fail(e, start ? "There is no more audio before this point in the file." : "There is no more audio after this point in the file.");
}
bool slipContents(Edit& e, int64_t dt) {
  bool any = eachClip(e, [&](Clip& c) { int64_t d = dt; if (c.loopLen <= 0 && !c.midi) { auto* m = e.s.findMedia(c.media); if (!m) return false; int64_t room = std::max<int64_t>(0, m->frames - c.offset - c.len); d = c.reverse ? std::clamp(d, -c.offset, room) : std::clamp(d, -room, c.offset); } if (!d) return false;
    if (c.loopLen > 0 && !c.midi) { int64_t p = ((loopPhase(c) - d) % c.loopLen + c.loopLen) % c.loopLen; if (p) c.extra.set("phase", p); else c.extra = withoutKey(c.extra, "phase"); } else c.offset += c.reverse ? d : -d; for (auto& p : c.gain) p.t += d; if (c.sync >= 0) { c.sync += d; if (c.sync < 0 || c.sync > c.len) c.sync = -1; } return true; });
  return any || fail(e, "There is no more audio in the file in that direction.");
}

// ---- Moving
bool moveClips(Edit& e, const Ids& want, int64_t dt, const std::map<Id, Id>& to, bool copy) {
  struct Item { Clip c; Id from, dest; std::vector<AutoLane> lanes; int64_t was; }; std::vector<Item> v; auto& s = e.s; int64_t first = INT64_MAX;
  for (auto& t : s.tracks) for (auto& c : t->clips()) if (want.count(c.id)) { if (!copy && (c.lock || (c.timeLock && dt))) { e.msg = c.lock ? "This clip is locked." : "This clip is locked to its place in time."; continue; } auto f = to.find(t->id); Id d = f == to.end() ? t->id : f->second; auto* x = s.track(d); if (!x || !canHold(*x, c)) return fail(e, "That kind of track cannot hold this clip."); v.push_back({c, t->id, d, {}, c.start}); first = std::min(first, c.start); }
  if (v.empty()) return false; dt = std::max(dt, -first); bool stay = !dt; for (auto& i : v) stay &= i.from == i.dest; if (stay && !copy) return false; Ids moved; for (auto& i : v) moved.insert(i.c.id);
  for (auto& i : v) for (auto& c : s.track(i.dest)->clips()) if (c.lock && (copy || !moved.count(c.id)) && c.start < i.c.end() + dt && c.end() > i.c.start + dt) return fail(e, "A locked clip is in the way.");
  Ids src; for (auto& i : v) src.insert(i.from); for (Id t : src) { auto l = s.track(t)->clips(); uncrossAlone(s, l, moved); for (auto& i : v) if (i.from == t) { i.c = l[indexOf(l, i.c.id)]; i.was = i.c.start; if (e.autoFollows) i.lanes = copyLanes(*s.track(t), i.c.start, i.c.end()); } if (!copy) { auto& o = *e.own(t); o.clips() = l; } }
  if (!copy) for (auto& i : v) { auto& o = *e.own(i.from); std::erase_if(o.clips(), [&](auto& c) { return c.id == i.c.id; }); if (e.autoFollows) for (auto& l : o.autos) clearCurve(l.pts, i.c.start, i.c.end()); }
  std::map<Id, std::vector<Clip>> put; Ids now; for (auto& i : v) { moveClip(s, i.c, i.c.start + dt); if (copy) i.c.id = s.newId(); now.insert(i.c.id); } if (copy) { std::vector<Clip*> p; for (auto& i : v) p.push_back(&i.c); freshGroups(s, p); }
  for (auto& i : v) put[i.dest].push_back(i.c); for (auto& [t, l] : put) placeClips(s, e.own(t)->clips(), l); for (auto& i : v) pasteLanes(e, *e.own(i.dest), i.lanes, i.c.start - i.was); selectClips(s, e.sel, now); return true;
}
bool shuffleClips(Edit& e, const Ids& want, int64_t dt, const std::map<Id, Id>& to, bool copy) {
  auto& s = e.s; Ids now; bool any = false; std::vector<Id> src; for (auto& t : s.tracks) for (auto& c : t->clips()) if (want.count(c.id)) { if ((c.lock || c.timeLock) && !copy) return fail(e, "This clip is locked."); src.push_back(t->id); break; }
  for (Id from : src) {
    auto f = to.find(from); Id dest = f == to.end() ? from : f->second; std::vector<Clip> v; auto l = s.track(from)->clips(); uncrossAlone(s, l, want); for (auto& c : l) if (want.count(c.id)) v.push_back(c); if (!s.track(dest) || !canHold(*s.track(dest), v[0])) return fail(e, "That kind of track cannot hold this clip."); int64_t a = v[0].start, len = 0; for (auto& c : v) len = std::max(len, c.end() - a); std::vector<std::vector<AutoLane>> lanes; if (e.autoFollows) for (auto& c : v) lanes.push_back(copyLanes(*s.track(from), c.start, c.end()));
    if (!copy) { auto& o = *e.own(from); o.clips() = l; for (size_t k = v.size(); k-- > 0;) { std::erase_if(o.clips(), [&](auto& c) { return c.id == v[k].id; }); int64_t p = k ? std::max(v[k].start, v[k - 1].end()) : v[k].start; if (e.autoFollows) for (auto& x : o.autos) clearCurve(x.pts, v[k].start, v[k].end()); if (!ripple(e, o, v[k].end(), p - v[k].end())) return false; } }
    // Closed up, the clips slot in before the first clip whose middle lies beyond where they were dropped.
    auto& d = *e.own(dest); int64_t want0 = std::max<int64_t>(0, a + dt), at = 0, prev = 0; bool found = false; for (auto& c : d.clips()) { if (c.start + c.len / 2 >= want0) { at = want0 - prev < c.start - want0 && want0 > prev ? prev : c.start; found = true; break; } prev = c.end(); } if (!found) at = prev;
    if (lockedIn(d.clips(), at, at + 1)) return fail(e, "A locked clip is in the way."); if (!ripple(e, d, at, len)) return false; if (copy) for (auto& c : v) c.id = s.newId(); std::vector<Clip*> p; for (auto& c : v) p.push_back(&c); if (copy) freshGroups(s, p);
    for (size_t k = 0; k < v.size(); ++k) { int64_t was = v[k].start; moveClip(s, v[k], at + was - a); now.insert(v[k].id); if (k < lanes.size()) pasteLanes(e, d, lanes[k], v[k].start - was); } placeClips(s, d.clips(), v); any = true;
  }
  if (any) selectClips(s, e.sel, now); return any;
}
bool nudgeClips(Edit& e, Step st, double n, NudgeWhat w) {
  auto& sel = e.sel; auto by = [&](int64_t t) { return std::max<int64_t>(0, stepBy(e.s, t, st, n)); };
  if (!sel.lanes.empty() && w == NudgeWhat::Clips) { if (!sel.range()) return false; int64_t d = by(sel.a) - sel.a; bool any = false; for (auto& r : sel.lanes) { auto* t = e.s.track(r.track); auto* q = t ? t->lane(r.target) : nullptr; if (!q || q->pts.empty()) continue; auto* l = e.own(r.track)->lane(r.target); float now = laneInfo(e.s, *t, r.target).now; Curve p = copyCurve(l->pts, sel.a, sel.b); clearCurve(l->pts, sel.a, sel.b); for (auto& x : p) x.t += d; pasteCurve(l->pts, p, sel.a + d, sel.b + d, now); any = true; } if (any) { sel.a += d; sel.b += d; } return any; }
  if (w == NudgeWhat::Selection) { int64_t a = by(sel.a), d = a - sel.a; if (!d) return false; sel.a += d; sel.b += d; sel.clips.clear(); return true; }
  if (w == NudgeWhat::Contents) return slipContents(e, by(std::max(sel.a, int64_t(e.s.rate))) - std::max(sel.a, int64_t(e.s.rate)));
  auto ids = chosen(e); Ids all; for (auto& [t, v] : ids) all.insert(v.begin(), v.end()); if (all.empty()) return false;
  if (w == NudgeWhat::Start || w == NudgeWhat::End) { bool any = false; for (Id id : all) if (auto* c = findClip(e.s, id)) { int64_t x = w == NudgeWhat::Start ? c->start : c->end(), y = by(x); if ((n > 0) == (y > x)) any |= trimEdge(e, id, w == NudgeWhat::Start, y); } Ids left; for (Id id : all) if (findClip(e.s, id)) left.insert(id); if (any) selectClips(e.s, sel, left); return any; }
  if (sel.clips.empty()) { all.clear(); for (auto& [t, v] : ids) for (auto& c : e.s.track(t)->clips()) if (v.count(c.id) && (!sel.range() || (c.start >= sel.a && c.end() <= sel.b))) all.insert(c.id); if (all.empty()) return fail(e, "Nudge moves whole clips. Separate the selection first, or select the clip."); }
  int64_t a = INT64_MAX; for (Id id : all) a = std::min(a, findClip(e.s, id)->start); return moveClips(e, all, by(a) - a);
}
int64_t clipPoint(const Clip& c, ClipPoint p) { return p == ClipPoint::Start ? c.start : p == ClipPoint::End ? c.end() : c.start + std::max<int64_t>(0, c.sync); }
static bool eachTo(Edit& e, const std::function<int64_t(const Clip&)>& delta) { auto ids = chosen(e); Ids all; bool any = false; for (auto& [t, v] : ids) all.insert(v.begin(), v.end()); for (Id id : all) if (auto* c = findClip(e.s, id)) { int64_t d = delta(*c); if (d) any |= moveClips(e, {id}, d); } Ids left; for (Id id : all) if (findClip(e.s, id)) left.insert(id); if (any) selectClips(e.s, e.sel, left); return any; }
bool snapClips(Edit& e, ClipPoint p, int64_t to) { return eachTo(e, [&](const Clip& c) { return to - clipPoint(c, p); }) || fail(e, "The clip is already there."); }
bool quantiseClips(Edit& e, Step g) { return eachTo(e, [&](const Clip& c) { int64_t x = clipPoint(c, ClipPoint::Sync); return snapTo(e.s, g, x) - x; }) || fail(e, "The clips are already on the grid."); }
bool setSync(Edit& e, int64_t t, bool on) { return eachClip(e, [&](Clip& c) { int64_t x = on && t >= c.start && t <= c.end() ? t - c.start : -1; if ((on && x < 0) || x == c.sync) return false; c.sync = x; return true; }) || fail(e, on ? "Put the cursor inside the clip first." : "There is no sync point to remove."); }

// ---- Clip properties
static bool flip(Edit& e, bool Clip::*f) { bool on = false; for (auto& [t, v] : chosen(e, true)) for (auto& c : e.s.track(t)->clips()) if (v.count(c.id)) on |= !(c.*f); return eachClip(e, [&](Clip& c) { c.*f = on; return true; }, true); }
bool muteClips(Edit& e) { return flip(e, &Clip::mute); }
bool lockClips(Edit& e, bool timeOnly) { return flip(e, timeOnly ? &Clip::timeLock : &Clip::lock); }
bool colourClips(Edit& e, uint32_t c) { return eachClip(e, [&](Clip& x) { bool d = x.color != c; x.color = c; return d; }, true); }
bool rateClips(Edit& e, int n) { return eachClip(e, [&](Clip& x) { bool d = x.rating != n; x.rating = n; return d; }, true); }
bool renameClips(Edit& e, const std::string& n) { auto ids = chosen(e, true); size_t all = 0; int k = 0; for (auto& [t, v] : ids) all += v.size(); return eachClip(e, [&](Clip& c) { char b[16]; snprintf(b, sizeof b, " %02d", ++k); c.name = all > 1 ? n + b : n; return true; }, true); }
bool reverseClips(Edit& e) {
  for (auto& [t, ids] : chosen(e)) { auto& v = e.own(t)->clips(); for (size_t k = 0; k + 1 < v.size(); ++k) if (crossed(v[k], v[k + 1]) && (ids.count(v[k].id) || ids.count(v[k + 1].id))) openCross(e.s, v[k], v[k + 1], crossCut(v[k], v[k + 1])); } // the audio past the cut is no longer what it was
  return eachClip(e, [&](Clip& c) { if (c.midi) { e.msg = "MIDI clips are reversed in the piano roll."; return false; } if (c.loopLen > 0) { int64_t p = ((-(loopPhase(c) + c.len)) % c.loopLen + c.loopLen) % c.loopLen; if (p) c.extra.set("phase", p); else c.extra = withoutKey(c.extra, "phase"); }
    c.reverse = !c.reverse; if (c.sync >= 0) c.sync = c.len - c.sync; if (!c.gain.empty()) { straightenCurve(c.gain, INT64_MIN, INT64_MAX); Curve g; for (size_t k = c.gain.size(); k-- > 0;) { auto p = c.gain[k]; p.t = c.len - p.t; bool hold = k && c.gain[k - 1].shape == Shape::Hold; p.shape = Shape::Linear; g.push_back(p); if (hold) g.push_back({p.t, c.gain[k - 1].v, Shape::Linear}); } c.gain = g; }
    std::swap(c.in, c.out); Json a = c.extra["fadeIn"], b = c.extra["fadeOut"]; c.extra = withoutKey(withoutKey(c.extra, "fadeIn"), "fadeOut"); if (!b.isNull()) c.extra.set("fadeIn", b); if (!a.isNull()) c.extra.set("fadeOut", a); return true; });
}
bool loopClips(Edit& e, LoopOpts o) {
  Ids now; for (auto& [t, ids] : chosen(e)) for (Id id : ids) { auto* c = at(*e.own(t), id); if (!c) continue; int64_t one = c->loopLen > 0 ? c->loopLen : c->len, end = c->start + (o.count > 0 ? one * o.count : std::max<int64_t>(1, o.length)); if (o.toNext) { end = e.s.end(); for (auto& x : e.s.track(t)->clips()) if (x.start >= c->end()) { end = x.start; break; } } if (end == c->end() || end <= c->start) continue; if (trimEdge(e, id, false, end, true)) now.insert(id); }
  if (!now.empty()) selectClips(e.s, e.sel, now); return !now.empty() || fail(e, "There is no room to loop into.");
}
bool unloopClips(Edit& e, bool flat) {
  Ids now; for (auto& [t, ids] : chosen(e)) for (Id id : ids) { auto& v = e.own(t)->clips(); size_t k = indexOf(v, id); if (k == v.size() || v[k].loopLen <= 0) continue; Clip c = v[k];
    if (!flat) { c.len = std::min(c.len, c.loopLen); if (!c.midi && loopPhase(c)) c.extra = withoutKey(c.extra, "phase"); c.loopLen = 0; c.in.len = std::min(c.in.len, c.len); c.out.len = std::min(c.out.len, c.len - c.in.len); v[k] = c; now.insert(id); continue; }
    if (c.midi) { v[k] = unrollMidi(e.s, c); now.insert(id); continue; } std::vector<Clip> o; int64_t p = loopPhase(c), L = c.loopLen; for (int64_t a = c.start; a < c.end();) { int64_t n = std::min(L - p, c.end() - a); Clip x = sliceClip(e.s, c, a, a + n); x.loopLen = 0; x.extra = withoutKey(x.extra, "phase"); x.offset = c.reverse ? c.offset + L - p - n : c.offset + p; if (a > c.start) x.id = e.s.newId(); now.insert(x.id); o.push_back(x); a += n; p = 0; } v.erase(v.begin() + long(k)); v.insert(v.end(), o.begin(), o.end()); sortClips(v); }
  if (!now.empty()) selectClips(e.s, e.sel, now); return !now.empty() || fail(e, "None of the selected clips are looped.");
}
int replaceClips(Edit& e, Id id, const Clip& with, ReplaceOpts o) {
  auto* f = findClip(e.s, id); if (!f) return 0; Clip ref = *f; int n = 0; auto* m = e.s.findMedia(with.media);
  for (size_t k = 0; k < e.s.tracks.size(); ++k) { auto t = e.s.tracks[k]; if (o.selectedTracks && !e.sel.tracks.count(t->id)) continue; Ids hit; for (auto& c : t->clips()) if (!c.lock && (c.id == id || (o.match != ReplaceOpts::This && c.media == ref.media && c.midi == ref.midi && (o.match == ReplaceOpts::SameFile || (c.offset == ref.offset && c.len == ref.len))))) hit.insert(c.id); if (hit.empty()) continue; auto& own = *e.own(t->id);
    for (Id h : hit) { auto* c = at(own, h); if (!c) continue; Clip x = with; x.id = h; x.start = c->start; x.group = c->group; x.in = c->in; x.out = c->out; if (o.keepLength) { int64_t len = c->len; if (len > x.len && x.loopLen <= 0 && !x.midi && m) len = std::min(len, m->frames - x.offset); x.len = std::max<int64_t>(1, len); } x.in.len = std::min(x.in.len, x.len); x.out.len = std::min(x.out.len, x.len - x.in.len); std::erase_if(own.clips(), [&](auto& y) { return y.id == h; }); placeClips(e.s, own.clips(), {x}); ++n; } }
  if (!n) fail(e, "No matching clip could be replaced."); return n;
}
bool gainClips(Edit& e, float db, bool rel) { return eachClip(e, [&](Clip& c) { float v = std::clamp(rel ? c.gainDb + db : db, kMinDb, 36.f); bool d = v != c.gainDb; c.gainDb = v; return d; }); }
bool clearGainLines(Edit& e) { return eachClip(e, [&](Clip& c) { bool d = !c.gain.empty(); c.gain.clear(); return d; }) || fail(e, "These clips have no gain line."); }
// The engine reads gain and automation at the same 128-sample steps, so both forms are read off at the same places.
bool gainToVolume(Edit& e) {
  bool any = false; for (auto& [tid, ids] : chosen(e)) { auto& t = *e.own(tid); if (t.autoMode == AutoMode::Off) return fail(e, "Automation is off on this track. Set it to Read first."); float now = t.volDb; auto* l = t.lane("vol"); if (!l) { t.autos.push_back({"vol", {}, true, true, 60}); l = &t.autos.back(); }
    for (auto& c : t.clips()) { if (!ids.count(c.id) || (c.gain.empty() && c.gainDb == 0) || c.midi) continue; int64_t a = c.start / 128 * 128, b = (c.end() + 127) / 128 * 128 + 1; Curve v = l->pts.empty() ? Curve{{a, now}, {b, now}} : copyCurve(l->pts, a, b), g = c.gain; straightenCurve(v, a, b); straightenCurve(g, INT64_MIN, INT64_MAX); for (auto& p : g) p.t += c.start; Curve o = v; for (auto& p : g) if (p.t > a && p.t < b) anchorCurve(o, p.t); for (auto& p : o) p.v = std::max(kMinDb, p.v + c.gainDb + curveAt(g, p.t, 0)); pasteCurve(l->pts, o, a, b, now); c.gain.clear(); c.gainDb = 0; any = true; } }
  return any || fail(e, "These clips have no gain to convert.");
}
bool volumeToGain(Edit& e) {
  bool any = false; for (auto& [tid, ids] : chosen(e)) { auto* q = e.s.track(tid)->lane("vol"); if (!q || q->pts.empty()) continue; auto& t = *e.own(tid); auto* l = t.lane("vol"); Curve was = l->pts; straightenCurve(was, INT64_MIN, INT64_MAX);
    for (auto& c : t.clips()) { if (!ids.count(c.id) || c.midi) continue; int64_t a = c.start / 128 * 128, b = (c.end() + 127) / 128 * 128 + 1; Curve v = copyCurve(was, a, b), g = c.gain; straightenCurve(g, INT64_MIN, INT64_MAX); for (auto& p : v) p.t -= c.start; Curve o = v; for (auto& p : g) if (p.t > a - c.start && p.t < b - c.start) anchorCurve(o, p.t); for (auto& p : o) p.v = std::clamp(p.v + curveAt(g, p.t, 0), kMinDb, 36.f); tidyCurve(o); c.gain = o; pasteCurve(l->pts, {{a, 0}, {b, 0}}, a, b, t.volDb); any = true; } }
  return any || fail(e, "There is no volume automation under these clips.");
}

// ---- Fades
static void setOwn(Clip& c, bool in, const std::vector<float>& own) { const char* k = in ? "fadeIn" : "fadeOut"; c.extra = withoutKey(c.extra, k); if (own.size() > 1) { Json a = Json::array(); for (float v : own) a.push(v); c.extra.set(k, Json::object().set("own", a)); } }
static void fadeOne(Clip& c, bool in, Fade f, const std::vector<float>& own) { f.len = std::clamp<int64_t>(f.len, 0, c.len); (in ? c.in : c.out) = f; auto& o = in ? c.out : c.in; o.len = std::min(o.len, c.len - f.len); setOwn(c, in, f.len ? own : std::vector<float>{}); }
// The same inside a playlist: a crossfade on the other end keeps its room.
static void fadeAt(std::vector<Clip>& v, size_t k, bool in, Fade f, const std::vector<float>& own) { bool other = in ? k + 1 < v.size() && crossed(v[k], v[k + 1]) : k && crossed(v[k - 1], v[k]); if (other) f.len = std::min(f.len, v[k].len - (in ? v[k].out.len : v[k].in.len)); fadeOne(v[k], in, f, own); }
bool setFade(Edit& e, Id id, bool in, Fade f, const std::vector<float>& own) {
  const Track* tr; auto* c = findClip(e.s, id, &tr); if (!c) return false; if (c->lock) return fail(e, "This clip is locked."); int64_t edge = in ? c->start : c->end(); bool any = false;
  for (Id t : groupMates(e.s, tr->id, false)) { auto* x = e.s.track(t); Id one = t == tr->id ? id : 0; if (!one) for (auto& y : x->clips()) if (!y.lock && (in ? y.start : y.end()) == edge) one = y.id; if (!one) continue; auto& v = e.own(t)->clips(); size_t k = indexOf(v, one); if (k == v.size()) continue; if (in && k && crossed(v[k - 1], v[k])) openCross(e.s, v[k - 1], v[k], crossCut(v[k - 1], v[k])); if (!in && k + 1 < v.size() && crossed(v[k], v[k + 1])) openCross(e.s, v[k], v[k + 1], crossCut(v[k], v[k + 1])); Fade& now = in ? v[k].in : v[k].out; if (now == f && own.empty()) continue; fadeAt(v, k, in, f, own); any = true; } return any;
}
static bool cross(Edit& e, std::vector<Clip>& v, size_t k, int64_t from, int64_t to, Fade out, Fade in, const std::vector<float>& oo = {}, const std::vector<float>& oi = {}) {
  if (k + 1 >= v.size()) return false; Clip l = v[k], r = v[k + 1]; if (l.lock || r.lock) return fail(e, "This clip is locked."); if (crossed(l, r)) openCross(e.s, l, r, crossCut(l, r)); if (l.end() != r.start || l.midi || r.midi) return false; int64_t cut = r.start, lo, hi, z; clipReach(e.s, l, z, hi); clipReach(e.s, r, lo, z);
  from = std::clamp(from, std::max({lo, l.start + 1, l.start + l.in.len}), cut); to = std::clamp(to, cut, std::min({hi, r.end() - 1, r.end() - r.out.len})); if (to - from < 8) return fail(e, "There is no spare audio beyond the cut to crossfade with. Trim the clips back a little first.");
  trimClip(e.s, l, l.start, to); trimClip(e.s, r, from, r.end()); l.out = {to - from, out.shape}; r.in = {to - from, in.shape}; setOwn(l, false, oo); setOwn(r, true, oi); r.extra.set("xfade", cut - from); v[k] = l; v[k + 1] = r; return true;
}
bool makeCrossfade(Edit& e, Id left, Id right, int64_t from, int64_t to, Shape out, Shape in) {
  const Track* tr; auto* c = findClip(e.s, left, &tr); if (!c) return false; auto& v = tr->clips(); size_t k = indexOf(v, left); if (k + 1 >= v.size() || v[k + 1].id != right) return false; int64_t cut = crossed(v[k], v[k + 1]) ? crossCut(v[k], v[k + 1]) : v[k].end(); bool any = false;
  for (Id t : groupMates(e.s, tr->id, false)) { auto& w = e.s.track(t)->clips(); for (size_t i = 0; i + 1 < w.size(); ++i) if ((crossed(w[i], w[i + 1]) ? crossCut(w[i], w[i + 1]) : w[i].end() == w[i + 1].start ? w[i].end() : -1) == cut) { any |= cross(e, e.own(t)->clips(), i, from, to, {0, out}, {0, in}); break; } } if (any) e.msg.clear(); return any;
}
bool fadeSelection(Edit& e, const FadeOpts& o) {
  if (!e.sel.range()) return fail(e, "Select the start or end of a clip, or across a cut, to fade it."); int64_t a = e.sel.a, b = e.sel.b; bool any = false; if (!e.sel.clips.empty()) return batchFades(e, o); auto ids = chosen(e);
  for (auto& [t, in] : ids) { auto& v = e.own(t)->clips(); for (size_t k = 0; k < v.size(); ++k) { if (!in.count(v[k].id)) continue; bool next = k + 1 < v.size() && in.count(v[k + 1].id); int64_t cut = next ? crossed(v[k], v[k + 1]) ? crossCut(v[k], v[k + 1]) : v[k].end() == v[k + 1].start ? v[k].end() : -1 : -1;
      if (cut > a && cut < b && v[k].start < a && v[k + 1].end() > b) { any |= cross(e, v, k, a, b, {0, o.crossOut}, {0, o.crossIn}, o.ownOut, o.ownIn); ++k; continue; } auto& c = v[k]; bool touchL = k && crossed(v[k - 1], c), touchR = k + 1 < v.size() && crossed(c, v[k + 1]);
      if (a <= c.start && b > c.start && b < c.end() && !touchL) { fadeAt(v, k, true, {b - c.start, o.inShape}, o.ownIn); any = true; } else if (a > c.start && a < c.end() && b >= c.end() && !touchR) { fadeAt(v, k, false, {c.end() - a, o.outShape}, o.ownOut); any = true; } } }
  return any || fail(e, "Select the start or end of a clip, or across a cut, to fade it.");
}
bool batchFades(Edit& e, const FadeOpts& o) {
  bool any = false; for (auto& [t, in] : chosen(e)) { auto& v = e.own(t)->clips();
    for (size_t k = 0; k < v.size(); ++k) { if (!in.count(v[k].id)) continue; bool x = k + 1 < v.size() && crossed(v[k], v[k + 1]), pairs = k + 1 < v.size() && in.count(v[k + 1].id) && (x || v[k].end() == v[k + 1].start), xl = k && crossed(v[k - 1], v[k]), lj = k && in.count(v[k - 1].id) && v[k - 1].end() == v[k].start;
      if (o.makeIn && !xl && !(lj && o.makeCross) && (!o.onlyExisting || v[k].in.len)) { fadeAt(v, k, true, {std::min(o.in, v[k].len / 2), o.inShape}, o.ownIn); any = true; }
      if (pairs && o.makeCross && (!o.onlyExisting || x)) { int64_t cut = x ? crossCut(v[k], v[k + 1]) : v[k].end(), f = o.place < 0 ? cut - o.cross : o.place > 0 ? cut : cut - o.cross / 2; if (cross(e, v, k, f, f + o.cross, {0, o.crossOut}, {0, o.crossIn})) { any = true; continue; } } else if (x) continue;
      if (o.makeOut && (!o.onlyExisting || v[k].out.len)) { fadeAt(v, k, false, {std::min(o.out, v[k].len - v[k].in.len), o.outShape}, o.ownOut); any = true; } } }
  if (any) e.msg.clear(); return any;
}
bool fadeToCursor(Edit& e, bool in, Shape sh) { int64_t x = e.sel.a; bool any = false; std::vector<Id> ids; for (auto& t : e.s.tracks) if (e.sel.tracks.count(t->id)) for (auto& c : t->clips()) if (c.start < x && c.end() > x) ids.push_back(c.id); for (Id id : ids) { auto* c = findClip(e.s, id); any |= setFade(e, id, in, {in ? x - c->start : c->end() - x, sh}); } return any || fail(e, "Put the cursor inside a clip first."); }
bool removeFades(Edit& e) {
  bool any = false; for (auto& [t, in] : chosen(e)) { auto& v = e.own(t)->clips(); for (size_t k = 0; k < v.size(); ++k) { if (!in.count(v[k].id)) continue; if (k && crossed(v[k - 1], v[k])) { openCross(e.s, v[k - 1], v[k], crossCut(v[k - 1], v[k])); any = true; } if (k + 1 < v.size() && crossed(v[k], v[k + 1])) { openCross(e.s, v[k], v[k + 1], crossCut(v[k], v[k + 1])); any = true; } if (v[k].in.len || v[k].out.len) { fadeOne(v[k], true, {}, {}); fadeOne(v[k], false, {}, {}); any = true; } } } return any || fail(e, "These clips have no fades.");
}

// ---- Time for the whole session
// Beats b0..b1 of the old timeline become `ins` beats of the tempo at b0. Bars after it keep starting where the music does; a leftover part of a bar gets its own metre.
static bool retime(Session& s, double b0, double b1, double ins) {
  auto& m = *s.tempo; std::vector<TempoPoint> tp; double d = ins - (b1 - b0), at0 = m.bpmAt(b0), at1 = m.bpmAt(b1); bool ramp0 = false, ramp1 = false; for (auto& p : m.tempos()) { if (p.beat < b0) ramp0 = p.ramp; if (p.beat <= b1) ramp1 = p.ramp; }
  for (auto& p : m.tempos()) if (p.beat < b0) tp.push_back(p); bool flat = !ramp0 && !ramp1 && at0 == at1 && !tp.empty(); if (!flat) { if (tp.empty() || ramp0 || ins > 0) tp.push_back({b0, at0, false}); tp.push_back({b0 + ins, at1, ramp1}); } for (auto& p : m.tempos()) if (p.beat > b1) { auto q = p; q.beat += d; tp.push_back(q); }
  int bar = m.barAt(b0); double s0 = m.barStart(bar); int e = m.barAt(b1); if (m.barStart(e) < b1 - 1e-6) ++e; double left = (b0 - s0) + ins + (m.barStart(e) - b1); auto sig = m.meterAtBar(bar); double len = sig.num * 4.0 / sig.den; int whole = int(std::floor(left / len + 1e-6)); double rest = left - whole * len; bool exact = true;
  std::vector<MeterPoint> mp; for (auto& x : m.meters()) if (x.bar < bar) mp.push_back(x); mp.push_back({bar, sig.num, sig.den}); int to = bar + whole; if (rest > 1e-4) { exact = false; for (int den = sig.den; den <= 64; den *= 2) { double n = rest * den / 4; if (std::fabs(n - std::round(n)) < 1e-4 && n <= 64.5 && n >= .5) { mp.push_back({to, int(std::round(n)), den}); exact = true; break; } } if (exact) ++to; else if (rest > len / 2) ++to; }
  auto after = m.meterAtBar(e); mp.push_back({to, after.num, after.den}); for (auto& x : m.meters()) if (x.bar > e) mp.push_back({x.bar + to - e, x.num, x.den}); std::vector<MeterPoint> t; for (auto& x : mp) { if (!t.empty() && t.back().bar == x.bar) t.pop_back(); if (t.empty() || t.back().num != x.num || t.back().den != x.den) t.push_back(x); }
  s.tempo = std::make_shared<TempoMap>(tp, t, s.rate); return exact;
}
static const char* kBars = "The bar lines after this point no longer match the music, because the length is not a whole number of notes.";
bool insertTime(Edit& e, int64_t at, int64_t len) {
  auto& s = e.s; if (len <= 0) return fail(e, "Select how much time to insert first."); auto tempo = s.tempo; double b = beatAt(*tempo, at);
  for (size_t k = 0; k < s.tracks.size(); ++k) { auto& t = *e.own(s.tracks[k]->id); for (auto& l : t.lists) { openCrossesAt(s, l.clips, at, at); std::vector<Clip> o; for (auto& c : l.clips) { if (c.start < at && c.end() > at) { o.push_back(sliceClip(s, c, c.start, at)); Clip r = sliceClip(s, c, at, c.end()); r.id = s.newId(); r.start += len; o.push_back(r); } else { if (c.start >= at) c.start += len; o.push_back(c); } } l.clips = std::move(o); sortClips(l.clips); } for (auto& l : t.autos) shiftCurve(l.pts, at, len); }
  for (auto& m : s.markers) if (m.t >= at) m.t += len; else if (m.t + m.len > at) m.len += len; if (!retime(s, b, b, double(len) / s.rate * tempo->bpmAt(b) / 60)) e.msg = kBars; e.sel.clips.clear(); e.sel.a = at; e.sel.b = at + len; return true;
}
bool cutTime(Edit& e, int64_t a, int64_t b) {
  auto& s = e.s; if (b <= a) return fail(e, "Select the time to remove first."); auto tempo = s.tempo; double b0 = beatAt(*tempo, a), b1 = beatAt(*tempo, b); int64_t d = b - a;
  for (size_t k = 0; k < s.tracks.size(); ++k) { auto& t = *e.own(s.tracks[k]->id); for (auto& l : t.lists) { clearRange(s, l.clips, a, b); for (auto& c : l.clips) if (c.start >= b) c.start -= d; } for (auto& l : t.autos) shiftCurve(l.pts, b, -d); }
  std::erase_if(s.markers, [&](auto& m) { return m.t >= a && m.t < b && m.t + m.len <= b && m.t > a; }); for (auto& m : s.markers) { auto map = [&](int64_t t) { return t <= a ? t : t >= b ? t - d : a; }; int64_t x = map(m.t), y = map(m.t + m.len); m.t = x; m.len = y - x; } if (!retime(s, b0, b1, 0)) e.msg = kBars; e.sel.clips.clear(); e.sel.b = e.sel.a = a; return true;
}
} // namespace daw
