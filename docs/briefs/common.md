# Read this first

You are one of several people building a native Windows DAW (Pro Tools-style) in C++20 in `/home/claude/daw-native`. Everyone shares that folder. Read `docs/CONTRACTS.md` and follow every rule, then the headers in `src/core`, `src/engine`, `src/dsp/processor.h`, `src/app/app.h`, and `src/app/app.cpp`. `docs/CHECKLIST.md` lists every feature by code; your brief names the codes you own, and their one-line descriptions are part of your job. It is a clean rewrite: never open the old browser DAW (`/home/claude/daw-test` or its GitHub repo).

How to work:

- Logic first, as plain functions with tests that prove numbers. Then screens. Then commands with Pro Tools-style shortcuts.
- Look at every screen you make through `scripts/shot.sh` at 1600x960 and 1280x720, open the PNG with Read, and keep improving until it looks professional, calm and readable, with nothing overlapping or cut off. Test drags and clicks through plain functions.
- Command `help.demo` (from the files person) loads a demo session. Until it exists, make a hidden command of your own that fills a test scene with `makePcm` and `app.pool`.
- Commit your own files often with `scripts/commit.sh`. Before you finish, build both Linux and Windows without SKIP, with no warnings from your files and all tests passing.

Finish with a short report: last commit, what works, what is missing or weaker than asked (be blunt, name the codes), measured numbers, shared files you changed and why, third-party code with licences.
