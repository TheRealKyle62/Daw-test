#include "core/tracks.h"
#include "core/autowrite.h"
#include <algorithm>
#include <cctype>
#include <map>
#include <sstream>
namespace daw {
const char* kindName(TrackKind k) { static const char* n[] = {"Audio", "MIDI", "Instrument", "Aux", "Master", "VCA", "Folder", "Video"}; return n[std::clamp(int(k), 0, 7)]; }
bool isRoutingFolder(const Track& t) { return t.kind == TrackKind::Folder && t.extra["routing"].b(); }
bool isFrozen(const Track& t) { return t.extra["freeze"].isObj(); }
const std::vector<uint32_t>& trackPalette() {
  static const std::vector<uint32_t> v{0xff6a9fb5, 0xff5b8fd6, 0xff7a7fe0, 0xff9b78d8, 0xffc074c9, 0xffd9709f, 0xffdf6f6f, 0xffe0865a, 0xffdba04c, 0xffcdb84f, 0xffa3b955, 0xff74b566, 0xff55b287, 0xff4fb0a8, 0xff57a9c9, 0xff8b98a8, 0xff3f6f93, 0xff5a5fa8, 0xff8a559b, 0xffa3506b, 0xffa8623c, 0xff8f7d33, 0xff4f7f47, 0xff3a7a74};
  return v;
}
std::string freeName(const Session& s, const std::string& base) { for (int k = 1;; ++k) { std::string n = base + " " + std::to_string(k); if (std::none_of(s.tracks.begin(), s.tracks.end(), [&](auto& t) { return t->name == n; })) return n; } }
static int aboveMaster(const Session& s) { Id m = mainMaster(s); int k = m ? s.trackIndex(m) : -1; return k < 0 ? int(s.tracks.size()) : k; }

std::vector<Id> newTracks(Session& s, const NewTracks& n, int at) {
  std::vector<Id> ids; if (at < 0 || at > int(s.tracks.size())) at = n.kind == TrackKind::Master ? int(s.tracks.size()) : aboveMaster(s);
  int used = int(s.tracks.size());
  for (int k = 0; k < std::clamp(n.count, 0, 500); ++k) {
    Track t; t.kind = n.kind; t.channels = std::clamp(n.channels, 1, 16); t.ticks = n.ticks; t.out = n.out;
    std::string base = n.name.empty() ? kindName(n.kind) : n.name;
    t.name = n.name.empty() ? n.kind == TrackKind::Master && !mainMaster(s) ? "Master" : freeName(s, base) : n.count > 1 ? n.name + " " + std::to_string(k + 1) : n.name;
    t.color = n.kind == TrackKind::Master ? 0xffb9a15a : trackPalette()[size_t(used++) % 16];
    if (n.kind == TrackKind::Folder && n.routing) t.extra.set("routing", true);
    if (!n.instrument.empty()) t.inserts.push_back({s.newId(), n.instrument});
    if (n.kind == TrackKind::Vca) t.color = 0xffc58a5a;
    Id id = s.add(std::move(t), at++).id; ids.push_back(id);
  }
  if (n.folder) putInFolder(s, ids, n.folder);
  return ids;
}
void renewIds(Session& s, Track& t) {
  auto swap = [&](const std::string& a, const std::string& b) {
    for (auto& l : t.autos) if (l.target.rfind(a, 0) == 0) l.target = b + l.target.substr(a.size());
    auto m = modulators(t); bool any = false; for (auto& x : m) if (x.target.rfind(a, 0) == 0) { x.target = b + x.target.substr(a.size()); any = true; } if (any) setModulators(t, m);
  };
  // Two rounds through a name nothing uses, so a new id equal to another old id cannot mix lanes up.
  std::vector<std::pair<std::string, std::string>> two;
  for (auto& i : t.inserts) { Id n = s.newId(); swap("ins:" + std::to_string(i.id) + ":", "#ins:" + std::to_string(n) + ":"); two.push_back({"#ins:" + std::to_string(n) + ":", "ins:" + std::to_string(n) + ":"}); i.id = n; }
  for (auto& x : t.sends) { Id n = s.newId(); swap("send:" + std::to_string(x.id) + ":", "#send:" + std::to_string(n) + ":"); two.push_back({"#send:" + std::to_string(n) + ":", "send:" + std::to_string(n) + ":"}); x.id = n; }
  for (auto& [a, b] : two) swap(a, b);
  if (auto m = modulators(t); !m.empty()) { for (auto& x : m) x.id = s.newId(); setModulators(t, m); }
  std::map<Id, Id> groups; for (auto& l : t.lists) { l.id = s.newId(); for (auto& c : l.clips) { c.id = s.newId(); if (c.group) { auto& g = groups[c.group]; if (!g) g = s.newId(); c.group = g; } } }
}
std::vector<Id> duplicateTracks(Session& s, const std::vector<Id>& ids, const CopyTracks& o) {
  std::set<Id> want(ids.begin(), ids.end()); std::vector<Id> out, order; for (auto& t : s.tracks) if (want.count(t->id)) order.push_back(t->id);
  for (int c = 0; c < std::max(1, o.copies); ++c) {
    std::map<Id, Id> made; // so a copied folder holds the copies, and sends between copied tracks stay among them
    for (Id id : order) {
      auto* src = s.track(id); Track t = *src; t.id = 0; t.solo = t.arm = false; t.name = freeName(s, src->name + " copy");
      if (o.copies == 1 && std::none_of(s.tracks.begin(), s.tracks.end(), [&](auto& x) { return x->name == src->name + " copy"; })) t.name = src->name + " copy";
      if (!o.clips) t.lists.assign(1, Playlist{}), t.list = 0, t.extra.set("freeze", Json());
      if (!o.inserts) for (auto& i : t.inserts) std::erase_if(t.autos, [&](auto& l) { return l.target.rfind("ins:" + std::to_string(i.id) + ":", 0) == 0; });
      if (!o.inserts) t.inserts.clear();
      if (!o.sends) for (auto& x : t.sends) std::erase_if(t.autos, [&](auto& l) { return l.target.rfind("send:" + std::to_string(x.id) + ":", 0) == 0; });
      if (!o.sends) t.sends.clear();
      if (!o.automation) t.autos.clear();
      renewIds(s, t); int at = s.trackIndex(id) + 1; if (order.size() > 1) at = s.trackIndex(out.size() > size_t(c) * order.size() ? out.back() : order.back()) + 1;
      if (t.kind == TrackKind::Folder && order.size() == 1) at = s.trackIndex(id); // a folder copied without its tracks goes above, never between it and them
      Id n = s.add(std::move(t), at).id; made[id] = n; out.push_back(n);
    }
    for (auto& [a, b] : made) { auto* t = s.edit(b); auto to = [&](Id& x) { if (auto f = made.find(x); f != made.end()) x = f->second; }; to(t->folder); to(t->vca); to(t->out); for (auto& x : t->outs) to(x); for (auto& x : t->sends) to(x.dest); for (auto& i : t->inserts) to(i.side); }
  }
  return out;
}
bool deleteTracks(Session& s, const std::set<Id>& want, bool inside) {
  std::set<Id> ids; for (Id i : want) if (s.track(i)) { ids.insert(i); if (inside) for (Id c : tracksInside(s, i)) ids.insert(c); }
  if (ids.empty()) return false;
  std::map<Id, Id> up; for (Id i : ids) up[i] = s.track(i)->folder; auto climb = [&](Id f) { for (int k = 0; k < 64 && ids.count(f); ++k) f = up[f]; return f; };
  std::erase_if(s.tracks, [&](auto& t) { return ids.count(t->id); }); std::erase_if(s.markers, [&](auto& m) { return m.track && ids.count(m.track); });
  std::vector<Id> all; for (auto& t : s.tracks) all.push_back(t->id);
  for (Id i : all) {
    const Track& t = *s.track(i); auto gone = [&](Id x) { return x && ids.count(x); }; bool hit = gone(t.out) || gone(t.folder) || gone(t.vca);
    for (Id o : t.outs) hit |= gone(o); for (auto& x : t.sends) hit |= gone(x.dest); for (auto& x : t.inserts) hit |= gone(x.side); auto mods = modulators(t); for (auto& m : mods) hit |= m.follow && gone(m.source);
    bool bus = t.input.rfind("bus:", 0) == 0 && gone(Id(strtoull(t.input.c_str() + 4, nullptr, 10))); if (!hit && !bus) continue;
    Track& e = *s.edit(i); if (gone(e.folder)) e.folder = climb(e.folder); if (gone(e.out)) { e.out = 0; for (Id f = e.folder; f; f = s.track(f)->folder) if (isRoutingFolder(*s.track(f))) { e.out = f; break; } } if (gone(e.vca)) e.vca = 0; if (bus) e.input.clear();
    std::erase_if(e.outs, gone); for (auto& x : e.inserts) if (gone(x.side)) x.side = 0; if (!mods.empty()) { std::erase_if(mods, [&](auto& m) { return m.follow && gone(m.source); }); setModulators(e, mods); }
    for (size_t k = 0; k < e.sends.size();) if (gone(e.sends[k].dest)) { std::string p = "send:" + std::to_string(e.sends[k].id) + ":"; std::erase_if(e.autos, [&](auto& l) { return l.target.rfind(p, 0) == 0; }); e.sends.erase(e.sends.begin() + long(k)); } else ++k;
  }
  return true;
}

static bool isInside(const Session& s, Id track, Id folder) { auto* t = s.track(track); for (int k = 0; t && k < 64; ++k) { if (t->folder == folder) return folder != 0; t = s.track(t->folder); } return false; }
std::vector<Id> tracksInside(const Session& s, Id folder) { std::vector<Id> v; if (folder) for (auto& t : s.tracks) if (isInside(s, t->id, folder)) v.push_back(t->id); return v; }
int folderDepth(const Session& s, const Track& t) { int d = 0; for (auto* x = s.track(t.folder); x && d < 64; x = s.track(x->folder)) ++d; return d; }
static void setFolder(Session& s, Id id, Id folder) {
  auto* t = s.track(id); if (!t || t->folder == folder) return; auto carrier = [&](Id f) { for (int k = 0; f && k < 64; ++k) { auto* x = s.track(f); if (!x) break; if (isRoutingFolder(*x)) return f; f = x->folder; } return Id(0); };
  Id was = carrier(t->folder), now = carrier(folder); auto* e = s.edit(id); e->folder = folder;
  if (e->audible() || isRoutingFolder(*e)) { if (e->out == was || e->out == 0) e->out = now; }
}
bool moveTracks(Session& s, const std::vector<Id>& ids, Id before, Id folder) {
  std::set<Id> tops, all; for (Id i : ids) if (s.track(i)) tops.insert(i); for (Id i : ids) for (Id x : ids) if (isInside(s, i, x)) tops.erase(i);
  for (Id i : tops) { if (i == folder || isInside(s, folder, i) || i == before) return false; all.insert(i); for (Id c : tracksInside(s, i)) all.insert(c); }
  if (all.empty() || all.count(before) || (folder && (!s.track(folder) || s.track(folder)->kind != TrackKind::Folder))) return false;
  std::vector<TrackPtr> moved, rest; for (auto& t : s.tracks) (all.count(t->id) ? moved : rest).push_back(t);
  size_t at = rest.size(); if (before) for (size_t k = 0; k < rest.size(); ++k) if (rest[k]->id == before) at = k;
  rest.insert(rest.begin() + long(at), moved.begin(), moved.end()); s.tracks = std::move(rest); for (Id i : tops) setFolder(s, i, folder); return true;
}
bool putInFolder(Session& s, const std::vector<Id>& ids, Id folder) {
  if (!folder) { for (Id i : ids) if (auto* t = s.track(i); t && t->folder) { Id f = t->folder, up = s.track(f) ? s.track(f)->folder : 0; auto in = tracksInside(s, f); std::set<Id> mine{i}; for (Id c : tracksInside(s, i)) mine.insert(c); Id last = f; for (Id c : in) if (!mine.count(c)) last = c; int at = s.trackIndex(last) + 1; while (at < int(s.tracks.size()) && mine.count(s.tracks[size_t(at)]->id)) ++at; if (!moveTracks(s, {i}, at < int(s.tracks.size()) ? s.tracks[size_t(at)]->id : 0, up)) return false; } return true; }
  std::set<Id> mine(ids.begin(), ids.end()); for (Id i : ids) for (Id c : tracksInside(s, i)) mine.insert(c);
  Id last = folder; for (Id c : tracksInside(s, folder)) if (!mine.count(c)) last = c; int at = s.trackIndex(last) + 1; while (at < int(s.tracks.size()) && mine.count(s.tracks[size_t(at)]->id)) ++at;
  return moveTracks(s, ids, at < int(s.tracks.size()) ? s.tracks[size_t(at)]->id : 0, folder);
}
Id folderAround(Session& s, const std::vector<Id>& ids, const std::string& name, bool routing) {
  int first = int(s.tracks.size()); Id parent = 0; for (Id i : ids) if (int k = s.trackIndex(i); k >= 0 && k < first && s.track(i)->kind != TrackKind::Master) { first = k; parent = s.track(i)->folder; } if (first >= int(s.tracks.size())) return 0;
  std::vector<Id> in; for (Id i : ids) if (auto* t = s.track(i); t && t->kind != TrackKind::Master) in.push_back(i);
  NewTracks n; n.kind = TrackKind::Folder; n.routing = routing; n.name = name.empty() ? freeName(s, "Folder") : name; Id f = newTracks(s, n, first)[0]; setFolder(s, f, parent); putInFolder(s, in, f); return f;
}
bool isShown(const Session& s, const Track& t) { if (t.hidden) return false; auto* f = s.track(t.folder); for (int k = 0; f && k < 64; ++k) { if (f->hidden || f->extra["closed"].b()) return false; f = s.track(f->folder); } return true; }

void setSolo(Session& s, const std::set<Id>& ids, bool on, SoloClick how) {
  std::vector<std::pair<Id, bool>> ch; for (auto& t : s.tracks) { bool want = ids.count(t->id) ? on : how == SoloClick::Only && on ? false : t->solo; if (want != t->solo) ch.push_back({t->id, want}); } for (auto& [i, v] : ch) s.edit(i)->solo = v;
}
bool anySolo(const Session& s) { return std::any_of(s.tracks.begin(), s.tracks.end(), [](auto& t) { return t->solo; }); }
bool anyMute(const Session& s) { return std::any_of(s.tracks.begin(), s.tracks.end(), [](auto& t) { return t->mute; }); }
void clearSolos(Session& s) { std::vector<Id> v; for (auto& t : s.tracks) if (t->solo) v.push_back(t->id); for (Id i : v) s.edit(i)->solo = false; }
void clearMutes(Session& s) { std::vector<Id> v; for (auto& t : s.tracks) if (t->mute) v.push_back(t->id); for (Id i : v) s.edit(i)->mute = false; }

const std::vector<HeightStep>& trackHeights() { static const std::vector<HeightStep> v{{"Micro", 22}, {"Mini", 34}, {"Small", 52}, {"Medium", 84}, {"Large", 132}, {"Jumbo", 220}, {"Extreme", 380}}; return v; }
void setHeights(Session& s, const std::set<Id>& ids, int px) { px = std::clamp(px, 18, 1200); for (Id i : ids) if (auto* t = s.edit(i)) t->height = px; }
int fitHeight(const Session& s, int windowPx) { int n = 0; for (auto& t : s.tracks) n += isShown(s, *t); return n ? std::clamp(windowPx / n, trackHeights().front().px, 1200) : trackHeights()[3].px; }

static std::string lower(std::string x) { for (auto& c : x) c = char(tolower(static_cast<unsigned char>(c))); return x; }
bool trackMatches(const Session&, const Track& t, const std::string& query) {
  std::string hay = lower(t.name + " " + kindName(t.kind) + " " + t.comment); std::istringstream in(lower(query)); std::string w;
  auto state = [&](const std::string& q) { return (q == "muted" && t.mute) || (q == "soloed" && t.solo) || (q == "armed" && t.arm) || (q == "hidden" && t.hidden) || (q == "inactive" && !t.active) || (q == "frozen" && isFrozen(t)) || (q == "empty" && t.kind == TrackKind::Audio && t.clips().empty()); };
  while (in >> w) if (!state(w) && hay.find(w) == std::string::npos) return false;
  return true;
}

static std::vector<Id*> destsOf(Track& t) { std::vector<Id*> v{&t.out}; for (auto& o : t.outs) v.push_back(&o); for (auto& x : t.sends) v.push_back(&x.dest); for (auto& i : t.inserts) v.push_back(&i.side); return v; }
Json trackPreset(const Session& s, const Track& src) {
  Track t = src; t.lists.assign(1, Playlist{}); t.list = 0; t.solo = t.arm = t.mute = t.monitor = false; t.folder = t.vca = 0; t.extra.set("freeze", Json()); for (auto& l : t.autos) l.pts.clear(); std::erase_if(t.autos, [](auto& l) { return !l.show; });
  Json names = Json::object(); for (Id* d : destsOf(t)) if (auto* x = s.track(*d)) names.set(std::to_string(*d), x->name);
  return Json::object().set("format", "daw-track").set("version", 1).set("name", src.name).set("track", trackToJson(t)).set("names", names);
}
static void rewire(const Session& s, Track& t, Id self, const Json& names, std::vector<std::string>* missing) {
  for (Id* d : destsOf(t)) {
    if (!*d || isDeviceOut(*d)) continue; std::string want = names[std::to_string(*d)].s(); auto* here = s.track(*d); Id to = here && here->name == want && *d != self ? *d : 0;
    if (!to) for (auto& x : s.tracks) if (x->name == want && x->id != self && carriesAudio(*x)) { to = x->id; break; }
    if (to && self && wouldFeedBack(s, self, to)) to = 0; if (!to && missing && !want.empty()) missing->push_back(want); *d = to;
  }
  std::erase(t.outs, Id(0)); for (size_t k = 0; k < t.sends.size();) if (!t.sends[k].dest) t.sends.erase(t.sends.begin() + long(k)); else ++k;
}
bool applyTrackPreset(Session& s, Id id, const Json& j, std::vector<std::string>* missing) {
  if (j["format"].s() != "daw-track" || !s.track(id)) return false; Track p = trackFromJson(j["track"]); Track* t = s.edit(id);
  if (p.channels != t->channels && t->clips().empty()) t->channels = p.channels;
  rewire(s, p, id, j["names"], missing); renewIds(s, p); t = s.edit(id);
  t->volDb = p.volDb; t->pan = p.pan; t->color = p.color; t->out = p.out; t->outs = p.outs; t->inserts = p.inserts; t->sends = p.sends; t->autos = p.autos; t->autoMode = p.autoMode; t->delay = p.delay; t->comment = p.comment; t->extra.set("mods", p.extra["mods"]).set("dualPan", p.extra["dualPan"]).set("panR", p.extra["panR"]); return true;
}
Id trackFromPreset(Session& s, const Json& j, int at, std::vector<std::string>* missing) {
  if (j["format"].s() != "daw-track") return 0; Track p = trackFromJson(j["track"]); NewTracks n; n.kind = p.kind; n.channels = p.channels; n.ticks = p.ticks; n.routing = isRoutingFolder(p); n.name = freeName(s, j["name"].s("Track"));
  Id id = newTracks(s, n, at)[0]; applyTrackPreset(s, id, j, missing); return id;
}
} // namespace daw
