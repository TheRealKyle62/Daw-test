// Inserts, sends, faders, channel copies and snapshots. Routing rules are in mix.cpp.
#include "core/mix.h"
#include "core/autowrite.h"
#include "core/tracks.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>
namespace daw {
static std::string insKey(Id i) { return "ins:" + std::to_string(i) + ":"; }
static std::string sendKey(Id i) { return "send:" + std::to_string(i) + ":"; }
static bool starts(const std::string& a, const std::string& b) { return a.rfind(b, 0) == 0; }
struct Carry { std::vector<AutoLane> lanes; std::vector<Modulator> mods; };
static Carry lift(Track& t, const std::string& key, bool take) { // what belongs to one insert or send
  Carry c; for (auto& l : t.autos) if (starts(l.target, key)) c.lanes.push_back(l); auto m = modulators(t); for (auto& x : m) if (starts(x.target, key)) c.mods.push_back(x);
  if (take) { std::erase_if(t.autos, [&](auto& l) { return starts(l.target, key); }); if (!c.mods.empty()) { std::erase_if(m, [&](auto& x) { return starts(x.target, key); }); setModulators(t, m); } }
  return c;
}
static void drop(Session& s, Track& t, Carry c, const std::string& from, const std::string& to) {
  for (auto& l : c.lanes) { l.target = to + l.target.substr(from.size()); t.autos.push_back(std::move(l)); }
  if (!c.mods.empty()) { auto m = modulators(t); for (auto& x : c.mods) { if (from != to) x.id = s.newId(); x.target = to + x.target.substr(from.size()); m.push_back(x); } setModulators(t, m); }
}
Insert* findInsert(Track& t, Id i) { for (auto& x : t.inserts) if (x.id == i) return &x; return nullptr; }
const Insert* findInsert(const Track& t, Id i) { for (auto& x : t.inserts) if (x.id == i) return &x; return nullptr; }
Id trackOfInsert(const Session& s, Id i) { for (auto& t : s.tracks) if (findInsert(*t, i)) return t->id; return 0; }
template <class V, class T> static void place(V& v, T x, int slot) { v.insert(v.begin() + std::clamp(slot, 0, int(v.size())), std::move(x)); }
template <class V> static int indexOf(const V& v, Id i) { for (size_t k = 0; k < v.size(); ++k) if (v[k].id == i) return int(k); return -1; }

Id addInsert(Session& s, Id track, const std::string& type, const std::string& name, int slot) { auto* c = s.track(track); if (!c || int(c->inserts.size()) >= kMaxInserts) return 0; Id id = s.newId(); Insert i; i.id = id; i.type = type; i.name = name; place(s.edit(track)->inserts, i, slot); return id; }
bool removeInsert(Session& s, Id track, Id ins) { auto* c = s.track(track); if (!c || indexOf(c->inserts, ins) < 0) return false; auto* t = s.edit(track); lift(*t, insKey(ins), true); std::erase_if(t->inserts, [&](auto& x) { return x.id == ins; }); return true; }
bool replaceInsert(Session& s, Id track, Id ins, const std::string& type, const std::string& name) { auto* c = s.track(track); int k = c ? indexOf(c->inserts, ins) : -1; if (k < 0) return false; removeInsert(s, track, ins); return addInsert(s, track, type, name, k) != 0; }
bool moveInsert(Session& s, Id from, Id ins, Id to, int slot) {
  auto *a = s.track(from), *b = s.track(to); int k = a ? indexOf(a->inserts, ins) : -1; if (k < 0 || !b) return false;
  if (from == to) { auto* t = s.edit(from); Insert x = t->inserts[size_t(k)]; if (slot > k) --slot; if (std::clamp(slot, 0, int(t->inserts.size()) - 1) == k) return false; t->inserts.erase(t->inserts.begin() + k); place(t->inserts, x, slot); return true; }
  if (int(b->inserts.size()) >= kMaxInserts) return false; auto* t = s.edit(from); Insert x = t->inserts[size_t(k)]; Carry c = lift(*t, insKey(ins), true); t->inserts.erase(t->inserts.begin() + k); if (x.side == to) x.side = 0;
  auto* d = s.edit(to); place(d->inserts, x, slot); drop(s, *d, std::move(c), insKey(ins), insKey(ins)); return true;
}
Id copyInsert(Session& s, Id from, Id ins, Id to, int slot) {
  auto *a = s.track(from), *b = s.track(to); int k = a ? indexOf(a->inserts, ins) : -1; if (k < 0 || !b || int(b->inserts.size()) >= kMaxInserts) return 0;
  Track src = *a; Insert x = src.inserts[size_t(k)]; Carry c = lift(src, insKey(ins), false); Id id = x.id = s.newId(); if (x.side == to) x.side = 0; auto* d = s.edit(to); place(d->inserts, x, slot); drop(s, *d, std::move(c), insKey(ins), insKey(id)); return id;
}
const Send* sendTo(const Track& t, Id dest) { for (auto& x : t.sends) if (x.dest == dest) return &x; return nullptr; }
Id addSend(Session& s, Id track, Id dest, bool pre, float db) { auto* c = s.track(track); if (!c || !dest || int(c->sends.size()) >= kMaxSends || wouldFeedBack(s, track, dest)) return 0; Id id = s.newId(); s.edit(track)->sends.push_back({id, dest, db, 0, pre, false}); return id; }
bool removeSend(Session& s, Id track, Id send) { auto* c = s.track(track); if (!c || indexOf(c->sends, send) < 0) return false; auto* t = s.edit(track); lift(*t, sendKey(send), true); std::erase_if(t->sends, [&](auto& x) { return x.id == send; }); return true; }
bool moveSend(Session& s, Id from, Id send, Id to, int slot) {
  auto *a = s.track(from), *b = s.track(to); int k = a ? indexOf(a->sends, send) : -1; if (k < 0 || !b) return false;
  if (from == to) { auto* t = s.edit(from); Send x = t->sends[size_t(k)]; if (slot > k) --slot; if (std::clamp(slot, 0, int(t->sends.size()) - 1) == k) return false; t->sends.erase(t->sends.begin() + k); place(t->sends, x, slot); return true; }
  if (int(b->sends.size()) >= kMaxSends || wouldFeedBack(s, to, a->sends[size_t(k)].dest)) return false; auto* t = s.edit(from); Send x = t->sends[size_t(k)]; Carry c = lift(*t, sendKey(send), true); t->sends.erase(t->sends.begin() + k); auto* d = s.edit(to); place(d->sends, x, slot); drop(s, *d, std::move(c), sendKey(send), sendKey(send)); return true;
}
Id copySend(Session& s, Id from, Id send, Id to, int slot) {
  auto *a = s.track(from), *b = s.track(to); int k = a ? indexOf(a->sends, send) : -1; if (k < 0 || !b || int(b->sends.size()) >= kMaxSends || wouldFeedBack(s, to, a->sends[size_t(k)].dest)) return 0;
  Track src = *a; Send x = src.sends[size_t(k)]; Carry c = lift(src, sendKey(send), false); Id id = x.id = s.newId(); auto* d = s.edit(to); place(d->sends, x, slot); drop(s, *d, std::move(c), sendKey(send), sendKey(id)); return id;
}

// Fader travel: straight lines between these points.
static const float kTravel[][2] = {{0, -90}, {.03f, -72}, {.08f, -54}, {.16f, -40}, {.27f, -30}, {.40f, -20}, {.58f, -10}, {.68f, -5}, {.78f, 0}, {.89f, 6}, {1, 12}};
constexpr int kTravelN = int(sizeof kTravel / sizeof *kTravel);
float faderPos(float db) { if (db <= kTravel[0][1]) return 0; if (db >= kTopDb) return 1; int k = 1; while (kTravel[k][1] < db) ++k; auto &a = kTravel[k - 1], &b = kTravel[k]; return a[0] + (b[0] - a[0]) * (db - a[1]) / (b[1] - a[1]); }
float faderDb(float p) { if (!(p > 0.002f)) return kMinDb; if (p >= 1) return kTopDb; int k = 1; while (kTravel[k][0] < p) ++k; auto &a = kTravel[k - 1], &b = kTravel[k]; return a[1] + (b[1] - a[1]) * (p - a[0]) / (b[0] - a[0]); }
std::string dbText(float db) { if (db <= -100) return "-inf"; if (std::fabs(db) < 0.05f) return "0.0"; char b[16]; snprintf(b, sizeof b, "%+.1f", double(db)); return b; }
static std::string plain(const std::string& t) { std::string o; for (char c : t) if (c != ' ') o += char(tolower(static_cast<unsigned char>(c))); return o; }
bool parseDb(const std::string& text, float& db) { std::string t = plain(text); if (t.empty()) return false; if (t == "-inf" || t == "inf" || t == "off" || t == "-") { db = kMinDb; return true; } char* e = nullptr; float v = strtof(t.c_str(), &e); if (e == t.c_str() || (*e && strcmp(e, "db")) || !std::isfinite(v)) return false; db = v <= -100 ? kMinDb : std::min(v, kTopDb); return true; }
std::string panText(float p) { int v = int(std::lround(std::fabs(p) * 100)); if (!v) return "C"; return p < 0 ? "<" + std::to_string(v) : std::to_string(v) + ">"; }
bool parsePan(const std::string& text, float& pan) {
  std::string t = plain(text); if (t.empty()) return false; if (t == "c" || t == "center" || t == "centre") { pan = 0; return true; }
  float sign = 1; bool digit = false; std::string n; for (char c : t) { if (c == 'l' || c == '<' || c == '-') sign = -1; if (isdigit(static_cast<unsigned char>(c)) || c == '.') { n += c; digit = true; } else if (!strchr("lr<>-+eftigh%", c)) return false; } if (!digit) return false;
  pan = std::clamp(sign * strtof(n.c_str(), nullptr) / 100, -1.f, 1.f); return true;
}
void nudgeFaders(Session& s, const std::map<Id, float>& start, float d) { for (auto& [i, a] : start) if (auto* c = s.track(i)) { float v = a <= kMinDb ? kMinDb : std::min(a + d, kTopDb); if (v < -90) v = kMinDb; if (v != c->volDb) s.edit(i)->volDb = v; } }

const char* meterName(MeterKind k) { static const char* n[] = {"Peak", "RMS", "VU", "K-12", "K-14", "K-20"}; return n[int(k)]; }
float meterRef(MeterKind k) { switch (k) { case MeterKind::Vu: return -18; case MeterKind::K12: return -12; case MeterKind::K14: return -14; case MeterKind::K20: return -20; default: return 0; } }
float meterPos(MeterKind k, float db) {
  if (k == MeterKind::Vu) { float v = db - meterRef(k); return std::clamp(v <= -20 ? 0.f : v < 0 ? (v + 20) / 20 * 0.75f : 0.75f + v / 3 * 0.25f, 0.f, 1.f); }
  if (k >= MeterKind::K12) { float v = db - meterRef(k), top = -meterRef(k); return std::clamp(v < 0 ? 0.65f * (v + 40) / 40 : 0.65f + 0.35f * v / top, 0.f, 1.f); }
  return db >= 0 ? 1.f : db <= -72 ? 0.f : db < -40 ? (db + 72) / 32 * 0.16f : db < -20 ? 0.16f + (db + 40) / 20 * 0.24f : 0.40f + (db + 20) / 20 * 0.60f;
}
const std::vector<float>& meterMarks(MeterKind k) {
  static const std::vector<float> pk{0, -3, -6, -10, -15, -20, -30, -40, -60}, vu{3, 0, -3, -5, -7, -10, -20}, k12{12, 8, 4, 0, -4, -10, -20, -30}, k14{14, 10, 4, 0, -4, -10, -20, -30}, k20{20, 14, 8, 4, 0, -4, -10, -20, -30};
  switch (k) { case MeterKind::Vu: return vu; case MeterKind::K12: return k12; case MeterKind::K14: return k14; case MeterKind::K20: return k20; default: return pk; }
}

void pasteChannel(Session& s, const Track& src, Id to, unsigned parts, std::vector<std::string>* skipped) {
  if (!s.track(to) || src.id == to) return; Track from = src; renewIds(s, from); Track* t = s.edit(to);
  auto swapLanes = [&](auto belongs) { if (!(parts & PartAuto)) return; std::erase_if(t->autos, [&](auto& l) { return belongs(l.target); }); for (auto& l : from.autos) if (belongs(l.target)) t->autos.push_back(l); };
  auto wipe = [&](const char* key) { Track& x = *t; std::erase_if(x.autos, [&](auto& l) { return starts(l.target, key); }); auto m = modulators(x); size_t n = m.size(); std::erase_if(m, [&](auto& q) { return starts(q.target, key); }); if (m.size() != n) setModulators(x, m); };
  auto mods = [&](const char* key) { auto m = modulators(*t); size_t n = m.size(); for (auto& x : modulators(from)) if (starts(x.target, key) && !(x.follow && x.source && wouldFeedBack(s, x.source, to))) m.push_back(x); if (m.size() != n) setModulators(*t, m); };
  if (parts & PartVol) { t->volDb = from.volDb; swapLanes([](auto& k) { return k == "vol"; }); }
  if (parts & PartPan) { t->pan = from.pan; t->extra.set("dualPan", from.extra["dualPan"]).set("panR", from.extra["panR"]); swapLanes([](auto& k) { return k == "pan" || k == "panR"; }); }
  if (parts & PartMute) { t->mute = from.mute; swapLanes([](auto& k) { return k == "mute"; }); }
  if (parts & PartInserts) { wipe("ins:"); t->inserts = from.inserts; for (auto& i : t->inserts) if (i.side == to || (i.side && wouldFeedBack(s, i.side, to))) { i.side = 0; if (skipped) skipped->push_back("sidechain of " + (i.name.empty() ? i.type : i.name)); } t = s.edit(to); if (parts & PartAuto) for (auto& l : from.autos) if (starts(l.target, "ins:")) t->autos.push_back(l); mods("ins:"); }
  if (parts & PartSends) { wipe("send:"); t->sends.clear(); for (auto& x : from.sends) { if (wouldFeedBack(s, to, x.dest)) { if (skipped) skipped->push_back("send to " + destName(s, x.dest)); continue; } t = s.edit(to); t->sends.push_back(x); if (parts & PartAuto) for (auto& l : from.autos) if (starts(l.target, sendKey(x.id))) t->autos.push_back(l); } mods("send:"); }
  if (parts & PartRoute) { bool master = t->kind == TrackKind::Master || from.kind == TrackKind::Master; if (!master) { if (from.out && wouldFeedBack(s, to, from.out)) { if (skipped) skipped->push_back("output to " + destName(s, from.out)); } else t->out = from.out; t = s.edit(to); t->outs.clear(); for (Id o : from.outs) if (!wouldFeedBack(s, to, o)) s.edit(to)->outs.push_back(o); t = s.edit(to); } t->input = from.input; }
  if (parts & PartLook) { t->color = from.color; t->comment = from.comment; }
  if (parts & PartGroup) { t->group = from.group; if (from.vca != to) t->vca = from.vca; }
}

static Json frame(const Track& src) { Track t = src; t.lists.assign(1, Playlist{}); t.list = 0; t.autos.clear(); t.comment.clear(); Json j = trackToJson(t); j.set("lists", Json::array()).set("extra", Json::object().set("dualPan", src.extra["dualPan"]).set("panR", src.extra["panR"])); return j; }
std::vector<Snapshot> snapshots(const Session& s) { std::vector<Snapshot> v; if (!s.extra.isNull()) for (auto& j : s.extra["snapshots"].arr()) v.push_back({Id(j["id"].i()), j["name"].s(), j["tracks"]}); return v; }
static void store(Session& s, const std::vector<Snapshot>& v) { Json a = Json::array(); for (auto& x : v) a.push(Json::object().set("id", x.id).set("name", x.name).set("tracks", x.tracks)); s.extra.set("snapshots", std::move(a)); }
Id takeSnapshot(Session& s, const std::string& name) { auto v = snapshots(s); Snapshot n; n.id = s.newId(); n.name = name.empty() ? "Mix " + std::to_string(v.size() + 1) : name; n.tracks = Json::array(); for (auto& t : s.tracks) if (carriesAudio(*t) || t->kind == TrackKind::Vca) n.tracks.push(frame(*t)); v.push_back(n); store(s, v); return n.id; }
bool renameSnapshot(Session& s, Id i, const std::string& name) { auto v = snapshots(s); for (auto& x : v) if (x.id == i) { x.name = name; store(s, v); return true; } return false; }
bool deleteSnapshot(Session& s, Id i) { auto v = snapshots(s); size_t n = v.size(); std::erase_if(v, [&](auto& x) { return x.id == i; }); if (v.size() == n) return false; store(s, v); return true; }
bool applySnapshot(Session& s, Id i, unsigned parts, const std::set<Id>& only) {
  for (auto& x : snapshots(s)) if (x.id == i) {
    for (auto& j : x.tracks.arr()) {
      Track f = trackFromJson(j); if (!s.track(f.id) || (!only.empty() && !only.count(f.id))) continue; Track* t = s.edit(f.id);
      if (parts & PartVol) t->volDb = f.volDb; if (parts & PartMute) { t->mute = f.mute; t->solo = f.solo; }
      if (parts & PartPan) { t->pan = f.pan; t->extra.set("dualPan", f.extra["dualPan"]).set("panR", f.extra["panR"]); }
      if (parts & PartInserts) { for (auto& n : f.inserts) if (n.side && !s.track(n.side)) n.side = 0; for (auto& o : t->inserts) if (indexOf(f.inserts, o.id) < 0) lift(*t, insKey(o.id), true); t->inserts = f.inserts; }
      if (parts & PartSends) { std::erase_if(f.sends, [&](auto& n) { return !isDeviceOut(n.dest) && !s.track(n.dest); }); for (auto& o : t->sends) if (indexOf(f.sends, o.id) < 0) lift(*t, sendKey(o.id), true); t->sends.clear(); for (auto& n : f.sends) if (!wouldFeedBack(s, f.id, n.dest)) s.edit(f.id)->sends.push_back(n); t = s.edit(f.id); }
      if (parts & PartRoute) { if (!f.out || isDeviceOut(f.out) || (s.track(f.out) && !wouldFeedBack(s, f.id, f.out))) s.edit(f.id)->out = f.out; }
    }
    return true;
  }
  return false;
}
std::vector<std::string> compareSnapshot(const Session& s, Id i) {
  std::vector<std::string> out;
  for (auto& x : snapshots(s)) if (x.id == i) {
    std::set<Id> had;
    for (auto& j : x.tracks.arr()) {
      Track f = trackFromJson(j); had.insert(f.id); auto* t = s.track(f.id); if (!t) { out.push_back(f.name + ": deleted since"); continue; } std::string n = t->name + ": ";
      if (std::fabs(t->volDb - f.volDb) > 0.049f) out.push_back(n + "volume " + dbText(t->volDb) + " dB, was " + dbText(f.volDb) + " dB");
      if (std::fabs(t->pan - f.pan) > 0.0049f || dualPan(*t) != dualPan(f) || (dualPan(f) && std::fabs(panRight(*t) - panRight(f)) > 0.0049f)) out.push_back(n + "pan " + panText(t->pan) + ", was " + panText(f.pan));
      if (t->mute != f.mute) out.push_back(n + (t->mute ? "muted, was on" : "on, was muted"));
      for (auto& a : f.inserts) { auto* b = findInsert(*t, a.id); std::string e = a.name.empty() ? a.type : a.name; if (!b) { out.push_back(n + e + " removed"); continue; } if (a.bypass != b->bypass) out.push_back(n + e + (b->bypass ? " bypassed, was on" : " on, was bypassed")); int d = 0; auto all = a.params; all.insert(b->params.begin(), b->params.end()); for (auto& [k, v] : all) { auto p = std::as_const(a.params).find(k), q = b->params.find(k); d += p == a.params.end() || q == b->params.end() || p->second != q->second; } if (d || a.state.dump() != b->state.dump()) out.push_back(n + e + (d ? ", " + std::to_string(d) + (d == 1 ? " setting changed" : " settings changed") : " changed")); }
      for (auto& b : t->inserts) if (indexOf(f.inserts, b.id) < 0) out.push_back(n + (b.name.empty() ? b.type : b.name) + " added");
      for (auto& a : f.sends) { int k = indexOf(t->sends, a.id); std::string e = "send to " + destName(s, a.dest); if (k < 0) { out.push_back(n + e + " removed"); continue; } auto& b = t->sends[size_t(k)]; if (std::fabs(a.db - b.db) > 0.049f) out.push_back(n + e + " " + dbText(b.db) + " dB, was " + dbText(a.db) + " dB"); if (a.mute != b.mute) out.push_back(n + e + (b.mute ? " muted, was on" : " on, was muted")); }
      for (auto& b : t->sends) if (indexOf(f.sends, b.id) < 0) out.push_back(n + "send to " + destName(s, b.dest) + " added");
    }
    for (auto& t : s.tracks) if ((carriesAudio(*t) || t->kind == TrackKind::Vca) && !had.count(t->id)) out.push_back(t->name + ": new since");
  }
  return out;
}

std::vector<Id> spill(const Session& s, Id m) {
  auto* x = s.track(m); std::vector<Id> v; if (!x) return v; if (x->kind == TrackKind::Folder) return tracksInside(s, m);
  for (auto& t : s.tracks) { if (t->id == m) continue; bool in = false; if (x->kind == TrackKind::Vca) { Id c = t->vca; for (int k = 0; c && k < 16 && !in; ++k) { in = c == m; auto* p = s.track(c); c = p ? p->vca : 0; } } else { in = resolveDest(s, t->id, t->out) == m && carriesAudio(*t); for (Id o : t->outs) in |= o == m; for (auto& q : t->sends) in |= q.dest == m; } if (in) v.push_back(t->id); }
  return v;
}
float vcaDb(const Session& s, const Track& t) { float d = 0; Id v = t.vca; for (int k = 0; v && k < 16; ++k) { auto* x = s.track(v); if (!x || x->kind != TrackKind::Vca) break; d += x->volDb; v = x->vca; } return d; }

IoSetup defaultIo(int in, int out) {
  IoSetup io; auto fill = [](std::vector<IoPath>& v, const char* w, int n, bool pairsFirst) { auto singles = [&] { for (int k = 0; k < n; ++k) v.push_back({std::string(w) + " " + std::to_string(k + 1), k, 1}); }; if (!pairsFirst) singles(); for (int k = 0; k + 1 < n; k += 2) v.push_back({std::string(w) + " " + std::to_string(k + 1) + "-" + std::to_string(k + 2), k, 2}); if (pairsFirst) singles(); };
  fill(io.in, "In", std::clamp(in, 0, 64), false); fill(io.out, "Out", std::clamp(out, 0, 64), true); return io;
}
Json ioToJson(const IoSetup& io) { auto list = [](auto& v) { Json a = Json::array(); for (auto& p : v) a.push(Json::object().set("name", p.name).set("first", p.first).set("count", p.count)); return a; }; return Json::object().set("in", list(io.in)).set("out", list(io.out)); }
IoSetup ioFromJson(const Json& j) { IoSetup io; auto list = [](const Json& a, std::vector<IoPath>& v) { for (auto& p : a.arr()) v.push_back({p["name"].s(), int(std::clamp<int64_t>(p["first"].i(), 0, 63)), int(std::clamp<int64_t>(p["count"].i(2), 1, 16))}); }; list(j["in"], io.in); list(j["out"], io.out); return io; }
IoSetup ioSetup(const Session& s) { return s.extra["io"].isObj() ? ioFromJson(s.extra["io"]) : defaultIo(2, 2); }
void setIoSetup(Session& s, const IoSetup& io) { s.extra.set("io", ioToJson(io)); }
static std::string numbered(const char* w, int first, int count) { return std::string(w) + " " + std::to_string(first + 1) + (count > 1 ? "-" + std::to_string(first + count) : ""); }
std::string destName(const Session& s, Id d) {
  if (!d) return "Main mix"; if (isDeviceOut(d)) { for (auto& p : ioSetup(s).out) if (p.first == deviceFirst(d) && p.count == deviceCount(d)) return p.name; return numbered("Out", deviceFirst(d), deviceCount(d)); }
  auto* t = s.track(d); return t ? t->name : "Nothing";
}
std::string inputName(const Session& s, const std::string& in, int count) {
  if (in.rfind("bus:", 0) == 0) { auto* t = s.track(Id(strtoull(in.c_str() + 4, nullptr, 10))); return t ? t->name : "Nothing"; }
  if (in.rfind("in:", 0) != 0) return "No input"; int first = atoi(in.c_str() + 3); for (auto& p : ioSetup(s).in) if (p.first == first && p.count == count) return p.name; return numbered("In", first, count);
}
} // namespace daw
