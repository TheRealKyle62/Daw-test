#pragma once
// Presets as plain data: factory ones built into the program, and the user's own as one small JSON file each.
// Main thread or worker threads only, never the audio thread.
//
// Putting one on an insert:   app.doc.edit("Load preset", [&](Session& s) { applyPreset(insert, preset); return true; });
// Adding factory presets for a processor of your own, in any .cpp under src/dsp or src/inst:
//   static std::vector<Preset> mine() { return {{"Vocal", {"voice"}, {{"thresh", -18.f}, {"ratio", 3.f}}}}; }
//   REGISTER_PRESETS("comp", mine)
#include "core/json.h"
#include "core/model.h"
#include <map>
#include <string>
#include <vector>
namespace daw {
struct Preset {
  std::string name;
  std::vector<std::string> tags;       // short lower-case words: "pad", "dark", "voice"
  std::map<std::string, float> params; // by ParamInfo::id, in the parameter's own unit. Anything not listed goes back to its default
  Json state;                          // same shape as Insert::state. Null puts the processor back to how it starts
  bool user = false;                   // the user's own, so it can be renamed or deleted
};
std::vector<Preset> presetsFor(const std::string& type); // factory presets, in the order to show them. Empty when there are none
void applyPreset(Insert& i, const Preset& p);            // replaces every parameter and the state; keeps id, name, bypass and sidechain
Preset presetFrom(const Insert& i, const std::string& name, const std::vector<std::string>& tags = {});
bool matchesPreset(const Insert& i, const Preset& p);    // true while nothing has been changed since it was loaded

// The user's own presets live in <dir>/<type>/<name>.json, where dir is App::settingsDir + "/Presets".
std::vector<Preset> userPresets(const std::string& dir, const std::string& type); // sorted by name; damaged files are skipped
bool saveUserPreset(const std::string& dir, const std::string& type, const Preset& p, std::string* err = nullptr); // replaces one with the same name
bool deleteUserPreset(const std::string& dir, const std::string& type, const std::string& name);
Json presetToJson(const std::string& type, const Preset& p);
bool presetFromJson(const Json& j, Preset& out, std::string* type = nullptr);

// Favourites are kept in the program settings under "favPresets" as "type/name", so every window shows the same ones.
bool isFavourite(const Json& settings, const std::string& type, const std::string& name);
void setFavourite(Json& settings, const std::string& type, const std::string& name, bool on);
// Every word typed must appear in the name or a tag. Case does not matter; an empty search matches everything.
bool presetMatches(const Preset& p, const std::string& search);

using PresetList = std::vector<Preset> (*)();
struct AddPresets { AddPresets(const char* type, PresetList make); };
#define DAW_PRESET_CAT2(a, b) a##b
#define DAW_PRESET_CAT(a, b) DAW_PRESET_CAT2(a, b)
#define REGISTER_PRESETS(type, fn) static ::daw::AddPresets DAW_PRESET_CAT(presets_, __COUNTER__)(type, fn);
} // namespace daw
