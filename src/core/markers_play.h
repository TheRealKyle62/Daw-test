#pragma once
// Where playback starts, stops and goes round, worked out from the insertion point, the selection and the transport's settings.
#include "core/model.h"
namespace daw {
struct PlayOptions { // kept in Session::extra["transport"]
  bool loop = false, pre = false, post = false, follow = false; // follow: the insertion point stays where playback stopped
  bool bars = true; double preLen = 1, postLen = 1;             // roll lengths in bars, or in seconds
  bool own = false; int64_t a = 0, b = 0;                       // own: the play range is a..b instead of the edit selection
  bool click = false, count = false; int countBars = 1; bool clickRecOnly = false;
  bool operator==(const PlayOptions&) const = default;
};
PlayOptions playOptions(const Session& s); void setPlayOptions(Session& s, const PlayOptions& o);
struct PlayPlan { int64_t from = 0, stop = -1, a = 0, b = 0; bool loop = false; }; // stop -1: play on. a..b: the loop
PlayPlan planPlay(const Session& s, const PlayOptions& o, int64_t cursor, int64_t selA, int64_t selB);
int64_t rollBack(const Session& s, const PlayOptions& o, int64_t t);    // t minus the pre-roll, never before 0
int64_t rollOn(const Session& s, const PlayOptions& o, int64_t t);      // t plus the post-roll
int64_t barStep(const Session& s, int64_t t, int dir);                  // the bar line before or after t
double countBeats(const Session& s, const PlayOptions& o, int64_t t);   // length of the count-in before t, in quarter notes
} // namespace daw
