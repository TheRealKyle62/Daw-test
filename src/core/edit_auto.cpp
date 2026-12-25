#include "core/edit_auto.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
namespace daw {
static const char* kindName(const Session& s, Id track) { auto* t = s.track(track); return t ? t->name.c_str() : "nowhere"; }
LaneInfo gainInfo() { return {"gain", "Clip gain", "dB", kMinDb, 36, 0, Scale::Db, {}, 0}; }
LaneInfo laneInfo(const Session& s, const Track& t, const std::string& target) {
  auto level = [&](std::string n, float now) { return LaneInfo{target, std::move(n), "dB", kMinDb, 12, 0, Scale::Db, {}, now}; };
  auto pan = [&](std::string n, float now) { return LaneInfo{target, std::move(n), "pan", -1, 1, 0, Scale::Linear, {}, now}; };
  auto mute = [&](std::string n, bool now) { return LaneInfo{target, std::move(n), "", 0, 1, 0, Scale::Toggle, {"On", "Muted"}, now ? 1.f : 0.f}; };
  if (target == "vol") return level("Volume", t.volDb); if (target == "pan") return pan("Pan", t.pan); if (target == "mute") return mute("Mute", t.mute);
  unsigned long long id = 0; char rest[128] = "";
  if (sscanf(target.c_str(), "send:%llu:%127[^\n]", &id, rest) == 2) for (auto& x : t.sends) if (x.id == id) {
    std::string n = std::string("Send to ") + kindName(s, x.dest), w = rest; if (w == "vol") return level(n + ": level", x.db); if (w == "pan") return pan(n + ": pan", x.pan); if (w == "mute") return mute(n + ": mute", x.mute);
  }
  if (sscanf(target.c_str(), "ins:%llu:%127[^\n]", &id, rest) == 2) for (auto& x : t.inserts) if (x.id == id) if (auto* i = ProcRegistry::get().find(x.type)) for (auto& p : i->params) if (p.id == rest) {
    auto f = x.params.find(p.id); return {target, (x.name.empty() ? i->name : x.name) + ": " + p.name, p.unit, p.min, p.max, p.def, p.scale, p.choices, f == x.params.end() ? p.def : f->second};
  }
  return {target, "Missing control", "", 0, 1, 0, Scale::Linear, {}, 0};
}
std::vector<LaneInfo> lanesFor(const Session& s, const Track& t) {
  std::vector<LaneInfo> v; auto add = [&](const std::string& k) { v.push_back(laneInfo(s, t, k)); };
  if (t.audible() || t.kind == TrackKind::Vca || (t.kind == TrackKind::Folder && t.extra["routing"].b())) { add("vol"); if (t.kind != TrackKind::Vca) add("pan"); add("mute"); }
  for (auto& x : t.sends) for (const char* w : {"vol", "pan", "mute"}) add("send:" + std::to_string(x.id) + ":" + w);
  for (auto& x : t.inserts) if (auto* i = ProcRegistry::get().find(x.type)) for (auto& p : i->params) add("ins:" + std::to_string(x.id) + ":" + p.id);
  return v;
}
// Levels: 0 dB sits at three quarters, the top quarter runs evenly to the maximum, below it the scale tightens towards silence.
float laneToY(const LaneInfo& l, float v) {
  v = std::clamp(v, l.min, l.max); if (l.max <= l.min) return 0;
  if (l.scale == Scale::Db && l.min < -60) return v >= 0 ? .75f + .25f * v / l.max : v <= -90 ? 0.f : .75f * std::pow(1.f + v / 90.f, 2.2f);
  if (l.scale == Scale::Log && l.min > 0) return std::log(v / l.min) / std::log(l.max / l.min);
  return (v - l.min) / (l.max - l.min);
}
float laneFromY(const LaneInfo& l, float y) {
  y = std::clamp(y, 0.f, 1.f); float v;
  if (l.scale == Scale::Db && l.min < -60) v = y >= .75f ? (y - .75f) * 4 * l.max : y <= .001f ? l.min : 90 * (std::pow(y / .75f, 1 / 2.2f) - 1);
  else if (l.scale == Scale::Log && l.min > 0) v = l.min * std::pow(l.max / l.min, y);
  else v = l.min + (l.max - l.min) * y;
  if (l.stepped()) v = std::round(v); return std::clamp(v, l.min, l.max);
}
std::string laneText(const LaneInfo& l, float v) {
  char b[64]; if (!l.choices.empty()) { size_t k = size_t(std::clamp(int(std::lround(v)), 0, int(l.choices.size()) - 1)); return l.choices[k]; }
  if (l.scale == Scale::Toggle) return v >= .5f ? "On" : "Off";
  if (l.unit == "pan") { int p = int(std::lround(v * 100)); if (!p) return "Centre"; snprintf(b, sizeof b, "%d %s", std::abs(p), p < 0 ? "left" : "right"); return b; }
  if (l.scale == Scale::Db || l.unit == "dB") { if (v <= kMinDb) return "-inf dB"; snprintf(b, sizeof b, "%s%.1f dB", v > .049f ? "+" : "", std::fabs(v) < .05f ? 0.f : v); return b; }
  float a = std::fabs(v); if (l.scale == Scale::Int) snprintf(b, sizeof b, "%d", int(std::lround(v))); else snprintf(b, sizeof b, a >= 100 ? "%.0f" : a >= 10 ? "%.1f" : "%.2f", v);
  return std::string(b) + (l.unit.empty() ? "" : " " + l.unit);
}
bool laneParse(const LaneInfo& l, const std::string& text, float& v) {
  std::string t; for (char c : text) if (c != ' ') t += char(tolower((unsigned char)c));
  for (size_t k = 0; k < l.choices.size(); ++k) { std::string c; for (char x : l.choices[k]) if (x != ' ') c += char(tolower((unsigned char)x)); if (c == t) { v = float(k); return true; } }
  if (l.scale == Scale::Toggle && l.choices.empty() && (t == "on" || t == "off")) { v = t == "on" ? 1.f : 0.f; return true; }
  if (l.scale == Scale::Db && t.rfind("-inf", 0) == 0) { v = l.min; return true; } if (l.unit == "pan" && !t.empty() && (t[0] == 'c')) { v = 0; return true; }
  char* e; float x = strtof(t.c_str(), &e); if (e == t.c_str() || !std::isfinite(x)) return false;
  if (l.unit == "pan") { x /= 100; if (*e == 'l') x = -std::fabs(x); else if (*e == 'r') x = std::fabs(x); }
  if (*e == 'k' && l.unit == "Hz") x *= 1000; v = std::clamp(x, l.min, l.max); return true;
}

static Curve::iterator firstAt(Curve& c, int64_t t) { return std::lower_bound(c.begin(), c.end(), t, [](const Point& p, int64_t v) { return p.t < v; }); }
static Curve::iterator after(Curve& c, int64_t t) { return std::upper_bound(c.begin(), c.end(), t, [](int64_t v, const Point& p) { return v < p.t; }); }
// Straight pieces standing in for a bent segment between two points; the ends are left out.
static void bend(const Point& a, const Point& b, Curve& out) {
  if (a.shape == Shape::Linear || a.shape == Shape::Hold || a.v == b.v || b.t - a.t < 4) return;
  int n = int(std::clamp(std::sqrt(std::fabs(b.v - a.v) * 6 / 8 / .02f), 4.f, 64.f)); n = int(std::min<int64_t>(n, (b.t - a.t) / 2));
  for (int k = 1; k < n; ++k) { int64_t t = a.t + (b.t - a.t) * k / n; out.push_back({t, a.v + (b.v - a.v) * shapeAt(a.shape, float(double(t - a.t) / double(b.t - a.t))), Shape::Linear}); }
}
void straightenCurve(Curve& c, int64_t a, int64_t b) {
  Curve o; for (size_t k = 0; k < c.size(); ++k) { o.push_back(c[k]); if (k + 1 < c.size() && c[k].t < b && c[k + 1].t > a && c[k].shape != Shape::Linear && c[k].shape != Shape::Hold) { size_t n = o.size(); bend(c[k], c[k + 1], o); if (o.size() > n || c[k].v == c[k + 1].v) o[n - 1].shape = Shape::Linear; } } c = std::move(o);
}
void anchorCurve(Curve& c, int64_t t) {
  if (c.empty()) return; auto i = firstAt(c, t); if (i != c.end() && i->t == t) return; float v = curveAt(c, t, 0);
  if (i == c.begin() || i == c.end()) { Point p{t, v, Shape::Linear}; c.insert(i, p); return; }
  if (i[-1].shape != Shape::Linear && i[-1].shape != Shape::Hold) { straightenCurve(c, t - 1, t + 1); i = firstAt(c, t); if (i != c.end() && i->t == t) return; v = curveAt(c, t, 0); }
  Shape sh = i[-1].shape; c.insert(i, {t, v, sh});
}
Curve copyCurve(const Curve& c, int64_t a, int64_t b) {
  Curve o; if (c.empty() || b <= a) return o; Curve w = c; anchorCurve(w, a); anchorCurve(w, b);
  auto i = after(w, a), j = firstAt(w, b); --i; // the last point at a is what the stretch starts with, the first at b what it ends with
  o.assign(i, j + 1); return o;
}
void clearCurve(Curve& c, int64_t a, int64_t b) {
  if (c.empty() || b <= a || firstAt(c, a) == after(c, b)) return; // no points in here, so nothing to take out
  anchorCurve(c, a); anchorCurve(c, b); auto i = firstAt(c, a) + 1, j = after(c, b) - 1; if (i < j) i = c.erase(i, j); i[-1].shape = Shape::Linear; tidyCurve(c);
}
void pasteCurve(Curve& c, const Curve& piece, int64_t a, int64_t b, float def) {
  if (piece.empty() || b < a) return; if (c.empty()) { c.push_back({0, def, Shape::Linear}); }
  float l = curveAt(c, a - 1, def), r = curveAt(c, b, def); Curve w = c; anchorCurve(w, a); anchorCurve(w, b); // the level arriving at a and the level leaving b stay as they are
  auto i = firstAt(w, a), j = after(w, b); if (i != w.end() && i->t == a) l = i->v; if (j != w.begin() && j[-1].t == b) r = j[-1].v; Shape rs = j != w.begin() && j[-1].t == b ? j[-1].shape : Shape::Linear;
  Curve o(w.begin(), i); if (a > 0 || i != w.begin()) o.push_back({a, l, Shape::Linear}); for (auto& p : piece) if (p.t >= a && p.t <= b) o.push_back(p); if (!o.empty()) o.back().shape = Shape::Linear; o.push_back({b, r, rs}); o.insert(o.end(), j, w.end()); c = std::move(o); tidyCurve(c);
}
void shiftCurve(Curve& c, int64_t from, int64_t d) {
  if (c.empty() || !d) return;
  if (d > 0) { if (c.back().t < from) return; if (c.front().t < from) anchorCurve(c, from); auto i = after(c, from); if (i != c.begin() && i[-1].t == from) { Point p = i[-1]; i[-1].shape = Shape::Hold; i = c.insert(i, p); } for (; i != c.end(); ++i) i->t += d; tidyCurve(c); return; }
  int64_t a = std::max<int64_t>(0, from + d); if (c.back().t < a) return; float r = curveAt(c, from, 0); anchorCurve(c, a); if (c.back().t > from) anchorCurve(c, from);
  auto i = after(c, a), j = after(c, from); Shape sh = j != c.begin() && j[-1].t == from ? j[-1].shape : Shape::Linear; i = c.erase(i, j); auto k = c.insert(i, {a, r, sh}); for (++k; k != c.end(); ++k) k->t += a - from; if (k = after(c, a) - 1; k != c.begin()) k[-1].shape = k[-1].t == a ? Shape::Linear : k[-1].shape; tidyCurve(c);
}
void offsetCurve(Curve& c, int64_t a, int64_t b, const std::function<float(float)>& f, float def) {
  if (b <= a) return; if (c.empty()) c.push_back({0, def, Shape::Linear}); Curve p = copyCurve(c, a, b); for (auto& x : p) x.v = f(x.v); pasteCurve(c, p, a, b, def);
}
void tidyCurve(Curve& c) {
  Curve o; o.reserve(c.size()); for (size_t k = 0; k < c.size(); ++k) {
    const Point& p = c[k]; while (!o.empty() && o.back().t == p.t && o.size() > 1 && o[o.size() - 2].t == p.t) o.pop_back(); // never more than two points at one time
    if (!o.empty() && o.back().t == p.t && o.back().v == p.v) { o.back().shape = p.shape; continue; }
    if (o.size() >= 2) { const Point &x = o[o.size() - 2], &y = o.back(); bool line = x.shape == Shape::Linear && y.shape == Shape::Linear && x.t < y.t && y.t < p.t && std::fabs(x.v + (p.v - x.v) * float(double(y.t - x.t) / double(p.t - x.t)) - y.v) < 1e-5f * (1 + std::fabs(y.v)); bool flat = x.v == y.v && y.v == p.v && x.t < y.t && y.t < p.t; if (line || flat) o.pop_back(); }
    o.push_back(p);
  }
  if (o.size() >= 2 && o.back().v == o[o.size() - 2].v && o[o.size() - 2].t < o.back().t && o.size() > 2) o.pop_back(); // the last level is held anyway
  c = std::move(o);
}
int thinCurve(Curve& c, int64_t a, int64_t b, const LaneInfo& l, float amount) {
  size_t before = c.size(); straightenCurve(c, a, b); if (c.size() < 3) return int(before) - int(c.size()); std::vector<char> keep(c.size(), 1); size_t i = 0, n = c.size(); while (i < n && c[i].t < a) ++i; size_t j = n; while (j > i && c[j - 1].t > b) --j;
  auto y = [&](size_t k) { return laneToY(l, c[k].v); };
  std::vector<std::pair<size_t, size_t>> q; if (j > i + 2) { std::fill(keep.begin() + long(i) + 1, keep.begin() + long(j) - 1, 0); q.push_back({i, j - 1}); }
  while (!q.empty()) { // keep the point that is furthest from the straight line, then look either side of it
    auto [p, r] = q.back(); q.pop_back(); float worst = amount; size_t at = 0;
    for (size_t k = p + 1; k < r; ++k) { float x = c[r].t > c[p].t ? float(double(c[k].t - c[p].t) / double(c[r].t - c[p].t)) : 0; float e = std::fabs(laneToY(l, c[p].v + (c[r].v - c[p].v) * x) - y(k)); if (c[k].t == c[k - 1].t || c[k].shape == Shape::Hold) e = std::max(e, std::fabs(y(k) - y(k - 1))); if (e > worst) { worst = e; at = k; } }
    if (at) { keep[at] = 1; q.push_back({p, at}); q.push_back({at, r}); }
  }
  Curve o; for (size_t k = 0; k < n; ++k) if (keep[k]) o.push_back(c[k]); c = std::move(o); return int(before) - int(c.size());
}
Curve drawCurve(DrawShape k, int64_t a, int64_t b, float v0, float v1, const std::vector<int64_t>& edges, unsigned seed, bool stepped) {
  bool swap = b < a; if (swap) std::swap(a, b); Curve c; std::mt19937 g(seed); std::uniform_real_distribution<float> d(0, 1);
  if (k == DrawShape::Free || k == DrawShape::Line) { c = {{a, swap ? v1 : v0, stepped ? Shape::Hold : Shape::Linear}, {b, swap ? v0 : v1, Shape::Linear}}; return c; }
  std::vector<int64_t> e{a}; for (int64_t t : edges) if (t > a && t < b) e.push_back(t); e.push_back(b);
  for (size_t i = 0; i < e.size(); ++i) {
    float v = k == DrawShape::Random ? v0 + (v1 - v0) * d(g) : i % 2 ? v1 : v0; if (k == DrawShape::Triangle && !stepped) { c.push_back({e[i], v, Shape::Linear}); continue; }
    if (i + 1 == e.size()) { if (!c.empty()) c.push_back({b, c.back().v, Shape::Linear}); } else c.push_back({e[i], stepped ? std::round(v) : v, Shape::Hold});
  }
  return c;
}
} // namespace daw
