#include "core/mix.h"
#include "core/autowrite.h"
#include <algorithm>
#include <functional>
#include <unordered_map>
namespace daw {
bool isCue(const Track& t) { return t.kind == TrackKind::Aux && t.extra["cue"].b(); }
bool carriesAudio(const Track& t) { return t.audible() || (t.kind == TrackKind::Folder && t.extra["routing"].b()); }
Id mainMaster(const Session& s) {
  Id other = 0; for (auto& t : s.tracks) if (t->kind == TrackKind::Master && t->active) { if (!t->out) return t->id; if (!other && isDeviceOut(t->out)) other = t->id; }
  return other;
}
Id masterOn(const Session& s, Id dest) { if (!dest) return mainMaster(s); Id main = mainMaster(s); for (auto& t : s.tracks) if (t->kind == TrackKind::Master && t->active && t->out == dest && t->id != main) return t->id; return 0; }
Id resolveDest(const Session& s, Id from, Id dest) {
  if (!dest) return mainMaster(s);
  Id m = masterOn(s, dest); return m && m != from ? m : dest;
}
bool isMutedByParents(const Session& s, const Track& t) {
  Id v = t.vca; for (int k = 0; v && k < 16; ++k) { auto* x = s.track(v); if (!x || x->kind != TrackKind::Vca) break; if (x->mute) return true; v = x->vca; }
  v = t.folder; for (int k = 0; v && k < 64; ++k) { auto* x = s.track(v); if (!x) break; if (x->mute && !carriesAudio(*x)) return true; v = x->folder; }
  return false;
}
namespace {
using Graph = std::unordered_map<Id, std::vector<Id>>;
void connect(const Session& s, const std::function<void(Id from, Id to)>& f) { // every way sound gets from one track to another
  for (auto& t : s.tracks) {
    Id me = t->id;
    if (t->kind != TrackKind::Vca && t->kind != TrackKind::Video && !(t->kind == TrackKind::Folder && !carriesAudio(*t))) {
      if (t->out || t->kind != TrackKind::Master) if (Id d = resolveDest(s, me, t->out)) f(me, d);
      for (Id o : t->outs) if (Id d = resolveDest(s, me, o)) f(me, d);
      for (auto& x : t->sends) if (Id d = resolveDest(s, me, x.dest)) f(me, d);
    }
    for (auto& i : t->inserts) if (i.side && i.side != me) f(i.side, me);
    for (auto& m : modulators(*t)) if (m.follow && m.source && m.source != me) f(m.source, me);
    if (t->monitor && t->input.rfind("bus:", 0) == 0) f(Id(strtoull(t->input.c_str() + 4, nullptr, 10)), me);
  }
}
}
std::vector<Id> loopThrough(const Session& s, Id from, Id to) {
  if (!to) to = mainMaster(s); if (!from || !to) return {}; if (from == to) return {to};
  Graph next; connect(s, [&](Id a, Id b) { next[a].push_back(b); });
  Id m = masterOn(s, to); if (m && m != from) to = m; // sound sent to a controlled bus passes its master fader first
  std::unordered_map<Id, Id> came{{to, 0}}; std::vector<Id> q{to};
  for (size_t k = 0; k < q.size(); ++k) {
    if (q[k] == from) { std::vector<Id> path; for (Id a = from; a; a = came[a]) path.push_back(a); std::reverse(path.begin(), path.end()); return path; }
    if (auto f = next.find(q[k]); f != next.end()) for (Id d : f->second) if (came.emplace(d, q[k]).second) q.push_back(d);
  }
  return {};
}
bool wouldFeedBack(const Session& s, Id from, Id to) { return !loopThrough(s, from, to).empty(); }
std::set<Id> feeders(const Session& s, Id track) {
  Graph prev; connect(s, [&](Id a, Id b) { prev[b].push_back(a); }); std::set<Id> seen; std::vector<Id> q{track};
  while (!q.empty()) { Id a = q.back(); q.pop_back(); if (auto f = prev.find(a); f != prev.end()) for (Id b : f->second) if (seen.insert(b).second) q.push_back(b); }
  return seen;
}

bool dualPan(const Track& t) { return t.channels == 2 && t.extra["dualPan"].b(); }
float panRight(const Track& t) { return std::clamp(t.extra["panR"].f(1), -1.f, 1.f); }
void setDualPan(Track& t, bool on) { if (on == dualPan(t)) return; t.extra.set("dualPan", on); if (on) { t.pan = -1; t.extra.set("panR", 1.0); } else t.pan = 0; }
void setPanRight(Track& t, float v) { t.extra.set("panR", double(std::clamp(v, -1.f, 1.f))); }
} // namespace daw
