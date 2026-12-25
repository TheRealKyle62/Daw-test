# Edit window and clip editing
You own `src/core/edit*`, `src/ui/edit*`, `tests/edit_*`. Codes: TRN-02, TRN-05, TRN-10, TRN-11, TRN-16 to TRN-20, all EDT, AUT-04 to AUT-08 and AUT-13, UIX-02, VID-17 and VID-19 rulers. Not yours: transport bar, track creation, files, piano roll.

- Panel "Edit", docked `center`, open by default. Headers on the left (name, colour, arm, solo, mute, height drag, playlist, view choice), clips on the right, rulers on top (bars, min:sec, timecode, samples, feet and frames, tempo, metre, markers; each can hide). Respect hidden, pinned, folders, height. Use `app.togglePlay()`, `app.locate()`, `app.playhead()`.
- Waveforms from a min/max pyramid built on `app.job` and saved beside the media file, sample-level drawing when zoomed right in. 60 frames a second with 200 tracks and 10,000 clips: draw only what shows.
- The logic in `src/core/edit.h` works on Session plus a selection. Edits that should not change the sound must null through `renderSession`.
- Hooks for later people, documented in your header: time-stretch trim, scrub, spotting from a sound library.
- This is the heart of the program. Smart Tool feel, shuffle, comping and automation editing matter most.
