# Architecture

How the DAW is put together. Read [ROADMAP.md](../ROADMAP.md) first. This is the technical detail behind it.

## 1. Overview

```mermaid
flowchart TB
  UI["Main thread<br/>React panels, canvas timeline"]
  CMD["Command layer<br/>undo, session model"]
  ENG["Audio thread<br/>C++ engine in WebAssembly"]
  DISK["Disk worker<br/>reads ahead, writes recordings"]
  VID["Video worker<br/>demux, decode, draw"]
  JOB["Job workers<br/>waveforms, analysis, bounce"]
  STORE[("Browser storage<br/>or chosen folder")]

  UI --> CMD
  CMD -->|graph and edit updates| ENG
  CMD --> DISK
  CMD --> VID
  DISK <-->|shared ring buffers| ENG
  ENG -->|playhead, meters| UI
  ENG -->|audio clock| VID
  DISK <--> STORE
  VID <--> STORE
  JOB <--> STORE
```

Rules:

- While playing, the C++ engine mixes in memory it already has. It never waits, reads files or logs. It isn't free of allocation: a changed mixer graph allocates on the audio thread when it's applied, and the JavaScript around the engine makes small objects that the browser cleans up. Neither has caused a dropout in testing, but they are the first places to look if one appears.
- Streamed audio, recordings, the playhead and level meters travel through shared memory. Mixer graphs, settings, loop changes, gain reduction and effect displays travel as messages.
- The session model on the main thread is the single source of truth. The engine holds a compiled copy.

## 2. Technology

| Part | Choice | Licence |
|---|---|---|
| Language | TypeScript (strict) | Apache-2.0 |
| Interface | React | MIT |
| Build | Vite | MIT |
| Engine and effects | C++ compiled with Clang to WebAssembly with SIMD | Own code |
| Timeline drawing | Canvas 2D first. WebGL2 if measurements call for it | Browser |
| Media files | Mediabunny | MPL-2.0 |
| ProRes decoding | `@mediabunny/prores` | MPL-2.0 |
| MP3 encoding | `@mediabunny/mp3-encoder` | MPL-2.0 |
| Browser tests | Playwright | Apache-2.0 |

C++ was picked over Rust because its toolchain is confirmed working in the build environment. A small SIMD mixing routine has already been compiled and run. Engine code is freestanding: no standard library and fixed memory pools.

MPL-2.0 lets these libraries be used in any project. Changes to the library files themselves must be published. Bundled codecs carry their own terms, which get checked before each is added.

## 3. Repository layout

```text
/engine              C++ mixer engine, effects and instruments
/engine/offline      C++ stretch, pitch and restoration
/src/model           Session data, commands, undo, time
/src/audio           Audio thread, streaming, offline rendering
/src/storage         Browser storage, import, saving
/src/ui              App shell and shared controls
/src/features        One folder per feature area
/public              Compiled engines and service worker
/tests/unit          Engine, effects and logic, in Node
/tests/e2e           Real Chrome
```

Rules for adding to it are in [CONTRACTS.md](CONTRACTS.md).

## 4. Time

| Kind | Stored as | Used for |
|---|---|---|
| Sample time | Whole samples | Audio clips, fades, sample-based automation |
| Musical time | Ticks, 960 per quarter note | MIDI, tick-based tracks, tempo-following clips |
| Frame time | Whole frames plus an exact frame-rate fraction | Video and timecode |

- Every track is sample-based or tick-based, and can be switched.
- The tempo map converts between ticks and samples in one shared module, so rounding happens in one place.
- Frame rates are exact fractions. 23.976 is 24000/1001, never 23.976.

| Rate | Samples per frame at 48 kHz |
|---|---|
| 23.976 | 2002 |
| 24 | 2000 |
| 25 | 1920 |
| 29.97 | 1601.6 |
| 30 | 1600 |
| 50 | 960 |
| 59.94 | 800.8 |
| 60 | 800 |

