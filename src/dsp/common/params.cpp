#include "dsp/common/params.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace daw {
static bool steppy(const ParamInfo& p) { return p.scale == Scale::Toggle || p.scale == Scale::Choice || p.scale == Scale::Int; }
static bool bent(const ParamInfo& p) { return p.scale == Scale::Db && p.min <= -80; } // a straight line would waste most of the knob on near silence
static float low(const ParamInfo& p) { return std::max(p.min, p.max * 1e-5f); }
static float snap(const ParamInfo& p, float v) { v = std::clamp(v, p.min, p.max); return steppy(p) ? std::clamp(std::round(v), p.min, p.max) : v; }
float paramToKnob(const ParamInfo& p, float v) {
  if (!(p.max > p.min)) return 0; v = std::clamp(v, p.min, p.max);
  if (p.scale == Scale::Log && p.max > 0) { float a = low(p); return v <= a ? 0.f : std::log(v / a) / std::log(p.max / a); }
  float k = (v - p.min) / (p.max - p.min); return bent(p) ? std::pow(k, 2.5f) : k;
}
float knobToParam(const ParamInfo& p, float k) {
  k = std::clamp(k, 0.f, 1.f); if (k <= 0) return p.min; if (k >= 1) return p.max;
  if (p.scale == Scale::Log && p.max > 0) { float a = low(p); return std::clamp(a * std::pow(p.max / a, k), p.min, p.max); }
  if (bent(p)) k = std::pow(k, 0.4f); return snap(p, p.min + (p.max - p.min) * k);
}
std::string paramText(const ParamInfo& p, float v, bool unit) {
  if (p.scale == Scale::Toggle) return v >= .5f ? "On" : "Off";
  if (p.scale == Scale::Choice) { int k = int(v + .5f); return k >= 0 && k < int(p.choices.size()) ? p.choices[size_t(k)] : std::to_string(k); }
  std::string u = p.unit; char b[48]; if (u == "dB" && bent(p) && v <= p.min) return unit ? "-inf dB" : "-inf";
  if (u == "Hz" && v >= 1000) { v /= 1000; u = "kHz"; } else if (u == "ms" && v >= 1000) { v /= 1000; u = "s"; } else if (u == "s" && v < 1 && v > 0) { v *= 1000; u = "ms"; }
  float a = std::fabs(v); int d = p.scale == Scale::Int ? 0 : u == "dB" ? 1 : u == "%" ? (p.max - p.min <= 10 ? 1 : 0) : u == "kHz" ? (a < 10 ? 2 : 1) : a < 1 ? 2 : a < 10 ? (u == "Hz" ? 1 : 2) : a < 100 ? 1 : 0;
  snprintf(b, sizeof b, "%.*f", d, double(v)); if (strtod(b, nullptr) == 0 && b[0] == '-') memmove(b, b + 1, strlen(b)); // no "-0.0"
  std::string s = b; if (unit && !u.empty()) s += u == ":1" || u == "%" || u == "x" ? u : " " + u; return s;
}
bool parseParam(const ParamInfo& p, const std::string& text, float& out) {
  std::string s; for (char c : text) if (!isspace(static_cast<unsigned char>(c))) s += char(tolower(static_cast<unsigned char>(c))); if (s.empty()) return false;
  auto put = [&](double v) { if (!std::isfinite(v)) return false; out = snap(p, float(v)); return true; };
  if (p.scale == Scale::Choice) {
    int part = -1; for (size_t k = 0; k < p.choices.size(); ++k) { std::string c; for (char x : p.choices[k]) if (!isspace(static_cast<unsigned char>(x))) c += char(tolower(static_cast<unsigned char>(x))); if (c == s) return put(double(k)); if (part < 0 && c.rfind(s, 0) == 0) part = int(k); }
    return part >= 0 && put(part);
  }
  if (p.scale == Scale::Toggle) { if (s == "on" || s == "yes" || s == "1") return put(1); if (s == "off" || s == "no" || s == "0") return put(0); return false; }
  if (s == "-inf" || s == "inf-") return put(p.min); if (s == "inf" || s == "+inf") return put(p.max);
  if (p.unit == "Hz" && s[0] >= 'a' && s[0] <= 'g' && s.size() >= 2) { // a note name
    static const int semi[] = {9, 11, 0, 2, 4, 5, 7}; int n = semi[s[0] - 'a']; size_t k = 1; if (s[k] == '#') { ++n; ++k; } else if (s[k] == 'b') { --n; ++k; } char* e; long o = strtol(s.c_str() + k, &e, 10); if (e == s.c_str() + k || *e) return false; return put(440 * std::pow(2., (n + 12. * double(o + 1) - 69) / 12));
  }
  for (char& c : s) if (c == ',') c = '.'; if (s[0] == '+') s.erase(0, 1); char* e; double v = strtod(s.c_str(), &e); if (e == s.c_str()) return false; std::string u = e;
  if (u == "k" || u == "khz") v *= 1000; else if (p.unit == "ms" && u == "s") v *= 1000; else if (p.unit == "s" && u == "ms") v /= 1000; else if (!u.empty()) { std::string own; for (char c : p.unit) own += char(tolower(static_cast<unsigned char>(c))); if (u != own && !(own == ":1" && (u == ":" || u == ":1")) && !(own == "%" && u == "%") && !(own == "db" && u == "d")) return false; }
  return put(v);
}
float dragParam(const ParamInfo& p, float start, float px, bool fine) { float k = paramToKnob(p, start) + px / (fine ? 2000.f : 200.f); return knobToParam(p, k); }
float stepParam(const ParamInfo& p, float v, int n, bool fine) { if (steppy(p)) return snap(p, v + float(n)); return knobToParam(p, paramToKnob(p, v) + float(n) * (fine ? .002f : .02f)); }
InsertAt findInsert(const Session& s, Id id) { for (auto& t : s.tracks) for (auto& i : t->inserts) if (i.id == id) return {t.get(), &i}; return {}; }
Insert* editInsert(Session& s, Id id) { auto f = findInsert(s, id); if (!f) return nullptr; for (auto& i : s.edit(f.track->id)->inserts) if (i.id == id) return &i; return nullptr; }
float insertValue(const Insert& i, const ParamInfo& p) { auto f = i.params.find(p.id); return f == i.params.end() ? p.def : f->second; }
} // namespace daw
