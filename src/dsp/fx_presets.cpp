// Preset lists, the user's preset files and favourites.
#include "dsp/presets.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
namespace fs = std::filesystem;
namespace daw {
namespace {
std::vector<std::pair<std::string, PresetList>>& lists() { static std::vector<std::pair<std::string, PresetList>> v; return v; }
fs::path utf8(const std::string& s) { return fs::path(reinterpret_cast<const char8_t*>(s.c_str())); }
std::string lower(std::string s) { for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; }
// A file name every system accepts. Characters it cannot hold become an underscore, and the real name is kept inside the file.
std::string fileName(const std::string& name) {
  std::string o; for (char c : name) o += static_cast<unsigned char>(c) < 32 || strchr("<>:\"/\\|?*", c) ? '_' : c;
  while (!o.empty() && (o.back() == '.' || o.back() == ' ')) o.pop_back();
  while (!o.empty() && o.front() == ' ') o.erase(o.begin());
  static const char* taken[] = {"con", "prn", "aux", "nul", "com1", "com2", "com3", "com4", "com5", "com6", "com7", "com8", "com9", "lpt1", "lpt2", "lpt3", "lpt4", "lpt5", "lpt6", "lpt7", "lpt8", "lpt9"};
  std::string stem = lower(o.substr(0, o.find('.'))); for (auto* t : taken) if (stem == t) o = "_" + o;
  if (o.size() > 120) { size_t n = 120; while (n && (static_cast<unsigned char>(o[n]) & 0xC0) == 0x80) --n; o.resize(n); } // never cuts a letter in half
  return o.empty() ? "Preset" : o;
}
std::string folder(const std::string& dir, const std::string& type) { return dir + "/" + fileName(type); }
bool readFile(const fs::path& p, std::string& out) { std::ifstream f(p, std::ios::binary); if (!f) return false; std::stringstream s; s << f.rdbuf(); out = s.str(); return true; }
} // namespace
AddPresets::AddPresets(const char* type, PresetList make) { lists().emplace_back(type, make); }
std::vector<Preset> presetsFor(const std::string& type) {
  std::vector<Preset> o; for (auto& [t, make] : lists()) if (t == type) { auto v = make(); o.insert(o.end(), std::make_move_iterator(v.begin()), std::make_move_iterator(v.end())); }
  return o;
}
void applyPreset(Insert& i, const Preset& p) { i.params = p.params; i.state = p.state; }
Preset presetFrom(const Insert& i, const std::string& name, const std::vector<std::string>& tags) { Preset p; p.name = name; p.tags = tags; p.params = i.params; p.state = i.state; p.user = true; return p; }
bool matchesPreset(const Insert& i, const Preset& p) { return i.params == p.params && i.state.dump() == p.state.dump(); }
Json presetToJson(const std::string& type, const Preset& p) {
  Json j = Json::object(), tags = Json::array(), par = Json::object(); for (auto& t : p.tags) tags.push(t); for (auto& [k, v] : p.params) par.set(k, v);
  j.set("format", "daw-preset").set("version", 1).set("type", type).set("name", p.name).set("tags", tags).set("params", par); if (!p.state.isNull()) j.set("state", p.state); return j;
}
bool presetFromJson(const Json& j, Preset& o, std::string* type) {
  if (j["format"].s() != "daw-preset" || j["name"].s().empty()) return false;
  o = {}; o.name = j["name"].s(); o.user = true; o.state = j["state"]; for (auto& t : j["tags"].arr()) if (t.isStr()) o.tags.push_back(t.s());
  for (auto& [k, v] : j["params"].obj()) if (v.isNum()) o.params[k] = v.f();
  if (type) *type = j["type"].s();
  return true;
}
std::vector<Preset> userPresets(const std::string& dir, const std::string& type) {
  std::vector<Preset> o; std::error_code ec;
  for (fs::directory_iterator it(utf8(folder(dir, type)), ec), end; !ec && it != end; it.increment(ec)) {
    if (lower(it->path().extension().string()) != ".json") continue;
    std::string text, t; Json j; Preset p; if (readFile(it->path(), text) && Json::parse(text, j) && presetFromJson(j, p, &t) && t == type) o.push_back(std::move(p));
  }
  std::sort(o.begin(), o.end(), [](auto& a, auto& b) { return lower(a.name) < lower(b.name); }); return o;
}
bool saveUserPreset(const std::string& dir, const std::string& type, const Preset& p, std::string* err) {
  auto bad = [&](const char* m) { if (err) *err = m; return false; }; if (p.name.empty()) return bad("Give the preset a name first.");
  std::error_code ec; fs::create_directories(utf8(folder(dir, type)), ec); if (ec) return bad("The presets folder could not be made. Check that the disk is not full or read-only.");
  fs::path to = utf8(folder(dir, type) + "/" + fileName(p.name) + ".json"), tmp = to; tmp += ".new";
  { std::ofstream f(tmp, std::ios::binary); f << presetToJson(type, p).dump(1); f.close(); if (!f) { fs::remove(tmp, ec); return bad("The preset could not be written. Check that the disk is not full or read-only."); } }
  fs::rename(tmp, to, ec); if (ec) { std::error_code e2; fs::remove(tmp, e2); return bad("The preset could not be written. Another program may have the old one open."); } return true;
}
bool deleteUserPreset(const std::string& dir, const std::string& type, const std::string& name) { std::error_code ec; return fs::remove(utf8(folder(dir, type) + "/" + fileName(name) + ".json"), ec) && !ec; }
bool isFavourite(const Json& s, const std::string& type, const std::string& name) { std::string k = type + "/" + name; for (auto& f : s["favPresets"].arr()) if (f.s() == k) return true; return false; }
void setFavourite(Json& s, const std::string& type, const std::string& name, bool on) {
  std::string k = type + "/" + name; Json a = Json::array(); for (auto& f : s["favPresets"].arr()) if (f.s() != k) a.push(f); if (on) a.push(k); s.set("favPresets", a);
}
bool presetMatches(const Preset& p, const std::string& search) {
  std::string all = lower(p.name); for (auto& t : p.tags) all += " " + lower(t);
  std::stringstream ss(lower(search)); std::string w; while (ss >> w) if (all.find(w) == std::string::npos) return false; return true;
}
} // namespace daw