29.97 doesn't divide evenly, so frame positions are always calculated from the start of the timeline. Adding up rounded frame lengths would drift.

Drop-frame timecode skips labels 00 and 01 each minute, except every tenth minute. It skips labels only, never pictures.

## 5. Audio engine

### Processing

- One engine instance runs the entire mixer in a single audio worklet
- 128-sample blocks, 32-bit float tracks, 64-bit float summing
- Clips start, stop, loop and fade on the exact sample. Blocks are split where a loop wraps
- Automation isn't sample-accurate. Volume, pan and mute are read every 32 samples (0.67 ms at 48 kHz) and ramped in a straight line between readings. Everything else (trim, sends, effect settings) is read once per block of up to 128 samples (2.7 ms), and effects smooth it further so it doesn't click. Lines are stored at exact sample positions, and a bounce uses the same steps as playback
- Invalid numbers are caught at each insert. A broken plugin is muted and flagged
- Every position or number passed into the engine from outside is checked against its limits, and a fault stops the sound with a message instead of taking the page down
- A session can hold 320 mixer strips, 160 buses, 4,000 effects and 256 streamed tracks. An edit that would go past that is refused with the reason

### Starting and looping

- Playback counts as started only once the audio thread has answered. Every step before that has a time limit and can be cancelled (`audio/wait.ts`)
- A loop change while playing is given to the streaming worker, the audio thread and the playhead with the same future sample number, about 0.2 s ahead, so it takes over without a gap
- `model/selection.ts` holds the one rule for a valid selection. The store applies it after every session or selection change

### Graph changes

1. The main thread turns the session into a flat, ordered list of operations.
2. The list is sent to the audio thread as a message.
3. The audio thread applies it between blocks, keeping the state of everything that hasn't changed.
4. Level and pan changes ramp to their new value, so they don't click. Adding, removing or reordering an effect while it is sounding can still be heard.

Feedback loops are rejected when the routing is made, with a message naming the loop.

### Signal path for a track

```text
Clip -> clip gain -> fades -> sum clips -> input trim
  -> inserts A-E -> inserts F-J -> pre-fader sends
  -> fader -> mute -> post-fader sends -> pan -> output bus
```

### Delay compensation

- Each plugin reports its latency in samples
- The longest route to each summing point is found, and shorter routes are delayed to match
- Sends, sidechains and parallel buses are included
- Video and the playhead are offset by the total, so the picture matches what is heard
- Record-armed tracks can bypass high-latency plugins

### Surround

Buses can be stereo, LCR, quad, 5.1, 7.1, 5.1.4 or 7.1.4. Channels always run in WAV order, in buses, meters and files:

| Format | Channels | WAV mask |
|---|---|---|
| LCR | L R C | 0x7 |
| Quad | L R Ls Rs | 0x33 |
| 5.1 | L R C LFE Ls Rs | 0x3F |
| 7.1 | L R C LFE Lrs Rrs Lss Rss | 0x63F |
| 5.1.4 | 5.1, then Tfl Tfr Tbl Tbr | 0x2D03F |
| 7.1.4 | 7.1, then Tfl Tfr Tbl Tbr | 0x2D63F |

- Only strips playing from or into a wide bus take the wide path (`engine/surround.h`). Stereo strips run the same code as before, and a test holds their output to the exact bits
- A mono or stereo track playing into a wide bus is placed by the surround panner, at constant power, after its fader
- Stereo effects on a wide bus run once per pair, with C and LFE on their own. Scripts and bridged plugins work on L/R only
- Different formats meet through a matrix from the session's fold-down levels. Defaults follow ITU-R BS.775
- Binaural, listen (AFL/PFL), cue outputs and talkback exist only in the live player, so a render can't contain them
- AmbiX bounces encode the finished speaker channels, in ACN order with SN3D weights. The LFE is left out

### Disk streaming

