#pragma once
// Sampler zones as plain data, for the sampler itself, its screen, slicing and SFZ import. Insert::state is {"zones": [...]}.
#include "core/json.h"
#include "inst/samples.h"
#include <map>
namespace daw::inst {
struct Zone {
  std::string ref, name; int loKey = 0, hiKey = 127, loVel = 0, hiVel = 127, root = 60; float tune = 0, gainDb = 0, pan = 0, track = 100; // tune in cents, pan -100..100, track: cents a key
  int64_t start = 0, end = 0;                       // in frames of the file. end 0: to the end
  bool loop = false, reverse = false, oneShot = false, onRelease = false; int64_t loopA = 0, loopB = 0, fade = 0;
  int group = 0, offBy = 0, seqLen = 1, seqPos = 1; float loRand = 0, hiRand = 1; bool ownEnv = false; float a = 1, d = 100, s = 100, r = 100; // milliseconds, s in percent
  bool operator==(const Zone&) const = default;
};
Json zonesToJson(const std::vector<Zone>& z); std::vector<Zone> zonesFromJson(const Json& state);
std::vector<Zone> zonesFromSlices(const std::string& ref, const std::vector<int64_t>& at, int64_t frames, int firstKey = 36); // one key a slice, at its own pitch
int keyFromText(const std::string& s); std::string keyName(int key); // "c#4" or "61"; C4 is 60. -1 when it is neither
struct SfzReport { int regions = 0; std::map<std::string, int> ignored; std::vector<std::string> missing, notes; std::string text() const; }; // ignored: opcode and how often it was met
// Reads an SFZ instrument. params gets what belongs to the whole instrument (envelope, filter). False with a reason when there is nothing to play.
bool importSfz(const std::string& path, std::vector<Zone>& zones, std::map<std::string, float>& params, SfzReport& report, std::string* err = nullptr);
bool parseSfz(const std::string& text, const std::string& folder, std::vector<Zone>& zones, std::map<std::string, float>& params, SfzReport& report, std::string* err = nullptr); // folder: where samples and included files are
} // namespace daw::inst
