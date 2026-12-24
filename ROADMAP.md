# Browser DAW: roadmap

**Status: built and running. See [what's left](#whats-left) for the gaps.**

The goal is a Pro Tools-style workstation that runs in a browser tab: multitrack recording, editing to the sample, a full mixer with automation, MIDI and instruments, and frame-accurate video playback for post work.

| Document | What it covers |
|---|---|
| **ROADMAP.md** (this file) | Decisions to approve, browser limits, build order, how each phase is judged finished |
| [docs/FEATURES.md](docs/FEATURES.md) | The full feature checklist, each item with an ID, phase and priority |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | How the engine, storage, video sync and session format work |

## Progress

<!--progress-->
| Phase | ✅ Done | 🟡 Partly | ☐ Not yet |
|---|---|---|---|
| 0. Foundations | 2 | 0 | 0 |
| 1. Playback and session core | 42 | 0 | 0 |
| 2. Video | 20 | 1 | 0 |
| 3. Editing | 55 | 0 | 0 |
| 4. Mixing, routing and automation | 41 | 0 | 0 |
| 5. Recording | 18 | 1 | 0 |
| 6. Built-in effects | 38 | 1 | 0 |
| 7. Export and exchange | 22 | 0 | 0 |
| 8. MIDI and instruments | 33 | 1 | 0 |
| 9. Post-production | 24 | 0 | 2 |
| 10. Time, pitch and restoration | 13 | 0 | 1 |
| 11. Plugins and scripting | 7 | 0 | 2 |
| 12. Game audio tools | 9 | 0 | 0 |
| 13. Collaboration (optional) | 0 | 1 | 5 |
| 14. Finish | 3 | 1 | 1 |
| **All 344 features** | **327** | **6** | **11** |
<!--/progress-->

A tick means the feature works and links to the automated test that covers it. The links are in [docs/FEATURES.md](docs/FEATURES.md).

### What's left

- **Collaboration.** Needs accounts and paid storage, so it waits for a decision
- **Native helper app and remote control page.** Both need something running outside the browser
- **Transcription and stem separation.** Need a licensed model small enough to run locally
- **ADM BWF export and translations.** Not started
- **Partly there.** The six 🟡 items in the feature list each say what is missing

### Checked by machine, not by a person

- Recording and calibration were tested with a simulated input, never a real interface
- MIDI input, MIDI clock and Mackie Control were tested with simulated messages, never real hardware
- Effects and instruments were measured. Nobody has judged how they sound
- The Wwise import file follows the documented layout. It hasn't been opened in Wwise
- Tests run in Chrome on Linux. The demo was also played by hand in WebKitGTK, which shares Safari’s engine. Firefox and real Safari haven’t been tried
- The endurance tests in this plan (10 minutes on every change, an hour per phase) haven't been run

### Known limits

- Quantising audio can't move a hit that sits right at the start of a clip
- Web plugins only run live, so tracks using them have to be recorded in real time before a bounce

## Contents

1. [Decisions to approve](#1-decisions-to-approve)
2. [What a browser can't do](#2-what-a-browser-cant-do)
3. [Product principles](#3-product-principles)
4. [Performance targets](#4-performance-targets)
5. [Build order](#5-build-order)
6. [Testing](#6-testing)
7. [Risks](#7-risks)
8. [Review checklist](#8-review-checklist)

---

## 1. Decisions to approve

These are expensive to change later. The recommended option is what gets built unless you say otherwise.

| # | Decision | Recommended | Why | Alternative |
|---|---|---|---|---|
| D1 | Main browser | Desktop Chrome and Edge. Firefox and Safari get playback, editing and mixing where their APIs allow | Only Chromium browsers let a page read and write a folder you choose on disk | Treat all browsers equally and lose real folder access |
| D2 | Where sessions live | On your computer. No account, no upload | Private, free to host, works offline | Cloud from day one, which adds storage costs and logins |
| D3 | Audio engine | One custom C++ engine compiled to WebAssembly | Precise automation (stepped every 32 samples, not every sample) and delay compensation need control of the whole signal path | Browser's built-in audio nodes: quicker to start, can't meet the timing goals |
| D4 | Interface | TypeScript and React for panels, canvas for the timeline | A timeline with thousands of clips is too heavy as ordinary page elements | All React, which would slow down on big sessions |
| D5 | Video | Phase 2, straight after basic playback | You said it's essential, and sync affects the engine design | Later, risking a rebuild of the transport |
| D6 | Hosting | Vercel | The engine needs two security headers that Vercel can set and GitHub Pages can't | Any host with custom headers |
| D7 | Existing code | Written from scratch, with permissively licensed libraries for file formats | openDAW is a strong open-source browser DAW, but its AGPL licence would apply to this project if its code were used | Fork openDAW: far faster to a working DAW, but it's their project with your changes |
| D8 | Look and name | Own visual design and own name. Pro Tools-style workflow and familiar shortcuts | Avid's name, logos and artwork aren't ours to use | None recommended |
| D9 | Repository | Stays public | Useful as portfolio work | Make it private in GitHub settings |

## 2. What a browser can't do

"Pro Tools in a browser" is achievable for a large share of the workflow, not all of it. These are platform limits, and more code won't remove them.

| You might expect | Reality | What this DAW does instead |
|---|---|---|
| VST, AU and AAX plugins | A web page can't load native plugins | Full built-in plugin set, plus Web Audio Modules, the open plugin format for browsers |
| Near-zero latency software monitoring | No ASIO or direct Core Audio access. The browser adds its own buffering | Monitor through your interface's direct monitoring. A loopback calibration lines recordings up afterwards |
| Recording 16 inputs at once | Browsers have historically limited capture to one or two channels per device | Detects what your interface really exposes. Mono and stereo recording are the guaranteed baseline |
| Opening `.ptx` sessions | The format is proprietary and undocumented | Import and export through AAF, stems, MIDI and timestamped WAV |
| Official Dolby Atmos rendering | Needs Dolby's licensed renderer | Surround buses and binaural monitoring. ADM export is a late research item |
| Every video codec | H.264 is safe. HEVC depends on the machine. DNxHD has no browser decoder | H.264, VP9 and AV1 where supported, ProRes through an add-on decoder, and a clear message for anything else |
| Unlimited CPU | Real-time audio runs on a single thread | Efficient SIMD code, plus freeze and commit |
| Unlimited storage | The browser sets a quota and may clear site data | Persistent storage request, quota meter, and saving to a real folder in Chrome |
| Control surfaces | No EUCON | MIDI-based surfaces (Mackie Control) and MIDI learn |

**The two that matter most to you:** your existing plugins won't load, and tracking through software monitoring will feel laggy. Editing, mixing, sound design and working to picture are where this can be properly good.

## 3. Product principles

1. **Protect audio.** Recordings go to browser storage as they happen, so a crash should cost no more than about the last second. The browser can still delete storage if the disk fills up or site data is cleared, and a computer that can't keep up leaves a reported gap
2. **Edits are non-destructive.** Source files are never altered. Everything can be undone.
3. **The sample is the unit of truth.** Positions are stored as whole samples or musical ticks, never as rounded seconds.
4. **What you hear is what you bounce.** Playback and export run the same engine code.
5. **Audio beats graphics.** Under load, meters and video drop frames before audio glitches.
6. **Keyboard first.** Every command has an ID, a shortcut slot and a place in the command search.
7. **No fake controls.** A button appears only when it works.

## 4. Performance targets

Measured on a mid-range laptop in Chrome at 48 kHz. These are goals to test against, not promises.

| Measure | Target |
|---|---|
| Playback | 64 stereo tracks, each with EQ and compressor, for 10 minutes with no dropouts |
| Stretch goal | 128 mono tracks with light processing |
| Engine load at the 64-track target | Under 60% of the audio time budget |
| Edit-to-screen response | Under 50 ms |
| Timeline scrolling | 60 fps with 5,000 clips |
| Play button to sound | Under 100 ms |
| Audio and video sync | Within half a frame, with no drift over 60 minutes |
| Recording alignment after calibration | Within 1 ms |
| Opening a 64-track session | Under 3 seconds with waveforms already cached |
| Bounce | Faster than real time, identical on repeat runs |

## 5. Build order

Each phase ends with something you can open and use. A phase isn't finished until its exit test passes, and I'd stop there for you to try it. Feature IDs refer to [docs/FEATURES.md](docs/FEATURES.md).

### Phase 0: Foundations and risk tests

Prove the hard parts before building on them.

- Project setup, automated tests, live deployment with the required security headers
- C++ engine running in the browser's audio thread
- Test: stream 64 tracks from browser storage without dropouts
- Test: keep video locked to the audio clock
- Test: report how many input channels and how much latency a real interface gives
- Command system and undo, since every later feature uses them

**Exit test:** a page plays 64 streamed tracks for 10 minutes with zero dropouts, and the results of all tests are written up. If a test fails, this plan changes before anything else is built.

### Phase 1: Playback and session core

- Create, save, reopen and recover sessions
- Import WAV, AIFF, FLAC, MP3, AAC and Ogg
- Tracks with volume, pan, mute, solo and meters
- Transport, main counter, rulers, zoom and scroll
- Waveform drawing

**Exit test:** import 20 files, balance them, close the browser, reopen, and everything is exactly as it was.

### Phase 2: Video

- Import MP4, MOV and WebM. Video track with thumbnails
- Video window: docked, floating, or on a second monitor
- Frame-accurate play, scrub, nudge and loop
- Timecode at every standard rate, including drop-frame
- Pull the audio from the video onto a track
- Sync offset for display or Bluetooth delay

**Exit test:** a test clip with a flash and beep every second stays within half a frame for 60 minutes, and stepping forward 100 frames lands on exactly the right one.

### Phase 3: Editing

- Slip, Grid, Shuffle and Spot modes
- Trim, Selector, Grabber, Smart Tool, Pencil, Scrub and Zoom
- Fades, crossfades, clip gain, clip groups, nudge
- Tab to Transient, Strip Silence, Consolidate
- Markers and memory locations, playlists, edit groups

**Exit test:** cut a dialogue scene and comp a vocal using only the keyboard and Smart Tool, then undo all the way back to the start.

### Phase 4: Mixing, routing and automation

- Mix window with inserts, sends, buses, aux, master, VCA and folder tracks
- Delay compensation across every path
- Automation for every parameter, with Read, Touch, Latch, Write and Trim
- Sidechain inputs, track freeze and commit

**Exit test:** a null test. Two identical paths, one with a latency-adding plugin on it, cancel to below -120 dBFS.

### Phase 5: Recording

- Input selection, arming, input monitoring, count-in and click
- Punch in and out, pre-roll, loop recording with takes
- Loopback latency calibration
- Crash-safe recording

**Exit test:** record for an hour, kill the browser mid-take, reopen, and recover everything but the last second.

### Phase 6: Built-in effects

- EQ, compressor, limiter, gate, expander, de-esser, multiband
- Algorithmic and convolution reverb, delays, modulation, saturation, pitch
- Metering: loudness, true peak, spectrum, phase
- Rendered clip processing, like AudioSuite
- Presets and A/B compare

**Exit test:** each effect passes frequency, level and stability tests, and a full mix can be done with built-in tools alone.

### Phase 7: Export and exchange

- Offline and real-time bounce: WAV, AIFF, FLAC, MP3, AAC and Opus
- Stems, track bounce, dither, loudness normalising
- Video export with the new mix
- AAF import and export, MIDI files, timestamped WAV
- Session archive as a single file

**Exit test:** exported stems reimported at the same position cancel against the original, and an exported video plays in sync outside the browser.

**This is the first version I'd call a real DAW.** Phases 0 to 7 cover recording, editing, mixing, video and delivery.

### Phase 8: MIDI and instruments

- MIDI tracks, piano roll, drum and step editors
- Hardware MIDI input, quantise, tempo and metre maps
- Subtractive, FM and wavetable synths, sampler, drum machine
- MIDI effects

**Exit test:** write and mix a full electronic track with no imported audio.

### Phase 9: Post-production

- ADR cueing with streamers, beeps and take management
- Foley cue sheets and spotting
- Field recorder channel matching
- Loudness reports for broadcast and streaming
- Surround buses to 7.1.4 and binaural monitoring
- Conform tools for changed picture edits

**Exit test:** take a two-minute scene from spotting through ADR, Foley, mix and stem delivery.

### Phase 10: Time, pitch and restoration

- Time stretch and tempo-following audio
- Transient detection and quantising recorded audio
- Vocal pitch editor
- Noise reduction, hum removal, de-click, spectral editing

**Exit test:** a drum loop follows a tempo ramp from 90 to 140 bpm without audible smearing of the hits.

### Phase 11: Plugins and scripting

- Web Audio Modules hosting, with crash and overload protection
- Scripting for custom effects and batch jobs
- Mackie Control surfaces

**Exit test:** a third-party module loads, automates, saves, reloads and gets delay-compensated.

### Phase 12: Game audio tools

Not standard in a DAW, but it fits your work and nothing browser-based does it well.

- Region batch export with naming rules
- Variation maker: pitch, level and timing variants of one sound
- Seamless loop maker with zero-crossing search
- Asset sheet for bringing sounds into Wwise and FMOD

**Exit test:** export 50 named variations from one session and import them to Wwise without renaming any.

### Phase 13: Collaboration (optional)

- Share a session, timestamped comments, version history
- Live co-editing

This needs accounts and paid storage, so it only starts if you decide you want it.

### Phase 14: Finish

Continuous through every phase, then one final pass: accessibility, onboarding, manual, templates, demo session, performance tuning and installable offline app.

## 6. Testing

| Type | What it catches |
|---|---|
| Null tests | Any unintended change to audio. Render, invert, sum, expect silence |
| Golden renders | Engine changes that alter the sound of a known session |
| Effect measurements | Wrong EQ curves, bad compressor timing, instability |
| Random edit tests | Thousands of random edits, then undo everything and compare |
| Browser tests | Real clicks and keys in Chrome |
| Sync tests | Flash-and-beep clip measured automatically |
| Endurance | 10-minute playback on every change, one hour before each phase closes |
| Crash tests | Browser killed during recording and saving |

**What I can't test here:** I have no ears, no audio interface and no monitors. Measurements catch faults, but whether a reverb sounds good is your call. Real recording latency also needs your hardware. Each phase will come with a short list of things for you to check.

## 7. Risks

| Risk | Likelihood | Impact | Response |
|---|---|---|---|
| Too many heavy plugins for one audio thread | High | High | SIMD, freeze, commit. Test worker-assisted rendering in Phase 0 without relying on it |
| Interface exposes only two inputs | High | Medium | Detect and say so. Stereo is the baseline |
| Browser clears stored audio | Medium | Severe | Persistent storage request, folder saving, archive export, backup reminders |
| Video decode too slow for the file | Medium | Medium | Offer a lower-resolution proxy. Audio always wins |
| A browser update breaks something | Medium | Medium | Automated tests on current Chrome, detection at startup |
| Scope swallows the project | High | High | Fixed phase order, exit tests, a usable build every phase |
| AAF files vary between programs | High | Medium | Start with simple exports, report anything skipped |
| Stretching or pitch quality falls short | Medium | Medium | Compare algorithms on real material before building the interface |

## 8. Review checklist

Reply with anything you want changed. "Go with the recommendations" is enough to start.

- [ ] **D1 to D9:** happy with the recommended options?
- [ ] **Build order:** is anything too late? For example, MIDI could move ahead of recording.
- [ ] **Must-haves:** anything missing from [docs/FEATURES.md](docs/FEATURES.md)?
- [ ] **Your setup:** which interface, operating system and browser?
- [ ] **Your video files:** what format do you normally get?
- [ ] **Name:** what's it called?

The build went ahead in one run at Kieran's request instead of pausing after each phase.

---

### Sources for the browser limits

- [WebCodecs support table](https://caniuse.com/webcodecs)
- [Codec support notes, MDN](https://developer.mozilla.org/en-US/docs/Web/API/WebCodecs_API/Codec_selection)
- [File System Access API, Chrome](https://developer.chrome.com/articles/file-system-access/)
- [Multichannel capture limitation, W3C discussion (2024)](https://lists.w3.org/Archives/Public/public-webrtc-logs/2024Nov/0191.html): rechecked in Phase 0
- [Mediabunny formats and codecs](https://mediabunny.dev/guide/supported-formats-and-codecs)
- [Web Audio Modules](https://github.com/webaudiomodules/api)
- [openDAW and its licence](https://github.com/andremichelle/opendaw)
