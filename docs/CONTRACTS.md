# Rules for everyone working on this

A native Windows DAW in C++20. Clean rewrite: **never open or copy code from the old browser DAW** (`TheRealKyle62/Daw-test`, `/home/claude/daw-test`). Its feature list is the only thing carried over.

## Where things go

| Folder | What | Builds on |
|---|---|---|
| `src/core` | Session data, time, undo, JSON | Linux and Windows, no platform code |
| `src/dsp`, `src/inst` | Effects, instruments, MIDI effects | both |
| `src/engine` | Real-time mixer | both |
| `src/offline` | Stretch, pitch, restoration, analysis | both |
| `src/io` | File formats, session files, import and export | both |
| `src/video`, `src/plug`, `src/app`, `src/ui` | Windows only: video, plugins, window, screens | Windows |

CMake finds files by folder. **Never edit a file you do not own.** Add files. If you truly need a change in a shared file (`src/core/*`, `src/engine/engine.*`, `src/dsp/processor.h`, `src/app/*`), make the smallest possible addition, never rename or reformat, and say so in your report.

## How to plug in

- Effects and instruments: subclass `Processor`, `REGISTER_PROC(MyClass)`. `src/dsp/trim.cpp` is the example.
- Commands, panels, importers: `REGISTER_FEATURE(myThing) { app.add(Command{...}); app.add(Panel{...}); }` in a file under `src/ui`, `src/video` or `src/plug`.
- Every action a user can take is a `Command`, so it gets a menu entry, a shortcut and command search for free.
- Session changes go through `app.doc.edit("Name shown in undo", [&](Session& s) { ...; return true; }, mergeKey)`. Use `s.edit(trackId)` to get a private copy of a track. Pass a merge key while dragging and call `doc.endMerge()` on release.
- Data a feature needs to save goes in `extra` on Session, Track, Clip, Marker or Media, under its own key.
- Logic goes in `src/core`, `src/offline` or `src/io` as plain functions with tests. Screens only call it.

## Hard rules

1. Audio thread (`process`, `reset`, `set`, capture sinks): no allocation, locks, files, logging or exceptions. Anything over the block goes in memory made in `prepare`.
2. `Block.frames` is 1 to 128. Output must not depend on how audio is cut into blocks.
3. Never produce NaN or infinity, for any parameter value, sample rate (44.1 to 192 kHz) or channel count (1 to 16).
4. Parameter changes must not click. Smooth them.
5. Latency must be reported exactly. A null test proves it.
6. Fast matters. Write loops the compiler can vectorise, or AVX2 (`-mavx2 -mfma` is on). No per-sample virtual calls, no `std::function`, no `pow`/`exp`/`sin` per sample where a recurrence or table does the job.
7. Text the user reads: plain words, say what happened and what to do. No jargon the user did not bring.
8. No placeholder features. If a control exists, it works. If something is too big, ship a smaller complete version and report what is missing.
9. No GPL, LGPL-static or unlicensed code. New third-party code must be MIT, BSD, zlib, ISC, Apache-2.0 or public domain, go in `third_party/<name>` with its licence, and be listed in your report.
10. Do not name other companies' products in the interface except file formats and "Pro Tools-style".

## Build and test

Two CPU cores and 7 GB are shared by everyone, so use your own build folders and `-j1`:

```sh
cmake -S . -B build-NAME -G Ninja && ninja -C build-NAME -j1 && ./build-NAME/daw_tests YOURWORD   # logic, fast
cmake -S . -B win-NAME -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw.cmake && ninja -C win-NAME -j1  # the real program
BUILD=win-NAME scripts/shot.sh /tmp/x.png --demo --run some.command                                 # look at it
```

Wine needs the clean environment that `winrun` sets. Look at every screen you make: open the PNG with Read. Tests live in `tests/<area>_<thing>.cpp` and must prove behaviour with numbers (null tests, measured level, frequency, timing), not only that nothing crashed.

## Sharing one folder

Several people work in `/home/claude/daw-native` at the same time, on the one branch.

- Change only files your brief says you own. Write each file so that it compiles every time you save it.
- Use your own build folders. If someone else's unfinished file breaks your build, leave it out: `cmake ... -DSKIP='src/ui/edit|src/io/'` (a regular expression over paths). Do not fix or edit it. Build without SKIP before you finish.
- Commit only your own files: `scripts/commit.sh "message" path [path...]`. It takes a lock and never touches anyone else's changes. Never run `git add -A`, `stash`, `reset`, `checkout`, `rebase`, `clean` or switch branch.
- For a shared file, edit, build, test and commit in one go, so others see only the finished change.
- Put scratch files in `/tmp/<your area>/`, never in the project.
