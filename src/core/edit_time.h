#pragma once
// Showing, typing and snapping positions. Every ruler, counter, grid and nudge value goes through here.
#include "core/model.h"
#include <functional>
namespace daw {
enum class TimeFormat : uint8_t { Bars, MinSec, Timecode, Samples, Feet };
constexpr int kTimeFormats = 5;
double beatAt(const TempoMap& m, int64_t t); // like samplesToBeats, but a sample that a tick lands on gives that exact tick, so repeated edits never drift
const char* timeFormatName(TimeFormat f);
FrameRate filmRate(FrameRate video); // the 35 mm rate behind feet and frames: 30 and 60 fps pictures come from 24 fps film, 50 from 25
std::string formatTime(const Session& s, int64_t t, TimeFormat f);                      // "5|3|240", "1:02.500", "01:00:10:12", "48000", "123+04"
std::string formatLength(const Session& s, int64_t len, TimeFormat f, int64_t at = 0);  // the same for a length that starts at `at`; one bar is "1|0|000"
// Reads what a person types. The way it is written decides the format ("5|3", "1:02.5", "01:00:10:12", "123+04", "250ms", "1.5s", "48000 samples"); a bare number is read as f.
// Missing timecode fields come from the session start, so "10:12" works in a session that starts at one hour. A leading + or - moves from `from`.
bool parseTime(const Session& s, const std::string& text, TimeFormat f, int64_t& t, int64_t from = 0);
bool parseLength(const Session& s, const std::string& text, TimeFormat f, int64_t& len, int64_t at = 0);

struct Step { // a grid or nudge size
  enum Unit : uint8_t { Bars, Beats, Seconds, Frames, Samples, Feet } unit = Beats; double n = 1; // Beats counts quarter notes: 1/16 is 0.25, a dotted eighth 0.75, an eighth triplet 1/3
  bool operator==(const Step&) const = default;
};
std::string stepName(Step g);
std::vector<Step> stepChoices(TimeFormat f);
Json stepToJson(Step g); Step stepFromJson(const Json& j, Step def);
int64_t stepBy(const Session& s, int64_t t, Step g, double times);  // t moved by a number of steps; musical steps follow the tempo
int64_t snapTo(const Session& s, Step g, int64_t t, int dir = 0);   // nearest line; dir -1: the line at or before t, 1: at or after
// Calls line(position, level) for every line from a to b, 0 for bars or the largest unit, 1 for beats, 2 for finer. Lines closer than minGap samples are thinned to a coarser step.
void gridLines(const Session& s, Step g, int64_t a, int64_t b, double minGap, const std::function<void(int64_t, int)>& line);
// The marks of a ruler: labelled ones at least labelGap apart, small ones between.
void rulerMarks(const Session& s, TimeFormat f, int64_t a, int64_t b, double labelGap, const std::function<void(int64_t, bool label)>& mark);
} // namespace daw
