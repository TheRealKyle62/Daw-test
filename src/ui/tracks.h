#pragma once
// The track list, new tracks and everything done to whole tracks.
#include "app/app.h"
#include "core/tracks.h"
namespace daw {
void openNewTracks(App& app);
std::set<Id> pickedTracks(App& app);                      // the selected tracks, or the focused one
void selectTrack(App& app, Id id, bool add, bool range);  // click, Ctrl+click, Shift+click
void trackMenu(App& app, Id id);                          // the right-click menu, inside an open popup
void editTracks(App& app, const char* undoName, const std::function<void(Session&, const std::set<Id>&)>& f);
void renameTrack(App& app, Id id);                        // opens the name box
void colourGrid(App& app, const std::set<Id>& ids);       // palette and custom colour, inside an open popup
} // namespace daw