- A worker reads ahead into one ring buffer per playing clip
- Clip starts are preloaded, so playback and looping begin instantly
- Underruns fade to silence, get counted, and show in the system meter
- Mono 24-bit audio at 48 kHz takes about 518 MB per hour

### Bounce

The same engine binary runs in a job worker with no real-time limit. Random elements such as dither and modulation use saved seeds, so repeat bounces match exactly.

## 6. Recording

```mermaid
flowchart LR
  IN["Interface"] --> CAP["Capture stream<br/>voice processing off"]
  CAP --> WK["Audio thread<br/>timestamp"]
  WK --> RING["Ring buffer"]
  RING --> DW["Disk worker"]
  DW --> F[("Recording file<br/>and journal")]
```

- Echo cancellation, noise suppression and automatic gain are all requested off, then checked. The user is warned if any stayed on
- A journal is updated at least once per second, so an interrupted file can be repaired on reopening
- Reported latency isn't trusted. The calibration tool plays a sweep through a loopback cable and measures the real round trip
- Calibration is saved per device and sample rate
- If input and output are different devices, their clocks can drift. The drift is measured and flagged

## 7. Video

### Playback

1. Mediabunny opens the file and lists its frames and exact timestamps.
2. A worker decodes ahead of the playhead with WebCodecs.
3. On each screen refresh, the current audio position is read, corrected for output latency.
4. The frame for that position is drawn. Late frames are skipped and never slow the audio.

**Audio is always the master clock.** An ordinary `<video>` element isn't used for main playback because it runs on its own clock and can't guarantee landing on an exact frame.

### Seeking

Most video stores full pictures only occasionally. To reach an exact frame, decoding starts at the previous full picture and runs forward. Recent frames are kept in a size-limited cache so scrubbing stays quick, and every decoded frame is released explicitly to avoid running out of graphics memory.

### Formats

| Format | Support |
|---|---|
| H.264 in MP4 or MOV | Main target |
| VP9, AV1 | Where the browser decodes it |
| HEVC | Checked per machine |
| ProRes in MOV | Add-on decoder, heavier on CPU |
| DNxHD, DNxHR | Not supported. Convert first |
| Variable frame rate | Real timestamps used, with a warning |

Files too heavy to play smoothly can be converted to a lighter proxy. The original stays linked for export.

### Second screen

The video window can be moved to another monitor and made full screen. Timecode, feet and frames, and ADR streamers are drawn as overlays and can be included in exports.

## 8. Storage

| Layer | Purpose | Browsers |
|---|---|---|
| Browser private storage | Default working location, fast synchronous access in workers | All current desktop browsers |
| Chosen folder | A real session folder you can see and back up | Chrome and Edge |
| Archive file | Single-file backup and transfer | All |

### Session folder

```text
My Session/
  session.json        Current state
  session.tmp.json    Safety copy written first
  Audio Files/        Recordings and imports, never modified
  Video Files/        Video, copied or linked
  Rendered Files/     Freeze, consolidate and processed clips
  Waveform Cache/     Safe to delete
  Backups/            Timestamped automatic saves
  Bounced Files/      Exports
```

- A save writes `session.tmp.json`, then `session.json`, then removes the first. This isn't one atomic step, because browser storage has no rename that every browser supports. Instead, opening a session compares both copies and uses the newest one that reads correctly, so a crash at any point costs at most the last few seconds
- `info.json`, the summary shown on Home, is rebuilt from the session if it's missing or damaged
- Everything read from a file is checked and repaired before it's used: sessions, archives, MIDI, audio headers, AAF and MXF
- The format has a version number. Older sessions upgrade automatically, with a backup kept
- Each import gets its own ID and file, so two files with the same name never mix. Importing the same file twice stores it twice
- One tab can edit a session. A second tab is told it's open elsewhere

## 9. Session model

