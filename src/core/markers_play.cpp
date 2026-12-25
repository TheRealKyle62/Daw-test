#include "core/markers_play.h"
#include <algorithm>
#include <cmath>
namespace daw {
PlayOptions playOptions(const Session& s) {
  PlayOptions o; if (s.extra.isNull()) return o; const Json& j = s.extra["transport"]; if (!j.isObj()) return o;
  o.loop = j["loop"].b(); o.pre = j["pre"].b(); o.post = j["post"].b(); o.follow = j["follow"].b(); o.bars = j["bars"].b(true); o.preLen = std::clamp(j["preLen"].d(1), 0.0, 600.0); o.postLen = std::clamp(j["postLen"].d(1), 0.0, 600.0);
  o.own = j["own"].b(); o.a = std::max<int64_t>(0, j["a"].i()); o.b = std::max(o.a, j["b"].i()); o.click = j["click"].b(); o.count = j["count"].b(); o.countBars = int(std::clamp<int64_t>(j["countBars"].i(1), 1, 8)); o.clickRecOnly = j["clickRec"].b(); return o;
}
void setPlayOptions(Session& s, const PlayOptions& o) {
  s.extra.set("transport", Json::object().set("loop", o.loop).set("pre", o.pre).set("post", o.post).set("follow", o.follow).set("bars", o.bars).set("preLen", o.preLen).set("postLen", o.postLen).set("own", o.own).set("a", o.a).set("b", o.b).set("click", o.click).set("count", o.count).set("countBars", o.countBars).set("clickRec", o.clickRecOnly));
}
static int64_t roll(const Session& s, const PlayOptions& o, int64_t t, double n) {
  if (!o.bars) return t + std::llround(n * s.rate);
  auto& m = *s.tempo; double b = m.samplesToBeats(t); auto mp = m.meterAtBar(m.barAt(b)); return m.beatsToSamples(b + n * mp.num * 4.0 / mp.den);
}
int64_t rollBack(const Session& s, const PlayOptions& o, int64_t t) { return std::clamp<int64_t>(roll(s, o, t, -o.preLen), 0, t); }
int64_t rollOn(const Session& s, const PlayOptions& o, int64_t t) { return std::max(t, roll(s, o, t, o.postLen)); }
int64_t barStep(const Session& s, int64_t t, int dir) {
  auto& m = *s.tempo; int b = m.barAt(m.samplesToBeats(t)); int64_t at = m.beatsToSamples(m.barStart(b));
  if (dir > 0) return m.beatsToSamples(m.barStart(b + 1)); return at < t ? std::max<int64_t>(0, at) : b > 0 ? m.beatsToSamples(m.barStart(b - 1)) : 0;
}
double countBeats(const Session& s, const PlayOptions& o, int64_t t) { auto& m = *s.tempo; auto mp = m.meterAtBar(m.barAt(m.samplesToBeats(t))); return o.countBars * mp.num * 4.0 / mp.den; }
PlayPlan planPlay(const Session& s, const PlayOptions& o, int64_t cursor, int64_t a, int64_t b) {
  if (o.own) { a = o.a; b = o.b; } PlayPlan p; bool range = b > a; int64_t from = range ? a : cursor;
  p.from = o.pre ? rollBack(s, o, from) : from; if (!range) return p;
  if (o.loop) { p.loop = true; p.a = a; p.b = b; } else p.stop = o.post ? rollOn(s, o, b) : b; return p;
}
} // namespace daw
