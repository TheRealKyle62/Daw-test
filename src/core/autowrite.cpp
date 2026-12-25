#include "core/autowrite.h"
#include <algorithm>
#include <cmath>
namespace daw {
unsigned autoKind(const std::string& t) {
  if (t == "vol") return AutoVol; if (t == "pan" || t == "panR") return AutoPan; if (t == "mute") return AutoMute;
  if (t.rfind("send:", 0) == 0) { size_t k = t.rfind(':'); std::string w = t.substr(k + 1); return w == "vol" ? AutoSendVol : w == "pan" ? AutoSendPan : AutoSendMute; }
  return AutoFx;
}
unsigned suspended(const Session& s, const Track& t) { return unsigned(s.extra["autoSuspend"].i() | t.extra["autoSuspend"].i()) & AutoAll; }
void suspend(Session& s, Id track, unsigned kinds, bool off) {
  Json* j = &s.extra; if (track) { auto* t = s.edit(track); if (!t) return; j = &t->extra; }
  unsigned v = unsigned((*j)["autoSuspend"].i()); j->set("autoSuspend", int(off ? v | kinds : v & ~kinds));
}
bool autoPlays(const Session& s, const Track& t, const AutoLane& l) { return l.on && t.autoMode != AutoMode::Off && !l.pts.empty() && !(suspended(s, t) & autoKind(l.target)); }

std::vector<Modulator> modulators(const Track& t) {
  std::vector<Modulator> v; if (t.extra.isNull()) return v;
  for (auto& j : t.extra["mods"].arr()) {
    Modulator m; m.id = Id(j["id"].i()); m.on = j["on"].b(true); m.follow = j["follow"].b(); m.target = j["target"].s(); m.depth = j["depth"].f();
    m.wave = Wave(std::clamp<int64_t>(j["wave"].i(), 0, int(Wave::Steps))); m.sync = j["sync"].b(true); m.beats = std::clamp(j["beats"].d(4), 1.0 / 64, 4096.0); m.hz = std::clamp(j["hz"].d(1), 0.001, 50.0); m.phase = std::clamp(j["phase"].f(), 0.f, 1.f);
    m.source = Id(j["source"].i()); m.attack = std::clamp(j["attack"].f(10), 0.1f, 5000.f); m.release = std::clamp(j["release"].f(200), 1.f, 20000.f); m.gainDb = std::clamp(j["gain"].f(), -60.f, 60.f);
    if (!m.target.empty()) v.push_back(std::move(m));
  }
  return v;
}
void setModulators(Track& t, const std::vector<Modulator>& v) {
  Json a = Json::array();
  for (auto& m : v) {
    Json j = Json::object(); j.set("id", m.id).set("target", m.target).set("depth", m.depth); if (!m.on) j.set("on", false);
    if (m.follow) j.set("follow", true).set("source", m.source).set("attack", m.attack).set("release", m.release).set("gain", m.gainDb);
    else j.set("wave", int(m.wave)).set("sync", m.sync).set("beats", m.beats).set("hz", m.hz).set("phase", m.phase);
    a.push(std::move(j));
  }
  t.extra.set("mods", std::move(a));
}
static float dice(uint64_t k) { k += 0x9E3779B97F4A7C15ull; k = (k ^ k >> 30) * 0xBF58476D1CE4E5B9ull; k = (k ^ k >> 27) * 0x94D049BB133111EBull; k ^= k >> 31; return float(int64_t(k >> 40) - (1 << 23)) / float(1 << 23); }
float waveAt(const Modulator& m, double beat, double sec) {
  double c = (m.sync ? beat / m.beats : sec * m.hz) + double(m.phase), k = std::floor(c); float x = float(c - k); uint64_t seed = uint64_t(m.id) * 0x9E3779B97F4A7C15ull;
  switch (m.wave) {
  case Wave::Sine: return std::sin(x * 6.28318530718f);
  case Wave::Triangle: return x < 0.25f ? 4 * x : x < 0.75f ? 2 - 4 * x : 4 * x - 4;
  case Wave::SawUp: return 2 * x - 1;
  case Wave::SawDown: return 1 - 2 * x;
  case Wave::Square: return x < 0.5f ? 1.f : -1.f;
  case Wave::Smooth: { float a = dice(seed ^ uint64_t(int64_t(k))), b = dice(seed ^ uint64_t(int64_t(k) + 1)); return a + (b - a) * x * x * (3 - 2 * x); }
  case Wave::Steps: return dice(seed ^ uint64_t(int64_t(k)));
  }
  return 0;
}
} // namespace daw