```mermaid
erDiagram
  SESSION ||--o{ TRACK : has
  SESSION ||--o{ MEDIA : owns
  SESSION ||--|| TEMPO_MAP : has
  SESSION ||--o{ MARKER : has
  TRACK ||--o{ PLAYLIST : has
  PLAYLIST ||--o{ CLIP : contains
  CLIP }o--|| MEDIA : references
  TRACK ||--o{ INSERT : has
  TRACK ||--o{ SEND : has
  TRACK ||--o{ AUTOMATION_LANE : has
```

| Object | Key fields |
|---|---|
| Session | Sample rate, bit depth, frame rate, start timecode, format version |
| Media | Content ID, type, length, channels, original timestamp |
| Track | Type, channel format, timebase, input, output, colour, parent folder |
| Clip | Media, source offset, position, length, gain curve, fades, mute, lock |
| Automation lane | Target parameter, mode, breakpoints, curve types |

### Commands and undo

- Every change is a named command that records how to reverse itself
- Dragging a fader makes one undo step, not hundreds
- Shortcuts, menus, command search and scripts all use the same commands
- Long jobs such as rendering are undone by removing the result. The files stay until cleanup

## 10. Effects

Each effect provides its parameters, a process function, reported latency, tail length and saved state.

| Concern | Approach |
|---|---|
| EQ accuracy near the top of the range | Corrected filter design, checked against the analogue curve |
| Distortion aliasing | Oversampling at 2x, 4x or 8x |
| Parameter changes | Smoothed per sample or per block to avoid zipper noise |
| True peak limiting | 4x oversampled detection |
| Convolution reverb | Split convolution, small blocks first for low latency |
| Loudness | ITU-R BS.1770 measurement, checked with published test signals |

Third-party Web Audio Modules run as separate browser audio nodes. They connect through an insert bridge that adds at least one block of latency, which is reported for compensation.

## 11. Interface

- **Timeline:** layered canvases for background, clips, automation and playhead. Only what changed is redrawn
- **Waveforms:** stored at several zoom levels, with raw samples at close zoom
- **Meters:** levels are drawn from shared memory without going through React
- **Shortcuts:** a Pro Tools-style preset and full remapping. Browsers reserve a few, such as Ctrl+W and Ctrl+T, so those get alternatives. Installing the app frees some of them
- **Windows:** Edit, Mix, Video, Transport and plugins can be docked or popped out
- **Accessibility:** controls have readable names, and dialogs, menus, buttons and the mixer work by keyboard. Selecting and editing clips by keyboard works, but the timeline is a drawing and a screen reader can't read what is on it

## 12. Security and privacy

- The app has no server, accounts or tracking. Sessions, audio and video are read and stored by the browser on your computer
- Scripts can't use the network. Web Audio Modules can: they are ordinary web code from the address you add them from, so they could send audio out. That is why each one needs your approval
- The page is cross-origin isolated, which shared memory requires. The headers are `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp`
- Imported files are untrusted. Sizes and offsets are checked before use
- Effect scripts inside a session never run until you allow that exact code. They run on the audio thread and in workers with everything but maths and arrays removed, and a script that doesn't finish is caught before it starts and while it runs. This is a strong barrier, but it isn't a separate process
- Web Audio Modules run as part of the page and can't be sandboxed. They load only from addresses in your own plugin list, never because a session asks for one
- `window.daw`, which tests use, exists only in development or with `?debug` in the address
- A new version is stamped with its own ID and engine file name. A returning visitor is offered it, and it replaces the old one when they accept or next start with no tab open

## 13. Questions Phase 0 set out to answer

Measured on a small virtual machine without a real audio device, so treat the first as a floor and the rest as open until tried on real hardware.

1. How many streamed tracks before dropouts?
2. Can helper workers share the audio load safely, and is the added latency worth it?
3. How many input channels does Chrome expose on common interfaces?
4. What round-trip latency is measured, and how consistent is it?
5. How many frames can be decoded ahead at 1080p before memory becomes a problem?
6. Does playback hold while the tab is in the background?
7. How much storage does the browser allow in practice?
