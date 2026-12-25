#pragma once
// The transport: one place that starts and stops playback. app.togglePlay() comes here.
#include "app/app.h"
#include "core/edit_time.h"
#include "core/markers_play.h"
namespace daw {
void startPlayback(App& app, double speed = 1); // from the insertion point or the play range, with rolls and loop
void stopPlayback(App& app);
void setPlay(App& app, const char* undoName, const std::function<void(PlayOptions&)>& f); // change loop, rolls, click... kept with the session, not in undo
TimeFormat mainFormat(App& app); TimeFormat subFormat(App& app);
} // namespace daw
