#include "dsp/presets.h"
#include "test.h"
#include <filesystem>
#include <fstream>
using namespace daw;
static std::vector<Preset> two() { return {{"First", {"one", "warm"}, {{"gain", -3.f}}}, {"Second", {}, {}, Json::object().set("x", 2)}}; }
REGISTER_PRESETS("test.presets", two)
TEST("fx presets: lists, applying and searching") {
  auto v = presetsFor("test.presets"); CHECK(v.size() == 2 && v[0].name == "First" && !v[0].user); CHECK(presetsFor("no such type").empty());
  Insert i; i.id = 7; i.type = "trim"; i.bypass = true; i.side = 3; i.params["mono"] = 1; applyPreset(i, v[0]); CHECK(i.id == 7 && i.bypass && i.side == 3 && i.params.size() == 1 && i.params["gain"] == -3.f); CHECK(matchesPreset(i, v[0]) && !matchesPreset(i, v[1])); i.params["gain"] = -4; CHECK(!matchesPreset(i, v[0]));
  CHECK(presetMatches(v[0], "WARM fir") && !presetMatches(v[0], "warm cold") && presetMatches(v[0], ""));
  Json s; setFavourite(s, "trim", "A", true); setFavourite(s, "trim", "B", true); setFavourite(s, "trim", "A", true); CHECK(s["favPresets"].size() == 2 && isFavourite(s, "trim", "A") && !isFavourite(s, "comp", "A")); setFavourite(s, "trim", "A", false); CHECK(!isFavourite(s, "trim", "A") && isFavourite(s, "trim", "B"));
}
TEST("fx presets: the user's own survive saving, odd names and damaged files") {
  std::string dir = "/tmp/daw_presets_test"; std::filesystem::remove_all(dir); Preset p{"Bass: 50% \"wide\" / caf\xc3\xa9", {"bass"}, {{"gain", -2.25f}}, Json::object().set("list", Json::array().push(1).push(2))}; std::string e;
  CHECK(saveUserPreset(dir, "trim", p, &e)); p.params["gain"] = -1.5f; CHECK(saveUserPreset(dir, "trim", p, &e)); CHECK(saveUserPreset(dir, "trim", {"con", {}, {}}, &e)); CHECK(!saveUserPreset(dir, "trim", {"", {}, {}}, &e) && !e.empty());
  { std::ofstream f(dir + "/trim/broken.json"); f << "{\"format\":\"daw-preset\",\"name\":"; } { std::ofstream f(dir + "/trim/other.json"); f << "[1,2]"; }
  auto v = userPresets(dir, "trim"); CHECK(v.size() == 2); if (v.size() == 2) { CHECK(v[0].name == p.name && v[0].params["gain"] == -1.5f && v[0].state.dump() == p.state.dump() && v[0].tags == p.tags && v[0].user); CHECK(v[1].name == "con"); }
  CHECK(userPresets(dir, "comp").empty()); CHECK(deleteUserPreset(dir, "trim", p.name) && !deleteUserPreset(dir, "trim", p.name)); CHECK(userPresets(dir, "trim").size() == 1); std::filesystem::remove_all(dir);
}
