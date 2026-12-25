#include "inst/sampler.h"
#include "io/file.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>
#include <sstream>
namespace daw::inst {
Json zonesToJson(const std::vector<Zone>& zs) {
  Json a = Json::array(); const Zone d; for (auto& z : zs) { Json j = Json::object(); j.set("ref", z.ref); auto o = [&](const char* k, auto v, auto w) { if (v != w) j.set(k, v); };
    o("name", z.name, d.name); o("lk", z.loKey, d.loKey); o("hk", z.hiKey, d.hiKey); o("lv", z.loVel, d.loVel); o("hv", z.hiVel, d.hiVel); o("root", z.root, d.root); o("tune", z.tune, d.tune); o("gain", z.gainDb, d.gainDb); o("pan", z.pan, d.pan); o("track", z.track, d.track); o("start", z.start, d.start); o("end", z.end, d.end); o("loop", z.loop, false); o("rev", z.reverse, false); o("shot", z.oneShot, false); o("release", z.onRelease, false); o("la", z.loopA, d.loopA); o("lb", z.loopB, d.loopB); o("fade", z.fade, d.fade); o("group", z.group, 0); o("off", z.offBy, 0); o("seqLen", z.seqLen, 1); o("seqPos", z.seqPos, 1); o("lr", z.loRand, 0.f); o("hr", z.hiRand, 1.f); if (z.ownEnv) j.set("env", Json::array().push(z.a).push(z.d).push(z.s).push(z.r)); a.push(j); }
  return Json::object().set("zones", a);
}
std::vector<Zone> zonesFromJson(const Json& s) {
  std::vector<Zone> o; auto u7 = [](const Json& j, int d) { return int(std::clamp<int64_t>(j.i(d), 0, 127)); };
  for (auto& j : s["zones"].arr()) { if (o.size() >= 4096) break; Zone z; z.ref = j["ref"].s(); z.name = j["name"].s(); z.loKey = u7(j["lk"], 0); z.hiKey = u7(j["hk"], 127); z.loVel = u7(j["lv"], 0); z.hiVel = u7(j["hv"], 127); z.root = u7(j["root"], 60); z.tune = std::clamp(j["tune"].f(), -9600.f, 9600.f); z.gainDb = std::clamp(j["gain"].f(), -144.f, 24.f); z.pan = std::clamp(j["pan"].f(), -100.f, 100.f); z.track = std::clamp(j["track"].f(100), -1200.f, 1200.f); z.start = std::max<int64_t>(0, j["start"].i()); z.end = std::max<int64_t>(0, j["end"].i()); z.loop = j["loop"].b(); z.reverse = j["rev"].b(); z.oneShot = j["shot"].b(); z.onRelease = j["release"].b(); z.loopA = std::max<int64_t>(0, j["la"].i()); z.loopB = std::max<int64_t>(0, j["lb"].i()); z.fade = std::max<int64_t>(0, j["fade"].i()); z.group = int(j["group"].i()); z.offBy = int(j["off"].i()); z.seqLen = int(std::clamp<int64_t>(j["seqLen"].i(1), 1, 100)); z.seqPos = int(std::clamp<int64_t>(j["seqPos"].i(1), 1, 100)); z.loRand = j["lr"].f(0); z.hiRand = j["hr"].f(1); if (auto& e = j["env"].arr(); e.size() == 4) { z.ownEnv = true; z.a = e[0].f(); z.d = e[1].f(); z.s = std::clamp(e[2].f(), 0.f, 100.f); z.r = e[3].f(); } o.push_back(std::move(z)); }
  return o;
}
std::vector<Zone> zonesFromSlices(const std::string& ref, const std::vector<int64_t>& at, int64_t frames, int first) {
  std::vector<Zone> v; for (size_t k = 0; k < at.size() && first + int(k) < 128; ++k) { Zone z; z.ref = ref; z.name = "Slice " + std::to_string(k + 1); z.loKey = z.hiKey = z.root = first + int(k); z.start = at[k]; z.end = k + 1 < at.size() ? at[k + 1] : frames; z.oneShot = true; v.push_back(z); } return v;
}
std::string keyName(int k) { static const char* n[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}; return std::string(n[((k % 12) + 12) % 12]) + std::to_string(k / 12 - 1); }
int keyFromText(const std::string& s) {
  if (s.empty()) return -1; if (std::isdigit(static_cast<unsigned char>(s[0]))) { int v = atoi(s.c_str()); return v >= 0 && v < 128 ? v : -1; } static const int semi[] = {9, 11, 0, 2, 4, 5, 7}; int c = std::tolower(static_cast<unsigned char>(s[0])); if (c < 'a' || c > 'g') return -1; size_t i = 1; int v = semi[c - 'a']; if (i < s.size() && s[i] == '#') { ++v; ++i; } else if (i < s.size() && s[i] == 'b') { --v; ++i; }
  if (i >= s.size() || (!std::isdigit(static_cast<unsigned char>(s[i])) && s[i] != '-')) return -1; v += (atoi(s.c_str() + i) + 1) * 12; return v >= 0 && v < 128 ? v : -1;
}
std::string SfzReport::text() const {
  std::string o = std::to_string(regions) + (regions == 1 ? " zone loaded." : " zones loaded."); if (!missing.empty()) { o += "\n\nThese samples could not be found:"; for (size_t k = 0; k < missing.size() && k < 12; ++k) o += "\n  " + missing[k]; if (missing.size() > 12) o += "\n  and " + std::to_string(missing.size() - 12) + " more"; }
  for (auto& n : notes) o += "\n\n" + n; if (!ignored.empty()) { o += "\n\nThese settings are not supported and were left out:"; for (auto& [k, n] : ignored) o += "\n  " + k + " (" + std::to_string(n) + (n == 1 ? " time)" : " times)"); } return o;
}
namespace {
using Ops = std::map<std::string, std::string>;
struct Reader {
  std::string folder, prefix; std::vector<Ops> regions; Ops scope[4]; int level = -1; std::vector<std::pair<std::string, std::string>> defs; SfzReport& rep; size_t total = 0; std::vector<std::string> open; std::set<std::string> sections; // scope: global, master, group, region
  explicit Reader(SfzReport& r) : rep(r) {}
  void flush() { if (level == 3 && regions.size() < 20000) { Ops o = scope[0]; for (int k = 1; k < 4; ++k) for (auto& [a, b] : scope[k]) o[a] = b; regions.push_back(std::move(o)); } if (level == 3) scope[3].clear(); }
  static bool name(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '#'; }
  void line(std::string s, int depth) {
    if (s.rfind("#include", 0) == 0) { auto a = s.find('"'), b = s.rfind('"'); if (a != std::string::npos && b > a && depth < 8) { std::string f = s.substr(a + 1, b - a - 1); std::replace(f.begin(), f.end(), '\\', '/'); std::ifstream in(osPath(joinPath(folder, f)), std::ios::binary); if (in && total < (16u << 20)) { std::stringstream ss; ss << in.rdbuf(); text(ss.str(), depth + 1); } else rep.missing.push_back(f); } return; }
    if (s.rfind("#define", 0) == 0) { std::stringstream ss(s.substr(7)); std::string k, v; ss >> k >> v; if (k.size() > 1 && k[0] == '$') { std::erase_if(defs, [&](auto& d) { return d.first == k; }); defs.emplace_back(k, v); std::sort(defs.begin(), defs.end(), [](auto& a, auto& b) { return a.first.size() > b.first.size(); }); } return; }
    for (auto& [k, v] : defs) for (size_t p = 0; (p = s.find(k, p)) != std::string::npos && s.size() < 4096;) { s.replace(p, k.size(), v); p += v.size(); }
    size_t i = 0; while (i < s.size()) {
      if (std::isspace(static_cast<unsigned char>(s[i]))) { ++i; continue; }
      if (s[i] == '<') { size_t e = s.find('>', i); if (e == std::string::npos) return; std::string h = s.substr(i + 1, e - i - 1); flush(); if (h == "global") { level = 0; for (auto& x : scope) x.clear(); } else if (h == "master") { level = 1; scope[1].clear(); scope[2].clear(); } else if (h == "group") { level = 2; scope[2].clear(); } else if (h == "region") level = 3; else if (h == "control") level = 4; else { level = 5; ++rep.ignored["<" + h + ">"]; } i = e + 1; continue; }
      size_t e = s.find('=', i); if (e == std::string::npos) return; std::string k = s.substr(i, e - i); while (!k.empty() && std::isspace(static_cast<unsigned char>(k.back()))) k.pop_back(); // the value runs to the next "word=" or "<", because sample names may hold spaces
      size_t z = e + 1, end = s.size(); for (size_t q = z; q < s.size(); ++q) { if (s[q] == '<') { end = q; break; } if (s[q] == '=') { size_t w = q; while (w > z && name(s[w - 1])) --w; if (w > z && std::isspace(static_cast<unsigned char>(s[w - 1]))) { end = w; break; } } }
      std::string v = s.substr(z, end - z); while (!v.empty() && std::isspace(static_cast<unsigned char>(v.back()))) v.pop_back(); while (!v.empty() && std::isspace(static_cast<unsigned char>(v.front()))) v.erase(v.begin()); std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return char(std::tolower(c)); });
      if (level == 4) { if (k == "default_path") prefix = v; else if (k == "note_offset") noteOff = atoi(v.c_str()); else if (k == "octave_offset") octOff = atoi(v.c_str()); else ++rep.ignored[k]; } else if (level >= 0 && level < 4) { if (k == "sample") v = prefix + v; scope[level][k] = v; } i = end;
    }
  }
  void text(const std::string& t, int depth) {
    total += t.size(); std::string clean; clean.reserve(t.size()); for (size_t i = 0; i < t.size(); ++i) { if (t[i] == '/' && i + 1 < t.size() && t[i + 1] == '*') { size_t e = t.find("*/", i + 2); if (e == std::string::npos) break; i = e + 1; continue; } if (t[i] == '/' && i + 1 < t.size() && t[i + 1] == '/') { while (i < t.size() && t[i] != '\n') ++i; clean += '\n'; continue; } clean += t[i] == '\r' ? '\n' : t[i]; }
    std::stringstream ss(clean); std::string l; while (std::getline(ss, l)) { size_t a = l.find_first_not_of(" \t"); if (a != std::string::npos) line(l.substr(a), depth); } if (!depth) flush();
  }
  int noteOff = 0, octOff = 0;
};
}
bool parseSfz(const std::string& text, const std::string& folder, std::vector<Zone>& zones, std::map<std::string, float>& params, SfzReport& rep, std::string* err) {
  Reader r(rep); r.folder = folder; r.text(text, 0); std::map<std::string, std::string> found; int shift = r.noteOff + 12 * r.octOff; bool first = true, mixed = false; std::map<std::string, float> whole;
  for (auto& o : r.regions) {
    Zone z; bool skip = false; std::map<std::string, float> flt; auto num = [](const std::string& v) { double d = atof(v.c_str()); return std::isfinite(d) ? float(std::clamp(d, -1e9, 1e9)) : 0.f; }; auto key = [&](const std::string& v, int d) { int k = keyFromText(v); return k < 0 ? (v == "-1" ? -1 : d) : std::clamp(k + shift, 0, 127); }; float transpose = 0; bool loops = false; std::string mode;
    if (auto it = o.find("key"); it != o.end()) { z.loKey = z.hiKey = z.root = key(it->second, 60); }
    for (auto& [k, v] : o) {
      if (k == "sample") z.ref = v; else if (k == "key") {} else if (k == "lokey") { z.loKey = key(v, 0); if (z.loKey < 0) { z.loKey = 1; z.hiKey = 0; } } else if (k == "hikey") { int h = key(v, 127); if (h < 0) skip = true; else z.hiKey = h; } else if (k == "pitch_keycenter") { if (v != "sample") z.root = key(v, 60); } else if (k == "lovel") z.loVel = std::clamp(int(num(v)), 0, 127); else if (k == "hivel") z.hiVel = std::clamp(int(num(v)), 0, 127);
      else if (k == "tune" || k == "pitch") z.tune = num(v); else if (k == "transpose") transpose = num(v); else if (k == "volume" || k == "gain") z.gainDb = std::clamp(num(v), -144.f, 24.f); else if (k == "pan") z.pan = std::clamp(num(v), -100.f, 100.f); else if (k == "pitch_keytrack") z.track = num(v); else if (k == "offset") z.start = std::max<int64_t>(0, int64_t(num(v))); else if (k == "end") { double e = atof(v.c_str()); if (e < 0) skip = true; else z.end = int64_t(e) + 1; }
      else if (k == "loop_mode" || k == "loopmode") mode = v; else if (k == "loop_start" || k == "loopstart") { z.loopA = int64_t(num(v)); loops = true; } else if (k == "loop_end" || k == "loopend") { z.loopB = int64_t(num(v)) + 1; loops = true; } else if (k == "loop_crossfade") z.fade = int64_t(num(v) * 48000); else if (k == "direction") z.reverse = v == "reverse";
      else if (k == "trigger") { if (v == "release" || v == "release_key") z.onRelease = z.oneShot = true; else if (v != "attack") ++rep.ignored["trigger=" + v]; } else if (k == "group" || k == "polyphony_group") z.group = int(num(v)); else if (k == "off_by" || k == "offby") z.offBy = int(num(v)); else if (k == "seq_length") z.seqLen = std::clamp(int(num(v)), 1, 100); else if (k == "seq_position") z.seqPos = std::clamp(int(num(v)), 1, 100); else if (k == "lorand") z.loRand = num(v); else if (k == "hirand") z.hiRand = num(v);
      else if (k == "ampeg_attack") { z.a = num(v) * 1000; z.ownEnv = true; } else if (k == "ampeg_decay") { z.d = num(v) * 1000; z.ownEnv = true; } else if (k == "ampeg_sustain") { z.s = std::clamp(num(v), 0.f, 100.f); z.ownEnv = true; } else if (k == "ampeg_release") { z.r = num(v) * 1000; z.ownEnv = true; }
      else if (k == "cutoff") flt["cutoff"] = std::clamp(num(v), 20.f, 20000.f); else if (k == "resonance") flt["res"] = std::clamp(num(v) * 3, 0.f, 100.f); else if (k == "fil_type" || k == "filtype") { static const std::map<std::string, int> t{{"lpf_4p", 0}, {"lpf_2p", 1}, {"lpf_1p", 1}, {"bpf_2p", 2}, {"hpf_2p", 3}, {"hpf_1p", 3}, {"brf_2p", 4}}; if (t.count(v)) flt["filter"] = float(t.at(v)); else ++rep.ignored["fil_type=" + v]; } else if (k == "amp_veltrack") flt["velo"] = std::clamp(num(v), 0.f, 100.f); else if (k == "bend_up" || k == "bendup") flt["bend"] = std::clamp(std::round(num(v) / 100), 0.f, 48.f);
      else if (k == "region_label" || k == "group_label" || k == "master_label" || k == "global_label" || k == "sw_label") z.name = v; else ++rep.ignored[k];
    }
    if (skip || z.ref.empty()) continue; z.tune += transpose * 100; if (z.ownEnv && !o.count("ampeg_decay")) z.d = 1; if (z.ownEnv && !o.count("ampeg_attack")) z.a = .5f; if (z.ownEnv && !o.count("ampeg_release")) z.r = 30;
    if (z.ref[0] == '*') { ++rep.ignored["sample=" + z.ref]; continue; } std::string file = z.ref; std::replace(file.begin(), file.end(), '\\', '/'); auto [it, fresh] = found.try_emplace(file); if (fresh) { std::string p = folder.empty() ? file : joinPath(folder, file); if (fileExists(p)) it->second = p; else rep.missing.push_back(file); } if (it->second.empty()) continue; z.ref = it->second; if (z.name.empty()) z.name = fileStem(file);
    if (mode == "one_shot") z.oneShot = true; if (mode == "loop_continuous" || mode == "loop_sustain" || (mode.empty() && loops && z.loopB > z.loopA)) z.loop = true; if (mode == "loop_sustain") ++rep.ignored["loop_mode=loop_sustain (loops on after the key comes up)"];
    if (first) whole = flt; else if (whole != flt) mixed = true; first = false; zones.push_back(std::move(z));
  }
  rep.regions = int(zones.size()); params = whole; if (whole.count("cutoff") && !whole.count("filter")) params["filter"] = 1; if (!whole.count("cutoff")) params["filter"] = 6; if (!params.count("velo")) params["velo"] = 100; if (mixed) rep.notes.push_back("Its zones ask for different filter or velocity settings. This sampler has one filter for all zones, so the first zone's settings are used throughout.");
  if (zones.empty()) { if (err) *err = rep.missing.empty() ? "There are no zones in this file that can be played." : "None of the samples this file asks for could be found. Keep them in the same place next to the SFZ file as when it was made."; return false; } return true;
}
bool importSfz(const std::string& path, std::vector<Zone>& z, std::map<std::string, float>& p, SfzReport& r, std::string* err) {
  std::ifstream f(osPath(path), std::ios::binary); if (!f) { if (err) *err = "The file could not be opened."; return false; } std::string t(size_t(8) << 20, 0); f.read(t.data(), std::streamsize(t.size())); t.resize(size_t(f.gcount())); return parseSfz(t, parentPath(path), z, p, r, err);
}
} // namespace daw::inst
