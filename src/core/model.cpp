#include "core/model.h"
#include <algorithm>
#include <cmath>
namespace daw {
float dbToGain(float db) { return db <= kMinDb ? 0.f : std::exp(db * 0.11512925465f); }
float gainToDb(float g) { return g <= 6.4e-8f ? kMinDb : 20.f * std::log10(g); }
float shapeAt(Shape s, float x) {
  x = std::clamp(x, 0.f, 1.f);
  switch (s) {
  case Shape::Linear: return x;
  case Shape::EqualPower: return std::sin(x * 1.57079632679f);
  case Shape::SCurve: return x * x * (3 - 2 * x);
  case Shape::Exp: return x * x * x;
  case Shape::Log: { float y = 1 - x; return 1 - y * y * y; }
  case Shape::Hold: return x >= 1 ? 1.f : 0.f;
  }
  return x;
}
float curveAt(const Curve& c, int64_t t, float def) {
  if (c.empty()) return def;
  auto it = std::upper_bound(c.begin(), c.end(), t, [](int64_t v, const Point& p) { return v < p.t; });
  if (it == c.begin()) return c.front().v;
  if (it == c.end()) return c.back().v;
  const Point &a = it[-1], &b = *it;
  return a.v + (b.v - a.v) * shapeAt(a.shape, float(double(t - a.t) / double(b.t - a.t)));
}
AutoLane* Track::lane(const std::string& t) { for (auto& l : autos) if (l.target == t) return &l; return nullptr; }
const AutoLane* Track::lane(const std::string& t) const { for (auto& l : autos) if (l.target == t) return &l; return nullptr; }
const Track* Session::track(Id id) const { for (auto& t : tracks) if (t->id == id) return t.get(); return nullptr; }
int Session::trackIndex(Id id) const { for (size_t k = 0; k < tracks.size(); ++k) if (tracks[k]->id == id) return int(k); return -1; }
Track* Session::edit(Id id) {
  int k = trackIndex(id); if (k < 0) return nullptr;
  auto n = std::make_shared<Track>(*tracks[size_t(k)]); Track* p = n.get(); tracks[size_t(k)] = std::move(n); return p;
}
Track& Session::add(Track t, int at) {
  if (!t.id) t.id = newId();
  for (auto& l : t.lists) if (!l.id) l.id = newId();
  auto n = std::make_shared<Track>(std::move(t)); Track& r = *n;
  tracks.insert(at < 0 || at > int(tracks.size()) ? tracks.end() : tracks.begin() + at, std::move(n)); return r;
}
const Media* Session::findMedia(Id id) const { for (auto& m : media) if (m->id == id) return m.get(); return nullptr; }
int64_t Session::end() const { int64_t e = 0; for (auto& t : tracks) for (auto& c : t->clips()) e = std::max(e, c.end()); return e; }
void sortClips(std::vector<Clip>& c) { std::stable_sort(c.begin(), c.end(), [](auto& a, auto& b) { return a.start < b.start; }); }
int64_t loopPhase(const Clip& c) { return c.loopLen > 0 ? std::clamp<int64_t>(c.extra["phase"].i(), 0, c.loopLen - 1) : 0; }
float FadeCurve::at(float x) const {
  x = a + (b - a) * x; if (own.size() < 2) return shapeAt(shape, x);
  float p = std::clamp(x, 0.f, 1.f) * float(own.size() - 1); size_t k = std::min(size_t(p), own.size() - 2); return own[k] + (own[k + 1] - own[k]) * (p - float(k));
}
FadeCurve fadeCurve(const Clip& c, bool in) {
  FadeCurve f; f.shape = in ? c.in.shape : c.out.shape; const Json& j = c.extra[in ? "fadeIn" : "fadeOut"]; if (!j.isObj()) return f;
  f.a = std::clamp(j["a"].f(0), 0.f, 1.f); f.b = std::clamp(j["b"].f(1), 0.f, 1.f); for (auto& v : j["own"].arr()) f.own.push_back(std::clamp(v.f(), 0.f, 1.f)); return f;
}
bool joins(const Clip& a, const Clip& b) {
  if (a.end() != b.start || a.media != b.media || a.reverse != b.reverse || a.loopLen != b.loopLen) return false;
  if (a.loopLen > 0) return a.offset == b.offset && (loopPhase(a) + a.len) % a.loopLen == loopPhase(b);
  return a.reverse ? a.offset == b.offset + b.len : a.offset + a.len == b.offset;
}

static Json curveJ(const Curve& c) { Json a = Json::array(); for (auto& p : c) a.push(Json::array().push(p.t).push(p.v).push(int(p.shape))); return a; }
static Shape shapeOf(int64_t v) { return v >= 0 && v <= int(Shape::Hold) ? Shape(v) : Shape::Linear; }
static Curve curveF(const Json& j) {
  Curve c; for (auto& p : j.arr()) if (p.size() >= 3) c.push_back({p.arr()[0].i(), p.arr()[1].f(), shapeOf(p.arr()[2].i())});
  std::stable_sort(c.begin(), c.end(), [](auto& a, auto& b) { return a.t < b.t; }); return c;
}
Json clipToJson(const Clip& c) {
  Json j = Json::object(); const Clip d;
  j.set("id", c.id).set("name", c.name).set("start", c.start).set("len", c.len);
  auto opt = [&](const char* k, auto v, auto def) { if (v != def) j.set(k, v); };
  opt("media", c.media, d.media); opt("offset", c.offset, d.offset); opt("loop", c.loopLen, d.loopLen); opt("gain", c.gainDb, d.gainDb);
  opt("mute", c.mute, false); opt("lock", c.lock, false); opt("timeLock", c.timeLock, false); opt("rev", c.reverse, false);
  opt("sync", c.sync, d.sync); opt("color", int64_t(c.color), int64_t(0)); opt("rating", c.rating, 0); opt("group", c.group, d.group);
  if (!c.gain.empty()) j.set("line", curveJ(c.gain));
  if (c.in != d.in) j.set("in", Json::array().push(c.in.len).push(int(c.in.shape)));
  if (c.out != d.out) j.set("out", Json::array().push(c.out.len).push(int(c.out.shape)));
  if (c.midi) {
    Json n = Json::array(), k = Json::array();
    for (auto& x : c.midi->notes) n.push(Json::array().push(x.beat).push(x.len).push(int(x.pitch)).push(int(x.vel)).push(int(x.relVel)).push(int(x.ch)).push(x.prob).push(x.mute));
    for (auto& x : c.midi->ctl) k.push(Json::array().push(x.beat).push(int(x.kind)).push(int(x.num)).push(int(x.ch)).push(x.v));
    j.set("notes", std::move(n)).set("ctl", std::move(k));
  }
  if (!c.extra.isNull()) j.set("extra", c.extra);
  return j;
}
Clip clipFromJson(const Json& j) {
  Clip c; c.id = Id(j["id"].i()); c.name = j["name"].s(); c.start = j["start"].i(); c.len = std::max<int64_t>(0, j["len"].i());
  c.media = Id(j["media"].i()); c.offset = j["offset"].i(); c.loopLen = j["loop"].i(); c.gainDb = j["gain"].f();
  c.mute = j["mute"].b(); c.lock = j["lock"].b(); c.timeLock = j["timeLock"].b(); c.reverse = j["rev"].b();
  c.sync = j["sync"].i(-1); c.color = uint32_t(j["color"].i()); c.rating = int(j["rating"].i()); c.group = Id(j["group"].i()); c.gain = curveF(j["line"]);
  auto fade = [](const Json& f, Fade& o) { if (f.size() >= 2) o = {std::max<int64_t>(0, f.arr()[0].i()), shapeOf(f.arr()[1].i())}; };
  fade(j["in"], c.in); fade(j["out"], c.out);
  if (j["notes"].isArr()) {
    auto m = std::make_shared<MidiData>(); auto u7 = [](const Json& v) { return uint8_t(std::clamp<int64_t>(v.i(), 0, 127)); };
    for (auto& n : j["notes"].arr()) if (n.size() >= 8) { auto& a = n.arr(); m->notes.push_back({a[0].d(), a[1].d(), u7(a[2]), u7(a[3]), u7(a[4]), uint8_t(a[5].i() & 15), a[6].f(1), a[7].b()}); }
    for (auto& n : j["ctl"].arr()) if (n.size() >= 5) { auto& a = n.arr(); m->ctl.push_back({a[0].d(), uint8_t(a[1].i()), u7(a[2]), uint8_t(a[3].i() & 15), a[4].f()}); }
    auto by = [](auto& a, auto& b) { return a.beat < b.beat; };
    std::stable_sort(m->notes.begin(), m->notes.end(), by); std::stable_sort(m->ctl.begin(), m->ctl.end(), by); c.midi = std::move(m);
  }
  c.extra = j["extra"]; return c;
}
Json trackToJson(const Track& t) {
  Json j = Json::object();
  j.set("id", t.id).set("name", t.name).set("kind", int(t.kind)).set("color", int64_t(t.color)).set("channels", t.channels).set("vol", t.volDb).set("pan", t.pan);
  auto flag = [&](const char* k, bool v) { if (v) j.set(k, true); };
  flag("mute", t.mute); flag("solo", t.solo); flag("soloSafe", t.soloSafe); flag("arm", t.arm); flag("monitor", t.monitor); flag("inactive", !t.active); flag("hidden", t.hidden); flag("pinned", t.pinned); flag("ticks", t.ticks);
  j.set("height", t.height).set("delay", t.delay).set("out", t.out).set("folder", t.folder).set("vca", t.vca).set("group", t.group).set("auto", int(t.autoMode)).set("list", t.list).set("comment", t.comment).set("input", t.input);
  Json a = Json::array(); for (Id o : t.outs) a.push(o); j.set("outs", a);
  a = Json::array();
  for (auto& i : t.inserts) { Json p = Json::object(); for (auto& [k, v] : i.params) p.set(k, v); a.push(Json::object().set("id", i.id).set("type", i.type).set("name", i.name).set("bypass", i.bypass).set("side", i.side).set("state", i.state).set("params", p)); }
  j.set("inserts", a); a = Json::array();
  for (auto& s : t.sends) a.push(Json::object().set("id", s.id).set("dest", s.dest).set("db", s.db).set("pan", s.pan).set("pre", s.pre).set("mute", s.mute));
  j.set("sends", a); a = Json::array();
  for (auto& l : t.lists) { Json c = Json::array(); for (auto& x : l.clips) c.push(clipToJson(x)); a.push(Json::object().set("id", l.id).set("name", l.name).set("rating", l.rating).set("clips", c)); }
  j.set("lists", a); a = Json::array();
  for (auto& l : t.autos) a.push(Json::object().set("target", l.target).set("on", l.on).set("show", l.show).set("height", l.height).set("pts", curveJ(l.pts)));
  j.set("autos", a); if (!t.extra.isNull()) j.set("extra", t.extra);
  return j;
}
Track trackFromJson(const Json& j) {
  Track t; t.id = Id(j["id"].i()); t.name = j["name"].s(); t.kind = TrackKind(std::clamp<int64_t>(j["kind"].i(), 0, int(TrackKind::Video))); t.color = uint32_t(j["color"].i(t.color));
  t.channels = int(std::clamp<int64_t>(j["channels"].i(2), 1, 16)); t.volDb = j["vol"].f(); t.pan = std::clamp(j["pan"].f(), -1.f, 1.f);
  t.mute = j["mute"].b(); t.solo = j["solo"].b(); t.soloSafe = j["soloSafe"].b(); t.arm = j["arm"].b(); t.monitor = j["monitor"].b(); t.active = !j["inactive"].b(); t.hidden = j["hidden"].b(); t.pinned = j["pinned"].b(); t.ticks = j["ticks"].b();
  t.height = int(j["height"].i(84)); t.delay = j["delay"].i(); t.out = Id(j["out"].i()); t.folder = Id(j["folder"].i()); t.vca = Id(j["vca"].i()); t.group = int(j["group"].i());
  t.autoMode = AutoMode(std::clamp<int64_t>(j["auto"].i(1), 0, int(AutoMode::TouchLatch))); t.comment = j["comment"].s(); t.input = j["input"].s();
  for (auto& o : j["outs"].arr()) t.outs.push_back(Id(o.i()));
  for (auto& i : j["inserts"].arr()) { Insert n; n.id = Id(i["id"].i()); n.type = i["type"].s(); n.name = i["name"].s(); n.bypass = i["bypass"].b(); n.side = Id(i["side"].i()); n.state = i["state"]; for (auto& [k, v] : i["params"].obj()) n.params[k] = v.f(); t.inserts.push_back(std::move(n)); }
  for (auto& s : j["sends"].arr()) t.sends.push_back({Id(s["id"].i()), Id(s["dest"].i()), s["db"].f(), s["pan"].f(), s["pre"].b(), s["mute"].b()});
  t.lists.clear();
  for (auto& l : j["lists"].arr()) { Playlist p; p.id = Id(l["id"].i()); p.name = l["name"].s(); p.rating = int(l["rating"].i()); for (auto& c : l["clips"].arr()) p.clips.push_back(clipFromJson(c)); sortClips(p.clips); t.lists.push_back(std::move(p)); }
  if (t.lists.empty()) t.lists.emplace_back();
  t.list = int(std::clamp<int64_t>(j["list"].i(), 0, int64_t(t.lists.size()) - 1));
  for (auto& l : j["autos"].arr()) t.autos.push_back({l["target"].s(), curveF(l["pts"]), l["on"].b(true), l["show"].b(), int(l["height"].i(60))});
  t.extra = j["extra"]; return t;
}
Json Session::toJson() const {
  Json j = Json::object();
  j.set("format", "daw-session").set("version", 1).set("name", name).set("rate", rate).set("bits", bits).set("fps", Json::array().push(fps.num).push(fps.den).push(fps.drop)).set("startFrame", startFrame).set("nextId", nextId);
  Json a = Json::array(); for (auto& t : tempo->tempos()) a.push(Json::array().push(t.beat).push(t.bpm).push(t.ramp)); j.set("tempo", a);
  a = Json::array(); for (auto& m : tempo->meters()) a.push(Json::array().push(m.bar).push(m.num).push(m.den)); j.set("meter", a);
  a = Json::array(); for (auto& m : media) a.push(Json::object().set("id", m->id).set("name", m->name).set("path", m->path).set("channels", m->channels).set("rate", m->rate).set("frames", m->frames).set("stamp", m->stamp).set("video", m->video).set("meta", m->meta)); j.set("media", a);
  a = Json::array(); for (auto& m : markers) a.push(Json::object().set("id", m.id).set("t", m.t).set("len", m.len).set("name", m.name).set("note", m.note).set("color", int64_t(m.color)).set("number", m.number).set("track", m.track).set("extra", m.extra)); j.set("markers", a);
  a = Json::array(); for (auto& t : tracks) a.push(trackToJson(*t)); j.set("tracks", a).set("extra", extra);
  return j;
}
bool Session::fromJson(const Json& j, Session& out, std::string* err) {
  if (j["format"].s() != "daw-session") { if (err) *err = "This is not a session file."; return false; }
  if (j["version"].i() > 1) { if (err) *err = "This session was saved by a newer version of the program."; return false; }
  Session s; s.name = j["name"].s("Untitled"); s.rate = std::clamp(j["rate"].d(48000), 8000.0, 384000.0); s.bits = int(j["bits"].i(24));
  if (auto& f = j["fps"].arr(); f.size() >= 3 && f[0].i() > 0 && f[1].i() > 0) s.fps = {int(f[0].i()), int(f[1].i()), f[2].b()};
  s.startFrame = j["startFrame"].i(); std::vector<TempoPoint> tp; std::vector<MeterPoint> mp;
  for (auto& t : j["tempo"].arr()) if (t.size() >= 3) tp.push_back({t.arr()[0].d(), t.arr()[1].d(120), t.arr()[2].b()});
  for (auto& m : j["meter"].arr()) if (m.size() >= 3) mp.push_back({int(m.arr()[0].i()), int(m.arr()[1].i(4)), int(m.arr()[2].i(4))});
  s.tempo = std::make_shared<TempoMap>(tp, mp, s.rate); Id top = 0;
  for (auto& m : j["media"].arr()) { auto n = std::make_shared<Media>(); n->id = Id(m["id"].i()); n->name = m["name"].s(); n->path = m["path"].s(); n->channels = int(m["channels"].i()); n->rate = m["rate"].d(48000); n->frames = m["frames"].i(); n->stamp = m["stamp"].i(); n->video = m["video"].b(); n->meta = m["meta"]; top = std::max(top, n->id); s.media.push_back(n); }
  for (auto& m : j["markers"].arr()) { s.markers.push_back({Id(m["id"].i()), m["t"].i(), m["len"].i(), m["name"].s(), m["note"].s(), uint32_t(m["color"].i()), int(m["number"].i()), Id(m["track"].i()), m["extra"]}); top = std::max(top, s.markers.back().id); }
  for (auto& t : j["tracks"].arr()) {
    Track x = trackFromJson(t); top = std::max(top, x.id);
    for (auto& i : x.inserts) top = std::max(top, i.id); for (auto& i : x.sends) top = std::max(top, i.id);
    for (auto& l : x.lists) { top = std::max(top, l.id); for (auto& c : l.clips) top = std::max({top, c.id, c.group}); }
    s.tracks.push_back(std::make_shared<Track>(std::move(x)));
  }
  s.extra = j["extra"]; s.nextId = std::max(Id(j["nextId"].i(1)), top + 1); out = std::move(s); return true;
}
} // namespace daw
