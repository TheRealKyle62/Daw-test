// Playlists, takes and comping.
#include "core/edit.h"
#include <algorithm>
namespace daw {
static bool ok(const Track* t, int k) { return t && k >= 0 && k < int(t->lists.size()); }
bool isComp(const Track& t, int k) { if (!ok(&t, k)) return false; for (auto& c : t.extra["comps"].arr()) if (Id(c.i()) == t.lists[size_t(k)].id) return true; return false; }
int compTarget(const Track& t) { Id want = Id(t.extra["target"].i()); for (size_t k = 0; want && k < t.lists.size(); ++k) if (t.lists[k].id == want) return int(k); return t.list; }
bool setCompTarget(Edit& e, Id track, Id list) { auto* t = e.own(track); if (!t) return false; if (list) t->extra.set("target", list); else t->extra = withoutKey(t->extra, "target"); return true; }
int newPlaylist(Edit& e, Id track, bool copy, const std::string& name) {
  auto* t = e.own(track); if (!t) return -1; Playlist p; p.id = e.s.newId(); p.name = name.empty() ? t->name + "." + std::to_string(t->lists.size() + 1) : name; if (copy) { p.clips = t->clips(); for (auto& c : p.clips) c.id = e.s.newId(); }
  if (!t->lists[size_t(t->list)].id) t->lists[size_t(t->list)].id = e.s.newId(); t->lists.push_back(std::move(p)); t->list = int(t->lists.size()) - 1; e.sel.clips.clear(); return t->list;
}
bool choosePlaylist(Edit& e, Id track, int k) { auto* t = e.s.track(track); if (!ok(t, k) || t->list == k) return false; e.own(track)->list = k; e.sel.clips.clear(); return true; }
bool renamePlaylist(Edit& e, Id track, int k, const std::string& n) { if (!ok(e.s.track(track), k)) return false; e.own(track)->lists[size_t(k)].name = n; return true; }
bool ratePlaylist(Edit& e, Id track, int k, int stars) { if (!ok(e.s.track(track), k)) return false; e.own(track)->lists[size_t(k)].rating = std::clamp(stars, 0, 5); return true; }
bool deletePlaylist(Edit& e, Id track, int k) {
  auto* s = e.s.track(track); if (!ok(s, k)) return false; if (s->lists.size() < 2) { e.msg = "A track always keeps one playlist."; return false; } auto* t = e.own(track); Id gone = t->lists[size_t(k)].id; t->lists.erase(t->lists.begin() + k); if (t->list > k || t->list >= int(t->lists.size())) --t->list; if (Id(t->extra["target"].i()) == gone) t->extra = withoutKey(t->extra, "target"); e.sel.clips.clear(); return true;
}
bool promote(Edit& e, Id track, int from, int64_t a, int64_t b, int64_t cross) {
  auto* src = e.s.track(track); if (!ok(src, from) || b <= a) return false; std::vector<Clip> part = src->lists[size_t(from)].clips; Id take = src->lists[size_t(from)].id;
  openCrossesAt(e.s, part, a, b);
  std::vector<Clip> add; for (auto& c : part) if (c.start < b && c.end() > a) add.push_back(sliceClip(e.s, c, a, b)); if (add.empty()) { e.msg = "This take is empty there."; return false; }
  auto* t = e.own(track); int to = compTarget(*t);
  if (!isComp(*t, to)) { // a take plays: work on a copy, so no take is ever overwritten
    int n = 1; for (size_t k = 0; k < t->lists.size(); ++k) n += isComp(*t, int(k)); Id base = t->lists[size_t(to)].id; if (!base) base = t->lists[size_t(to)].id = e.s.newId(); t->list = to; to = newPlaylist(e, track, true, t->name + " comp" + (n > 1 ? " " + std::to_string(n) : "")); for (auto& c : t->lists[size_t(to)].clips) if (c.extra["take"].isNull()) c.extra.set("take", base); Json l = t->extra["comps"]; l.push(t->lists[size_t(to)].id); t->extra.set("comps", l); t->extra = withoutKey(t->extra, "target");
  } else if (from == to) { e.msg = "This is the comp itself. Drag over one of the takes."; return false; }
  auto& v = t->lists[size_t(to)].clips; for (auto& c : v) if (c.lock && c.start < b && c.end() > a) { e.msg = "A locked clip is in the way."; return false; } std::set<int64_t> edges; for (auto& c : add) { c.id = e.s.newId(); c.group = 0; if (c.extra["take"].isNull()) c.extra.set("take", take); edges.insert(c.start); edges.insert(c.end()); }
  placeClips(e.s, v, add); EditSel keep = e.sel; int now = t->list; t->list = to;
  for (int64_t x : edges) for (size_t k = 0; k + 1 < v.size(); ++k) if (v[k].end() == x && v[k + 1].start == x) { // straight on in the same take joins up; a change of take crossfades
    if (v[k].extra["take"].i() == v[k + 1].extra["take"].i() && healPair(v[k], v[k + 1])) v.erase(v.begin() + long(k) + 1); else if (cross > 0 && !v[k].midi) { std::string m = e.msg; int64_t w = std::min({cross, v[k].len, v[k + 1].len}); makeCrossfade(e, v[k].id, v[k + 1].id, x - w / 2, x - w / 2 + w, Shape::EqualPower, Shape::EqualPower); e.msg = m; } break; }
  t->list = now; e.sel = keep; e.sel.clips.clear(); return true;
}
std::vector<Span> usedSpans(const Track& t, int k) {
  std::vector<Span> v; if (!ok(&t, k)) return v; Id id = t.lists[size_t(k)].id; int c = compTarget(t); if (c == k || !isComp(t, c)) return v; for (auto& x : t.lists[size_t(c)].clips) if (Id(x.extra["take"].i()) == id) v.push_back({x.start, x.end()}); return v;
}
} // namespace daw
